#include "BenchmarkDialog.hpp"

#include "BenchmarkRunner.hpp"

#include <QComboBox>
#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QDir>
#include <QFormLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLocale>
#include <QProgressBar>
#include <QPushButton>
#include <QSignalBlocker>
#include <QStandardPaths>
#include <QTreeWidget>
#include <QUrl>
#include <QVBoxLayout>
#include <exception>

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
    if (!run.detail.isEmpty()) {
        message += u'\n' + run.detail;
    }
    if (!files.error.isEmpty()) {
        message += QStringLiteral("\nReport saving error: %1").arg(files.error);
    }
    return message;
}

} // namespace

BenchmarkDialog::BenchmarkDialog(QWidget* parent)
    : QDialog(parent), profile_(new QComboBox(this)), scenarios_(new QTreeWidget(this)),
      progress_(new QProgressBar(this)), status_(new QLabel(this)), paths_(new QLabel(this)) {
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
    spectral_ = new QTreeWidgetItem(scenarios_, {QStringLiteral("FFT/STFT")});
    spectral_->setFlags(spectral_->flags() | Qt::ItemIsUserCheckable);
    spectral_->setCheckState(0, Qt::Unchecked);
    resourceBudget_ = new QTreeWidgetItem(scenarios_, {QStringLiteral("ResourceBudget")});
    resourceBudget_->setFlags(resourceBudget_->flags() | Qt::ItemIsUserCheckable);
    resourceBudget_->setCheckState(0, Qt::Unchecked);
    contention_ = new QTreeWidgetItem(scenarios_, {QStringLiteral("ResourceBudget Contention")});
    contention_->setFlags(contention_->flags() | Qt::ItemIsUserCheckable);
    contention_->setCheckState(0, Qt::Unchecked);
    layout->addWidget(scenarios_);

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
    for (auto* label : {status_, paths_}) {
        label->setWordWrap(true);
        label->setTextFormat(Qt::PlainText);
        label->setTextInteractionFlags(Qt::TextSelectableByMouse);
        label->hide();
        layout->addWidget(label);
    }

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
        status_->setText(QStringLiteral("Cancelling…"));
    });
    connect(openFolderButton_, &QPushButton::clicked, this, [this] {
        if (!QDesktopServices::openUrl(QUrl::fromLocalFile(reportDirectory_))) {
            status_->setText(status_->text() + QStringLiteral("\nCould not open the report folder."));
        }
    });
    updateControls();
}

BenchmarkDialog::~BenchmarkDialog() {
    stop_.request_stop();
    worker_.waitForDone();
}

void BenchmarkDialog::updateControls() {
    const auto supported = profile_->currentIndex() == quickProfile;
    for (auto* suite : {spectral_, resourceBudget_, contention_}) {
        suite->setDisabled(!supported);
        suite->setText(1, supported ? QStringLiteral("Available") : QStringLiteral("Not supported"));
    }
    profile_->setEnabled(!running_);
    scenarios_->setEnabled(!running_);
    selectAllButton_->setEnabled(supported && !running_);
    clearSelectionButton_->setEnabled(supported && !running_);
    cancelButton_->setEnabled(running_);
    updateRunButton();
}

void BenchmarkDialog::updateRunButton() {
    const auto selected = resourceBudget_->checkState(0) == Qt::Checked ||
                          spectral_->checkState(0) == Qt::Checked ||
                          contention_->checkState(0) == Qt::Checked;
    runButton_->setEnabled(!running_ && profile_->currentIndex() == quickProfile && selected);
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
    paths_->hide();
    status_->setText(QStringLiteral("Running Quick benchmark…"));
    status_->show();
    progress_->setValue(0);
    progress_->show();

    const BenchmarkSelection selected{
        .resourceBudget = resourceBudget_->checkState(0) == Qt::Checked,
        .spectral = spectral_->checkState(0) == Qt::Checked,
        .contention = contention_->checkState(0) == Qt::Checked,
    };
    worker_.start([this, selected, stop = stop_.get_token(), platform = QGuiApplication::platformName(),
                   root = reportRoot()] {
        const auto run = runQuickBenchmark(selected, platform, stop, [this](int percent) {
            QMetaObject::invokeMethod(
                this, [this, percent] { progress_->setValue(percent); }, Qt::QueuedConnection);
        });
        QMetaObject::invokeMethod(
            this,
            [this] {
                cancelButton_->setEnabled(false);
                status_->setText(QStringLiteral("Saving report…"));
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
    status_->setText(formatResult(run, files));
    reportDirectory_ = files.directory;
    openFolderButton_->setEnabled(!reportDirectory_.isEmpty());
    if (!reportDirectory_.isEmpty()) {
        auto pathText = QStringLiteral("Report folder: %1").arg(reportDirectory_);
        if (!files.archive.isEmpty()) {
            pathText += QStringLiteral("\nZIP: %1").arg(files.archive);
        }
        paths_->setText(pathText);
        paths_->show();
    }
}

} // namespace iqscope::app
