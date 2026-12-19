#pragma once

#include "TaskScheduler.hpp"
#include "iqscope/fft/StftTile.hpp"

namespace iqscope::app {

struct StftTileSubmission {
    cache::CacheLease<fft::StftBlock> cached;
    TaskSubmission scheduled;
};

// Session/application owner. Scheduler jobs share this cache, not a viewport.
class StftTilePipeline {
  public:
    explicit StftTilePipeline(resources::ResourceBudget& budget,
                              SchedulerLimits limits = defaultSchedulerLimits(),
                              std::size_t cacheBytes = resources::defaultCpuCacheBytes);

    [[nodiscard]] bool advanceRevision(const io::SourceId& source, std::uint64_t revision);
    void removeSource(const io::SourceId& source);
    [[nodiscard]] cache::CacheLease<fft::StftBlock> acquire(const fft::StftTilePlan& plan);

    [[nodiscard]] StftTileSubmission submit(std::shared_ptr<const io::IIqDataSource> source,
                                            fft::StftTilePlan plan, TaskPriority priority,
                                            std::uint64_t group);
    [[nodiscard]] TaskScheduler& scheduler() noexcept { return scheduler_; }
    [[nodiscard]] cache::CacheSnapshot cacheSnapshot() const { return cache_->snapshot(); }

  private:
    std::shared_ptr<fft::StftTileCache> cache_;
    TaskScheduler scheduler_;
};

} // namespace iqscope::app
