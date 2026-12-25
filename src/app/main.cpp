#include "ViewerHotkeys.hpp"
#include "ViewerX11Wheel.hpp"
#ifdef IQSCOPE_PROFILING
#include "ViewerWheelRecorder.hpp"
#endif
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
#include "ViewerPlotLayout.hpp"
#include "WaveformPrototype.hpp"

#include <QAbstractItemView>
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QDebug>
#include <QDialog>
#include <QDialogButtonBox>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QKeyEvent>
#include <QKeySequence>
#include <QLabel>
#include <QLine>
#include <QLineEdit>
#include <QMainWindow>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMetaObject>
#include <QMouseEvent>
#include <QToolTip>
#include <QMovie>
#include <QPushButton>
#include <QScrollBar>
#include <QSettings>
#include <QShortcut>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStatusBar>
#include <QString>
#include <QStringList>
#include <QTabWidget>
#include <QTimer>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <array>
#include <cmath>
#include <cstdlib>

namespace {

// Keep the event loop alive until each current producer has stopped and its pool has drained.
class SourceSelector final : public QComboBox {
  public:
    using QComboBox::QComboBox;

  protected:
    void keyPressEvent(QKeyEvent* event) override {
        const auto text = event->text();
        // Typing outside the popup must not replace the current recording.
        if (!view()->isVisible() && !text.isEmpty() && text.front().isLetterOrNumber()) {
            event->ignore();
            return;
        }
        QComboBox::keyPressEvent(event);
    }
};

class MainWindow final : public QMainWindow {
    const std::shared_ptr<iqscope::app::ViewerCompute> compute_ =
        std::make_shared<iqscope::app::ViewerCompute>();

  public:
    MainWindow(iqscope::app::BenchmarkDiagnostics& diagnostics, iqscope::logging::Logger& logger)
        : spectrogram(new iqscope::app::SpectrogramPrototype(this, compute_)),
          fullSpanPage(new QWidget(this)), fullSpan(new iqscope::app::FullSpanPrototype(fullSpanPage)),
          timeOverview(new iqscope::app::WaveformPrototype(this, compute_,
                                                           iqscope::app::WaveformPrototype::Display::Power)),
          waveform(new iqscope::app::WaveformPrototype(this, compute_)),
          monitor(new iqscope::app::PerformanceMonitorDock(this, diagnostics, *spectrogram)),
          benchmark(new iqscope::app::BenchmarkDialog(this, diagnostics)), logger_(logger) {
        auto* workspace = new QWidget(this);
        auto* layout = new QVBoxLayout(workspace);
        auto* signalRow = new QHBoxLayout;
        signal_ = new SourceSelector(workspace);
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
        using namespace iqscope::app;
        const auto headerName = QStringLiteral("viewerPlotHeader");
        const auto* overviewHeader = timeOverview->findChild<QWidget*>(headerName);
        const auto overviewRowHeight = overviewHeader->layout()->itemAt(0)->sizeHint().height();
        auto* fullSpanLayout = new QVBoxLayout(fullSpanPage);
        auto* fullSpanHeader = addViewerPlotHeader(*fullSpanLayout);
        auto* fullSpanTools = new QHBoxLayout;
        auto* fullSpanLegend = powerLegend(QStringLiteral("Peak hold"));
        fullSpanLegend->setMinimumHeight(overviewRowHeight);
        fullSpanTools->addWidget(fullSpanLegend);
        fullSpanTools->addStretch();
        fullSpanTools->addWidget(fullSpan->scanDetails());
        fullSpanHeader->addLayout(fullSpanTools);
        addViewerPlot(*fullSpanLayout, *fullSpan);
        const auto headerHeight = spectrogram->findChild<QWidget*>(headerName)->sizeHint().height();
        for (auto* page : {fullSpanPage, static_cast<QWidget*>(timeOverview),
                           static_cast<QWidget*>(spectrogram), static_cast<QWidget*>(waveform)}) {
            page->findChild<QWidget*>(headerName)->setFixedHeight(headerHeight);
        }
        instruments_->addTab(fullSpanPage, QStringLiteral("Full Span"));
        instruments_->addTab(timeOverview, QStringLiteral("Time Overview"));
        instruments_->addTab(spectrogram, QStringLiteral("Spectrogram"));
        auto* surfacePage = spectrogram->createSurfacePage();
        surfacePage->setObjectName(QStringLiteral("spectrogram3dPage"));
        instruments_->addTab(surfacePage, QStringLiteral("3D Spectrogram"));
        connect(instruments_, &QTabWidget::currentChanged, this, [this, surfacePage](int) {
            spectrogram->showSurface(instruments_->currentWidget() == surfacePage ? surfacePage : nullptr);
        });
        instruments_->addTab(waveform, QStringLiteral("I/Q Waveform"));
        instruments_->setCurrentWidget(fullSpanPage);
        layout->addWidget(instruments_, 1);
        fullSpan->onBandChanged([this](auto band) { spectrogram->setFrequencyBand(band); });
        spectrogram->onFullBand([this] { fullSpan->clearBand(); });
        const auto pauseFollow = [this] { followLive_->setChecked(false); };
        timeOverview->onTimeSelection(pauseFollow, [this](auto range) {
            overviewTimeRange_ = range;
            spectrogram->setTimeLimit(range);
            waveform->setTimeSelection(range);
        });
        spectrogram->onTimeSelection(pauseFollow, [this](auto range) {
            waveform->setTimeSelection(range ? range : overviewTimeRange_);
        });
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
                timeOverview->clearTimeSelection();
                spectrogram->clearTimeSelection();
            }
            refreshLive();
        });
        setViewerSource(iqscope::app::makePrototypeSignal(false));
        shutdownPoll_.setInterval(50);
        connect(&shutdownPoll_, &QTimer::timeout, this, [this] { close(); });
    }

    iqscope::app::SpectrogramPrototype* const spectrogram;
    QWidget* const fullSpanPage;
    iqscope::app::FullSpanPrototype* const fullSpan;
    iqscope::app::WaveformPrototype* const timeOverview;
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
        selectFileSource(std::make_shared<iqscope::io::PacedIqSource>(
                             std::move(synth), iqscope::io::PacedIqSource::Timing{10ms, 20s}),
                         {QStringLiteral("Live chirp"), {}}, settings.sampleRateHz);
    }

    void startTechnodrama(std::unique_ptr<iqscope::io::IIqDataSource> show) {
        using namespace std::chrono_literals;
        selectFileSource(std::make_shared<iqscope::io::PacedIqSource>(
                             std::move(show), iqscope::io::PacedIqSource::Timing{10ms, 30s}),
                         {QStringLiteral("Technodrama"), {}}, iqscope::app::demoSampleRate);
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
                instruments_->setCurrentWidget(fullSpanPage);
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
    void keyPressEvent(QKeyEvent* event) override {
        // Qt handles normal shortcuts first. Only handle an unmatched
        // physical combination that the focused widget has passed up.
        const int key = iqscope::app::shortcutKey(*event);
        if (key != event->key() && key >= Qt::Key_A && key <= Qt::Key_Z && !event->isAutoRepeat()) {
            const QKeySequence sequence(QKeyCombination(event->modifiers(), static_cast<Qt::Key>(key)));
            for (auto* action : actions()) {
                if (action->isEnabled() && action->isVisible() &&
                    action->shortcutContext() == Qt::WindowShortcut &&
                    action->shortcuts().contains(sequence)) {
                    event->accept();
                    action->trigger();
                    return;
                }
            }
        }
        QMainWindow::keyPressEvent(event);
    }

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
            timeOverview->beginShutdown();
            waveform->beginShutdown();
            compute_->beginShutdown();
        }
        const bool benchmarkStopped = benchmark->shutdownComplete();
        const bool monitorStopped = monitor->shutdownComplete();
        const auto elapsed = shutdownElapsed_.elapsed();
        const bool viewerStopped = spectrogram->shutdownComplete() && compute_->shutdownComplete();
        const bool fullSpanStopped = fullSpan->shutdownComplete();
        const bool waveformStopped = waveform->shutdownComplete();
        const bool timeOverviewStopped = timeOverview->shutdownComplete();
        if (benchmarkStopped && monitorStopped && viewerStopped && fullSpanStopped && waveformStopped &&
            timeOverviewStopped) {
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
                source = std::make_shared<iqscope::io::PacedIqSource>(
                    std::move(recording.source), iqscope::io::PacedIqSource::Timing{10ms, 20s});
            } else {
                source = std::move(recording.source);
            }
            selectFileSource(std::move(source), {file.fileName(), path},
                             replay ? metadata.sampleRateHz : 0.0);
        } catch (const std::exception& error) {
            QMessageBox::critical(this, QStringLiteral("Cannot open I/Q recording"),
                                  QString::fromLocal8Bit(error.what()));
        }
        return true;
    }

    struct FileSourceLabel {
        QString name;
        QString path;
    };

    void selectFileSource(std::shared_ptr<const iqscope::io::IIqDataSource> source,
                          const FileSourceLabel& label, double liveRate) {
        const auto& [name, path] = label;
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
        overviewTimeRange_.reset();
        spectrogram->setSource(source, liveSource_ != nullptr);
        fullSpan->setSource(source, liveSource_ != nullptr);
        timeOverview->setSource(source, liveSource_ != nullptr);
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
        timeOverview->refreshLive(snapshot, follow);
        waveform->refreshLive(snapshot, follow);
        liveStatus_->setText(snapshot.completed ? QStringLiteral("Replay complete")
                                               : follow ? QStringLiteral("Live") : QStringLiteral("View paused"));
        if (snapshot.completed) {
            livePoll_.stop();
        }
    }

    static constexpr int fileSourceIndex = 2;
    QTabWidget* instruments_{};
    std::optional<iqscope::io::SampleRange> overviewTimeRange_;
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
        QStringLiteral("Slopware: yes"),
    }
        .join(u'\n');
}

void showAbout(QMainWindow& window) {
    auto* dialog = new QDialog(&window);
    dialog->setObjectName(QStringLiteral("aboutDialog"));
    dialog->setWindowTitle(QStringLiteral("About IQScope"));
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowModality(Qt::WindowModal);

    auto* layout = new QVBoxLayout(dialog);
    auto* details = new QLabel(buildDetails(iqscope::buildInfo()), dialog);
    details->setObjectName(QStringLiteral("aboutBuildDetails"));
    details->setTextFormat(Qt::PlainText);
    details->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
    layout->addWidget(details);

    auto* animation = new QLabel(dialog);
    animation->setObjectName(QStringLiteral("aboutAnimation"));
    auto* movie = new QMovie(animation);
    movie->setFileName(QStringLiteral(":/iqscope/femme-soule-drunken-goddess-reflux-transparent.gif"));
    animation->setMovie(movie);
    layout->addWidget(animation, 0, Qt::AlignHCenter);

    auto* caption = new QLabel(QStringLiteral("Slopware Division 2027"), dialog);
    caption->setObjectName(QStringLiteral("aboutCaption"));
    caption->setAlignment(Qt::AlignCenter);
    layout->addWidget(caption);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok, dialog);
    QObject::connect(buttons, &QDialogButtonBox::accepted, dialog, &QDialog::accept);
    layout->addWidget(buttons);
    movie->start();
    dialog->show();
}

template <class IsReady> bool waitForSample(IsReady ready, int timeoutMs = 3000) {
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
    QTimer::singleShot(timeoutMs, &loop, &QEventLoop::quit);
    loop.exec();
    return ready();
}

void sendPlotWheel(QWidget& plot, Qt::KeyboardModifiers modifiers, QPoint angle) {
    const auto position = plot.rect().center();
    QWheelEvent wheel(position, plot.mapToGlobal(position), {}, angle, Qt::NoButton, modifiers,
                      Qt::NoScrollPhase, false);
    QCoreApplication::sendEvent(&plot, &wheel);
}

void sendPlotWheel(QWidget& plot, Qt::KeyboardModifiers modifiers, int delta = 120) {
    sendPlotWheel(plot, modifiers, QPoint(0, delta));
}

bool checkSpectrogramWheel(iqscope::app::SpectrogramPrototype& spectrogram, QWidget& plot) {
    const auto* frequency = spectrogram.findChild<QScrollBar*>(QStringLiteral("spectrogramFrequencyScroll"));
    if (!frequency) {
        return false;
    }

    const auto beforeTime = spectrogram.visibleFrames();
    const auto initialFrequencySpan = frequency->pageStep();
    sendPlotWheel(plot, Qt::NoModifier);
    // Qt delivers the input or control change before this viewport snapshot.
    // cppcheck-suppress knownConditionTrueFalse
    if (spectrogram.visibleFrames() != beforeTime || frequency->pageStep() != initialFrequencySpan) {
        return false;
    }
    sendPlotWheel(plot, Qt::ControlModifier);
    const auto timeZoomed = spectrogram.visibleFrames();
    // cppcheck-suppress knownConditionTrueFalse
    if (timeZoomed.count() >= beforeTime.count() || frequency->pageStep() != initialFrequencySpan) {
        return false;
    }

    sendPlotWheel(plot, Qt::AltModifier);
    const auto frequencyZoomed = frequency->pageStep();
    // cppcheck-suppress knownConditionTrueFalse
    if (frequencyZoomed >= initialFrequencySpan || spectrogram.visibleFrames() != timeZoomed) {
        return false;
    }

    sendPlotWheel(plot, Qt::AltModifier, QPoint(120, 0));
    const auto horizontalZoom = frequency->pageStep();
    // cppcheck-suppress knownConditionTrueFalse
    if (horizontalZoom >= frequencyZoomed || spectrogram.visibleFrames() != timeZoomed) {
        return false;
    }

    const auto frequencyStart = frequency->value();
    sendPlotWheel(plot, Qt::ShiftModifier);
    const auto panned = spectrogram.visibleFrames();
    // cppcheck-suppress knownConditionTrueFalse
    return panned.first < timeZoomed.first && panned.count() == timeZoomed.count() &&
           frequency->pageStep() == horizontalZoom && frequency->value() == frequencyStart;
}

bool checkTimePlotWheel(iqscope::app::WaveformPrototype& instrument, QWidget* plot, QScrollBar* scroll) {
    if (!plot || !scroll) {
        return false;
    }
    plot->repaint();
    const auto original = instrument.displayedRange();
    sendPlotWheel(*plot, Qt::ControlModifier, 6 * 120);
    if (instrument.visibleRange().count() >= original.count()) {
        return false;
    }

    // Warm one window on each side, then traverse both without polling for new tiles.
    for (const int delta : {-120, 120}) {
        scroll->setValue(scroll->maximum() / 2);
        if (!waitForSample([&] { return instrument.viewSettled(); })) {
            return false;
        }
        plot->repaint();
        for (int step = 0; step < 8; ++step) {
            const auto before = instrument.displayedRange();
            sendPlotWheel(*plot, Qt::ShiftModifier, delta);
            const auto target = instrument.visibleRange();
            if (target == before || (target.first.value > before.first.value) != (delta < 0) ||
                target.count() != before.count() || !instrument.viewReady()) {
                return false;
            }
            plot->repaint();
            if (instrument.displayedRange() != target) {
                return false;
            }
        }
    }
    return true;
}

void sendPlotDrag(QWidget& plot, QLine drag, Qt::MouseButton button = Qt::LeftButton) {
    const auto start = drag.p1();
    const auto end = drag.p2();
    QMouseEvent press(QEvent::MouseButtonPress, start, plot.mapToGlobal(start), button, button,
                      Qt::NoModifier);
    QMouseEvent move(QEvent::MouseMove, end, plot.mapToGlobal(end), Qt::NoButton, button, Qt::NoModifier);
    QMouseEvent release(QEvent::MouseButtonRelease, end, plot.mapToGlobal(end), button, Qt::NoButton,
                        Qt::NoModifier);
    QCoreApplication::sendEvent(&plot, &press);
    if (!drag.isNull()) {
        QCoreApplication::sendEvent(&plot, &move);
    }
    QCoreApplication::sendEvent(&plot, &release);
}

bool checkSurfaceHover(QWidget& plot) {
    const auto point = plot.rect().center();
    QMouseEvent move(QEvent::MouseMove, point, plot.mapToGlobal(point), Qt::NoButton, Qt::NoButton, Qt::NoModifier);
    QCoreApplication::sendEvent(&plot, &move);
    if (QToolTip::isVisible()) {
        qWarning("3D hover opened a floating 2D tooltip over the wheel target");
        return false;
    }
    return true;
}

bool checkLinkedTimeSelection(MainWindow& window, QTabWidget& tabs) {
    auto* overviewPlot = window.timeOverview->findChild<QWidget*>(QStringLiteral("timeOverviewPlot"));
    auto* spectrogramPlot = window.spectrogram->findChild<QWidget*>(QStringLiteral("spectrogramPlot"));
    const auto* hop = window.spectrogram->findChild<QSpinBox*>(QStringLiteral("spectrogramHop"));
    const auto* fft = window.spectrogram->findChild<QComboBox*>(QStringLiteral("spectrogramFftSize"));
    if (!overviewPlot || !spectrogramPlot || !hop || !fft) {
        qWarning("Linked selection: missing plots or STFT controls");
        return false;
    }
    overviewPlot->repaint();
    const auto overview = window.timeOverview->visibleRange();
    const auto center = overviewPlot->rect().center();
    const QPoint offset(overviewPlot->width() / 5, 0);
    sendPlotDrag(*overviewPlot, {center - offset, center + offset});
    const auto initialSelection = window.waveform->visibleRange();
    if (initialSelection.first.value <= overview.first.value ||
        initialSelection.end.value >= overview.end.value || initialSelection.count() == 0 ||
        window.timeOverview->visibleRange() != overview) {
        qWarning("Linked selection: overview selection did not set the waveform range");
        return false;
    }

    const auto rightEdge = center + offset;
    sendPlotDrag(*overviewPlot, {rightEdge, rightEdge - QPoint(32, 0)});
    const auto selected = window.waveform->visibleRange();
    if (selected.first != initialSelection.first || selected.count() >= initialSelection.count() ||
        selected.count() == 0) {
        qWarning("Linked selection: resizing the overview interval did not update the waveform");
        return false;
    }

    tabs.setCurrentWidget(window.spectrogram);
    const auto sampleAtFrame = [&](std::uint64_t frame) {
        return frame * static_cast<std::uint64_t>(hop->value()) +
               static_cast<std::uint64_t>(fft->currentData().toInt()) / 2;
    };
    const auto inSelection = [&] {
        const auto frames = window.spectrogram->visibleFrames();
        return frames.count() > 0 && sampleAtFrame(frames.first) >= selected.first.value &&
               sampleAtFrame(frames.end) <= selected.end.value;
    };
    sendPlotWheel(*spectrogramPlot, Qt::ControlModifier, -1200);
    sendPlotWheel(*spectrogramPlot, Qt::ShiftModifier, -1200);
    if (!inSelection() || !waitForSample([&] { return window.spectrogram->snapshot().fullViewReady; })) {
        qWarning("Linked selection: spectrogram exceeded the overview range or did not render it");
        return false;
    }
    spectrogramPlot->repaint();
    const auto subCenter = spectrogramPlot->rect().center();
    const QPoint subOffset(spectrogramPlot->width() / 10, 0);
    sendPlotDrag(*spectrogramPlot, {subCenter - subOffset, subCenter + subOffset});
    const auto nested = window.waveform->visibleRange();
    if (nested.count() == 0 || nested.count() >= selected.count() ||
        nested.first.value < selected.first.value || nested.end.value > selected.end.value) {
        qWarning("Linked selection: spectrogram selection did not narrow the waveform range");
        return false;
    }
    auto* surfacePage = tabs.findChild<QWidget*>(QStringLiteral("spectrogram3dPage"));
    if (!surfacePage) {
        return false;
    }
    const auto originalViewport = window.spectrogram->visibleSamples();
    const auto nativeWindow = window.winId();
    tabs.setCurrentWidget(surfacePage);
    if (!checkSurfaceHover(*spectrogramPlot))
        return false;
    const auto limited = window.spectrogram->visibleSamples();
    if (window.winId() != nativeWindow || !limited.count() || limited.first.value < nested.first.value ||
        limited.end.value > nested.end.value ||
        limited.count() + 2 * static_cast<std::uint64_t>(hop->value()) < nested.count()) {
        qWarning("3D Spectrogram did not keep the window and the selected interval");
        return false;
    }
    spectrogramPlot->repaint();
    sendPlotDrag(*spectrogramPlot, {subCenter - subOffset, subCenter + subOffset});
    if (window.waveform->visibleRange() != nested || window.spectrogram->visibleSamples() != limited) {
        qWarning("3D measurement affected linked instruments");
        return false;
    }
    tabs.setCurrentWidget(window.spectrogram);
    if (window.spectrogram->visibleSamples() != originalViewport ||
        window.waveform->visibleRange() != nested ||
        !waitForSample([&] { return window.spectrogram->snapshot().fullViewReady; }))
        return false;
    spectrogramPlot->repaint();
    sendPlotDrag(*spectrogramPlot, {subCenter, subCenter});
    if (window.waveform->visibleRange() != selected) {
        qWarning("Linked selection: clearing spectrogram selection did not restore the overview range");
        return false;
    }

    tabs.setCurrentWidget(window.timeOverview);
    overviewPlot->repaint();
    sendPlotDrag(*overviewPlot, {center, center});
    tabs.setCurrentWidget(window.spectrogram);
    auto* timeScroll = window.spectrogram->findChild<QScrollBar*>(QStringLiteral("spectrogramTimeScroll"));
    if (!timeScroll) {
        return false;
    }
    timeScroll->setValue(timeScroll->minimum());
    if (inSelection()) {
        const auto frames = window.spectrogram->visibleFrames();
        qWarning("Linked selection: clearing overview did not release the limit (%llu,%llu within %llu,%llu)",
                 static_cast<unsigned long long>(sampleAtFrame(frames.first)),
                 static_cast<unsigned long long>(sampleAtFrame(frames.end)),
                 static_cast<unsigned long long>(selected.first.value),
                 static_cast<unsigned long long>(selected.end.value));
        return false;
    }
    tabs.setCurrentWidget(window.waveform);
    auto* waveformPlot = window.waveform->findChild<QWidget*>(QStringLiteral("waveformPlot"));
    if (!waveformPlot) {
        qWarning("Linked selection: missing waveform plot");
        return false;
    }
    sendPlotWheel(*waveformPlot, Qt::ControlModifier, -1200);
    return window.waveform->visibleRange().count() > selected.count();
}

bool checkWarmSpectrogramPan(iqscope::app::SpectrogramPrototype& spectrogram) {
    auto* plot = spectrogram.findChild<QWidget*>(QStringLiteral("spectrogramPlot"));
    auto* scroll = spectrogram.findChild<QScrollBar*>(QStringLiteral("spectrogramTimeScroll"));
    if (!plot || !scroll) {
        return false;
    }

    const auto midpoint = scroll->maximum() / 2;
    for (const int delta : {120, -120}) {
        scroll->setValue(midpoint);
        if (!waitForSample([&] {
                const auto stats = spectrogram.snapshot();
                return stats.fullViewReady && stats.prefetchedRasters >= 6;
            })) {
            return false;
        }
        const auto before = spectrogram.snapshot();
        const auto range = spectrogram.visibleFrames();
        sendPlotWheel(*plot, Qt::ShiftModifier, delta);
        const auto after = spectrogram.snapshot();
        if (spectrogram.visibleFrames() == range || !after.fullViewReady ||
            after.rasterPrefetchHits == before.rasterPrefetchHits ||
            after.visibleRasterBuilds != before.visibleRasterBuilds) {
            return false;
        }
    }
    return true;
}

bool checkSpectrogramFftZoom(iqscope::app::SpectrogramPrototype& spectrogram) {
    auto* fft = spectrogram.findChild<QComboBox*>(QStringLiteral("spectrogramFftSize"));
    const auto* hop = spectrogram.findChild<QSpinBox*>(QStringLiteral("spectrogramHop"));
    auto* plot = spectrogram.findChild<QWidget*>(QStringLiteral("spectrogramPlot"));
    if (!fft || !hop || !plot) {
        return false;
    }

    // Use a shorter interval for the largest FFT so this stays a navigation
    // check even on unoptimized builds.
    constexpr int zoomIn = 6 * 120;
    sendPlotWheel(*plot, Qt::ControlModifier, zoomIn);
    const auto original = spectrogram.visibleFrames();
    const auto originalFft = fft->currentData().toInt();
    const auto originalHop = hop->value();
    const auto largeFft = fft->findData(4096);
    if (largeFft < 0 || originalHop <= 0) {
        return false;
    }
    fft->setCurrentIndex(largeFft);
    const auto changed = spectrogram.visibleFrames();
    const auto unavailableAtEdges =
        static_cast<std::uint64_t>((4096 - originalFft + originalHop - 1) / originalHop);
    // Qt delivers the input or control change before this viewport snapshot.
    // cppcheck-suppress knownConditionTrueFalse
    if (hop->value() != originalHop || changed.count() > original.count() ||
        changed.count() + unavailableAtEdges < original.count() ||
        !waitForSample([&] { return spectrogram.snapshot().fullViewReady; }, 8000)) {
        return false;
    }
    fft->setCurrentIndex(fft->findData(originalFft));
    if (spectrogram.visibleFrames().count() != changed.count() ||
        !waitForSample([&] { return spectrogram.snapshot().fullViewReady; })) {
        return false;
    }
    sendPlotWheel(*plot, Qt::ControlModifier, -zoomIn);
    return waitForSample([&] { return spectrogram.snapshot().fullViewReady; });
}

bool checkSpectrogramHopZoom(iqscope::app::SpectrogramPrototype& spectrogram) {
    auto* hop = spectrogram.findChild<QSpinBox*>(QStringLiteral("spectrogramHop"));
    auto* plot = spectrogram.findChild<QWidget*>(QStringLiteral("spectrogramPlot"));
    auto* fit = spectrogram.findChild<QPushButton*>(QStringLiteral("spectrogramFitTime"));
    if (!hop || !plot || !fit) {
        return false;
    }

    const auto originalHop = hop->value();
    sendPlotWheel(*plot, Qt::ControlModifier, 8 * 120);
    hop->setValue(51);
    const auto viewport = spectrogram.visibleSamples();
    for (const int step : {1, 21}) {
        hop->setValue(step);
        const auto frames = spectrogram.visibleFrames().count();
        const auto expectedFrames = viewport.count() / static_cast<std::uint64_t>(step);
        // Cover the same physical interval, with up to two partial frame cells at the edges.
        if (spectrogram.visibleSamples() != viewport || frames < expectedFrames || frames > expectedFrames + 2) {
            return false;
        }
    }
    hop->setValue(originalHop);
    fit->click();
    const auto recording = spectrogram.visibleFrames();
    const auto* scroll = spectrogram.findChild<QScrollBar*>(QStringLiteral("spectrogramTimeScroll"));
    if (!scroll || scroll->maximum() != 0 || recording.first != 0 ||
        recording.count() <= iqscope::app::demoSpectrogramFrames) {
        qWarning("Fit time window did not cover the demo recording");
        return false;
    }

    // Fit changes the viewport synchronously. Return to a detail view before waiting
    // for exact STFT so the startup check does not benchmark the entire recording.
    sendPlotWheel(*plot, Qt::ControlModifier, 9 * 120);
    return spectrogram.visibleFrames().count() < recording.count() &&
           waitForSample([&] { return spectrogram.snapshot().fullViewReady; });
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
    // Qt delivers the input or control change before this viewport snapshot.
    // cppcheck-suppress knownConditionTrueFalse
    if (zoomed.count() >= full.count() ||
        !waitForSample([&] { return spectrogram.snapshot().exactTilePresented; })) {
        return false;
    }

    plot->repaint();
    const auto center = plot->rect().center();
    sendPlotDrag(*plot, {center, center - QPoint(90, 0)});
    if (spectrogram.visibleFrames() != zoomed) {
        return false;
    }
    spectrogram.clearTimeSelection();
    if (!checkSpectrogramWheel(spectrogram, *plot)) {
        return false;
    }
    const auto* frequency = spectrogram.findChild<QScrollBar*>(QStringLiteral("spectrogramFrequencyScroll"));
    if (!frequency) {
        return false;
    }
    const auto beforePan = spectrogram.visibleFrames();
    const auto frequencyStart = frequency->value();
    const auto frequencySpan = frequency->pageStep();
    sendPlotDrag(*plot, {center, center - QPoint(60, 45)}, Qt::MiddleButton);
    const auto panned = spectrogram.visibleFrames();
    // Qt delivers the input or control change before this viewport snapshot.
    // cppcheck-suppress knownConditionTrueFalse
    return panned.first > beforePan.first && panned.count() == beforePan.count() &&
           frequency->value() > frequencyStart && frequency->pageStep() == frequencySpan &&
           waitForSample([&] { return spectrogram.snapshot().exactTilePresented; });
}

bool checkAlignedPlots(MainWindow& window, QTabWidget& tabs) {
    const auto plotOrigin = [&](const QWidget& canvas) {
        const auto plot = iqscope::app::viewerPlotRect(canvas);
        return QRect(canvas.mapTo(&tabs, plot.topLeft()), plot.size());
    };
    auto* originalTab = tabs.currentWidget();
    const auto expected = plotOrigin(*window.fullSpan);
    const std::array pages{
        std::pair{static_cast<QWidget*>(window.timeOverview), QStringLiteral("timeOverviewPlot")},
        std::pair{static_cast<QWidget*>(window.spectrogram), QStringLiteral("spectrogramPlot")},
        std::pair{static_cast<QWidget*>(window.waveform), QStringLiteral("waveformPlot")},
    };
    bool matches = !expected.isEmpty();
    for (const auto& [page, name] : pages) {
        tabs.setCurrentWidget(page);
        const auto* canvas = page->findChild<QWidget*>(name);
        if (!canvas || plotOrigin(*canvas) != expected) {
            qWarning() << "Viewer plot geometry differs on" << name << "expected" << expected << "actual"
                       << (canvas ? plotOrigin(*canvas) : QRect{});
            matches = false;
        }
    }
    tabs.setCurrentWidget(originalTab);
    return matches;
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
#ifdef IQSCOPE_PROFILING
    const auto& wheelMode = iqscope::app::x11wheel::mode;
    if (wheelMode != "A" && wheelMode != "B" && wheelMode != "C") {
        qCritical("IQSCOPE_WHEEL_MODE must be A, B or C");
        return EXIT_FAILURE;
    }
#endif
    QApplication app(argc, argv);
    // Qt 6.4.2 initializes compression during QApplication construction. Set
    // the X11 policy after that, before any viewer window receives input.
    if (app.platformName() == QStringLiteral("xcb") && iqscope::app::x11wheel::mode == "B")
        QCoreApplication::setAttribute(Qt::AA_CompressHighFrequencyEvents, false);
#ifdef IQSCOPE_PROFILING
    std::optional<iqscope::app::wheeltrace::Recorder> wheelRecorder;
    if (iqscope::app::wheeltrace::enabled)
        wheelRecorder.emplace(app);
#endif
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
    window.addAction(openIq);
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
        if (!prototypes || !signal || prototypes->widget(0) != window.fullSpanPage ||
            prototypes->currentWidget() != window.fullSpanPage) {
            logger.log(iqscope::logging::Category::App, iqscope::logging::Level::Error,
                       "Full Span must be the first and selected Viewer tab at startup");
            return EXIT_FAILURE;
        }
        if (!checkAlignedPlots(window, *prototypes)) {
            logger.log(iqscope::logging::Category::App, iqscope::logging::Level::Error,
                       "Viewer plot bounds changed while switching tabs");
            return EXIT_FAILURE;
        }
        prototypes->setCurrentWidget(window.spectrogram);
        if (!waitForSample([&window] { return window.spectrogram->snapshot().exactTilePresented; })) {
            logger.log(iqscope::logging::Category::App, iqscope::logging::Level::Error,
                       "Spectrogram did not present an exact STFT tile");
            return EXIT_FAILURE;
        }
        if (!checkSpectrogramFftZoom(*window.spectrogram)) {
            logger.log(iqscope::logging::Category::App, iqscope::logging::Level::Error,
                       "Changing FFT size unexpectedly changed the Spectrogram time scale");
            return EXIT_FAILURE;
        }
        if (!checkSpectrogramHopZoom(*window.spectrogram)) {
            logger.log(iqscope::logging::Category::App, iqscope::logging::Level::Error,
                       "Spectrogram failed to preserve the Hop interval or fit the recording");
            return EXIT_FAILURE;
        }
        if (!checkSpectrogramNavigation(*window.spectrogram)) {
            logger.log(iqscope::logging::Category::App, iqscope::logging::Level::Error,
                       "Spectrogram did not present data after zooming or panning");
            return EXIT_FAILURE;
        }
        if (!checkWarmSpectrogramPan(*window.spectrogram)) {
            logger.log(iqscope::logging::Category::App, iqscope::logging::Level::Error,
                       "Spectrogram pan did not reuse the prefetched raster");
            return EXIT_FAILURE;
        }
        prototypes->setCurrentWidget(window.fullSpanPage);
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
        signal->setFocus();
        QKeyEvent sourceKey(QEvent::KeyPress, Qt::Key_R, Qt::NoModifier, QStringLiteral("r"));
        QCoreApplication::sendEvent(signal, &sourceKey);
        if (signal->currentIndex() != 1) {
            logger.log(iqscope::logging::Category::App, iqscope::logging::Level::Error,
                       "Typing in the closed source selector changed the active I/Q source");
            return EXIT_FAILURE;
        }
        if (prototypes->widget(1) != window.timeOverview) {
            logger.log(iqscope::logging::Category::App, iqscope::logging::Level::Error,
                       "Time Overview must be the second Viewer tab");
            return EXIT_FAILURE;
        }
        prototypes->setCurrentWidget(window.timeOverview);
        if (!waitForSample([&window] { return window.timeOverview->viewReady(); })) {
            logger.log(iqscope::logging::Category::App, iqscope::logging::Level::Error,
                       "Time Overview did not present the shared signal");
            return EXIT_FAILURE;
        }
        auto* overviewPlot = window.timeOverview->findChild<QWidget*>(QStringLiteral("timeOverviewPlot"));
        auto* overviewScroll =
            window.timeOverview->findChild<QScrollBar*>(QStringLiteral("timeOverviewScroll"));
        if (!checkTimePlotWheel(*window.timeOverview, overviewPlot, overviewScroll)) {
            logger.log(iqscope::logging::Category::App, iqscope::logging::Level::Error,
                       "Time Overview did not paint a complete frame during warm scrolling");
            return EXIT_FAILURE;
        }
        if (!checkLinkedTimeSelection(window, *prototypes)) {
            logger.log(iqscope::logging::Category::App, iqscope::logging::Level::Error,
                       "Time Overview selection did not constrain and release both linked instruments");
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
        const auto waveformCenter = waveformPlot->rect().center();
        sendPlotDrag(*waveformPlot, {waveformCenter, waveformCenter - QPoint(60, 0)}, Qt::MiddleButton);
        if (window.waveform->visibleRange().first.value <= beforePan.first.value ||
            !waitForSample([&window] { return window.waveform->viewReady(); })) {
            logger.log(iqscope::logging::Category::App, iqscope::logging::Level::Error,
                       "I/Q Waveform did not update after panning");
            return EXIT_FAILURE;
        }
        auto* waveformScroll =
            window.waveform->findChild<QScrollBar*>(QStringLiteral("waveformTimeScroll"));
        if (!checkTimePlotWheel(*window.waveform, waveformPlot, waveformScroll)) {
            logger.log(iqscope::logging::Category::App, iqscope::logging::Level::Error,
                       "I/Q Waveform did not paint a complete frame during warm scrolling");
            return EXIT_FAILURE;
        }
        about->trigger();
        auto* dialog = window.findChild<QDialog*>(QStringLiteral("aboutDialog"));
        const auto* details = dialog ? dialog->findChild<QLabel*>(QStringLiteral("aboutBuildDetails")) : nullptr;
        const auto shaLine = QStringLiteral("Git SHA: ") + toQString(iqscope::buildInfo().gitSha);
        if (!dialog || !dialog->isVisible() || !details || !details->text().contains(shaLine) ||
            !details->text().endsWith(QStringLiteral("\nSlopware: yes"))) {
            logger.log(iqscope::logging::Category::App, iqscope::logging::Level::Error,
                       "Failed to display BuildInfo in Help > About");
            return EXIT_FAILURE;
        }
        const auto* animation = dialog->findChild<QLabel*>(QStringLiteral("aboutAnimation"));
        const auto* caption = dialog->findChild<QLabel*>(QStringLiteral("aboutCaption"));
        if (!caption || caption->text() != QStringLiteral("Slopware Division 2027") ||
            !(caption->alignment() & Qt::AlignHCenter) || !animation ||
            caption->geometry().top() <= animation->geometry().bottom()) {
            logger.log(iqscope::logging::Category::App, iqscope::logging::Level::Error,
                       "Missing or misplaced About caption");
            return EXIT_FAILURE;
        }
        const auto* movie = animation->movie();
        if (!movie || !waitForSample([movie] { return movie->currentFrameNumber() > 0; })) {
            logger.log(iqscope::logging::Category::App, iqscope::logging::Level::Error,
                       "Failed to play the animation in Help > About");
            return EXIT_FAILURE;
        }
        dialog->close();
        QTimer::singleShot(0, &window, [&window] { window.close(); });
    }
    logger.log(iqscope::logging::Category::App, iqscope::logging::Level::Info, "Viewer started");
    return app.exec();
}
