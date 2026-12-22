#include "BenchmarkRunner.hpp"

#include "iqscope/resources/ResourceBudget.hpp"

#include <chrono>
#include <exception>
#include <latch>
#include <stdexcept>
#include <thread>
#include <vector>

namespace iqscope::app {
namespace {

using Clock = std::chrono::steady_clock;
using resources::ReservationStatus;
using resources::ResourceBudget;

constexpr resources::ReservationRequest request{
    .bytes = quickReservationBytes,
    .category = resources::MemoryCategory::Workspace,
    .accuracy = resources::MemoryAccuracy::Exact,
};

struct Counts {
    qint64 granted = 0;
    qint64 deferred = 0;
    qint64 rejected = 0;

    [[nodiscard]] qint64 attempts() const noexcept { return granted + deferred + rejected; }

    void add(const Counts& other) noexcept {
        granted += other.granted;
        deferred += other.deferred;
        rejected += other.rejected;
    }
};

struct WorkerResult {
    Counts counts;
    std::exception_ptr error;
};

struct ContentionBatch {
    Counts counts;
    qint64 elapsedNs = 0;
    std::exception_ptr error;
};

WorkerResult reserveAndRelease(ResourceBudget& budget, int attempts, const std::stop_token& stop,
                               const std::stop_token& threadStop) {
    WorkerResult result;
    try {
        for (int i = 0; i < attempts; ++i) {
            if (i % 256 == 0 && (stop.stop_requested() || threadStop.stop_requested())) {
                break;
            }
            auto reservation = budget.tryReserve(request);
            switch (reservation.status) {
            case ReservationStatus::Granted:
                reservation.reservation.reset();
                ++result.counts.granted;
                break;
            case ReservationStatus::Deferred:
                ++result.counts.deferred;
                break;
            case ReservationStatus::Impossible:
            case ReservationStatus::InvalidRequest:
                ++result.counts.rejected;
                return result;
            }
        }
    } catch (...) {
        result.error = std::current_exception();
    }
    return result;
}

ContentionBatch runBatch(ResourceBudget& budget, int workers, int attempts, std::stop_token stop) {
    std::latch ready(workers);
    std::latch start(1);
    std::latch done(workers);
    std::array<WorkerResult, quickContentionWorkers.back()> results{};
    std::vector<std::jthread> threads;
    threads.reserve(static_cast<std::size_t>(workers));
    try {
        for (int i = 0; i < workers; ++i) {
            threads.emplace_back([&, i](const std::stop_token& threadStop) {
                ready.count_down();
                start.wait();
                results[static_cast<std::size_t>(i)] =
                    reserveAndRelease(budget, attempts / workers, stop, threadStop);
                done.count_down();
            });
        }
    } catch (...) {
        for (auto& thread : threads) {
            thread.request_stop();
        }
        start.count_down();
        throw;
    }

    ready.wait();
    const auto started = Clock::now();
    start.count_down();
    done.wait();
    const auto elapsed = std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - started);
    ContentionBatch batch{.counts = {}, .elapsedNs = elapsed.count(), .error = {}};
    for (int i = 0; i < workers; ++i) {
        const auto& result = results[static_cast<std::size_t>(i)];
        batch.counts.add(result.counts);
        if (!batch.error && result.error) {
            batch.error = result.error;
        }
    }
    return batch;
}

void checkBatch(const ContentionBatch& batch, int planned, const std::stop_token& stop) {
    if (batch.error) {
        std::rethrow_exception(batch.error);
    }
    if (batch.counts.rejected != 0 || (!stop.stop_requested() && batch.counts.attempts() != planned)) {
        throw std::runtime_error(
            "ResourceBudget contention benchmark did not complete its planned reservations.");
    }
}

void measureCase(BenchmarkContentionCase& result, const std::stop_token& stop,
                 const BenchmarkProgress& progress) {
    ResourceBudget budget(quickContentionLimitBytes);
    result.measurements.batches.reserve(quickContentionBatchCount);
    const auto warmup = runBatch(budget, result.workers, quickContentionWarmupAttempts, stop);
    checkBatch(warmup, quickContentionWarmupAttempts, stop);

    for (int i = 0; i < quickContentionBatchCount && !stop.stop_requested(); ++i) {
        const auto sample = runBatch(budget, result.workers, quickContentionAttemptsPerBatch, stop);
        result.granted += sample.counts.granted;
        result.deferred += sample.counts.deferred;
        result.rejected += sample.counts.rejected;
        result.measurements.add({sample.counts.attempts(), sample.elapsedNs});
        checkBatch(sample, quickContentionAttemptsPerBatch, stop);

        constexpr auto planned =
            static_cast<qint64>(quickContentionBatchCount) * quickContentionAttemptsPerBatch;
        progress(static_cast<int>(100 * result.measurements.operations / planned));
    }
}

} // namespace

void measureQuickContention(QList<BenchmarkContentionCase>& cases, const std::stop_token& stop,
                            const BenchmarkProgress& progress) {
    for (qsizetype i = 0; i < cases.size() && !stop.stop_requested(); ++i) {
        measureCase(cases[i], stop,
                    [&](int percent) { progress(static_cast<int>((i * 100 + percent) / cases.size())); });
    }
}

} // namespace iqscope::app
