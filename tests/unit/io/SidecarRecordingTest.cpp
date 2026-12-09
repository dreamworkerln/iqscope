#include "iqscope/io/SidecarRecording.hpp"

#include <gtest/gtest.h>

#include <array>
#include <limits>

namespace iqscope::io {
namespace {

constexpr std::uint64_t boundary = 9'007'199'254'740'993ULL;

SidecarRecording layout() {
    return {boundary + 4,
            {{SegmentId{7}, {{0}, {boundary}}, {2'500'000.0, 469'400'000.0}, 0},
             {SegmentId{8}, {{boundary}, {boundary + 4}}, {1'000'000.0, std::nullopt}, std::nullopt}},
            {{SegmentId{8}, std::nullopt, std::nullopt}}};
}

TEST(SidecarRecordingTest, AcceptsLargeLayoutAndUnknownGap) {
    EXPECT_EQ(validateSidecarRecording(layout()), LayoutError::None);
    auto recording = layout();
    recording.gaps.front().durationNs = 0;
    recording.gaps.front().lostSamples = 0;
    EXPECT_EQ(validateSidecarRecording(recording), LayoutError::None);
}

TEST(SidecarRecordingTest, RequiresDenseStoredSampleCoverage) {
    auto recording = layout();
    recording.segments.back().range.first.value += 1;
    EXPECT_EQ(validateSidecarRecording(recording), LayoutError::InvalidCoverage);
    recording = layout();
    recording.segments.back().range.first.value -= 1;
    EXPECT_EQ(validateSidecarRecording(recording), LayoutError::InvalidCoverage);
    recording = layout();
    recording.sampleCount += 1;
    EXPECT_EQ(validateSidecarRecording(recording), LayoutError::InvalidCoverage);
    recording = layout();
    recording.segments.back().range.end = {0};
    EXPECT_EQ(validateSidecarRecording(recording), LayoutError::InvalidCoverage);
}

TEST(SidecarRecordingTest, AllowsOnlyOneEmptySegmentForEmptyFile) {
    SidecarRecording recording{0, {{SegmentId{1}, {{0}, {0}}, {1.0, std::nullopt}, 0}}, {}};
    EXPECT_EQ(validateSidecarRecording(recording), LayoutError::None);
    recording.segments.push_back({SegmentId{2}, {{0}, {0}}, {1.0, std::nullopt}, 0});
    EXPECT_EQ(validateSidecarRecording(recording), LayoutError::InvalidCoverage);
    recording.segments.clear();
    EXPECT_EQ(validateSidecarRecording(recording), LayoutError::InvalidCoverage);
}

TEST(SidecarRecordingTest, RejectsDuplicateIdAndBadMetadata) {
    auto recording = layout();
    recording.segments.back().id = recording.segments.front().id;
    EXPECT_EQ(validateSidecarRecording(recording), LayoutError::DuplicateSegment);
    recording = layout();
    recording.segments.front().metadata.sampleRateHz = 0.0;
    EXPECT_EQ(validateSidecarRecording(recording), LayoutError::InvalidMetadata);
    recording = layout();
    recording.segments.front().metadata.sampleRateHz = std::numeric_limits<double>::infinity();
    EXPECT_EQ(validateSidecarRecording(recording), LayoutError::InvalidMetadata);
    recording = layout();
    recording.segments.front().metadata.centerFrequencyHz = std::numeric_limits<double>::quiet_NaN();
    EXPECT_EQ(validateSidecarRecording(recording), LayoutError::InvalidMetadata);
}

TEST(SidecarRecordingTest, RejectsUnknownAndDuplicateGapBoundaries) {
    auto recording = layout();
    recording.gaps.front().beforeSegment = {7};
    EXPECT_EQ(validateSidecarRecording(recording), LayoutError::InvalidGap);
    recording.gaps.front().beforeSegment = {9};
    EXPECT_EQ(validateSidecarRecording(recording), LayoutError::InvalidGap);
    recording = layout();
    recording.gaps.push_back(recording.gaps.front());
    EXPECT_EQ(validateSidecarRecording(recording), LayoutError::InvalidGap);
    recording = layout();
    recording.segments.push_back(
        {SegmentId{3}, {{boundary + 4}, {boundary + 5}}, {1.0, std::nullopt}, std::nullopt});
    recording.sampleCount += 1;
    recording.gaps.insert(recording.gaps.begin(), {SegmentId{3}, 0, 0});
    EXPECT_EQ(validateSidecarRecording(recording), LayoutError::InvalidGap);
    recording.gaps = {{SegmentId{8}, std::nullopt, std::nullopt}, {SegmentId{3}, 0, 0}};
    EXPECT_EQ(validateSidecarRecording(recording), LayoutError::None);
}

TEST(SidecarRecordingTest, ParsesExactUnsignedAndSignedLimits) {
    EXPECT_EQ(parseSidecarUnsigned("0"), 0ULL);
    EXPECT_EQ(parseSidecarUnsigned("9007199254740993"), boundary);
    EXPECT_EQ(parseSidecarUnsigned("18446744073709551615"), std::numeric_limits<std::uint64_t>::max());
    EXPECT_EQ(parseSidecarSigned("9223372036854775807"), std::numeric_limits<std::int64_t>::max());
    EXPECT_EQ(parseSidecarSigned("-9223372036854775808"), std::numeric_limits<std::int64_t>::min());
}

TEST(SidecarRecordingTest, RejectsNonCanonicalAndOverflowingIntegers) {
    constexpr std::array<std::string_view, 11> invalid{"",   "-",  "+1",  "01",  "-0", "-01",
                                                       " 1", "1 ", "1e3", "1.0", "1x"};
    for (const auto text : invalid) {
        EXPECT_FALSE(parseSidecarUnsigned(text).has_value()) << text;
        EXPECT_FALSE(parseSidecarSigned(text).has_value()) << text;
    }
    EXPECT_FALSE(parseSidecarUnsigned("-1").has_value());
    EXPECT_FALSE(parseSidecarUnsigned("18446744073709551616").has_value());
    EXPECT_FALSE(parseSidecarSigned("9223372036854775808").has_value());
    EXPECT_FALSE(parseSidecarSigned("-9223372036854775809").has_value());
}

} // namespace
} // namespace iqscope::io
