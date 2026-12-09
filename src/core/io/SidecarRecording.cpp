#include "iqscope/io/SidecarRecording.hpp"

#include <charconv>
#include <cmath>
#include <set>
#include <system_error>

namespace iqscope::io {
namespace {

bool validMetadata(const RecordingMetadata& metadata) noexcept {
    return metadata.format == SampleFormat::Cf32Le && std::isfinite(metadata.sampleRateHz) &&
           metadata.sampleRateHz > 0.0 &&
           (!metadata.centerFrequencyHz || std::isfinite(*metadata.centerFrequencyHz));
}

bool validSegmentRange(const SampleRange& range, SampleIndex next, bool emptyRecording) noexcept {
    return range.valid() && range.first == next && (emptyRecording || range.first != range.end);
}

LayoutError validateSegments(const SidecarRecording& recording) {
    if (recording.segments.empty()) {
        return LayoutError::InvalidCoverage;
    }
    std::set<std::uint64_t> ids;
    SampleIndex next{};
    for (const auto& segment : recording.segments) {
        if (!validSegmentRange(segment.range, next, recording.sampleCount == 0)) {
            return LayoutError::InvalidCoverage;
        }
        if (!ids.insert(segment.id.value).second) {
            return LayoutError::DuplicateSegment;
        }
        if (!validMetadata(segment.metadata)) {
            return LayoutError::InvalidMetadata;
        }
        next = segment.range.end;
    }
    if (next.value != recording.sampleCount ||
        (recording.sampleCount == 0 && recording.segments.size() != 1)) {
        return LayoutError::InvalidCoverage;
    }
    return LayoutError::None;
}

bool validGaps(const SidecarRecording& recording) noexcept {
    // Segments are already validated and have unique IDs. Gaps must occur in
    // segment order, at most once per boundary, and never before the first.
    std::size_t gapIndex{};
    for (std::size_t index = 1; index < recording.segments.size(); ++index) {
        if (gapIndex == recording.gaps.size()) {
            break;
        }
        if (recording.gaps[gapIndex].beforeSegment == recording.segments[index].id) {
            ++gapIndex;
        }
    }
    return gapIndex == recording.gaps.size();
}

template <typename Integer> std::optional<Integer> parseDecimal(std::string_view text) noexcept {
    if (text.empty()) {
        return std::nullopt;
    }
    const auto digits = text.front() == '-' ? text.substr(1) : text;
    if (digits.empty() || (digits.front() == '0' && text != "0")) {
        return std::nullopt;
    }
    Integer value{};
    const char* const begin = text.data();
    const char* const end = begin + text.size();
    const auto result = std::from_chars(begin, end, value);
    if (result.ec != std::errc{} || result.ptr != end) {
        return std::nullopt;
    }
    return value;
}

} // namespace

LayoutError validateSidecarRecording(const SidecarRecording& recording) {
    const auto segmentError = validateSegments(recording);
    if (segmentError != LayoutError::None) {
        return segmentError;
    }
    return validGaps(recording) ? LayoutError::None : LayoutError::InvalidGap;
}

std::optional<std::uint64_t> parseSidecarUnsigned(std::string_view text) noexcept {
    return parseDecimal<std::uint64_t>(text);
}

std::optional<std::int64_t> parseSidecarSigned(std::string_view text) noexcept {
    return parseDecimal<std::int64_t>(text);
}

} // namespace iqscope::io
