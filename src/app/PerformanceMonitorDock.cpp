#include "PerformanceMonitorDock.hpp"

#include "BenchmarkRunner.hpp"
#include "SpectrogramPrototype.hpp"

#include "iqscope/resources/ProcessMemoryStats.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QLabel>
#include <QLocale>
#include <QMetaObject>
#include <QTabBar>
#include <QTabWidget>
#include <QTimer>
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
    MetricGroup{"Sources", "IQ sources, readers and ROI"},
    MetricGroup{"Export", "Export throughput, jobs and errors"},
    MetricGroup{"DSP", "DSP throughput, samples and jobs"},
    MetricGroup{"Lifecycle", "Shutdown phases and resource release"},
    MetricGroup{"Profiling", "Synchronization and lock timings"},
};

template <std::size_t N>
QWidget* createMetricsPage(QWidget* parent, const std::array<const char*, N>& names,
                           std::array<QLabel*, N>& values) {
    auto* page = new QWidget(parent);
    auto* layout = new QVBoxLayout(page);
    auto* form = new QFormLayout;
    form->setRowWrapPolicy(QFormLayout::WrapLongRows);
    layout->addLayout(form);
    layout->addStretch();
    for (std::size_t index = 0; index < names.size(); ++index) {
        auto* value = new QLabel(page);
        value->setWordWrap(true);
        value->setTextInteractionFlags(Qt::TextSelectableByMouse);
        values[index] = value;
        form->addRow(QString::fromLatin1(names[index]), value);
    }
    return page;
}

QString formatMs(qint64 ns) {
    return QLocale().toString(static_cast<double>(ns) / 1e6, 'f', 2) + QStringLiteral(" ms");
}

QString formatMemory(std::optional<std::uint64_t> bytes) {
    if (!bytes) {
        return QStringLiteral("Unavailable");
    }
    return QLocale().formattedDataSize(static_cast<qint64>(*bytes), 1, QLocale::DataSizeIecFormat);
}

} // namespace

PerformanceMonitorDock::PerformanceMonitorDock(QWidget* parent, BenchmarkDiagnostics& diagnostics,
                                               SpectrogramPrototype& viewer)
    : QDockWidget(QStringLiteral("Performance Monitor"), parent), diagnostics_(diagnostics), viewer_(viewer) {
    setAllowedAreas(Qt::RightDockWidgetArea);
    setFeatures(DockWidgetClosable | DockWidgetMovable | DockWidgetFloatable);

    auto* content = new QWidget(this);
    auto* layout = new QVBoxLayout(content);
    source_ = new QComboBox(content);
    source_->setAccessibleName(QStringLiteral("STFT metrics source"));
    source_->addItems({QStringLiteral("Spectrogram"), QStringLiteral("Quick Benchmark")});
    source_->hide();
    layout->addWidget(source_);
    connect(source_, &QComboBox::currentIndexChanged, this, [this] { refreshDiagnostics(); });
    auto* tabs = new QTabWidget(content);
    tabs->setObjectName(QStringLiteral("performanceMonitorTabs"));
    tabs->setUsesScrollButtons(true);
    tabs->tabBar()->setExpanding(false);
    tabs->setElideMode(Qt::ElideNone);
    layout->addWidget(tabs, 1);

    tabs->addTab(createMemoryPage(tabs), QStringLiteral("Memory"));

    tabs->addTab(
        createMetricsPage(tabs,
                          std::array{"Source", "Queued P0 / P1 / P2 / P3", "Running / worker limit",
                                     "Ready for dispatch", "Waiting for memory", "Waiting for FFT context",
                                     "Peak queue size", "Completed / cancelled / failed"},
                          schedulerValues_),
        QStringLiteral("Scheduler"));
    tabs->addTab(createMetricsPage(tabs,
                                   std::array{"Source", "Submitted / completed", "Used / pending evaluation",
                                              "Cancelled / dropped", "Sparse Preview coverage",
                                              "Sparse Preview tile ready", "Exact LOD tile ready",
                                              "Evicted before use"},
                                   prefetchValues_),
                 QStringLiteral("Prefetch / LOD"));
    connect(tabs, &QTabWidget::currentChanged, source_, [this, tabs](int index) {
        const auto name = tabs->tabText(index);
        source_->setVisible(name == QStringLiteral("Scheduler") || name == QStringLiteral("Prefetch / LOD"));
    });
    refreshDiagnostics();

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
    connect(&timer_, &QTimer::timeout, this, &PerformanceMonitorDock::refreshDiagnostics);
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

void PerformanceMonitorDock::beginShutdown() {
    closing_ = true;
    timer_.stop();
}

bool PerformanceMonitorDock::shutdownComplete() { return !samplePending_ && sampler_.waitForDone(0); }

void PerformanceMonitorDock::showEvent(QShowEvent* event) {
    QDockWidget::showEvent(event);
    if (closing_) {
        return;
    }
    timer_.start();
    sampleMemory();
    refreshDiagnostics();
}

void PerformanceMonitorDock::hideEvent(QHideEvent* event) {
    timer_.stop();
    QDockWidget::hideEvent(event);
}

void PerformanceMonitorDock::refreshDiagnostics() {
    std::optional<SchedulerSnapshot> scheduler;
    std::optional<StftPrefetchSnapshot> prefetch;
    std::optional<BenchmarkBatch> exact;
    std::optional<BenchmarkBatch> preview;
    bool running;
    qint64 observed;
    qint64 available;
    {
        const std::scoped_lock lock(diagnostics_.mutex);
        scheduler = diagnostics_.scheduler;
        prefetch = diagnostics_.prefetch;
        exact = diagnostics_.exact;
        preview = diagnostics_.preview;
        running = diagnostics_.running;
        observed = diagnostics_.observedFrames;
        available = diagnostics_.availableFrames;
    }

    const auto viewerSource = source_->currentIndex() == 0;
    if (viewerSource) {
        const auto live = viewer_.snapshot();
        scheduler = live.scheduler;
        prefetch = live.prefetch;
#ifdef IQSCOPE_PROFILING
        exact = live.firstExactNs ? std::optional<BenchmarkBatch>{{1, *live.firstExactNs}} : std::nullopt;
        preview =
            live.firstPreviewNs ? std::optional<BenchmarkBatch>{{1, *live.firstPreviewNs}} : std::nullopt;
#else
        exact.reset();
        preview.reset();
#endif
        observed = live.observedFrames;
        available = live.availableFrames;
    }

    const auto unavailable = QStringLiteral("—");
    const auto source = [&](bool hasSample, const QString& scenario) {
        if (viewerSource) {
            return QStringLiteral("Spectrogram · current view");
        }
        if (hasSample) {
            return running ? QStringLiteral("Quick Benchmark · running")
                           : QStringLiteral("Last Quick Benchmark sample");
        }
        return QStringLiteral("Run Quick Benchmark · %1").arg(scenario);
    };
    const auto setValues = [](const auto& labels, const auto& text) {
        for (std::size_t index = 0; index < labels.size(); ++index) {
            labels[index]->setText(text[index]);
        }
    };
    const auto format = [](auto value) { return QLocale().toString(static_cast<qulonglong>(value)); };
    std::array<QString, 8> taskText;
    taskText.fill(unavailable);
    taskText[0] = source(scheduler.has_value(), QStringLiteral("Scheduled STFT Tiles"));
    if (scheduler) {
        const auto& scan = *scheduler;
        taskText[1] = QStringLiteral("%1 / %2 / %3 / %4")
                          .arg(format(scan.queued[0]), format(scan.queued[1]), format(scan.queued[2]),
                               format(scan.queued[3]));
        taskText[2] = QStringLiteral("%1 / %2").arg(format(scan.running), format(scan.capacity));
        taskText[3] = format(scan.ready);
        taskText[4] = format(scan.waitingForMemory);
        taskText[5] = format(scan.waitingForContext);
        taskText[6] = format(scan.peakQueued);
        taskText[7] = QStringLiteral("%1 / %2 / %3")
                          .arg(format(scan.completed), format(scan.cancelled), format(scan.failed));
    }
    setValues(schedulerValues_, taskText);

    std::array<QString, 8> lodText;
    lodText.fill(unavailable);
    lodText[0] = source(prefetch || preview || exact, QStringLiteral("STFT Prefetch & LOD"));
    if (prefetch) {
        lodText[1] = QStringLiteral("%1 / %2").arg(format(prefetch->submitted), format(prefetch->completed));
        lodText[2] =
            QStringLiteral("%1 / %2").arg(format(prefetch->used), format(prefetch->pendingEvaluation));
        lodText[7] = format(prefetch->evictedUnused);
        lodText[3] = QStringLiteral("%1 / %2").arg(format(prefetch->cancelled), format(prefetch->dropped));
    }
    if (available > 0) {
        lodText[4] = QStringLiteral("%1 / %2 frames").arg(format(observed), format(available));
    }
#ifndef IQSCOPE_PROFILING
    if (viewerSource) {
        lodText[5] = lodText[6] = QStringLiteral("Requires profile build");
    }
#endif
    if (preview) {
        lodText[5] = formatMs(preview->elapsedNs);
    }
    if (exact) {
        lodText[6] = formatMs(exact->elapsedNs);
    }
    setValues(prefetchValues_, lodText);
}

void PerformanceMonitorDock::sampleMemory() {
    if (closing_ || samplePending_ || (lastSample_.isValid() && lastSample_.elapsed() < timer_.interval())) {
        return;
    }
    lastSample_.start();
    samplePending_ = true;
    sampler_.start([this] {
        const auto snapshot = resources::readProcessMemoryStats();
        QTimer::singleShot(0, this, [this, snapshot] {
            samplePending_ = false;
            for (std::size_t index = 0; index < memoryMetrics.size(); ++index) {
                memoryValues_[index]->setText(formatMemory(snapshot.*memoryMetrics[index].value));
            }
        });
    });
}

} // namespace iqscope::app
