#include "iqscope/fft/StftGrid.hpp"

#include <algorithm>
#include <limits>
#include <stdexcept>

namespace iqscope::fft {

StftGrid::StftGrid(io::SampleRange segment, std::uint64_t windowSize, std::uint64_t hopSize)
    : segment_(segment), windowSize_(windowSize), hopSize_(hopSize) {
    if (!segment_.valid() || windowSize_ == 0 ||
        windowSize_ > static_cast<std::uint64_t>(std::numeric_limits<int>::max()) || hopSize_ == 0) {
        throw std::invalid_argument("Invalid STFT grid");
    }
    if (segment_.count() >= windowSize_) {
        frameCount_ = (segment_.count() - windowSize_) / hopSize_ + 1;
    }
}

io::SampleRange StftGrid::segment() const noexcept { return segment_; }

std::uint64_t StftGrid::windowSize() const noexcept { return windowSize_; }

std::uint64_t StftGrid::hopSize() const noexcept { return hopSize_; }

std::uint64_t StftGrid::frameCount() const noexcept { return frameCount_; }

bool StftGrid::sparse() const noexcept { return hopSize_ > windowSize_; }

io::SampleRange StftGrid::frameSamples(std::uint64_t frame) const {
    if (frame >= frameCount_) {
        throw std::out_of_range("STFT frame outside segment");
    }
    // The frame-count bound proves frame*hop <= segment.count()-windowSize.
    // Both additions therefore fit, even at UINT64_MAX segment.end.
    const auto first = segment_.first.value + frame * hopSize_;
    return {{first}, {first + windowSize_}};
}

coordinates::SamplePosition StftGrid::frameCenter(std::uint64_t frame) const {
    const auto samples = frameSamples(frame);
    const auto span = windowSize_ - 1;
    return {{samples.first.value + span / 2}, span % 2 != 0};
}

std::uint64_t StftGrid::lowerBound(std::uint64_t sample) const noexcept {
    if (sample <= segment_.first.value) {
        return 0;
    }
    const auto delta = sample - segment_.first.value;
    // Ceiling division without delta+hop-1 overflow.
    return std::min(frameCount_, delta / hopSize_ + (delta % hopSize_ != 0 ? 1U : 0U));
}

StftFrameRange StftGrid::intersecting(io::SampleRange query) const {
    if (!query.valid()) {
        throw std::invalid_argument("Invalid STFT query range");
    }
    if (query.count() == 0) {
        return {};
    }
    const auto span = windowSize_ - 1;
    const auto firstStart = query.first.value >= span ? query.first.value - span : 0;
    return {lowerBound(firstStart), lowerBound(query.end.value)};
}

StftFrameRange StftGrid::containedIn(io::SampleRange available) const {
    if (!available.valid()) {
        throw std::invalid_argument("Invalid STFT availability range");
    }
    if (available.count() < windowSize_) {
        return {};
    }
    return {lowerBound(available.first.value), lowerBound(available.end.value - windowSize_ + 1)};
}

} // namespace iqscope::fft
