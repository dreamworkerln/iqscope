#pragma once

#include "iqscope/io/IIqDataSource.hpp"

#include <vector>

namespace iqscope::io {

struct WaveformExtrema {
    float minimum;
    float maximum;
};

struct WaveformPoint {
    SampleIndex first;
    SampleIndex end;
    WaveformExtrema i;
    WaveformExtrema q;
    double powerSum{};
    double peakPower{};
    std::uint64_t powerSampleCount{};
};

using WaveformReadResult = std::variant<std::vector<WaveformPoint>, ReadError>;

[[nodiscard]] std::size_t waveformWorkspaceBytes(SampleRange range) noexcept;

// Each point covers a consecutive interval of actual samples. One point per
// sample at high zoom; otherwise preserve extrema independently for I and Q.
// Keep one read block in memory. An unavailable interval fails the request.
[[nodiscard]] WaveformReadResult readWaveform(const IIqDataSource& source, SampleRange range,
                                              std::size_t maxPoints, const std::stop_token& stop = {});

} // namespace iqscope::io
