#pragma once

#include "iqscope/coordinates/FrequencyCoordinates.hpp"

#include <cstddef>

namespace iqscope::fft {

// Centered index -> native FFTW index, valid for odd and even N.
// Precondition: size > 0 and centered < size. No addition overflow.
[[nodiscard]] constexpr std::size_t nativeBinIndex(std::size_t centered, std::size_t size) noexcept {
    const auto dc = size / 2;
    return centered < dc ? size - dc + centered : centered - dc;
}

class FrequencyGrid {
  public:
    FrequencyGrid(std::size_t fftSize, io::RecordingMetadata metadata);

    [[nodiscard]] std::size_t size() const noexcept;
    [[nodiscard]] double spacingHz() const noexcept;
    [[nodiscard]] const io::RecordingMetadata& metadata() const noexcept;
    [[nodiscard]] coordinates::BasebandFrequency baseband(std::size_t centered) const;
    [[nodiscard]] std::optional<coordinates::RfFrequency> rf(std::size_t centered) const;

  private:
    std::size_t size_;
    io::RecordingMetadata metadata_;
    double spacingHz_;
};

} // namespace iqscope::fft
