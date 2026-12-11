#pragma once

#include "iqscope/fft/Window.hpp"

#include <complex>
#include <cstddef>
#include <cstdint>
#include <span>

namespace iqscope::fft {

enum class SpectrumQuantity : std::uint8_t { Amplitude, TonePower, PowerSpectralDensity };

struct SpectrumDimensions {
    std::size_t fftSize;
    double sampleRateHz;
};

// Normalization for an unscaled forward complex DFT. M comes from the real
// window; N comes from the FFT, including intentional zero padding.
class SpectrumScale {
  public:
    SpectrumScale(const Window& window, SpectrumDimensions dimensions);

    [[nodiscard]] double enbwHz() const noexcept;
    [[nodiscard]] double enbwFftBins() const noexcept;

    // Input is native FFT order, output is centered. Both spans must have N
    // elements and disjoint storage. No allocation or intermediate shift.
    // Nonfinite or unrepresentable bins become NaN, never zero.
    void write(std::span<const std::complex<float>> native, SpectrumQuantity quantity,
               std::span<float> centered) const;

    // Center-of-real-window phase, radians in [-pi, pi). Validity is explicit;
    // zero/nonfinite or below-threshold tone power gives NaN and mask=0.
    void writePhase(std::span<const std::complex<float>> native, double minTonePower,
                    std::span<float> centered, std::span<std::uint8_t> valid) const;

  private:
    std::size_t windowSize_;
    std::size_t fftSize_;
    double amplitudeScale_;
    double powerScale_;
    double psdScale_;
    double enbwHz_;
    double enbwFftBins_;
};

// Explicit positive reference in the same units as value. Zero maps to -inf;
// negative/nonfinite input maps to NaN. No display floor or implicit dBFS.
[[nodiscard]] double powerToDb(double value, double reference);
[[nodiscard]] double amplitudeToDb(double value, double reference);

} // namespace iqscope::fft
