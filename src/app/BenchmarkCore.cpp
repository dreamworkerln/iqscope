#include "BenchmarkRunner.hpp"
#include "StftPrefetch.hpp"

#include "iqscope/cache/TypedCache.hpp"
#include "iqscope/io/IqSynthesizer.hpp"
#include "iqscope/io/RawIqFile.hpp"

#include <QDataStream>
#include <QDir>
#include <QFile>
#include <QStorageInfo>
#include <QTemporaryDir>
#include <chrono>
#include <semaphore>
#include <stdexcept>
#include <thread>
#include <vector>

namespace iqscope::app {
namespace {

using Clock = std::chrono::steady_clock;
using CacheValue = std::array<std::byte, quickCachePayloadBytes>;
using Cache = cache::TypedCache<int, CacheValue>;
using Payload = cache::CachePayload<CacheValue>;

constexpr std::size_t cacheEntryBytes = quickCachePayloadBytes + 128;
constexpr std::size_t cacheLimit = quickCacheEntries * cacheEntryBytes;
constexpr qint64 iqBlockBytes = quickIqBlockSamples * static_cast<qint64>(io::cf32LeSampleBytes);

qint64 elapsedNs(Clock::time_point started) {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - started).count();
}

Payload prepareValue(resources::ResourceBudget& budget) {
    auto grant = budget.tryReserve({
        .bytes = cacheEntryBytes,
        .category = resources::MemoryCategory::InFlight,
        .accuracy = resources::MemoryAccuracy::Estimated,
    });
    if (grant.status != resources::ReservationStatus::Granted) {
        throw std::runtime_error("Cache benchmark resource reservation failed.");
    }
    return {std::move(grant.reservation), std::make_unique<CacheValue>()};
}

void publishValue(Cache& cache, int key, Payload& value) {
    if (cache.publish(key, value) != cache::CachePublishResult::Published) {
        throw std::runtime_error("Cache benchmark publication failed.");
    }
}

void populate(Cache& cache, resources::ResourceBudget& budget) {
    for (int i = 0; i < quickCacheEntries; ++i) {
        auto value = prepareValue(budget);
        publishValue(cache, i, value);
    }
}

BenchmarkBatch measureCacheAcquire(Cache& cache, const std::stop_token& stop) {
    const auto started = Clock::now();
    int completed = 0;
    for (; completed < quickCacheAcquiresPerBatch && !stop.stop_requested(); ++completed) {
        if (!cache.acquire(completed % quickCacheEntries)) {
            throw std::runtime_error("Cache benchmark lookup missed a preloaded entry.");
        }
    }
    return {completed, elapsedNs(started)};
}

BenchmarkBatch measureCachePublish(Cache& cache, resources::ResourceBudget& budget,
                                   const std::stop_token& stop) {
    std::vector<Payload> prepared;
    prepared.reserve(quickCacheEntries);
    for (int i = 0; i < quickCacheEntries; ++i) {
        prepared.push_back(prepareValue(budget));
    }
    const auto started = Clock::now();
    int completed = 0;
    for (; completed < quickCacheEntries && !stop.stop_requested(); ++completed) {
        publishValue(cache, completed, prepared[static_cast<std::size_t>(completed)]);
    }
    return {completed, elapsedNs(started)};
}

BenchmarkBatch measureCacheEvict(Cache& cache, const std::stop_token& stop) {
    const auto started = Clock::now();
    int completed = 0;
    for (; completed < quickCacheEntries && !stop.stop_requested(); ++completed) {
        if (cache.evictBytes(cacheEntryBytes) != cacheEntryBytes) {
            throw std::runtime_error("Cache benchmark eviction did not release a preloaded entry.");
        }
    }
    return {completed, elapsedNs(started)};
}

BenchmarkBatch measureCacheBatch(CoreOperation operation, const std::stop_token& stop) {
    resources::ResourceBudget budget(cacheLimit);
    Cache cache(budget, cacheLimit);
    if (operation == CoreOperation::CachePublish) {
        return measureCachePublish(cache, budget, stop);
    }
    populate(cache, budget);
    if (operation == CoreOperation::CacheAcquire) {
        return measureCacheAcquire(cache, stop);
    }
    return measureCacheEvict(cache, stop);
}

QByteArray makeIqFixtureBlock() {
    const io::IqSynthesizer source({"benchmark-iq-file"}, {.sampleCount = quickIqBlockSamples,
                                                           .sampleRateHz = quickSampleRateHz,
                                                           .amplitude = quickSignalAmplitude,
                                                           .waveform = io::IqTone{quickIqToneHz}});
    const auto samples = source.acquireSamples({{0}, {quickIqBlockSamples}});
    const auto& block = std::get<io::SampleBlock>(samples);
    QByteArray bytes;
    bytes.reserve(static_cast<int>(iqBlockBytes));
    QDataStream out(&bytes, QIODevice::WriteOnly);
    out.setByteOrder(QDataStream::LittleEndian);
    out.setFloatingPointPrecision(QDataStream::SinglePrecision);
    for (std::uint64_t i = 0; i < block.size(); ++i) {
        const auto sample = block.at(i);
        out << sample.i << sample.q;
    }
    if (out.status() != QDataStream::Ok || bytes.size() != iqBlockBytes) {
        throw std::runtime_error("Cannot encode benchmark IQ fixture.");
    }
    return bytes;
}

class IqFixture {
  public:
    explicit IqFixture(const QString& root)
        : directory_(QDir(root).filePath(QStringLiteral(".iq-benchmark-XXXXXX"))) {
        if (!directory_.isValid()) {
            throw std::runtime_error("Cannot create the temporary IQ benchmark directory.");
        }
    }

    bool prepare(const std::stop_token& stop) {
        const auto path = QDir(directory_.path()).filePath(QStringLiteral("fixture.cf32"));
        QFile file(path);
        if (!file.open(QIODevice::WriteOnly | QIODevice::NewOnly)) {
            throw std::runtime_error("Cannot create the temporary IQ benchmark file.");
        }
        const auto bytes = makeIqFixtureBlock();
        for (int i = 0; i < quickIqBlocks; ++i) {
            if (stop.stop_requested()) {
                return false;
            }
            if (file.write(bytes) != bytes.size()) {
                throw std::runtime_error("Cannot write the temporary IQ benchmark file.");
            }
        }
        if (!file.flush()) {
            throw std::runtime_error("Cannot flush the temporary IQ benchmark file.");
        }
        file.close();
        file_ = io::openRawIqFile(QFile::encodeName(path).constData(), {"benchmark-file"},
                                  {.sampleRateHz = quickSampleRateHz, .centerFrequencyHz = std::nullopt});
        return true;
    }

    [[nodiscard]] const io::IIqDataSource& source() const { return *file_.source; }
    [[nodiscard]] QString filesystem() const {
        return QString::fromLatin1(QStorageInfo(directory_.path()).fileSystemType());
    }

  private:
    QTemporaryDir directory_;
    io::RawIqFile file_;
};

BenchmarkBatch measureIq(const io::IIqDataSource& source, bool permuted, double& sum,
                         const std::stop_token& stop) {
    const auto started = Clock::now();
    int completed = 0;
    for (; completed < quickIqBlocks && !stop.stop_requested(); ++completed) {
        const auto block = permuted ? (completed * 73 + 19) % quickIqBlocks : completed;
        const auto first = static_cast<std::uint64_t>(block) * quickIqBlockSamples;
        const auto read = source.acquireSamples({{first}, {first + quickIqBlockSamples}}, stop);
        const auto* samples = std::get_if<io::SampleBlock>(&read);
        if (!samples) {
            if (stop.stop_requested()) {
                break;
            }
            throw std::runtime_error("Cannot read the temporary IQ benchmark file.");
        }
        for (std::uint64_t i = 0; i < samples->size(); ++i) {
            const auto sample = samples->at(i);
            sum += static_cast<double>(sample.i) * sample.i + static_cast<double>(sample.q) * sample.q;
        }
    }
    return {completed * iqBlockBytes, elapsedNs(started)};
}

void measureIqCase(BenchmarkCoreCase& result, const IqFixture& fixture, const std::stop_token& stop,
                   const BenchmarkProgress& progress) {
    const auto permuted = result.operation == CoreOperation::IqRandom;
    result.filesystem = fixture.filesystem();
    double warmup = 0;
    (void)measureIq(fixture.source(), permuted, warmup, stop);
    for (int i = 0; i < quickIqPasses && !stop.stop_requested(); ++i) {
        result.measurements.add(measureIq(fixture.source(), permuted, result.sampleSum, stop));
        progress((i + 1) * 100 / quickIqPasses);
    }
}

void publishScheduler(BenchmarkDiagnostics* diagnostics, StftTilePipeline& pipeline) {
    if (diagnostics) {
        auto snapshot = pipeline.scheduler().snapshot();
        const std::scoped_lock lock(diagnostics->mutex);
        diagnostics->scheduler = snapshot;
    }
}

qint64 awaitTileRequests(std::vector<StftRequestHandle>& scheduled, const std::stop_token& stop,
                         StftTilePipeline& pipeline, BenchmarkDiagnostics* diagnostics) {
    publishScheduler(diagnostics, pipeline);
    qint64 completed = 0;
    for (const auto& task : scheduled) {
        const auto completion = task.completion();
        while (completion.wait_for(std::chrono::milliseconds(10)) != std::future_status::ready) {
            publishScheduler(diagnostics, pipeline);
            if (stop.stop_requested()) {
                for (auto& pending : scheduled) {
                    pending.cancel();
                }
            }
        }
        switch (completion.get()) {
        case TaskOutcome::Completed:
            ++completed;
            break;
        case TaskOutcome::Cancelled:
            break;
        case TaskOutcome::Failed:
        case TaskOutcome::Deferred:
        case TaskOutcome::Impossible:
            throw std::runtime_error("Scheduled STFT tile computation failed.");
        }
    }
    publishScheduler(diagnostics, pipeline);
    return completed;
}

BenchmarkBatch runScheduledTiles(StftTilePipeline& pipeline,
                                 const std::shared_ptr<const io::IIqDataSource>& source,
                                 std::uint64_t revision, const std::stop_token& stop,
                                 BenchmarkDiagnostics* diagnostics) {
    constexpr std::size_t target = sizeof(float) * quickScheduledFramesPerTile * quickScheduledFftSize;
    const fft::StftTileSettings settings{quickScheduledFftSize, quickScheduledHop, fft::WindowType::Hann,
                                         fft::SpectrumQuantity::TonePower, target};
    const auto snapshot = source->snapshot();
    if (!pipeline.advanceRevision(snapshot.id, revision)) {
        throw std::runtime_error("Cannot set the benchmark tile revision.");
    }
    std::vector<fft::StftTilePlan> plans;
    plans.reserve(quickScheduledTiles);
    for (int tile = 0; tile < quickScheduledTiles; ++tile) {
        auto plan = fft::planStftTile(snapshot, snapshot.segments.front().id, revision, settings,
                                      static_cast<std::uint64_t>(tile));
        if (!plan) {
            throw std::runtime_error("Benchmark input does not cover the planned STFT tiles.");
        }
        plans.push_back(std::move(*plan));
    }

    StftConsumer consumer;
    std::vector<StftRequestHandle> scheduled;
    scheduled.reserve(plans.size());
    const auto start = Clock::now();
    for (const auto& plan : plans) {
        if (stop.stop_requested()) {
            break;
        }
        auto submit = pipeline.submit(source, plan, consumer, TaskPriority::Visible, 1);
        if (submit.status != TaskSubmitStatus::Accepted || !submit.request) {
            throw std::runtime_error("Cannot submit the benchmark STFT tile.");
        }
        scheduled.push_back(std::move(submit.request));
    }

    const auto completed = awaitTileRequests(scheduled, stop, pipeline, diagnostics);
    return {completed, elapsedNs(start)};
}

void measureScheduledTiles(BenchmarkCoreCase& result, const std::stop_token& stop,
                           const BenchmarkProgress& progress, BenchmarkDiagnostics* diagnostics) {
    resources::ResourceBudget budget(quickScheduledBudgetBytes);
    auto limits = defaultSchedulerLimits();
    limits.workers = quickScheduledWorkers;
    StftTilePipeline pipeline(budget, limits, quickScheduledBudgetBytes / 2);
    constexpr auto frames = quickScheduledTiles * quickScheduledFramesPerTile;
    constexpr auto samples = quickScheduledFftSize + (frames - 1) * quickScheduledHop;
    const auto source = std::make_shared<const io::IqSynthesizer>(
        io::SourceId{"scheduled-stft-benchmark"},
        io::IqSynthesisParameters{.sampleCount = samples,
                                  .sampleRateHz = quickSampleRateHz,
                                  .amplitude = quickSignalAmplitude,
                                  .waveform = io::IqLinearChirp{quickStftStartHz, quickStftEndHz}});
    (void)runScheduledTiles(pipeline, source, 0, stop, diagnostics);
    for (int batch = 1; batch <= quickScheduledBatches && !stop.stop_requested(); ++batch) {
        result.measurements.add(
            runScheduledTiles(pipeline, source, static_cast<std::uint64_t>(batch), stop, diagnostics));
        progress(batch * 100 / quickScheduledBatches);
    }
}

// Hold the first real IQ read until every consumer has submitted. This fixes
// the workload shape so a fast machine cannot turn joins into cache hits.
class GatedTone final : public io::IIqDataSource {
  public:
    GatedTone()
        : source_({"benchmark-dedup"}, {.sampleCount = quickScheduledFftSize +
                                                       (quickScheduledFramesPerTile - 1) * quickScheduledHop,
                                        .sampleRateHz = quickSampleRateHz,
                                        .amplitude = quickSignalAmplitude,
                                        .waveform = io::IqTone{quickIqToneHz}}) {}

    [[nodiscard]] io::SourceSnapshot snapshot() const override { return source_.snapshot(); }

    [[nodiscard]] io::ReadResult acquireSamples(io::SampleRange range, std::stop_token stop) const override {
        while (!opened_.load() && !stop.stop_requested()) {
            (void)gate_.try_acquire_for(std::chrono::milliseconds(10));
        }
        return source_.acquireSamples(range, stop);
    }

    void open() {
        opened_ = true;
        gate_.release();
    }

  private:
    io::IqSynthesizer source_;
    std::atomic<bool> opened_{false};
    mutable std::binary_semaphore gate_{0};
};

BenchmarkBatch measureDedupBatch(StftTilePipeline& pipeline, BenchmarkCoreCase& result,
                                 std::uint64_t revision, const std::stop_token& stop,
                                 BenchmarkDiagnostics* diagnostics) {
    constexpr std::size_t target = sizeof(float) * quickScheduledFramesPerTile * quickScheduledFftSize;
    const fft::StftTileSettings settings{quickScheduledFftSize, quickScheduledHop, fft::WindowType::Hann,
                                         fft::SpectrumQuantity::TonePower, target};
    const auto source = std::make_shared<GatedTone>();
    const auto snapshot = source->snapshot();
    const auto plan = fft::planStftTile(snapshot, snapshot.segments.front().id, revision, settings, 0);
    if (!plan || !pipeline.advanceRevision(snapshot.id, revision)) {
        throw std::runtime_error("Cannot prepare the STFT deduplication benchmark.");
    }

    std::vector<std::unique_ptr<StftConsumer>> consumers;
    std::vector<StftRequestHandle> requests;
    consumers.reserve(static_cast<std::size_t>(result.consumers));
    requests.reserve(static_cast<std::size_t>(result.consumers));
    for (int i = 0; i < result.consumers; ++i) {
        consumers.push_back(std::make_unique<StftConsumer>());
    }
    const auto before = pipeline.requestSnapshot();
    const auto start = Clock::now();
    for (const auto& consumer : consumers) {
        if (stop.stop_requested()) {
            break;
        }
        auto submit = pipeline.submit(source, *plan, *consumer, TaskPriority::Visible, 1);
        if (submit.status != TaskSubmitStatus::Accepted || !submit.request) {
            throw std::runtime_error("Cannot subscribe to the STFT deduplication benchmark.");
        }
        requests.push_back(std::move(submit.request));
    }

    source->open();
    const auto completed = awaitTileRequests(requests, stop, pipeline, diagnostics);
    const auto elapsed = elapsedNs(start);
    const auto after = pipeline.requestSnapshot();
    const auto jobs = after.newJobs - before.newJobs;
    const auto joined = after.joined - before.joined;
    if (!stop.stop_requested() && (jobs != 1 || joined + 1 != static_cast<std::uint64_t>(result.consumers) ||
                                   completed != result.consumers)) {
        throw std::runtime_error(
            "Unexpected number of physical computations in the STFT deduplication benchmark.");
    }
    result.physicalJobs += static_cast<qint64>(jobs);
    result.joined += static_cast<qint64>(joined);
    return {completed, elapsed};
}

void measureDedup(BenchmarkCoreCase& result, const std::stop_token& stop, const BenchmarkProgress& progress,
                  BenchmarkDiagnostics* diagnostics) {
    resources::ResourceBudget budget(quickScheduledBudgetBytes);
    StftTilePipeline pipeline(budget, SchedulerLimits{.workers = 1});
    for (int batch = 1; batch <= quickDedupBatches && !stop.stop_requested(); ++batch) {
        result.measurements.add(
            measureDedupBatch(pipeline, result, static_cast<std::uint64_t>(batch), stop, diagnostics));
        progress(batch * 100 / quickDedupBatches);
    }
}

BenchmarkBatch measurePrefetchBatch(StftTilePipeline& pipeline, const resources::ResourceBudget& budget,
                                    const std::shared_ptr<const io::IIqDataSource>& source,
                                    const StftPrefetchViewport& view, BenchmarkCoreCase& result,
                                    const std::stop_token& stop, BenchmarkDiagnostics* diagnostics) {
    using namespace std::chrono_literals;
    StftPrefetch prefetch(pipeline, budget);
    const auto started = Clock::now();
    const auto publish = [&](const StftPrefetchSnapshot& snapshot) {
        publishScheduler(diagnostics, pipeline);
        if (diagnostics) {
            const std::scoped_lock lock(diagnostics->mutex);
            diagnostics->prefetch = snapshot;
        }
    };
    prefetch.update(1, source, view, quickPrefetchDepth);
    auto stats = prefetch.snapshot();
    constexpr auto timeout = 5s;
    while (stats.active > 0) {
        publish(stats);
        if (stop.stop_requested()) {
            prefetch.clear();
            publish(prefetch.snapshot());
            return {0, 0};
        }
        if (Clock::now() - started > timeout) {
            throw std::runtime_error("STFT prefetch benchmark timed out.");
        }
        std::this_thread::sleep_for(1ms);
        stats = prefetch.snapshot();
    }
    const auto elapsed = elapsedNs(started);
    const auto neighbor = fft::planStftTile(source->snapshot(), view.segment, view.revision, view.settings,
                                            view.endVisibleTile);
    if (stats.completed != 2ULL * quickPrefetchDepth || !neighbor || !pipeline.acquire(*neighbor)) {
        throw std::runtime_error("STFT prefetch did not warm the expected neighbors.");
    }
    prefetch.markUsed(*neighbor);
    stats = prefetch.snapshot();
    publish(stats);
    result.prefetchedUsed += static_cast<qint64>(stats.used);
    return {static_cast<qint64>(stats.completed), elapsed};
}

BenchmarkBatch measureLodBatch(StftTilePipeline& pipeline,
                               const std::shared_ptr<const io::IIqDataSource>& source,
                               const StftPrefetchViewport& view, BenchmarkCoreCase& result,
                               const std::stop_token& stop, BenchmarkDiagnostics* diagnostics) {
    const auto plan = fft::planStftTile(source->snapshot(), view.segment, view.revision, view.settings, 0);
    if (!plan) {
        throw std::runtime_error("Benchmark input does not cover the planned STFT LOD tile.");
    }
    StftConsumer consumer;
    std::vector<StftRequestHandle> requests;
    requests.reserve(1);
    const auto started = Clock::now();
    auto submission = pipeline.submit(source, *plan, consumer, TaskPriority::Visible, 1);
    if (submission.status != TaskSubmitStatus::Accepted || !submission.request) {
        throw std::runtime_error("Cannot submit the benchmark STFT LOD tile.");
    }
    requests.push_back(std::move(submission.request));
    const auto completed = awaitTileRequests(requests, stop, pipeline, diagnostics);
    const auto elapsed = elapsedNs(started);
    if (stop.stop_requested()) {
        return {0, 0};
    }
    const auto tile = requests.front().acquire();
    if (completed != 1 || !tile || tile->metadata().coverage.size() != quickLodRowsPerTile) {
        throw std::runtime_error("Unexpected coverage in the STFT LOD benchmark.");
    }
    for (const auto& row : tile->metadata().coverage) {
        result.observedFrames += static_cast<qint64>(row.observedFrames);
        result.availableFrames += static_cast<qint64>(row.availableFrames);
    }
    return {static_cast<qint64>(tile->metadata().coverage.size()), elapsed};
}

void measurePrefetchLod(BenchmarkCoreCase& result, const std::stop_token& stop,
                        const BenchmarkProgress& progress, BenchmarkDiagnostics* diagnostics) {
    constexpr auto frames = quickLodRowsPerTile * fft::stftFramesPerAggregate(quickLodLevel);
    constexpr auto samples = quickScheduledFftSize + (frames - 1) * quickScheduledHop;
    const auto source = std::make_shared<const io::IqSynthesizer>(
        io::SourceId{"stft-prefetch-lod-benchmark"},
        io::IqSynthesisParameters{.sampleCount = samples,
                                  .sampleRateHz = quickSampleRateHz,
                                  .amplitude = quickSignalAmplitude,
                                  .waveform = io::IqLinearChirp{quickStftStartHz, quickStftEndHz}});
    const auto snapshot = source->snapshot();
    const auto prefetch = result.operation == CoreOperation::StftPrefetch;
    fft::StftTileSettings settings{quickScheduledFftSize, quickScheduledHop, fft::WindowType::Hann,
                                   fft::SpectrumQuantity::TonePower,
                                   sizeof(float) * quickLodRowsPerTile * quickScheduledFftSize};
    if (!prefetch) {
        settings.lod.level = quickLodLevel;
        if (result.operation == CoreOperation::StftSparseLod) {
            settings.lod.mode = fft::StftLodMode::Sparse;
            settings.lod.previewSamples = quickLodPreviewSamples;
        }
    }
    resources::ResourceBudget budget(quickScheduledBudgetBytes);
    StftTilePipeline pipeline(budget, SchedulerLimits{.workers = quickScheduledWorkers});
    for (int batch = 1; batch <= quickScheduledBatches && !stop.stop_requested(); ++batch) {
        const auto revision = static_cast<std::uint64_t>(batch);
        if (!pipeline.advanceRevision(snapshot.id, revision)) {
            throw std::runtime_error("Cannot set the benchmark tile revision.");
        }
        const StftPrefetchViewport view{
            snapshot.segments.front().id, revision, settings, 2, 3, StftPan::Forward};
        const auto measured =
            prefetch ? measurePrefetchBatch(pipeline, budget, source, view, result, stop, diagnostics)
                     : measureLodBatch(pipeline, source, view, result, stop, diagnostics);
        if (measured.operations != 0) {
            result.measurements.add(measured);
            if (diagnostics && !prefetch) {
                const std::scoped_lock lock(diagnostics->mutex);
                if (result.operation == CoreOperation::StftSparseLod) {
                    diagnostics->preview = measured;
                    diagnostics->observedFrames = result.observedFrames;
                    diagnostics->availableFrames = result.availableFrames;
                } else {
                    diagnostics->exact = measured;
                }
            }
        }
        progress(batch * 100 / quickScheduledBatches);
    }
}

void measureGui(BenchmarkCoreCase& result, const BenchmarkRoundTrip& probe, const std::stop_token& stop,
                const BenchmarkProgress& progress) {
    if (!probe) {
        throw std::invalid_argument("Benchmark requires a live Qt event loop for the round-trip probe.");
    }
    for (int i = 0; i < quickGuiRoundTrips && !stop.stop_requested(); ++i) {
        const auto elapsed = probe(stop);
        if (!elapsed) {
            break;
        }
        result.measurements.add({1, *elapsed});
        progress((i + 1) * 100 / quickGuiRoundTrips);
    }
}

} // namespace

QString coreOperationName(CoreOperation operation) {
    switch (operation) {
    case CoreOperation::CacheAcquire:
        return QStringLiteral("Cache acquire");
    case CoreOperation::CachePublish:
        return QStringLiteral("Cache publish");
    case CoreOperation::CacheEvict:
        return QStringLiteral("LRU eviction");
    case CoreOperation::IqSequential:
        return QStringLiteral("IQ sequential read");
    case CoreOperation::IqRandom:
        return QStringLiteral("IQ permuted read");
    case CoreOperation::GuiRoundTrip:
        return QStringLiteral("Qt event loop round-trip");
    case CoreOperation::ScheduledStftTiles:
        return QStringLiteral("Scheduled STFT tiles");
    case CoreOperation::StftDeduplication:
        return QStringLiteral("STFT deduplication");
    case CoreOperation::StftPrefetch:
        return QStringLiteral("STFT prefetch");
    case CoreOperation::StftExactLod:
        return QStringLiteral("STFT Exact LOD");
    case CoreOperation::StftSparseLod:
        return QStringLiteral("STFT Sparse Preview");
    }
    return {};
}

void measureQuickCore(QList<BenchmarkCoreCase>& cases, const BenchmarkInputs& inputs,
                      const std::stop_token& stop, const BenchmarkProgress& progress) {
    std::unique_ptr<IqFixture> fixture;
    for (qsizetype i = 0; i < cases.size() && !stop.stop_requested(); ++i) {
        auto& current = cases[i];
        const auto caseProgress = [&](int percent) {
            progress(static_cast<int>((i * 100 + percent) / cases.size()));
        };
        switch (current.operation) {
        case CoreOperation::CacheAcquire:
        case CoreOperation::CachePublish:
        case CoreOperation::CacheEvict:
            for (int batch = 0; batch < quickCacheBatches && !stop.stop_requested(); ++batch) {
                current.measurements.add(measureCacheBatch(current.operation, stop));
                caseProgress((batch + 1) * 100 / quickCacheBatches);
            }
            break;
        case CoreOperation::IqSequential:
        case CoreOperation::IqRandom:
            if (!fixture) {
                if (!QDir::isAbsolutePath(inputs.reportRoot) || !QDir().mkpath(inputs.reportRoot)) {
                    throw std::runtime_error("Cannot prepare the Benchmark data directory.");
                }
                fixture = std::make_unique<IqFixture>(inputs.reportRoot);
                if (!fixture->prepare(stop)) {
                    return;
                }
            }
            measureIqCase(current, *fixture, stop, caseProgress);
            break;
        case CoreOperation::GuiRoundTrip:
            measureGui(current, inputs.guiRoundTrip, stop, caseProgress);
            break;
        case CoreOperation::ScheduledStftTiles:
            measureScheduledTiles(current, stop, caseProgress, inputs.diagnostics);
            break;
        case CoreOperation::StftDeduplication:
            measureDedup(current, stop, caseProgress, inputs.diagnostics);
            break;
        case CoreOperation::StftPrefetch:
        case CoreOperation::StftExactLod:
        case CoreOperation::StftSparseLod:
            measurePrefetchLod(current, stop, caseProgress, inputs.diagnostics);
            break;
        }
    }
}

} // namespace iqscope::app
