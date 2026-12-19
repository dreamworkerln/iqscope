#include "BenchmarkDialog.hpp"

#include "BenchmarkRunner.hpp"

#include <QComboBox>
#include <QDebug>
#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QDir>
#include <QFormLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLocale>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QSignalBlocker>
#include <QStandardPaths>
#include <QTextCursor>
#include <QTreeWidget>
#include <QUrl>
#include <QVBoxLayout>
#include <chrono>
#include <exception>
#include <memory>
#include <semaphore>
#include <stdexcept>

namespace iqscope::app {
namespace {

constexpr int quickProfile = 0;

QString reportRoot() {
    const auto data = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    return data.isEmpty() ? QString{} : QDir(data).filePath(QStringLiteral("benchmarks"));
}

QString formatSpectralResult(const BenchmarkSpectralCase& spectral) {
    const auto fft = spectral.operation == SpectralOperation::Fft;
    const auto prefix = QStringLiteral("%1 %2").arg(fft ? QStringLiteral("FFT") : QStringLiteral("STFT"),
                                                    QString::number(spectral.fftSize));
    const auto& measured = spectral.measurements;
    if (measured.elapsedNs <= 0) {
        return prefix + QStringLiteral(" · no completed measurements");
    }
    const auto units = fft ? QStringLiteral("FFT/s") : QStringLiteral("STFT frames/s");
    const auto rate =
        1.0e9 * static_cast<double>(measured.operations) / static_cast<double>(measured.elapsedNs);
    return QStringLiteral("%1 · %2 %3").arg(prefix, QLocale().toString(rate, 'f', 1), units);
}

QString formatContentionResult(const BenchmarkContentionCase& contention) {
    const auto prefix = QStringLiteral("ResourceBudget Contention · Workers: %1").arg(contention.workers);
    const auto& measured = contention.measurements;
    if (measured.elapsedNs <= 0) {
        return prefix + QStringLiteral(" · no completed measurements");
    }
    const QLocale locale;
    const auto rate =
        1.0e9 * static_cast<double>(measured.operations) / static_cast<double>(measured.elapsedNs);
    return QStringLiteral("%1 · %2 attempts/s · %3 granted · %4 deferred")
        .arg(prefix, locale.toString(rate, 'f', 1), locale.toString(contention.granted),
             locale.toString(contention.deferred));
}

QString formatCoreResult(const BenchmarkCoreCase& core) {
    const auto name = coreOperationName(core.operation);
    if (core.operation == CoreOperation::StftDeduplication) {
        return QStringLiteral("%1 · %2 consumers · %3 jobs · %4 joined")
            .arg(name, QString::number(core.consumers), QString::number(core.physicalJobs),
                 QString::number(core.joined));
    }
    if (core.measurements.elapsedNs <= 0) {
        return name + QStringLiteral(" · no completed measurements");
    }
    const QLocale locale;
    if (core.operation == CoreOperation::GuiRoundTrip) {
        const auto meanMs = static_cast<double>(core.measurements.elapsedNs) /
                            (1.0e6 * static_cast<double>(core.measurements.operations));
        return QStringLiteral("%1 · %2 ms mean").arg(name, locale.toString(meanMs, 'f', 3));
    }
    const auto rate = 1.0e9 * static_cast<double>(core.measurements.operations) /
                      static_cast<double>(core.measurements.elapsedNs);
    if (core.operation == CoreOperation::IqSequential || core.operation == CoreOperation::IqRandom) {
        return QStringLiteral("%1 · %2 MiB/s").arg(name, locale.toString(rate / (1024.0 * 1024.0), 'f', 1));
    }
    if (core.operation == CoreOperation::StftPrefetch) {
        return QStringLiteral("%1 · %2 tiles/s · %3 used")
            .arg(name, locale.toString(rate, 'f', 1), locale.toString(core.prefetchedUsed));
    }
    if (core.operation == CoreOperation::StftExactLod || core.operation == CoreOperation::StftSparseLod) {
        return QStringLiteral("%1 · %2 rows/s · %3/%4 input frames")
            .arg(name, locale.toString(rate, 'f', 1), locale.toString(core.observedFrames),
                 locale.toString(core.availableFrames));
    }
    return QStringLiteral("%1 · %2 operations/s").arg(name, locale.toString(rate, 'f', 1));
}

QTreeWidgetItem* addScenario(QTreeWidget* list, const QString& name) {
    auto* item = new QTreeWidgetItem(list, {name});
    item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
    item->setCheckState(0, Qt::Unchecked);
    return item;
}

std::optional<qint64> probeGui(QObject* gui, std::stop_token stop) {
    using Clock = std::chrono::steady_clock;
    const auto received = std::make_shared<std::binary_semaphore>(0);
    const auto start = Clock::now();
    if (!QMetaObject::invokeMethod(gui, [received] { received->release(); }, Qt::QueuedConnection)) {
        throw std::runtime_error("Cannot queue the Qt event loop benchmark event.");
    }
    while (!stop.stop_requested()) {
        if (received->try_acquire_for(std::chrono::milliseconds(10))) {
            return std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - start).count();
        }
        if (Clock::now() - start > std::chrono::seconds(3)) {
            throw std::runtime_error("Qt event loop benchmark timed out.");
        }
    }
    return std::nullopt;
}

QString formatResult(const BenchmarkRun& run, const BenchmarkReportFiles& files) {
    auto message = benchmarkOutcomeName(run.outcome);
    if (run.selected.resourceBudget) {
        const auto& measured = run.resourceBudget;
        message += QStringLiteral("\nResourceBudget · %1 reservation/release pairs")
                       .arg(QLocale().toString(measured.operations));
        if (measured.elapsedNs > 0) {
            const auto milliseconds = static_cast<double>(measured.elapsedNs) / 1.0e6;
            message += QStringLiteral(" · %1 ms").arg(QLocale().toString(milliseconds, 'f', 1));
        }
    }
    for (const auto& spectral : run.spectral) {
        message += u'\n' + formatSpectralResult(spectral);
    }
    for (const auto& contention : run.contention) {
        message += u'\n' + formatContentionResult(contention);
    }
    for (const auto& core : run.core) {
        message += u'\n' + formatCoreResult(core);
    }
    if (!run.detail.isEmpty()) {
        message += u'\n' + run.detail;
    }
    if (!files.error.isEmpty()) {
        message += QStringLiteral("\nReport saving error: %1").arg(files.error);
    }
    return message;
}

} // namespace

BenchmarkDialog::BenchmarkDialog(QWidget* parent, BenchmarkDiagnostics& diagnostics)
    : QDialog(parent), diagnostics_(diagnostics), profile_(new QComboBox(this)),
      scenarios_(new QTreeWidget(this)), progress_(new QProgressBar(this)),
      results_(new QPlainTextEdit(this)) {
    setWindowTitle(QStringLiteral("Benchmark"));
    resize(620, 370);
    worker_.setMaxThreadCount(1);

    auto* layout = new QVBoxLayout(this);
    auto* profiles = new QFormLayout;
    profile_->addItems({QStringLiteral("Quick"), QStringLiteral("Standard"), QStringLiteral("Extended")});
    profiles->addRow(QStringLiteral("&Profile:"), profile_);
    layout->addLayout(profiles);

    scenarios_->setHeaderLabels({QStringLiteral("Scenario"), QStringLiteral("Availability")});
    scenarios_->setRootIsDecorated(false);
    scenarios_->setSelectionMode(QAbstractItemView::NoSelection);
    scenarios_->header()->setSectionResizeMode(QHeaderView::Stretch);
    spectral_ = addScenario(scenarios_, QStringLiteral("FFT/STFT"));
    resourceBudget_ = addScenario(scenarios_, QStringLiteral("ResourceBudget"));
    contention_ = addScenario(scenarios_, QStringLiteral("ResourceBudget Contention"));
    cache_ = addScenario(scenarios_, QStringLiteral("Cache/LRU"));
    iqIo_ = addScenario(scenarios_, QStringLiteral("IQ File I/O"));
    gui_ = addScenario(scenarios_, QStringLiteral("Qt Event Loop"));
    scheduledTiles_ = addScenario(scenarios_, QStringLiteral("Scheduled STFT Tiles"));
    stftDeduplication_ = addScenario(scenarios_, QStringLiteral("STFT Deduplication"));
    stftPrefetchLod_ = addScenario(scenarios_, QStringLiteral("STFT Prefetch & LOD"));
    layout->addWidget(scenarios_, 1);

    auto* selection = new QHBoxLayout;
    selectAllButton_ = new QPushButton(QStringLiteral("Select All"), this);
    clearSelectionButton_ = new QPushButton(QStringLiteral("Clear Selection"), this);
    selection->addWidget(selectAllButton_);
    selection->addWidget(clearSelectionButton_);
    selection->addStretch();
    layout->addLayout(selection);
    connect(selectAllButton_, &QPushButton::clicked, this, [this] { setScenarioSelection(Qt::Checked); });
    connect(clearSelectionButton_, &QPushButton::clicked, this,
            [this] { setScenarioSelection(Qt::Unchecked); });

    progress_->setRange(0, 100);
    progress_->hide();
    layout->addWidget(progress_);
    results_->setReadOnly(true);
    results_->setAccessibleName(QStringLiteral("Benchmark results"));
    results_->setWordWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    results_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    results_->hide();
    layout->addWidget(results_, 2);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    runButton_ = buttons->addButton(QStringLiteral("Run"), QDialogButtonBox::ActionRole);
    cancelButton_ = buttons->addButton(QStringLiteral("Cancel Run"), QDialogButtonBox::ActionRole);
    openFolderButton_ =
        buttons->addButton(QStringLiteral("Open Report Folder"), QDialogButtonBox::ActionRole);
    openFolderButton_->setEnabled(false);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);

    connect(profile_, &QComboBox::currentIndexChanged, this, &BenchmarkDialog::updateControls);
    connect(scenarios_, &QTreeWidget::itemChanged, this, &BenchmarkDialog::updateRunButton);
    connect(runButton_, &QPushButton::clicked, this, &BenchmarkDialog::startRun);
    connect(cancelButton_, &QPushButton::clicked, this, [this] {
        stop_.request_stop();
        cancelButton_->setEnabled(false);
        results_->setPlainText(QStringLiteral("Cancelling…"));
    });
    connect(openFolderButton_, &QPushButton::clicked, this, [this] {
        if (!QDesktopServices::openUrl(QUrl::fromLocalFile(reportDirectory_))) {
            results_->appendPlainText(QStringLiteral("Could not open the report folder."));
        }
    });
    updateControls();
}

BenchmarkDialog::~BenchmarkDialog() {
    stop_.request_stop();
    worker_.waitForDone();
}

void BenchmarkDialog::beginShutdown() {
    closing_ = true;
    if (running_ && stop_.request_stop()) {
        results_->setPlainText(QStringLiteral("Cancelling…"));
    }
    updateControls();
}

bool BenchmarkDialog::shutdownComplete() {
    // The queued finish callback may run before QRunnable has returned.
    return !running_ && worker_.waitForDone(0);
}

void BenchmarkDialog::updateControls() {
    const auto supported = profile_->currentIndex() == quickProfile;
    for (auto* suite : {spectral_, resourceBudget_, contention_, cache_, iqIo_, gui_, scheduledTiles_,
                        stftDeduplication_, stftPrefetchLod_}) {
        suite->setDisabled(!supported);
        suite->setText(1, supported ? QStringLiteral("Available") : QStringLiteral("Not supported"));
    }
    profile_->setEnabled(!running_ && !closing_);
    scenarios_->setEnabled(!running_ && !closing_);
    selectAllButton_->setEnabled(supported && !running_ && !closing_);
    clearSelectionButton_->setEnabled(supported && !running_ && !closing_);
    cancelButton_->setEnabled(running_ && !closing_);
    updateRunButton();
}

void BenchmarkDialog::updateRunButton() {
    bool selected = false;
    for (int i = 0; i < scenarios_->topLevelItemCount(); ++i) {
        if (scenarios_->topLevelItem(i)->checkState(0) == Qt::Checked) {
            selected = true;
            break;
        }
    }
    runButton_->setEnabled(!running_ && !closing_ && profile_->currentIndex() == quickProfile && selected);
}

void BenchmarkDialog::setScenarioSelection(Qt::CheckState state) {
    const QSignalBlocker blocker(scenarios_);
    for (int i = 0; i < scenarios_->topLevelItemCount(); ++i) {
        auto* item = scenarios_->topLevelItem(i);
        if (!item->isDisabled() && item->flags().testFlag(Qt::ItemIsUserCheckable)) {
            item->setCheckState(0, state);
        }
    }
    updateRunButton();
}

void BenchmarkDialog::startRun() {
    if (running_ || !runButton_->isEnabled()) {
        return;
    }
    running_ = true;
    stop_ = std::stop_source{};
    updateControls();
    openFolderButton_->setEnabled(false);
    results_->setPlainText(QStringLiteral("Running Quick benchmark…"));
    results_->show();
    progress_->setValue(0);
    progress_->show();

    const BenchmarkSelection selected{
        .resourceBudget = resourceBudget_->checkState(0) == Qt::Checked,
        .spectral = spectral_->checkState(0) == Qt::Checked,
        .contention = contention_->checkState(0) == Qt::Checked,
        .cache = cache_->checkState(0) == Qt::Checked,
        .iqIo = iqIo_->checkState(0) == Qt::Checked,
        .gui = gui_->checkState(0) == Qt::Checked,
        .scheduledTiles = scheduledTiles_->checkState(0) == Qt::Checked,
        .stftDeduplication = stftDeduplication_->checkState(0) == Qt::Checked,
        .stftPrefetchLod = stftPrefetchLod_->checkState(0) == Qt::Checked,
    };
    if (selected.scheduledTiles || selected.stftDeduplication || selected.stftPrefetchLod) {
        const std::scoped_lock lock(diagnostics_.mutex);
        diagnostics_.running = true;
        diagnostics_.scheduler.reset();
        diagnostics_.prefetch.reset();
        diagnostics_.exact.reset();
        diagnostics_.preview.reset();
        diagnostics_.observedFrames = 0;
        diagnostics_.availableFrames = 0;
    }
    worker_.start([this, selected, stop = stop_.get_token(), platform = QGuiApplication::platformName(),
                   root = reportRoot()] {
        const BenchmarkInputs inputs{
            .platform = platform,
            .reportRoot = root,
            .guiRoundTrip = [this](std::stop_token token) { return probeGui(this, token); },
            .diagnostics = &diagnostics_,
        };
        const auto run = runQuickBenchmark(selected, inputs, stop, [this](int percent) {
            QMetaObject::invokeMethod(
                this, [this, percent] { progress_->setValue(percent); }, Qt::QueuedConnection);
        });
        {
            const std::scoped_lock lock(diagnostics_.mutex);
            diagnostics_.running = false;
        }
        QMetaObject::invokeMethod(
            this,
            [this] {
                cancelButton_->setEnabled(false);
                results_->setPlainText(QStringLiteral("Saving report…"));
            },
            Qt::QueuedConnection);

        BenchmarkReportFiles files;
        try {
            files = saveBenchmarkReport(root, run);
        } catch (const std::exception& error) {
            files.error = QString::fromUtf8(error.what());
        }
        QMetaObject::invokeMethod(this, [this, run, files] { finishRun(run, files); }, Qt::QueuedConnection);
    });
}

void BenchmarkDialog::finishRun(const BenchmarkRun& run, const BenchmarkReportFiles& files) {
    running_ = false;
    updateControls();
    progress_->hide();
    auto text = formatResult(run, files);
    if (closing_ && !files.error.isEmpty()) {
        qWarning().noquote() << "Benchmark report saving error during shutdown:" << files.error;
    }
    reportDirectory_ = files.directory;
    openFolderButton_->setEnabled(!reportDirectory_.isEmpty());
    if (!reportDirectory_.isEmpty()) {
        text += QStringLiteral("\n\nReport folder: %1").arg(reportDirectory_);
        if (!files.archive.isEmpty()) {
            text += QStringLiteral("\nZIP: %1").arg(files.archive);
        }
    }
    results_->setPlainText(text);
    results_->moveCursor(QTextCursor::Start);
}

} // namespace iqscope::app
