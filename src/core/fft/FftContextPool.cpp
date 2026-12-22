#include "iqscope/fft/FftContextPool.hpp"

#include <algorithm>
#include <limits>
#include <mutex>
#include <stdexcept>
#include <unordered_map>
#include <utility>
#include <vector>

namespace iqscope::fft {
namespace {

using Clock = std::chrono::steady_clock;
using resources::MemoryAccuracy;
using resources::MemoryCategory;
using resources::MemoryReservation;
using resources::ReservationStatus;

FftCheckoutStatus checkoutStatus(ReservationStatus status) {
    switch (status) {
    case ReservationStatus::Granted:
        return FftCheckoutStatus::Granted;
    case ReservationStatus::Deferred:
        return FftCheckoutStatus::Deferred;
    case ReservationStatus::Impossible:
        return FftCheckoutStatus::Impossible;
    case ReservationStatus::InvalidRequest:
        return FftCheckoutStatus::Invalid;
    }
    return FftCheckoutStatus::Invalid;
}

} // namespace

namespace detail {

struct PlanCharge {
    MemoryReservation reservation;
};

struct FftPoolEntry {
    std::size_t size{};
    std::shared_ptr<PlanCharge> plan;
    MemoryReservation buffers;
    std::unique_ptr<FftContext> context;
    Clock::time_point idleSince{};
};

struct FftPoolState {
    std::mutex mutex;
    FftPlanManager manager;
    std::vector<std::unique_ptr<FftPoolEntry>> idle;
    std::unordered_map<std::size_t, std::weak_ptr<PlanCharge>> plans;
    FftPoolSnapshot counters;
    bool closed = false;

    std::unique_ptr<FftPoolEntry> evictOldest() {
        auto value = std::move(idle.front());
        idle.erase(idle.begin());
        ++counters.evicted;
        return value;
    }

    std::unique_ptr<FftPoolEntry> takeIdle(std::size_t size) {
        const auto match = std::find_if(idle.rbegin(), idle.rend(),
                                        [size](const auto& entry) { return entry->size == size; });
        if (match == idle.rend()) {
            return {};
        }
        auto entry = std::move(*match);
        idle.erase(std::next(match).base());
        ++counters.reused;
        return entry;
    }
};

} // namespace detail

std::optional<FftWorkspaceCharge> fftWorkspaceCharge(std::size_t size) noexcept {
    if (size == 0 || size > static_cast<std::size_t>(std::numeric_limits<int>::max())) {
        return std::nullopt;
    }
    const auto buffers = resources::checkedByteSize(size, 2 * sizeof(std::complex<float>));
    constexpr std::size_t overhead = std::size_t{64} * 1024;
    if (!buffers || *buffers > (std::numeric_limits<std::size_t>::max() - overhead) / 2) {
        return std::nullopt;
    }
    return FftWorkspaceCharge{*buffers, overhead + *buffers / 2};
}

FftContextLease::FftContextLease() noexcept = default;
FftContextLease::FftContextLease(std::shared_ptr<detail::FftPoolState> state,
                                 std::unique_ptr<detail::FftPoolEntry> entry) noexcept
    : state_(std::move(state)), entry_(std::move(entry)) {}
FftContextLease::~FftContextLease() { reset(); }
FftContextLease::FftContextLease(FftContextLease&&) noexcept = default;

FftContextLease& FftContextLease::operator=(FftContextLease&& other) noexcept {
    if (this != &other) {
        reset();
        state_ = std::move(other.state_);
        entry_ = std::move(other.entry_);
    }
    return *this;
}

FftContext& FftContextLease::context() {
    if (!entry_) {
        throw std::logic_error("No FFT context reserved");
    }
    if (!entry_->context) {
        entry_->context =
            std::make_unique<FftContext>(state_->manager, entry_->size, entry_->buffers.bytes());
    }
    return *entry_->context;
}

void FftContextLease::reset() noexcept {
    auto entry = std::move(entry_);
    auto state = std::move(state_);
    if (!entry) {
        return;
    }
    {
        const std::scoped_lock lock(state->mutex);
        --state->counters.active;
        state->counters.activeBufferBytes -= entry->buffers.bytes();
        if (entry->context && !state->closed &&
            state->idle.size() + state->counters.active < state->counters.limit) {
            entry->idleSince = Clock::now();
            state->idle.push_back(std::move(entry)); // Capacity is set with the limit.
        }
    }
}

FftContextPool::FftContextPool(resources::ResourceBudget& budget, std::size_t limit)
    : budget_(budget), state_(std::make_shared<detail::FftPoolState>()) {
    setLimit(limit);
}

FftContextPool::~FftContextPool() {
    std::vector<std::unique_ptr<detail::FftPoolEntry>> detached;
    const std::scoped_lock lock(state_->mutex);
    state_->closed = true;
    detached.swap(state_->idle);
}

namespace {

struct NewEntry {
    FftCheckoutStatus status;
    std::unique_ptr<detail::FftPoolEntry> entry;
};

NewEntry reserveEntry(resources::ResourceBudget& budget, detail::FftPoolState& state, std::size_t size,
                      FftWorkspaceCharge charge) {
    if (charge.bufferBytes + charge.estimatedPlanBytes > budget.snapshot().limitBytes) {
        return {FftCheckoutStatus::Impossible, {}};
    }
    std::erase_if(state.plans, [](const auto& item) { return item.second.expired(); });
    auto& weakPlan = state.plans[size];
    auto plan = weakPlan.lock();
    auto buffers = budget.tryReserve({charge.bufferBytes, MemoryCategory::Workspace, MemoryAccuracy::Exact});
    if (buffers.status != ReservationStatus::Granted) {
        return {checkoutStatus(buffers.status), {}};
    }
    if (!plan) {
        auto reserve = budget.tryReserve(
            {charge.estimatedPlanBytes, MemoryCategory::Workspace, MemoryAccuracy::Estimated});
        if (reserve.status != ReservationStatus::Granted) {
            buffers.reservation.rollback();
            return {checkoutStatus(reserve.status), {}};
        }
        plan = std::make_shared<detail::PlanCharge>();
        plan->reservation = std::move(reserve.reservation);
        weakPlan = plan;
    }
    auto entry = std::make_unique<detail::FftPoolEntry>();
    entry->size = size;
    entry->buffers = std::move(buffers.reservation);
    entry->plan = std::move(plan);
    return {FftCheckoutStatus::Granted, std::move(entry)};
}

} // namespace

FftCheckoutResult FftContextPool::checkout(std::size_t size) {
    const auto charge = fftWorkspaceCharge(size);
    if (!charge) {
        return {FftCheckoutStatus::Invalid, {}};
    }
    while (true) {
        std::unique_ptr<detail::FftPoolEntry> discard;
        {
            const std::scoped_lock lock(state_->mutex);
            auto& counters = state_->counters;
            if (state_->closed || counters.active >= counters.limit) {
                return {FftCheckoutStatus::NoSlot, {}};
            }
            auto entry = state_->takeIdle(size);
            if (!entry && state_->idle.size() + counters.active < counters.limit) {
                auto fresh = reserveEntry(budget_, *state_, size, *charge);
                if (fresh.status != FftCheckoutStatus::Deferred && !fresh.entry) {
                    return {fresh.status, {}};
                }
                entry = std::move(fresh.entry);
            }
            if (entry) {
                ++counters.active;
                ++counters.checkouts;
                counters.activeBufferBytes += entry->buffers.bytes();
                return {FftCheckoutStatus::Granted, FftContextLease(state_, std::move(entry))};
            }
            if (state_->idle.empty()) {
                return {FftCheckoutStatus::Deferred, {}};
            }
            discard = state_->evictOldest();
        }
    }
}

void FftContextPool::setLimit(std::size_t limit) {
    std::vector<std::unique_ptr<detail::FftPoolEntry>> detached;
    const std::scoped_lock lock(state_->mutex);
    state_->idle.reserve(limit);
    const auto allowedIdle = limit - std::min(state_->counters.active, limit);
    detached.reserve(state_->idle.size() - std::min(state_->idle.size(), allowedIdle));
    state_->counters.limit = limit;
    while (state_->idle.size() > allowedIdle) {
        detached.push_back(state_->evictOldest());
    }
}

std::size_t FftContextPool::evictIdle(std::size_t requestedBytes) {
    std::size_t freed = 0;
    while (freed < requestedBytes) {
        std::unique_ptr<detail::FftPoolEntry> discard;
        {
            const std::scoped_lock lock(state_->mutex);
            if (state_->idle.empty()) {
                break;
            }
            discard = state_->evictOldest();
        }
        freed += discard->buffers.bytes();
    }
    return freed;
}

void FftContextPool::evictIdleOlderThan(Clock::duration age) {
    const auto before = Clock::now() - age;
    std::vector<std::unique_ptr<detail::FftPoolEntry>> detached;
    const std::scoped_lock lock(state_->mutex);
    detached.reserve(state_->idle.size());
    while (!state_->idle.empty() && state_->idle.front()->idleSince <= before) {
        detached.push_back(state_->evictOldest());
    }
}

FftPoolSnapshot FftContextPool::snapshot() const {
    const std::scoped_lock lock(state_->mutex);
    auto result = state_->counters;
    result.idle = state_->idle.size();
    for (const auto& entry : state_->idle) {
        result.idleBufferBytes += entry->buffers.bytes();
    }
    for (const auto& [size, weakPlan] : state_->plans) {
        (void)size;
        if (const auto plan = weakPlan.lock()) {
            ++result.reservedPlanSizes;
            result.estimatedPlanBytes += plan->reservation.bytes();
        }
    }
    return result;
}

} // namespace iqscope::fft
