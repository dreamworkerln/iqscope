#pragma once

#include "iqscope/fft/FftContext.hpp"
#include "iqscope/resources/ResourceBudget.hpp"

#include <chrono>
#include <cstdint>

namespace iqscope::fft {

namespace detail {
struct FftPoolState;
struct FftPoolEntry;
} // namespace detail

enum class FftCheckoutStatus : std::uint8_t { Granted, NoSlot, Deferred, Impossible, Invalid };

class FftContextLease {
  public:
    FftContextLease() noexcept;
    ~FftContextLease();
    FftContextLease(FftContextLease&&) noexcept;
    FftContextLease& operator=(FftContextLease&& other) noexcept;
    FftContextLease(const FftContextLease&) = delete;
    FftContextLease& operator=(const FftContextLease&) = delete;

    [[nodiscard]] explicit operator bool() const noexcept { return static_cast<bool>(entry_); }
    // A fresh lease reserves capacity but creates FFTW buffers/plan only here.
    // Materialize on a worker; context access is exclusive to this lease.
    [[nodiscard]] FftContext& context();
    void reset() noexcept;

  private:
    friend class FftContextPool;
    FftContextLease(std::shared_ptr<detail::FftPoolState> state,
                    std::unique_ptr<detail::FftPoolEntry> entry) noexcept;

    std::shared_ptr<detail::FftPoolState> state_;
    std::unique_ptr<detail::FftPoolEntry> entry_;
};

struct FftCheckoutResult {
    FftCheckoutStatus status{FftCheckoutStatus::Invalid};
    FftContextLease lease;
};

struct FftPoolSnapshot {
    std::size_t limit{};
    std::size_t active{};
    std::size_t idle{};
    std::size_t activeBufferBytes{};
    std::size_t idleBufferBytes{};
    std::size_t reservedPlanSizes{};
    std::size_t estimatedPlanBytes{};
    std::uint64_t checkouts{};
    std::uint64_t reused{};
    std::uint64_t evicted{};
};

struct FftWorkspaceCharge {
    std::size_t bufferBytes;
    std::size_t estimatedPlanBytes;
};

// Estimate opaque FFTW plan storage separately from exact workspace buffers.
[[nodiscard]] std::optional<FftWorkspaceCharge> fftWorkspaceCharge(std::size_t size) noexcept;

class FftContextPool {
  public:
    FftContextPool(resources::ResourceBudget& budget, std::size_t limit);
    ~FftContextPool();
    FftContextPool(const FftContextPool&) = delete;
    FftContextPool& operator=(const FftContextPool&) = delete;

    // Admission does not wait for a free slot or reserve. Calls that can evict
    // idle contexts (or release an active lease) belong off the GUI thread.
    [[nodiscard]] FftCheckoutResult checkout(std::size_t size);
    void setLimit(std::size_t limit);
    [[nodiscard]] std::size_t evictIdle(std::size_t requestedBytes);
    void evictIdleOlderThan(std::chrono::steady_clock::duration age);
    [[nodiscard]] FftPoolSnapshot snapshot() const;

  private:
    resources::ResourceBudget& budget_;
    std::shared_ptr<detail::FftPoolState> state_;
};

} // namespace iqscope::fft
