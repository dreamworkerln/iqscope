#include "WaveformPrototype.hpp"
#include "ViewerPlotLayout.hpp"
#include "PlotCursorHint.hpp"
#include "PlotSelectionDrag.hpp"

#include "ViewerTimeScroll.hpp"
#include "ViewerTrace.hpp"
#include "WaveformTiles.hpp"

#include <QCheckBox>
#include <QHBoxLayout>
#include <QHideEvent>
#include <QKeyEvent>
#include <QLabel>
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
#include <limits>
#include <optional>
#include <span>

namespace iqscope::app {
namespace {

using Source = std::shared_ptr<const io::IIqDataSource>;
constexpr std::uint64_t minVisibleSamples = 16;
constexpr int maxColumns = 2048;
constexpr double lowPowerDb = -120.0;
constexpr double highPowerDb = 20.0;

double powerY(const QRect& area, double db) {
    return area.bottom() - (std::clamp(db, lowPowerDb, highPowerDb) - lowPowerDb) /
                               (highPowerDb - lowPowerDb) * (area.height() - 1);
}

void drawPower(QPainter& painter, const QRect& area, io::SampleRange viewport,
               std::span<const WaveformLease> tiles, bool connectLines) {
    painter.save();
    painter.setClipRect(area);
    ViewerTrace meanTrace;
    ViewerTrace peakTrace;
    QPolygonF meanPoints;
    QPolygonF peakPoints;
    std::uint64_t previousEnd = 0;
    const auto scale = area.width() / static_cast<double>(viewport.count());
    const auto yAt = [&](double power) {
        return powerY(area, power > 0.0 ? 10.0 * std::log10(power) : lowPowerDb);
    };
    for (const auto& tile : tiles) {
        for (const auto& point : *tile) {
            if (point.powerSampleCount == 0 || point.end.value <= viewport.first.value ||
                point.first.value >= viewport.end.value) {
                meanTrace.gap();
                peakTrace.gap();
                continue;
            }
            const auto first = std::max(point.first.value, viewport.first.value);
            const auto end = std::min(point.end.value, viewport.end.value);
            const auto center =
                static_cast<double>(first - viewport.first.value) + static_cast<double>(end - first) / 2.0;
            const auto x = area.left() + center * scale;
            const QPointF mean(x, yAt(point.powerSum / static_cast<double>(point.powerSampleCount)));
            const QPointF peak(x, yAt(point.peakPower));
            meanTrace.append(mean, previousEnd == point.first.value);
            peakTrace.append(peak, previousEnd == point.first.value);
            meanPoints.append(mean);
            peakPoints.append(peak);
            previousEnd = point.end.value;
        }
    }
    painter.setPen(QPen(peakPowerColor, 0));
    painter.drawPoints(peakPoints);
    if (connectLines) {
        painter.drawPath(peakTrace.path());
    }
    painter.setPen(QPen(meanPowerColor, 0));
    painter.drawPoints(meanPoints);
    if (connectLines) {
        painter.drawPath(meanTrace.path());
    }
    painter.restore();
}

void drawPowerAxis(QPainter& painter, const QRect& area, const QPalette& palette) {
    painter.fillRect(area, QColor(21, 28, 38));
    for (int db = static_cast<int>(lowPowerDb); db <= highPowerDb; db += 20) {
        const auto y = qRound(powerY(area, db));
        painter.setPen(QColor(160, 176, 195, 50));
        painter.drawLine(area.left(), y, area.right(), y);
        painter.setPen(palette.text().color());
        painter.drawText(QRect(3, y - 9, area.left() - 9, 18), Qt::AlignRight | Qt::AlignVCenter,
                         QString::number(db));
    }
}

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
    WaveformCanvas(QWidget* parent, std::shared_ptr<ViewerCompute> compute,
                   WaveformPrototype::Display display)
        : QWidget(parent), powerView_(display == WaveformPrototype::Display::Power),
          tiles_(std::move(compute)), timeScroll_(new QScrollBar(Qt::Horizontal, parent)),
          cursorHint_(*this, [this](QPointF point) { return cursorText(point); }) {
        setMinimumSize(320, 220);
        setFocusPolicy(Qt::StrongFocus);
        setAccessibleName(powerView_ ? QStringLiteral("Time overview power plot")
                                     : QStringLiteral("I/Q waveform plot"));
        setObjectName(powerView_ ? QStringLiteral("timeOverviewPlot") : QStringLiteral("waveformPlot"));
        timeScroll_->setObjectName(powerView_ ? QStringLiteral("timeOverviewScroll")
                                              : QStringLiteral("waveformTimeScroll"));
        timeScroll_->setAccessibleName(powerView_ ? QStringLiteral("Time overview scroll")
                                                  : QStringLiteral("I/Q waveform time scroll"));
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
        localSelection_.reset();
        selectionDrag_.reset();
        panDrag_.reset();
        unsetCursor();
        live_ = live;
        displayedRange_ = {};
        cursorHint_.reset();
        followingLive_ = live;
        historyExpired_ = false;
        liveSamples_ = defaultLiveWindow();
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
        if (selection_ != range) {
            clearTimeSelection();
            selection_ = range;
        }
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
        update();
    }

    void onTimeSelection(std::function<void()> started,
                         std::function<void(std::optional<io::SampleRange>)> selected) {
        timeSelectionStarted_ = std::move(started);
        timeSelected_ = std::move(selected);
    }

    void clearTimeSelection() {
        selectionDrag_.reset();
        if (localSelection_) {
            localSelection_.reset();
            if (timeSelected_) {
                timeSelected_(std::nullopt);
            }
            update();
        }
        if (cursor().shape() == Qt::SizeHorCursor || cursor().shape() == Qt::CrossCursor) {
            unsetCursor();
        }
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
            liveSamples_ = defaultLiveWindow();
            const auto count = std::min(liveSamples_, bounds_.count());
            setView(bounds_.end.value - count, count);
        } else {
            setView(bounds_.first.value, bounds_.count());
        }
    }

    void zoom(ViewZoom viewZoom) {
        const auto [factor, anchor] = viewZoom;
        const auto bounds = viewBounds();
        if (bounds.count() == 0) {
            return;
        }
        const auto maxCount = live_ && !selection_ && !powerView_
                                  ? std::min(bounds.count(), std::uint64_t{262'144})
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
    [[nodiscard]] io::SampleRange displayedRange() const { return displayedRange_; }
    [[nodiscard]] bool viewSettled() const { return viewReady() && !poll_.isActive(); }

  protected:
    void showEvent(QShowEvent* event) override {
        QWidget::showEvent(event);
        requestView();
    }

    void hideEvent(QHideEvent* event) override {
        selectionDrag_.reset();
        panDrag_.reset();
        unsetCursor();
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
        const double steps = event->angleDelta().y() / 120.0;
        switch (event->modifiers().toInt()) {
        case Qt::ControlModifier:
            zoom({.factor = std::pow(0.8, steps),
                  .anchor = (event->position().x() - area.left()) / area.width()});
            break;
        case Qt::ShiftModifier:
            pan(visible_.first.value, -steps * wheelPanFraction * static_cast<long double>(visible_.count()));
            break;
        default:
            QWidget::wheelEvent(event);
            return;
        }
        event->accept();
    }

    void mousePressEvent(QMouseEvent* event) override {
        if (event->button() == Qt::MiddleButton && !selectionDrag_ && visible_.count() != 0 &&
            plot().contains(event->position().toPoint())) {
            panDrag_ = PanDrag{event->position().x(), visible_.first.value};
            setCursor(Qt::ClosedHandCursor);
            event->accept();
            return;
        }
        if (panDrag_ || event->button() != Qt::LeftButton || !plot().contains(event->position().toPoint()) ||
            displayedRange_.count() == 0) {
            QWidget::mousePressEvent(event);
            return;
        }
        setFocus(Qt::MouseFocusReason);
        const auto x = event->position().x();
        const auto edge = localEdgeAt(event->position());
        const auto drag = edge && localSelection_
                              ? PlotSelectionDrag(x, rangeEdges(*localSelection_, displayedRange_), *edge)
                              : PlotSelectionDrag(x);
        selectionDrag_ = TimeDrag{displayedRange_, drag};
        if (timeSelectionStarted_) {
            timeSelectionStarted_();
        }
        setCursor(edge ? Qt::SizeHorCursor : Qt::CrossCursor);
        event->accept();
    }

    void mouseMoveEvent(QMouseEvent* event) override {
        if (selectionDrag_) {
            selectionDrag_->selection.move(event->position().x(), plot());
            update();
            event->accept();
        } else if (panDrag_) {
            const auto fraction = (panDrag_->x - event->position().x()) / plot().width();
            pan(panDrag_->firstSample, static_cast<long double>(visible_.count()) * fraction);
            event->accept();
        } else if (localEdgeAt(event->position())) {
            setCursor(Qt::SizeHorCursor);
        } else if (cursor().shape() == Qt::SizeHorCursor) {
            unsetCursor();
        }
    }

    void mouseReleaseEvent(QMouseEvent* event) override {
        if (event->button() == Qt::MiddleButton && panDrag_) {
            panDrag_.reset();
            unsetCursor();
            event->accept();
            return;
        }
        if (event->button() != Qt::LeftButton) {
            return;
        }
        if (selectionDrag_) {
            auto drag = *selectionDrag_;
            selectionDrag_.reset();
            drag.selection.move(event->position().x(), plot());
            if (drag.selection.moved()) {
                const auto range = draggedRange(drag);
                if (range.count() != 0) {
                    localSelection_ = range;
                    if (timeSelected_) {
                        timeSelected_(range);
                    }
                }
            } else if (!drag.selection.edge()) {
                clearTimeSelection();
            }
            unsetCursor();
            update();
            event->accept();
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
        if (powerView_) {
            drawPowerAxis(painter, area, palette());
        } else {
            drawLane(painter, iLane, palette(), QStringLiteral("I"));
            drawLane(painter, qLane, palette(), QStringLiteral("Q"));
        }
        const bool waitingForLiveFrame = atomicUpdates_ && followingLive_ && !viewReady();
        const auto [viewport, frameTiles, held] = tiles_.displayFrame(followingLive_);
        displayedRange_ = historyExpired_ ? io::SampleRange{} : viewport;
        const auto points =
            waitingForLiveFrame && !held && !powerView_ ? std::span<const WaveformLease>{} : frameTiles;
        if (sampleRate_ > 0) {
            drawTimeAxis(painter, area, viewport);
        }
        if (!historyExpired_ && viewport.count() != 0 && !points.empty()) {
            if (powerView_) {
                drawPower(painter, area, viewport, points, connectedLines_);
            } else {
                drawChannel(painter, iLane, viewport, points, &io::WaveformPoint::i, QColor(83, 207, 240),
                            connectedLines_);
                drawChannel(painter, qLane, viewport, points, &io::WaveformPoint::q, QColor(244, 179, 78),
                            connectedLines_);
            }
        }
        const auto range = selectionDrag_ && selectionDrag_->selection.moved()
                               ? std::optional{draggedRange(*selectionDrag_)}
                               : localSelection_;
        if (range && range->count() != 0 && displayedRange_.count() != 0 && sampleRate_ > 0) {
            drawTimeRangeSelection(painter, area, rangeEdges(*range, displayedRange_),
                                   static_cast<double>(range->count()) / sampleRate_);
        }
        if (!viewReady() && (!held || tiles_.failed() || historyExpired_)) {
            auto status =
                powerView_ ? QStringLiteral("Loading power overview…") : QStringLiteral("Loading waveform…");
            if (historyExpired_) {
                status = QStringLiteral("Selected history has expired");
            } else if (tiles_.failed()) {
                status = powerView_ ? QStringLiteral("Power overview unavailable")
                                    : QStringLiteral("Waveform unavailable");
            }
            painter.setPen(Qt::white);
            painter.drawText(iLane.adjusted(8, 8, -8, -8), Qt::AlignRight | Qt::AlignTop, status);
        }
    }

  private:
    struct PanDrag {
        double x;
        std::uint64_t firstSample;
    };

    struct TimeDrag {
        io::SampleRange viewport;
        PlotSelectionDrag selection;
    };

    QRect plot() const { return viewerPlotRect(*this); }

    std::pair<double, double> rangeEdges(io::SampleRange range, io::SampleRange viewport) const {
        const auto area = plot();
        const auto x = [&](io::SampleIndex sample) {
            const auto offset = static_cast<long double>(sample.value) - viewport.first.value;
            return area.left() + static_cast<double>(offset / viewport.count()) * area.width();
        };
        return {x(range.first), x(range.end)};
    }

    std::optional<SelectionEdge> localEdgeAt(QPointF point) const {
        if (!localSelection_ || displayedRange_.count() == 0) {
            return std::nullopt;
        }
        return selectionEdgeAt(point, plot(), rangeEdges(*localSelection_, displayedRange_));
    }

    io::SampleRange draggedRange(const TimeDrag& drag) const {
        const auto area = plot();
        const auto [left, right] = drag.selection.edges();
        const auto offset = [&](double x) {
            const auto fraction = std::clamp((x - area.left()) / area.width(), 0.0, 1.0);
            return static_cast<long double>(drag.viewport.count()) * fraction;
        };
        auto first = drag.viewport.first.value + bounded(std::floor(offset(left)), 0, drag.viewport.count());
        auto end = drag.viewport.first.value + bounded(std::ceil(offset(right)), 0, drag.viewport.count());
        if (localSelection_ && drag.selection.edge() == SelectionEdge::Left) {
            end = localSelection_->end.value;
        } else if (localSelection_ && drag.selection.edge() == SelectionEdge::Right) {
            first = localSelection_->first.value;
        }
        const auto bounds = viewBounds();
        return {{std::clamp(first, bounds.first.value, bounds.end.value)},
                {std::clamp(end, bounds.first.value, bounds.end.value)}};
    }

    std::uint64_t defaultLiveWindow() const {
        return powerView_ ? std::numeric_limits<std::uint64_t>::max() : defaultLiveSamples;
    }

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
        if (powerView_) {
            const auto area = plot();
            if (!QRectF(area).contains(point)) {
                return {};
            }
            const auto seconds = timeAt(displayedRange_, (point.x() - area.left()) / area.width());
            const auto db =
                lowPowerDb + (area.bottom() - point.y()) / (area.height() - 1) * (highPowerDb - lowPowerDb);
            return QStringLiteral("%1 s; %2 dBFS")
                .arg(QString::number(seconds, 'f', 6), QString::number(db, 'f', 1));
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

    const bool powerView_;
    Source source_;
    io::SampleRange bounds_{};
    std::optional<io::SampleRange> selection_;
    std::optional<io::SampleRange> localSelection_;
    std::optional<TimeDrag> selectionDrag_;
    std::optional<PanDrag> panDrag_;
    std::function<void()> timeSelectionStarted_;
    std::function<void(std::optional<io::SampleRange>)> timeSelected_;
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
    bool closing_{};
    bool connectedLines_ = true;
    io::SampleRange displayedRange_{};
    PlotCursorHint cursorHint_;
};

WaveformPrototype::WaveformPrototype(QWidget* parent, std::shared_ptr<ViewerCompute> compute, Display display)
    : QWidget(parent), canvas_(new WaveformCanvas(this, std::move(compute), display)) {
    auto* layout = new QVBoxLayout(this);
    auto* header = addViewerPlotHeader(*layout);
    auto* tools = new QHBoxLayout;
    if (display == Display::Power) {
        tools->addWidget(powerLegend(QStringLiteral("Peak")));
    }
    auto* zoomIn = new QPushButton(QStringLiteral("Zoom in"), this);
    zoomIn->setObjectName(display == Display::Power ? QStringLiteral("timeOverviewZoomIn")
                                                    : QStringLiteral("waveformZoomIn"));
    zoomIn->setToolTip(QStringLiteral("Show a shorter time interval."));
    auto* zoomOut = new QPushButton(QStringLiteral("Zoom out"), this);
    zoomOut->setToolTip(QStringLiteral("Show a longer time interval."));
    auto* fit = new QPushButton(QStringLiteral("Fit time"), this);
    fit->setToolTip(display == Display::Power ? QStringLiteral("Show the entire available time range.")
                                              : QStringLiteral("Show the entire selected time interval."));
    struct CheckboxText {
        QString name;
        QString id;
        QString hint;
    };
    const auto option = [&](const CheckboxText& text, auto setter) {
        auto* check = new QCheckBox(text.name, this);
        check->setObjectName(text.id);
        check->setToolTip(text.hint);
        check->setChecked(true);
        tools->addWidget(check);
        connect(check, &QCheckBox::toggled, canvas_, setter);
    };
    option({QStringLiteral("Atomic updates"), QStringLiteral("waveformAtomicUpdates"),
            QStringLiteral("Show the new view when its visible tiles are ready.")},
           &WaveformCanvas::setAtomicUpdates);
    option({QStringLiteral("Prefetch ±100%"), QStringLiteral("waveformPrefetch"),
            QStringLiteral("Prepare nearby tiles on both sides at lower priority.")},
           &WaveformCanvas::setPrefetchEnabled);
    option({QStringLiteral("Connect lines"), QStringLiteral("waveformConnectLines"),
            QStringLiteral("Connect adjacent samples or min/max strokes.")},
           &WaveformCanvas::setConnectedLines);
    tools->addStretch();
    tools->addWidget(zoomIn);
    tools->addWidget(zoomOut);
    tools->addWidget(fit);
    header->addLayout(tools);
    addViewerPlot(*layout, *canvas_, {.time = canvas_->timeScroll()});

    connect(zoomIn, &QPushButton::clicked, canvas_,
            [this] { canvas_->zoom({.factor = 0.5, .anchor = 0.5}); });
    connect(zoomOut, &QPushButton::clicked, canvas_,
            [this] { canvas_->zoom({.factor = 2.0, .anchor = 0.5}); });
    connect(fit, &QPushButton::clicked, canvas_, [this] { canvas_->reset(); });
}

void WaveformPrototype::setSource(Source source, bool live) { canvas_->setSource(std::move(source), live); }

void WaveformPrototype::refreshLive(const io::SourceSnapshot& snapshot, bool follow) {
    canvas_->refreshLive(snapshot, follow);
}

void WaveformPrototype::setTimeSelection(std::optional<io::SampleRange> range) {
    canvas_->setTimeSelection(range);
}

void WaveformPrototype::onTimeSelection(std::function<void()> started,
                                        std::function<void(std::optional<io::SampleRange>)> selected) {
    canvas_->onTimeSelection(std::move(started), std::move(selected));
}

void WaveformPrototype::clearTimeSelection() { canvas_->clearTimeSelection(); }

void WaveformPrototype::beginShutdown() {
    setEnabled(false);
    canvas_->beginShutdown();
}

bool WaveformPrototype::shutdownComplete() { return canvas_->shutdownComplete(); }

bool WaveformPrototype::viewReady() const { return canvas_->viewReady(); }

io::SampleRange WaveformPrototype::visibleRange() const { return canvas_->visibleRange(); }

io::SampleRange WaveformPrototype::displayedRange() const { return canvas_->displayedRange(); }

bool WaveformPrototype::viewSettled() const { return canvas_->viewSettled(); }

} // namespace iqscope::app
