#include "SyntheticIqSource.hpp"

#include <gtest/gtest.h>

#include <thread>

namespace iqscope::io::test {
namespace {
constexpr auto base = SyntheticIqSource::base;
constexpr auto limit = SyntheticIqSource::limit;

TEST(SyntheticIqSourceTest, GrowingSourcePublishesOnlyReadableSamples) {
    SyntheticIqSource source;
    const IIqDataSource& reader = source;
    EXPECT_EQ(reader.snapshot().available.count(), 0U);
    EXPECT_TRUE(reader.snapshot().segments.empty());
    EXPECT_EQ(std::get<ReadError>(reader.acquireSamples({{base}, {base + 1}})), ReadError::NotYetAvailable);
    source.publish({{base}, {base + 2}});
    const auto snapshot = reader.snapshot();
    ASSERT_EQ(snapshot.segments.size(), 1U);
    EXPECT_EQ(snapshot.segments.front().range.end.value, base + 2);
    EXPECT_EQ(std::get<ReadError>(reader.acquireSamples({{base}, {base + 3}})), ReadError::NotYetAvailable);
    const auto read = reader.acquireSamples({{base + 1}, {base + 2}});
    ASSERT_TRUE(std::holds_alternative<SampleBlock>(read));
    const auto& block = std::get<SampleBlock>(read);
    EXPECT_EQ(block.source(), snapshot.id);
    EXPECT_EQ(block.segment().value, 1U);
    EXPECT_EQ(block.range().first.value, base + 1);
    EXPECT_FLOAT_EQ(block.at(0).i, -2.0F);
    EXPECT_FLOAT_EQ(block.at(0).q, 4.0F);
    source.publish({{base}, {limit}}, true);
    EXPECT_TRUE(reader.snapshot().completed);
    EXPECT_EQ(std::get<ReadError>(reader.acquireSamples({{limit}, {limit + 1}})), ReadError::EndOfSource);
    EXPECT_EQ(snapshot.available.end.value, base + 2);
}

TEST(SyntheticIqSourceTest, GapsAndAdjacentSegmentChangesRejectWholeRead) {
    SyntheticIqSource source;
    source.publish({{base}, {limit}});
    const auto snapshot = source.snapshot();
    ASSERT_EQ(snapshot.segments.size(), 3U);
    EXPECT_EQ(snapshot.segments[1].metadata.sampleRateHz, 2000.0);
    EXPECT_FALSE(snapshot.segments[1].relativeStartNs.has_value());
    EXPECT_EQ(std::get<ReadError>(source.acquireSamples({{base + 4}, {base + 5}})), ReadError::Discontinuity);
    EXPECT_EQ(std::get<ReadError>(source.acquireSamples({{base + 3}, {base + 7}})), ReadError::Discontinuity);
    EXPECT_EQ(std::get<ReadError>(source.acquireSamples({{base + 8}, {base + 10}})),
              ReadError::Discontinuity);
    const auto read = source.acquireSamples({{base + 9}, {limit}});
    ASSERT_TRUE(std::holds_alternative<SampleBlock>(read));
    EXPECT_EQ(std::get<SampleBlock>(read).segment().value, 3U);
}

TEST(SyntheticIqSourceTest, RetentionPreservesSegmentOriginAndIssuedLease) {
    auto source = std::make_unique<SyntheticIqSource>();
    source->publish({{base}, {base + 4}});
    const auto snapshot = source->snapshot();
    const auto read = source->acquireSamples({{base}, {base + 4}});
    ASSERT_TRUE(std::holds_alternative<SampleBlock>(read));
    const auto lease = std::get<SampleBlock>(read);
    source->publish({{base + 2}, {base + 7}});
    const auto partial = source->snapshot();
    ASSERT_EQ(partial.segments.size(), 2U);
    EXPECT_EQ(partial.segments.front().range.first.value, base);
    EXPECT_EQ(std::get<ReadError>(source->acquireSamples(snapshot.available)), ReadError::Evicted);
    source->publish({{base + 6}, {limit}});
    const auto retained = source->snapshot();
    ASSERT_EQ(retained.segments.size(), 2U);
    EXPECT_EQ(retained.segments.front().id.value, 2U);
    EXPECT_EQ(std::get<ReadError>(source->acquireSamples(lease.range())), ReadError::Evicted);
    source.reset();
    EXPECT_FLOAT_EQ(lease.at(0).i, 1.0F);
    EXPECT_FLOAT_EQ(lease.at(3).q, -1.0F);
}

TEST(SyntheticIqSourceTest, CancellationAndInvalidRangePrecedeAvailabilityChecks) {
    SyntheticIqSource source;
    std::stop_source stop;
    stop.request_stop();
    EXPECT_EQ(std::get<ReadError>(source.acquireSamples({{base}, {base}}, stop.get_token())),
              ReadError::Cancelled);
    EXPECT_EQ(std::get<ReadError>(source.acquireSamples({{base + 1}, {base}})), ReadError::InvalidRange);
    EXPECT_EQ(std::get<ReadError>(source.acquireSamples({{base}, {base}})), ReadError::InvalidRange);
    EXPECT_EQ(std::get<ReadError>(source.acquireSamples({{base - 1}, {base + 1}})), ReadError::Evicted);
}

TEST(SyntheticIqSourceTest, RejectsBackwardPublicationAndCannotReopenCompletedSource) {
    SyntheticIqSource source;
    source.publish({{base}, {base + 4}});
    EXPECT_THROW(source.publish(SampleRange{{base}, {base + 3}}), std::invalid_argument);
    EXPECT_EQ(source.snapshot().available.end.value, base + 4);
    source.publish({{base + 2}, {base + 4}});
    EXPECT_THROW(source.publish(SampleRange{{base}, {base + 4}}), std::invalid_argument);
    source.publish({{base + 4}, {base + 4}}, true);
    EXPECT_TRUE(source.snapshot().segments.empty());
    EXPECT_TRUE(source.snapshot().completed);
    EXPECT_THROW(source.publish(SampleRange{{base + 4}, {limit}}), std::invalid_argument);
}

TEST(SyntheticIqSourceTest, ConcurrentPublicationAndReadsKeepStableLeases) {
    SyntheticIqSource source;
    source.publish({{base}, {base + 4}});
    const std::jthread reader([&source] {
        for (int n = 0; n < 128; ++n) {
            const auto snapshot = source.snapshot();
            EXPECT_GE(snapshot.available.first.value, base);
            const auto result = source.acquireSamples({{base}, {base + 1}});
            if (std::holds_alternative<SampleBlock>(result)) {
                EXPECT_FLOAT_EQ(std::get<SampleBlock>(result).at(0).i, 1.0F);
            } else {
                EXPECT_EQ(std::get<ReadError>(result), ReadError::Evicted);
            }
        }
    });
    source.publish({{base + 6}, {limit}}, true);
}

} // namespace
} // namespace iqscope::io::test
