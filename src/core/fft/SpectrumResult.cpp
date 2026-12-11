#include "iqscope/fft/SpectrumResult.hpp"

#include <stdexcept>
#include <utility>

namespace iqscope::fft {
namespace {

SpectrumMetadata makeMetadata(io::SourceId source, const io::SignalSegment& segment, io::SampleRange samples,
                              const Window& window, std::size_t fftSize) {
    const auto center = coordinates::windowCenter(samples, segment.range);
    if (!center || samples.count() != window.coefficients().size() || fftSize < samples.count()) {
        throw std::invalid_argument("Spectrum requires a complete real window within one segment");
    }
    return {std::move(source), segment.id,      samples, *center, FrequencyGrid(fftSize, segment.metadata),
            window.type(),     window.metrics()};
}

} // namespace

SpectrumResult::SpectrumResult(io::SourceId source, const io::SignalSegment& segment, io::SampleRange samples,
                               const Window& window, std::span<const std::complex<float>> native,
                               Quantity quantity, std::size_t payloadBudgetBytes)
    : metadata_(makeMetadata(std::move(source), segment, samples, window, native.size())),
      quantity_(quantity) {
    if (const auto* real = std::get_if<SpectrumQuantity>(&quantity_)) {
        if (native.size() > payloadBudgetBytes / sizeof(float)) {
            throw std::length_error("Spectrum payload exceeds budget");
        }
        const SpectrumScale scale(window,
                                  {.fftSize = native.size(), .sampleRateHz = segment.metadata.sampleRateHz});
        auto& output = bins_.emplace<std::vector<float>>(native.size());
        scale.write(native, *real, output);
    } else {
        if (native.size() > payloadBudgetBytes / sizeof(std::complex<float>)) {
            throw std::length_error("Spectrum payload exceeds budget");
        }
        auto& output = bins_.emplace<std::vector<std::complex<float>>>(native.size());
        for (std::size_t i = 0; i < native.size(); ++i) {
            output[i] = native[nativeBinIndex(i, native.size())];
        }
    }
}

const SpectrumMetadata& SpectrumResult::metadata() const noexcept { return metadata_; }

SpectrumResult::Quantity SpectrumResult::quantity() const noexcept { return quantity_; }

std::span<const float> SpectrumResult::realBins() const noexcept {
    if (const auto* bins = std::get_if<std::vector<float>>(&bins_)) {
        return *bins;
    }
    return {};
}

std::span<const std::complex<float>> SpectrumResult::complexBins() const noexcept {
    if (const auto* bins = std::get_if<std::vector<std::complex<float>>>(&bins_)) {
        return *bins;
    }
    return {};
}

} // namespace iqscope::fft
