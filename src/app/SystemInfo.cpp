#include "SystemInfo.hpp"

#include <QFile>
#include <QSet>
#include <QSysInfo>
#include <limits>
#include <unistd.h>
#include <utility>

namespace iqscope::app {
namespace {

using Field = QPair<QByteArray, QByteArray>;

Field readField(const QByteArray& line) {
    const auto separator = line.indexOf(':');
    if (separator < 0) {
        return {};
    }
    return {line.left(separator).trimmed(), line.mid(separator + 1).trimmed()};
}

struct Processor {
    bool present = false;
    QByteArray package;
    QByteArray core;
};

struct CpuTopology {
    QSet<QPair<QByteArray, QByteArray>> cores;
    bool complete = true;

    void add(const Processor& processor) {
        if (!processor.present) {
            return;
        }
        if (processor.package.isEmpty() || processor.core.isEmpty() || processor.package.startsWith('-') ||
            processor.core.startsWith('-')) {
            complete = false;
            return;
        }
        cores.insert({processor.package, processor.core});
    }
};

struct CpuNames {
    QByteArray model;
    QByteArray hardware;
};

void readProcessorField(Processor& processor, CpuNames& names, const Field& field) {
    auto& [model, hardware] = names;
    const auto& [key, value] = field;
    if (key == "processor") {
        processor.present = true;
    } else if (key == "physical id") {
        processor.package = value;
    } else if (key == "core id") {
        processor.core = value;
    } else if (key == "model name" && model.isEmpty()) {
        model = value;
    } else if (key == "Hardware") {
        hardware = value;
    }
}

void readCpu(SystemInfo& info) {
    const auto logical = sysconf(_SC_NPROCESSORS_ONLN);
    if (logical > 0) {
        info.logicalCpus = static_cast<quint64>(logical);
    }

    QFile file(QStringLiteral("/proc/cpuinfo"));
    if (!file.open(QIODevice::ReadOnly)) {
        return;
    }
    Processor processor;
    CpuTopology topology;
    CpuNames names;
    for (auto line = file.readLine(); !line.isEmpty(); line = file.readLine()) {
        if (line.trimmed().isEmpty()) {
            topology.add(processor);
            processor = {};
        } else {
            readProcessorField(processor, names, readField(line));
        }
    }
    topology.add(processor);
    if (topology.complete && !topology.cores.isEmpty()) {
        info.physicalCores = static_cast<quint64>(topology.cores.size());
    }
    info.cpuModel = QString::fromUtf8(names.model.isEmpty() ? names.hardware : names.model);
}

std::optional<quint64> countCpuList(const QByteArray& list) {
    quint64 count = 0;
    for (const auto& range : list.split(',')) {
        const auto separator = range.indexOf('-');
        bool firstOk = false;
        bool lastOk = true;
        const auto start = separator < 0 ? range : range.left(separator);
        const auto first = start.toUInt(&firstOk);
        const auto last = separator < 0 ? first : range.mid(separator + 1).toUInt(&lastOk);
        if (!firstOk || !lastOk || last < first) {
            return std::nullopt;
        }
        count += static_cast<quint64>(last) - first + 1;
    }
    return count;
}

std::optional<quint64> readAllowedCpus() {
    QFile file(QStringLiteral("/proc/self/status"));
    if (!file.open(QIODevice::ReadOnly)) {
        return std::nullopt;
    }
    for (auto line = file.readLine(); !line.isEmpty(); line = file.readLine()) {
        if (line.startsWith("Cpus_allowed_list:")) {
            return countCpuList(readField(line).second);
        }
    }
    return std::nullopt;
}

std::optional<quint64> parseKiB(const QByteArray& value) {
    if (!value.endsWith(" kB")) {
        return std::nullopt;
    }
    bool ok = false;
    const auto amount = value.chopped(3).trimmed().toULongLong(&ok);
    if (!ok || amount > static_cast<quint64>(std::numeric_limits<qint64>::max()) / 1024) {
        return std::nullopt;
    }
    return amount;
}

void readMemory(SystemInfo& info) {
    QFile file(QStringLiteral("/proc/meminfo"));
    if (!file.open(QIODevice::ReadOnly)) {
        return;
    }
    for (auto line = file.readLine(); !line.isEmpty(); line = file.readLine()) {
        const auto [key, value] = readField(line);
        if (key == "MemTotal") {
            info.ramTotalKiB = parseKiB(value);
        } else if (key == "MemAvailable") {
            info.ramAvailableKiB = parseKiB(value);
        } else if (key == "SwapTotal") {
            info.swapTotalKiB = parseKiB(value);
        } else if (key == "SwapFree") {
            info.swapFreeKiB = parseKiB(value);
        }
    }
}

} // namespace

SystemInfo readSystemInfo(QString qtPlatform) {
    SystemInfo info;
    if (QSysInfo::productType() != QStringLiteral("unknown")) {
        info.distribution = QSysInfo::prettyProductName();
    }
    info.kernel = (QSysInfo::kernelType() + u' ' + QSysInfo::kernelVersion()).trimmed();
    info.qtVersion = QString::fromLatin1(qVersion());
    info.qtPlatform = std::move(qtPlatform);
    readCpu(info);
    info.availableCpus = readAllowedCpus();
    readMemory(info);
    return info;
}

} // namespace iqscope::app
