#pragma once

#include "iqscope/coordinates/SampleCoordinates.hpp"
#include "iqscope/fft/FrequencyGrid.hpp"
#include "iqscope/fft/Spectrum.hpp"

#include <variant>
#include <vector>

namespace iqscope::fft {

struct SpectrumMetadata {
    io::SourceId source;
    io::SegmentId segment;
    io::SampleRange samples;
    coordinates::SamplePosition center;
    FrequencyGrid frequency;
    WindowType window;
    WindowMetrics windowMetrics;
};

// An owning single-frame result. All bins are centered. Complex coefficients
// are unscaled DFT values; real quantities use SpectrumScale's linear units.
// The real sample range is the coverage, never the padded FFT extent.
// The payload budget excludes metadata and allocator overhead.
class SpectrumResult {
  public:
    using Quantity = std::variant<SpectrumQuantity, std::monostate>;

    struct Request {
        io::SourceId source;
        io::SampleRange samples;
        Quantity quantity;
        std::size_t payloadBudgetBytes{};
    };

    // monostate requests complex coefficients instead of a real quantity.
    SpectrumResult(Request request, const io::SignalSegment& segment, const Window& window,
                   std::span<const std::complex<float>> native);

    [[nodiscard]] const SpectrumMetadata& metadata() const noexcept;
    [[nodiscard]] Quantity quantity() const noexcept;
    [[nodiscard]] std::span<const float> realBins() const noexcept;
    [[nodiscard]] std::span<const std::complex<float>> complexBins() const noexcept;

  private:
    SpectrumMetadata metadata_;
    Quantity quantity_;
    std::variant<std::vector<float>, std::vector<std::complex<float>>> bins_;
};

} // namespace iqscope::fft
