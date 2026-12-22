#pragma once

#include "StftPrefetch.hpp"
#include "SystemInfo.hpp"

#include <cstdint>
#include <mutex>

#include <QDateTime>
#include <QList>
#include <QString>
#include <array>
#include <functional>
#include <optional>
#include <stop_token>

namespace iqscope::app {

enum class BenchmarkOutcome : std::uint8_t { Completed, Cancelled, Failed };
enum class SpectralOperation : std::uint8_t { Fft, Stft };
enum class CoreOperation : std::uint8_t {
    CacheAcquire,
    CachePublish,
    CacheEvict,
    IqSequential,
    IqRandom,
    GuiRoundTrip,
    ScheduledStftTiles,
    StftDeduplication,
    StftPrefetch,
    StftExactLod,
    StftSparseLod
};

struct BenchmarkSelection {
    bool resourceBudget;
    bool spectral;
    bool contention;
    bool cache;
    bool iqIo;
    bool gui;
    bool scheduledTiles;
    bool stftDeduplication;
    bool stftPrefetchLod;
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

struct BenchmarkContentionCase {
    int workers;
    BenchmarkMeasurements measurements;
    qint64 granted = 0;
    qint64 deferred = 0;
    qint64 rejected = 0;
};

struct BenchmarkCoreCase {
    CoreOperation operation;
    BenchmarkMeasurements measurements;
    QString filesystem;
    double sampleSum = 0;
    int consumers = 0;
    qint64 physicalJobs = 0;
    qint64 joined = 0;
    qint64 observedFrames = 0;
    qint64 availableFrames = 0;
    qint64 prefetchedUsed = 0;
};

using BenchmarkRoundTrip = std::function<std::optional<qint64>(std::stop_token)>;

struct BenchmarkDiagnostics {
    std::mutex mutex;
    bool running{};
    std::optional<SchedulerSnapshot> scheduler;
    std::optional<StftPrefetchSnapshot> prefetch;
    std::optional<BenchmarkBatch> exact;
    std::optional<BenchmarkBatch> preview;
    qint64 observedFrames{};
    qint64 availableFrames{};
};

struct BenchmarkInputs {
    QString platform;
    QString reportRoot;
    BenchmarkRoundTrip guiRoundTrip;
    BenchmarkDiagnostics* diagnostics{};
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
    QList<BenchmarkContentionCase> contention;
    QList<BenchmarkCoreCase> core;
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

inline constexpr std::array quickContentionWorkers{1, 2, 4};
inline constexpr int quickContentionLimitBytes = 2 * quickReservationBytes;
inline constexpr int quickContentionWarmupAttempts = 4096;
inline constexpr int quickContentionBatchCount = 6;
inline constexpr int quickContentionAttemptsPerBatch = 160'000;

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

inline constexpr int quickCacheEntries = 64;
inline constexpr int quickCachePayloadBytes = 4096;
inline constexpr int quickCacheBatches = 6;
inline constexpr int quickCacheAcquiresPerBatch = 64'000;
inline constexpr int quickIqBlockSamples = 8192;
inline constexpr int quickIqBlocks = 128;
inline constexpr int quickIqPasses = 4;
inline constexpr double quickIqToneHz = 6000.0;
inline constexpr int quickGuiRoundTrips = 32;
inline constexpr int quickScheduledWorkers = 2;
inline constexpr int quickScheduledFftSize = 1024;
inline constexpr int quickScheduledHop = 512;
inline constexpr int quickScheduledFramesPerTile = 16;
inline constexpr int quickScheduledTiles = 4;
inline constexpr int quickScheduledBatches = 4;
inline constexpr int quickScheduledBudgetBytes = 16 * 1024 * 1024;
inline constexpr std::array quickDedupConsumers{1, 8, 32};
inline constexpr int quickDedupBatches = 4;
inline constexpr int quickLodLevel = 3;
inline constexpr int quickLodRowsPerTile = 4;
inline constexpr int quickLodPreviewSamples = 2;
inline constexpr int quickPrefetchDepth = 2;

using BenchmarkProgress = std::function<void(int)>;

// Call from one background worker. Progress reports measured work only.
[[nodiscard]] BenchmarkRun runQuickBenchmark(BenchmarkSelection selected, const BenchmarkInputs& inputs,
                                             const std::stop_token& stop, const BenchmarkProgress& progress);
void measureQuickSpectral(QList<BenchmarkSpectralCase>& cases, const std::stop_token& stop,
                          const BenchmarkProgress& progress);

void measureQuickContention(QList<BenchmarkContentionCase>& cases, const std::stop_token& stop,
                            const BenchmarkProgress& progress);

void measureQuickCore(QList<BenchmarkCoreCase>& cases, const BenchmarkInputs& inputs,
                      const std::stop_token& stop, const BenchmarkProgress& progress);
[[nodiscard]] QString coreOperationName(CoreOperation operation);

[[nodiscard]] QString benchmarkOutcomeName(BenchmarkOutcome outcome);
[[nodiscard]] BenchmarkReportFiles saveBenchmarkReport(const QString& root, const BenchmarkRun& run);

} // namespace iqscope::app
