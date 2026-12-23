#include "iqscope/fft/SpectrumResult.hpp"

#include "iqscope/fft/FftContext.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace {
namespace io = iqscope::io;
namespace coordinates = iqscope::coordinates;
using iqscope::fft::FftContext;
using iqscope::fft::FftPlanManager;
using iqscope::fft::FrequencyGrid;
using iqscope::fft::nativeBinIndex;
using iqscope::fft::SpectrumQuantity;
using iqscope::fft::SpectrumResult;
using iqscope::fft::Window;
using iqscope::fft::WindowType;
using Complex = std::complex<float>;
constexpr std::size_t budget = 1024;

TEST(FrequencyGrid, EvenOddAndSingleBin) {
    for (const auto n : {1U, 5U, 6U}) {
        const FrequencyGrid grid(n, {1200.0, 1000000.0});
        const auto dc = n / 2;
        EXPECT_EQ(grid.baseband(dc).hz, 0.0);
        for (std::size_t i = 0; i < n; ++i) {
            const double expected =
                (static_cast<double>(i) - static_cast<double>(dc)) * 1200.0 / static_cast<double>(n);
            EXPECT_NEAR(grid.baseband(i).hz, expected, 1e-10);
            EXPECT_EQ(grid.rf(i), std::optional<coordinates::RfFrequency>{{1000000.0 + expected}});
            EXPECT_EQ(nativeBinIndex(i, n), (i + (n + 1) / 2) % n);
        }
    }
}

TEST(FrequencyGrid, UnknownRfAndInvalidGrid) {
    const FrequencyGrid grid(4, {1000.0, std::nullopt});
    EXPECT_EQ(grid.rf(0), std::nullopt);
    EXPECT_THROW((void)grid.baseband(4), std::out_of_range);
    EXPECT_THROW((void)FrequencyGrid(0, {1000.0, std::nullopt}), std::invalid_argument);
    EXPECT_THROW((void)FrequencyGrid(4, {0.0, std::nullopt}), std::invalid_argument);
}

TEST(SpectrumResult, OwnsCenteredComplexAndRealData) {
    const io::SignalSegment segment{{7}, {{10}, {30}}, {1000.0, 5000.0}, std::nullopt};
    const Window window(WindowType::Rectangular, 2, budget);
    std::array<Complex, 5> native{{{1, 0}, {2, 0}, {3, 0}, {4, 0}, {5, 0}}};
    const SpectrumResult complex({{"source"}, {{12}, {14}}, std::monostate{}, budget}, segment, window,
                                 native);
    const SpectrumResult real({{"source"}, {{12}, {14}}, SpectrumQuantity::Amplitude, budget}, segment,
                              window, native);
    native.fill({});
    EXPECT_EQ(complex.complexBins().size(), 5U);
    EXPECT_TRUE(complex.realBins().empty());
    EXPECT_TRUE(real.complexBins().empty());
    for (std::size_t i = 0; i < 5; ++i) {
        EXPECT_EQ(real.realBins()[i], complex.complexBins()[i].real() / 2.0F);
    }
    EXPECT_EQ(complex.complexBins()[0], Complex(4, 0));
    EXPECT_EQ(real.metadata().source.value, "source");
    EXPECT_EQ(real.metadata().segment.value, 7U);
    EXPECT_EQ(real.metadata().samples.count(), 2U);
    EXPECT_EQ(real.metadata().center.whole.value, 12U);
    EXPECT_TRUE(real.metadata().center.half);
    EXPECT_EQ(real.metadata().frequency.size(), 5U);
    EXPECT_EQ(real.metadata().windowMetrics.sum, 2.0);
}

TEST(SpectrumResult, RejectsCrossSegmentAndInsufficientBudget) {
    const io::SignalSegment segment{{1}, {{10}, {20}}, {1000.0, std::nullopt}, std::nullopt};
    const Window window(WindowType::Hann, 2, budget);
    const std::array<Complex, 4> native{};
    const auto create = [&](io::SampleRange samples, SpectrumResult::Quantity quantity, std::size_t bytes) {
        return SpectrumResult({{"s"}, samples, quantity, bytes}, segment, window, native);
    };
    EXPECT_THROW((void)create({{19}, {21}}, std::monostate{}, budget), std::invalid_argument);
    EXPECT_THROW((void)create({{10}, {13}}, std::monostate{}, budget), std::invalid_argument);
    EXPECT_THROW((void)create({{10}, {12}}, std::monostate{}, 31), std::length_error);
    EXPECT_THROW((void)create({{10}, {12}}, SpectrumQuantity::TonePower, 15), std::length_error);
}

TEST(SpectrumResult, ExactCenterBeyondDoubleIntegerRange) {
    constexpr std::uint64_t first = (std::uint64_t{1} << 53U) + 1;
    const io::SignalSegment segment{{1}, {{first}, {first + 10}}, {1000.0, std::nullopt}, std::nullopt};
    const Window window(WindowType::Rectangular, 4, budget);
    const std::array<Complex, 4> native{};
    const SpectrumResult result({{"s"}, {{first}, {first + 4}}, SpectrumQuantity::TonePower, budget}, segment,
                                window, native);
    EXPECT_EQ(result.metadata().center.whole.value, first + 1);
    EXPECT_TRUE(result.metadata().center.half);
}
TEST(SpectrumResult, PhysicalTonePeakForOddAndEvenFft) {
    FftPlanManager manager;
    for (const auto size : {5U, 8U}) {
        const io::SignalSegment segment{{1}, {{0}, {size}}, {8000.0, 1000000.0}, std::nullopt};
        const Window window(WindowType::Rectangular, size, budget);
        FftContext context(manager, size, budget);
        for (const int signedBin : {-2, 1}) {
            for (std::size_t i = 0; i < size; ++i) {
                const double angle = 2.0 * std::numbers::pi * static_cast<double>(signedBin) *
                                     static_cast<double>(i) / static_cast<double>(size);
                context.input()[i] = {static_cast<float>(std::cos(angle)),
                                      static_cast<float>(std::sin(angle))};
            }
            const SpectrumResult result({{"s"}, segment.range, SpectrumQuantity::Amplitude, budget}, segment,
                                        window, context.execute());
            const auto bins = result.realBins();
            const auto peak = static_cast<std::size_t>(std::ranges::max_element(bins) - bins.begin());
            const double frequency = static_cast<double>(signedBin) * 8000.0 / static_cast<double>(size);
            EXPECT_NEAR(bins[peak], 1.0F, 0.000001F);
            EXPECT_NEAR(result.metadata().frequency.baseband(peak).hz, frequency, 1e-10);
            EXPECT_EQ(result.metadata().frequency.rf(peak),
                      std::optional<coordinates::RfFrequency>{{1000000.0 + frequency}});
        }
    }
}

} // namespace
