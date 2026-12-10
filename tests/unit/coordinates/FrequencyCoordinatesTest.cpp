#include "iqscope/coordinates/FrequencyCoordinates.hpp"

#include <gtest/gtest.h>

#include <limits>

namespace iqscope::coordinates {
namespace {

TEST(FrequencyCoordinatesTest, ComplexRecordedBands) {
    const io::RecordingMetadata metadata{2'000'000.0, 868'000'000.0};
    EXPECT_EQ(recordedBaseband(metadata), (BasebandBand{{-1'000'000.0}, {1'000'000.0}}));
    EXPECT_EQ(recordedRfBand(metadata), (RfBand{{867'000'000.0}, {869'000'000.0}}));
    EXPECT_EQ(recordedBaseband({5.0, std::nullopt}), (BasebandBand{{-2.5}, {2.5}}));
}

TEST(FrequencyCoordinatesTest, RfTranslationUsesSegmentCenter) {
    const io::RecordingMetadata first{2'000'000.0, 868'000'000.0};
    const io::RecordingMetadata second{1'000'000.0, 915'000'000.0};
    constexpr BasebandFrequency base{-125'000.0};
    EXPECT_EQ(toRf(base, first), RfFrequency{867'875'000.0});
    EXPECT_EQ(toRf(base, second), RfFrequency{914'875'000.0});
    EXPECT_EQ(toBaseband({867'875'000.0}, first), base);
    EXPECT_EQ(toBaseband({914'875'000.0}, second), base);
    EXPECT_EQ(toRf({0.0}, {1.0, 0.0}), RfFrequency{0.0});
    EXPECT_EQ(toRf({2'000'000.0}, first), RfFrequency{870'000'000.0});
}

TEST(FrequencyCoordinatesTest, MissingCenterDoesNotInventRfCoordinates) {
    const io::RecordingMetadata metadata{2'000'000.0, std::nullopt};
    EXPECT_TRUE(recordedBaseband(metadata));
    EXPECT_FALSE(recordedRfBand(metadata));
    EXPECT_FALSE(toRf({0.0}, metadata));
    EXPECT_FALSE(toBaseband({0.0}, metadata));
}

TEST(FrequencyCoordinatesTest, VirtualShiftPreservesOriginalCoordinate) {
    constexpr BasebandFrequency base{-125'000.0};
    constexpr VirtualFrequencyShift shift{868'000'000.0};
    EXPECT_EQ(toVirtual(base, shift), VirtualFrequency{867'875'000.0});
    EXPECT_EQ(fromVirtual({867'875'000.0}, shift), base);
    EXPECT_EQ(toVirtual(base, {-1'000.0}), VirtualFrequency{-126'000.0});
    EXPECT_EQ(fromVirtual({-126'000.0}, {-1'000.0}), base);
}

TEST(FrequencyCoordinatesTest, InvalidAndUnrepresentableCoordinates) {
    constexpr double infinity = std::numeric_limits<double>::infinity();
    constexpr double nan = std::numeric_limits<double>::quiet_NaN();
    constexpr double maximum = std::numeric_limits<double>::max();
    EXPECT_FALSE(recordedBaseband({0.0, 0.0}));
    EXPECT_FALSE(recordedBaseband({-1.0, 0.0}));
    EXPECT_FALSE(recordedBaseband({infinity, 0.0}));
    EXPECT_FALSE(recordedBaseband({nan, 0.0}));
    EXPECT_FALSE(recordedRfBand({1.0, maximum}));
    EXPECT_FALSE(recordedRfBand({maximum, maximum}));
    EXPECT_FALSE(toRf({maximum}, {1.0, maximum}));
    EXPECT_FALSE(toBaseband({-maximum}, {1.0, maximum}));
    EXPECT_FALSE(toRf({nan}, {1.0, 0.0}));
    EXPECT_FALSE(toBaseband({0.0}, {1.0, infinity}));
    EXPECT_FALSE(toVirtual({maximum}, {maximum}));
    EXPECT_FALSE(fromVirtual({0.0}, {nan}));
}

} // namespace
} // namespace iqscope::coordinates
