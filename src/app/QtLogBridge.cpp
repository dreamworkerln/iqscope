#include "QtLogBridge.hpp"

#include "iqscope/logging/Logger.hpp"

#include <QByteArray>
#include <QString>

#include <cstdio>
#include <mutex>
#include <shared_mutex>
#include <stdexcept>

namespace iqscope::app {
namespace {

// Qt's C callback has no userdata. Only the adapter has process-wide state.
std::shared_mutex handlerMutex;
logging::Logger* activeLogger = nullptr;

logging::Level levelFor(QtMsgType type) noexcept {
    using logging::Level;
    switch (type) {
    case QtDebugMsg:
        return Level::Debug;
    case QtInfoMsg:
        return Level::Info;
    case QtWarningMsg:
        return Level::Warn;
    case QtCriticalMsg:
        return Level::Error;
    case QtFatalMsg:
        return Level::Critical;
    }
    return Level::Warn;
}

void fallback() noexcept { std::fputs("IQScope: Qt log bridge unavailable\n", stderr); }

void forwardMessage(QtMsgType type, const QMessageLogContext& context, const QString& message) noexcept {
    // Qt suppresses recursive messages from its handler; also avoid re-entering
    // the bridge if a backend invokes it indirectly.
    thread_local bool forwarding = false;
    if (forwarding) {
        fallback();
        return;
    }
    forwarding = true;
    try {
        const std::shared_lock lock(handlerMutex);
        const auto level = levelFor(type);
        if (activeLogger == nullptr) {
            fallback();
        } else if (activeLogger->enabled(logging::Category::Ui, level)) {
            QByteArray payload;
            if (context.category != nullptr) {
                payload.append(context.category).append(": ");
            }
            payload.append(message.toUtf8());
            activeLogger->log(logging::Category::Ui, level,
                              {payload.constData(), static_cast<std::size_t>(payload.size())});
        }
    } catch (...) {
        fallback();
    }
    forwarding = false;
}

} // namespace

QtLogBridge::QtLogBridge(logging::Logger& logger) {
    const std::unique_lock lock(handlerMutex);
    if (activeLogger != nullptr) {
        throw std::logic_error("Qt log bridge already installed");
    }
    activeLogger = &logger;
    previous_ = qInstallMessageHandler(forwardMessage);
}

QtLogBridge::~QtLogBridge() {
    const std::unique_lock lock(handlerMutex);
    qInstallMessageHandler(previous_);
    activeLogger = nullptr;
}

} // namespace iqscope::app
