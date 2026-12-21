#include "WaveformPrototype.hpp"
#include "PlotCursorHint.hpp"

#include "ViewerTimeScroll.hpp"
#include "ViewerTrace.hpp"
#include "WaveformTiles.hpp"

#include <QCheckBox>
#include <QHBoxLayout>
#include <QHideEvent>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QResizeEvent>
#include <QShowEvent>
#include <QTimer>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>
#include <optional>
#include <span>

namespace iqscope::app {
namespace {

using Source = std::shared_ptr<const io::IIqDataSource>;
constexpr std::uint64_t minVisibleSamples = 16;
constexpr int maxColumns = 2048;

void drawChannel(QPainter& painter, const QRectF& area, io::SampleRange visible,
                 std::span<const WaveformLease> tiles, io::WaveformExtrema io::WaveformPoint::*channel,
                 QColor color, bool connectLines) {
    const auto scale = area.width() / static_cast<double>(visible.count());
    const auto xAt = [&](double sample) {
        return area.left() + (sample - static_cast<double>(visible.first.value)) * scale;
    };
    const auto yAt = [&](float amplitude) {
        return area.center().y() - std::clamp(static_cast<double>(amplitude), -1.0, 1.0) * area.height() / 2;
    };

    painter.save();
    painter.setClipRect(area);
    painter.setPen(QPen(color, 0));
    ViewerTrace line;
    std::uint64_t previousEnd = 0;
    QPolygonF dots;
    QList<QLine> extrema;
    QPolygon extremaDots;
    QLine previousStroke;
    bool previousWasBucket = false;
    for (const auto& tile : tiles) {
        for (const auto& point : *tile) {
            const auto bounds = point.*channel;
            if (!std::isfinite(bounds.minimum) || point.end.value <= visible.first.value ||
                point.first.value >= visible.end.value) {
                line.gap();
                previousWasBucket = false;
                continue;
            }
            const auto size = point.end.value - point.first.value;
            const auto x = xAt(static_cast<double>(point.first.value) + static_cast<double>(size - 1) / 2);
            if (size > 1) {
                line.gap();
                const int column = qRound(x);
                const QLine stroke(column, qRound(yAt(bounds.maximum)), column, qRound(yAt(bounds.minimum)));
                if (connectLines && previousWasBucket && previousEnd == point.first.value) {
                    // Connect the closest points of the two extrema, including any overlap.
                    const int from = std::clamp(stroke.y1(), previousStroke.y1(), previousStroke.y2());
                    const int to = std::clamp(from, stroke.y1(), stroke.y2());
                    extrema.append(QLine(previousStroke.x1(), from, column, to));
                }
                if (stroke.isNull()) {
                    extremaDots.append(stroke.p1());
                } else {
                    extrema.append(stroke);
                }
                previousStroke = stroke;
                previousWasBucket = true;
                previousEnd = point.end.value;
                continue;
            }
            previousWasBucket = false;
            const QPointF value(x, yAt(bounds.minimum));
            if (connectLines) {
                line.append(value, previousEnd == point.first.value);
            }
            if (!connectLines || scale >= 3.0) {
                dots.append(value);
            }
            previousEnd = point.end.value;
        }
    }
    painter.drawLines(extrema);
    painter.drawPoints(extremaDots);
    painter.drawPoints(dots);
    painter.drawPath(line.path());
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
    WaveformCanvas(QWidget* parent, std::shared_ptr<ViewerCompute> compute)
        : QWidget(parent), tiles_(std::move(compute)), timeScroll_(new QScrollBar(Qt::Horizontal, parent)),
          cursorHint_(*this, [this](QPointF point) { return cursorText(point); }) {
        setMinimumSize(320, 220);
        setFocusPolicy(Qt::StrongFocus);
        setAccessibleName(QStringLiteral("I/Q waveform plot"));
        setObjectName(QStringLiteral("waveformPlot"));
        timeScroll_->setObjectName(QStringLiteral("waveformTimeScroll"));
        timeScroll_->setAccessibleName(QStringLiteral("I/Q waveform time scroll"));
        connect(timeScroll_, &QScrollBar::valueChanged, this, [this](int value) {
            const auto bounds = viewBounds();
            const auto count = std::min(bounds.count(), visible_.count());
            const auto offset = timeScrollOffset(value, timeScroll_->maximum(), bounds.count() - count);
            setView(bounds.first.value + offset, count);
        });
        syncTimeScroll();
        poll_.setInterval(16);
        connect(&poll_, &QTimer::timeout, this, [this] { tick(); });
    }

    ~WaveformCanvas() override { beginShutdown(); }

    void setSource(Source source, bool live) {
        if (closing_ || source_ == source) {
            return;
        }
        source_ = std::move(source);
        const auto snapshot = source_ ? source_->snapshot() : io::SourceSnapshot{};
        bounds_ = snapshot.available;
        selection_.reset();
        live_ = live;
        displayedRange_ = {};
        cursorHint_.reset();
        followingLive_ = live;
        historyExpired_ = false;
        liveSamples_ = defaultLiveSamples;
        visible_ = live_ ? io::SampleRange{} : bounds_;
        syncTimeScroll();
        sampleRate_ = snapshot.segments.empty() ? 0.0 : snapshot.segments.front().metadata.sampleRateHz;
        tiles_.setSource(source_, bounds_);
        requestView();
    }

    void refreshLive(const io::SourceSnapshot& snapshot, bool follow) {
        if (!live_ || !source_ || snapshot.segments.empty()) {
            return;
        }
        const bool keepPending = followingLive_ && follow && !snapshot.completed && isVisible() &&
                                 visible_.count() != 0 && visible_.first.value >= snapshot.available.first.value &&
                                 !tiles_.ready() && !tiles_.failed() && tiles_.active();
        followingLive_ = follow;
        if (keepPending) {
            // Finish visible jobs against the same bounds that produced their tile keys.
            // The next update can jump directly to the latest published range.
            return;
        }
        bounds_ = snapshot.available;
        sampleRate_ = snapshot.segments.front().metadata.sampleRateHz;
        tiles_.updateAvailability(snapshot);
        if (selection_) {
            if (viewBounds().count() == 0) {
                historyExpired_ = true;
                update();
            } else if (visible_.first.value < bounds_.first.value || historyExpired_) {
                setView(visible_.first.value, visible_.count());
            }
        } else if (follow || visible_.count() == 0) {
            const auto count = std::min(liveSamples_, bounds_.count());
            setView(bounds_.end.value - count, count);
        } else if (visible_.first.value < bounds_.first.value) {
            historyExpired_ = true;
            update();
        }
        syncTimeScroll();
        requestView();
    }

    void setTimeSelection(std::optional<io::SampleRange> range) {
        selection_ = range;
        const auto bounds = viewBounds();
        if (selection_ && bounds.count() == 0) {
            historyExpired_ = true;
            update();
        } else if (selection_) {
            setView(bounds.first.value, bounds.count());
        } else if (historyExpired_) {
            setView(visible_.first.value, visible_.count());
        }
        syncTimeScroll();
    }

    void setAtomicUpdates(bool enabled) {
        atomicUpdates_ = enabled;
        tiles_.setAtomicUpdates(enabled);
        update();
    }

    void setPrefetchEnabled(bool enabled) {
        tiles_.setPrefetchEnabled(enabled);
        if (!closing_ && isVisible()) {
            poll_.start();
        }
    }

    void setConnectedLines(bool enabled) {
        connectedLines_ = enabled;
        update();
    }

    [[nodiscard]] QScrollBar* timeScroll() const { return timeScroll_; }

    void reset() {
        if (selection_) {
            const auto bounds = viewBounds();
            setView(bounds.first.value, bounds.count());
        } else if (live_) {
            liveSamples_ = defaultLiveSamples;
            const auto count = std::min(liveSamples_, bounds_.count());
            setView(bounds_.end.value - count, count);
        } else {
            setView(bounds_.first.value, bounds_.count());
        }
    }

    void zoom(double factor, double anchor) {
        const auto bounds = viewBounds();
        if (bounds.count() == 0) {
            return;
        }
        const auto maxCount = live_ && !selection_ ? std::min(bounds.count(), std::uint64_t{262'144})
                                                     : bounds.count();
        const auto minCount = std::min(minVisibleSamples, maxCount);
        const auto count = bounded(std::round(static_cast<long double>(visible_.count()) * factor), minCount,
                                   maxCount);
        if (live_ && !selection_) liveSamples_ = count;
        const auto delta = static_cast<long double>(visible_.count()) - count;
        setView(bounded(static_cast<long double>(visible_.first.value) + delta * anchor, bounds.first.value,
                        bounds.end.value - count),
                count);
    }

    void beginShutdown() {
        closing_ = true;
        poll_.stop();
        tiles_.beginShutdown();
    }

    [[nodiscard]] bool shutdownComplete() { return tiles_.shutdownComplete(); }
    [[nodiscard]] bool viewReady() const { return !historyExpired_ && tiles_.ready(); }
    [[nodiscard]] io::SampleRange visibleRange() const { return visible_; }

  protected:
    void showEvent(QShowEvent* event) override {
        QWidget::showEvent(event);
        requestView();
    }

    void hideEvent(QHideEvent* event) override {
        poll_.stop();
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
        const auto [iLane, qLane] = lanes(area);
        drawLane(painter, iLane, palette(), QStringLiteral("I"));
        drawLane(painter, qLane, palette(), QStringLiteral("Q"));
        const bool waitingForLiveFrame = atomicUpdates_ && followingLive_ && !viewReady();
        const auto* held = waitingForLiveFrame ? tiles_.completeFrame() : nullptr;
        const auto viewport = held ? held->viewport : visible_;
        displayedRange_ = historyExpired_ ? io::SampleRange{} : viewport;
        auto points = waitingForLiveFrame ? std::span<const WaveformLease>{} : tiles_.leases();
        if (held) {
            points = held->tiles;
        }
        if (sampleRate_ > 0) {
            drawTimeAxis(painter, area, viewport);
        }
        if (!historyExpired_ && viewport.count() != 0 && !points.empty()) {
            drawChannel(painter, iLane, viewport, points, &io::WaveformPoint::i, QColor(83, 207, 240),
                        connectedLines_);
            drawChannel(painter, qLane, viewport, points, &io::WaveformPoint::q, QColor(244, 179, 78),
                        connectedLines_);
        }
        if (!viewReady() && (!held || tiles_.failed() || historyExpired_)) {
            auto status = QStringLiteral("Loading waveform…");
            if (historyExpired_) {
                status = QStringLiteral("Selected history has expired");
            } else if (tiles_.failed()) {
                status = QStringLiteral("Waveform unavailable");
            } else if (tiles_.showingPreview()) {
                status = QStringLiteral("Preparing view…");
            }
            painter.setPen(Qt::white);
            painter.drawText(iLane.adjusted(8, 8, -8, -8), Qt::AlignRight | Qt::AlignTop, status);
        }
    }

  private:
    QRect plot() const { return rect().adjusted(73, 12, -38, -46); }

    static std::pair<QRect, QRect> lanes(const QRect& area) {
        const int half = (area.height() - 16) / 2;
        return {{area.x(), area.y(), area.width(), half},
                {area.x(), area.bottom() - half + 1, area.width(), half}};
    }

    double timeAt(io::SampleRange viewport, double fraction) const {
        return (static_cast<double>(viewport.first.value) + static_cast<double>(viewport.count()) * fraction) /
               sampleRate_;
    }

    QString cursorText(QPointF point) const {
        if (displayedRange_.count() == 0 || sampleRate_ <= 0.0) {
            return {};
        }
        const auto [iLane, qLane] = lanes(plot());
        const auto lane = QRectF(iLane).contains(point) ? iLane : qLane;
        if (!QRectF(lane).contains(point)) {
            return {};
        }
        const auto seconds = timeAt(displayedRange_, (point.x() - lane.left()) / lane.width());
        const auto amplitude = 1.0 - 2.0 * (point.y() - lane.top()) / lane.height();
        return QStringLiteral("%1 s; %2 FS").arg(QString::number(seconds, 'f', 6),
                                                   QString::number(amplitude, 'f', 3));
    }

    void drawTimeAxis(QPainter& painter, const QRect& area, io::SampleRange viewport) const {
        for (int i = 0; i <= 4; ++i) {
            const auto x = area.left() + i * area.width() / 4;
            const auto time = timeAt(viewport, i / 4.0);
            const auto duration = static_cast<double>(viewport.count()) / sampleRate_;
            const auto precision = duration >= 1.0 ? 2 : duration >= 0.01 ? 4 : 6;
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

    io::SampleRange viewBounds() const {
        if (!selection_) {
            return bounds_;
        }
        const auto first = std::max(bounds_.first.value, selection_->first.value);
        return {{first}, {std::max(first, std::min(bounds_.end.value, selection_->end.value))}};
    }

    void pan(std::uint64_t start, long double offset) {
        const auto bounds = viewBounds();
        const auto count = std::min(visible_.count(), bounds.count());
        setView(bounded(static_cast<long double>(start) + std::round(offset), bounds.first.value,
                        bounds.end.value - count),
                count);
    }

    void syncTimeScroll() {
        const auto bounds = viewBounds();
        const auto first = std::max(visible_.first.value, bounds.first.value);
        updateTimeScroll(*timeScroll_, bounds.count(), first - bounds.first.value, visible_.count());
    }

    void setView(std::uint64_t start, std::uint64_t count) {
        const auto bounds = viewBounds();
        count = std::min(count, bounds.count());
        if (count == 0) {
            return;
        }
        start = std::clamp(start, bounds.first.value, bounds.end.value - count);
        const io::SampleRange next{{start}, {start + count}};
        if ((next != visible_ || historyExpired_) && !closing_) {
            historyExpired_ = false;
            visible_ = next;
            syncTimeScroll();
            requestView();
        }
    }

    void requestView() {
        if (closing_ || !isVisible() || !source_ || visible_.count() == 0 || historyExpired_) {
            return;
        }
        const auto columns = static_cast<std::size_t>(std::clamp(plot().width(), 1, maxColumns));
        tiles_.setViewport(visible_, columns);
        if (!poll_.isActive()) {
            poll_.start();
        }
        update();
    }

    void tick() {
        if (tiles_.advance()) {
            update();
        }
        if (!tiles_.active()) {
            poll_.stop();
        }
    }

    Source source_;
    io::SampleRange bounds_{};
    std::optional<io::SampleRange> selection_;
    io::SampleRange visible_{};
    static constexpr std::uint64_t defaultLiveSamples = 65'536;
    std::uint64_t liveSamples_ = defaultLiveSamples;
    bool live_{};
    bool followingLive_{};
    bool atomicUpdates_ = true;
    bool historyExpired_{};
    double sampleRate_{};
    WaveformTiles tiles_;
    QScrollBar* timeScroll_;
    QTimer poll_;
    std::optional<double> dragOrigin_;
    std::uint64_t dragStart_{};
    bool closing_{};
    bool connectedLines_ = true;
    io::SampleRange displayedRange_{};
    PlotCursorHint cursorHint_;
};

WaveformPrototype::WaveformPrototype(QWidget* parent, std::shared_ptr<ViewerCompute> compute)
    : QWidget(parent), canvas_(new WaveformCanvas(this, std::move(compute))) {
    auto* layout = new QVBoxLayout(this);
    auto* tools = new QHBoxLayout;
    auto* zoomIn = new QPushButton(QStringLiteral("Zoom in"), this);
    zoomIn->setObjectName(QStringLiteral("waveformZoomIn"));
    zoomIn->setToolTip(QStringLiteral("Show a shorter time interval."));
    auto* zoomOut = new QPushButton(QStringLiteral("Zoom out"), this);
    zoomOut->setToolTip(QStringLiteral("Show a longer time interval."));
    auto* fit = new QPushButton(QStringLiteral("Fit time"), this);
    fit->setToolTip(QStringLiteral("Show the entire selected time interval."));
    const auto option = [&](const QString& name, const QString& id, const QString& hint, auto setter) {
        auto* check = new QCheckBox(name, this);
        check->setObjectName(id);
        check->setToolTip(hint);
        check->setChecked(true);
        tools->addWidget(check);
        connect(check, &QCheckBox::toggled, canvas_, setter);
    };
    option(QStringLiteral("Atomic updates"), QStringLiteral("waveformAtomicUpdates"),
           QStringLiteral("Show the new view when its visible tiles are ready."),
           &WaveformCanvas::setAtomicUpdates);
    option(QStringLiteral("Prefetch ±50%"), QStringLiteral("waveformPrefetch"),
           QStringLiteral("Prepare nearby tiles on both sides at lower priority."),
           &WaveformCanvas::setPrefetchEnabled);
    option(QStringLiteral("Connect lines"), QStringLiteral("waveformConnectLines"),
           QStringLiteral("Connect adjacent samples or min/max strokes."),
           &WaveformCanvas::setConnectedLines);
    tools->addStretch();
    tools->addWidget(zoomIn);
    tools->addWidget(zoomOut);
    tools->addWidget(fit);
    layout->addLayout(tools);
    layout->addWidget(canvas_, 1);
    layout->addWidget(canvas_->timeScroll());

    connect(zoomIn, &QPushButton::clicked, canvas_, [this] { canvas_->zoom(0.5, 0.5); });
    connect(zoomOut, &QPushButton::clicked, canvas_, [this] { canvas_->zoom(2.0, 0.5); });
    connect(fit, &QPushButton::clicked, canvas_, [this] { canvas_->reset(); });
}

void WaveformPrototype::setSource(Source source, bool live) { canvas_->setSource(std::move(source), live); }

void WaveformPrototype::refreshLive(const io::SourceSnapshot& snapshot, bool follow) {
    canvas_->refreshLive(snapshot, follow);
}

void WaveformPrototype::setTimeSelection(std::optional<io::SampleRange> range) {
    canvas_->setTimeSelection(range);
}

void WaveformPrototype::beginShutdown() {
    setEnabled(false);
    canvas_->beginShutdown();
}

bool WaveformPrototype::shutdownComplete() { return canvas_->shutdownComplete(); }

bool WaveformPrototype::viewReady() const { return canvas_->viewReady(); }

io::SampleRange WaveformPrototype::visibleRange() const { return canvas_->visibleRange(); }

} // namespace iqscope::app
