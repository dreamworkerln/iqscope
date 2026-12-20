#include "WaveformTiles.hpp"

#include <bit>
#include <limits>

namespace iqscope::app {
namespace {

constexpr std::uint64_t pointsPerTile = 128;
constexpr std::size_t maxOutstanding = 32;
constexpr auto maxBucket = std::bit_floor(std::numeric_limits<std::uint64_t>::max() / pointsPerTile);

TaskPriority priority(bool visible) { return visible ? TaskPriority::Visible : TaskPriority::Prefetch; }

} // namespace

WaveformTiles::WaveformTiles(std::shared_ptr<ViewerCompute> compute) : compute_(std::move(compute)) {}

WaveformTiles::~WaveformTiles() { beginShutdown(); }

void WaveformTiles::cancel(Job& job) {
    if (!job.cancelled) {
        job.cancelled = true;
        (void)compute_->scheduler->cancel(job.id);
    }
}

void WaveformTiles::releaseSource() {
    for (auto& job : jobs_) {
        cancel(job);
    }
    complete_.clear();
    partial_.clear();
    if (revision_) {
        {
            const std::scoped_lock lock(revision_->mutex);
            revision_->retired = true;
        }
        compute_->waveformCache->invalidateIf(
            [number = revision_->number](const auto& key) { return key.sourceRevision == number; });
        compute_->scheduler->notifyResourcesChanged();
        revision_.reset();
    }
    unavailable_.clear();
    attemptedPrefetch_.clear();
    source_.reset();
}

void WaveformTiles::setSource(std::shared_ptr<const io::IIqDataSource> source, io::SampleRange bounds) {
    if (closing_) {
        return;
    }
    releaseSource();
    source_ = std::move(source);
    if (source_) {
        revision_ = std::make_shared<Revision>(compute_->nextWaveformRevision());
        segments_ = source_->snapshot().segments;
    } else {
        segments_.clear();
    }
    bounds_ = bounds;
    view_ = {};
    visibleCount_ = 0;
    holdPrevious_ = false;
    dirty_ = false;
    ready_ = false;
    failed_ = false;
    retryVisible_ = false;
}

void WaveformTiles::setViewport(io::SampleRange visible, std::size_t columns) {
    visible.first.value = std::max(visible.first.value, bounds_.first.value);
    visible.end.value = std::min(visible.end.value, bounds_.end.value);
    if (!source_ || visible.count() == 0 || columns == 0) {
        return;
    }
    const auto samplesPerColumn = 1 + (visible.count() - 1) / columns;
    const auto span = pointsPerTile * std::bit_ceil(std::min(samplesPerColumn, maxBucket));
    const auto start = visible.first.value - bounds_.first.value;
    const auto end = visible.end.value - bounds_.first.value;
    const auto margin = visible.count() / 2 + visible.count() % 2;
    const auto prefetchStart = start - std::min(start, margin);
    const auto prefetchEnd = end + std::min(bounds_.count() - end, margin);
    const Selection selection{span, start / span, 1 + (end - 1) / span, prefetchStart / span,
                              1 + (prefetchEnd - 1) / span};
    holdPrevious_ =
        holdPrevious_ || (visibleCount_ != 0 && (visibleCount_ != visible.count() || view_.span != span));
    visibleCount_ = visible.count();
    if (selection == view_) {
        if (ready_) {
            holdPrevious_ = false;
        }
        return;
    }
    const bool visibleTilesChanged =
        selection.span != view_.span || selection.first != view_.first || selection.end != view_.end;
    view_ = selection;
    updateInterests();
    attemptedPrefetch_.clear();
    if (visibleTilesChanged) {
        unavailable_.clear();
        updateDisplay();
    }
    if (ready_) {
        holdPrevious_ = false;
    }
    compute_->scheduler->notifyResourcesChanged();
}

void WaveformTiles::updateInterests() {
    for (auto& job : jobs_) {
        if (job.key.sourceRevision != revision_->number || job.key.span != view_.span ||
            job.key.index < view_.prefetchFirst || job.key.index >= view_.prefetchEnd) {
            cancel(job);
        } else if (!job.cancelled) {
            const auto visibleNow = wanted(job.key);
            if (job.visible->exchange(visibleNow) != visibleNow) {
                compute_->scheduler->reprioritize(job.id, priority(visibleNow), revision_->number,
                                                  ++job.priorityVersion);
            }
        }
    }
}

io::SampleRange WaveformTiles::tileRange(std::uint64_t index) const {
    const auto start = bounds_.first.value + index * view_.span;
    const auto length = std::min(view_.span, bounds_.end.value - start);
    return {{start}, {start + length}};
}

WaveformTileKey WaveformTiles::tileKey(std::uint64_t index) const {
    const auto range = tileRange(index);
    const auto segment = std::ranges::find_if(segments_, [&](const auto& item) {
        return item.range.first.value <= range.first.value && range.end.value <= item.range.end.value;
    });
    return {revision_->number, segment == segments_.end() ? io::SegmentId{} : segment->id,
            segment == segments_.end() ? io::SampleFormat::Cf32Le : segment->metadata.format, view_.span,
            index};
}

bool WaveformTiles::wanted(const WaveformTileKey& key) const {
    return revision_ && key.sourceRevision == revision_->number && key.span == view_.span &&
           key.index >= view_.first && key.index < view_.end;
}

bool WaveformTiles::advance() {
    std::erase_if(jobs_, [&](Job& job) {
        if (job.result.wait_for(std::chrono::seconds::zero()) != std::future_status::ready) {
            return false;
        }
        collect(job);
        return true;
    });

    const bool wasPreview = showingPreview();
    const bool redraw = dirty_;
    if (redraw) {
        updateDisplay();
    }
    retryVisible_ = false;
    if (!closing_ && view_.span != 0) {
        if (!ready_) {
            for (auto index = view_.first; index < view_.end; ++index) {
                submit(index, true);
            }
        }
        if (ready_) {
            prefetch();
        }
    }
    return redraw && (!wasPreview || !showingPreview());
}

void WaveformTiles::prefetch() {
    // Alternate nearest neighbors while moving away from the visible interval.
    auto left = view_.first;
    auto right = view_.end;
    while (left > view_.prefetchFirst || right < view_.prefetchEnd) {
        if (left > view_.prefetchFirst) {
            submit(--left, false);
        }
        if (right < view_.prefetchEnd) {
            submit(right++, false);
        }
    }
}

void WaveformTiles::submit(std::uint64_t index, bool visible) {
    const auto key = tileKey(index);
    if ((visible ? unavailable_.contains(index) : attemptedPrefetch_.contains(index)) ||
        compute_->waveformCache->contains(key, [](const auto&) { return true; }) ||
        std::ranges::any_of(jobs_, [&](const auto& job) { return job.key == key; })) {
        return;
    }
    if (jobs_.size() >= maxOutstanding) {
        retryVisible_ = retryVisible_ || visible;
        return;
    }
    if (!visible) {
        attemptedPrefetch_.insert(index);
    }
    const auto range = tileRange(index);
    auto interest = std::make_shared<std::atomic<bool>>(visible);
    const auto resultBytes =
        sizeof(WaveformTile) + std::min(pointsPerTile, range.count()) * sizeof(io::WaveformPoint);
    auto submission = compute_->scheduler->submit(
        {priority(visible), revision_->number, resultBytes, io::waveformWorkspaceBytes(range), 0,
         TileWork{source_, range, key, compute_->waveformCache, revision_, interest},
         resources::MemoryAccuracy::Estimated});
    if (submission.status == TaskSubmitStatus::Accepted) {
        jobs_.push_back({key, submission.id, std::move(interest), 0, std::move(submission.completion)});
    } else if (visible && submission.status != TaskSubmitStatus::Closed) {
        retryVisible_ = true;
    }
}

TaskOutcome WaveformTiles::TileWork::operator()(TaskResources& resources, std::stop_token stop) const {
    auto result = io::readWaveform(*source, range, pointsPerTile, stop);
    auto* points = std::get_if<WaveformTile>(&result);
    if (!points || stop.stop_requested()) {
        return stop.stop_requested() ? TaskOutcome::Cancelled : TaskOutcome::Failed;
    }
    cache::CachePayload<WaveformTile> payload(std::move(resources.result),
                                              std::make_unique<WaveformTile>(std::move(*points)));
    const std::scoped_lock lock(revision->mutex);
    if (revision->retired || stop.stop_requested()) {
        return TaskOutcome::Cancelled;
    }
    switch (cache->publish(key, payload, visible->load())) {
    case cache::CachePublishResult::Published:
    case cache::CachePublishResult::Duplicate:
        return TaskOutcome::Completed;
    case cache::CachePublishResult::Deferred:
        return TaskOutcome::Deferred;
    default:
        return TaskOutcome::Failed;
    }
}

void WaveformTiles::collect(Job& job) {
    if (closing_ || job.cancelled || !wanted(job.key)) {
        return;
    }
    const auto result = job.result.get();
    if (result == TaskOutcome::Failed || result == TaskOutcome::Impossible) {
        unavailable_.insert(job.key.index);
    }
    dirty_ = dirty_ || result == TaskOutcome::Completed || unavailable_.contains(job.key.index);
}

void WaveformTiles::updateDisplay() {
    std::vector<WaveformLease> next;
    next.reserve(view_.end - view_.first);
    ready_ = view_.span != 0;
    failed_ = !unavailable_.empty();
    for (auto index = view_.first; index < view_.end; ++index) {
        auto lease = compute_->waveformCache->acquire(tileKey(index));
        if (!lease) {
            ready_ = false;
        } else {
            next.push_back(std::move(lease));
        }
    }
    if (ready_) {
        complete_.swap(next);
        partial_.clear();
        holdPrevious_ = false;
    } else {
        partial_.swap(next);
    }
    dirty_ = false;
}

bool WaveformTiles::showingPreview() const noexcept {
    return holdPrevious_ && !ready_ && !failed_ && !complete_.empty();
}

std::span<const WaveformLease> WaveformTiles::leases() const noexcept {
    return ready_ || showingPreview() ? complete_ : partial_;
}

void WaveformTiles::beginShutdown() {
    if (!closing_) {
        closing_ = true;
        releaseSource();
        retryVisible_ = false;
    }
}

bool WaveformTiles::shutdownComplete() {
    (void)advance();
    return jobs_.empty();
}

} // namespace iqscope::app
