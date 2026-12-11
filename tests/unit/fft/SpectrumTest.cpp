#include "iqscope/fft/Spectrum.hpp"
#include "iqscope/fft/FftContext.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numbers>
#include <numeric>
#include <stdexcept>
#include <vector>

namespace {

using iqscope::fft::FftContext;
using iqscope::fft::FftPlanManager;
using iqscope::fft::SpectrumQuantity;
using iqscope::fft::SpectrumScale;
using iqscope::fft::Window;
using iqscope::fft::WindowType;
using Complex = std::complex<float>;
constexpr std::size_t budget = 8192;
constexpr double fs = 2000.0;

TEST(Spectrum, RejectsInvalidParameters) {
    const Window window(WindowType::Hann, 4, budget);
    EXPECT_THROW((void)SpectrumScale(window, {.fftSize = 3, .sampleRateHz = fs}), std::invalid_argument);
    EXPECT_THROW((void)SpectrumScale(window, {.fftSize = 4, .sampleRateHz = 0}), std::invalid_argument);
    const auto infinity = std::numeric_limits<double>::infinity();
    EXPECT_THROW((void)SpectrumScale(window, {.fftSize = 4, .sampleRateHz = infinity}),
                 std::invalid_argument);
    const SpectrumScale scale(window, {.fftSize = 4, .sampleRateHz = fs});
    const std::array<Complex, 4> input{};
    std::array<float, 4> output{};
    std::array<std::uint8_t, 4> mask{};
    EXPECT_THROW(scale.write(input, SpectrumQuantity::Amplitude, std::span<float>(output).first(3)),
                 std::invalid_argument);
    // Deliberately test rejection of an unnamed, representable enum value.
    // NOLINTNEXTLINE(clang-analyzer-optin.core.EnumCastOutOfRange)
    EXPECT_THROW(scale.write(input, static_cast<SpectrumQuantity>(99), output), std::invalid_argument);
    EXPECT_THROW(scale.writePhase(input, -1.0, output, mask), std::invalid_argument);
    EXPECT_THROW(scale.writePhase(input, 0.0, output, std::span<std::uint8_t>(mask).first(3)),
                 std::invalid_argument);
}

TEST(Spectrum, CenteredOddAndEvenOrder) {
    const Window window(WindowType::Rectangular, 1, budget);
    for (const auto size : {1U, 5U, 6U}) {
        const SpectrumScale scale(window, {.fftSize = size, .sampleRateHz = fs});
        std::vector<Complex> input(size);
        for (std::size_t i = 0; i < size; ++i) {
            input[i] = {static_cast<float>(i + 1), 0.0F};
        }
        std::vector<float> output(size);
        scale.write(input, SpectrumQuantity::Amplitude, output);
        for (std::size_t i = 0; i < size; ++i) {
            EXPECT_EQ(output[i], static_cast<float>((i + (size + 1) / 2) % size + 1));
        }
    }
}

TEST(Spectrum, ToneAmplitudeAndPaddingForAllWindows) {
    FftPlanManager manager;
    constexpr std::array types{WindowType::Rectangular, WindowType::Hann, WindowType::Hamming,
                               WindowType::Blackman, WindowType::BlackmanHarris};
    for (const auto type : types) {
        const Window window(type, 32, budget);
        for (const auto size : {32U, 64U, 128U}) {
            FftContext context(manager, size, budget);
            auto input = context.input();
            std::ranges::fill(input, Complex{});
            const auto weights = window.coefficients();
            for (std::size_t i = 0; i < weights.size(); ++i) {
                const double angle = -2.0 * std::numbers::pi * static_cast<double>(i) / 8.0;
                input[i] = weights[i] * 0.25F *
                           Complex{static_cast<float>(std::cos(angle)), static_cast<float>(std::sin(angle))};
            }
            const auto native = context.execute();
            const SpectrumScale scale(window, {.fftSize = size, .sampleRateHz = fs});
            std::vector<float> output(size);
            const auto peak = size / 2 - size / 8;
            scale.write(native, SpectrumQuantity::Amplitude, output);
            EXPECT_NEAR(output[peak], 0.25F, 0.000001F);
            scale.write(native, SpectrumQuantity::TonePower, output);
            EXPECT_NEAR(output[peak], 0.0625F, 0.000001F);
            scale.write(native, SpectrumQuantity::PowerSpectralDensity, output);
            EXPECT_NEAR(static_cast<double>(output[peak]) * scale.enbwHz(), 0.0625, 0.000001);
            EXPECT_NEAR(scale.enbwHz(), window.metrics().enbwBins * fs / 32.0, 0.000001);
            EXPECT_NEAR(scale.enbwFftBins(), scale.enbwHz() * static_cast<double>(size) / fs, 0.000001);
        }
    }
}

TEST(Spectrum, PsdIntegralMatchesWeightedEnergy) {
    FftPlanManager manager;
    const Window window(WindowType::BlackmanHarris, 15, budget);
    for (const auto size : {15U, 31U, 64U}) {
        FftContext context(manager, size, budget);
        auto input = context.input();
        std::ranges::fill(input, Complex{});
        double energy = 0.0;
        for (std::size_t i = 0; i < window.coefficients().size(); ++i) {
            const auto index = static_cast<float>(i);
            input[i] = window.coefficients()[i] * Complex{std::sin(index), std::cos(index * 0.3F)};
            energy += static_cast<double>(std::norm(input[i]));
        }
        const SpectrumScale scale(window, {.fftSize = size, .sampleRateHz = fs});
        std::vector<float> output(size);
        scale.write(context.execute(), SpectrumQuantity::PowerSpectralDensity, output);
        const double integrated =
            std::accumulate(output.begin(), output.end(), 0.0) * fs / static_cast<double>(size);
        EXPECT_NEAR(integrated, energy / window.metrics().sumSquares, 0.000001);
    }
}

TEST(Spectrum, CenterReferencedPhaseAndValidity) {
    const Window window(WindowType::Rectangular, 3, budget);
    const SpectrumScale scale(window, {.fftSize = 5, .sampleRateHz = fs});
    const std::array<Complex, 5> input{{{0.0F, 0.0F},
                                        {3.0F, 0.0F},
                                        {0.01F, 0.0F},
                                        {std::numeric_limits<float>::quiet_NaN(), 0.0F},
                                        {3.0F, 0.0F}}};
    std::array<float, 5> output{};
    std::array<std::uint8_t, 5> valid{};
    scale.writePhase(input, 0.01, output, valid);
    EXPECT_EQ(valid[0], 0U);
    EXPECT_TRUE(std::isnan(output[0]));
    EXPECT_EQ(valid[1], 1U);
    EXPECT_NEAR(output[1], -2.0 * std::numbers::pi / 5.0, 0.000001);
    EXPECT_EQ(valid[2], 0U);
    EXPECT_TRUE(std::isnan(output[2]));
    EXPECT_EQ(valid[3], 1U);
    EXPECT_NEAR(output[3], 2.0 * std::numbers::pi / 5.0, 0.000001);
    EXPECT_EQ(valid[4], 0U);
    EXPECT_TRUE(std::isnan(output[4]));
}

TEST(Spectrum, InvalidAndOverflowingBinsAreNotZero) {
    const Window window(WindowType::Rectangular, 1, budget);
    const SpectrumScale scale(window, {.fftSize = 3, .sampleRateHz = fs});
    const std::array<Complex, 3> input{
        {{}, {std::numeric_limits<float>::max(), 0.0F}, {std::numeric_limits<float>::infinity(), 0.0F}}};
    std::array<float, 3> output{};
    scale.write(input, SpectrumQuantity::TonePower, output);
    EXPECT_TRUE(std::isnan(output[0]));
    EXPECT_EQ(output[1], 0.0F);
    EXPECT_TRUE(std::isnan(output[2]));
}

TEST(Spectrum, ExplicitDecibelReference) {
    using iqscope::fft::amplitudeToDb;
    using iqscope::fft::powerToDb;
    EXPECT_NEAR(amplitudeToDb(0.5, 1.0), -6.020599913, 0.000001);
    EXPECT_NEAR(powerToDb(0.25, 1.0), -6.020599913, 0.000001);
    EXPECT_EQ(powerToDb(4.0, 4.0), 0.0);
    EXPECT_EQ(powerToDb(0.0, 1.0), -std::numeric_limits<double>::infinity());
    EXPECT_TRUE(std::isnan(powerToDb(-1.0, 1.0)));
    EXPECT_TRUE(std::isnan(amplitudeToDb(std::numeric_limits<double>::infinity(), 1.0)));
    EXPECT_THROW((void)powerToDb(1.0, 0.0), std::invalid_argument);
    EXPECT_NEAR(powerToDb(1e300, 1e-300), 6000.0, 0.000001);
}

} // namespace
