#include "iqscope/fft/Spectrum.hpp"

#include <cmath>
#include <limits>
#include <numbers>
#include <stdexcept>

namespace iqscope::fft {
namespace {

constexpr auto invalid = std::numeric_limits<float>::quiet_NaN();

bool positiveFinite(double value) noexcept { return std::isfinite(value) && value > 0.0; }

float representable(double value) noexcept {
    if (!std::isfinite(value) || std::abs(value) > std::numeric_limits<float>::max()) {
        return invalid;
    }
    return static_cast<float>(value);
}

double squaredMagnitude(std::complex<float> value) noexcept {
    const double re = value.real();
    const double im = value.imag();
    return re * re + im * im;
}

std::size_t nativeIndex(std::size_t centered, std::size_t size) noexcept {
    const auto dc = size / 2;
    return centered < dc ? size - dc + centered : centered - dc;
}

void validateSpans(std::size_t size, std::size_t input, std::size_t output) {
    if (input != size || output != size) {
        throw std::invalid_argument("Spectrum spans must match FFT size");
    }
}

double toDb(double value, double reference, double multiplier) {
    if (!positiveFinite(reference)) {
        throw std::invalid_argument("Invalid decibel reference");
    }
    if (!std::isfinite(value) || value < 0.0) {
        return std::numeric_limits<double>::quiet_NaN();
    }
    if (value == 0.0) {
        return -std::numeric_limits<double>::infinity();
    }
    // Difference of logs avoids overflow/underflow in the ratio.
    return multiplier * (std::log10(value) - std::log10(reference));
}

} // namespace

SpectrumScale::SpectrumScale(const Window& window, std::size_t fftSize, double sampleRateHz)
    : windowSize_(window.coefficients().size()), fftSize_(fftSize), amplitudeScale_(0.0),
      powerScale_(0.0), psdScale_(0.0), enbwHz_(0.0), enbwFftBins_(0.0) {
    if (windowSize_ == 0 || fftSize_ < windowSize_ || !positiveFinite(sampleRateHz)) {
        throw std::invalid_argument("Invalid spectrum size or sample rate");
    }
    const auto& metrics = window.metrics();
    amplitudeScale_ = 1.0 / metrics.sum;
    powerScale_ = amplitudeScale_ * amplitudeScale_;
    psdScale_ = (1.0 / metrics.sumSquares) / sampleRateHz;
    enbwHz_ = sampleRateHz * (metrics.sumSquares * powerScale_);
    enbwFftBins_ = static_cast<double>(fftSize_) * (metrics.sumSquares * powerScale_);
    if (!positiveFinite(amplitudeScale_) || !positiveFinite(powerScale_) ||
        !positiveFinite(psdScale_) || !positiveFinite(enbwHz_) || !positiveFinite(enbwFftBins_)) {
        throw std::domain_error("Unrepresentable spectrum normalization");
    }
}

double SpectrumScale::enbwHz() const noexcept { return enbwHz_; }

double SpectrumScale::enbwFftBins() const noexcept { return enbwFftBins_; }

void SpectrumScale::write(std::span<const std::complex<float>> native, SpectrumQuantity quantity,
                          std::span<float> centered) const {
    validateSpans(fftSize_, native.size(), centered.size());
    double scale = powerScale_;
    switch (quantity) {
    case SpectrumQuantity::Amplitude:
        scale = amplitudeScale_;
        break;
    case SpectrumQuantity::TonePower:
        break;
    case SpectrumQuantity::PowerSpectralDensity:
        scale = psdScale_;
        break;
    default:
        throw std::invalid_argument("Unknown spectrum quantity");
    }
    for (std::size_t i = 0; i < fftSize_; ++i) {
        const double power = squaredMagnitude(native[nativeIndex(i, fftSize_)]);
        const double value = quantity == SpectrumQuantity::Amplitude ? std::sqrt(power) : power;
        centered[i] = representable(value * scale);
    }
}

void SpectrumScale::writePhase(std::span<const std::complex<float>> native, double minTonePower,
                               std::span<float> centered, std::span<std::uint8_t> valid) const {
    validateSpans(fftSize_, native.size(), centered.size());
    if (valid.size() != fftSize_ || !std::isfinite(minTonePower) || minTonePower < 0.0) {
        throw std::invalid_argument("Invalid phase mask or power threshold");
    }
    const double center = static_cast<double>(windowSize_ - 1) / 2.0;
    for (std::size_t i = 0; i < fftSize_; ++i) {
        const auto value = native[nativeIndex(i, fftSize_)];
        const double power = squaredMagnitude(value) * powerScale_;
        if (!positiveFinite(power) || power < minTonePower) {
            centered[i] = invalid;
            valid[i] = 0;
            continue;
        }
        const double bin = static_cast<double>(i) - static_cast<double>(fftSize_ / 2);
        const double angle = std::atan2(static_cast<double>(value.imag()), static_cast<double>(value.real()));
        const double shift = 2.0 * std::numbers::pi * bin * center / static_cast<double>(fftSize_);
        double phase = std::remainder(angle + shift, 2.0 * std::numbers::pi);
        if (phase >= std::numbers::pi) {
            phase -= 2.0 * std::numbers::pi;
        }
        // Float rounding can land at the excluded positive endpoint.
        const float rounded = static_cast<float>(phase);
        centered[i] = rounded >= std::numbers::pi_v<float> ? -std::numbers::pi_v<float> : rounded;
        valid[i] = 1;
    }
}

double powerToDb(double value, double reference) { return toDb(value, reference, 10.0); }

double amplitudeToDb(double value, double reference) { return toDb(value, reference, 20.0); }

} // namespace iqscope::fft
