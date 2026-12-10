#pragma once

#include "iqscope/io/IqTypes.hpp"

namespace iqscope::coordinates {

struct BasebandFrequency {
    double hz{};
    bool operator==(const BasebandFrequency&) const = default;
};

struct RfFrequency {
    double hz{};
    bool operator==(const RfFrequency&) const = default;
};

struct VirtualFrequency {
    double hz{};
    bool operator==(const VirtualFrequency&) const = default;
};

struct VirtualFrequencyShift {
    double hz{};
};

// Physical bands are half-open [first, end), independent of display layout.
struct BasebandBand {
    BasebandFrequency first;
    BasebandFrequency end;
    bool operator==(const BasebandBand&) const = default;
};

struct RfBand {
    RfFrequency first;
    RfFrequency end;
    bool operator==(const RfBand&) const = default;
};

// Complex IQ occupies [-Fs/2, Fs/2). No implicit aliasing or clipping.
[[nodiscard]] std::optional<BasebandBand> recordedBaseband(const io::RecordingMetadata& metadata) noexcept;
[[nodiscard]] std::optional<RfBand> recordedRfBand(const io::RecordingMetadata& metadata) noexcept;

// Coordinate translations, not band-membership tests. Unknown RF center,
// nonfinite input or nonfinite result produce nullopt. Binary64 rounding applies.
[[nodiscard]] std::optional<RfFrequency> toRf(BasebandFrequency frequency,
                                               const io::RecordingMetadata& metadata) noexcept;
[[nodiscard]] std::optional<BasebandFrequency> toBaseband(RfFrequency frequency,
                                                         const io::RecordingMetadata& metadata) noexcept;
// Display-only offset relative to original baseband; never changes IQ or FFT.
[[nodiscard]] std::optional<VirtualFrequency> toVirtual(BasebandFrequency frequency,
                                                        VirtualFrequencyShift shift) noexcept;
[[nodiscard]] std::optional<BasebandFrequency> fromVirtual(VirtualFrequency frequency,
                                                           VirtualFrequencyShift shift) noexcept;

} // namespace iqscope::coordinates
