#pragma once

#include "iqscope/io/IqTypes.hpp"

#include <string_view>

namespace iqscope::io {

inline constexpr int sidecarSchemaVersion = 1;

// Internal discontinuity before a stored segment. Unknown loss/duration is
// distinct from zero; neither field inserts samples into the raw file.
struct RecordingGap {
    SegmentId beforeSegment;
    std::optional<std::uint64_t> lostSamples;
    std::optional<std::uint64_t> durationNs;
};

// v1 Raw IQ layout: segment ranges address stored complex samples in the
// physical file. Signal time (including gaps) is separate from these indices.
struct SidecarRecording {
    std::uint64_t sampleCount{};
    std::vector<SignalSegment> segments;
    std::vector<RecordingGap> gaps;
};

enum class LayoutError : std::uint8_t {
    None,
    InvalidCoverage,
    DuplicateSegment,
    InvalidMetadata,
    InvalidGap
};

// Validate the declared layout, not the current file size. The loader must
// separately compare sampleCount with the number of complete samples on disk.
[[nodiscard]] LayoutError validateSidecarRecording(const SidecarRecording& recording);

// Canonical decimal strings in JSON, not floating-point JSON numbers.
[[nodiscard]] std::optional<std::uint64_t> parseSidecarUnsigned(std::string_view text) noexcept;
[[nodiscard]] std::optional<std::int64_t> parseSidecarSigned(std::string_view text) noexcept;

} // namespace iqscope::io
