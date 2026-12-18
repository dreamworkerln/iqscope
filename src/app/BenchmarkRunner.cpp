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
    return {.pairs = completed, .elapsedNs = elapsed.count()};
}

void measureBudget(BenchmarkRun& run, std::stop_token stop, const std::function<void(int)>& progress) {
    ResourceBudget budget(quickLimitBytes);
    const auto warmup = measurePairs(budget, quickWarmupPairs, stop);
    if (!stop.stop_requested() && warmup.pairs != quickWarmupPairs) {
        throw std::runtime_error("ResourceBudget rejected a warm-up reservation.");
    }
    auto lastUpdate = Clock::now();
    for (int batch = 0; batch < quickBatchCount && !stop.stop_requested(); ++batch) {
        const auto sample = measurePairs(budget, quickPairsPerBatch, stop);
        if (sample.pairs > 0) {
            run.batches.append(sample);
            run.pairs += sample.pairs;
            run.elapsedNs += sample.elapsedNs;
        }
        if (!stop.stop_requested() && sample.pairs != quickPairsPerBatch) {
            throw std::runtime_error("ResourceBudget rejected a measured reservation.");
        }
        const auto now = Clock::now();
        if (now - lastUpdate >= std::chrono::milliseconds(100)) {
            const auto planned = static_cast<qint64>(quickBatchCount) * quickPairsPerBatch;
            progress(static_cast<int>(100 * run.pairs / planned));
            lastUpdate = now;
        }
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

BenchmarkRun runQuickResourceBudget(QString platform, std::stop_token stop,
                                    const std::function<void(int)>& progress) {
    BenchmarkRun run;
    run.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    run.started = QDateTime::currentDateTimeUtc();
    try {
        run.system = readSystemInfo(std::move(platform));
        run.batches.reserve(quickBatchCount);
        measureBudget(run, stop, progress);
        run.outcome = stop.stop_requested() ? BenchmarkOutcome::Cancelled : BenchmarkOutcome::Completed;
    } catch (const std::exception& error) {
        run.detail = QString::fromUtf8(error.what());
    }
    run.finished = QDateTime::currentDateTimeUtc();
    return run;
}

} // namespace iqscope::app
