#include "iqscope/cache/TypedCache.hpp"

#include <gtest/gtest.h>
#include <memory>

namespace iqscope::cache {
namespace {

using resources::MemoryAccuracy;
using resources::MemoryCategory;
using resources::ReservationStatus;
using resources::ResourceBudget;

constexpr std::size_t charge = 64;
using IntCache = TypedCache<int, int>;

CachePayload<int> pending(ResourceBudget& budget, int value) {
    auto result = budget.tryReserve({charge, MemoryCategory::InFlight, MemoryAccuracy::Exact});
    EXPECT_EQ(result.status, ReservationStatus::Granted);
    return {std::move(result.reservation), std::make_unique<int>(value)};
}

TEST(TypedCache, ObservationDoesNotPinAndDistinguishesEvictionFromInvalidation) {
    ResourceBudget budget(4 * charge);
    IntCache cache(budget, 2 * charge);
    auto first = pending(budget, 10);
    auto second = pending(budget, 20);
    ASSERT_EQ(cache.publish(1, first), CachePublishResult::Published);
    ASSERT_EQ(cache.publish(2, second), CachePublishResult::Published);
    auto evicted = cache.observe(1, [](int value) { return value == 10; });
    auto removed = cache.observe(2, [](int value) { return value == 20; });
    ASSERT_TRUE(evicted && removed);
    EXPECT_EQ(cache.snapshot().pinnedEntries, 0U);
    EXPECT_EQ(cache.evictBytes(charge), charge);
    ASSERT_TRUE(cache.invalidate(2));
    EXPECT_EQ(evicted->load(), CacheEntryState::Evicted);
    EXPECT_EQ(removed->load(), CacheEntryState::Removed);
}

TEST(TypedCache, SkipsPinnedLeastRecentEntry) {
    ResourceBudget budget(4 * charge);
    IntCache cache(budget, 2 * charge);
    auto first = pending(budget, 10);
    auto second = pending(budget, 20);
    ASSERT_EQ(cache.publish(1, first), CachePublishResult::Published);
    auto lease = cache.acquire(1);
    auto copy = lease;
    ASSERT_EQ(cache.publish(2, second), CachePublishResult::Published);
    lease.reset();

    auto third = pending(budget, 30);
    ASSERT_EQ(cache.publish(3, third), CachePublishResult::Published);
    EXPECT_FALSE(cache.acquire(2));
    ASSERT_TRUE(copy);
    EXPECT_EQ(*copy, 10);
    EXPECT_EQ(cache.snapshot().pinnedBytes, charge);
    EXPECT_EQ(budget.snapshot().usedBytes, 2 * charge);
}

TEST(TypedCache, ReplacementRetiresPriorVersionUntilLastLease) {
    ResourceBudget budget(3 * charge);
    IntCache cache(budget, 2 * charge);
    auto first = pending(budget, 10);
    ASSERT_EQ(cache.publish(1, first), CachePublishResult::Published);
    auto old = cache.acquire(1);
    ASSERT_TRUE(old);

    auto next = pending(budget, 11);
    ASSERT_EQ(cache.replace(1, old, next), CachePublishResult::Published);
    auto current = cache.acquire(1);
    ASSERT_TRUE(current);
    EXPECT_EQ(*old, 10);
    EXPECT_EQ(*current, 11);
    EXPECT_EQ(cache.snapshot().retiredBytes, charge);
    EXPECT_EQ(budget.snapshot().usedBytes, 2 * charge);

    old.reset();
    EXPECT_EQ(cache.snapshot().retiredBytes, 0U);
    EXPECT_EQ(cache.snapshot().retiredBytesReleased, charge);
    EXPECT_EQ(budget.snapshot().usedBytes, charge);
}

TEST(TypedCache, DeferredAndDuplicatePublicationsKeepProducerOwnership) {
    ResourceBudget budget(3 * charge);
    IntCache cache(budget, charge);
    auto first = pending(budget, 10);
    ASSERT_EQ(cache.publish(1, first), CachePublishResult::Published);
    auto lease = cache.acquire(1);
    auto next = pending(budget, 20);
    EXPECT_EQ(cache.publish(1, next), CachePublishResult::Duplicate);
    EXPECT_EQ(cache.publish(2, next), CachePublishResult::Deferred);
    EXPECT_TRUE(next);
    EXPECT_EQ(budget.snapshot().usedBytes, 2 * charge);

    lease.reset();
    EXPECT_EQ(cache.publish(2, next), CachePublishResult::Published);
    EXPECT_FALSE(next);
    EXPECT_EQ(budget.snapshot().usedBytes, charge);
}

TEST(TypedCache, LeaseOutlivesCacheAndSurvivesInvalidation) {
    ResourceBudget budget(2 * charge);
    CacheLease<int> lease;
    {
        IntCache cache(budget);
        auto value = pending(budget, 42);
        ASSERT_EQ(cache.publish(1, value), CachePublishResult::Published);
        lease = cache.acquire(1);
        ASSERT_TRUE(lease);
        EXPECT_TRUE(cache.invalidate(1));
        EXPECT_FALSE(cache.acquire(1));
    }
    EXPECT_EQ(*lease, 42);
    EXPECT_EQ(budget.snapshot().usedBytes, charge);
    lease.reset();
    EXPECT_EQ(budget.snapshot().usedBytes, 0U);
}

TEST(TypedCache, ShrinkSkipsPinnedEntriesAndPublicationCanRetry) {
    ResourceBudget budget(3 * charge);
    IntCache cache(budget, 2 * charge);
    auto first = pending(budget, 1);
    auto second = pending(budget, 2);
    ASSERT_EQ(cache.publish(1, first), CachePublishResult::Published);
    ASSERT_EQ(cache.publish(2, second), CachePublishResult::Published);
    auto lease = cache.acquire(1);
    cache.setLimit(0);
    EXPECT_TRUE(lease);
    EXPECT_FALSE(cache.acquire(2));
    EXPECT_EQ(cache.snapshot().activeBytes, charge);
    lease.reset();
    EXPECT_EQ(cache.evictBytes(charge), charge);
    EXPECT_EQ(budget.snapshot().usedBytes, 0U);
}

} // namespace
} // namespace iqscope::cache
