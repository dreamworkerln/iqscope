#include "iqscope/fft/StftEngine.hpp"

#include "../io/SyntheticIqSource.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace {
using namespace iqscope::fft;
namespace io = iqscope::io;
using io::test::SyntheticIqSource;
constexpr auto base = SyntheticIqSource::base;
constexpr std::size_t budget = 4096;

StftRequest requestFor(const SyntheticIqSource& source, std::uint64_t hop, StftFrameRange frames) {
    const auto snapshot = source.snapshot();
    return {snapshot.id, snapshot.segments.at(0), hop, frames, SpectrumQuantity::TonePower, budget};
}

TEST(StftEngine, FrameMajorMatchesIndependentDftAndOwnsData) {
    SyntheticIqSource source;
    source.publish({{base}, {base + 4}});
    FftPlanManager manager;
    FftContext context(manager, 3, budget);
    const Window window(WindowType::Hamming, 3, budget);
    auto request = requestFor(source, 1, {0, 2});
    request.quantity = std::monostate{};
    const auto result = StftEngine::compute(source, request, context, window);
    const auto& block = std::get<StftBlock>(result);
    const auto original = source.acquireSamples({{base}, {base + 4}});
    const auto& samples = std::get<io::SampleBlock>(original);
    std::array<std::complex<float>, 6> expected{};
    for (std::size_t row = 0; row < 2; ++row) {
        for (std::size_t k = 0; k < 3; ++k) {
            std::complex<double> sum{};
            for (std::size_t j = 0; j < 3; ++j) {
                const auto x = samples.at(row + j);
                const double angle =
                    -2.0 * std::numbers::pi * (static_cast<double>(k) - 1.0) * static_cast<double>(j) / 3.0;
                sum += std::complex<double>(x.i, x.q) * static_cast<double>(window.coefficients()[j]) *
                       std::polar(1.0, angle);
            }
            expected[row * 3 + k] = static_cast<std::complex<float>>(sum);
        }
    }
    std::ranges::fill(context.input(), std::complex<float>{});
    (void)context.execute();
    EXPECT_EQ(block.complexBins().size(), expected.size());
    EXPECT_TRUE(block.realBins().empty());
    for (std::size_t i = 0; i < expected.size(); ++i) {
        EXPECT_NEAR(std::abs(block.complexBins()[i] - expected[i]), 0.0F, 1e-5F);
    }
    EXPECT_EQ(block.metadata().grid.frameCenter(1).whole.value, base + 2);
    EXPECT_EQ(block.metadata().frequency.baseband(1).hz, 0.0);
    EXPECT_EQ(std::get<io::SampleBlock>(source.acquireSamples({{base}, {base + 4}})).at(1).q, 4.0F);
}

TEST(StftEngine, SplitRequestsMatchAndRetainAbsoluteFrameIndices) {
    SyntheticIqSource source;
    source.publish({{base}, {base + 4}});
    FftPlanManager manager;
    FftContext context(manager, 2, budget);
    const Window window(WindowType::Rectangular, 2, budget);
    auto request = requestFor(source, 1, {0, 3});
    const auto all = StftEngine::compute(source, request, context, window);
    const auto& block = std::get<StftBlock>(all);
    for (std::uint64_t frame = 0; frame < 3; ++frame) {
        request.frames = {frame, frame + 1};
        const auto part = StftEngine::compute(source, request, context, window);
        const auto& single = std::get<StftBlock>(part);
        EXPECT_EQ(single.metadata().frames.first, frame);
        EXPECT_EQ(single.metadata().grid.frameSamples(frame).first.value, base + frame);
        for (std::size_t k = 0; k < 2; ++k) {
            EXPECT_EQ(single.realBins()[k], block.realBins()[static_cast<std::size_t>(frame) * 2 + k]);
        }
    }
    EXPECT_NEAR(block.realBins()[0], 7.3125F, 1e-6F);
    EXPECT_NEAR(block.realBins()[1], 3.3125F, 1e-6F);
}

TEST(StftEngine, SparseFramesDoNotInventCoverage) {
    SyntheticIqSource source;
    source.publish({{base}, {base + 4}});
    FftPlanManager manager;
    FftContext context(manager, 1, budget);
    const Window window(WindowType::Hann, 1, budget);
    const auto request = requestFor(source, 3, {0, 2});
    const auto result = StftEngine::compute(source, request, context, window);
    const auto& block = std::get<StftBlock>(result);
    EXPECT_TRUE(block.metadata().grid.sparse());
    EXPECT_EQ(block.realBins().size(), 2U);
    EXPECT_EQ(block.realBins()[0], 1.25F);
    EXPECT_EQ(block.realBins()[1], 5.0F);
    EXPECT_EQ(block.metadata().grid.frameSamples(1).first.value, base + 3);
}

TEST(StftEngine, RejectsPartialFramesAndBudgetOverrun) {
    SyntheticIqSource source;
    source.publish({{base}, {base + 4}});
    FftPlanManager manager;
    FftContext context(manager, 2, budget);
    const Window window(WindowType::Hann, 2, budget);
    auto request = requestFor(source, 1, {0, 4});
    EXPECT_EQ(std::get<io::ReadError>(StftEngine::compute(source, request, context, window)),
              io::ReadError::InvalidRange);
    request.frames = {2, 2};
    EXPECT_EQ(std::get<io::ReadError>(StftEngine::compute(source, request, context, window)),
              io::ReadError::InvalidRange);
    request.frames = {2, 1};
    EXPECT_EQ(std::get<io::ReadError>(StftEngine::compute(source, request, context, window)),
              io::ReadError::InvalidRange);
    request.frames = {0, 3};
    const Window wrongWindow(WindowType::Hann, 1, budget);
    EXPECT_EQ(std::get<io::ReadError>(StftEngine::compute(source, request, context, wrongWindow)),
              io::ReadError::InvalidRange);
    request.payloadBudgetBytes = 23;
    EXPECT_THROW((void)StftEngine::compute(source, request, context, window), std::length_error);
    request.payloadBudgetBytes = 24;
    EXPECT_TRUE(std::holds_alternative<StftBlock>(StftEngine::compute(source, request, context, window)));
}

TEST(StftEngine, ReadErrorsAndCancellationDiscardBlock) {
    SyntheticIqSource source;
    source.publish({{base}, {base + 2}});
    FftPlanManager manager;
    FftContext context(manager, 2, budget);
    const Window window(WindowType::Rectangular, 2, budget);
    auto request = requestFor(source, 2, {0, 2});
    request.segment.range.end.value = base + 4;
    EXPECT_EQ(std::get<io::ReadError>(StftEngine::compute(source, request, context, window)),
              io::ReadError::NotYetAvailable);
    source.publish({{base + 1}, {base + 4}});
    EXPECT_EQ(std::get<io::ReadError>(StftEngine::compute(source, request, context, window)),
              io::ReadError::Evicted);
    request.frames = {1, 2};
    request.source.value = "wrong";
    EXPECT_EQ(std::get<io::ReadError>(StftEngine::compute(source, request, context, window)),
              io::ReadError::Discontinuity);
    std::stop_source stop;
    stop.request_stop();
    EXPECT_EQ(
        std::get<io::ReadError>(StftEngine::compute(source, request, context, window, stop.get_token())),
        io::ReadError::Cancelled);
}

TEST(StftEngine, PsdIntegratesToWindowedPower) {
    SyntheticIqSource source;
    source.publish({{base}, {base + 4}});
    FftPlanManager manager;
    FftContext context(manager, 4, budget);
    const Window window(WindowType::BlackmanHarris, 4, budget);
    auto request = requestFor(source, 4, {0, 1});
    request.quantity = SpectrumQuantity::PowerSpectralDensity;
    const auto result = StftEngine::compute(source, request, context, window);
    const auto& block = std::get<StftBlock>(result);
    const auto read = source.acquireSamples({{base}, {base + 4}});
    const auto& samples = std::get<io::SampleBlock>(read);
    double expected = 0.0;
    double integral = 0.0;
    for (std::size_t i = 0; i < 4; ++i) {
        const auto x = samples.at(i);
        const double w = window.coefficients()[i];
        expected += (static_cast<double>(x.i) * x.i + static_cast<double>(x.q) * x.q) * w * w;
        integral += static_cast<double>(block.realBins()[i]) * block.metadata().frequency.spacingHz();
    }
    EXPECT_NEAR(integral, expected / window.metrics().sumSquares, 1e-5);
}

TEST(StftEngine, DoesNotCrossSegmentOrGap) {
    SyntheticIqSource source;
    source.publish({{base}, {SyntheticIqSource::limit}}, true);
    FftPlanManager manager;
    FftContext context(manager, 2, budget);
    const Window window(WindowType::Rectangular, 2, budget);
    auto request = requestFor(source, 1, {3, 4});
    EXPECT_EQ(std::get<io::ReadError>(StftEngine::compute(source, request, context, window)),
              io::ReadError::InvalidRange);
    // Even incorrect caller metadata cannot make the reader bridge a gap.
    request.segment.range.end.value = base + 7;
    EXPECT_EQ(std::get<io::ReadError>(StftEngine::compute(source, request, context, window)),
              io::ReadError::Discontinuity);
    request.frames = {5, 6};
    EXPECT_EQ(std::get<io::ReadError>(StftEngine::compute(source, request, context, window)),
              io::ReadError::Discontinuity);
    request.frames = {0, 1};
    const auto snapshot = source.snapshot();
    request.segment = snapshot.segments.at(1);
    const auto result = StftEngine::compute(source, request, context, window);
    const auto& block = std::get<StftBlock>(result);
    EXPECT_EQ(block.metadata().segment.value, 2U);
    EXPECT_EQ(block.metadata().frequency.spacingHz(), 1000.0);
}

} // namespace
