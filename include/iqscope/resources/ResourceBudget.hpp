#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>

namespace iqscope::resources {

inline constexpr std::size_t defaultManagedRamBytes = std::size_t{512} * 1024U * 1024U;
inline constexpr std::size_t defaultCpuCacheBytes = std::size_t{256} * 1024U * 1024U;
inline constexpr std::size_t defaultGpuCacheBytes = std::size_t{128} * 1024U * 1024U;
inline constexpr std::size_t defaultTilePayloadBytes = std::size_t{1024} * 1024U;

// A checked multiplication for buffer capacities, not logical element counts.
[[nodiscard]] std::optional<std::size_t> checkedByteSize(std::size_t capacity,
                                                         std::size_t elementBytes) noexcept;

enum class MemoryCategory : std::uint8_t { InFlight, Workspace, Cache, Retired, Other, Count };
// Invalid is a rejected sentinel; only Exact and Estimated are admissible.
enum class MemoryAccuracy : std::uint8_t { Exact, Estimated, Invalid };
enum class ReservationStatus : std::uint8_t { Granted, Deferred, Impossible, InvalidRequest };

struct ReservationRequest {
    std::size_t bytes{};
    MemoryCategory category{MemoryCategory::InFlight};
    MemoryAccuracy accuracy{MemoryAccuracy::Exact};
};

struct CategoryUsage {
    std::size_t bytes{};
    // Subset of bytes, not an additional charge.
    std::size_t estimatedBytes{};
};

struct ReservationCounters {
    // Attempts, including retries, NOT logical scheduler requests.
    std::uint64_t requests{};
    std::uint64_t granted{};
    std::uint64_t deferred{};
    std::uint64_t impossible{};
    std::uint64_t invalid{};
    std::uint64_t rollbacks{};
    std::uint64_t resizes{};
};

struct LatencySummary {
    std::size_t sampleCount{};
    std::chrono::nanoseconds median{};
    std::chrono::nanoseconds p95{};
    std::chrono::nanoseconds max{};
};

struct BudgetSnapshot {
    std::size_t limitBytes{};
    std::size_t usedBytes{};
    std::size_t peakBytes{};
    std::size_t availableBytes{};
    std::size_t overBudgetBytes{};
    std::size_t activeReservations{};
    std::array<CategoryUsage, static_cast<std::size_t>(MemoryCategory::Count)> categories{};
    ReservationCounters counters;
    // Changes on release, shrink and limit changes. An admission coordinator
    // can compare snapshots to re-evaluate waiting work. Not a notification.
    std::uint64_t availabilityRevision{};
    std::chrono::nanoseconds overBudgetDuration{};
    std::chrono::nanoseconds currentOverBudgetDuration{};
    // Absent until profiling has observations. Last 256 lock acquisitions.
    std::optional<LatencySummary> mutexWait;
};

namespace detail {
struct BudgetState;
}

// Move-only charge, independent of the lifetime of the ResourceBudget facade.
// A token is not itself thread-safe; distinct tokens and budget operations are.
// Owners must destroy/free their payload BEFORE releasing its charge (including
// during move assignment). Declare the reservation before the owned buffer.
class MemoryReservation {
  public:
    MemoryReservation() noexcept = default;
    ~MemoryReservation();
    MemoryReservation(MemoryReservation&& other) noexcept;
    MemoryReservation& operator=(MemoryReservation&& other) noexcept;
    MemoryReservation(const MemoryReservation&) = delete;
    MemoryReservation& operator=(const MemoryReservation&) = delete;

    [[nodiscard]] explicit operator bool() const noexcept;
    [[nodiscard]] std::size_t bytes() const noexcept;
    [[nodiscard]] MemoryCategory category() const noexcept;

    // Transfer existing charge, even while over budget. No new allocation.
    [[nodiscard]] bool reclassify(MemoryCategory targetCategory) noexcept;
    // Return unused reserved capacity or memory already freed. Never grow.
    [[nodiscard]] bool shrinkTo(std::size_t remainingBytes) noexcept;
    void reset() noexcept;
    // Explicit partial-admission/allocation rollback; release only after free.
    void rollback() noexcept;

  private:
    friend class ResourceBudget;
    MemoryReservation(std::shared_ptr<detail::BudgetState> state, ReservationRequest request) noexcept;
    void release(bool isRollback) noexcept;

    std::shared_ptr<detail::BudgetState> state_;
    ReservationRequest request_;
};

struct ReservationResult {
    ReservationStatus status{ReservationStatus::InvalidRequest};
    MemoryReservation reservation;
};

// Explicit, Qt-free owner. No waiting for capacity, eviction, worker dispatch,
// callbacks or allocations of payload under the mutex. One instance for RAM;
// an independent instance with a GPU limit can account for estimated GPU bytes.
class ResourceBudget {
  public:
    explicit ResourceBudget(std::size_t limitBytes = defaultManagedRamBytes);
    ResourceBudget(const ResourceBudget&) = delete;
    ResourceBudget& operator=(const ResourceBudget&) = delete;

    [[nodiscard]] ReservationResult tryReserve(ReservationRequest request);
    [[nodiscard]] bool owns(const MemoryReservation& reservation) const noexcept {
        return state_ == reservation.state_;
    }
    void setLimit(std::size_t bytes);
    // Blocking snapshot for non-GUI callers. GUI can skip a contended sample.
    [[nodiscard]] BudgetSnapshot snapshot() const;
    [[nodiscard]] std::optional<BudgetSnapshot> trySnapshot() const;
    // Only profile builds collect mutex timings. Other builds ignore this request.
    void setProfilingEnabled(bool enabled);
    void resetStatistics();

  private:
    std::shared_ptr<detail::BudgetState> state_;
};

} // namespace iqscope::resources
