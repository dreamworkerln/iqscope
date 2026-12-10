#include "iqscope/coordinates/FrequencyCoordinates.hpp"

#include <cmath>

namespace iqscope::coordinates {
namespace {

template <typename Frequency> std::optional<Frequency> translate(double frequency, double offset) noexcept {
    if (!std::isfinite(frequency) || !std::isfinite(offset)) {
        return std::nullopt;
    }
    const double result = frequency + offset;
    if (!std::isfinite(result)) {
        return std::nullopt;
    }
    return Frequency{result};
}

} // namespace

std::optional<BasebandBand> recordedBaseband(const io::RecordingMetadata& metadata) noexcept {
    const double half = metadata.sampleRateHz / 2.0;
    if (!std::isfinite(half) || half <= 0.0) {
        return std::nullopt;
    }
    return BasebandBand{{-half}, {half}};
}

std::optional<RfBand> recordedRfBand(const io::RecordingMetadata& metadata) noexcept {
    const auto band = recordedBaseband(metadata);
    if (!band) {
        return std::nullopt;
    }
    const auto first = toRf(band->first, metadata);
    const auto end = toRf(band->end, metadata);
    if (!first || !end || first->hz >= end->hz) {
        return std::nullopt;
    }
    return RfBand{*first, *end};
}

std::optional<RfFrequency> toRf(BasebandFrequency frequency, const io::RecordingMetadata& metadata) noexcept {
    if (!metadata.centerFrequencyHz) {
        return std::nullopt;
    }
    return translate<RfFrequency>(frequency.hz, *metadata.centerFrequencyHz);
}

std::optional<BasebandFrequency> toBaseband(RfFrequency frequency,
                                            const io::RecordingMetadata& metadata) noexcept {
    if (!metadata.centerFrequencyHz) {
        return std::nullopt;
    }
    return translate<BasebandFrequency>(frequency.hz, -*metadata.centerFrequencyHz);
}

std::optional<VirtualFrequency> toVirtual(BasebandFrequency frequency, VirtualFrequencyShift shift) noexcept {
    return translate<VirtualFrequency>(frequency.hz, shift.hz);
}

std::optional<BasebandFrequency> fromVirtual(VirtualFrequency frequency,
                                             VirtualFrequencyShift shift) noexcept {
    return translate<BasebandFrequency>(frequency.hz, -shift.hz);
}

} // namespace iqscope::coordinates
