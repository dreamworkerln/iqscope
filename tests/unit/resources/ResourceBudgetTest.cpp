#include "iqscope/resources/ResourceBudget.hpp"

#include <gtest/gtest.h>

#include <array>
#include <atomic>
#include <barrier>
#include <limits>
#include <new>
#include <numeric>
#include <thread>
#include <type_traits>
#include <utility>

namespace iqscope::resources {
namespace {

constexpr auto cacheIndex = static_cast<std::size_t>(MemoryCategory::Cache);
constexpr auto inFlightIndex = static_cast<std::size_t>(MemoryCategory::InFlight);
constexpr auto workspaceIndex = static_cast<std::size_t>(MemoryCategory::Workspace);
constexpr auto retiredIndex = static_cast<std::size_t>(MemoryCategory::Retired);

static_assert(!std::is_copy_constructible_v<MemoryReservation>);
static_assert(!std::is_copy_assignable_v<MemoryReservation>);
static_assert(std::is_nothrow_move_constructible_v<MemoryReservation>);
static_assert(std::is_nothrow_move_assignable_v<MemoryReservation>);

TEST(ResourceBudgetTest, DefaultsAndIndependentGpuBudget) {
    ResourceBudget ram;
    ResourceBudget gpu(defaultGpuCacheBytes);
    const auto snapshot = ram.snapshot();
    EXPECT_EQ(snapshot.limitBytes, 512U * 1024U * 1024U);
    EXPECT_EQ(snapshot.availableBytes, snapshot.limitBytes);
    EXPECT_EQ(snapshot.usedBytes, 0U);
    EXPECT_FALSE(snapshot.mutexWait.has_value());
    auto texture = gpu.tryReserve({4096, MemoryCategory::Cache, MemoryAccuracy::Estimated});
    ASSERT_EQ(texture.status, ReservationStatus::Granted);
    EXPECT_EQ(gpu.snapshot().usedBytes, 4096U);
    EXPECT_EQ(ram.snapshot().usedBytes, 0U);
}

TEST(ResourceBudgetTest, CheckedByteSizeRejectsOverflow) {
    const auto max = std::numeric_limits<std::size_t>::max();
    EXPECT_EQ(checkedByteSize(20, 8), 160U);
    EXPECT_EQ(checkedByteSize(max, 1), max);
    EXPECT_EQ(checkedByteSize(max, 0), 0U);
    EXPECT_FALSE(checkedByteSize(max / 8 + 1, 8).has_value());
}

TEST(ResourceBudgetTest, DistinguishesTemporaryAndImpossibleRequests) {
    ResourceBudget budget(100);
    auto first = budget.tryReserve({80});
    ASSERT_EQ(first.status, ReservationStatus::Granted);
    EXPECT_EQ(budget.tryReserve({21}).status, ReservationStatus::Deferred);
    EXPECT_EQ(budget.tryReserve({101}).status, ReservationStatus::Impossible);
    EXPECT_EQ(budget.tryReserve({0}).status, ReservationStatus::InvalidRequest);
    EXPECT_EQ(budget.tryReserve({1, MemoryCategory::Count}).status, ReservationStatus::InvalidRequest);
    EXPECT_EQ(budget.tryReserve({1, MemoryCategory::Cache, MemoryAccuracy::Invalid}).status,
              ReservationStatus::InvalidRequest);
    auto last = budget.tryReserve({20});
    ASSERT_EQ(last.status, ReservationStatus::Granted);
    const auto snapshot = budget.snapshot();
    EXPECT_EQ(snapshot.usedBytes, 100U);
    EXPECT_EQ(snapshot.availableBytes, 0U);
    EXPECT_EQ(snapshot.counters.requests, 7U);
    EXPECT_EQ(snapshot.counters.granted, 2U);
    EXPECT_EQ(snapshot.counters.deferred, 1U);
    EXPECT_EQ(snapshot.counters.impossible, 1U);
    EXPECT_EQ(snapshot.counters.invalid, 3U);
    EXPECT_EQ(snapshot.activeReservations, 2U);
}

TEST(ResourceBudgetTest, CapacityLimitCannotOverflow) {
    const auto max = std::numeric_limits<std::size_t>::max();
    ResourceBudget budget(max);
    auto huge = budget.tryReserve({max - 1});
    ASSERT_EQ(huge.status, ReservationStatus::Granted);
    EXPECT_EQ(budget.tryReserve({2}).status, ReservationStatus::Deferred);
    auto last = budget.tryReserve({1});
    ASSERT_EQ(last.status, ReservationStatus::Granted);
    EXPECT_EQ(budget.snapshot().usedBytes, max);
    huge.reservation.reset();
    EXPECT_EQ(budget.snapshot().usedBytes, 1U);
}

TEST(ResourceBudgetTest, MoveOnlyTokenReleasesExactlyOnce) {
    ResourceBudget budget(100);
    auto first = budget.tryReserve({60});
    auto second = budget.tryReserve({40});
    ASSERT_EQ(first.status, ReservationStatus::Granted);
    ASSERT_EQ(second.status, ReservationStatus::Granted);
    MemoryReservation moved(std::move(first.reservation));
    EXPECT_FALSE(first.reservation);
    EXPECT_EQ(first.reservation.bytes(), 0U);
    EXPECT_EQ(budget.snapshot().usedBytes, 100U);
    // Move assignment releases the reservation currently held by moved.
    // cppcheck-suppress redundantInitialization
    moved = std::move(second.reservation);
    EXPECT_FALSE(second.reservation);
    EXPECT_EQ(moved.bytes(), 40U);
    EXPECT_EQ(budget.snapshot().usedBytes, 40U);
    moved.reset();
    moved.reset();
    EXPECT_EQ(budget.snapshot().usedBytes, 0U);
    EXPECT_EQ(budget.snapshot().activeReservations, 0U);
}

TEST(ResourceBudgetTest, TokenOutlivesBudgetFacade) {
    MemoryReservation token;
    {
        ResourceBudget budget(16);
        auto result = budget.tryReserve({16});
        ASSERT_EQ(result.status, ReservationStatus::Granted);
        token = std::move(result.reservation);
    }
    EXPECT_EQ(token.bytes(), 16U);
    EXPECT_TRUE(token.reclassify(MemoryCategory::Retired));
    token.reset();
    EXPECT_FALSE(token);
}

TEST(ResourceBudgetTest, ReclassifiesChargeWithoutDoubleCounting) {
    ResourceBudget budget(100);
    auto data = budget.tryReserve({60});
    auto metadata = budget.tryReserve({10, MemoryCategory::InFlight, MemoryAccuracy::Estimated});
    auto workspace = budget.tryReserve({30, MemoryCategory::Workspace});
    ASSERT_EQ(data.status, ReservationStatus::Granted);
    ASSERT_EQ(metadata.status, ReservationStatus::Granted);
    ASSERT_EQ(workspace.status, ReservationStatus::Granted);
    EXPECT_TRUE(data.reservation.reclassify(MemoryCategory::Cache));
    EXPECT_TRUE(metadata.reservation.reclassify(MemoryCategory::Cache));
    auto stats = budget.snapshot();
    EXPECT_EQ(stats.usedBytes, 100U);
    EXPECT_EQ(stats.categories[inFlightIndex].bytes, 0U);
    EXPECT_EQ(stats.categories[cacheIndex].bytes, 70U);
    EXPECT_EQ(stats.categories[cacheIndex].estimatedBytes, 10U);
    EXPECT_EQ(stats.categories[workspaceIndex].bytes, 30U);
    budget.setLimit(20);
    EXPECT_TRUE(data.reservation.reclassify(MemoryCategory::Retired));
    EXPECT_TRUE(metadata.reservation.reclassify(MemoryCategory::Retired));
    EXPECT_FALSE(data.reservation.reclassify(MemoryCategory::Count));
    stats = budget.snapshot();
    EXPECT_EQ(stats.usedBytes, 100U);
    EXPECT_EQ(stats.categories[retiredIndex].bytes, 70U);
    EXPECT_EQ(stats.categories[retiredIndex].estimatedBytes, 10U);
    EXPECT_EQ(stats.categories[cacheIndex].bytes, 0U);
    EXPECT_EQ(stats.counters.granted, 3U);
}

TEST(ResourceBudgetTest, HotShrinkPreservesChargesAndBlocksGrowth) {
    ResourceBudget budget(100);
    auto first = budget.tryReserve({70});
    auto second = budget.tryReserve({30});
    ASSERT_EQ(first.status, ReservationStatus::Granted);
    ASSERT_EQ(second.status, ReservationStatus::Granted);
    budget.setLimit(40);
    auto snapshot = budget.snapshot();
    EXPECT_EQ(snapshot.usedBytes, 100U);
    EXPECT_EQ(snapshot.availableBytes, 0U);
    EXPECT_EQ(snapshot.overBudgetBytes, 60U);
    EXPECT_EQ(snapshot.peakBytes, 100U);
    EXPECT_EQ(budget.tryReserve({1}).status, ReservationStatus::Deferred);
    const auto revision = snapshot.availabilityRevision;
    second.reservation.reset();
    EXPECT_GT(budget.snapshot().availabilityRevision, revision);
    EXPECT_EQ(budget.tryReserve({1}).status, ReservationStatus::Deferred);
    ASSERT_TRUE(first.reservation.shrinkTo(35));
    snapshot = budget.snapshot();
    EXPECT_EQ(snapshot.usedBytes, 35U);
    EXPECT_EQ(snapshot.overBudgetBytes, 0U);
    EXPECT_EQ(snapshot.availableBytes, 5U);
    EXPECT_EQ(snapshot.currentOverBudgetDuration.count(), 0);
    EXPECT_GE(snapshot.overBudgetDuration.count(), 0);
    EXPECT_EQ(budget.tryReserve({6}).status, ReservationStatus::Deferred);
    budget.setLimit(100);
    EXPECT_EQ(budget.tryReserve({65}).status, ReservationStatus::Granted);
    EXPECT_EQ(budget.snapshot().counters.resizes, 2U);
}

TEST(ResourceBudgetTest, ZeroLimitAndUnchangedResize) {
    ResourceBudget budget(8);
    auto allocation = budget.tryReserve({8});
    ASSERT_EQ(allocation.status, ReservationStatus::Granted);
    budget.setLimit(0);
    const auto snapshot = budget.snapshot();
    budget.setLimit(0);
    EXPECT_EQ(budget.snapshot().availabilityRevision, snapshot.availabilityRevision);
    EXPECT_EQ(budget.snapshot().counters.resizes, 1U);
    EXPECT_EQ(snapshot.overBudgetBytes, 8U);
    EXPECT_EQ(budget.tryReserve({1}).status, ReservationStatus::Impossible);
    allocation.reservation.reset();
    EXPECT_EQ(budget.snapshot().usedBytes, 0U);
}

TEST(ResourceBudgetTest, ShrinkOnlyReleasesExistingCharge) {
    ResourceBudget budget(100);
    auto charge = budget.tryReserve({100, MemoryCategory::Other, MemoryAccuracy::Estimated});
    ASSERT_EQ(charge.status, ReservationStatus::Granted);
    EXPECT_FALSE(charge.reservation.shrinkTo(101));
    ASSERT_TRUE(charge.reservation.shrinkTo(60));
    const auto stats = budget.snapshot();
    const auto other = static_cast<std::size_t>(MemoryCategory::Other);
    EXPECT_EQ(stats.usedBytes, 60U);
    EXPECT_EQ(stats.categories[other].estimatedBytes, 60U);
    EXPECT_EQ(stats.activeReservations, 1U);
    ASSERT_TRUE(charge.reservation.shrinkTo(0));
    EXPECT_EQ(budget.snapshot().activeReservations, 0U);
    EXPECT_EQ(budget.snapshot().usedBytes, 0U);
}

TEST(ResourceBudgetTest, ReallocationMustReserveOldAndNewCapacity) {
    ResourceBudget budget(150);
    auto old = budget.tryReserve({60, MemoryCategory::Workspace});
    ASSERT_EQ(old.status, ReservationStatus::Granted);
    EXPECT_EQ(budget.tryReserve({100, MemoryCategory::Workspace}).status, ReservationStatus::Deferred);
    budget.setLimit(160);
    auto replacement = budget.tryReserve({100, MemoryCategory::Workspace});
    ASSERT_EQ(replacement.status, ReservationStatus::Granted);
    EXPECT_EQ(budget.snapshot().peakBytes, 160U);
    old.reservation.reset(); // Represents the old buffer already freed.
    EXPECT_EQ(budget.snapshot().usedBytes, 100U);
}

TEST(ResourceBudgetTest, RollbackAndExceptionReleaseReservations) {
    ResourceBudget budget(100);
    auto first = budget.tryReserve({80});
    ASSERT_EQ(first.status, ReservationStatus::Granted);
    EXPECT_EQ(budget.tryReserve({30}).status, ReservationStatus::Deferred);
    first.reservation.rollback();
    first.reservation.rollback();
    EXPECT_EQ(budget.snapshot().counters.rollbacks, 1U);
    EXPECT_EQ(budget.snapshot().usedBytes, 0U);
    const auto fail = [&budget] {
        auto charge = budget.tryReserve({100});
        EXPECT_EQ(charge.status, ReservationStatus::Granted);
        throw std::bad_alloc{};
    };
    EXPECT_THROW(fail(), std::bad_alloc);
    EXPECT_EQ(budget.snapshot().usedBytes, 0U);
    EXPECT_EQ(budget.snapshot().activeReservations, 0U);
}

TEST(ResourceBudgetTest, PayloadIsDestroyedBeforeReservation) {
    struct Payload {
        ResourceBudget& budget;
        ~Payload() { EXPECT_EQ(budget.snapshot().usedBytes, 64U); }
    };
    struct Owned {
        MemoryReservation charge;
        Payload payload;
    };
    ResourceBudget budget(64);
    {
        auto result = budget.tryReserve({64});
        ASSERT_EQ(result.status, ReservationStatus::Granted);
        const Owned owned{std::move(result.reservation), {budget}};
        EXPECT_EQ(owned.charge.bytes(), 64U);
    }
    EXPECT_EQ(budget.snapshot().usedBytes, 0U);
}

TEST(ResourceBudgetTest, ResetStatisticsDoesNotChangeAccounting) {
    ResourceBudget budget(100);
    auto charge = budget.tryReserve({80});
    ASSERT_EQ(charge.status, ReservationStatus::Granted);
    budget.setLimit(40);
    const auto before = budget.snapshot();
    budget.resetStatistics();
    const auto after = budget.snapshot();
    EXPECT_EQ(after.limitBytes, before.limitBytes);
    EXPECT_EQ(after.usedBytes, before.usedBytes);
    EXPECT_EQ(after.overBudgetBytes, before.overBudgetBytes);
    EXPECT_EQ(after.availabilityRevision, before.availabilityRevision);
    EXPECT_EQ(after.activeReservations, 1U);
    EXPECT_EQ(after.peakBytes, 80U);
    EXPECT_EQ(after.counters.requests, 0U);
    EXPECT_EQ(after.counters.resizes, 0U);
    charge.reservation.reset();
    EXPECT_EQ(budget.snapshot().usedBytes, 0U);
}

TEST(ResourceBudgetTest, ProfilingIsOptionalAndBounded) {
    ResourceBudget budget(8);
    EXPECT_EQ(budget.tryReserve({8}).status, ReservationStatus::Granted);
    EXPECT_FALSE(budget.snapshot().mutexWait.has_value());
    budget.setProfilingEnabled(true);
    EXPECT_FALSE(budget.snapshot().mutexWait.has_value());
    for (int i = 0; i < 300; ++i) {
        EXPECT_EQ(budget.tryReserve({8}).status, ReservationStatus::Granted);
    }
    const auto stats = budget.trySnapshot();
    if (!stats) {
        ADD_FAILURE() << "Expected a budget snapshot without contention";
        return;
    }
#ifdef IQSCOPE_PROFILING
    const auto& wait = stats->mutexWait;
    if (!wait) {
        ADD_FAILURE() << "Expected mutex wait observations";
        return;
    }
    EXPECT_EQ(wait->sampleCount, 256U);
    EXPECT_LE(wait->median, wait->p95);
    EXPECT_LE(wait->p95, wait->max);
#else
    EXPECT_FALSE(stats->mutexWait.has_value());
    EXPECT_FALSE(budget.snapshot().mutexWait.has_value());
#endif
    budget.resetStatistics();
    EXPECT_FALSE(budget.snapshot().mutexWait.has_value());
    budget.setProfilingEnabled(false);
    EXPECT_EQ(budget.tryReserve({8}).status, ReservationStatus::Granted);
    EXPECT_FALSE(budget.snapshot().mutexWait.has_value());
}

TEST(ResourceBudgetTest, ConcurrentAdmissionCannotOverbook) {
    constexpr std::size_t count = 8;
    ResourceBudget budget(300);
    std::barrier ready(static_cast<std::ptrdiff_t>(count + 1));
    std::barrier acquired(static_cast<std::ptrdiff_t>(count + 1));
    std::barrier release(static_cast<std::ptrdiff_t>(count + 1));
    std::array<std::jthread, count> workers;
    std::array<ReservationStatus, count> statuses{};
    for (std::size_t i = 0; i < count; ++i) {
        workers[i] = std::jthread([&, i] {
            ready.arrive_and_wait();
            auto charge = budget.tryReserve({100});
            statuses[i] = charge.status;
            acquired.arrive_and_wait();
            release.arrive_and_wait();
        });
    }
    ready.arrive_and_wait();
    acquired.arrive_and_wait();
    EXPECT_EQ(budget.snapshot().usedBytes, 300U);
    EXPECT_EQ(budget.snapshot().activeReservations, 3U);
    for (const auto status : statuses) {
        EXPECT_TRUE(status == ReservationStatus::Granted || status == ReservationStatus::Deferred);
    }
    budget.setLimit(100);
    EXPECT_EQ(budget.snapshot().overBudgetBytes, 200U);
    EXPECT_EQ(budget.tryReserve({1}).status, ReservationStatus::Deferred);
    release.arrive_and_wait();
    for (auto& worker : workers) {
        worker.join();
    }
    EXPECT_EQ(budget.snapshot().usedBytes, 0U);
    EXPECT_EQ(budget.snapshot().activeReservations, 0U);
    EXPECT_EQ(budget.snapshot().counters.granted, 3U);
    EXPECT_EQ(budget.snapshot().counters.deferred, 6U);
}

TEST(ResourceBudgetTest, ConcurrentResizeAndReleaseMaintainAccounting) {
    ResourceBudget budget(64);
    std::atomic<bool> valid{true};
    std::array<std::jthread, 4> workers;
    for (auto& worker : workers) {
        worker = std::jthread([&] {
            for (int i = 0; i < 1000; ++i) {
                auto charge = budget.tryReserve({8});
                if (charge.status == ReservationStatus::Granted) {
                    if (!charge.reservation.reclassify(MemoryCategory::Workspace)) {
                        valid = false;
                    }
                }
                const auto snapshot = budget.snapshot();
                const auto sum =
                    std::accumulate(snapshot.categories.begin(), snapshot.categories.end(), std::size_t{0},
                                    [](std::size_t total, const auto& usage) { return total + usage.bytes; });
                if (sum != snapshot.usedBytes || snapshot.usedBytes > 64U) {
                    valid = false;
                }
            }
        });
    }
    for (int i = 0; i < 1000; ++i) {
        budget.setLimit(i % 2 == 0 ? 4U : 64U);
    }
    for (auto& worker : workers) {
        worker.join();
    }
    EXPECT_TRUE(valid.load());
    EXPECT_EQ(budget.snapshot().usedBytes, 0U);
    EXPECT_EQ(budget.snapshot().activeReservations, 0U);
}

} // namespace
} // namespace iqscope::resources
