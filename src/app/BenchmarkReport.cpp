#include "BenchmarkRunner.hpp"

#include "iqscope/Version.hpp"

#include <QDataStream>
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <algorithm>
#include <array>

namespace iqscope::app {
namespace {

struct ReportFile {
    QByteArray name;
    QByteArray contents;
};

using ReportFiles = std::array<ReportFile, 3>;

QString text(std::string_view value) {
    return QString::fromUtf8(value.data(), static_cast<qsizetype>(value.size()));
}

QString utc(const QDateTime& value) { return value.toString(Qt::ISODateWithMs); }

QString worktree(GitWorktree value) {
    switch (value) {
    case GitWorktree::Clean:
        return QStringLiteral("clean");
    case GitWorktree::Dirty:
        return QStringLiteral("dirty");
    case GitWorktree::Unknown:
        return QStringLiteral("unknown");
    }
    return QStringLiteral("unknown");
}

QJsonObject buildJson(const BuildInfo& build) {
    return {
        {QStringLiteral("version"), text(build.version)},
        {QStringLiteral("git_sha"), text(build.gitSha)},
        {QStringLiteral("git_short_sha"), text(build.gitShortSha)},
        {QStringLiteral("git_branch"), text(build.gitBranch)},
        {QStringLiteral("git_worktree"), worktree(build.gitWorktree)},
        {QStringLiteral("build_utc"), text(build.buildTimestampUtc)},
        {QStringLiteral("configuration"), text(build.configuration)},
        {QStringLiteral("compiler"), text(build.compiler)},
        {QStringLiteral("compiler_version"), text(build.compilerVersion)},
        {QStringLiteral("cpp_standard"), text(build.cppStandard)},
        {QStringLiteral("qt_build_version"), text(build.qtVersion)},
        {QStringLiteral("fftw_version"), text(build.fftwVersion)},
        {QStringLiteral("sanitizer"), text(build.sanitizer)},
        {QStringLiteral("architecture"), text(build.targetArchitecture)},
        {QStringLiteral("gui_enabled"), build.guiEnabled},
        {QStringLiteral("tests_enabled"), build.testsEnabled},
    };
}

QJsonValue optionalValue(const QString& value) {
    return value.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(value);
}

QJsonValue optionalValue(std::optional<quint64> value) {
    return value ? QJsonValue(static_cast<qint64>(*value)) : QJsonValue(QJsonValue::Null);
}

QJsonObject systemJson(const SystemInfo& system) {
    return {
        {QStringLiteral("distribution"), optionalValue(system.distribution)},
        {QStringLiteral("kernel"), optionalValue(system.kernel)},
        {QStringLiteral("qt_runtime_version"), optionalValue(system.qtVersion)},
        {QStringLiteral("qt_platform"), optionalValue(system.qtPlatform)},
        {QStringLiteral("cpu_model"), optionalValue(system.cpuModel)},
        {QStringLiteral("physical_cores"), optionalValue(system.physicalCores)},
        {QStringLiteral("logical_cpus"), optionalValue(system.logicalCpus)},
        {QStringLiteral("available_cpus"), optionalValue(system.availableCpus)},
        {QStringLiteral("ram_total_kib"), optionalValue(system.ramTotalKiB)},
        {QStringLiteral("ram_available_kib"), optionalValue(system.ramAvailableKiB)},
        {QStringLiteral("swap_total_kib"), optionalValue(system.swapTotalKiB)},
        {QStringLiteral("swap_free_kib"), optionalValue(system.swapFreeKiB)},
    };
}

QJsonObject workloadJson() {
    return {
        {QStringLiteral("scenario"), QStringLiteral("resource-budget.reserve-release")},
        {QStringLiteral("scenario_version"), 1},
        {QStringLiteral("mode"), QStringLiteral("isolated accounting; no payload allocation")},
        {QStringLiteral("budget_limit_bytes"), quickLimitBytes},
        {QStringLiteral("reservation_bytes"), quickReservationBytes},
        {QStringLiteral("warmup_pairs_planned"), quickWarmupPairs},
        {QStringLiteral("batches_planned"), quickBatchCount},
        {QStringLiteral("pairs_per_batch_planned"), quickPairsPerBatch},
    };
}

struct ResultKeys {
    QString count;
    QString unit;
    QString rate;
};

QJsonObject resultsJson(const BenchmarkMeasurements& measurements, const ResultKeys& keys) {
    const auto& [countKey, unit, rateKey] = keys;
    QJsonObject result{
        {countKey, measurements.operations},
        {QStringLiteral("elapsed_ns"), measurements.elapsedNs},
        {QStringLiteral("sample_count"), measurements.batches.size()},
    };
    if (measurements.batches.isEmpty() || measurements.elapsedNs <= 0) {
        result.insert(rateKey, QJsonValue::Null);
        return result;
    }

    QList<double> perUnit;
    for (const auto& batch : measurements.batches) {
        perUnit.append(static_cast<double>(batch.elapsedNs) / static_cast<double>(batch.operations));
    }
    std::sort(perUnit.begin(), perUnit.end());
    const auto middle = perUnit.size() / 2;
    const auto median = (perUnit[(perUnit.size() - 1) / 2] + perUnit[middle]) / 2.0;
    const auto p95 = (perUnit.size() * 95 + 99) / 100 - 1;
    result.insert(rateKey, 1.0e9 * static_cast<double>(measurements.operations) /
                               static_cast<double>(measurements.elapsedNs));
    result.insert(QStringLiteral("median_batch_mean_ns_per_") + unit, median);
    result.insert(QStringLiteral("p95_batch_mean_ns_per_") + unit, perUnit[p95]);
    result.insert(QStringLiteral("max_batch_mean_ns_per_") + unit, perUnit.back());
    return result;
}

QJsonArray samplesJson(const BenchmarkMeasurements& measurements, const QString& countKey) {
    QJsonArray samples;
    for (const auto& batch : measurements.batches) {
        samples.append(QJsonObject{
            {countKey, batch.operations},
            {QStringLiteral("elapsed_ns"), batch.elapsedNs},
        });
    }
    return samples;
}

QJsonObject budgetScenario(const BenchmarkMeasurements& measurements) {
    return {
        {QStringLiteral("workload"), workloadJson()},
        {QStringLiteral("result"),
         resultsJson(measurements, {QStringLiteral("reservation_release_pairs"), QStringLiteral("pair"),
                                    QStringLiteral("pairs_per_second")})},
        {QStringLiteral("samples"), samplesJson(measurements, QStringLiteral("pairs"))},
    };
}

QJsonObject spectralWorkload(const BenchmarkSpectralCase& spectral) {
    const auto isFft = spectral.operation == SpectralOperation::Fft;
    QJsonObject workload{
        {QStringLiteral("scenario"),
         isFft ? QStringLiteral("spectral.fft") : QStringLiteral("spectral.stft")},
        {QStringLiteral("scenario_version"), 1},
        {QStringLiteral("source"),
         isFft ? QStringLiteral("synthetic complex tone") : QStringLiteral("synthetic linear chirp")},
        {QStringLiteral("sample_rate_hz"), quickSampleRateHz},
        {QStringLiteral("amplitude"), quickSignalAmplitude},
        {QStringLiteral("initial_phase_rad"), 0},
        {QStringLiteral("source_samples"), isFft ? spectral.fftSize : quickStftSamples},
        {QStringLiteral("fft_size"), spectral.fftSize},
        {QStringLiteral("batches_planned"), quickSpectralBatches},
    };
    if (isFft) {
        workload.insert(QStringLiteral("tone_hz"), quickFftToneHz);
        workload.insert(QStringLiteral("warmup_ffts"), quickFftWarmup);
        workload.insert(QStringLiteral("ffts_per_batch"), quickFftsPerBatch);
        workload.insert(QStringLiteral("measurement"),
                        QStringLiteral("FFTW execute only; prepared input and plan reused"));
    } else {
        workload.insert(QStringLiteral("start_hz"), quickStftStartHz);
        workload.insert(QStringLiteral("end_hz"), quickStftEndHz);
        workload.insert(QStringLiteral("hop_samples"), quickStftHop);
        workload.insert(QStringLiteral("window"), QStringLiteral("periodic Hann"));
        workload.insert(QStringLiteral("quantity"), QStringLiteral("tone power"));
        workload.insert(QStringLiteral("warmup_blocks"), quickStftWarmup);
        workload.insert(QStringLiteral("frames_per_block"), quickStftFramesPerBlock);
        workload.insert(
            QStringLiteral("measurement"),
            QStringLiteral("STFT block: synthetic IQ read and generation, window, FFT, tone power"));
    }
    return workload;
}

QJsonObject spectralScenario(const BenchmarkSpectralCase& spectral) {
    const auto isFft = spectral.operation == SpectralOperation::Fft;
    const auto unit = isFft ? QStringLiteral("fft") : QStringLiteral("frame");
    const auto countKey = unit + u's';
    auto result =
        resultsJson(spectral.measurements, {countKey, unit, countKey + QStringLiteral("_per_second")});
    if (!isFft && !spectral.measurements.batches.isEmpty()) {
        result.insert(QStringLiteral("mean_block_ns"),
                      static_cast<double>(spectral.measurements.elapsedNs) /
                          static_cast<double>(spectral.measurements.batches.size()));
    }
    return {
        {QStringLiteral("workload"), spectralWorkload(spectral)},
        {QStringLiteral("result"), result},
        {QStringLiteral("samples"), samplesJson(spectral.measurements, countKey)},
    };
}

QJsonObject contentionScenario(const BenchmarkContentionCase& contention) {
    const QJsonObject workload{
        {QStringLiteral("scenario"), QStringLiteral("resource-budget.contention")},
        {QStringLiteral("scenario_version"), 1},
        {QStringLiteral("mode"), QStringLiteral("shared accounting budget; no payload allocation")},
        {QStringLiteral("worker_count"), contention.workers},
        {QStringLiteral("budget_limit_bytes"), quickContentionLimitBytes},
        {QStringLiteral("reservation_bytes"), quickReservationBytes},
        {QStringLiteral("warmup_attempts_planned"), quickContentionWarmupAttempts},
        {QStringLiteral("batches_planned"), quickContentionBatchCount},
        {QStringLiteral("attempts_per_batch_planned"), quickContentionAttemptsPerBatch},
    };
    auto result = resultsJson(contention.measurements, {QStringLiteral("attempts"), QStringLiteral("attempt"),
                                                        QStringLiteral("attempts_per_second")});
    result.insert(QStringLiteral("granted"), contention.granted);
    result.insert(QStringLiteral("deferred"), contention.deferred);
    result.insert(QStringLiteral("rejected"), contention.rejected);
    return {
        {QStringLiteral("workload"), workload},
        {QStringLiteral("result"), result},
        {QStringLiteral("samples"), samplesJson(contention.measurements, QStringLiteral("attempts"))},
    };
}

QJsonObject coreScenario(const BenchmarkCoreCase& core) {
    QJsonObject workload{
        {QStringLiteral("scenario"), coreOperationName(core.operation)},
        {QStringLiteral("scenario_version"), 1},
    };
    QString unit;
    switch (core.operation) {
    case CoreOperation::CacheAcquire:
    case CoreOperation::CachePublish:
    case CoreOperation::CacheEvict:
        unit = QStringLiteral("operation");
        workload.insert(QStringLiteral("entries"), quickCacheEntries);
        workload.insert(QStringLiteral("payload_bytes"), quickCachePayloadBytes);
        workload.insert(QStringLiteral("estimated_charge_bytes"), quickCachePayloadBytes + 128);
        workload.insert(QStringLiteral("batches_planned"), quickCacheBatches);
        workload.insert(QStringLiteral("measurement"),
                        QStringLiteral("Production TypedCache on one worker; setup excluded"));
        break;
    case CoreOperation::IqSequential:
    case CoreOperation::IqRandom:
        unit = QStringLiteral("byte");
        workload.insert(QStringLiteral("filesystem"), optionalValue(core.filesystem));
        workload.insert(QStringLiteral("sample_rate_hz"), quickSampleRateHz);
        workload.insert(QStringLiteral("tone_hz"), quickIqToneHz);
        workload.insert(QStringLiteral("amplitude"), quickSignalAmplitude);
        workload.insert(QStringLiteral("blocks"), quickIqBlocks);
        workload.insert(QStringLiteral("samples_per_block"), quickIqBlockSamples);
        workload.insert(QStringLiteral("passes_planned"), quickIqPasses);
        workload.insert(
            QStringLiteral("measurement"),
            QStringLiteral("Real temporary CF32_LE file, mmap and sample decode; warmed OS page cache"));
        if (core.operation == CoreOperation::IqRandom) {
            workload.insert(QStringLiteral("block_order"),
                            QStringLiteral("(i * 73 + 19) modulo block count"));
        }
        break;
    case CoreOperation::GuiRoundTrip:
        unit = QStringLiteral("round_trip");
        workload.insert(QStringLiteral("round_trips_planned"), quickGuiRoundTrips);
        workload.insert(QStringLiteral("measurement"),
                        QStringLiteral("Queued worker-to-GUI event and worker notification; no rendering"));
        break;
    case CoreOperation::ScheduledStftTiles:
        unit = QStringLiteral("tile");
        workload.insert(QStringLiteral("workers"), quickScheduledWorkers);
        workload.insert(QStringLiteral("fft_size"), quickScheduledFftSize);
        workload.insert(QStringLiteral("hop_samples"), quickScheduledHop);
        workload.insert(QStringLiteral("frames_per_tile"), quickScheduledFramesPerTile);
        workload.insert(QStringLiteral("tiles_per_batch"), quickScheduledTiles);
        workload.insert(QStringLiteral("batches_planned"), quickScheduledBatches);
        workload.insert(QStringLiteral("resource_budget_bytes"), quickScheduledBudgetBytes);
        workload.insert(QStringLiteral("sample_rate_hz"), quickSampleRateHz);
        workload.insert(QStringLiteral("chirp_start_hz"), quickStftStartHz);
        workload.insert(QStringLiteral("chirp_end_hz"), quickStftEndHz);
        workload.insert(
            QStringLiteral("measurement"),
            QStringLiteral(
                "submission, resource admission, FFT pool, STFT computation and cache publication"));
        break;
    case CoreOperation::StftDeduplication:
        unit = QStringLiteral("request");
        workload.insert(QStringLiteral("consumers"), core.consumers);
        workload.insert(QStringLiteral("batches_planned"), quickDedupBatches);
        workload.insert(QStringLiteral("fft_size"), quickScheduledFftSize);
        workload.insert(QStringLiteral("hop_samples"), quickScheduledHop);
        workload.insert(QStringLiteral("frames_per_tile"), quickScheduledFramesPerTile);
        workload.insert(QStringLiteral("measurement"),
                        QStringLiteral("Independent requests for one real STFT computation; first read gated "
                                       "until all requests arrive"));
        break;
    case CoreOperation::StftPrefetch:
        unit = QStringLiteral("tile");
        workload.insert(QStringLiteral("depth_each_side"), quickPrefetchDepth);
        workload.insert(QStringLiteral("fft_size"), quickScheduledFftSize);
        workload.insert(QStringLiteral("hop_samples"), quickScheduledHop);
        workload.insert(QStringLiteral("frames_per_tile"), quickLodRowsPerTile);
        workload.insert(
            QStringLiteral("measurement"),
            QStringLiteral("Directional prefetch completion, sampled at 1 ms; one tile then used"));
        break;
    case CoreOperation::StftExactLod:
    case CoreOperation::StftSparseLod:
        unit = QStringLiteral("row");
        workload.insert(QStringLiteral("level"), quickLodLevel);
        workload.insert(QStringLiteral("rows_per_tile"), quickLodRowsPerTile);
        workload.insert(QStringLiteral("fft_size"), quickScheduledFftSize);
        workload.insert(QStringLiteral("hop_samples"), quickScheduledHop);
        workload.insert(QStringLiteral("reduction"), QStringLiteral("max_tone_power"));
        if (core.operation == CoreOperation::StftSparseLod) {
            workload.insert(QStringLiteral("preview_samples_per_row"), quickLodPreviewSamples);
        }
        break;
    }
    const auto countKey = unit + u's';
    auto result = resultsJson(core.measurements, {countKey, unit, countKey + QStringLiteral("_per_second")});
    if (core.operation == CoreOperation::StftDeduplication) {
        result.insert(QStringLiteral("physical_jobs"), core.physicalJobs);
        result.insert(QStringLiteral("joined_requests"), core.joined);
    }
    if (core.operation == CoreOperation::StftPrefetch) {
        result.insert(QStringLiteral("subsequently_used"), core.prefetchedUsed);
    }
    if (core.operation == CoreOperation::StftExactLod || core.operation == CoreOperation::StftSparseLod) {
        result.insert(QStringLiteral("observed_frames"), core.observedFrames);
        result.insert(QStringLiteral("available_frames"), core.availableFrames);
    }
    if (unit == QStringLiteral("byte") && core.measurements.operations > 0) {
        result.insert(QStringLiteral("sum_iq_power"), core.sampleSum);
    }
    return {
        {QStringLiteral("workload"), workload},
        {QStringLiteral("result"), result},
        {QStringLiteral("samples"), samplesJson(core.measurements, countKey)},
    };
}

QJsonObject makeReport(const BenchmarkRun& run, const BuildInfo& build) {
    const auto usesScenarioArray = run.selected.spectral || run.selected.contention || !run.core.isEmpty();
    QJsonObject report{
        {QStringLiteral("schema_version"), usesScenarioArray ? 2 : 1},
        {QStringLiteral("run_id"), run.id},
        {QStringLiteral("start_utc"), utc(run.started)},
        {QStringLiteral("end_utc"), utc(run.finished)},
        {QStringLiteral("status"), benchmarkOutcomeName(run.outcome)},
        {QStringLiteral("detail"), optionalValue(run.detail)},
        {QStringLiteral("profile"), QStringLiteral("Quick")},
        {QStringLiteral("build_info"), buildJson(build)},
        {QStringLiteral("system_info"), systemJson(run.system)},
        {QStringLiteral("files"), QJsonArray{QStringLiteral("report.html"), QStringLiteral("benchmark.log")}},
    };
    if (usesScenarioArray) {
        QJsonArray scenarios;
        if (run.selected.resourceBudget) {
            scenarios.append(budgetScenario(run.resourceBudget));
        }
        for (const auto& spectral : run.spectral) {
            scenarios.append(spectralScenario(spectral));
        }
        for (const auto& contention : run.contention) {
            scenarios.append(contentionScenario(contention));
        }
        for (const auto& core : run.core) {
            scenarios.append(coreScenario(core));
        }
        report.insert(QStringLiteral("scenarios"), scenarios);
    } else {
        const auto budget = budgetScenario(run.resourceBudget);
        for (auto item = budget.begin(); item != budget.end(); ++item) {
            report.insert(item.key(), item.value());
        }
    }
    return report;
}

QString htmlValue(const QJsonValue& value);

QString htmlTable(const QJsonObject& fields) {
    QString table = QStringLiteral("<table>");
    for (auto entry = fields.begin(); entry != fields.end(); ++entry) {
        table += QStringLiteral("<tr><th>%1</th><td>%2</td></tr>")
                     .arg(entry.key().toHtmlEscaped(), htmlValue(entry.value()));
    }
    return table + QStringLiteral("</table>");
}

QString htmlValue(const QJsonValue& value) {
    if (value.isObject()) {
        return htmlTable(value.toObject());
    }
    if (value.isArray()) {
        QString items = QStringLiteral("<ol>");
        for (const auto entry : value.toArray()) {
            items += QStringLiteral("<li>") + htmlValue(entry) + QStringLiteral("</li>");
        }
        return items + QStringLiteral("</ol>");
    }
    return value.isNull() ? QStringLiteral("N/A") : value.toVariant().toString().toHtmlEscaped();
}

ReportFiles reportContents(const BenchmarkRun& run, const BuildInfo& build) {
    const auto report = makeReport(run, build);
    const auto html =
        QStringLiteral("<!doctype html><meta charset=\"utf-8\"><title>IQScope Benchmark</title>"
                       "<style>body{font:16px sans-serif;max-width:76rem;margin:2rem auto;padding:0 1rem}"
                       "table{border-collapse:collapse}th,td{text-align:left;padding:.3rem .6rem;"
                       "border-bottom:1px solid #bbb;vertical-align:top}</style><h1>IQScope Benchmark</h1>") +
        htmlTable(report);
    auto log = QStringLiteral("%1 Quick started\n%2 %3\n")
                   .arg(utc(run.started), utc(run.finished), benchmarkOutcomeName(run.outcome));
    if (run.selected.resourceBudget) {
        log += QStringLiteral("ResourceBudget: %1 measured pairs\n")
                   .arg(QString::number(run.resourceBudget.operations));
    }
    for (const auto& spectral : run.spectral) {
        const auto fft = spectral.operation == SpectralOperation::Fft;
        log += QStringLiteral("%1 %2: %3 completed %4\n")
                   .arg(fft ? QStringLiteral("FFT") : QStringLiteral("STFT"),
                        QString::number(spectral.fftSize), QString::number(spectral.measurements.operations),
                        fft ? QStringLiteral("transforms") : QStringLiteral("frames"));
    }
    for (const auto& contention : run.contention) {
        log += QStringLiteral("ResourceBudget contention, %1 workers: %2 granted, %3 deferred, %4 rejected\n")
                   .arg(QString::number(contention.workers), QString::number(contention.granted),
                        QString::number(contention.deferred), QString::number(contention.rejected));
    }
    for (const auto& core : run.core) {
        log += QStringLiteral("%1: %2 completed units\n")
                   .arg(coreOperationName(core.operation), QString::number(core.measurements.operations));
    }
    if (!run.detail.isEmpty()) {
        log += run.detail + u'\n';
    }
    return {{{"report.json", QJsonDocument(report).toJson()},
             {"report.html", html.toUtf8()},
             {"benchmark.log", log.toUtf8()}}};
}

QString writeFile(const QString& path, const QByteArray& contents) {
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(contents) != contents.size() || !file.commit()) {
        return QStringLiteral("%1 — %2").arg(path, file.errorString());
    }
    return {};
}

quint32 crc32(const QByteArray& contents) {
    quint32 crc = 0xffffffffU;
    for (const auto byte : contents) {
        crc ^= static_cast<unsigned char>(byte);
        for (int bit = 0; bit < 8; ++bit) {
            const auto polynomial = (crc & 1U) != 0 ? 0xedb88320U : 0U;
            crc = (crc >> 1U) ^ polynomial;
        }
    }
    return ~crc;
}

// A stored ZIP with fixed ASCII entry names and small in-memory report files.
QByteArray makeArchive(const ReportFiles& files) {
    QByteArray archive;
    QByteArray directory;
    QDataStream out(&archive, QIODevice::WriteOnly);
    QDataStream central(&directory, QIODevice::WriteOnly);
    out.setByteOrder(QDataStream::LittleEndian);
    central.setByteOrder(QDataStream::LittleEndian);
    constexpr quint16 zero = 0;
    constexpr quint16 zipVersion = 20;
    constexpr quint16 dosDate = 0x21; // Jan 1, 1980. Actual run times are in the report.
    for (const auto& file : files) {
        const auto offset = static_cast<quint32>(archive.size());
        const auto size = static_cast<quint32>(file.contents.size());
        const auto nameSize = static_cast<quint16>(file.name.size());
        const auto checksum = crc32(file.contents);
        out << quint32{0x04034b50} << zipVersion << zero << zero << zero << dosDate << checksum << size << size
            << nameSize << zero;
        out.writeRawData(file.name.constData(), nameSize);
        out.writeRawData(file.contents.constData(), static_cast<int>(size));

        central << quint32{0x02014b50} << zipVersion << zipVersion << zero << zero << zero << dosDate << checksum
                << size << size << nameSize << zero << zero << zero << zero << quint32{0} << offset;
        central.writeRawData(file.name.constData(), nameSize);
    }
    const auto directoryOffset = static_cast<quint32>(archive.size());
    const auto directorySize = static_cast<quint32>(directory.size());
    const auto count = static_cast<quint16>(files.size());
    out.writeRawData(directory.constData(), static_cast<int>(directorySize));
    out << quint32{0x06054b50} << zero << zero << count << count << directorySize << directoryOffset << zero;
    return archive;
}

} // namespace

BenchmarkReportFiles saveBenchmarkReport(const QString& root, const BenchmarkRun& run) {
    BenchmarkReportFiles result;
    if (!QDir::isAbsolutePath(root) || !QDir().mkpath(root)) {
        result.error = QStringLiteral("Cannot create the Benchmark report directory.");
        return result;
    }

    const auto& build = buildInfo();
    static const QRegularExpression hexSha(QStringLiteral("^[0-9a-f]{7,40}$"));
    auto sha = text(build.gitShortSha);
    if (!hexSha.match(sha).hasMatch()) {
        sha = QStringLiteral("unknown");
    }
    const auto directoryName =
        run.started.toString(QStringLiteral("yyyyMMdd'T'HHmmsszzz'Z'")) + u'-' + sha + u'-' + run.id;
    const QDir output(root);
    if (!output.mkdir(directoryName)) {
        result.error = QStringLiteral("Cannot create a unique directory in %1.").arg(root);
        return result;
    }
    result.directory = output.filePath(directoryName);
    const QDir reportDirectory(result.directory);
    const auto files = reportContents(run, build);
    for (const auto& file : files) {
        const auto error = writeFile(reportDirectory.filePath(QString::fromLatin1(file.name)), file.contents);
        if (!error.isEmpty()) {
            result.error = result.error.isEmpty() ? error : result.error + u'\n' + error;
        }
    }
    if (result.error.isEmpty()) {
        const auto archive = result.directory + QStringLiteral(".zip");
        result.error = writeFile(archive, makeArchive(files));
        if (result.error.isEmpty()) {
            result.archive = archive;
        }
    }
    return result;
}

} // namespace iqscope::app
