#include "LogQueue.hpp"

#include <gtest/gtest.h>

#include <atomic>
#include <stdexcept>
#include <string>
#include <thread>

namespace iqscope::logging {
namespace {

using namespace std::chrono_literals;

TEST(LogFilterTest, AppliesGlobalAndRuntimeCategoryOverrides) {
    LogFilter filter;
    EXPECT_FALSE(filter.enabled(Category::Io, Level::Debug));
    EXPECT_TRUE(filter.enabled(Category::Io, Level::Info));
    filter.setCategory(Category::Io, Level::Trace);
    filter.setGlobal(Level::Warn);
    EXPECT_TRUE(filter.enabled(Category::Io, Level::Trace));
    EXPECT_FALSE(filter.enabled(Category::Fft, Level::Info));
    filter.setCategory(Category::Io, std::nullopt);
    EXPECT_FALSE(filter.enabled(Category::Io, Level::Info));
    filter.setCategory(Category::Io, Level::Off);
    EXPECT_FALSE(filter.enabled(Category::Io, Level::Critical));
    EXPECT_FALSE(filter.enabled(Category::Io, Level::Off));
}

TEST(LogQueueTest, BoundsCapacityAndReservesSpaceForInfoAndWarn) {
    LogQueue queue(4);
    for (int i = 0; i < 3; ++i) {
        ASSERT_EQ(queue.tryPush(Category::Io, Level::Debug, "debug"), EnqueueResult::Queued);
    }
    EXPECT_EQ(queue.tryPush(Category::Io, Level::Trace, "trace"), EnqueueResult::Dropped);
    ASSERT_EQ(queue.tryPush(Category::Io, Level::Info, "info"), EnqueueResult::Queued);
    EXPECT_EQ(queue.tryPush(Category::Io, Level::Warn, "warn"), EnqueueResult::Dropped);
    EXPECT_EQ(queue.tryPush(Category::Io, Level::Error, "error"), EnqueueResult::Bypass);
    EXPECT_EQ(queue.tryPush(Category::Io, Level::Critical, "critical"), EnqueueResult::Bypass);
    EXPECT_EQ(queue.tryPush(Category::Io, Level::Off, "off"), EnqueueResult::Ignored);
    for (int i = 0; i < 3; ++i) {
        const auto record = queue.popFor(0ms);
        if (!record.has_value()) {
            ADD_FAILURE() << "Expected queued record";
            return;
        }
        EXPECT_EQ(record->message(), "debug");
    }
    const auto record = queue.popFor(0ms);
    if (!record.has_value()) {
        ADD_FAILURE() << "Expected queued record";
        return;
    }
    EXPECT_EQ(record->message(), "info");
    EXPECT_FALSE(queue.popFor(0ms).has_value());
    const auto stats = queue.stats();
    EXPECT_EQ(stats.dropped[static_cast<std::size_t>(Level::Trace)], 1U);
    EXPECT_EQ(stats.dropped[static_cast<std::size_t>(Level::Warn)], 1U);
}

TEST(LogQueueTest, OwnsBoundedPayloadAndPreservesProducerMetadata) {
    LogQueue queue(1);
    std::string message(maxLogMessageBytes + 1, 'a');
    message[5] = '\0';
    const auto before = std::chrono::system_clock::now();
    ASSERT_EQ(queue.tryPush(Category::Fft, Level::Info, message), EnqueueResult::Queued);
    const auto after = std::chrono::system_clock::now();
    message.assign("changed");
    const auto record = queue.popFor(0ms);
    if (!record.has_value()) {
        ADD_FAILURE() << "Expected queued record";
        return;
    }
    EXPECT_EQ(record->message().size(), maxLogMessageBytes);
    EXPECT_EQ(record->message()[5], '\0');
    EXPECT_EQ(record->message().front(), 'a');
    EXPECT_EQ(record->category, Category::Fft);
    EXPECT_EQ(record->level, Level::Info);
    EXPECT_EQ(record->thread, std::this_thread::get_id());
    EXPECT_GE(record->timestamp, before);
    EXPECT_LE(record->timestamp, after);
    EXPECT_TRUE(record->truncated);
    EXPECT_EQ(queue.stats().truncated, 1U);
}

TEST(LogQueueTest, WrapsRingWithoutChangingOrder) {
    LogQueue queue(2);
    ASSERT_EQ(queue.tryPush(Category::App, Level::Info, "one"), EnqueueResult::Queued);
    ASSERT_EQ(queue.tryPush(Category::App, Level::Info, "two"), EnqueueResult::Queued);
    const auto first = queue.popFor(0ms);
    if (!first.has_value()) {
        ADD_FAILURE() << "Expected first record";
        return;
    }
    EXPECT_EQ(first->message(), "one");
    ASSERT_EQ(queue.tryPush(Category::App, Level::Info, "three"), EnqueueResult::Queued);
    const auto second = queue.popFor(0ms);
    const auto third = queue.popFor(0ms);
    if (!second.has_value() || !third.has_value()) {
        ADD_FAILURE() << "Expected second and third records";
        return;
    }
    EXPECT_EQ(second->message(), "two");
    EXPECT_EQ(third->message(), "three");
    EXPECT_FALSE(queue.popFor(0ms).has_value());
}

TEST(LogQueueTest, StopDiscardsBacklogAndRejectsNewOrdinaryRecords) {
    LogQueue queue(2);
    ASSERT_EQ(queue.tryPush(Category::App, Level::Info, "one"), EnqueueResult::Queued);
    ASSERT_EQ(queue.tryPush(Category::App, Level::Info, "two"), EnqueueResult::Queued);
    queue.stop();
    queue.stop();
    EXPECT_TRUE(queue.stopped());
    EXPECT_EQ(queue.stats().discardedAtStop, 2U);
    EXPECT_EQ(queue.tryPush(Category::App, Level::Info, "three"), EnqueueResult::Stopped);
    EXPECT_FALSE(queue.popFor(0ms).has_value());
}

TEST(LogQueueTest, StopWakesConsumer) {
    LogQueue queue(1);
    bool received = true;
    std::jthread consumer([&] { received = queue.popFor(30s).has_value(); });
    queue.stop();
    consumer.join();
    EXPECT_FALSE(received);
}

TEST(LogQueueTest, RejectsInvalidCapacity) {
    EXPECT_THROW((void)LogQueue(0), std::invalid_argument);
    EXPECT_THROW((void)LogQueue(16385), std::invalid_argument);
}

TEST(LogQueueTest, ConcurrentProducersAccountForAllRecords) {
    constexpr std::uint64_t attemptsPerProducer = 1000;
    LogQueue queue(32);
    std::atomic<std::uint64_t> queued{};
    std::uint64_t consumed = 0;
    const auto produce = [&] {
        for (std::uint64_t i = 0; i < attemptsPerProducer; ++i) {
            if (queue.tryPush(Category::Io, Level::Info, "data") == EnqueueResult::Queued) {
                queued.fetch_add(1, std::memory_order_relaxed);
            }
        }
    };
    std::jthread consumer([&] {
        while (!queue.stopped()) {
            if (queue.popFor(10ms)) {
                ++consumed;
            }
        }
    });
    std::jthread first(produce);
    std::jthread second(produce);
    first.join();
    second.join();
    queue.stop();
    consumer.join();
    const auto stats = queue.stats();
    EXPECT_EQ(queued.load() + stats.dropped[static_cast<std::size_t>(Level::Info)], 2 * attemptsPerProducer);
    EXPECT_EQ(consumed + stats.discardedAtStop, queued.load());
}

} // namespace
} // namespace iqscope::logging
