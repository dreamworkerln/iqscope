#pragma once

#include <QRectF>
#include <algorithm>
#include <cmath>
#include <optional>
#include <utility>

namespace iqscope::app {

enum class SelectionEdge { Left, Right };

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
