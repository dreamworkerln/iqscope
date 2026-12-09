#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace iqscope::io {

struct SampleIndex {
    std::uint64_t value{};
    bool operator==(const SampleIndex&) const = default;
};

// Absolute complex-sample indices in one source; half-open [first, end).
struct SampleRange {
    SampleIndex first;
    SampleIndex end;

    [[nodiscard]] bool valid() const noexcept { return first.value <= end.value; }
    [[nodiscard]] std::uint64_t count() const noexcept { return valid() ? end.value - first.value : 0; }
    bool operator==(const SampleRange&) const = default;
};

struct SourceId {
    std::string value;
    bool operator==(const SourceId&) const = default;
};

struct SegmentId {
    std::uint64_t value{};
    bool operator==(const SegmentId&) const = default;
};

enum class SampleFormat : std::uint8_t { Cf32Le };
inline constexpr std::size_t cf32LeSampleBytes = 8;

struct RecordingMetadata {
    double sampleRateHz{};
    std::optional<double> centerFrequencyHz;
    SampleFormat format{SampleFormat::Cf32Le};
};

struct SignalSegment {
    SegmentId id;
    SampleRange range;
    RecordingMetadata metadata;
    // Unknown timing is distinct from a known zero offset.
    std::optional<std::int64_t> relativeStartNs;
};

// A value snapshot, not a reservation. Gaps are represented by uncovered ranges
// and/or distinct segments. A successful read must remain within one segment.
struct SourceSnapshot {
    SourceId id;
    SampleRange available;
    bool completed{};
    std::vector<SignalSegment> segments;
};

struct IqSample {
    float i{};
    float q{};

    [[nodiscard]] bool isFinite() const noexcept { return std::isfinite(i) && std::isfinite(q); }
};

} // namespace iqscope::io
