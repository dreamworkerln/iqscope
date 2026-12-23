#include "iqscope/coordinates/TimeCoordinates.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace iqscope::coordinates {
namespace {

constexpr auto maxUnsigned = std::numeric_limits<std::uint64_t>::max();
constexpr auto maxSigned = std::numeric_limits<std::int64_t>::max();
constexpr auto minSigned = std::numeric_limits<std::int64_t>::min();

// Exact 96-bit numerator: whole * 1e9 + half * 5e8, split into two limbs.
struct Numerator {
    std::uint64_t low;
    std::uint64_t high;
};

Numerator durationNumerator(std::uint64_t whole, bool half) noexcept {
    constexpr std::uint64_t mask = 0xffffffffULL;
    constexpr std::uint64_t scale = 1'000'000'000;
    const auto low = (whole & mask) * scale + (half ? scale / 2 : 0);
    const auto high = (whole >> 32U) * scale + (low >> 32U);
    return {(high << 32U) | (low & mask), high >> 32U};
}

bool numeratorBit(Numerator n, int bit) noexcept {
    if (bit < 0 || bit >= 96) {
        return false;
    }
    const auto offset = static_cast<unsigned>(bit);
    return offset >= 64U ? ((n.high >> (offset - 64U)) & 1U) != 0 : ((n.low >> offset) & 1U) != 0;
}

struct Division {
    std::uint64_t quotient{};
    std::uint64_t remainder{};

    bool append(bool bit, std::uint64_t denominator) noexcept {
        remainder = remainder * 2 + static_cast<std::uint64_t>(bit);
        const bool carry = remainder >= denominator;
        if (carry) {
            remainder -= denominator;
        }
        if (quotient > (maxUnsigned - static_cast<std::uint64_t>(carry)) / 2) {
            return false;
        }
        quotient = quotient * 2 + static_cast<std::uint64_t>(carry);
        return true;
    }
};

// A finite positive binary64 rate is exactly mantissa * 2^exponent.
// Long division avoids a rounded period, floating-point index conversion,
// compiler-specific 128-bit types, and intermediate overflow.
std::optional<std::uint64_t> durationNs(std::uint64_t whole, bool half, double rate) noexcept {
    if (!std::isfinite(rate) || rate <= 0) {
        return std::nullopt;
    }
    int exponent = 0;
    const auto mantissa = static_cast<std::uint64_t>(std::ldexp(std::frexp(rate, &exponent), 53));
    const int shift = 53 - exponent;
    const auto numerator = durationNumerator(whole, half);
    Division division;
    for (int bit = 95 + shift; bit >= 0; --bit) {
        if (!division.append(numeratorBit(numerator, bit - shift), mantissa)) {
            return std::nullopt;
        }
    }
    // For negative shifts the discarded fractional numerator is < 1.
    // Mantissa may be odd; in that case its half-integer threshold depends
    // only on the first discarded bit. Ties round upward.
    const auto twice = division.remainder * 2;
    const bool roundUp =
        twice >= mantissa || (shift < 0 && twice + 1 == mantissa && numeratorBit(numerator, -shift - 1));
    if (roundUp && division.quotient == maxUnsigned) {
        return std::nullopt;
    }
    return division.quotient + static_cast<std::uint64_t>(roundUp);
}

std::optional<std::int64_t> addDuration(std::int64_t start, std::uint64_t duration) noexcept {
    const auto limit = static_cast<std::uint64_t>(maxSigned) - static_cast<std::uint64_t>(start);
    if (duration > limit) {
        return std::nullopt;
    }
    return static_cast<std::int64_t>(static_cast<std::uint64_t>(start) + duration);
}

bool validTimeline(const io::SignalSegment& segment) noexcept {
    return segment.range.valid() && segment.range.count() != 0 && segment.relativeStartNs &&
           std::isfinite(segment.metadata.sampleRateHz) && segment.metadata.sampleRateHz > 0;
}

// Lower bound on the monotonic rounded grid; overflow sorts after all
// representable times because duration is nonnegative.
std::uint64_t lowerBound(RelativeTime time, const io::SignalSegment& segment, io::SampleRange range,
                         bool strict) noexcept {
    auto first = range.first.value;
    auto end = range.end.value;
    while (first < end) {
        const auto middle = first + (end - first) / 2;
        const auto value = sampleToTime({{middle}, false}, segment);
        if (value && (value->ns < time.ns || (strict && value->ns == time.ns))) {
            first = middle + 1;
        } else {
            end = middle;
        }
    }
    return first;
}

} // namespace

std::optional<RelativeTime> sampleToTime(SamplePosition position, const io::SignalSegment& segment) noexcept {
    if (!validTimeline(segment) || position.whole.value < segment.range.first.value ||
        position.whole.value >= segment.range.end.value) {
        return std::nullopt;
    }
    const auto duration = durationNs(position.whole.value - segment.range.first.value, position.half,
                                     segment.metadata.sampleRateHz);
    if (!duration || !segment.relativeStartNs) {
        return std::nullopt;
    }
    const auto time = addDuration(*segment.relativeStartNs, *duration);
    return time ? std::optional<RelativeTime>{RelativeTime{*time}} : std::nullopt;
}

std::optional<UtcTime> toUtc(RelativeTime time, UtcTime origin) noexcept {
    const auto start = origin.nsSinceEpoch;
    if ((time.ns > 0 && start > maxSigned - time.ns) || (time.ns < 0 && start < minSigned - time.ns)) {
        return std::nullopt;
    }
    return UtcTime{start + time.ns};
}

namespace {

TimeLookup lookupRange(RelativeTime time, const io::SignalSegment& segment, io::SampleRange range) noexcept {
    if (!range.valid()) {
        return {TimeLookupStatus::Unavailable, std::nullopt};
    }
    if (range.count() == 0) {
        return {};
    }
    if (!validTimeline(segment)) {
        return {TimeLookupStatus::Unavailable, std::nullopt};
    }
    const auto first = lowerBound(time, segment, range, false);
    if (first == range.end.value || sampleToTime({{first}, false}, segment) != time) {
        return {};
    }
    if (lowerBound(time, segment, range, true) - first > 1) {
        return {TimeLookupStatus::Ambiguous, std::nullopt};
    }
    return {TimeLookupStatus::Found, io::SampleIndex{first}};
}

// Keep the segment's original time anchor; only restrict the search range.
TimeLookup lookupVisibleRange(RelativeTime time, const io::SignalSegment& segment,
                              io::SampleRange available) noexcept {
    if (!segment.range.valid()) {
        return {TimeLookupStatus::Unavailable, std::nullopt};
    }
    const io::SampleRange visible{{std::max(available.first.value, segment.range.first.value)},
                                  {std::min(available.end.value, segment.range.end.value)}};
    if (visible.count() == 0) {
        return {};
    }
    return lookupRange(time, segment, visible);
}

} // namespace

TimeLookup timeToSample(RelativeTime time, const io::SignalSegment& segment) noexcept {
    return lookupRange(time, segment, segment.range);
}

TimeLookup timeToSample(RelativeTime time, const io::SourceSnapshot& source) noexcept {
    if (!source.available.valid()) {
        return {TimeLookupStatus::Unavailable, std::nullopt};
    }
    TimeLookup result;
    bool unavailable = false;
    for (const auto& segment : source.segments) {
        const auto candidate = lookupVisibleRange(time, segment, source.available);
        if (candidate.status == TimeLookupStatus::Ambiguous ||
            (candidate.status == TimeLookupStatus::Found && result.status == TimeLookupStatus::Found)) {
            return {TimeLookupStatus::Ambiguous, std::nullopt};
        }
        if (candidate.status == TimeLookupStatus::Unavailable) {
            unavailable = true;
        } else if (candidate.status == TimeLookupStatus::Found) {
            result = candidate;
        }
    }
    return unavailable ? TimeLookup{TimeLookupStatus::Unavailable, std::nullopt} : result;
}

} // namespace iqscope::coordinates
