#include "BenchmarkRunner.hpp"

#include "iqscope/resources/ResourceBudget.hpp"

#include <QUuid>
#include <chrono>
#include <exception>
#include <stdexcept>
#include <utility>

namespace iqscope::app {
namespace {

using Clock = std::chrono::steady_clock;
using resources::MemoryAccuracy;
using resources::MemoryCategory;
using resources::ReservationRequest;
using resources::ReservationStatus;
using resources::ResourceBudget;

constexpr ReservationRequest reservation{
    .bytes = quickReservationBytes,
    .category = MemoryCategory::Workspace,
    .accuracy = MemoryAccuracy::Exact,
};

BenchmarkBatch measurePairs(ResourceBudget& budget, int limit, std::stop_token stop) {
    const auto started = Clock::now();
    int completed = 0;
    for (; completed < limit; ++completed) {
        if (completed % 256 == 0 && stop.stop_requested()) {
            break;
        }
        auto grant = budget.tryReserve(reservation);
        if (grant.status != ReservationStatus::Granted) {
            break;
        }
        grant.reservation.reset();
    }
    const auto elapsed = std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - started);
    return {.operations = completed, .elapsedNs = elapsed.count()};
}

void measureBudget(BenchmarkMeasurements& measurements, std::stop_token stop,
                   const BenchmarkProgress& progress) {
    ResourceBudget budget(quickLimitBytes);
    measurements.batches.reserve(quickBatchCount);
    const auto warmup = measurePairs(budget, quickWarmupPairs, stop);
    if (!stop.stop_requested() && warmup.operations != quickWarmupPairs) {
        throw std::runtime_error("ResourceBudget rejected a warm-up reservation.");
    }
    for (int batch = 0; batch < quickBatchCount && !stop.stop_requested(); ++batch) {
        const auto sample = measurePairs(budget, quickPairsPerBatch, stop);
        measurements.add(sample);
        if (!stop.stop_requested() && sample.operations != quickPairsPerBatch) {
            throw std::runtime_error("ResourceBudget rejected a measured reservation.");
        }
        const auto planned = static_cast<qint64>(quickBatchCount) * quickPairsPerBatch;
        progress(static_cast<int>(100 * measurements.operations / planned));
    }
}

} // namespace

QString benchmarkOutcomeName(BenchmarkOutcome outcome) {
    switch (outcome) {
    case BenchmarkOutcome::Completed:
        return QStringLiteral("Completed");
    case BenchmarkOutcome::Cancelled:
        return QStringLiteral("Cancelled");
    case BenchmarkOutcome::Failed:
        return QStringLiteral("Failed");
    }
    return QStringLiteral("Failed");
}

void BenchmarkMeasurements::add(BenchmarkBatch batch) {
    if (batch.operations > 0) {
        batches.append(batch);
        operations += batch.operations;
        elapsedNs += batch.elapsedNs;
    }
}

BenchmarkRun runQuickBenchmark(BenchmarkSelection selected, QString platform, std::stop_token stop,
                               const BenchmarkProgress& progress) {
    BenchmarkRun run;
    run.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    run.started = QDateTime::currentDateTimeUtc();
    run.selected = selected;
    if (selected.spectral) {
        for (const auto size : quickFftSizes) {
            run.spectral.append(BenchmarkSpectralCase{SpectralOperation::Fft, size, {}});
        }
        run.spectral.append(BenchmarkSpectralCase{SpectralOperation::Stft, quickStftFftSize, {}});
    }

    auto lastUpdate = Clock::now() - std::chrono::milliseconds(100);
    const auto publishProgress = [&](int percent) {
        const auto now = Clock::now();
        if (now - lastUpdate >= std::chrono::milliseconds(100)) {
            progress(percent);
            lastUpdate = now;
        }
    };
    const auto budgetShare = selected.resourceBudget ? (selected.spectral ? 50 : 100) : 0;
    try {
        run.system = readSystemInfo(std::move(platform));
        if (selected.resourceBudget && !stop.stop_requested()) {
            measureBudget(run.resourceBudget, stop,
                          [&](int percent) { publishProgress(percent * budgetShare / 100); });
        }
        if (selected.spectral && !stop.stop_requested()) {
            measureQuickSpectral(run.spectral, stop, [&](int percent) {
                publishProgress(budgetShare + percent * (100 - budgetShare) / 100);
            });
        }
        run.outcome = stop.stop_requested() ? BenchmarkOutcome::Cancelled : BenchmarkOutcome::Completed;
    } catch (const std::exception& error) {
        run.detail = QString::fromUtf8(error.what());
    }
    run.finished = QDateTime::currentDateTimeUtc();
    return run;
}

} // namespace iqscope::app
