#include "iqscope/fft/StftLod.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace iqscope::fft {
namespace {

struct Reduction {
    explicit Reduction(std::size_t size) : values(size), counts(size) {}

    void reset() {
        std::fill(values.begin(), values.end(), 0.0);
        std::fill(counts.begin(), counts.end(), 0);
    }

    void add(std::span<const float> bins, StftLodReduction method) {
        for (std::size_t i = 0; i < bins.size(); ++i) {
            if (!std::isfinite(bins[i])) {
                continue;
            }
            if (method == StftLodReduction::Mean) {
                values[i] += bins[i];
            } else if (counts[i] == 0 || values[i] < bins[i]) {
                values[i] = bins[i];
            }
            ++counts[i];
        }
    }

    void write(std::span<float> output, StftLodReduction method) const {
        for (std::size_t i = 0; i < output.size(); ++i) {
            if (counts[i] == 0) {
                output[i] = std::numeric_limits<float>::quiet_NaN();
            } else {
                const auto div = method == StftLodReduction::Mean ? static_cast<double>(counts[i]) : 1.0;
                output[i] = static_cast<float>(values[i] / div);
            }
        }
    }

    std::vector<double> values;
    std::vector<std::uint64_t> counts;
};

std::uint64_t frameOffset(std::uint64_t sample, std::uint64_t covered, std::uint64_t observed) {
    // One deterministic midpoint from each equal stratum; all frames in Exact mode.
    return (2 * sample + 1) * covered / (2 * observed);
}

struct FrameReader {
    const io::IIqDataSource& source;
    FftContext& context;
    const Window& window;
    StftRequest request;

    [[nodiscard]] std::optional<io::ReadError> reduce(const StftLodCoverage& coverage, StftLodReduction method,
                                                      Reduction& reduction, const std::stop_token& stop) {
        reduction.reset();
        for (std::uint64_t i = 0; i < coverage.observedFrames; ++i) {
            const auto frame =
                coverage.firstFrame + frameOffset(i, coverage.availableFrames, coverage.observedFrames);
            request.frames = {frame, frame + 1};
            const auto input = StftEngine::compute(source, request, context, window, stop);
            if (const auto* error = std::get_if<io::ReadError>(&input)) {
                return *error;
            }
            reduction.add(std::get<StftBlock>(input).realBins(), method);
        }
        return std::nullopt;
    }
};

} // namespace

StftReadResult StftLodEngine::compute(const io::IIqDataSource& source, const StftTilePlan& plan,
                                      FftContext& context, const Window& window,
                                      const std::stop_token& stop) {
    if (stop.stop_requested()) {
        return io::ReadError::Cancelled;
    }
    const auto& request = plan.request();
    const auto lod = plan.key().lod;
    if (lod.level == 0) {
        return StftEngine::compute(source, request, context, window, stop);
    }
    const auto n = plan.key().fftSize;
    if (context.size() != n || window.type() != plan.key().window || window.coefficients().size() != n ||
        std::holds_alternative<std::monostate>(request.quantity)) {
        return io::ReadError::InvalidRange;
    }
    const auto framesPerRow = stftFramesPerAggregate(lod.level);
    if (framesPerRow == 0 || request.frames.count() == 0) {
        return io::ReadError::InvalidRange;
    }
    const auto rows = static_cast<std::size_t>(1 + (request.frames.count() - 1) / framesPerRow);
    const auto elements = resources::checkedByteSize(rows, n);
    if (!elements || *elements > request.payloadBudgetBytes / sizeof(float)) {
        throw std::length_error("STFT aggregate result exceeds its budget");
    }
    StftBlock block({request.source,
                     request.segment.id,
                     StftGrid(request.segment.range, {n, request.hopSize}),
                     request.frames,
                     FrequencyGrid(n, request.segment.metadata),
                     window.type(),
                     window.metrics(),
                     lod,
                     {}},
                    request.quantity, *elements);
    auto& metadata = block.metadata_;
    metadata.coverage.reserve(rows);
    auto& bins = std::get<std::vector<float>>(block.bins_);
    Reduction reduction(n);
    FrameReader reader{source, context, window, request};
    reader.request.payloadBudgetBytes = n * sizeof(float);
    auto first = request.frames.first;
    for (std::size_t row = 0; row < rows; ++row) {
        if (stop.stop_requested()) {
            return io::ReadError::Cancelled;
        }
        const auto covered = std::min(framesPerRow, request.frames.end - first);
        const auto observed =
            lod.mode == StftLodMode::Exact ? covered : std::min<std::uint64_t>(covered, lod.previewSamples);
        const StftLodCoverage coverage{first, covered, framesPerRow, observed};
        if (const auto error = reader.reduce(coverage, lod.reduction, reduction, stop)) {
            return *error;
        }
        reduction.write(std::span<float>(bins).subspan(row * n, n), lod.reduction);
        metadata.coverage.push_back(coverage);
        first += covered;
    }
    if (stop.stop_requested()) {
        return io::ReadError::Cancelled;
    }
    return StftReadResult{std::move(block)};
}

} // namespace iqscope::fft
