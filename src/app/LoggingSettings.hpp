#pragma once

#include "iqscope/logging/Logger.hpp"

class QSettings;

namespace iqscope::app {

[[nodiscard]] logging::LogConfig readLogConfig(const QSettings& settings);
void applyLogLevels(const QSettings& settings, logging::Logger& logger);

} // namespace iqscope::app
