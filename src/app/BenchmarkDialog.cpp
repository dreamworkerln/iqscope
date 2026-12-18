#include "BenchmarkDialog.hpp"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHeaderView>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace iqscope::app {

BenchmarkDialog::BenchmarkDialog(QWidget* parent) : QDialog(parent) {
    setWindowTitle(QStringLiteral("Benchmark"));
    resize(460, 300);

    auto* layout = new QVBoxLayout(this);
    auto* profiles = new QFormLayout;
    auto* profile = new QComboBox(this);
    profile->addItems({QStringLiteral("Quick"), QStringLiteral("Standard"), QStringLiteral("Extended")});
    profiles->addRow(QStringLiteral("&Profile:"), profile);
    layout->addLayout(profiles);

    auto* scenarios = new QTreeWidget(this);
    scenarios->setHeaderLabels({QStringLiteral("Scenario"), QStringLiteral("Availability")});
    scenarios->setRootIsDecorated(false);
    scenarios->setSelectionMode(QAbstractItemView::NoSelection);
    scenarios->header()->setSectionResizeMode(QHeaderView::Stretch);
    const auto unavailable = QStringLiteral("Not supported");
    new QTreeWidgetItem(scenarios, {QStringLiteral("FFT/STFT"), unavailable});
    new QTreeWidgetItem(scenarios, {QStringLiteral("ResourceBudget"), unavailable});
    layout->addWidget(scenarios);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    buttons->addButton(QStringLiteral("Run"), QDialogButtonBox::ActionRole)->setEnabled(false);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
}

} // namespace iqscope::app
