#include "iqscope/Version.hpp"

#include "BenchmarkDialog.hpp"
#include "BenchmarkRunner.hpp"
#include "LoggingSettings.hpp"
#include "PerformanceMonitorDock.hpp"
#include "QtLogBridge.hpp"
#include "SystemInfoDialog.hpp"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QEventLoop>
#include <QLabel>
#include <QMainWindow>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMetaObject>
#include <QSettings>
#include <QString>
#include <QStringList>
#include <QTabWidget>
#include <QTimer>
#include <cstdlib>

namespace {

QString toQString(std::string_view value) {
    return QString::fromUtf8(value.data(), static_cast<qsizetype>(value.size()));
}

std::string_view worktreeLabel(iqscope::GitWorktree worktree) {
    switch (worktree) {
    case iqscope::GitWorktree::Clean:
        return "clean";
    case iqscope::GitWorktree::Dirty:
        return "dirty";
    case iqscope::GitWorktree::Unknown:
        return "unknown";
    }
    return "unknown";
}

QString buildDetails(const iqscope::BuildInfo& build) {
    return QStringList{
        QStringLiteral("Version: ") + toQString(build.version),
        QStringLiteral("Git SHA: ") + toQString(build.gitSha),
        QStringLiteral("Short SHA: ") + toQString(build.gitShortSha),
        QStringLiteral("Branch: ") + toQString(build.gitBranch),
        QStringLiteral("Worktree: ") + toQString(worktreeLabel(build.gitWorktree)),
        QStringLiteral("Built (UTC): ") + toQString(build.buildTimestampUtc),
        QStringLiteral("Configuration: ") + toQString(build.configuration),
        QStringLiteral("Architecture: ") + toQString(build.targetArchitecture),
        QStringLiteral("Compiler: ") + toQString(build.compiler) + u' ' + toQString(build.compilerVersion),
        QStringLiteral("C++ standard: ") + toQString(build.cppStandard),
        QStringLiteral("Qt (compile time): ") + toQString(build.qtVersion),
        QStringLiteral("FFTW: ") + toQString(build.fftwVersion),
        QStringLiteral("Sanitizer: ") + toQString(build.sanitizer),
        QStringLiteral("GUI enabled: ") + toQString(build.guiEnabled ? "yes" : "no"),
        QStringLiteral("Tests enabled: ") + toQString(build.testsEnabled ? "yes" : "no"),
    }
        .join(u'\n');
}

void showAbout(QMainWindow& window) {
    auto* dialog = new QMessageBox(QMessageBox::Information, QStringLiteral("About IQScope"), {},
                                   QMessageBox::Ok, &window);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowModality(Qt::WindowModal);
    dialog->setTextFormat(Qt::PlainText);
    dialog->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
    dialog->setText(buildDetails(iqscope::buildInfo()));
    dialog->show();
}

bool waitForMemorySample(const QLabel& rss) {
    QEventLoop loop;
    QTimer poll;
    const auto waiting = QStringLiteral("Waiting for sample");
    QObject::connect(&poll, &QTimer::timeout, &loop, [&] {
        if (rss.text() != waiting) {
            loop.quit();
        }
    });
    poll.start(20);
    QTimer::singleShot(3000, &loop, &QEventLoop::quit);
    loop.exec();
    return rss.text() != waiting && rss.text() != QStringLiteral("Unavailable");
}

bool checkFloatingMonitor(QMainWindow& window, iqscope::app::PerformanceMonitorDock& monitor,
                          QCheckBox& pin) {
    monitor.setFloating(true);
    if (!monitor.isFloating() || !pin.isEnabled()) {
        return false;
    }
    const auto hasTopFlag = [&] { return monitor.windowFlags().testFlag(Qt::WindowStaysOnTopHint); };
    for (const bool expected : {true, false, true}) {
        pin.click();
        if (!monitor.isVisible() || hasTopFlag() != expected) {
            return false;
        }
    }
    monitor.setFloating(false);
    return !monitor.isFloating() && window.dockWidgetArea(&monitor) == Qt::RightDockWidgetArea &&
           !pin.isEnabled() && !pin.isChecked() && !hasTopFlag();
}

bool checkMonitorMenu(iqscope::app::PerformanceMonitorDock& monitor) {
    auto* action = monitor.toggleViewAction();
    monitor.close();
    if (monitor.isVisible() || action->isChecked()) {
        return false;
    }
    action->trigger();
    if (!monitor.isVisible()) {
        return false;
    }
    action->trigger();
    return !monitor.isVisible();
}

bool checkMonitorTabsAndMemory(const iqscope::app::PerformanceMonitorDock& monitor) {
    auto* tabs = monitor.findChild<QTabWidget*>(QStringLiteral("performanceMonitorTabs"));
    auto* rss = monitor.findChild<QLabel*>(QStringLiteral("processResidentMemory"));
    if (!tabs || !rss || tabs->count() < 3) {
        return false;
    }
    tabs->setCurrentIndex(1);
    if (!tabs->widget(1)->isVisible()) {
        return false;
    }
    tabs->setCurrentIndex(0);
    return waitForMemorySample(*rss);
}

bool checkPerformanceMonitor(QMainWindow& window, iqscope::app::PerformanceMonitorDock& monitor) {
    auto* action = monitor.toggleViewAction();
    auto* pin = monitor.findChild<QCheckBox*>(QStringLiteral("performanceMonitorAlwaysOnTop"));
    if (!window.isMaximized() || window.dockWidgetArea(&monitor) != Qt::RightDockWidgetArea ||
        monitor.isVisible() || action->isChecked() || !pin) {
        return false;
    }
    action->trigger();
    return monitor.isVisible() && !pin->isEnabled() && checkMonitorTabsAndMemory(monitor) &&
           checkFloatingMonitor(window, monitor, *pin) && checkMonitorMenu(monitor);
}

} // namespace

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

    iqscope::app::BenchmarkDiagnostics diagnostics;
    QMainWindow window;
    window.setWindowTitle(QStringLiteral("IQScope"));
    auto* monitor = new iqscope::app::PerformanceMonitorDock(&window, diagnostics);
    window.addDockWidget(Qt::RightDockWidgetArea, monitor);
    monitor->hide();
    auto* view = window.menuBar()->addMenu(QStringLiteral("&View"));
    view->addAction(monitor->toggleViewAction());

    auto* help = window.menuBar()->addMenu(QStringLiteral("&Help"));
    auto* benchmark = new iqscope::app::BenchmarkDialog(&window, diagnostics);
    auto* showBenchmark = help->addAction(QStringLiteral("&Benchmark…"));
    QObject::connect(showBenchmark, &QAction::triggered, benchmark, [benchmark] {
        benchmark->show();
        benchmark->raise();
        benchmark->activateWindow();
    });
    auto* systemInfo = new iqscope::app::SystemInfoDialog(&window);
    auto* showSystemInfo = help->addAction(QStringLiteral("System &Information…"));
    QObject::connect(showSystemInfo, &QAction::triggered, systemInfo, [systemInfo] {
        systemInfo->show();
        systemInfo->raise();
        systemInfo->activateWindow();
    });
    auto* about = help->addAction(QStringLiteral("&About IQScope"));
    QObject::connect(about, &QAction::triggered, &window, [&window] { showAbout(window); });
    auto* label = new QLabel(QStringLiteral("IQScope — Viewer development skeleton"), &window);
    label->setAlignment(Qt::AlignCenter);
    window.setCentralWidget(label);
    window.resize(960, 600);
    window.showMaximized();
    if (app.arguments().contains(QStringLiteral("--smoke-test"))) {
        if (!checkPerformanceMonitor(window, *monitor)) {
            logger.log(iqscope::logging::Category::App, iqscope::logging::Level::Error,
                       "Performance Monitor smoke test failed");
            return EXIT_FAILURE;
        }
        about->trigger();
        auto* dialog = window.findChild<QMessageBox*>();
        const auto shaLine = QStringLiteral("Git SHA: ") + toQString(iqscope::buildInfo().gitSha);
        if (dialog == nullptr || !dialog->isVisible() || !dialog->text().contains(shaLine)) {
            logger.log(iqscope::logging::Category::App, iqscope::logging::Level::Error,
                       "Failed to display BuildInfo in Help > About");
            return EXIT_FAILURE;
        }
        dialog->close();
        if (!QMetaObject::invokeMethod(&app, "quit", Qt::QueuedConnection)) {
            logger.log(iqscope::logging::Category::App, iqscope::logging::Level::Error,
                       "Failed to queue application quit for smoke test");
            return EXIT_FAILURE;
        }
    }
    logger.log(iqscope::logging::Category::App, iqscope::logging::Level::Info, "Viewer started");
    return app.exec();
}
