#include "LoggingSettings.hpp"

#include <QSettings>
#include <QString>

#include <array>
#include <utility>

namespace iqscope::app {
namespace {

using logging::Category;
using logging::Level;

std::optional<Level> parseLevel(const QString& value) {
    constexpr std::array levels{Level::Trace, Level::Debug, Level::Info, Level::Warn,
                                Level::Error, Level::Critical, Level::Off};
    const std::array names{QStringLiteral("trace"), QStringLiteral("debug"), QStringLiteral("info"),
                           QStringLiteral("warn"), QStringLiteral("error"), QStringLiteral("critical"),
                           QStringLiteral("off")};
    const auto normalized = value.trimmed().toLower();
    for (std::size_t i = 0; i < levels.size(); ++i) {
        if (normalized == names[i]) {
            return levels[i];
        }
    }
    return std::nullopt;
}

void warnInvalid(logging::Logger& logger, const QString& key) {
    const auto message = (QStringLiteral("Invalid logging setting: ") + key).toUtf8();
    logger.log(Category::Settings, Level::Warn,
               {message.constData(), static_cast<std::size_t>(message.size())});
}

} // namespace

logging::LogConfig readLogConfig(const QSettings& settings) {
    logging::LogConfig config;
    const auto path = settings.value(QStringLiteral("logging/directory")).toString();
    config.directory = std::filesystem::path{path.toStdString()};
    if (!config.directory.is_absolute()) {
        config.directory.clear();
    }
    config.mirrorToStderr = settings.value(QStringLiteral("logging/mirrorToStderr"), false).toBool();
    return config;
}

void applyLogLevels(const QSettings& settings, logging::Logger& logger) {
    constexpr auto globalKey = "logging/level";
    const auto global = parseLevel(settings.value(QString::fromLatin1(globalKey), "info").toString());
    if (!global) {
        warnInvalid(logger, QString::fromLatin1(globalKey));
    }
    logger.setGlobal(global.value_or(Level::Info));
    const std::array names{QStringLiteral("app"), QStringLiteral("io"), QStringLiteral("fft"),
                           QStringLiteral("dsp"), QStringLiteral("cache"), QStringLiteral("scheduler"),
                           QStringLiteral("lod"), QStringLiteral("render"), QStringLiteral("ui"),
                           QStringLiteral("settings"), QStringLiteral("measurement"), QStringLiteral("demod")};
    static_assert(names.size() == logging::categoryCount);
    for (std::size_t i = 0; i < names.size(); ++i) {
        const auto key = QStringLiteral("logging/categories/") + names[i];
        const auto value = settings.value(key, QStringLiteral("inherit")).toString();
        const auto level = parseLevel(value);
        if (!level && value != QStringLiteral("inherit")) {
            warnInvalid(logger, key);
        }
        logger.setCategory(static_cast<Category>(i), level);
    }
}

} // namespace iqscope::app
