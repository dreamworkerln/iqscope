#pragma once

#include <QtCore/qlogging.h>

namespace iqscope::logging {
class Logger;
}

namespace iqscope::app {

// Owns the process-wide Qt handler registration, not the Logger.
// Install/uninstall on the application thread; Logger outlives the bridge.
class QtLogBridge {
  public:
    explicit QtLogBridge(logging::Logger& logger);
    ~QtLogBridge();
    QtLogBridge(const QtLogBridge&) = delete;
    QtLogBridge& operator=(const QtLogBridge&) = delete;

  private:
    QtMessageHandler previous_{};
};

} // namespace iqscope::app
