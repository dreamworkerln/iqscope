#include "BenchmarkRunner.hpp"
#include "StftTilePipeline.hpp"

#include "iqscope/cache/TypedCache.hpp"
#include "iqscope/io/IqSynthesizer.hpp"
#include "iqscope/io/RawIqFile.hpp"

#include <QDataStream>
#include <QDir>
#include <QFile>
#include <QStorageInfo>
#include <QTemporaryDir>
#include <chrono>
#include <stdexcept>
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

BenchmarkBatch measureCacheAcquire(Cache& cache, std::stop_token stop) {
    const auto started = Clock::now();
    int completed = 0;
    for (; completed < quickCacheAcquiresPerBatch && !stop.stop_requested(); ++completed) {
        if (!cache.acquire(completed % quickCacheEntries)) {
            throw std::runtime_error("Cache benchmark lookup missed a preloaded entry.");
        }
    }
    return {completed, elapsedNs(started)};
}

BenchmarkBatch measureCachePublish(Cache& cache, resources::ResourceBudget& budget, std::stop_token stop) {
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

BenchmarkBatch measureCacheBatch(CoreOperation operation, std::stop_token stop) {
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

    bool prepare(std::stop_token stop) {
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

BenchmarkBatch measureIq(const io::IIqDataSource& source, bool permuted, double& sum, std::stop_token stop) {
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

void measureIqCase(BenchmarkCoreCase& result, IqFixture& fixture, std::stop_token stop,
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

BenchmarkBatch runScheduledTiles(StftTilePipeline& pipeline,
                                 const std::shared_ptr<const io::IIqDataSource>& source,
                                 std::uint64_t revision, std::stop_token stop) {
    constexpr std::size_t target = quickScheduledFramesPerTile * quickScheduledFftSize * sizeof(float);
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

    std::vector<TaskSubmission> scheduled;
    scheduled.reserve(plans.size());
    const auto start = Clock::now();
    for (const auto& plan : plans) {
        if (stop.stop_requested()) {
            break;
        }
        auto submit = pipeline.submit(source, plan, TaskPriority::Visible, 1);
        if (submit.scheduled.status != TaskSubmitStatus::Accepted || !submit.scheduled.completion.valid()) {
            throw std::runtime_error("Cannot submit the benchmark STFT tile.");
        }
        scheduled.push_back(std::move(submit.scheduled));
    }

    qint64 completed = 0;
    for (auto& task : scheduled) {
        while (task.completion.wait_for(std::chrono::milliseconds(10)) != std::future_status::ready) {
            if (stop.stop_requested()) {
                (void)pipeline.scheduler().cancel(task.id);
            }
        }
        switch (task.completion.get()) {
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
    return {completed, elapsedNs(start)};
}

void measureScheduledTiles(BenchmarkCoreCase& result, std::stop_token stop,
                           const BenchmarkProgress& progress) {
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
    (void)runScheduledTiles(pipeline, source, 0, stop);
    for (int batch = 1; batch <= quickScheduledBatches && !stop.stop_requested(); ++batch) {
        result.measurements.add(runScheduledTiles(pipeline, source, static_cast<std::uint64_t>(batch), stop));
        progress(batch * 100 / quickScheduledBatches);
    }
}

void measureGui(BenchmarkCoreCase& result, const BenchmarkRoundTrip& probe, std::stop_token stop,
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
    }
    return {};
}

void measureQuickCore(QList<BenchmarkCoreCase>& cases, const BenchmarkInputs& inputs, std::stop_token stop,
                      const BenchmarkProgress& progress) {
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
            measureScheduledTiles(current, stop, caseProgress);
            break;
        }
    }
}

} // namespace iqscope::app
