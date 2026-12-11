#include "iqscope/fft/SelectionFft.hpp"

#include <algorithm>
#include <optional>
#include <stdexcept>
#include <utility>

namespace iqscope::fft {
namespace {

io::ReadError readError(coordinates::RoiSampleStatus status) {
    using Status = coordinates::RoiSampleStatus;
    switch (status) {
    case Status::Evicted:
        return io::ReadError::Evicted;
    case Status::NotYetAvailable:
        return io::ReadError::NotYetAvailable;
    case Status::EndOfSource:
        return io::ReadError::EndOfSource;
    case Status::Gap:
        return io::ReadError::Discontinuity;
    default:
        return io::ReadError::InvalidRange;
    }
}

bool validSelection(const coordinates::PhysicalRoi& roi, const Window& window, std::size_t fftSize) {
    const auto m = window.coefficients().size();
    return !roi.band && roi.samples.count() != 0 && roi.samples.count() == m && m <= fftSize;
}

// The returned segment refers to the caller's immutable snapshot.
using SegmentLookup = std::variant<const io::SignalSegment*, io::ReadError>;

SegmentLookup resolveSegment(const io::SourceSnapshot& snapshot, const coordinates::PhysicalRoi& roi) {
    const auto availability = coordinates::checkRoi(roi, snapshot);
    if (availability.samples != coordinates::RoiSampleStatus::Available) {
        return readError(availability.samples);
    }
    const auto segment = std::ranges::find_if(snapshot.segments, [&roi](const auto& candidate) {
        return candidate.range.first.value <= roi.samples.first.value &&
               candidate.range.end.value >= roi.samples.end.value;
    });
    if (segment == snapshot.segments.end()) {
        return io::ReadError::Discontinuity;
    }
    return &*segment;
}

void validateOutput(const SelectionFftRequest& request, const Window& window, std::size_t fftSize,
                    const io::SignalSegment& segment) {
    if (const auto* real = std::get_if<SpectrumQuantity>(&request.quantity)) {
        switch (*real) {
        case SpectrumQuantity::Amplitude:
        case SpectrumQuantity::TonePower:
        case SpectrumQuantity::PowerSpectralDensity:
            break;
        default:
            throw std::invalid_argument("Unknown spectrum quantity");
        }
    }
    const bool realOutput = std::holds_alternative<SpectrumQuantity>(request.quantity);
    const auto elementSize = realOutput ? sizeof(float) : sizeof(std::complex<float>);
    if (fftSize > request.payloadBudgetBytes / elementSize) {
        throw std::length_error("Selection FFT payload exceeds budget");
    }
    // Validate physical grid and normalization before reading or executing.
    const FrequencyGrid frequency(fftSize, segment.metadata);
    const SpectrumScale scale(window,
                              {.fftSize = fftSize, .sampleRateHz = frequency.metadata().sampleRateHz});
    (void)scale;
}

std::optional<io::ReadError> validateRead(const io::ReadResult& read, const coordinates::PhysicalRoi& roi,
                                          io::SegmentId segment) {
    if (const auto* error = std::get_if<io::ReadError>(&read)) {
        return *error;
    }
    const auto* samples = std::get_if<io::SampleBlock>(&read);
    if (samples == nullptr || samples->source() != roi.source || samples->segment() != segment ||
        samples->range() != roi.samples) {
        return io::ReadError::Discontinuity;
    }
    return std::nullopt;
}

void fillInput(FftContext& context, const Window& window, const io::SampleBlock& samples) {
    const auto coefficients = window.coefficients();
    auto input = context.input();
    for (std::size_t i = 0; i < coefficients.size(); ++i) {
        const auto sample = samples.at(i);
        input[i] = std::complex<float>{sample.i, sample.q} * coefficients[i];
    }
    std::ranges::fill(input.subspan(coefficients.size()), std::complex<float>{});
}

} // namespace

SelectionReadResult SelectionFft::compute(const io::IIqDataSource& source,
                                          const SelectionFftRequest& request, FftContext& context,
                                          const Window& window, const std::stop_token& stop) {
    if (stop.stop_requested()) {
        return io::ReadError::Cancelled;
    }
    const auto& roi = request.roi;
    const auto n = context.size();
    if (!validSelection(roi, window, n)) {
        return io::ReadError::InvalidRange;
    }
    const auto snapshot = source.snapshot();
    const auto lookup = resolveSegment(snapshot, roi);
    if (const auto* error = std::get_if<io::ReadError>(&lookup)) {
        return *error;
    }
    const auto& segment = *std::get<const io::SignalSegment*>(lookup);
    validateOutput(request, window, n, segment);
    const auto read = source.acquireSamples(roi.samples, stop);
    if (const auto error = validateRead(read, roi, segment.id)) {
        return *error;
    }
    if (stop.stop_requested()) {
        return io::ReadError::Cancelled;
    }
    fillInput(context, window, std::get<io::SampleBlock>(read));
    if (stop.stop_requested()) {
        return io::ReadError::Cancelled;
    }
    const auto native = context.execute();
    if (stop.stop_requested()) {
        return io::ReadError::Cancelled;
    }
    SpectrumResult result({roi.source, roi.samples, request.quantity, request.payloadBudgetBytes}, segment,
                          window, native);
    // Another thread may request cancellation while SpectrumResult is being built.
    // cppcheck-suppress identicalConditionAfterEarlyExit
    if (stop.stop_requested()) {
        return io::ReadError::Cancelled;
    }
    return SelectionReadResult{std::move(result)};
}

} // namespace iqscope::fft
