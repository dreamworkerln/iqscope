#pragma once

#include <QPainter>
#include <QRectF>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <utility>

namespace iqscope::app {

enum class SelectionEdge : std::uint8_t { Left, Right };

inline constexpr double selectionDragThreshold = 4.0;

[[nodiscard]] inline std::optional<SelectionEdge> selectionEdgeAt(QPointF point, const QRectF& plot,
                                                                  std::pair<double, double> edges) {
    constexpr double hitRadius = 6.0;
    if (!plot.contains(point)) {
        return std::nullopt;
    }
    const auto hit = [&](double x) {
        return x >= plot.left() && x <= plot.right() && std::abs(point.x() - x) <= hitRadius;
    };
    if (hit(edges.first) && (!hit(edges.second) || point.x() - edges.first <= edges.second - point.x())) {
        return SelectionEdge::Left;
    }
    return hit(edges.second) ? std::optional{SelectionEdge::Right} : std::nullopt;
}

inline void drawSelectionDelta(QPainter& painter, const QRectF& plot, std::pair<double, double> edges,
                               const QString& value) {
    const auto label = QStringLiteral("Δ ") + value;
    const auto metrics = painter.fontMetrics();
    const auto width = static_cast<double>(metrics.horizontalAdvance(label) + 12);
    const auto center = (std::max(edges.first, plot.left()) + std::min(edges.second, plot.right())) / 2.0;
    const auto x = std::clamp(center - width / 2, plot.left(), std::max(plot.left(), plot.right() - width));
    const QRectF badge(x, plot.top() + 5, width, metrics.height() + 6);
    painter.fillRect(badge, QColor(21, 28, 38, 220));
    painter.setPen(QColor(83, 207, 240));
    painter.drawText(badge, Qt::AlignCenter, label);
}

inline void drawTimeRangeSelection(QPainter& painter, const QRectF& plot, std::pair<double, double> edges,
                                   double seconds) {
    const auto [first, end] = edges;
    const auto left = std::max(first, plot.left());
    const auto right = std::min(end, plot.right());
    if (left >= right) {
        return;
    }
    painter.fillRect(QRectF(left, plot.top(), right - left, plot.height()), QColor(83, 207, 240, 38));
    painter.setPen(QColor(83, 207, 240));
    for (const auto edge : {first, end}) {
        if (edge >= plot.left() && edge <= plot.right()) {
            painter.drawLine(QPointF(edge, plot.top()), QPointF(edge, plot.bottom()));
        }
    }
    drawSelectionDelta(painter, plot, edges, QString::number(seconds, 'f', 6) + QStringLiteral(" s"));
}

class PlotSelectionDrag {
  public:
    explicit PlotSelectionDrag(double x) : pressX_(x), fixedX_(x), movingX_(x) {}

    PlotSelectionDrag(double x, std::pair<double, double> edges, SelectionEdge edge)
        : pressX_(x), fixedX_(edge == SelectionEdge::Left ? edges.second : edges.first),
          movingX_(edge == SelectionEdge::Left ? edges.first : edges.second),
          pointerOffset_(movingX_ - x), edge_(edge) {}

    void move(double x, const QRectF& plot) {
        const auto lower = edge_ == SelectionEdge::Right ? std::clamp(fixedX_ + 1, plot.left(), plot.right())
                                                         : plot.left();
        const auto upper = edge_ == SelectionEdge::Left ? std::clamp(fixedX_ - 1, plot.left(), plot.right())
                                                        : plot.right();
        movingX_ = std::clamp(x + pointerOffset_, lower, upper);
        moved_ = moved_ || std::abs(x - pressX_) >= (edge_ ? 1.0 : selectionDragThreshold);
    }

    [[nodiscard]] std::pair<double, double> edges() const { return std::minmax(fixedX_, movingX_); }
    [[nodiscard]] bool moved() const { return moved_; }
    [[nodiscard]] std::optional<SelectionEdge> edge() const { return edge_; }

  private:
    double pressX_;
    double fixedX_;
    double movingX_;
    double pointerOffset_{};
    std::optional<SelectionEdge> edge_;
    bool moved_{};
};

} // namespace iqscope::app
