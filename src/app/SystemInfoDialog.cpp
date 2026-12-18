#include "SystemInfoDialog.hpp"

#include "SystemInfo.hpp"

#include <QClipboard>
#include <QDialogButtonBox>
#include <QGuiApplication>
#include <QLocale>
#include <QMetaObject>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QStringList>
#include <QVBoxLayout>

namespace iqscope::app {
namespace {

QString orUnavailable(const QString& value) { return value.isEmpty() ? QStringLiteral("N/A") : value; }

QString formatCount(std::optional<quint64> count) {
    return count ? QLocale().toString(*count) : QStringLiteral("N/A");
}

QString formatMemory(std::optional<quint64> kib) {
    return kib ? QLocale().formattedDataSize(static_cast<qint64>(*kib * 1024), 1, QLocale::DataSizeIecFormat)
               : QStringLiteral("N/A");
}

QString describeSystemInfo(const SystemInfo& info) {
    return QStringList{
        QStringLiteral("Operating System and Qt"),
        QStringLiteral("Distribution: ") + orUnavailable(info.distribution),
        QStringLiteral("Kernel: ") + orUnavailable(info.kernel),
        QStringLiteral("Qt runtime: ") + orUnavailable(info.qtVersion),
        QStringLiteral("Qt platform: ") + orUnavailable(info.qtPlatform),
        {},
        QStringLiteral("Processor"),
        QStringLiteral("Model: ") + orUnavailable(info.cpuModel),
        QStringLiteral("Physical cores: ") + formatCount(info.physicalCores),
        QStringLiteral("Online logical CPUs: ") + formatCount(info.logicalCpus),
        QStringLiteral("CPUs available to IQScope: ") + formatCount(info.availableCpus),
        {},
        QStringLiteral("Memory"),
        QStringLiteral("Total RAM: ") + formatMemory(info.ramTotalKiB),
        QStringLiteral("Available RAM: ") + formatMemory(info.ramAvailableKiB),
        QStringLiteral("Total swap: ") + formatMemory(info.swapTotalKiB),
        QStringLiteral("Free swap: ") + formatMemory(info.swapFreeKiB),
    }
        .join(u'\n');
}

} // namespace

SystemInfoDialog::SystemInfoDialog(QWidget* parent) : QDialog(parent), summary_(new QPlainTextEdit(this)) {
    setWindowTitle(QStringLiteral("System Information"));
    resize(520, 430);
    summary_->setReadOnly(true);
    summary_->setAccessibleName(QStringLiteral("System information summary"));

    auto* layout = new QVBoxLayout(this);
    layout->addWidget(summary_);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    copy_ = buttons->addButton(QStringLiteral("Copy"), QDialogButtonBox::ActionRole);
    copy_->setEnabled(false);
    layout->addWidget(buttons);
    connect(copy_, &QPushButton::clicked, this,
            [this] { QGuiApplication::clipboard()->setText(summary_->toPlainText()); });
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    collector_.setMaxThreadCount(1);
}

SystemInfoDialog::~SystemInfoDialog() { collector_.waitForDone(); }

void SystemInfoDialog::showEvent(QShowEvent* event) {
    QDialog::showEvent(event);
    if (reading_) {
        return;
    }

    reading_ = true;
    summary_->setPlainText(QStringLiteral("Reading system information…"));
    copy_->setEnabled(false);
    collector_.start([this, platform = QGuiApplication::platformName()] {
        const auto info = readSystemInfo(platform);
        QMetaObject::invokeMethod(
            this,
            [this, info] {
                reading_ = false;
                summary_->setPlainText(describeSystemInfo(info));
                copy_->setEnabled(true);
            },
            Qt::QueuedConnection);
    });
}

} // namespace iqscope::app
