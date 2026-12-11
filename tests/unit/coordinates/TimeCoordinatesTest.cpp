#include "iqscope/coordinates/TimeCoordinates.hpp"

#include <gtest/gtest.h>

#include <limits>

namespace iqscope::coordinates {
namespace {

io::SignalSegment segment(double rate, std::optional<std::int64_t> start = 0) {
    return {{1}, {{100}, {110}}, {rate, std::nullopt}, start};
}

TEST(TimeCoordinatesTest, RoundsLocalDurationWithoutAccumulatingPeriod) {
    const auto s = segment(3.0, -100);
    EXPECT_EQ(sampleToTime({{101}, false}, s), RelativeTime{333'333'233});
    EXPECT_EQ(sampleToTime({{103}, false}, s), RelativeTime{999'999'900});
    EXPECT_EQ(sampleToTime({{100}, true}, segment(1e9)), RelativeTime{1});
    EXPECT_EQ(sampleToTime({{101}, false}, segment(2.5)), RelativeTime{400'000'000});
}

TEST(TimeCoordinatesTest, LargeIndicesAndDurationsRemainExact) {
    constexpr std::uint64_t large = 9'007'199'254'740'993ULL;
    const io::SignalSegment s{{1}, {{0}, {large + 2}}, {1e9, std::nullopt}, 0};
    EXPECT_EQ(sampleToTime({{large}, false}, s), RelativeTime{9'007'199'254'740'993LL});
    EXPECT_EQ(sampleToTime({{large}, true}, s), RelativeTime{9'007'199'254'740'994LL});
    EXPECT_EQ(timeToSample({9'007'199'254'740'993LL}, s).sample, io::SampleIndex{large});
}

TEST(TimeCoordinatesTest, RejectsInvalidAndUnknownTimeline) {
    EXPECT_FALSE(sampleToTime({{100}, false}, segment(1, std::nullopt)));
    EXPECT_FALSE(sampleToTime({{110}, false}, segment(1)));
    EXPECT_FALSE(sampleToTime({{99}, false}, segment(1)));
    EXPECT_FALSE(sampleToTime({{100}, false}, segment(0)));
    EXPECT_FALSE(sampleToTime({{100}, false}, segment(std::numeric_limits<double>::infinity())));
    EXPECT_FALSE(sampleToTime({{101}, false}, segment(1, std::numeric_limits<std::int64_t>::max())));
    EXPECT_EQ(timeToSample({0}, segment(1, std::nullopt)).status, TimeLookupStatus::Unavailable);
}

TEST(TimeCoordinatesTest, ExactInverseDetectsMissingAndAmbiguousTimes) {
    const auto s = segment(1e6);
    EXPECT_EQ(timeToSample({1000}, s).sample, io::SampleIndex{101});
    EXPECT_EQ(timeToSample({999}, s).status, TimeLookupStatus::NoMatch);
    EXPECT_EQ(timeToSample({10000}, s).status, TimeLookupStatus::NoMatch);
    EXPECT_EQ(timeToSample({0}, segment(4e9)).status, TimeLookupStatus::Ambiguous);
}

TEST(TimeCoordinatesTest, SourceLookupPreservesAnchorAndGaps) {
    io::SourceSnapshot source{
        {"source"}, {{102}, {130}}, true, {segment(1e6), {{2}, {{120}, {130}}, {2e6, std::nullopt}, 20000}}};
    EXPECT_EQ(timeToSample({1000}, source).status, TimeLookupStatus::NoMatch);
    EXPECT_EQ(timeToSample({2000}, source).sample, io::SampleIndex{102});
    EXPECT_EQ(timeToSample({15000}, source).status, TimeLookupStatus::NoMatch);
    EXPECT_EQ(timeToSample({20500}, source).sample, io::SampleIndex{121});
    source.segments[1].relativeStartNs = 2000;
    EXPECT_EQ(timeToSample({2000}, source).status, TimeLookupStatus::Ambiguous);
    source.segments[1].relativeStartNs.reset();
    EXPECT_EQ(timeToSample({2000}, source).status, TimeLookupStatus::Unavailable);
}

TEST(TimeCoordinatesTest, SourceLookupPreservesVisibilityAndAmbiguityPriority) {
    const io::SignalSegment visible{{1}, {{100}, {110}}, {1e6, std::nullopt}, 0};
    const io::SignalSegment hidden{{2}, {{90}, {100}}, {1e6, std::nullopt}, std::nullopt};
    io::SourceSnapshot source{{"source"}, {{100}, {120}}, true, {hidden, visible}};
    EXPECT_EQ(timeToSample({0}, source).sample, io::SampleIndex{100});
    source.segments.front().range = {{99}, {90}};
    EXPECT_EQ(timeToSample({0}, source).status, TimeLookupStatus::Unavailable);
    source.segments.push_back({{3}, {{110}, {120}}, {1e6, std::nullopt}, 0});
    EXPECT_EQ(timeToSample({0}, source).status, TimeLookupStatus::Ambiguous);
    source.available = {{101}, {120}};
    EXPECT_EQ(timeToSample({0}, source).status, TimeLookupStatus::Unavailable);
}

TEST(TimeCoordinatesTest, UtcRequiresExplicitAnchorAndChecksOverflow) {
    EXPECT_EQ(toUtc({-5}, {100}), UtcTime{95});
    EXPECT_FALSE(toUtc({1}, {std::numeric_limits<std::int64_t>::max()}));
    EXPECT_FALSE(toUtc({-1}, {std::numeric_limits<std::int64_t>::min()}));
}

} // namespace
} // namespace iqscope::coordinates
