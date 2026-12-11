#include "iqscope/fft/FrequencyGrid.hpp"

#include <cmath>
#include <limits>
#include <stdexcept>

namespace iqscope::fft {

FrequencyGrid::FrequencyGrid(std::size_t fftSize, io::RecordingMetadata metadata)
    : size_(fftSize), metadata_(metadata), spacingHz_(0.0) {
    if (size_ == 0 || size_ > static_cast<std::size_t>(std::numeric_limits<int>::max()) ||
        !coordinates::recordedBaseband(metadata_)) {
        throw std::invalid_argument("Invalid FFT frequency grid");
    }
    spacingHz_ = metadata_.sampleRateHz / static_cast<double>(size_);
    if (spacingHz_ <= 0.0 || !std::isfinite(spacingHz_)) {
        throw std::domain_error("Unrepresentable FFT bin spacing");
    }
}

std::size_t FrequencyGrid::size() const noexcept { return size_; }

double FrequencyGrid::spacingHz() const noexcept { return spacingHz_; }

const io::RecordingMetadata& FrequencyGrid::metadata() const noexcept { return metadata_; }

coordinates::BasebandFrequency FrequencyGrid::baseband(std::size_t centered) const {
    if (centered >= size_) {
        throw std::out_of_range("FFT bin outside frequency grid");
    }
    const auto dc = size_ / 2;
    const double bin = static_cast<double>(centered) - static_cast<double>(dc);
    return {bin * spacingHz_};
}

std::optional<coordinates::RfFrequency> FrequencyGrid::rf(std::size_t centered) const {
    return coordinates::toRf(baseband(centered), metadata_);
}

} // namespace iqscope::fft
