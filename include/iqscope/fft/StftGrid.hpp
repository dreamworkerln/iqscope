#pragma once

#include "iqscope/coordinates/SampleCoordinates.hpp"

#include <cstdint>

namespace iqscope::fft {

// Half-open range of segment-local frame indices, not sample indices.
struct StftFrameRange {
    std::uint64_t first{};
    std::uint64_t end{};

    [[nodiscard]] std::uint64_t count() const noexcept { return end >= first ? end - first : 0; }
    bool operator==(const StftFrameRange&) const = default;
};

struct StftDimensions {
    std::uint64_t windowSize;
    std::uint64_t hopSize;
};

// Regular STFT: M=N, no padding. The segment origin never changes with a
// query or transport block. Geometry only; source availability is external.
class StftGrid {
  public:
    StftGrid(io::SampleRange segment, StftDimensions dimensions);

    [[nodiscard]] io::SampleRange segment() const noexcept;
    [[nodiscard]] std::uint64_t windowSize() const noexcept;
    [[nodiscard]] std::uint64_t hopSize() const noexcept;
    [[nodiscard]] std::uint64_t frameCount() const noexcept;
    [[nodiscard]] bool sparse() const noexcept;
    [[nodiscard]] io::SampleRange frameSamples(std::uint64_t frame) const;
    [[nodiscard]] coordinates::SamplePosition frameCenter(std::uint64_t frame) const;

    // Select full segment frames whose real sample ranges intersect query.
    // Query does not clip the frames. Empty/disjoint queries return no frames.
    [[nodiscard]] StftFrameRange intersecting(io::SampleRange query) const;
    // Select full segment frames entirely contained in available samples.
    // Does not distinguish a growing source from a completed one.
    [[nodiscard]] StftFrameRange containedIn(io::SampleRange available) const;

  private:
    [[nodiscard]] std::uint64_t lowerBound(std::uint64_t sample) const noexcept;

    io::SampleRange segment_;
    std::uint64_t windowSize_;
    std::uint64_t hopSize_;
    std::uint64_t frameCount_{};
};

} // namespace iqscope::fft
