#include "PerformanceMonitorDock.hpp"

#include "iqscope/resources/ProcessMemoryStats.hpp"

#include <QCheckBox>
#include <QFormLayout>
#include <QLabel>
#include <QLocale>
#include <QMetaObject>
#include <QTabBar>
#include <QTabWidget>
#include <QToolButton>
#include <QVBoxLayout>

namespace iqscope::app {
namespace {

using resources::ProcessMemoryStats;

struct MemoryMetric {
    const char* label;
    std::optional<std::uint64_t> ProcessMemoryStats::*value;
};

constexpr std::array memoryMetrics{
    MemoryMetric{"Resident memory (RSS)", &ProcessMemoryStats::rssBytes},
    MemoryMetric{"Peak resident memory", &ProcessMemoryStats::peakRssBytes},
    MemoryMetric{"Anonymous RSS", &ProcessMemoryStats::anonymousRssBytes},
    MemoryMetric{"File-backed RSS", &ProcessMemoryStats::fileRssBytes},
    MemoryMetric{"Proportional set size (PSS)", &ProcessMemoryStats::pssBytes},
    MemoryMetric{"Swap", &ProcessMemoryStats::swapBytes},
    MemoryMetric{"Virtual memory", &ProcessMemoryStats::virtualBytes},
};

struct MetricGroup {
    const char* title;
    const char* summary;
};

constexpr std::array otherGroups{
    MetricGroup{"Rendering", "Frame rate and frame time"},
    MetricGroup{"Processing", "FFT rate and IQ throughput"},
    MetricGroup{"Resources", "Managed RAM, reservations and worker memory"},
    MetricGroup{"Cache", "CPU and GPU budgets, hits, evictions and tiles"},
    MetricGroup{"Workers", "Worker occupancy and FFT contexts"},
    MetricGroup{"Tasks", "Queues, requests, deduplication and cancellation"},
    MetricGroup{"Prefetch", "Prefetch and level of detail"},
    MetricGroup{"Sources", "IQ sources, readers and ROI"},
    MetricGroup{"Export", "Export throughput, jobs and errors"},
    MetricGroup{"DSP", "DSP throughput, samples and jobs"},
    MetricGroup{"Lifecycle", "Shutdown phases and resource release"},
    MetricGroup{"Profiling", "Synchronization and lock timings"},
};

QString formatMemory(std::optional<std::uint64_t> bytes) {
    if (!bytes) {
        return QStringLiteral("Unavailable");
    }
    return QLocale().formattedDataSize(static_cast<qint64>(*bytes), 1, QLocale::DataSizeIecFormat);
}

} // namespace

PerformanceMonitorDock::PerformanceMonitorDock(QWidget* parent)
    : QDockWidget(QStringLiteral("Performance Monitor"), parent) {
    setAllowedAreas(Qt::RightDockWidgetArea);
    setFeatures(DockWidgetClosable | DockWidgetMovable | DockWidgetFloatable);

    auto* content = new QWidget(this);
    auto* layout = new QVBoxLayout(content);
    auto* tabs = new QTabWidget(content);
    tabs->setObjectName(QStringLiteral("performanceMonitorTabs"));
    tabs->setUsesScrollButtons(true);
    tabs->tabBar()->setExpanding(false);
    tabs->setElideMode(Qt::ElideNone);
    layout->addWidget(tabs, 1);

    tabs->addTab(createMemoryPage(tabs), QStringLiteral("Memory"));

    for (const auto& group : otherGroups) {
        auto* page = new QWidget(tabs);
        auto* pageLayout = new QVBoxLayout(page);
        auto* status = new QLabel(QString::fromLatin1(group.summary) + QStringLiteral("\nUnavailable"), page);
        status->setWordWrap(true);
        pageLayout->addWidget(status);
        pageLayout->addStretch();
        tabs->addTab(page, QString::fromLatin1(group.title));
    }

    auto* pin = new QCheckBox(QStringLiteral("Always on top"), content);
    pin->setObjectName(QStringLiteral("performanceMonitorAlwaysOnTop"));
    pin->setEnabled(false);
    layout->addWidget(pin);
    setWidget(content);

    connect(pin, &QCheckBox::toggled, this, [this](bool checked) {
        if (!isFloating()) {
            return;
        }
        const bool wasVisible = isVisible();
        const auto bounds = geometry();
        setWindowFlag(Qt::WindowStaysOnTopHint, checked);
        setGeometry(bounds);
        if (wasVisible) {
            show();
        }
    });
    connect(this, &QDockWidget::topLevelChanged, this, [pin](bool floating) {
        pin->setEnabled(floating);
        if (!floating) {
            pin->setChecked(false);
        }
    });

    sampler_.setMaxThreadCount(1);
    timer_.setInterval(500);
    timer_.setTimerType(Qt::PreciseTimer);
    connect(&timer_, &QTimer::timeout, this, &PerformanceMonitorDock::sampleMemory);
}

QWidget* PerformanceMonitorDock::createMemoryPage(QWidget* parent) {
    auto* memory = new QWidget(parent);
    auto* memoryPageLayout = new QVBoxLayout(memory);
    auto* summary = new QFormLayout;
    summary->setRowWrapPolicy(QFormLayout::WrapLongRows);
    memoryPageLayout->addLayout(summary);

    auto* detailsButton = new QToolButton(memory);
    detailsButton->setText(QStringLiteral("Details"));
    detailsButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    detailsButton->setArrowType(Qt::RightArrow);
    detailsButton->setCheckable(true);
    memoryPageLayout->addWidget(detailsButton, 0, Qt::AlignLeft);

    auto* details = new QWidget(memory);
    auto* detailsLayout = new QFormLayout(details);
    detailsLayout->setContentsMargins(0, 0, 0, 0);
    detailsLayout->setRowWrapPolicy(QFormLayout::WrapLongRows);
    memoryPageLayout->addWidget(details);
    memoryPageLayout->addStretch();
    details->hide();
    connect(detailsButton, &QToolButton::toggled, details, [detailsButton, details](bool expanded) {
        detailsButton->setArrowType(expanded ? Qt::DownArrow : Qt::RightArrow);
        details->setVisible(expanded);
    });
    static_assert(memoryMetrics.size() == std::tuple_size_v<decltype(memoryValues_)>);
    for (std::size_t index = 0; index < memoryMetrics.size(); ++index) {
        auto* form = index < 2 ? summary : detailsLayout;
        auto* owner = index < 2 ? memory : details;
        auto* value = new QLabel(QStringLiteral("Waiting for sample"), owner);
        value->setTextInteractionFlags(Qt::TextSelectableByMouse);
        memoryValues_[index] = value;
        form->addRow(QString::fromLatin1(memoryMetrics[index].label), value);
    }
    memoryValues_.front()->setObjectName(QStringLiteral("processResidentMemory"));
    return memory;
}

PerformanceMonitorDock::~PerformanceMonitorDock() {
    timer_.stop();
    sampler_.waitForDone();
}

void PerformanceMonitorDock::showEvent(QShowEvent* event) {
    QDockWidget::showEvent(event);
    timer_.start();
    sampleMemory();
}

void PerformanceMonitorDock::hideEvent(QHideEvent* event) {
    timer_.stop();
    QDockWidget::hideEvent(event);
}

void PerformanceMonitorDock::sampleMemory() {
    if (samplePending_ || (lastSample_.isValid() && lastSample_.elapsed() < timer_.interval())) {
        return;
    }
    lastSample_.start();
    samplePending_ = true;
    sampler_.start([this] {
        const auto snapshot = resources::readProcessMemoryStats();
        QMetaObject::invokeMethod(
            this,
            [this, snapshot] {
                samplePending_ = false;
                for (std::size_t index = 0; index < memoryMetrics.size(); ++index) {
                    memoryValues_[index]->setText(formatMemory(snapshot.*memoryMetrics[index].value));
                }
            },
            Qt::QueuedConnection);
    });
}

} // namespace iqscope::app
