#include "iqscope/coordinates/SampleCoordinates.hpp"

#include <gtest/gtest.h>

#include <limits>

namespace iqscope::coordinates {
namespace {

TEST(SampleCoordinatesTest, RawOffsetsAreExactBeyondDoublePrecision) {
    constexpr io::SampleIndex sample{9'007'199'254'740'993ULL};
    const auto offset = sampleToByteOffset(sample);
    ASSERT_TRUE(offset);
    if (!offset) {
        return;
    }
    EXPECT_EQ(offset->value, 72'057'594'037'927'944ULL);
    EXPECT_EQ(byteOffsetToSample(*offset), sample);
    EXPECT_EQ(sampleToByteOffset({0}), ByteOffset{0});
}

TEST(SampleCoordinatesTest, RejectsOverflowAndUnalignedOffsets) {
    constexpr auto maximum = std::numeric_limits<std::uint64_t>::max();
    constexpr io::SampleIndex last{maximum / io::cf32LeSampleBytes};
    const auto offset = sampleToByteOffset(last);
    ASSERT_TRUE(offset);
    if (!offset) {
        return;
    }
    EXPECT_EQ(byteOffsetToSample(*offset), last);
    EXPECT_FALSE(sampleToByteOffset({last.value + 1}));
    EXPECT_FALSE(byteOffsetToSample({maximum}));
    EXPECT_FALSE(byteOffsetToSample({7}));
}

TEST(SampleCoordinatesTest, CentersOddEvenAndSingleSampleWindows) {
    constexpr io::SampleRange segment{{100}, {120}};
    EXPECT_EQ(windowCenter({{100}, {101}}, segment), (SamplePosition{{100}, false}));
    EXPECT_EQ(windowCenter({{102}, {107}}, segment), (SamplePosition{{104}, false}));
    EXPECT_EQ(windowCenter({{116}, {120}}, segment), (SamplePosition{{117}, true}));
}

TEST(SampleCoordinatesTest, CenterDoesNotOverflowOrLoseHalfSample) {
    constexpr auto maximum = std::numeric_limits<std::uint64_t>::max();
    constexpr io::SampleRange segment{{maximum - 10}, {maximum}};
    EXPECT_EQ(windowCenter({{maximum - 2}, {maximum}}, segment), (SamplePosition{{maximum - 2}, true}));
}

TEST(SampleCoordinatesTest, RejectsEmptyReversedAndCrossSegmentWindows) {
    constexpr io::SampleRange segment{{10}, {20}};
    EXPECT_FALSE(windowCenter({{10}, {10}}, segment));
    EXPECT_FALSE(windowCenter({{15}, {14}}, segment));
    EXPECT_FALSE(windowCenter({{9}, {12}}, segment));
    EXPECT_FALSE(windowCenter({{19}, {21}}, segment));
    EXPECT_FALSE(windowCenter({{10}, {11}}, {{20}, {10}}));
}

} // namespace
} // namespace iqscope::coordinates
