#pragma once

#include "iqscope/io/IqTypes.hpp"

#include <optional>

namespace iqscope::coordinates {

struct ByteOffset {
    std::uint64_t value{};
    bool operator==(const ByteOffset&) const = default;
};

// Exact whole or half sample position, including indices beyond 2^53.
struct SamplePosition {
    io::SampleIndex whole;
    bool half{};
    bool operator==(const SamplePosition&) const = default;
};

// Raw CF32LE only: no header, eight bytes per complex sample. These
// conversions check representability/alignment, not source availability.
[[nodiscard]] std::optional<ByteOffset> sampleToByteOffset(io::SampleIndex sample) noexcept;
[[nodiscard]] std::optional<io::SampleIndex> byteOffsetToSample(ByteOffset offset) noexcept;

// Center of the first and last sample of a nonempty half-open window.
// The window must lie entirely in one segment; no padding or gap crossing.
[[nodiscard]] std::optional<SamplePosition> windowCenter(io::SampleRange window,
                                                         io::SampleRange segment) noexcept;

} // namespace iqscope::coordinates
