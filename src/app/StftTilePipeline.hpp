#pragma once

#include "TaskScheduler.hpp"
#include "iqscope/fft/StftTile.hpp"

namespace iqscope::app {

namespace detail {
struct StftGeneration;
struct StftRequestControl;
struct StftInFlightState;
} // namespace detail

// Own the current logical view independently of any physical tile key.
class StftConsumer {
  public:
    StftConsumer();
    ~StftConsumer();
    StftConsumer(const StftConsumer&) = delete;
    StftConsumer& operator=(const StftConsumer&) = delete;
    void advanceGeneration();

  private:
    friend class StftTilePipeline;
    [[nodiscard]] std::shared_ptr<detail::StftGeneration> generation() const;
    mutable std::mutex mutex_;
    std::shared_ptr<detail::StftGeneration> generation_;
};

class StftRequestHandle {
  public:
    StftRequestHandle() = default;
    StftRequestHandle(StftRequestHandle&&) noexcept = default;
    StftRequestHandle& operator=(StftRequestHandle&&) noexcept = default;
    StftRequestHandle(const StftRequestHandle&) = delete;
    StftRequestHandle& operator=(const StftRequestHandle&) = delete;

    [[nodiscard]] explicit operator bool() const noexcept { return static_cast<bool>(control_); }
    [[nodiscard]] std::uint64_t id() const noexcept;
    [[nodiscard]] std::shared_future<TaskOutcome> completion() const;
    // Call at delivery/use time. Returns a miss if cancelled, superseded or evicted.
    [[nodiscard]] cache::CacheLease<fft::StftBlock> acquire() const;
    void cancel() noexcept;

  private:
    friend class StftTilePipeline;
    explicit StftRequestHandle(std::shared_ptr<detail::StftRequestControl> control)
        : control_(std::move(control)) {}
    std::shared_ptr<detail::StftRequestControl> control_;
};

struct StftTileSubmission {
    TaskSubmitStatus status{TaskSubmitStatus::Invalid};
    StftRequestHandle request;
};

struct StftRequestSnapshot {
    std::size_t activeSubscriptions{};
    std::size_t subscriptionLimit{};
    std::size_t inFlight{};
    std::size_t peakSubscriptionsPerJob{};
    std::uint64_t requests{};
    std::uint64_t cacheHits{};
    std::uint64_t newJobs{};
    std::uint64_t joined{};
    std::uint64_t coalesced{};
    std::uint64_t rejected{};
    std::uint64_t cancelledSubscriptions{};
    std::uint64_t jobStopRequests{};
    std::uint64_t cancelledJobs{};
    std::uint64_t staleDeliveries{};
    std::uint64_t stalePublications{};
    std::uint64_t priorityUpdates{};
#ifdef IQSCOPE_PROFILING
    std::optional<resources::LatencySummary> cancellationLatency;
#endif
};

class StftTilePipeline {
  public:
    explicit StftTilePipeline(resources::ResourceBudget& budget,
                              SchedulerLimits limits = defaultSchedulerLimits(),
                              std::size_t cacheBytes = resources::defaultCpuCacheBytes,
                              std::size_t subscriptionLimit = 4096);
    StftTilePipeline(std::shared_ptr<fft::StftTileCache> cache, std::shared_ptr<TaskScheduler> scheduler,
                     SchedulerLimits limits, std::size_t subscriptionLimit = 4096);
    ~StftTilePipeline();
    StftTilePipeline(const StftTilePipeline&) = delete;
    StftTilePipeline& operator=(const StftTilePipeline&) = delete;

    [[nodiscard]] bool advanceRevision(const io::SourceId& source, std::uint64_t revision);
    void removeSource(const io::SourceId& source);
    [[nodiscard]] cache::CacheLease<fft::StftBlock> acquire(const fft::StftTilePlan& plan);
    // Check the exact tile before an optional preview of the same view range.
    [[nodiscard]] cache::CacheLease<fft::StftBlock> acquireProgressive(const fft::StftTilePlan& exact,
                                                                       const fft::StftTilePlan& preview);
    [[nodiscard]] StftTileSubmission submit(std::shared_ptr<const io::IIqDataSource> source,
                                            fft::StftTilePlan plan, const StftConsumer& consumer,
                                            TaskPriority priority, std::uint64_t group);
    [[nodiscard]] TaskScheduler& scheduler() noexcept;
    [[nodiscard]] cache::CacheSnapshot cacheSnapshot() const;
    [[nodiscard]] bool contains(const fft::StftTilePlan& plan) const;
    [[nodiscard]] cache::CacheEntryObservation observe(const fft::StftTilePlan& plan);
    [[nodiscard]] StftRequestSnapshot requestSnapshot() const;

  private:
    std::shared_ptr<detail::StftInFlightState> state_;
    bool ownsScheduler_ = true;
};

} // namespace iqscope::app
