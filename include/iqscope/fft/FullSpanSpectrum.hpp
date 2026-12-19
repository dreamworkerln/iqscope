#pragma once

#include "iqscope/fft/StftEngine.hpp"

namespace iqscope::fft {

struct FullSpanSpectrum {
    FrequencyGrid frequency;
    std::uint64_t windows;
    std::vector<float> peak;
    std::vector<float> mean;
};

using FullSpanReadResult = std::variant<FullSpanSpectrum, io::ReadError>;

// Reduce the selected segment's linear tone power in non-overlapping FFT windows.
// An incomplete tail is covered by one additional full window ending at the segment boundary.
// Read or cancellation errors discard the overview. At most one bounded batch is materialized.
[[nodiscard]] FullSpanReadResult computeFullSpanSpectrum(const io::IIqDataSource& source, io::SegmentId id,
                                                         FftContext& fft, const Window& window,
                                                         std::stop_token stop = {});

} // namespace iqscope::fft
