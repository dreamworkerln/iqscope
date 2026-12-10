#pragma once

#include "iqscope/coordinates/FrequencyCoordinates.hpp"

#include <variant>

namespace iqscope::coordinates {

using RoiBand = std::variant<BasebandBand, RfBand>;

// A physical selection, not a viewport, filter or reservation. RF remains RF
// across retunes; baseband is relative to each segment's original center.
struct PhysicalRoi {
    io::SourceId source;
    io::SampleRange samples;
    std::optional<RoiBand> band;
};

enum class RoiSampleStatus : std::uint8_t {
    Available,
    InvalidSelection,
    WrongSource,
    InvalidSnapshot,
    Evicted,
    NotYetAvailable,
    EndOfSource,
    Gap
};
enum class RoiBandStatus : std::uint8_t { NotRequested, NotChecked, Available, OutsideBand, Unavailable };

struct RoiAvailability {
    RoiSampleStatus samples;
    RoiBandStatus band;
};

// Checks complete coverage on a value snapshot with ordered, nonoverlapping
// segments. No data reads, allocations, clipping or time-continuity inference.
// A known out-of-band segment takes precedence over unknown frequency coverage.
[[nodiscard]] RoiAvailability checkRoi(const PhysicalRoi& roi, const io::SourceSnapshot& source) noexcept;

} // namespace iqscope::coordinates
