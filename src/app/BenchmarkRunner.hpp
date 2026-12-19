#pragma once

#include "SystemInfo.hpp"

#include <QDateTime>
#include <QList>
#include <QString>
#include <array>
#include <functional>
#include <stop_token>

namespace iqscope::app {

enum class BenchmarkOutcome { Completed, Cancelled, Failed };
enum class SpectralOperation { Fft, Stft };

struct BenchmarkSelection {
    bool resourceBudget;
    bool spectral;
};

struct BenchmarkBatch {
    qint64 operations;
    qint64 elapsedNs;
};

struct BenchmarkMeasurements {
    QList<BenchmarkBatch> batches;
    qint64 operations = 0;
    qint64 elapsedNs = 0;

    void add(BenchmarkBatch batch);
};

struct BenchmarkSpectralCase {
    SpectralOperation operation;
    int fftSize;
    BenchmarkMeasurements measurements;
};

struct BenchmarkRun {
    QString id;
    QDateTime started;
    QDateTime finished;
    SystemInfo system;
    BenchmarkSelection selected{};
    BenchmarkOutcome outcome = BenchmarkOutcome::Failed;
    QString detail;
    BenchmarkMeasurements resourceBudget;
    QList<BenchmarkSpectralCase> spectral;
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

inline constexpr std::array quickFftSizes{1024, 4096, 16384};
inline constexpr int quickStftFftSize = 4096;
inline constexpr int quickStftHop = 1024;
inline constexpr int quickStftFramesPerBlock = 16;
inline constexpr int quickStftSamples = quickStftFftSize + (quickStftFramesPerBlock - 1) * quickStftHop;
inline constexpr int quickSpectralBatches = 8;
inline constexpr int quickFftWarmup = 16;
inline constexpr int quickFftsPerBatch = 128;
inline constexpr int quickStftWarmup = 1;
inline constexpr double quickSampleRateHz = 96'000.0;
inline constexpr float quickSignalAmplitude = 0.5F;
inline constexpr double quickFftToneHz = 6000.0;
inline constexpr double quickStftStartHz = -12'000.0;
inline constexpr double quickStftEndHz = 12'000.0;

using BenchmarkProgress = std::function<void(int)>;

// Call from one background worker. Progress reports measured work only.
[[nodiscard]] BenchmarkRun runQuickBenchmark(BenchmarkSelection selected, QString platform,
                                             std::stop_token stop, const BenchmarkProgress& progress);
void measureQuickSpectral(QList<BenchmarkSpectralCase>& cases, std::stop_token stop,
                          const BenchmarkProgress& progress);

[[nodiscard]] QString benchmarkOutcomeName(BenchmarkOutcome outcome);
[[nodiscard]] BenchmarkReportFiles saveBenchmarkReport(const QString& root, const BenchmarkRun& run);

} // namespace iqscope::app
