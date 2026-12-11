#pragma once

#include "iqscope/coordinates/PhysicalRoi.hpp"
#include "iqscope/fft/FftContext.hpp"
#include "iqscope/fft/SpectrumResult.hpp"
#include "iqscope/io/IIqDataSource.hpp"

namespace iqscope::fft {

using SelectionReadResult = std::variant<SpectrumResult, io::ReadError>;

// Analyze exactly one time-only ROI within one segment of the current snapshot.
// A frequency-band ROI is rejected: this is not a channel filter. The caller
// supplies an exclusive context and a window of exactly M real samples.
// Context size N=M by default at the caller; N>M explicitly requests padding.
// No reads outside ROI, no clipping, no partial result. Payload budget is
// separate from the caller's workspace/window budgets.
class SelectionFft {
  public:
    [[nodiscard]] static SelectionReadResult compute(const io::IIqDataSource& source,
                                                     const coordinates::PhysicalRoi& roi, FftContext& context,
                                                     const Window& window, SpectrumResult::Quantity quantity,
                                                     std::size_t payloadBudgetBytes,
                                                     const std::stop_token& stop = {});
};

} // namespace iqscope::fft
