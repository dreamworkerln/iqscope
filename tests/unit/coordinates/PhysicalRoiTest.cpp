#include "iqscope/coordinates/PhysicalRoi.hpp"

#include <gtest/gtest.h>

#include <limits>

namespace iqscope::coordinates {
namespace {

io::SourceSnapshot recording() {
    return {{"recording"},
            {{10}, {30}},
            true,
            {{{1}, {{0}, {20}}, {2'000'000.0, 868'000'000.0}, 0},
             {{2}, {{20}, {30}}, {1'000'000.0, 868'250'000.0}, std::nullopt}}};
}

TEST(PhysicalRoiTest, FullFhssBandAndHalfOpenBoundaries) {
    const auto source = recording();
    PhysicalRoi roi{source.id, {{10}, {20}}, BasebandBand{{-1'000'000.0}, {1'000'000.0}}};
    EXPECT_EQ(checkRoi(roi, source).band, RoiBandStatus::Available);
    roi.samples.end = {21};
    EXPECT_EQ(checkRoi(roi, source).band, RoiBandStatus::OutsideBand);
    roi.band = BasebandBand{{-500'000.0}, {500'000.0}};
    EXPECT_EQ(checkRoi(roi, source).band, RoiBandStatus::Available);
    EXPECT_EQ(checkRoi(roi, source).samples, RoiSampleStatus::Available);
}

TEST(PhysicalRoiTest, RfBandUsesEachSegmentCenter) {
    auto source = recording();
    PhysicalRoi roi{source.id, {{10}, {30}}, RfBand{{867'750'000.0}, {868'750'000.0}}};
    EXPECT_EQ(checkRoi(roi, source).band, RoiBandStatus::Available);
    source.segments.back().metadata.centerFrequencyHz = 915'000'000.0;
    EXPECT_EQ(checkRoi(roi, source).band, RoiBandStatus::OutsideBand);
    source.segments.back().metadata.centerFrequencyHz.reset();
    EXPECT_EQ(checkRoi(roi, source).band, RoiBandStatus::Unavailable);
    roi.band = BasebandBand{{-500'000.0}, {500'000.0}};
    EXPECT_EQ(checkRoi(roi, source).band, RoiBandStatus::Available);
    roi.band.reset();
    EXPECT_EQ(checkRoi(roi, source).band, RoiBandStatus::NotRequested);
}

TEST(PhysicalRoiTest, GapsAndSourceAvailability) {
    auto source = recording();
    PhysicalRoi roi{source.id, {{10}, {30}}, std::nullopt};
    EXPECT_EQ(checkRoi(roi, source).samples, RoiSampleStatus::Available);
    source.segments.back().range.first = {21};
    EXPECT_EQ(checkRoi(roi, source).samples, RoiSampleStatus::Gap);
    roi.samples.first = {9};
    EXPECT_EQ(checkRoi(roi, source).samples, RoiSampleStatus::Evicted);
    roi.samples = {{10}, {31}};
    EXPECT_EQ(checkRoi(roi, source).samples, RoiSampleStatus::EndOfSource);
    source.completed = false;
    EXPECT_EQ(checkRoi(roi, source).samples, RoiSampleStatus::NotYetAvailable);
    roi.source = {"another"};
    EXPECT_EQ(checkRoi(roi, source).samples, RoiSampleStatus::WrongSource);
}

TEST(PhysicalRoiTest, InvalidSelectionAndSnapshot) {
    auto source = recording();
    PhysicalRoi roi{source.id, {{10}, {10}}, std::nullopt};
    EXPECT_EQ(checkRoi(roi, source).samples, RoiSampleStatus::InvalidSelection);
    roi.samples.end = {20};
    roi.band = BasebandBand{{0.0}, {std::numeric_limits<double>::infinity()}};
    EXPECT_EQ(checkRoi(roi, source).samples, RoiSampleStatus::InvalidSelection);
    roi.band = RfBand{{2.0}, {1.0}};
    EXPECT_EQ(checkRoi(roi, source).band, RoiBandStatus::NotChecked);
    roi.band.reset();
    source.segments.back().range.first = {19};
    EXPECT_EQ(checkRoi(roi, source).samples, RoiSampleStatus::InvalidSnapshot);
}

TEST(PhysicalRoiTest, UnknownBandDoesNotHideKnownOutsideBand) {
    auto source = recording();
    source.segments.front().metadata.centerFrequencyHz.reset();
    const PhysicalRoi roi{source.id, {{10}, {30}}, RfBand{{867'000'000.0}, {869'000'000.0}}};
    EXPECT_EQ(checkRoi(roi, source).band, RoiBandStatus::OutsideBand);
    source.segments.clear();
    EXPECT_EQ(checkRoi(roi, source).samples, RoiSampleStatus::Gap);
    EXPECT_EQ(checkRoi(roi, source).band, RoiBandStatus::NotChecked);
}

TEST(PhysicalRoiTest, MaximumIndicesAndUnknownFrequency) {
    constexpr auto maximum = std::numeric_limits<std::uint64_t>::max();
    const io::SourceSnapshot source{{"large"},
                                    {{maximum - 2}, {maximum}},
                                    true,
                                    {{{1}, {{maximum - 3}, {maximum}}, {0.0, std::nullopt}, std::nullopt}}};
    const PhysicalRoi roi{source.id, source.available, BasebandBand{{-1.0}, {1.0}}};
    EXPECT_EQ(checkRoi(roi, source).samples, RoiSampleStatus::Available);
    EXPECT_EQ(checkRoi(roi, source).band, RoiBandStatus::Unavailable);
}

} // namespace
} // namespace iqscope::coordinates
