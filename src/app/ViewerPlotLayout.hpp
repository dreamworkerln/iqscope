#pragma once

#include <QColor>
#include <QGridLayout>
#include <QLabel>
#include <QScrollBar>
#include <QStyle>
#include <QVBoxLayout>
#include <algorithm>

namespace iqscope::app {

[[nodiscard]] inline QRect viewerPlotRect(const QWidget& canvas) {
    // Use the same scale-label gutter for every tab, even before a source is open.
    const auto labels = canvas.fontMetrics().horizontalAdvance(QStringLiteral("−000000.0000 MHz"));
    return canvas.rect().adjusted(std::max(76, labels + 16), 12, -38, -46);
}

inline QVBoxLayout* addViewerPlotHeader(QVBoxLayout& page) {
    auto* header = new QWidget;
    header->setObjectName(QStringLiteral("viewerPlotHeader"));
    auto* rows = new QVBoxLayout(header);
    rows->setContentsMargins(0, 0, 0, 0);
    rows->setAlignment(Qt::AlignTop);
    page.addWidget(header);
    return rows;
}

struct ViewerPlotScrollbars {
    QScrollBar* time{};
    QScrollBar* frequency{};
};

inline void addViewerPlot(QVBoxLayout& page, QWidget& canvas, ViewerPlotScrollbars scrollbars = {}) {
    auto* grid = new QGridLayout;
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setSpacing(0);
    grid->setRowStretch(0, 1);
    grid->setColumnStretch(0, 1);
    grid->addWidget(&canvas, 0, 0);
    const auto extent = canvas.style()->pixelMetric(QStyle::PM_ScrollBarExtent, nullptr, &canvas);
    if (scrollbars.frequency) {
        scrollbars.frequency->setFixedWidth(extent);
        grid->addWidget(scrollbars.frequency, 0, 1);
    } else {
        grid->setColumnMinimumWidth(1, extent);
    }
    if (scrollbars.time) {
        scrollbars.time->setFixedHeight(extent);
        grid->addWidget(scrollbars.time, 1, 0);
    } else {
        grid->setRowMinimumHeight(1, extent);
    }
    page.addLayout(grid, 1);
}

inline const QColor meanPowerColor(83, 207, 240);
inline const QColor peakPowerColor(244, 179, 78);

inline QLabel* powerLegend(const QString& peakLabel) {
    return new QLabel(QStringLiteral("<span style='color:%1'>●</span> Mean power &nbsp; "
                                     "<span style='color:%2'>●</span> %3 &nbsp; (dBFS)")
                          .arg(meanPowerColor.name(), peakPowerColor.name(), peakLabel));
}

} // namespace iqscope::app
