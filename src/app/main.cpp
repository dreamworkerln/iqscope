#include "iqscope/Version.hpp"

#include "BenchmarkDialog.hpp"
#include "BenchmarkRunner.hpp"
#include "FullSpanPrototype.hpp"
#include "LoggingSettings.hpp"
#include "PerformanceMonitorDock.hpp"
#include "PrototypeSignal.hpp"
#include "QtLogBridge.hpp"
#include "SpectrogramPrototype.hpp"
#include "SystemInfoDialog.hpp"
#include "WaveformPrototype.hpp"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QImage>
#include <QKeyEvent>
#include <QLabel>
#include <QMainWindow>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMetaObject>
#include <QMouseEvent>
#include <QPushButton>
#include <QSettings>
#include <QStatusBar>
#include <QString>
#include <QStringList>
#include <QTabWidget>
#include <QTimer>
#include <QVBoxLayout>
#include <cmath>
#include <cstdlib>

namespace {

// Keep the event loop alive until each current producer has stopped and its pool has drained.
class MainWindow final : public QMainWindow {
  public:
    MainWindow(iqscope::app::BenchmarkDiagnostics& diagnostics, iqscope::logging::Logger& logger)
        : spectrogram(new iqscope::app::SpectrogramPrototype(this)),
          fullSpan(new iqscope::app::FullSpanPrototype(this)),
          waveform(new iqscope::app::WaveformPrototype(this)),
          monitor(new iqscope::app::PerformanceMonitorDock(this, diagnostics, *spectrogram)),
          benchmark(new iqscope::app::BenchmarkDialog(this, diagnostics)), logger_(logger) {
        auto* workspace = new QWidget(this);
        auto* layout = new QVBoxLayout(workspace);
        auto* signalRow = new QHBoxLayout;
        auto* signal = new QComboBox(workspace);
        signal->setObjectName(QStringLiteral("prototypeSignal"));
        signal->addItems({QStringLiteral("Repeating chirp"), QStringLiteral("6 kHz tone")});
        auto* label = new QLabel(QStringLiteral("I/Q signal"), workspace);
        label->setBuddy(signal);
        signalRow->addWidget(label);
        signalRow->addWidget(signal);
        signalRow->addWidget(
            new QLabel(QStringLiteral("%1 kS/s").arg(iqscope::app::demoSampleRate / 1000.0), workspace));
        signalRow->addStretch();
        layout->addLayout(signalRow);
        auto* instruments = new QTabWidget(workspace);
        instruments->setObjectName(QStringLiteral("viewerPrototypes"));
        instruments->addTab(spectrogram, QStringLiteral("Spectrogram"));
        instruments->addTab(fullSpan, QStringLiteral("Full Span"));
        instruments->addTab(waveform, QStringLiteral("I/Q Waveform"));
        layout->addWidget(instruments, 1);
        setCentralWidget(workspace);
        const auto setSignal = [this](int index) {
            auto source = iqscope::app::makePrototypeSignal(index == 1);
            spectrogram->setSource(source);
            fullSpan->setSource(source);
            waveform->setSource(std::move(source));
        };
        connect(signal, &QComboBox::currentIndexChanged, this, setSignal);
        setSignal(signal->currentIndex());
        shutdownPoll_.setInterval(50);
        connect(&shutdownPoll_, &QTimer::timeout, this, [this] { close(); });
    }

    iqscope::app::SpectrogramPrototype* const spectrogram;
    iqscope::app::FullSpanPrototype* const fullSpan;
    iqscope::app::WaveformPrototype* const waveform;
    iqscope::app::PerformanceMonitorDock* const monitor;
    iqscope::app::BenchmarkDialog* const benchmark;

  protected:
    void closeEvent(QCloseEvent* event) override {
        using iqscope::logging::Category;
        using iqscope::logging::Level;
        if (!shutdownElapsed_.isValid()) {
            shutdownElapsed_.start();
            menuBar()->setEnabled(false);
            benchmark->beginShutdown();
            monitor->beginShutdown();
            spectrogram->beginShutdown();
            fullSpan->beginShutdown();
            waveform->beginShutdown();
        }
        const bool benchmarkStopped = benchmark->shutdownComplete();
        const bool monitorStopped = monitor->shutdownComplete();
        const auto elapsed = shutdownElapsed_.elapsed();
        const bool viewerStopped = spectrogram->shutdownComplete();
        const bool fullSpanStopped = fullSpan->shutdownComplete();
        const bool waveformStopped = waveform->shutdownComplete();
        if (benchmarkStopped && monitorStopped && viewerStopped && fullSpanStopped && waveformStopped) {
            shutdownPoll_.stop();
            logger_.log(Category::App, Level::Info,
                        "Background tasks stopped in " + std::to_string(elapsed) + " ms");
            event->accept();
            QTimer::singleShot(0, qApp, &QCoreApplication::quit);
            return;
        }

        event->ignore();
        if (!shutdownPoll_.isActive()) {
            shutdownPoll_.start();
        }
        QStringList pending;
        if (!viewerStopped) {
            pending << QStringLiteral("spectrogram");
        }
        if (!fullSpanStopped) {
            pending << QStringLiteral("Full Span");
        }
        if (!waveformStopped) {
            pending << QStringLiteral("I/Q Waveform");
        }
        if (!benchmarkStopped) {
            pending << QStringLiteral("Benchmark");
        }
        if (!monitorStopped) {
            pending << QStringLiteral("memory sampler");
        }
        const auto waiting = pending.join(QStringLiteral(", "));
        if (elapsed >= 1000) {
            statusBar()->showMessage(QStringLiteral("Closing IQScope · waiting for %1 (%2 s)")
                                         .arg(waiting, QString::number(elapsed / 1000)));
        }
        if (elapsed >= 30000 && !extendedWarning_) {
            extendedWarning_ = true;
            logger_.log(Category::App, Level::Warn, "Shutdown still waiting for " + waiting.toStdString());
        } else if (elapsed >= 5000 && !warned_) {
            warned_ = true;
            logger_.log(Category::App, Level::Warn, "Background shutdown is taking longer than 5 seconds");
        }
    }

  private:
    iqscope::logging::Logger& logger_;
    QTimer shutdownPoll_;
    QElapsedTimer shutdownElapsed_;
    bool warned_ = false;
    bool extendedWarning_ = false;
};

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

template <class IsReady> bool waitForSample(IsReady ready) {
    if (ready()) {
        return true;
    }
    QEventLoop loop;
    QTimer poll;
    QObject::connect(&poll, &QTimer::timeout, &loop, [&] {
        if (ready()) {
            loop.quit();
        }
    });
    poll.start(20);
    QTimer::singleShot(3000, &loop, &QEventLoop::quit);
    loop.exec();
    return ready();
}

bool checkSpectrogramNavigation(iqscope::app::SpectrogramPrototype& spectrogram) {
    auto* zoomIn = spectrogram.findChild<QPushButton*>(QStringLiteral("spectrogramZoomIn"));
    auto* plot = spectrogram.findChild<QWidget*>(QStringLiteral("spectrogramPlot"));
    if (!zoomIn || !plot) {
        return false;
    }
    const auto full = spectrogram.visibleFrames();
    zoomIn->click();
    const auto zoomed = spectrogram.visibleFrames();
    if (zoomed.count() >= full.count() ||
        !waitForSample([&] { return spectrogram.snapshot().firstExactNs.has_value(); })) {
        return false;
    }

    const QPoint start = plot->rect().center();
    const auto end = start - QPoint(90, 0);
    QMouseEvent press(QEvent::MouseButtonPress, start, plot->mapToGlobal(start), Qt::LeftButton,
                      Qt::LeftButton, Qt::NoModifier);
    QMouseEvent move(QEvent::MouseMove, end, plot->mapToGlobal(end), Qt::NoButton, Qt::LeftButton,
                     Qt::NoModifier);
    QMouseEvent release(QEvent::MouseButtonRelease, end, plot->mapToGlobal(end), Qt::LeftButton, Qt::NoButton,
                        Qt::NoModifier);
    QCoreApplication::sendEvent(plot, &press);
    QCoreApplication::sendEvent(plot, &move);
    QCoreApplication::sendEvent(plot, &release);
    return spectrogram.visibleFrames().first > zoomed.first &&
           waitForSample([&] { return spectrogram.snapshot().firstExactNs.has_value(); });
}

bool checkWaveformAntialiasing(iqscope::app::WaveformPrototype& waveform, QWidget& plot,
                               QPushButton& zoomIn) {
    auto* toggle = waveform.findChild<QCheckBox*>(QStringLiteral("waveformAntialiasing"));
    if (!toggle || toggle->isChecked()) {
        return false;
    }
    while (waveform.visibleRange().count() > 128) {
        zoomIn.click();
    }
    if (!waitForSample([&] { return waveform.viewReady(); })) {
        return false;
    }
    const auto visible = waveform.visibleRange();
    const auto original = plot.grab().toImage();
    toggle->click();
    const auto smoothed = plot.grab().toImage();
    toggle->click();
    return original != smoothed && original == plot.grab().toImage() && waveform.viewReady() &&
           waveform.visibleRange() == visible;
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
    return waitForSample([rss] {
        return rss->text() != QStringLiteral("Waiting for sample") &&
               rss->text() != QStringLiteral("Unavailable");
    });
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
    app.setQuitOnLastWindowClosed(false);
    app.setOrganizationName(QStringLiteral("IQScope"));
    app.setApplicationName(QStringLiteral("IQScope"));
    const auto version = iqscope::version();
    app.setApplicationVersion(QString::fromLatin1(version.data(), static_cast<qsizetype>(version.size())));

    iqscope::app::BenchmarkDiagnostics diagnostics;
    MainWindow window(diagnostics, logger);
    window.setWindowTitle(QStringLiteral("IQScope"));
    auto* monitor = window.monitor;
    window.addDockWidget(Qt::RightDockWidgetArea, monitor);
    monitor->hide();
    auto* view = window.menuBar()->addMenu(QStringLiteral("&View"));
    view->addAction(monitor->toggleViewAction());

    auto* help = window.menuBar()->addMenu(QStringLiteral("&Help"));
    auto* benchmark = window.benchmark;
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
    window.resize(960, 600);
    window.showMaximized();
    if (app.arguments().contains(QStringLiteral("--smoke-test"))) {
        if (!checkPerformanceMonitor(window, *monitor)) {
            logger.log(iqscope::logging::Category::App, iqscope::logging::Level::Error,
                       "Performance Monitor smoke test failed");
            return EXIT_FAILURE;
        }
        if (!waitForSample([&window] { return window.spectrogram->snapshot().firstExactNs.has_value(); })) {
            logger.log(iqscope::logging::Category::App, iqscope::logging::Level::Error,
                       "Spectrogram did not present an exact STFT tile");
            return EXIT_FAILURE;
        }
        if (!checkSpectrogramNavigation(*window.spectrogram)) {
            logger.log(iqscope::logging::Category::App, iqscope::logging::Level::Error,
                       "Spectrogram did not present data after zooming or panning");
            return EXIT_FAILURE;
        }
        auto* prototypes = window.findChild<QTabWidget*>(QStringLiteral("viewerPrototypes"));
        auto* signal = window.findChild<QComboBox*>(QStringLiteral("prototypeSignal"));
        if (!prototypes || !signal) {
            logger.log(iqscope::logging::Category::App, iqscope::logging::Level::Error,
                       "Viewer prototype tabs or shared IQ source selector are missing");
            return EXIT_FAILURE;
        }
        prototypes->setCurrentWidget(window.fullSpan);
        if (!waitForSample([&window] {
                const auto peak = window.fullSpan->peakFrequencyHz();
                return peak && std::abs(*peak) <= 16'000.0;
            })) {
            logger.log(iqscope::logging::Category::App, iqscope::logging::Level::Error,
                       "Full Span did not present the default chirp");
            return EXIT_FAILURE;
        }
        signal->setCurrentIndex(1);
        if (!waitForSample([&window] {
                const auto peak = window.fullSpan->peakFrequencyHz();
                return peak && std::abs(*peak - 6000.0) < 48.0;
            })) {
            logger.log(iqscope::logging::Category::App, iqscope::logging::Level::Error,
                       "Full Span did not present the 6 kHz tone after a source switch");
            return EXIT_FAILURE;
        }
        prototypes->setCurrentWidget(window.waveform);
        auto* zoomIn = window.waveform->findChild<QPushButton*>(QStringLiteral("waveformZoomIn"));
        if (!zoomIn || !waitForSample([&window] { return window.waveform->viewReady(); })) {
            logger.log(iqscope::logging::Category::App, iqscope::logging::Level::Error,
                       "I/Q Waveform did not present the shared signal");
            return EXIT_FAILURE;
        }
        const auto beforeZoom = window.waveform->visibleRange();
        zoomIn->click();
        if (window.waveform->visibleRange().count() >= beforeZoom.count() ||
            !waitForSample([&window] { return window.waveform->viewReady(); })) {
            logger.log(iqscope::logging::Category::App, iqscope::logging::Level::Error,
                       "I/Q Waveform did not update after zooming");
            return EXIT_FAILURE;
        }
        auto* waveformPlot = window.waveform->findChild<QWidget*>(QStringLiteral("waveformPlot"));
        if (!waveformPlot) {
            return EXIT_FAILURE;
        }
        const auto beforePan = window.waveform->visibleRange();
        QKeyEvent pan(QEvent::KeyPress, Qt::Key_Right, Qt::NoModifier);
        QCoreApplication::sendEvent(waveformPlot, &pan);
        if (window.waveform->visibleRange().first.value <= beforePan.first.value ||
            !waitForSample([&window] { return window.waveform->viewReady(); })) {
            logger.log(iqscope::logging::Category::App, iqscope::logging::Level::Error,
                       "I/Q Waveform did not update after panning");
            return EXIT_FAILURE;
        }
        if (!checkWaveformAntialiasing(*window.waveform, *waveformPlot, *zoomIn)) {
            logger.log(iqscope::logging::Category::App, iqscope::logging::Level::Error,
                       "I/Q Waveform antialiasing did not redraw the same samples");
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
        QTimer::singleShot(0, &window, [&window] { window.close(); });
    }
    logger.log(iqscope::logging::Category::App, iqscope::logging::Level::Info, "Viewer started");
    return app.exec();
}
