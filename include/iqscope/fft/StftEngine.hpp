#pragma once

#include "iqscope/fft/FftContext.hpp"
#include "iqscope/fft/SpectrumResult.hpp"
#include "iqscope/fft/StftGrid.hpp"
#include "iqscope/fft/StftLodTypes.hpp"
#include "iqscope/io/IIqDataSource.hpp"

namespace iqscope::fft {

struct StftMetadata {
    io::SourceId source;
    io::SegmentId segment;
    StftGrid grid;
    StftFrameRange frames;
    FrequencyGrid frequency;
    WindowType window;
    WindowMetrics windowMetrics;
    StftLodSettings lod{};
    std::vector<StftLodCoverage> coverage{};
};

// Immutable owning frame-major payload. Row indices are local to the block;
// physical coordinates come from grid.frameSamples(frames.first + row).
class StftBlock {
  public:
    [[nodiscard]] const StftMetadata& metadata() const noexcept;
    [[nodiscard]] SpectrumResult::Quantity quantity() const noexcept;
    [[nodiscard]] std::span<const float> realBins() const noexcept;
    [[nodiscard]] std::size_t payloadCapacityBytes() const noexcept;
    [[nodiscard]] std::span<const std::complex<float>> complexBins() const noexcept;

  private:
    friend class StftEngine;
    friend class StftLodEngine;
    StftBlock(StftMetadata metadata, SpectrumResult::Quantity quantity, std::size_t elements);
    void writeFrame(std::size_t offset, std::span<const std::complex<float>> native,
                    const SpectrumScale& scale);
    StftMetadata metadata_;
    SpectrumResult::Quantity quantity_;
    std::variant<std::vector<float>, std::vector<std::complex<float>>> bins_;
};

using StftReadResult = std::variant<StftBlock, io::ReadError>;

struct StftRequest {
    io::SourceId source;
    io::SignalSegment segment;
    std::uint64_t hopSize{};
    StftFrameRange frames;
    SpectrumResult::Quantity quantity;
    std::size_t payloadBudgetBytes{};
};

// Synchronous, no scheduler or cache. Caller supplies a snapshot's source and
// segment, an exclusive FFT context and a reusable window (M=N). Only complete
// frames within that segment are accepted. A read error/cancellation discards
// the entire block; never publish partial or zero-filled missing rows.
class StftEngine {
  public:
    [[nodiscard]] static StftReadResult compute(const io::IIqDataSource& source, const StftRequest& request,
                                                FftContext& context, const Window& window,
                                                const std::stop_token& stop = {});
};

} // namespace iqscope::fft
