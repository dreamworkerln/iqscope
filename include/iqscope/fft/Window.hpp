#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace iqscope::fft {

enum class WindowType : std::uint8_t { Rectangular, Hann, Hamming, Blackman, BlackmanHarris };

struct WindowMetrics {
    double sum;
    double sumSquares;
    double coherentGain;
    // In bins of the real window, not of a zero-padded FFT.
    double enbwBins;
};

// Periodic coefficients, stored once and reused. A one-sample window is
// unity for every type. The budget covers coefficient storage only.
class Window {
  public:
    Window(WindowType type, std::size_t windowSize, std::size_t coefficientBudgetBytes);

    [[nodiscard]] WindowType type() const noexcept;
    [[nodiscard]] std::span<const float> coefficients() const noexcept;
    [[nodiscard]] const WindowMetrics& metrics() const noexcept;

  private:
    WindowType type_;
    std::vector<float> coefficients_;
    WindowMetrics metrics_{};
};

} // namespace iqscope::fft
