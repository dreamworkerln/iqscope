#pragma once

#include "iqscope/io/IqTypes.hpp"

#include <optional>
#include <string_view>

namespace iqscope::io {

// Suggestions only. Neither the file contents nor byte order are verified.
// Keep separate from RecordingMetadata so callers explicitly confirm them.
struct GqrxFilenameHints {
    double sampleRateHz{};
    double centerFrequencyHz{};
    SampleFormat suggestedFormat{SampleFormat::Cf32Le};
};

// Basename only: gqrx_YYYYMMDD_HHMMSS_FREQ_RATE_fc.raw (Hz).
// Optional notes between _fc and .raw may start with _ or ._.
// Unknown or malformed names return nullopt; manual import remains possible.
// No filesystem access and no inferred absolute capture timestamp.
[[nodiscard]] std::optional<GqrxFilenameHints> parseGqrxFilename(std::string_view filename) noexcept;

} // namespace iqscope::io
