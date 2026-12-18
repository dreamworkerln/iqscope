#pragma once

#include <QString>
#include <QtGlobal>
#include <optional>

namespace iqscope::app {

struct SystemInfo {
    QString distribution;
    QString kernel;
    QString qtVersion;
    QString qtPlatform;
    QString cpuModel;
    std::optional<quint64> physicalCores;
    std::optional<quint64> logicalCpus;
    std::optional<quint64> availableCpus;
    std::optional<quint64> ramTotalKiB;
    std::optional<quint64> ramAvailableKiB;
    std::optional<quint64> swapTotalKiB;
    std::optional<quint64> swapFreeKiB;
};

// Capture the active Qt platform on the GUI thread before collecting the snapshot.
[[nodiscard]] SystemInfo readSystemInfo(QString qtPlatform);

} // namespace iqscope::app
