#pragma once

#include <QAbstractButton>
#include <QEvent>
#include <QPointer>
#include <QTimer>
#include <QToolTip>

namespace iqscope::app {

class ViewerControlHints final : public QObject {
  public:
    explicit ViewerControlHints(QWidget* workspace) : QObject(workspace) {
        timer_.setSingleShot(true);
        timer_.setTimerType(Qt::PreciseTimer);
        timer_.setInterval(500);
        connect(&timer_, &QTimer::timeout, this, [this] {
            if (hovered_ && hovered_->isVisible()) {
                const QPoint anchor(hovered_->width() / 2, hovered_->height());
                QToolTip::showText(hovered_->mapToGlobal(anchor), hovered_->toolTip(), hovered_);
            }
        });
        for (auto* button : workspace->findChildren<QAbstractButton*>()) {
            if (!button->toolTip().isEmpty()) {
                button->installEventFilter(this);
            }
        }
    }

  protected:
    bool eventFilter(QObject* object, QEvent* event) override {
        switch (event->type()) {
        case QEvent::Enter:
            clear();
            hovered_ = static_cast<QAbstractButton*>(object);
            timer_.start();
            break;
        case QEvent::Leave:
        case QEvent::Hide:
        case QEvent::MouseButtonPress:
            if (object == hovered_) {
                clear();
            }
            break;
        case QEvent::ToolTip:
            return true;
        default:
            break;
        }
        return false;
    }

  private:
    void clear() {
        timer_.stop();
        if (hovered_) {
            QToolTip::hideText();
            hovered_.clear();
        }
    }

    QTimer timer_;
    QPointer<QAbstractButton> hovered_;
};

} // namespace iqscope::app
