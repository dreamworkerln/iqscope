#pragma once

#include <QPainterPath>

namespace iqscope::app {

// A line whose runs terminate at missing samples or discontinuous coordinates.
class ViewerTrace {
  public:
    void append(QPointF point, bool adjacent = true) {
        if (connected_ && adjacent) {
            path_.lineTo(point);
        } else {
            path_.moveTo(point);
        }
        connected_ = true;
    }

    void gap() { connected_ = false; }

    [[nodiscard]] const QPainterPath& path() const noexcept { return path_; }

  private:
    QPainterPath path_;
    bool connected_ = false;
};

} // namespace iqscope::app
