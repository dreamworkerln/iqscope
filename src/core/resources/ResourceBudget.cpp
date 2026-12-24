#include "iqscope/resources/ResourceBudget.hpp"

#include <algorithm>
#include <atomic>
#include <limits>
#include <mutex>
#include <utility>

namespace iqscope::resources {
namespace {

using Clock = std::chrono::steady_clock;
using Duration = std::chrono::nanoseconds;
#ifdef IQSCOPE_PROFILING
constexpr std::size_t profileCapacity = 256;
#endif

std::size_t index(MemoryCategory category) noexcept { return static_cast<std::size_t>(category); }

bool validCategory(MemoryCategory category) noexcept {
    return index(category) < index(MemoryCategory::Count);
}

bool validRequest(ReservationRequest request) noexcept {
    return request.bytes != 0 && validCategory(request.category) &&
           (request.accuracy == MemoryAccuracy::Exact || request.accuracy == MemoryAccuracy::Estimated);
}

void addCharge(CategoryUsage& usage, ReservationRequest request) noexcept {
    usage.bytes += request.bytes;
    if (request.accuracy == MemoryAccuracy::Estimated) {
        usage.estimatedBytes += request.bytes;
    }
}

void removeCharge(CategoryUsage& usage, ReservationRequest request) noexcept {
    usage.bytes -= request.bytes;
    if (request.accuracy == MemoryAccuracy::Estimated) {
        usage.estimatedBytes -= request.bytes;
    }
}

#ifdef IQSCOPE_PROFILING
struct WaitSamples {
    std::array<Duration, profileCapacity> values{};
    std::size_t count{};
    std::size_t next{};

    void add(Duration duration) noexcept {
        values[next] = duration;
        next = (next + 1) % values.size();
        count = std::min(count + 1, values.size());
    }

    // Nearest-rank percentiles. Called on a copy outside the budget mutex.
    [[nodiscard]] std::optional<LatencySummary> summarize() {
        if (count == 0) {
            return std::nullopt;
        }
        auto end = values.begin() + static_cast<std::ptrdiff_t>(count);
        std::sort(values.begin(), end);
        return LatencySummary{count, values[(count - 1) / 2], values[(95 * count + 99) / 100 - 1],
                              values[count - 1]};
    }
};
#endif

} // namespace

namespace detail {

struct BudgetState {
    explicit BudgetState(std::size_t limit) { data.limitBytes = limit; }

    std::mutex mutex;
    BudgetSnapshot data;
    std::optional<Clock::time_point> overBudgetSince;
    Duration completedOverBudget{};
#ifdef IQSCOPE_PROFILING
    std::atomic<bool> profiling{false};
    WaitSamples waits;
#endif

    [[nodiscard]] std::unique_lock<std::mutex> lock() {
#ifdef IQSCOPE_PROFILING
        if (!profiling.load(std::memory_order_relaxed)) {
            return std::unique_lock{mutex};
        }
        const auto start = Clock::now();
        std::unique_lock guard{mutex};
        if (profiling.load(std::memory_order_relaxed)) {
            waits.add(std::chrono::duration_cast<Duration>(Clock::now() - start));
        }
        return guard;
#else
        return std::unique_lock{mutex};
#endif
    }

    void updateOverBudget() noexcept {
        if (data.usedBytes > data.limitBytes) {
            if (!overBudgetSince) {
                overBudgetSince = Clock::now();
            }
        } else if (overBudgetSince) {
            completedOverBudget += std::chrono::duration_cast<Duration>(Clock::now() - *overBudgetSince);
            overBudgetSince.reset();
        }
    }

    [[nodiscard]] BudgetSnapshot copySnapshot() const noexcept {
        auto result = data;
        if (result.usedBytes > result.limitBytes) {
            result.overBudgetBytes = result.usedBytes - result.limitBytes;
        } else {
            result.availableBytes = result.limitBytes - result.usedBytes;
        }
        if (overBudgetSince) {
            result.currentOverBudgetDuration =
                std::chrono::duration_cast<Duration>(Clock::now() - *overBudgetSince);
        }
        result.overBudgetDuration = completedOverBudget + result.currentOverBudgetDuration;
        return result;
    }

    [[nodiscard]] ReservationStatus admission(ReservationRequest request) noexcept {
        ++data.counters.requests;
        if (!validRequest(request)) {
            ++data.counters.invalid;
            return ReservationStatus::InvalidRequest;
        }
        if (request.bytes > data.limitBytes) {
            ++data.counters.impossible;
            return ReservationStatus::Impossible;
        }
        if (data.usedBytes > data.limitBytes || request.bytes > data.limitBytes - data.usedBytes) {
            ++data.counters.deferred;
            return ReservationStatus::Deferred;
        }
        ++data.counters.granted;
        ++data.activeReservations;
        data.usedBytes += request.bytes;
        data.peakBytes = std::max(data.peakBytes, data.usedBytes);
        addCharge(data.categories[index(request.category)], request);
        return ReservationStatus::Granted;
    }

    void returnBytes(ReservationRequest request) noexcept {
        removeCharge(data.categories[index(request.category)], request);
        data.usedBytes -= request.bytes;
        ++data.availabilityRevision;
        updateOverBudget();
    }
};

} // namespace detail

std::optional<std::size_t> checkedByteSize(std::size_t capacity, std::size_t elementBytes) noexcept {
    if (elementBytes != 0 && capacity > std::numeric_limits<std::size_t>::max() / elementBytes) {
        return std::nullopt;
    }
    return capacity * elementBytes;
}

MemoryReservation::MemoryReservation(std::shared_ptr<detail::BudgetState> state,
                                     ReservationRequest request) noexcept
    : state_(std::move(state)), request_(request) {}

MemoryReservation::~MemoryReservation() { reset(); }

MemoryReservation::MemoryReservation(MemoryReservation&& other) noexcept
    : state_(std::move(other.state_)), request_(std::exchange(other.request_, {})) {}

MemoryReservation& MemoryReservation::operator=(MemoryReservation&& other) noexcept {
    if (this != &other) {
        reset();
        state_ = std::move(other.state_);
        request_ = std::exchange(other.request_, {});
    }
    return *this;
}

MemoryReservation::operator bool() const noexcept { return static_cast<bool>(state_); }

std::size_t MemoryReservation::bytes() const noexcept { return request_.bytes; }

MemoryCategory MemoryReservation::category() const noexcept { return request_.category; }

bool MemoryReservation::reclassify(MemoryCategory targetCategory) noexcept {
    if (!state_ || !validCategory(targetCategory)) {
        return false;
    }
    if (targetCategory != request_.category) {
        const auto guard = state_->lock();
        removeCharge(state_->data.categories[index(request_.category)], request_);
        request_.category = targetCategory;
        addCharge(state_->data.categories[index(targetCategory)], request_);
    }
    return true;
}

bool MemoryReservation::shrinkTo(std::size_t remainingBytes) noexcept {
    if (!state_ || remainingBytes > request_.bytes) {
        return false;
    }
    if (remainingBytes == 0) {
        reset();
    } else if (remainingBytes < request_.bytes) {
        const auto guard = state_->lock();
        auto returned = request_;
        returned.bytes -= remainingBytes;
        state_->returnBytes(returned);
        request_.bytes = remainingBytes;
    }
    return true;
}

void MemoryReservation::release(bool isRollback) noexcept {
    if (!state_) {
        return;
    }
    // The local owner keeps the mutex alive until AFTER the lock is released.
    auto state = std::move(state_);
    const auto guard = state->lock();
    state->returnBytes(std::exchange(request_, {}));
    --state->data.activeReservations;
    if (isRollback) {
        ++state->data.counters.rollbacks;
    }
}

void MemoryReservation::reset() noexcept { release(false); }

void MemoryReservation::rollback() noexcept { release(true); }

ResourceBudget::ResourceBudget(std::size_t limitBytes)
    : state_(std::make_shared<detail::BudgetState>(limitBytes)) {}

ReservationResult ResourceBudget::tryReserve(ReservationRequest request) {
    const auto guard = state_->lock();
    const auto status = state_->admission(request);
    if (status != ReservationStatus::Granted) {
        return {status, {}};
    }
    return {status, MemoryReservation{state_, request}};
}

void ResourceBudget::setLimit(std::size_t bytes) {
    const auto guard = state_->lock();
    if (bytes != state_->data.limitBytes) {
        state_->data.limitBytes = bytes;
        ++state_->data.counters.resizes;
        ++state_->data.availabilityRevision;
        state_->updateOverBudget();
    }
}

BudgetSnapshot ResourceBudget::snapshot() const {
    std::unique_lock guard{state_->mutex};
    auto result = state_->copySnapshot();
#ifdef IQSCOPE_PROFILING
    auto waits = state_->waits;
    guard.unlock();
    result.mutexWait = waits.summarize();
#endif
    return result;
}

std::optional<BudgetSnapshot> ResourceBudget::trySnapshot() const {
    std::unique_lock guard{state_->mutex, std::try_to_lock};
    if (!guard.owns_lock()) {
        return std::nullopt;
    }
    auto result = state_->copySnapshot();
#ifdef IQSCOPE_PROFILING
    auto waits = state_->waits;
    guard.unlock();
    result.mutexWait = waits.summarize();
#endif
    return result;
}

void ResourceBudget::setProfilingEnabled([[maybe_unused]] bool enabled) {
#ifdef IQSCOPE_PROFILING
    const std::lock_guard guard{state_->mutex};
    if (state_->profiling.exchange(enabled, std::memory_order_relaxed) != enabled) {
        state_->waits = {};
    }
#endif
}

void ResourceBudget::resetStatistics() {
    const std::lock_guard guard{state_->mutex};
    state_->data.counters = {};
    state_->data.peakBytes = state_->data.usedBytes;
    state_->completedOverBudget = {};
    if (state_->overBudgetSince) {
        state_->overBudgetSince = Clock::now();
    }
#ifdef IQSCOPE_PROFILING
    state_->waits = {};
#endif
}

} // namespace iqscope::resources
