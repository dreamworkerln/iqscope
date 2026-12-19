#pragma once

#include <cstdint>

namespace iqscope::fft {

enum class StftLodMode : std::uint8_t { Exact, Sparse };
enum class StftLodReduction : std::uint8_t { Max, Mean };

struct StftLodSettings {
    std::uint8_t level{};
    StftLodMode mode{StftLodMode::Exact};
    StftLodReduction reduction{StftLodReduction::Max};
    std::uint16_t previewSamples{};
    bool operator==(const StftLodSettings&) const = default;
};

struct StftLodCoverage {
    std::uint64_t firstFrame;
    std::uint64_t availableFrames;
    std::uint64_t expectedFrames;
    std::uint64_t observedFrames;
};

inline constexpr std::uint8_t maxExactStftLod = 12;
inline constexpr std::uint8_t maxSparseStftLod = 24;
inline constexpr std::uint16_t maxSparseStftSamples = 64;
inline constexpr std::uint16_t defaultSparseStftSamples = 8;
inline constexpr std::uint64_t maxExactStftFramesPerTile = 4096;
inline constexpr std::uint64_t maxSparseStftRowsPerTile = 64;

[[nodiscard]] constexpr std::uint64_t stftFramesPerAggregate(std::uint8_t level) noexcept {
    return level <= maxSparseStftLod ? std::uint64_t{1} << level : 0;
}

} // namespace iqscope::fft
