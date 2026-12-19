#include "StftTilePipeline.hpp"

namespace iqscope::app {
namespace {

TaskOutcome computeTile(const io::IIqDataSource& source, fft::StftTileCache& cache,
                        const fft::StftTilePlan& plan, TaskResources& resources, std::stop_token stop) {
    if (cache.acquire(plan)) {
        return TaskOutcome::Completed;
    }
    auto& context = resources.fft.context();
    const auto& key = plan.key();
    const fft::Window window(key.window, key.fftSize, key.fftSize * sizeof(float));
    auto result = fft::StftEngine::compute(source, plan.request(), context, window, stop);
    auto* block = std::get_if<fft::StftBlock>(&result);
    if (!block) {
        return std::get<io::ReadError>(result) == io::ReadError::Cancelled ? TaskOutcome::Cancelled
                                                                           : TaskOutcome::Failed;
    }
    if (stop.stop_requested()) {
        return TaskOutcome::Cancelled;
    }
    auto tile = std::make_unique<fft::StftBlock>(std::move(*block));
    cache::CachePayload<fft::StftBlock> payload(std::move(resources.result), std::move(tile));
    switch (cache.publish(plan, payload)) {
    case cache::CachePublishResult::Published:
    case cache::CachePublishResult::Duplicate:
        return TaskOutcome::Completed;
    case cache::CachePublishResult::Stale:
        return TaskOutcome::Cancelled;
    case cache::CachePublishResult::TooLarge:
        return TaskOutcome::Impossible;
    case cache::CachePublishResult::Deferred:
        return TaskOutcome::Deferred;
    case cache::CachePublishResult::Invalid:
        return TaskOutcome::Failed;
    }
    return TaskOutcome::Failed;
}

} // namespace

StftTilePipeline::StftTilePipeline(resources::ResourceBudget& budget, SchedulerLimits limits,
                                   std::size_t cacheBytes)
    : cache_(std::make_shared<fft::StftTileCache>(budget, cacheBytes)),
      scheduler_(budget, limits, [cache = cache_](std::size_t bytes) { return cache->evictBytes(bytes); }) {}

bool StftTilePipeline::advanceRevision(const io::SourceId& source, std::uint64_t revision) {
    const auto advanced = cache_->advanceRevision(source, revision);
    scheduler_.notifyResourcesChanged();
    return advanced;
}

void StftTilePipeline::removeSource(const io::SourceId& source) {
    cache_->removeSource(source);
    scheduler_.notifyResourcesChanged();
}

cache::CacheLease<fft::StftBlock> StftTilePipeline::acquire(const fft::StftTilePlan& plan) {
    return cache_->acquire(plan);
}

StftTileSubmission StftTilePipeline::submit(std::shared_ptr<const io::IIqDataSource> source,
                                            fft::StftTilePlan plan, TaskPriority priority,
                                            std::uint64_t group) {
    if (!source) {
        return {{}, {TaskSubmitStatus::Invalid, 0, {}}};
    }
    if (auto lease = cache_->acquire(plan)) {
        return {std::move(lease), {TaskSubmitStatus::Accepted, 0, {}}};
    }
    const auto resultBytes = plan.reservationBytes();
    const auto workspaceBytes = plan.workspaceBytes();
    const auto fftSize = plan.key().fftSize;
    auto work = [source = std::move(source), cache = cache_, plan = std::move(plan)](TaskResources& resources,
                                                                                     std::stop_token stop) {
        return computeTile(*source, *cache, plan, resources, stop);
    };
    return {{},
            scheduler_.submit({priority, group, resultBytes, workspaceBytes, fftSize, std::move(work),
                               resources::MemoryAccuracy::Estimated})};
}

} // namespace iqscope::app
