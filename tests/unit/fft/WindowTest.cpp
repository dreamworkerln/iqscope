#include "iqscope/fft/Window.hpp"

#include <gtest/gtest.h>

#include <array>
#include <limits>
#include <stdexcept>

namespace {

using iqscope::fft::Window;
using iqscope::fft::WindowType;
constexpr std::size_t budget = 8192;
constexpr std::array types{WindowType::Rectangular, WindowType::Hann, WindowType::Hamming,
                           WindowType::Blackman, WindowType::BlackmanHarris};

TEST(Window, RejectsInvalidSizeTypeAndBudget) {
    EXPECT_THROW((void)Window(WindowType::Hann, 0, budget), std::invalid_argument);
    EXPECT_THROW((void)Window(WindowType::Hann, std::numeric_limits<std::size_t>::max(), budget),
                 std::length_error);
    EXPECT_THROW((void)Window(WindowType::Hann, 8, 8 * sizeof(float) - 1), std::length_error);
    // Deliberately test rejection of an unnamed, representable enum value.
    // NOLINTNEXTLINE(clang-analyzer-optin.core.EnumCastOutOfRange)
    EXPECT_THROW((void)Window(static_cast<WindowType>(99), 8, budget), std::invalid_argument);
    const Window window(WindowType::Hann, 8, 8 * sizeof(float));
    EXPECT_EQ(window.coefficients().size(), 8U);
}

TEST(Window, SingleSampleIsUnity) {
    for (const auto type : types) {
        const Window window(type, 1, budget);
        EXPECT_EQ(window.type(), type);
        EXPECT_EQ(window.coefficients().front(), 1.0F);
        EXPECT_EQ(window.metrics().sum, 1.0);
        EXPECT_EQ(window.metrics().sumSquares, 1.0);
        EXPECT_EQ(window.metrics().coherentGain, 1.0);
        EXPECT_EQ(window.metrics().enbwBins, 1.0);
    }
}

TEST(Window, PeriodicFourSampleCoefficients) {
    constexpr std::array<std::array<float, 4>, 5> expected{{
        {1.0F, 1.0F, 1.0F, 1.0F},
        {0.0F, 0.5F, 1.0F, 0.5F},
        {0.08F, 0.54F, 1.0F, 0.54F},
        {0.0F, 0.34F, 1.0F, 0.34F},
        {0.00006F, 0.21747F, 1.0F, 0.21747F},
    }};
    for (std::size_t i = 0; i < types.size(); ++i) {
        const Window window(types[i], 4, budget);
        for (std::size_t j = 0; j < expected[i].size(); ++j) {
            EXPECT_NEAR(window.coefficients()[j], expected[i][j], 0.000001F);
        }
    }
}

TEST(Window, ClassicalGainAndNoiseBandwidth) {
    constexpr std::array gains{1.0, 0.5, 0.54, 0.42, 0.35875};
    constexpr std::array enbw{1.0, 1.5, 1.36282578875, 1.72675736961, 2.00435293822};
    for (const auto size : {127U, 128U, 1024U}) {
        for (std::size_t i = 0; i < types.size(); ++i) {
            const Window window(types[i], size, budget);
            EXPECT_NEAR(window.metrics().coherentGain, gains[i], 0.0000001);
            EXPECT_NEAR(window.metrics().enbwBins, enbw[i], 0.000001);
        }
    }
}

TEST(Window, MetricsUseActualShortWindowCoefficients) {
    const Window window(WindowType::Hann, 2, budget);
    EXPECT_EQ(window.coefficients()[0], 0.0F);
    EXPECT_EQ(window.coefficients()[1], 1.0F);
    EXPECT_EQ(window.metrics().sum, 1.0);
    EXPECT_EQ(window.metrics().sumSquares, 1.0);
    EXPECT_EQ(window.metrics().coherentGain, 0.5);
    EXPECT_EQ(window.metrics().enbwBins, 2.0);
}

TEST(Window, PeriodicSymmetryAndNonnegativeWeights) {
    for (const auto type : types) {
        for (const auto size : {3U, 7U, 16U}) {
            const Window window(type, size, budget);
            const auto weights = window.coefficients();
            for (std::size_t i = 1; i < weights.size(); ++i) {
                EXPECT_NEAR(weights[i], weights[weights.size() - i], 0.000001F);
                EXPECT_TRUE(weights[i] >= 0.0F && weights[i] <= 1.0F);
            }
        }
    }
}

} // namespace
