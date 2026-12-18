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

QJsonObject resultsJson(const BenchmarkRun& run) {
    QJsonObject result{
        {QStringLiteral("reservation_release_pairs"), run.pairs},
        {QStringLiteral("elapsed_ns"), run.elapsedNs},
        {QStringLiteral("sample_count"), run.batches.size()},
    };
    if (run.batches.isEmpty() || run.elapsedNs <= 0) {
        result.insert(QStringLiteral("pairs_per_second"), QJsonValue::Null);
        return result;
    }

    QList<double> perPair;
    for (const auto& batch : run.batches) {
        perPair.append(static_cast<double>(batch.elapsedNs) / static_cast<double>(batch.pairs));
    }
    std::sort(perPair.begin(), perPair.end());
    const auto middle = perPair.size() / 2;
    const auto median = (perPair[(perPair.size() - 1) / 2] + perPair[middle]) / 2.0;
    const auto p95 = (perPair.size() * 95 + 99) / 100 - 1;
    result.insert(QStringLiteral("pairs_per_second"),
                  1.0e9 * static_cast<double>(run.pairs) / static_cast<double>(run.elapsedNs));
    result.insert(QStringLiteral("median_batch_mean_ns_per_pair"), median);
    result.insert(QStringLiteral("p95_batch_mean_ns_per_pair"), perPair[p95]);
    result.insert(QStringLiteral("max_batch_mean_ns_per_pair"), perPair.back());
    return result;
}

QJsonArray samplesJson(const BenchmarkRun& run) {
    QJsonArray samples;
    for (const auto& batch : run.batches) {
        samples.append(QJsonObject{
            {QStringLiteral("pairs"), batch.pairs},
            {QStringLiteral("elapsed_ns"), batch.elapsedNs},
        });
    }
    return samples;
}

QJsonObject makeReport(const BenchmarkRun& run, const BuildInfo& build) {
    return {
        {QStringLiteral("schema_version"), 1},
        {QStringLiteral("run_id"), run.id},
        {QStringLiteral("start_utc"), utc(run.started)},
        {QStringLiteral("end_utc"), utc(run.finished)},
        {QStringLiteral("status"), benchmarkOutcomeName(run.outcome)},
        {QStringLiteral("detail"), optionalValue(run.detail)},
        {QStringLiteral("profile"), QStringLiteral("Quick")},
        {QStringLiteral("build_info"), buildJson(build)},
        {QStringLiteral("system_info"), systemJson(run.system)},
        {QStringLiteral("workload"), workloadJson()},
        {QStringLiteral("result"), resultsJson(run)},
        {QStringLiteral("samples"), samplesJson(run)},
        {QStringLiteral("files"), QJsonArray{QStringLiteral("report.html"), QStringLiteral("benchmark.log")}},
    };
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
    auto log = QStringLiteral("%1 Quick ResourceBudget reserve/release started\n%2 %3, %4 measured pairs\n")
                   .arg(utc(run.started), utc(run.finished), benchmarkOutcomeName(run.outcome),
                        QString::number(run.pairs));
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
    constexpr quint16 version = 20;
    constexpr quint16 dosDate = 0x21; // Jan 1, 1980. Actual run times are in the report.
    for (const auto& file : files) {
        const auto offset = static_cast<quint32>(archive.size());
        const auto size = static_cast<quint32>(file.contents.size());
        const auto nameSize = static_cast<quint16>(file.name.size());
        const auto checksum = crc32(file.contents);
        out << quint32{0x04034b50} << version << zero << zero << zero << dosDate << checksum << size << size
            << nameSize << zero;
        out.writeRawData(file.name.constData(), nameSize);
        out.writeRawData(file.contents.constData(), static_cast<int>(size));

        central << quint32{0x02014b50} << version << version << zero << zero << zero << dosDate << checksum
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
