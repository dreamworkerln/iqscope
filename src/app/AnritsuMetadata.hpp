#pragma once

#include <QString>
#include <cstdint>
#include <variant>

class QFileInfo;

namespace iqscope::app {

struct AnritsuMetadata {
    double sampleRateHz;
    double centerFrequencyHz;
    std::uint64_t sampleCount;
};

[[nodiscard]] std::variant<AnritsuMetadata, QString> readAnritsuMetadata(const QString& xmlPath,
                                                                        const QFileInfo& recording);

} // namespace iqscope::app
