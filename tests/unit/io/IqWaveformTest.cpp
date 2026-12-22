#include "iqscope/io/IqWaveform.hpp"
#include "SyntheticIqSource.hpp"
#include "iqscope/io/IqSynthesizer.hpp"

#include <gtest/gtest.h>

namespace iqscope::io {
namespace {

TEST(IqWaveform, PreservesExtremaAcrossReadBlocks) {
    IqSynthesizer source(
        {"waveform"},
        {.sampleCount = 8195, .sampleRateHz = 1024.0, .amplitude = 0.8F, .waveform = IqTone{256.0}});
    const auto overview = readWaveform(source, {{0}, {8195}}, 1);
    const auto* points = std::get_if<std::vector<WaveformPoint>>(&overview);
    ASSERT_NE(points, nullptr);
    ASSERT_EQ(points->size(), 1U);
    EXPECT_EQ(points->front().first.value, 0U);
    EXPECT_EQ(points->front().end.value, 8195U);
    EXPECT_FLOAT_EQ(points->front().i.minimum, -0.8F);
    EXPECT_FLOAT_EQ(points->front().i.maximum, 0.8F);
    EXPECT_FLOAT_EQ(points->front().q.minimum, -0.8F);
    EXPECT_FLOAT_EQ(points->front().q.maximum, 0.8F);
    EXPECT_EQ(points->front().powerSampleCount, 8195U);
    EXPECT_NEAR(points->front().powerSum / 8195.0, 0.64, 1e-6);
    EXPECT_NEAR(points->front().peakPower, 0.64, 1e-6);
}

TEST(IqWaveform, PreservesPeakPowerInAnOverviewBucket) {
    test::SyntheticIqSource source;
    constexpr auto first = test::SyntheticIqSource::base;
    const SampleRange range{{first}, {first + 4}};
    source.publish(range);

    const auto overview = readWaveform(source, range, 1);
    const auto* points = std::get_if<std::vector<WaveformPoint>>(&overview);
    ASSERT_NE(points, nullptr);
    ASSERT_EQ(points->size(), 1U);
    EXPECT_EQ(points->front().powerSampleCount, 4U);
    EXPECT_DOUBLE_EQ(points->front().powerSum, 27.25);
    EXPECT_DOUBLE_EQ(points->front().peakPower, 20.0);
}

TEST(IqWaveform, DetailUsesActualSampleIndices) {
    IqSynthesizer source(
        {"waveform"},
        {.sampleCount = 32, .sampleRateHz = 1024.0, .amplitude = 0.8F, .waveform = IqTone{256.0}});
    const auto detail = readWaveform(source, {{5}, {9}}, 10);
    const auto* points = std::get_if<std::vector<WaveformPoint>>(&detail);
    ASSERT_NE(points, nullptr);
    ASSERT_EQ(points->size(), 4U);
    EXPECT_EQ(points->front().first.value, 5U);
    EXPECT_EQ(points->front().end.value, 6U);
    EXPECT_NEAR(points->front().i.minimum, 0.0F, 1e-6F);
    EXPECT_FLOAT_EQ(points->front().q.minimum, 0.8F);
    EXPECT_FLOAT_EQ(points->front().q.maximum, 0.8F);
    EXPECT_FLOAT_EQ(points->back().i.maximum, 0.8F);
}

} // namespace
} // namespace iqscope::io
