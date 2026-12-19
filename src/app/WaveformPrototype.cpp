#include "WaveformPrototype.hpp"

#include "iqscope/io/IqWaveform.hpp"

#include <QHBoxLayout>
#include <QHideEvent>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QResizeEvent>
#include <QShowEvent>
#include <QTimer>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>
#include <future>
#include <optional>
#include <span>

namespace iqscope::app {
namespace {

using Source = std::shared_ptr<const io::IIqDataSource>;
constexpr std::uint64_t minVisibleSamples = 16;
constexpr int maxColumns = 2048;

struct WaveformView {
    Source source;
    io::SampleRange range;
    std::size_t columns;
    bool operator==(const WaveformView&) const = default;
};

void drawChannel(QPainter& painter, const QRectF& area, io::SampleRange visible,
                 std::span<const io::WaveformPoint> points, io::WaveformExtrema io::WaveformPoint::*channel,
                 QColor color) {
    const auto scale = area.width() / static_cast<double>(visible.count());
    const auto xAt = [&](double sample) {
        return area.left() + (sample - static_cast<double>(visible.first.value)) * scale;
    };
    const auto yAt = [&](float amplitude) {
        return area.center().y() - std::clamp(static_cast<double>(amplitude), -1.0, 1.0) * area.height() / 2;
    };

    painter.save();
    painter.setClipRect(area);
    painter.setPen(QPen(color, 1.2));
    QPainterPath line;
    bool connected = false;
    for (const auto& point : points) {
        const auto bounds = point.*channel;
        if (!std::isfinite(bounds.minimum) || point.end.value <= visible.first.value ||
            point.first.value >= visible.end.value) {
            connected = false;
            continue;
        }
        const auto size = point.end.value - point.first.value;
        const auto x = xAt(static_cast<double>(point.first.value) + static_cast<double>(size - 1) / 2);
        if (size > 1) {
            connected = false;
            if (bounds.minimum == bounds.maximum) {
                painter.drawPoint(QPointF(x, yAt(bounds.minimum)));
            } else {
                painter.drawLine(QPointF(x, yAt(bounds.minimum)), QPointF(x, yAt(bounds.maximum)));
            }
            continue;
        }
        const QPointF value(x, yAt(bounds.minimum));
        if (connected) {
            line.lineTo(value);
        } else {
            line.moveTo(value);
        }
        painter.drawPoint(value);
        connected = true;
    }
    painter.drawPath(line);
    painter.restore();
}

void drawLane(QPainter& painter, const QRect& lane, const QPalette& palette, const QString& name) {
    painter.fillRect(lane, QColor(21, 28, 38));
    painter.setPen(QColor(160, 176, 195, 50));
    painter.drawLine(lane.left(), lane.center().y(), lane.right(), lane.center().y());
    for (int i = 1; i < 4; ++i) {
        const auto x = lane.left() + i * lane.width() / 4;
        painter.drawLine(x, lane.top(), x, lane.bottom());
    }
    painter.setPen(palette.text().color());
    painter.drawText(QRect(3, lane.top() - 3, lane.left() - 9, 18), Qt::AlignRight,
                     name + QStringLiteral("  +1"));
    painter.drawText(QRect(3, lane.bottom() - 14, lane.left() - 9, 18), Qt::AlignRight, QStringLiteral("−1"));
}

} // namespace

class WaveformCanvas final : public QWidget {
  public:
    explicit WaveformCanvas(QWidget* parent) : QWidget(parent) {
        setMinimumSize(320, 220);
        setFocusPolicy(Qt::StrongFocus);
        setAccessibleName(QStringLiteral("I/Q waveform plot"));
        setObjectName(QStringLiteral("waveformPlot"));
        poll_.setInterval(25);
        connect(&poll_, &QTimer::timeout, this, [this] { tick(); });
    }

    ~WaveformCanvas() override { beginShutdown(); }

    void setSource(Source source) {
        if (closing_ || source_ == source) {
            return;
        }
        stop_.request_stop();
        source_ = std::move(source);
        const auto snapshot = source_ ? source_->snapshot() : io::SourceSnapshot{};
        bounds_ = snapshot.available;
        visible_ = bounds_;
        sampleRate_ = snapshot.segments.empty() ? 0.0 : snapshot.segments.front().metadata.sampleRateHz;
        shown_.reset();
        points_.clear();
        requestView();
    }

    void reset() { setView(bounds_.first.value, bounds_.count()); }

    void zoom(double factor, double anchor) {
        if (bounds_.count() == 0) {
            return;
        }
        const auto minCount = std::min(minVisibleSamples, bounds_.count());
        const auto count = bounded(std::round(static_cast<long double>(visible_.count()) * factor), minCount,
                                   bounds_.count());
        const auto delta = static_cast<long double>(visible_.count()) - count;
        setView(bounded(static_cast<long double>(visible_.first.value) + delta * anchor, bounds_.first.value,
                        bounds_.end.value - count),
                count);
    }

    void beginShutdown() {
        closing_ = true;
        poll_.stop();
        stop_.request_stop();
    }

    [[nodiscard]] bool shutdownComplete() {
        return !worker_.valid() ||
               worker_.wait_for(std::chrono::seconds::zero()) == std::future_status::ready;
    }

    [[nodiscard]] bool viewReady() const { return shown_ && *shown_ == desired(); }

  protected:
    void showEvent(QShowEvent* event) override {
        QWidget::showEvent(event);
        requestView();
    }

    void hideEvent(QHideEvent* event) override {
        if (!worker_.valid()) {
            poll_.stop();
        }
        QWidget::hideEvent(event);
    }

    void resizeEvent(QResizeEvent* event) override {
        QWidget::resizeEvent(event);
        requestView();
    }

    void wheelEvent(QWheelEvent* event) override {
        const auto area = plot();
        if (!area.contains(event->position().toPoint()) || event->angleDelta().y() == 0) {
            QWidget::wheelEvent(event);
            return;
        }
        const auto anchor = (event->position().x() - area.left()) / area.width();
        zoom(std::pow(0.8, event->angleDelta().y() / 120.0), anchor);
        event->accept();
    }

    void mousePressEvent(QMouseEvent* event) override {
        if (event->button() == Qt::LeftButton && plot().contains(event->position().toPoint())) {
            setFocus(Qt::MouseFocusReason);
            dragOrigin_ = event->position().x();
            dragStart_ = visible_.first.value;
            setCursor(Qt::ClosedHandCursor);
            event->accept();
        }
    }

    void mouseMoveEvent(QMouseEvent* event) override {
        if (dragOrigin_) {
            const auto displacement = (*dragOrigin_ - event->position().x()) / plot().width();
            const auto offset = static_cast<long double>(visible_.count()) * displacement;
            pan(dragStart_, offset);
        }
    }

    void mouseReleaseEvent(QMouseEvent* event) override {
        if (event->button() == Qt::LeftButton && dragOrigin_) {
            dragOrigin_.reset();
            unsetCursor();
        }
    }

    void keyPressEvent(QKeyEvent* event) override {
        if (event->key() != Qt::Key_Left && event->key() != Qt::Key_Right) {
            QWidget::keyPressEvent(event);
            return;
        }
        const auto fraction = event->key() == Qt::Key_Left ? -0.2L : 0.2L;
        pan(visible_.first.value, fraction * visible_.count());
        event->accept();
    }

    void paintEvent(QPaintEvent*) override {
        QPainter painter(this);
        painter.fillRect(rect(), palette().window());
        const auto area = plot();
        const int half = (area.height() - 16) / 2;
        const QRect iLane(area.x(), area.y(), area.width(), half);
        const QRect qLane(area.x(), area.bottom() - half + 1, area.width(), half);
        drawLane(painter, iLane, palette(), QStringLiteral("I"));
        drawLane(painter, qLane, palette(), QStringLiteral("Q"));
        if (sampleRate_ > 0) {
            drawTimeAxis(painter, area);
        }
        if (visible_.count() != 0 && !points_.empty()) {
            drawChannel(painter, iLane, visible_, points_, &io::WaveformPoint::i, QColor(83, 207, 240));
            drawChannel(painter, qLane, visible_, points_, &io::WaveformPoint::q, QColor(244, 179, 78));
        }
        if (!viewReady()) {
            const auto status = failed_ && *failed_ == desired() ? QStringLiteral("Waveform unavailable")
                                                                 : QStringLiteral("Loading waveform…");
            painter.setPen(Qt::white);
            painter.drawText(iLane.adjusted(8, 8, -8, -8), Qt::AlignRight | Qt::AlignTop, status);
        }
    }

  private:
    QRect plot() const { return rect().adjusted(73, 12, -38, -46); }

    void drawTimeAxis(QPainter& painter, const QRect& area) const {
        for (int i = 0; i <= 4; ++i) {
            const auto x = area.left() + i * area.width() / 4;
            const auto time = (static_cast<double>(visible_.first.value) +
                               static_cast<double>(visible_.count()) * i / 4.0) /
                              sampleRate_;
            const auto precision = visible_.count() >= 48'000 ? 2 : visible_.count() >= 480 ? 4 : 6;
            painter.drawText(QRect(x - 34, area.bottom() + 5, 68, 18), Qt::AlignCenter,
                             QString::number(time, 'f', precision));
        }
        painter.drawText(QRect(area.left(), area.bottom() + 23, area.width(), 18), Qt::AlignCenter,
                         QStringLiteral("Time (s)"));
    }

    static std::uint64_t bounded(long double value, std::uint64_t first, std::uint64_t last) {
        return static_cast<std::uint64_t>(
            std::clamp(value, static_cast<long double>(first), static_cast<long double>(last)));
    }

    void pan(std::uint64_t start, long double offset) {
        const auto count = visible_.count();
        setView(bounded(static_cast<long double>(start) + std::round(offset), bounds_.first.value,
                        bounds_.end.value - count),
                count);
    }

    void setView(std::uint64_t start, std::uint64_t count) {
        const io::SampleRange next{{start}, {start + count}};
        if (next != visible_ && !closing_) {
            visible_ = next;
            requestView();
        }
    }

    WaveformView desired() const {
        return {source_, visible_, static_cast<std::size_t>(std::clamp(plot().width(), 1, maxColumns))};
    }

    void requestView() {
        if (closing_ || !isVisible() || !source_ || visible_.count() == 0) {
            return;
        }
        if (working_ && *working_ != desired()) {
            stop_.request_stop();
        }
        if (!poll_.isActive()) {
            poll_.start();
        }
        update();
    }

    void tick() {
        if (worker_.valid()) {
            if (worker_.wait_for(std::chrono::seconds::zero()) != std::future_status::ready) {
                return;
            }
            collect();
        }
        const auto target = desired();
        if (!isVisible() || closing_ || shown_ == target || failed_ == target) {
            poll_.stop();
            return;
        }

        stop_ = std::stop_source{};
        try {
            worker_ = std::async(std::launch::async, [target, stop = stop_.get_token()] {
                return io::readWaveform(*target.source, target.range, target.columns, stop);
            });
            working_ = target;
        } catch (const std::exception&) {
            failed_ = target;
            poll_.stop();
            update();
        }
    }

    void collect() {
        const auto wanted = working_ == desired() && !stop_.stop_requested();
        try {
            auto result = worker_.get();
            if (wanted) {
                if (auto* points = std::get_if<std::vector<io::WaveformPoint>>(&result)) {
                    points_ = std::move(*points);
                    shown_ = working_;
                } else {
                    failed_ = working_;
                }
            }
        } catch (const std::exception&) {
            if (wanted) {
                failed_ = working_;
            }
        }
        working_.reset();
        update();
    }

    Source source_;
    io::SampleRange bounds_{};
    io::SampleRange visible_{};
    double sampleRate_{};
    std::optional<WaveformView> working_;
    std::optional<WaveformView> shown_;
    std::optional<WaveformView> failed_;
    std::vector<io::WaveformPoint> points_;
    std::future<io::WaveformReadResult> worker_;
    std::stop_source stop_;
    QTimer poll_;
    std::optional<double> dragOrigin_;
    std::uint64_t dragStart_{};
    bool closing_{};
};

WaveformPrototype::WaveformPrototype(QWidget* parent) : QWidget(parent), canvas_(new WaveformCanvas(this)) {
    auto* layout = new QVBoxLayout(this);
    auto* tools = new QHBoxLayout;
    auto* zoomIn = new QPushButton(QStringLiteral("Zoom in"), this);
    zoomIn->setObjectName(QStringLiteral("waveformZoomIn"));
    auto* zoomOut = new QPushButton(QStringLiteral("Zoom out"), this);
    auto* fit = new QPushButton(QStringLiteral("Fit time"), this);
    tools->addStretch();
    tools->addWidget(zoomIn);
    tools->addWidget(zoomOut);
    tools->addWidget(fit);
    layout->addLayout(tools);
    layout->addWidget(canvas_, 1);

    connect(zoomIn, &QPushButton::clicked, canvas_, [this] { canvas_->zoom(0.5, 0.5); });
    connect(zoomOut, &QPushButton::clicked, canvas_, [this] { canvas_->zoom(2.0, 0.5); });
    connect(fit, &QPushButton::clicked, canvas_, [this] { canvas_->reset(); });
}

void WaveformPrototype::setSource(Source source) { canvas_->setSource(std::move(source)); }

void WaveformPrototype::beginShutdown() {
    setEnabled(false);
    canvas_->beginShutdown();
}

bool WaveformPrototype::shutdownComplete() { return canvas_->shutdownComplete(); }

bool WaveformPrototype::viewReady() const { return canvas_->viewReady(); }

} // namespace iqscope::app
