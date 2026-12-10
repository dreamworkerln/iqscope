#include "LoggingSettings.hpp"
#include "QtLogBridge.hpp"

#include <QDebug>
#include <QSettings>
#include <QTemporaryDir>

#include <gtest/gtest.h>

#include <atomic>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <thread>

namespace iqscope::app {
namespace {

using logging::Category;
using logging::Level;

std::atomic<int> previousCalls{0};
void previousHandler(QtMsgType, const QMessageLogContext&, const QString&) { ++previousCalls; }

class PreviousHandlerGuard {
  public:
    PreviousHandlerGuard() : previous_(qInstallMessageHandler(previousHandler)) { previousCalls = 0; }
    ~PreviousHandlerGuard() { qInstallMessageHandler(previous_); }
    PreviousHandlerGuard(const PreviousHandlerGuard&) = delete;
    PreviousHandlerGuard& operator=(const PreviousHandlerGuard&) = delete;

  private:
    QtMessageHandler previous_;
};

TEST(QtLoggingTest, RoutesCriticalFromWorkerAndRestoresHandler) {
    QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    const std::filesystem::path path{directory.path().toStdString()};
    logging::LogConfig config;
    config.directory = path;
    logging::Logger logger(config);
    const PreviousHandlerGuard guard;
    {
        const QtLogBridge bridge(logger);
        EXPECT_THROW(static_cast<void>(QtLogBridge(logger)), std::logic_error);
        logger.setCategory(Category::Ui, Level::Error);
        qWarning("filtered warning");
        const std::jthread worker([] { qCritical("worker critical"); });
    }
    qWarning("previous handler");
    EXPECT_EQ(previousCalls.load(), 1);
    std::ifstream input(path / "iqscope.log");
    const std::string contents{std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
    EXPECT_NE(contents.find("worker critical"), std::string::npos);
    EXPECT_EQ(contents.find("filtered warning"), std::string::npos);
}

TEST(QtLoggingTest, SettingsApplyAndResetCategoryOverrides) {
    QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    QSettings settings(directory.filePath(QStringLiteral("settings.ini")), QSettings::IniFormat);
    settings.setValue(QStringLiteral("logging/directory"), directory.path());
    settings.setValue(QStringLiteral("logging/mirrorToStderr"), true);
    settings.setValue(QStringLiteral("logging/level"), QStringLiteral("warn"));
    settings.setValue(QStringLiteral("logging/categories/ui"), QStringLiteral("debug"));
    const auto config = readLogConfig(settings);
    EXPECT_EQ(config.directory, std::filesystem::path{directory.path().toStdString()});
    EXPECT_TRUE(config.mirrorToStderr);
    logging::Logger logger(config);
    applyLogLevels(settings, logger);
    EXPECT_TRUE(logger.enabled(Category::Ui, Level::Debug));
    EXPECT_FALSE(logger.enabled(Category::Io, Level::Info));
    settings.remove(QStringLiteral("logging/categories/ui"));
    applyLogLevels(settings, logger);
    EXPECT_FALSE(logger.enabled(Category::Ui, Level::Info));
    settings.setValue(QStringLiteral("logging/level"), QStringLiteral("invalid"));
    applyLogLevels(settings, logger);
    EXPECT_TRUE(logger.enabled(Category::Io, Level::Info));
}

} // namespace
} // namespace iqscope::app
