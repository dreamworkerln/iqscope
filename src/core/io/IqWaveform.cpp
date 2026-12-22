#include "iqscope/io/IqWaveform.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace iqscope::io {
namespace {

constexpr std::uint64_t blockSamples = 8192;
constexpr float nan = std::numeric_limits<float>::quiet_NaN();

void addSample(WaveformExtrema& extrema, float value) {
    if (!std::isfinite(value)) {
        return;
    }
    if (std::isnan(extrema.minimum)) {
        extrema = {value, value};
        return;
    }
    extrema.minimum = std::min(extrema.minimum, value);
    extrema.maximum = std::max(extrema.maximum, value);
}

} // namespace

std::size_t waveformWorkspaceBytes(SampleRange range) noexcept {
    return std::min(blockSamples, range.count()) * cf32LeSampleBytes;
}

WaveformReadResult readWaveform(const IIqDataSource& source, SampleRange range, std::size_t maxPoints,
                                const std::stop_token& stop) {
    if (stop.stop_requested()) {
        return ReadError::Cancelled;
    }
    const auto count = range.count();
    if (count == 0 || maxPoints == 0) {
        return ReadError::InvalidRange;
    }
    const auto points = std::min<std::uint64_t>(count, maxPoints);
    const auto baseSize = count / points;
    const auto extraSamples = count % points;
    std::vector<WaveformPoint> result;
    result.reserve(static_cast<std::size_t>(points));
    auto next = range.first.value;
    std::uint64_t remainder = 0;
    for (std::uint64_t i = 0; i < points; ++i) {
        auto size = baseSize;
        if (remainder >= points - extraSamples) {
            remainder -= points - extraSamples;
            ++size;
        } else {
            remainder += extraSamples;
        }
        result.push_back({{next}, {next + size}, {nan, nan}, {nan, nan}});
        next += size;
    }

    auto point = result.begin();
    for (auto first = range.first.value; first < range.end.value;) {
        if (stop.stop_requested()) {
            return ReadError::Cancelled;
        }
        const auto end = first + std::min(blockSamples, range.end.value - first);
        const auto read = source.acquireSamples({{first}, {end}}, stop);
        if (const auto* failure = std::get_if<ReadError>(&read)) {
            return *failure;
        }
        const auto& samples = std::get<SampleBlock>(read);
        if (samples.range() != SampleRange{{first}, {end}}) {
            return ReadError::Discontinuity;
        }
        for (auto index = first; index < end; ++index) {
            if (index == point->end.value) {
                ++point;
            }
            const auto sample = samples.at(index - first);
            addSample(point->i, sample.i);
            addSample(point->q, sample.q);
            if (std::isfinite(sample.i) && std::isfinite(sample.q)) {
                const double i = sample.i;
                const double q = sample.q;
                const auto power = i * i + q * q;
                point->powerSum += power;
                point->peakPower = std::max(point->peakPower, power);
                ++point->powerSampleCount;
            }
        }
        first = end;
    }
    if (stop.stop_requested()) {
        return ReadError::Cancelled;
    }
    return result;
}

} // namespace iqscope::io
