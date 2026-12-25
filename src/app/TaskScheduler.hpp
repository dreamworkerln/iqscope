#pragma once

#include "iqscope/fft/FftContextPool.hpp"

#include <array>
#include <cstdint>
#include <functional>
#include <future>
#include <stop_token>

namespace iqscope::app {

enum class TaskPriority : std::uint8_t { Interactive, Visible, Prefetch, Background };
enum class TaskOutcome : std::uint8_t { Completed, Cancelled, Failed, Impossible, Deferred };
enum class TaskKind : std::uint8_t { Generic, StftTile };
enum class TaskSubmitStatus : std::uint8_t { Accepted, Overload, Dropped, Backpressure, Invalid, Closed };

struct SchedulerLimits {
    int workers{}; // Use defaultSchedulerLimits() to size to the available CPUs.
    std::array<std::size_t, 4> waiting{32, 128, 64, 32};
    std::size_t totalWaiting = 256;
};

[[nodiscard]] SchedulerLimits defaultSchedulerLimits();

struct TaskResources {
    resources::MemoryReservation result;
    resources::MemoryReservation workspace;
    fft::FftContextLease fft;
};

struct TaskRequest {
    TaskPriority priority;
    std::uint64_t group;
    std::size_t resultBytes{};
    std::size_t workspaceBytes{};
    std::size_t fftSize{}; // Zero for a job that does not require an FFT context.
    std::function<TaskOutcome(TaskResources&, std::stop_token)> work;
    resources::MemoryAccuracy resultAccuracy{resources::MemoryAccuracy::Exact};
    TaskKind kind{TaskKind::Generic};
    std::function<void(TaskOutcome)> onCompleted{};
};

struct TaskSubmission {
    TaskSubmitStatus status{TaskSubmitStatus::Invalid};
    std::uint64_t id{};
    std::future<TaskOutcome> completion;
};

struct SchedulerSnapshot {
    std::array<std::size_t, 4> queued{};
#ifdef IQSCOPE_PROFILING
    std::array<std::optional<resources::LatencySummary>, 4> queueWait;
    std::array<std::optional<resources::LatencySummary>, 2> execution;
    std::chrono::nanoseconds maxCurrentWait{};
#endif
    std::size_t ready{};
    std::size_t waitingForMemory{};
    std::size_t waitingForContext{};
    std::size_t running{};
    std::size_t peakQueued{};
    int capacity{};
    std::uint64_t submitted{};
    std::uint64_t completed{};
    std::uint64_t cancelled{};
    std::uint64_t failed{};
    std::uint64_t impossible{};
    std::uint64_t deferred{};
    std::uint64_t droppedPrefetch{};
    std::uint64_t rejected{};
    std::uint64_t promotions{};
};

class TaskScheduler {
  public:
    using Reclaim = std::function<std::size_t(std::size_t)>;
    explicit TaskScheduler(resources::ResourceBudget& budget,
                           SchedulerLimits limits = defaultSchedulerLimits(), Reclaim reclaim = {});
    ~TaskScheduler();
    TaskScheduler(const TaskScheduler&) = delete;
    TaskScheduler& operator=(const TaskScheduler&) = delete;

    [[nodiscard]] TaskSubmission submit(TaskRequest request);
    [[nodiscard]] bool cancel(std::uint64_t id);
    struct PriorityUpdate {
        TaskPriority priority;
        std::uint64_t group;
        std::uint64_t version;
    };
    void reprioritize(std::uint64_t id, PriorityUpdate update);
    void shutdown();
    void setLimits(const SchedulerLimits& limits);
    // Session owners call this after external reservations/leases are released.
    void notifyResourcesChanged();
    [[nodiscard]] SchedulerSnapshot snapshot() const;
    [[nodiscard]] fft::FftPoolSnapshot fftSnapshot() const;

  private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace iqscope::app
