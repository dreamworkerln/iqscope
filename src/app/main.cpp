#include "iqscope/Version.hpp"
#include "iqscope/io/GqrxFilename.hpp"
#include "iqscope/io/PacedIqSource.hpp"
#include "iqscope/io/RawIqFile.hpp"

#include "AnritsuMetadata.hpp"
#include "BenchmarkDialog.hpp"
#include "BenchmarkRunner.hpp"
#include "FullSpanPrototype.hpp"
#include "LoggingSettings.hpp"
#include "PerformanceMonitorDock.hpp"
#include "PrototypeSignal.hpp"
#include "QtLogBridge.hpp"
#include "SpectrogramPrototype.hpp"
#include "SystemInfoDialog.hpp"
#include "Technodrama.hpp"
#include "ViewerCompute.hpp"
#include "ViewerControlHints.hpp"
#include "WaveformPrototype.hpp"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QElapsedTimer>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QEventLoop>
#include <QKeyEvent>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QMainWindow>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMetaObject>
#include <QMouseEvent>
#include <QPushButton>
#include <QSettings>
#include <QSignalBlocker>
#include <QShortcut>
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
    const std::shared_ptr<iqscope::app::ViewerCompute> compute_ =
        std::make_shared<iqscope::app::ViewerCompute>();

  public:
    MainWindow(iqscope::app::BenchmarkDiagnostics& diagnostics, iqscope::logging::Logger& logger)
        : spectrogram(new iqscope::app::SpectrogramPrototype(this, compute_)),
          fullSpan(new iqscope::app::FullSpanPrototype(this)),
          waveform(new iqscope::app::WaveformPrototype(this, compute_)),
          monitor(new iqscope::app::PerformanceMonitorDock(this, diagnostics, *spectrogram)),
          benchmark(new iqscope::app::BenchmarkDialog(this, diagnostics)), logger_(logger) {
        auto* workspace = new QWidget(this);
        auto* layout = new QVBoxLayout(workspace);
        auto* signalRow = new QHBoxLayout;
        signal_ = new QComboBox(workspace);
        signal_->setObjectName(QStringLiteral("prototypeSignal"));
        signal_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        signal_->setMinimumContentsLength(14);
        signal_->addItems({QStringLiteral("Repeating chirp"), QStringLiteral("6 kHz tone")});
        auto* label = new QLabel(QStringLiteral("I/Q signal"), workspace);
        label->setBuddy(signal_);
        signalRow->addWidget(label);
        signalRow->addWidget(signal_);
        sampleRateLabel_ = new QLabel(workspace);
        signalRow->addWidget(sampleRateLabel_);
        followLive_ = new QCheckBox(QStringLiteral("Follow live"), workspace);
        followLive_->setObjectName(QStringLiteral("viewerFollowLive"));
        followLive_->setToolTip(QStringLiteral("Keep the view at the front of the live stream."));
        followLive_->hide();
        signalRow->addWidget(followLive_);
        liveStatus_ = new QLabel(workspace);
        liveStatus_->setObjectName(QStringLiteral("viewerLiveStatus"));
        signalRow->addWidget(liveStatus_);
        signalRow->addStretch();
        layout->addLayout(signalRow);
        instruments_ = new QTabWidget(workspace);
        instruments_->setObjectName(QStringLiteral("viewerPrototypes"));
        instruments_->addTab(fullSpan, QStringLiteral("Full Span"));
        instruments_->addTab(spectrogram, QStringLiteral("Spectrogram"));
        instruments_->addTab(waveform, QStringLiteral("I/Q Waveform"));
        instruments_->setCurrentWidget(fullSpan);
        layout->addWidget(instruments_, 1);
        fullSpan->onBandChanged([this](auto band) { spectrogram->setFrequencyBand(band); });
        spectrogram->onFullBand([this] { fullSpan->clearBand(); });
        spectrogram->onTimeSelection([this] { followLive_->setChecked(false); },
                                     [this](auto range) { waveform->setTimeSelection(range); });
        setCentralWidget(workspace);
        new iqscope::app::ViewerControlHints(workspace);
        connect(signal_, &QComboBox::currentIndexChanged, this, [this](int index) {
            if (index < fileSourceIndex) {
                setViewerSource(iqscope::app::makePrototypeSignal(index == 1));
            } else if (fileSource_) {
                setViewerSource(fileSource_, fileRate_);
            }
        });
        livePoll_.setInterval(125);
        connect(&livePoll_, &QTimer::timeout, this, &MainWindow::refreshLive);
        connect(followLive_, &QCheckBox::toggled, this, [this](bool follow) {
            if (follow) {
                spectrogram->clearTimeSelection();
            }
            refreshLive();
        });
        setViewerSource(iqscope::app::makePrototypeSignal(false));
        shutdownPoll_.setInterval(50);
        connect(&shutdownPoll_, &QTimer::timeout, this, [this] { close(); });
    }

    iqscope::app::SpectrogramPrototype* const spectrogram;
    iqscope::app::FullSpanPrototype* const fullSpan;
    iqscope::app::WaveformPrototype* const waveform;
    iqscope::app::PerformanceMonitorDock* const monitor;
    iqscope::app::BenchmarkDialog* const benchmark;

    void openIq(bool replay = false) {
        const auto path = QFileDialog::getOpenFileName(
            this, replay ? QStringLiteral("Replay I/Q as stream") : QStringLiteral("Open I/Q recording"),
            QSettings().value(QStringLiteral("viewer/iqDirectory")).toString(),
            QStringLiteral("I/Q recordings (*.raw *.dgz *.DGZ);;GQRX raw I/Q (*.raw);;"
                           "Anritsu Digitize (*.dgz *.DGZ);;All files (*)"));
        if (path.isEmpty()) {
            return;
        }

        const QFileInfo file(path);
        if (file.suffix().compare(QStringLiteral("dgz"), Qt::CaseInsensitive) == 0) {
            openAnritsu(file, replay);
            return;
        }
        confirmRawIq(file, replay);
    }

    void confirmRawIq(const QFileInfo& file, bool replay) {
        const auto hints = iqscope::io::parseGqrxFilename(file.fileName().toStdString());
        QDialog dialog(this);
        dialog.setWindowTitle(QStringLiteral("Confirm I/Q format"));
        auto* form = new QFormLayout(&dialog);
        auto* name = new QLabel(file.fileName(), &dialog);
        name->setTextFormat(Qt::PlainText);
        form->addRow(QStringLiteral("File"), name);
        form->addRow(QStringLiteral("Format"), new QLabel(QStringLiteral("Raw interleaved I/Q, float32 little-endian")));
        auto* rate = new QLineEdit(&dialog);
        auto* center = new QLineEdit(&dialog);
        center->setPlaceholderText(QStringLiteral("Optional · relative frequency if blank"));
        if (hints) {
            rate->setText(QString::number(hints->sampleRateHz, 'g', 15));
            center->setText(QString::number(hints->centerFrequencyHz, 'g', 15));
        }
        form->addRow(QStringLiteral("Sample rate (Hz)"), rate);
        form->addRow(QStringLiteral("RF center (Hz)"), center);
        auto* buttons = new QDialogButtonBox(QDialogButtonBox::Open | QDialogButtonBox::Cancel, &dialog);
        form->addRow(buttons);
        connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
        connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);

        while (dialog.exec() == QDialog::Accepted) {
            bool rateValid = false;
            bool centerValid = false;
            const double sampleRate = rate->text().toDouble(&rateValid);
            const auto centerText = center->text().trimmed();
            const double centerHz = centerText.toDouble(&centerValid);
            if (!rateValid || !std::isfinite(sampleRate) || sampleRate <= 0 ||
                (!centerText.isEmpty() && (!centerValid || !std::isfinite(centerHz)))) {
                QMessageBox::warning(&dialog, QStringLiteral("Invalid I/Q parameters"),
                                     QStringLiteral("Enter a positive sample rate and an optional RF center in Hz."));
                continue;
            }
            const std::optional<double> rfCenter = centerText.isEmpty() ? std::nullopt : std::optional{centerHz};
            if (openFileRecording(file, replay, {sampleRate, rfCenter, iqscope::io::SampleFormat::Cf32Le})) {
                return;
            }
        }
    }

    void replayChirp() {
        using namespace std::chrono_literals;
        iqscope::io::IqSynthesisParameters settings{
            .sampleCount = 192'000 / 20, .sampleRateHz = iqscope::app::demoSampleRate, .amplitude = 0.8F,
            .waveform = iqscope::io::IqLinearChirp{-15'000, 15'000, -1}};
        auto synth = std::make_unique<iqscope::io::IqSynthesizer>(
            iqscope::io::SourceId{"viewer-stream-" + std::to_string(++fileSourceRevision_)}, settings);
        selectFileSource(std::make_shared<iqscope::io::PacedIqSource>(std::move(synth), 10ms, 20s),
                         QStringLiteral("Live chirp"), {}, settings.sampleRateHz);
    }

    void startTechnodrama(std::unique_ptr<iqscope::io::IIqDataSource> show) {
        using namespace std::chrono_literals;
        selectFileSource(std::make_shared<iqscope::io::PacedIqSource>(std::move(show), 10ms, 30s),
                         QStringLiteral("Technodrama"), {}, iqscope::app::demoSampleRate);
        showElapsed_.start();
        const auto showCue = [this] {
            const auto cue = iqscope::app::technodramaCueAt(std::chrono::milliseconds(showElapsed_.elapsed()));
            const auto title = QStringLiteral("IQScope — Technodrama · %1").arg(QString::fromLatin1(cue.title));
            if (windowTitle() == title) {
                return;
            }
            switch (cue.view) {
            case iqscope::app::TechnodramaView::Spectrogram:
                instruments_->setCurrentWidget(spectrogram);
                break;
            case iqscope::app::TechnodramaView::FullSpan:
                instruments_->setCurrentWidget(fullSpan);
                break;
            case iqscope::app::TechnodramaView::Waveform:
                instruments_->setCurrentWidget(waveform);
                break;
            }
            setWindowTitle(title);
            logger_.log(iqscope::logging::Category::App, iqscope::logging::Level::Info, title.toStdString());
        };
        showCue();
        showPoll_.setInterval(50);
        connect(&showPoll_, &QTimer::timeout, this, showCue);
        showPoll_.start();
        QTimer::singleShot(iqscope::app::technodramaDuration, Qt::PreciseTimer, this, [this] { close(); });
        auto* escape = new QShortcut(QKeySequence(Qt::Key_Escape), this);
        connect(escape, &QShortcut::activated, this, [this] { close(); });
    }

  protected:
    void closeEvent(QCloseEvent* event) override {
        using iqscope::logging::Category;
        using iqscope::logging::Level;
        if (!shutdownElapsed_.isValid()) {
            shutdownElapsed_.start();
            livePoll_.stop();
            showPoll_.stop();
            menuBar()->setEnabled(false);
            benchmark->beginShutdown();
            monitor->beginShutdown();
            spectrogram->beginShutdown();
            fullSpan->beginShutdown();
            waveform->beginShutdown();
            compute_->beginShutdown();
        }
        const bool benchmarkStopped = benchmark->shutdownComplete();
        const bool monitorStopped = monitor->shutdownComplete();
        const auto elapsed = shutdownElapsed_.elapsed();
        const bool viewerStopped = spectrogram->shutdownComplete() && compute_->shutdownComplete();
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
            pending << QStringLiteral("Viewer compute");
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
    void openAnritsu(const QFileInfo& file, bool replay) {
        auto xmlPath = file.absolutePath() + u'/' + file.completeBaseName() + QStringLiteral(".xml");
        while (!xmlPath.isEmpty()) {
            const auto result = iqscope::app::readAnritsuMetadata(xmlPath, file);
            if (const auto* metadata = std::get_if<iqscope::app::AnritsuMetadata>(&result)) {
                openFileRecording(file, replay,
                                  {metadata->sampleRateHz, metadata->centerFrequencyHz, iqscope::io::SampleFormat::Cf32Le},
                                  metadata->sampleCount);
                return;
            }
            QMessageBox message(QMessageBox::Warning, QStringLiteral("Anritsu metadata"),
                                QStringLiteral("Cannot use %1.\n%2")
                                    .arg(QFileInfo(xmlPath).fileName(), std::get<QString>(result)),
                                QMessageBox::Cancel, this);
            message.setTextFormat(Qt::PlainText);
            auto* choose = message.addButton(QStringLiteral("Choose XML…"), QMessageBox::AcceptRole);
            message.exec();
            if (message.clickedButton() != choose) {
                return;
            }
            xmlPath = QFileDialog::getOpenFileName(this, QStringLiteral("Choose Anritsu XML"),
                                                  file.absolutePath(), QStringLiteral("Anritsu metadata (*.xml *.XML)"));
        }
    }

    // Only the manual raw dialog can retry with a different sample rate.
    bool openFileRecording(const QFileInfo& file, bool replay, iqscope::io::RecordingMetadata metadata,
                           std::optional<std::uint64_t> expectedSamples = std::nullopt) {
        using namespace std::chrono_literals;
        const auto path = file.absoluteFilePath();
        try {
            auto recording = iqscope::io::openRawIqFile(
                QFile::encodeName(path).constData(), {"viewer-file-" + std::to_string(++fileSourceRevision_)}, metadata);
            const auto samples = recording.source->snapshot().available.count();
            if (expectedSamples && (samples != *expectedSamples || recording.trailingBytes != 0)) {
                QMessageBox::warning(this, QStringLiteral("Cannot open I/Q recording"),
                                     QStringLiteral("The .dgz size no longer matches CaptureSample."));
                return true;
            }
            if (samples == 0) {
                QMessageBox::warning(this, QStringLiteral("Empty I/Q recording"),
                                     QStringLiteral("The file contains no complete I/Q samples."));
                return true;
            }
            if (!std::isfinite(static_cast<double>(samples) / metadata.sampleRateHz)) {
                QMessageBox::warning(this, QStringLiteral("Invalid I/Q parameters"),
                                     QStringLiteral("The sample rate is too small for the length of this file."));
                return expectedSamples.has_value();
            }
            if (recording.trailingBytes != 0) {
                QMessageBox::warning(this, QStringLiteral("Incomplete I/Q sample"),
                                     QStringLiteral("%1 trailing bytes will be ignored.")
                                         .arg(static_cast<qulonglong>(recording.trailingBytes)));
            }
            QSettings().setValue(QStringLiteral("viewer/iqDirectory"), file.absolutePath());
            std::shared_ptr<const iqscope::io::IIqDataSource> source;
            if (replay) {
                source = std::make_shared<iqscope::io::PacedIqSource>(std::move(recording.source), 10ms, 20s);
            } else {
                source = std::move(recording.source);
            }
            selectFileSource(std::move(source), file.fileName(), path, replay ? metadata.sampleRateHz : 0.0);
        } catch (const std::exception& error) {
            QMessageBox::critical(this, QStringLiteral("Cannot open I/Q recording"),
                                  QString::fromLocal8Bit(error.what()));
        }
        return true;
    }

    void selectFileSource(std::shared_ptr<const iqscope::io::IIqDataSource> source, const QString& name,
                          const QString& path, double liveRate) {
        fileSource_ = std::move(source);
        fileRate_ = liveRate;
        const QSignalBlocker block(signal_);
        if (signal_->count() == fileSourceIndex) {
            signal_->addItem(name);
        } else {
            signal_->setItemText(fileSourceIndex, name);
        }
        signal_->setItemData(fileSourceIndex, path, Qt::ToolTipRole);
        signal_->setCurrentIndex(fileSourceIndex);
        setViewerSource(fileSource_, fileRate_);
    }

    void setViewerSource(std::shared_ptr<const iqscope::io::IIqDataSource> source, double liveRate = 0.0) {
        livePoll_.stop();
        liveSource_ = liveRate > 0 ? source : nullptr;
        const auto snapshot = source->snapshot();
        const auto rate = liveSource_ ? liveRate : snapshot.segments.front().metadata.sampleRateHz;
        sampleRateLabel_->setText(QStringLiteral("%1 kS/s").arg(rate / 1000, 0, 'g', 12));
        {
            const QSignalBlocker block(followLive_);
            followLive_->setChecked(liveSource_ != nullptr);
            followLive_->setVisible(liveSource_ != nullptr);
        }
        liveStatus_->clear();
        spectrogram->setSource(source, liveSource_ != nullptr);
        fullSpan->setSource(source, liveSource_ != nullptr);
        waveform->setSource(std::move(source), liveSource_ != nullptr);
        if (liveSource_) {
            livePoll_.start();
            refreshLive();
        }
    }

    void refreshLive() {
        if (!liveSource_) {
            return;
        }
        const auto snapshot = liveSource_->snapshot();
        const bool follow = followLive_->isChecked();
        spectrogram->refreshLive(snapshot, follow);
        fullSpan->refreshLive(snapshot, follow);
        waveform->refreshLive(snapshot, follow);
        liveStatus_->setText(snapshot.completed ? QStringLiteral("Replay complete")
                                               : follow ? QStringLiteral("Live") : QStringLiteral("View paused"));
        if (snapshot.completed) {
            livePoll_.stop();
        }
    }

    static constexpr int fileSourceIndex = 2;
    QTabWidget* instruments_{};
    QComboBox* signal_{};
    QLabel* sampleRateLabel_{};
    QLabel* liveStatus_{};
    QCheckBox* followLive_{};
    QTimer livePoll_;
    QTimer showPoll_;
    QElapsedTimer showElapsed_;
    std::shared_ptr<const iqscope::io::IIqDataSource> liveSource_;
    std::shared_ptr<const iqscope::io::IIqDataSource> fileSource_;
    double fileRate_{};
    std::uint64_t fileSourceRevision_{};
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
    auto* file = window.menuBar()->addMenu(QStringLiteral("&File"));
    auto* openIq = file->addAction(QStringLiteral("&Open I/Q…"));
    openIq->setShortcut(QKeySequence::Open);
    QObject::connect(openIq, &QAction::triggered, &window, [&window] { window.openIq(); });
    auto* replayIq = file->addAction(QStringLiteral("Replay I/Q as stream…"));
    QObject::connect(replayIq, &QAction::triggered, &window, [&window] { window.openIq(true); });
    auto* replayChirp = file->addAction(QStringLiteral("Stream synthetic chirp"));
    QObject::connect(replayChirp, &QAction::triggered, &window, &MainWindow::replayChirp);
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
    if (app.arguments().contains(QStringLiteral("--technodrama"))) {
        try {
            window.startTechnodrama(iqscope::app::makeTechnodramaSignal());
        } catch (const std::exception& error) {
            logger.log(iqscope::logging::Category::App, iqscope::logging::Level::Error, error.what());
            return EXIT_FAILURE;
        }
    }
    window.resize(960, 600);
    window.showMaximized();
    if (app.arguments().contains(QStringLiteral("--smoke-test"))) {
        if (!checkPerformanceMonitor(window, *monitor)) {
            logger.log(iqscope::logging::Category::App, iqscope::logging::Level::Error,
                       "Performance Monitor smoke test failed");
            return EXIT_FAILURE;
        }
        auto* prototypes = window.findChild<QTabWidget*>(QStringLiteral("viewerPrototypes"));
        auto* signal = window.findChild<QComboBox*>(QStringLiteral("prototypeSignal"));
        if (!prototypes || !signal || prototypes->widget(0) != window.fullSpan ||
            prototypes->currentWidget() != window.fullSpan) {
            logger.log(iqscope::logging::Category::App, iqscope::logging::Level::Error,
                       "Full Span must be the first and selected Viewer tab at startup");
            return EXIT_FAILURE;
        }
        prototypes->setCurrentWidget(window.spectrogram);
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
