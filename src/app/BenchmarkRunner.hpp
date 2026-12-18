#pragma once

#include "SystemInfo.hpp"

#include <QDateTime>
#include <QList>
#include <QString>
#include <functional>
#include <stop_token>

namespace iqscope::app {

enum class BenchmarkOutcome { Completed, Cancelled, Failed };

struct BenchmarkBatch {
    qint64 pairs;
    qint64 elapsedNs;
};

struct BenchmarkRun {
    QString id;
    QDateTime started;
    QDateTime finished;
    SystemInfo system;
    BenchmarkOutcome outcome = BenchmarkOutcome::Failed;
    QString detail;
    QList<BenchmarkBatch> batches;
    qint64 pairs = 0;
    qint64 elapsedNs = 0;
};

struct BenchmarkReportFiles {
    QString directory;
    QString archive;
    QString error;
};

inline constexpr int quickBatchCount = 10;
inline constexpr int quickPairsPerBatch = 300'000;
inline constexpr int quickWarmupPairs = 4096;
inline constexpr int quickReservationBytes = 4096;
inline constexpr int quickLimitBytes = 1024 * 1024;

// Call from one background worker. Progress reports measured work only.
[[nodiscard]] BenchmarkRun runQuickResourceBudget(QString platform, std::stop_token stop,
                                                  const std::function<void(int)>& progress);
[[nodiscard]] QString benchmarkOutcomeName(BenchmarkOutcome outcome);

[[nodiscard]] BenchmarkReportFiles saveBenchmarkReport(const QString& root, const BenchmarkRun& run);

} // namespace iqscope::app
