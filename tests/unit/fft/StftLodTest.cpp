#include "iqscope/fft/StftLod.hpp"
#include "iqscope/io/IqSynthesizer.hpp"

#include <algorithm>
#include <gtest/gtest.h>

namespace iqscope::fft {
namespace {

TEST(StftLod, ReducesAllExactFramesAndReportsSparseTailCoverage) {
    constexpr std::size_t n = 64;
    constexpr std::size_t hop = 32;
    const io::IqSynthesizer source(
        {"lod-test"},
        {.sampleCount = n + 9 * hop, .sampleRateHz = 1024.0, .waveform = io::IqLinearChirp{-200.0, 200.0}});
    const auto snapshot = source.snapshot();
    const auto segment = snapshot.segments.front().id;
    StftTileSettings settings{n, hop, WindowType::Hann, SpectrumQuantity::TonePower, 12 * n * sizeof(float)};
    const auto base = planStftTile(snapshot, segment, 1, settings, 0);
    if (!base) {
        FAIL() << "Missing value: base";
    }
    settings.lod.level = 2;
    const auto maximum = planStftTile(snapshot, segment, 1, settings, 0);
    settings.lod.reduction = StftLodReduction::Mean;
    const auto mean = planStftTile(snapshot, segment, 1, settings, 0);
    settings.lod.mode = StftLodMode::Sparse;
    settings.lod.previewSamples = 1;
    const auto sparse = planStftTile(snapshot, segment, 1, settings, 0);
    if (!maximum || !mean || !sparse) {
        FAIL() << "Missing an STFT LOD plan";
    }
    EXPECT_NE(maximum->key(), mean->key());
    EXPECT_NE(mean->key(), sparse->key());

    FftPlanManager manager;
    FftContext context(manager, n, 2 * n * sizeof(std::complex<float>));
    Window window(settings.window, n, n * sizeof(float));
    const auto compute = [&](const StftTilePlan& plan) {
        return StftLodEngine::compute(source, plan, context, window);
    };
    const auto baseResult = compute(*base);
    const auto maxResult = compute(*maximum);
    const auto meanResult = compute(*mean);
    const auto sparseResult = compute(*sparse);
    ASSERT_TRUE(std::holds_alternative<StftBlock>(baseResult));
    ASSERT_TRUE(std::holds_alternative<StftBlock>(maxResult));
    ASSERT_TRUE(std::holds_alternative<StftBlock>(meanResult));
    ASSERT_TRUE(std::holds_alternative<StftBlock>(sparseResult));
    const auto& preview = std::get<StftBlock>(sparseResult);
    const auto& exact = std::get<StftBlock>(meanResult);
    ASSERT_EQ(exact.metadata().coverage.size(), 3U);
    ASSERT_EQ(preview.metadata().coverage.size(), 3U);
    ASSERT_EQ(exact.realBins().size(), 3 * n);
    ASSERT_EQ(preview.realBins().size(), 3 * n);

    const auto baseBins = std::get<StftBlock>(baseResult).realBins();
    for (std::size_t row = 0; row < 3; ++row) {
        const auto first = row * 4;
        const auto count = std::min<std::size_t>(4, 10 - first);
        const auto& coverage = exact.metadata().coverage[row];
        EXPECT_EQ(coverage.firstFrame, first);
        EXPECT_EQ(coverage.expectedFrames, 4U);
        EXPECT_EQ(coverage.availableFrames, count);
        EXPECT_EQ(coverage.observedFrames, count);
        EXPECT_EQ(preview.metadata().coverage[row].observedFrames, 1U);
        for (std::size_t bin = 0; bin < n; ++bin) {
            double sum = 0;
            auto max = baseBins[first * n + bin];
            for (std::size_t f = first; f < first + count; ++f) {
                const auto value = baseBins[f * n + bin];
                sum += value;
                max = std::max(max, value);
            }
            EXPECT_FLOAT_EQ(exact.realBins()[row * n + bin],
                            static_cast<float>(sum / static_cast<double>(count)));
            EXPECT_FLOAT_EQ(std::get<StftBlock>(maxResult).realBins()[row * n + bin], max);
            EXPECT_FLOAT_EQ(preview.realBins()[row * n + bin], baseBins[(first + count / 2) * n + bin]);
        }
    }
}

} // namespace
} // namespace iqscope::fft
