#include "iqscope/fft/FftContext.hpp"

#include <fftw3.h>

#include <algorithm>
#include <limits>
#include <mutex>
#include <stdexcept>
#include <type_traits>
#include <unordered_map>

namespace iqscope::fft {
namespace {

using Complex = std::complex<float>;

// FFTW documents the complex representation compatibility with C++ complex.
static_assert(sizeof(Complex) == sizeof(fftwf_complex));

// The planner is process-global even when several independent services exist.
// This mutex protects only FFTW non-execute operations, not spectral computation.
std::mutex plannerMutex;

struct BufferDeleter {
    void operator()(Complex* buffer) const noexcept { fftwf_free(buffer); }
};

using Buffer = std::unique_ptr<Complex[], BufferDeleter>;

Buffer allocateBuffer(std::size_t size) {
    Buffer result{static_cast<Complex*>(fftwf_malloc(size * sizeof(Complex)))};
    if (!result) {
        throw std::bad_alloc{};
    }
    // Start C++ object lifetimes explicitly in the aligned raw allocation.
    std::uninitialized_value_construct_n(result.get(), size);
    static_assert(std::is_trivially_destructible_v<Complex>);
    return result;
}

fftwf_complex* native(Complex* buffer) noexcept { return reinterpret_cast<fftwf_complex*>(buffer); }

struct Plan {
    fftwf_plan handle{};
    ~Plan() {
        if (handle != nullptr) {
            const std::lock_guard lock(plannerMutex);
            fftwf_destroy_plan(handle);
        }
    }
    Plan() = default;
    Plan(const Plan&) = delete;
    Plan& operator=(const Plan&) = delete;
};

void validateSize(std::size_t size, std::size_t budget) {
    if (size == 0 || size > static_cast<std::size_t>(std::numeric_limits<int>::max())) {
        throw std::invalid_argument("FFT size outside FFTW 1D range");
    }
    if (size > budget / (2 * sizeof(Complex))) {
        throw std::length_error("FFT working buffers exceed budget");
    }
}

} // namespace

struct FftPlanManager::Impl {
    std::mutex mutex;
    // Only live plans are retained. The complete key is size because direction,
    // flags, layout, precision and FFTW thread count are fixed by this backend.
    std::unordered_map<std::size_t, std::weak_ptr<Plan>> plans;

    std::shared_ptr<Plan> acquire(std::size_t size, Complex* input, Complex* output) {
        const std::lock_guard cacheLock(mutex);
        std::erase_if(plans, [](const auto& entry) { return entry.second.expired(); });
        if (const auto found = plans.find(size); found != plans.end()) {
            if (auto existing = found->second.lock()) {
                return existing;
            }
        }
        auto plan = std::make_shared<Plan>();
        {
            const std::lock_guard plannerLock(plannerMutex);
            // ESTIMATE does not overwrite planning arrays. All contexts use
            // fftwf_malloc with identical contiguous out-of-place layout.
            plan->handle = fftwf_plan_dft_1d(static_cast<int>(size), native(input), native(output),
                                             FFTW_FORWARD, FFTW_ESTIMATE);
        }
        if (plan->handle == nullptr) {
            throw std::runtime_error("FFTW could not create forward plan");
        }
        plans.insert_or_assign(size, plan);
        return plan;
    }
};

struct FftContext::Impl {
    std::size_t size;
    Buffer in;
    Buffer out;
    std::shared_ptr<Plan> plan;

    Impl(FftPlanManager::Impl& manager, std::size_t fftSize)
        : size(fftSize), in(allocateBuffer(size)), out(allocateBuffer(size)),
          plan(manager.acquire(size, in.get(), out.get())) {}
};

FftPlanManager::FftPlanManager() : impl_(std::make_unique<Impl>()) {}
FftPlanManager::~FftPlanManager() = default;

FftContext::FftContext(FftPlanManager& manager, std::size_t fftSize, std::size_t bufferBudgetBytes) {
    validateSize(fftSize, bufferBudgetBytes);
    impl_ = std::make_unique<Impl>(*manager.impl_, fftSize);
}

FftContext::~FftContext() = default;

std::size_t FftContext::size() const noexcept { return impl_->size; }

std::span<Complex> FftContext::input() noexcept { return {impl_->in.get(), impl_->size}; }

std::span<const Complex> FftContext::execute() noexcept {
    fftwf_execute_dft(impl_->plan->handle, native(impl_->in.get()), native(impl_->out.get()));
    return {impl_->out.get(), impl_->size};
}

} // namespace iqscope::fft
