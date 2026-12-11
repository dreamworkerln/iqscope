#include "iqscope/fft/SelectionFft.hpp"

#include <algorithm>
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

} // namespace

SelectionReadResult SelectionFft::compute(const io::IIqDataSource& source,
                                          const coordinates::PhysicalRoi& roi, FftContext& context,
                                          const Window& window, SpectrumResult::Quantity quantity,
                                          std::size_t payloadBudgetBytes, const std::stop_token& stop) {
    if (stop.stop_requested()) {
        return io::ReadError::Cancelled;
    }
    const auto coefficients = window.coefficients();
    const auto n = context.size();
    if (roi.band || roi.samples.count() == 0 || roi.samples.count() != coefficients.size() ||
        coefficients.size() > n) {
        return io::ReadError::InvalidRange;
    }
    const auto snapshot = source.snapshot();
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
    if (const auto* real = std::get_if<SpectrumQuantity>(&quantity)) {
        switch (*real) {
        case SpectrumQuantity::Amplitude:
        case SpectrumQuantity::TonePower:
        case SpectrumQuantity::PowerSpectralDensity:
            break;
        default:
            throw std::invalid_argument("Unknown spectrum quantity");
        }
    }
    const auto elementSize =
        std::holds_alternative<SpectrumQuantity>(quantity) ? sizeof(float) : sizeof(std::complex<float>);
    if (n > payloadBudgetBytes / elementSize) {
        throw std::length_error("Selection FFT payload exceeds budget");
    }
    // Validate physical grid and normalization before reading or executing.
    const FrequencyGrid frequency(n, segment->metadata);
    const SpectrumScale scale(window, {.fftSize = n, .sampleRateHz = frequency.metadata().sampleRateHz});
    (void)scale;
    const auto read = source.acquireSamples(roi.samples, stop);
    if (const auto* error = std::get_if<io::ReadError>(&read)) {
        return *error;
    }
    const auto* samples = std::get_if<io::SampleBlock>(&read);
    if (samples == nullptr || samples->source() != roi.source || samples->segment() != segment->id ||
        samples->range() != roi.samples) {
        return io::ReadError::Discontinuity;
    }
    if (stop.stop_requested()) {
        return io::ReadError::Cancelled;
    }
    auto input = context.input();
    for (std::size_t i = 0; i < coefficients.size(); ++i) {
        const auto sample = samples->at(i);
        input[i] = std::complex<float>{sample.i, sample.q} * coefficients[i];
    }
    std::ranges::fill(input.subspan(coefficients.size()), std::complex<float>{});
    if (stop.stop_requested()) {
        return io::ReadError::Cancelled;
    }
    const auto native = context.execute();
    if (stop.stop_requested()) {
        return io::ReadError::Cancelled;
    }
    SpectrumResult result(roi.source, *segment, roi.samples, window, native, quantity, payloadBudgetBytes);
    // Another thread may request cancellation while SpectrumResult is being built.
    // cppcheck-suppress identicalConditionAfterEarlyExit
    if (stop.stop_requested()) {
        return io::ReadError::Cancelled;
    }
    return SelectionReadResult{std::move(result)};
}

} // namespace iqscope::fft
