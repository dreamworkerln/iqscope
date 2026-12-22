#include "StftPrefetch.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace iqscope::app {
namespace {

bool sameTile(const fft::StftTilePlan& a, const fft::StftTilePlan& b) {
    return a.key() == b.key() && a.request().frames == b.request().frames;
}

std::vector<fft::StftTilePlan> neighbors(const io::SourceSnapshot& source, const StftPrefetchViewport& view,
                                         std::size_t depth) {
    const auto shift = (depth + 1) / 2;
    auto left = depth;
    auto right = depth;
    if (view.corridor) {
        const auto first = std::min(view.firstVisibleTile, view.corridor->first);
        const auto end = std::max(view.endVisibleTile, view.corridor->end);
        left = std::min<std::uint64_t>(view.firstVisibleTile - first, depth);
        right = std::min<std::uint64_t>(end - view.endVisibleTile, depth);
    } else if (view.direction == StftPan::Forward) {
        left -= shift;
        right += shift;
    } else if (view.direction == StftPan::Backward) {
        left += shift;
        right -= shift;
    }

    std::vector<fft::StftTilePlan> plans;
    plans.reserve(left + right);
    const auto add = [&](std::uint64_t index) {
        if (auto plan = fft::planStftTile(source, view.segment, view.revision, view.settings, index)) {
            plans.push_back(std::move(*plan));
        }
    };
    for (std::size_t offset = 0; offset < std::max(left, right); ++offset) {
        if (offset < right && offset <= std::numeric_limits<std::uint64_t>::max() - view.endVisibleTile) {
            add(view.endVisibleTile + offset);
        }
        if (offset < left && offset < view.firstVisibleTile) {
            add(view.firstVisibleTile - 1 - offset);
        }
    }
    return plans;
}

} // namespace

std::optional<std::uint8_t> chooseStftLod(std::uint64_t visibleFrames, std::size_t timePixels,
                                          std::optional<std::uint8_t> previous) noexcept {
    if (visibleFrames == 0 || timePixels == 0) {
        return std::nullopt;
    }
    const auto ratio = static_cast<long double>(visibleFrames) / static_cast<long double>(timePixels);
    if (previous && *previous <= fft::maxSparseStftLod) {
        const auto lastRatio = static_cast<long double>(fft::stftFramesPerAggregate(*previous));
        if (ratio >= 0.9L * lastRatio && ratio < 2.2L * lastRatio) {
            return previous;
        }
    }
    return static_cast<std::uint8_t>(
        std::clamp(std::floor(std::log2(ratio)), 0.0L, static_cast<long double>(fft::maxSparseStftLod)));
}

StftPrefetch::StftPrefetch(StftTilePipeline& pipeline, const resources::ResourceBudget& budget)
    : pipeline_(pipeline), budget_(budget) {}

void StftPrefetch::refresh() {
    std::erase_if(ready_, [&](const auto& entry) {
        const auto state = entry.observation->load(std::memory_order_relaxed);
        if (state == cache::CacheEntryState::Evicted) {
            ++stats_.evictedUnused;
        }
        return state != cache::CacheEntryState::Present;
    });
    std::erase_if(pending_, [&](const Pending& entry) {
        const auto done = entry.handle.completion();
        if (done.wait_for(std::chrono::seconds::zero()) != std::future_status::ready) {
            return false;
        }
        switch (done.get()) {
        case TaskOutcome::Completed:
            ++stats_.completed;
            if (entry.used) {
                ++stats_.used;
            } else if (auto observation = pipeline_.observe(entry.plan)) {
                if (ready_.size() == 4 * maxDepth) {
                    ready_.erase(ready_.begin());
                }
                ready_.push_back({entry.plan, std::move(observation)});
            }
            break;
        case TaskOutcome::Cancelled:
            ++stats_.cancelled;
            break;
        default:
            ++stats_.dropped;
            break;
        }
        return true;
    });
}

std::vector<fft::StftTilePlan> StftPrefetch::update(std::uint64_t group,
                                                    const std::shared_ptr<const io::IIqDataSource>& source,
                                                    const StftPrefetchViewport& view, std::size_t depth) {
    refresh();
    if (!source || view.firstVisibleTile >= view.endVisibleTile || depth == 0) {
        clear();
        return {};
    }
    auto desired = neighbors(source->snapshot(), view, view.corridor ? maxDepth : std::min(depth, maxDepth));
    const auto scheduler = pipeline_.scheduler().snapshot();
    if (scheduler.waitingForMemory != 0 || scheduler.waitingForContext != 0 ||
        budget_.snapshot().availableBytes == 0) {
        clear();
        stats_.paused = true;
        return desired;
    }

    stats_.paused = false;
    std::erase_if(pending_, [&](Pending& entry) {
        const auto needed =
            std::ranges::any_of(desired, [&](const auto& plan) { return sameTile(entry.plan, plan); });
        if (!needed) {
            entry.handle.cancel();
            ++stats_.cancelled;
        }
        return !needed;
    });

    auto available = budget_.snapshot().availableBytes;
    for (const auto& plan : desired) {
        if (std::ranges::any_of(pending_, [&](const auto& entry) { return sameTile(entry.plan, plan); }) ||
            pipeline_.contains(plan)) {
            continue;
        }
        if (plan.reservationBytes() > available ||
            plan.workspaceBytes() > available - plan.reservationBytes()) {
            stats_.paused = true;
            continue;
        }
        auto submission = pipeline_.submit(source, plan, consumer_, TaskPriority::Prefetch, group);
        if (submission.status != TaskSubmitStatus::Accepted) {
            ++stats_.dropped;
            continue;
        }
        available -= plan.reservationBytes() + plan.workspaceBytes();
        pending_.push_back({plan, std::move(submission.request)});
        ++stats_.submitted;
    }
    return desired;
}

void StftPrefetch::markUsed(const fft::StftTilePlan& plan) {
    for (auto& pending : pending_) {
        if (sameTile(pending.plan, plan)) {
            pending.used = true;
        }
    }
    refresh();
    const auto used = std::erase_if(ready_, [&](const auto& entry) { return sameTile(entry.plan, plan); });
    stats_.used += used;
}

void StftPrefetch::clear() {
    refresh();
    stats_.cancelled += pending_.size();
    pending_.clear();
    stats_.paused = false;
}

StftPrefetchSnapshot StftPrefetch::snapshot() {
    refresh();
    stats_.active = pending_.size();
    stats_.pendingEvaluation = ready_.size();
    return stats_;
}

} // namespace iqscope::app
