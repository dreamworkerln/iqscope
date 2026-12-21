#include "iqscope/fft/FullSpanSpectrum.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace iqscope::fft {
namespace {

constexpr std::uint64_t framesPerBatch = 16;

struct Reduction {
    explicit Reduction(std::size_t n) : peak(n), total(n), count(n) {}

    void add(std::span<const float> bins) {
        const auto n = peak.size();
        for (std::size_t frame = 0; frame < bins.size(); frame += n) {
            for (std::size_t bin = 0; bin < n; ++bin) {
                const auto value = bins[frame + bin];
                if (std::isfinite(value)) {
                    peak[bin] = std::max(peak[bin], value);
                    total[bin] += value;
                    ++count[bin];
                }
            }
        }
    }

    std::vector<float> finish() {
        std::vector<float> mean(count.size());
        for (std::size_t bin = 0; bin < count.size(); ++bin) {
            if (count[bin] == 0) {
                mean[bin] = peak[bin] = std::numeric_limits<float>::quiet_NaN();
            } else {
                mean[bin] = static_cast<float>(total[bin] / static_cast<double>(count[bin]));
            }
        }
        return mean;
    }

    std::vector<float> peak;
    std::vector<double> total;
    std::vector<std::uint64_t> count;
};

} // namespace

FullSpanReadResult computeFullSpanSpectrum(const io::IIqDataSource& source, io::SegmentId id, FftContext& fft,
                                           const Window& window, std::stop_token stop,
                                           std::optional<io::SampleRange> range) {
    const auto snapshot = source.snapshot();
    const auto found = std::ranges::find(snapshot.segments, id, &io::SignalSegment::id);
    const auto n = fft.size();
    if (found == snapshot.segments.end() || n == 0 || window.coefficients().size() != n) {
        return io::ReadError::InvalidRange;
    }
    auto segment = *found;
    if (range) {
        if (range->first.value < segment.range.first.value || range->end.value > segment.range.end.value) {
            return io::ReadError::InvalidRange;
        }
        segment.range = *range;
    }
    if (segment.range.count() < n || segment.range.first.value < snapshot.available.first.value ||
        segment.range.end.value > snapshot.available.end.value) {
        return io::ReadError::InvalidRange;
    }

    const auto fullWindows = segment.range.count() / n;
    const auto tail = segment.range.count() % n != 0;
    const auto payload = static_cast<std::size_t>(framesPerBatch) * n * sizeof(float);
    const auto read = [&](const io::SignalSegment& input, StftFrameRange frames) {
        return StftEngine::compute(
            source, {snapshot.id, input, n, frames, SpectrumQuantity::TonePower, payload}, fft, window, stop);
    };
    Reduction reduction(n);
    for (std::uint64_t first = 0; first < fullWindows;) {
        const auto end = first + std::min(framesPerBatch, fullWindows - first);
        const auto block = read(segment, {first, end});
        if (const auto* error = std::get_if<io::ReadError>(&block)) {
            return *error;
        }
        reduction.add(std::get<StftBlock>(block).realBins());
        first = end;
    }
    if (tail) {
        // Extend the analysis to the endpoint using the original segment grid
        // with a different hop for the last window.
        const auto last = StftEngine::compute(
            source,
            {snapshot.id, segment, segment.range.count() - n, {1, 2}, SpectrumQuantity::TonePower, payload},
            fft, window, stop);
        if (const auto* error = std::get_if<io::ReadError>(&last)) {
            return *error;
        }
        reduction.add(std::get<StftBlock>(last).realBins());
    }
    if (stop.stop_requested()) {
        return io::ReadError::Cancelled;
    }
    auto mean = reduction.finish();
    return FullSpanSpectrum{FrequencyGrid(n, segment.metadata), fullWindows + (tail ? 1U : 0U),
                            std::move(reduction.peak), std::move(mean)};
}

} // namespace iqscope::fft
