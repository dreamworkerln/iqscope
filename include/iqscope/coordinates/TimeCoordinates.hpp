#pragma once

#include "iqscope/coordinates/SampleCoordinates.hpp"

namespace iqscope::coordinates {

struct RelativeTime {
    std::int64_t ns{};
    bool operator==(const RelativeTime&) const = default;
};

struct UtcTime {
    std::int64_t nsSinceEpoch{};
    bool operator==(const UtcTime&) const = default;
};

// Round the local duration to nanoseconds, ties toward increasing time.
// Unknown start, invalid rate/range and overflow return nullopt.
[[nodiscard]] std::optional<RelativeTime> sampleToTime(SamplePosition position,
                                                       const io::SignalSegment& segment) noexcept;

// An explicit trusted UTC anchor for relative time zero is required.
[[nodiscard]] std::optional<UtcTime> toUtc(RelativeTime time, UtcTime origin) noexcept;

enum class TimeLookupStatus : std::uint8_t { Found, NoMatch, Ambiguous, Unavailable };
struct TimeLookup {
    TimeLookupStatus status{TimeLookupStatus::NoMatch};
    std::optional<io::SampleIndex> sample;
};

// Exact inverse on the rounded whole-sample grid, not nearest sample.
// A missing/invalid segment timeline cannot establish absence or uniqueness.
[[nodiscard]] TimeLookup timeToSample(RelativeTime time, const io::SignalSegment& segment) noexcept;
[[nodiscard]] TimeLookup timeToSample(RelativeTime time, const io::SourceSnapshot& source) noexcept;

} // namespace iqscope::coordinates
