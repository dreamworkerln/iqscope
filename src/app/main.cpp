#include "iqscope/Version.hpp"

#include "LoggingSettings.hpp"
#include "QtLogBridge.hpp"

#include <QApplication>
#include <QLabel>
#include <QMainWindow>
#include <QMetaObject>
#include <QSettings>
#include <QString>
#include <cstdlib>

int main(int argc, char* argv[]) {
    QSettings settings(QSettings::UserScope, QStringLiteral("IQScope"), QStringLiteral("IQScope"));
    iqscope::logging::Logger logger(iqscope::app::readLogConfig(settings));
    iqscope::app::applyLogLevels(settings, logger);
    const iqscope::app::QtLogBridge bridge(logger);
    QApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("IQScope"));
    app.setApplicationName(QStringLiteral("IQScope"));
    const auto version = iqscope::version();
    app.setApplicationVersion(QString::fromLatin1(version.data(), static_cast<qsizetype>(version.size())));

    QMainWindow window;
    window.setWindowTitle(QStringLiteral("IQScope"));
    auto* label = new QLabel(QStringLiteral("IQScope — Viewer development skeleton"), &window);
    label->setAlignment(Qt::AlignCenter);
    window.setCentralWidget(label);
    window.resize(960, 600);
    window.show();
    if (app.arguments().contains(QStringLiteral("--smoke-test")) &&
        !QMetaObject::invokeMethod(&app, "quit", Qt::QueuedConnection)) {
        logger.log(iqscope::logging::Category::App, iqscope::logging::Level::Error,
                   "Failed to queue application quit for smoke test");
        return EXIT_FAILURE;
    }
    logger.log(iqscope::logging::Category::App, iqscope::logging::Level::Info, "Viewer started");
    return app.exec();
}
