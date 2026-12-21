#pragma once

#include <QEvent>
#include <QMouseEvent>
#include <QTimer>
#include <QToolTip>
#include <QWidget>
#include <functional>
#include <utility>

namespace iqscope::app {

class PlotCursorHint final : public QObject {
  public:
    using TextAt = std::function<QString(QPointF)>;

    PlotCursorHint(QWidget& plot, TextAt textAt) : plot_(plot), textAt_(std::move(textAt)) {
        plot_.setMouseTracking(true);
        plot_.installEventFilter(this);
        timer_.setSingleShot(true);
        timer_.setTimerType(Qt::PreciseTimer);
        timer_.setInterval(hoverDelayMs);
        connect(&timer_, &QTimer::timeout, this, [this] {
            const auto text = textAt_(position_);
            if (!text.isEmpty() && plot_.isVisible()) {
                QToolTip::showText(plot_.mapToGlobal(position_.toPoint()), text, &plot_);
                shown_ = true;
            }
        });
    }

    void reset() {
        timer_.stop();
        if (shown_) {
            QToolTip::hideText();
            shown_ = false;
        }
    }

  protected:
    bool eventFilter(QObject*, QEvent* event) override {
        switch (event->type()) {
        case QEvent::MouseMove: {
            const auto* mouse = static_cast<QMouseEvent*>(event);
            reset();
            if (mouse->buttons() == Qt::NoButton) {
                position_ = mouse->position();
                timer_.start();
            }
            break;
        }
        case QEvent::Leave:
        case QEvent::Hide:
        case QEvent::MouseButtonPress:
        case QEvent::Wheel:
            reset();
            break;
        default:
            break;
        }
        return false;
    }

  private:
    static constexpr int hoverDelayMs = 300;
    QWidget& plot_;
    TextAt textAt_;
    QPointF position_;
    QTimer timer_;
    bool shown_{};
};

} // namespace iqscope::app
