#pragma once

#include <QEvent>
#include <QMouseEvent>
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
    }

    void reset() {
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
            const auto text = mouse->buttons() == Qt::NoButton ? textAt_(mouse->position()) : QString{};
            if (text.isEmpty()) {
                reset();
            } else if (plot_.isVisible()) {
                QToolTip::showText(mouse->globalPosition().toPoint(), text, &plot_);
                shown_ = true;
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
    QWidget& plot_;
    TextAt textAt_;
    bool shown_{};
};

} // namespace iqscope::app
