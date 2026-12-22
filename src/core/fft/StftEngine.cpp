#include "iqscope/fft/StftEngine.hpp"

#include <stdexcept>
#include <utility>

namespace iqscope::fft {
namespace {

std::size_t payloadElements(StftFrameRange frames, std::size_t bins, SpectrumResult::Quantity quantity,
                            std::size_t budget) {
    const auto elementSize =
        std::holds_alternative<SpectrumQuantity>(quantity) ? sizeof(float) : sizeof(std::complex<float>);
    if (frames.count() > budget / elementSize / bins) {
        throw std::length_error("STFT payload exceeds budget");
    }
    return static_cast<std::size_t>(frames.count()) * bins;
}

void fillInput(FftContext& context, const Window& window, const io::SampleBlock& block) {
    auto input = context.input();
    const auto coefficients = window.coefficients();
    for (std::size_t i = 0; i < input.size(); ++i) {
        const auto sample = block.at(i);
        input[i] = std::complex<float>{sample.i, sample.q} * coefficients[i];
    }
}

void writeComplex(std::span<const std::complex<float>> native, std::span<std::complex<float>> output) {
    for (std::size_t i = 0; i < native.size(); ++i) {
        output[i] = native[nativeBinIndex(i, native.size())];
    }
}

bool validFrames(const StftGrid& grid, const Window& window, StftFrameRange frames) {
    return window.coefficients().size() == grid.windowSize() && frames.count() != 0 &&
           frames.end <= grid.frameCount();
}

bool matches(const io::SampleBlock& block, const StftRequest& request, io::SampleRange range) {
    return block.source() == request.source && block.segment() == request.segment.id &&
           block.range() == range;
}

} // namespace

StftBlock::StftBlock(StftMetadata metadata, SpectrumResult::Quantity quantity, std::size_t elements)
    : metadata_(std::move(metadata)), quantity_(quantity) {
    if (std::holds_alternative<SpectrumQuantity>(quantity_)) {
        bins_.emplace<std::vector<float>>(elements);
    } else {
        bins_.emplace<std::vector<std::complex<float>>>(elements);
    }
}

const StftMetadata& StftBlock::metadata() const noexcept { return metadata_; }

SpectrumResult::Quantity StftBlock::quantity() const noexcept { return quantity_; }

std::span<const float> StftBlock::realBins() const noexcept {
    if (const auto* bins = std::get_if<std::vector<float>>(&bins_)) {
        return *bins;
    }
    return {};
}

std::span<const std::complex<float>> StftBlock::complexBins() const noexcept {
    if (const auto* bins = std::get_if<std::vector<std::complex<float>>>(&bins_)) {
        return *bins;
    }
    return {};
}

std::size_t StftBlock::payloadCapacityBytes() const noexcept {
    if (const auto* real = std::get_if<std::vector<float>>(&bins_)) {
        return real->capacity() * sizeof(float);
    }
    if (const auto* complex = std::get_if<std::vector<std::complex<float>>>(&bins_)) {
        return complex->capacity() * sizeof(std::complex<float>);
    }
    return 0;
}

void StftBlock::writeFrame(std::size_t offset, std::span<const std::complex<float>> native,
                           const SpectrumScale& scale) {
    if (const auto* real = std::get_if<SpectrumQuantity>(&quantity_)) {
        auto& output = std::get<std::vector<float>>(bins_);
        scale.write(native, *real, std::span<float>(output).subspan(offset, native.size()));
    } else {
        auto& output = std::get<std::vector<std::complex<float>>>(bins_);
        writeComplex(native, std::span<std::complex<float>>(output).subspan(offset, native.size()));
    }
}

StftReadResult StftEngine::compute(const io::IIqDataSource& source, const StftRequest& request,
                                   FftContext& context, const Window& window, const std::stop_token& stop) {
    if (stop.stop_requested()) {
        return io::ReadError::Cancelled;
    }
    const auto n = context.size();
    const StftGrid grid(request.segment.range, {.windowSize = n, .hopSize = request.hopSize});
    const auto frames = request.frames;
    if (!validFrames(grid, window, frames)) {
        return io::ReadError::InvalidRange;
    }
    const auto elements = payloadElements(frames, n, request.quantity, request.payloadBudgetBytes);
    const SpectrumScale scale(window, {.fftSize = n, .sampleRateHz = request.segment.metadata.sampleRateHz});
    StftBlock block({request.source, request.segment.id, grid, frames,
                     FrequencyGrid(n, request.segment.metadata), window.type(), window.metrics()},
                    request.quantity, elements);
    for (auto frame = frames.first; frame < frames.end; ++frame) {
        const auto range = grid.frameSamples(frame);
        const auto read = source.acquireSamples(range, stop);
        if (const auto* error = std::get_if<io::ReadError>(&read)) {
            return *error;
        }
        const auto* samples = std::get_if<io::SampleBlock>(&read);
        if (samples == nullptr || !matches(*samples, request, range)) {
            return io::ReadError::Discontinuity;
        }
        if (stop.stop_requested()) {
            return io::ReadError::Cancelled;
        }
        fillInput(context, window, *samples);
        const auto native = context.execute();
        const auto offset = static_cast<std::size_t>(frame - frames.first) * n;
        block.writeFrame(offset, native, scale);
    }
    if (stop.stop_requested()) {
        return io::ReadError::Cancelled;
    }
    return StftReadResult{std::move(block)};
}

} // namespace iqscope::fft
