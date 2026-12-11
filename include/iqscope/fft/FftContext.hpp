#pragma once

#include <complex>
#include <cstddef>
#include <memory>
#include <span>

namespace iqscope::fft {

class FftContext;

// Explicitly owned service. Shares live forward, out-of-place ESTIMATE plans;
// contexts retain their plans independently of the service's lifetime.
class FftPlanManager {
  public:
    FftPlanManager();
    ~FftPlanManager();
    FftPlanManager(const FftPlanManager&) = delete;
    FftPlanManager& operator=(const FftPlanManager&) = delete;

  private:
    friend class FftContext;
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// One context per concurrent execution. No internal threads or backend allocations
// during execute. The caller budgets the two working buffers; FFTW's opaque
// plan storage and planner-internal allocations are additional resources.
class FftContext {
  public:
    FftContext(FftPlanManager& manager, std::size_t fftSize, std::size_t bufferBudgetBytes);
    ~FftContext();
    FftContext(const FftContext&) = delete;
    FftContext& operator=(const FftContext&) = delete;

    [[nodiscard]] std::size_t size() const noexcept;
    // Fill the entire input (including any intentional padding) before execute.
    // This is private workspace, never an alias of original IQ data.
    [[nodiscard]] std::span<std::complex<float>> input() noexcept;
    // Unnormalized forward DFT in native FFTW order. Borrowed until the next
    // execute or destruction; do not retain in an asynchronous result/cache.
    [[nodiscard]] std::span<const std::complex<float>> execute() noexcept;

  private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace iqscope::fft
