#include "WaveformTiles.hpp"

#include <QThread>
#include <algorithm>
#include <bit>
#include <limits>

namespace iqscope::app {
namespace {

constexpr std::uint64_t pointsPerTile = 128;
constexpr std::size_t maxCacheTiles = 192;
constexpr auto maxBucket = std::bit_floor(std::numeric_limits<std::uint64_t>::max() / pointsPerTile);

} // namespace

WaveformTiles::WaveformTiles() { pool_.setMaxThreadCount(std::clamp(QThread::idealThreadCount(), 1, 4)); }

WaveformTiles::~WaveformTiles() {
    beginShutdown();
    pool_.waitForDone();
}

void WaveformTiles::setSource(std::shared_ptr<const io::IIqDataSource> source, io::SampleRange bounds) {
    for (auto& job : jobs_) {
        job.stop.request_stop();
    }
    source_ = std::move(source);
    bounds_ = bounds;
    cache_.clear();
    display_.clear();
    view_ = {};
    dirty_ = false;
    ready_ = false;
    failed_ = false;
}

void WaveformTiles::setViewport(io::SampleRange visible, std::size_t columns) {
    if (!source_ || visible.count() == 0 || columns == 0) {
        return;
    }
    const auto samplesPerColumn = 1 + (visible.count() - 1) / columns;
    const auto span = pointsPerTile * std::bit_ceil(std::min(samplesPerColumn, maxBucket));
    const Selection selection{span, (visible.first.value - bounds_.first.value) / span,
                              1 + (visible.end.value - 1 - bounds_.first.value) / span};
    if (selection == view_) {
        return;
    }
    view_ = selection;
    for (auto& job : jobs_) {
        if (!keepJob(job)) {
            job.stop.request_stop();
        }
    }
    updateDisplay();
}

bool WaveformTiles::wanted(Key key) const {
    return key.span == view_.span && key.index >= view_.first && key.index < view_.end;
}

bool WaveformTiles::keepJob(const Job& job) const {
    if (job.source != source_ || job.key.span != view_.span) {
        return false;
    }
    const auto index = job.key.index;
    const auto before = view_.first == 0 ? 0 : view_.first - 1;
    return index >= before && index <= view_.end;
}

bool WaveformTiles::advance() {
    const auto finished = [](const Job& job) {
        return job.result.wait_for(std::chrono::seconds::zero()) == std::future_status::ready;
    };
    std::erase_if(jobs_, [&](Job& job) {
        if (!finished(job)) {
            return false;
        }
        collect(job);
        return true;
    });

    if (!closing_ && view_.span != 0) {
        // The visible tiles get the available slots before neighboring tiles.
        for (auto index = view_.first; index < view_.end; ++index) {
            submit({view_.span, index});
        }
        if (view_.first > 0) {
            submit({view_.span, view_.first - 1});
        }
        if (view_.end <= (bounds_.count() - 1) / view_.span) {
            submit({view_.span, view_.end});
        }
    }

    if (!dirty_) {
        return false;
    }
    updateDisplay();
    return true;
}

void WaveformTiles::submit(Key key) {
    if (jobs_.size() >= static_cast<std::size_t>(pool_.maxThreadCount()) || cache_.contains(key) ||
        std::ranges::any_of(jobs_, [&](const Job& job) { return job.key == key && job.source == source_; })) {
        return;
    }
    const auto start = bounds_.first.value + key.index * key.span;
    const auto length = std::min(key.span, bounds_.end.value - start);
    const io::SampleRange range{{start}, {start + length}};
    Job job{key, source_, {}, {}};
    auto task = std::make_shared<std::packaged_task<io::WaveformReadResult()>>(
        [source = source_, range, stop = job.stop.get_token()] {
            return io::readWaveform(*source, range, pointsPerTile, stop);
        });
    job.result = task->get_future();
    jobs_.push_back(std::move(job));
    pool_.start([task = std::move(task)] { (*task)(); });
}

void WaveformTiles::collect(Job& job) {
    if (closing_ || job.source != source_ || job.stop.stop_requested()) {
        return;
    }
    Entry entry{{}, ++clock_};
    try {
        auto result = job.result.get();
        if (auto* points = std::get_if<std::vector<io::WaveformPoint>>(&result)) {
            entry.points = std::move(*points);
        }
    } catch (const std::exception&) {
        // An empty tile is reported as unavailable by the panel.
    }
    cache_.insert_or_assign(job.key, std::move(entry));
    dirty_ = dirty_ || wanted(job.key);
    if (cache_.size() > maxCacheTiles) {
        auto oldest = cache_.end();
        for (auto it = cache_.begin(); it != cache_.end(); ++it) {
            if (!wanted(it->first) &&
                (oldest == cache_.end() || it->second.lastUse < oldest->second.lastUse)) {
                oldest = it;
            }
        }
        if (oldest != cache_.end()) {
            cache_.erase(oldest);
        }
    }
}

void WaveformTiles::updateDisplay() {
    display_.clear();
    ready_ = view_.span != 0;
    failed_ = false;
    for (auto index = view_.first; index < view_.end; ++index) {
        const auto tile = cache_.find({view_.span, index});
        if (tile == cache_.end()) {
            ready_ = false;
            continue;
        }
        tile->second.lastUse = ++clock_;
        const auto& points = tile->second.points;
        failed_ = failed_ || points.empty();
        display_.insert(display_.end(), points.begin(), points.end());
    }
    ready_ = ready_ && !failed_;
    dirty_ = false;
}

void WaveformTiles::beginShutdown() {
    closing_ = true;
    for (auto& job : jobs_) {
        job.stop.request_stop();
    }
}

bool WaveformTiles::shutdownComplete() { return pool_.waitForDone(0); }

} // namespace iqscope::app
