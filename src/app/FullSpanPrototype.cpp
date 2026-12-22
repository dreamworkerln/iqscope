#include "FullSpanPrototype.hpp"
#include "ViewerPlotLayout.hpp"
#include "ViewerTrace.hpp"

#include <QMouseEvent>
#include <QPainter>
#include <QShowEvent>
#include <algorithm>
#include <cmath>

namespace iqscope::app {
namespace {

constexpr std::size_t fftSize = 4096;
constexpr int floorDb = -100;

fft::FullSpanReadResult scan(const io::IIqDataSource& source, const std::stop_token& stop,
                             std::optional<io::SampleRange> range) {
    const auto snapshot = source.snapshot();
    if (snapshot.segments.size() != 1 || stop.stop_requested()) {
        return stop.stop_requested() ? io::ReadError::Cancelled : io::ReadError::Discontinuity;
    }
    fft::FftPlanManager manager;
    fft::FftContext context(manager, fftSize, 2 * fftSize * sizeof(std::complex<float>));
    fft::Window window(fft::WindowType::Hann, fftSize, fftSize * sizeof(float));
    return fft::computeFullSpanSpectrum(source, snapshot.segments.front().id, context, window, stop, range);
}

void drawTrace(QPainter& painter, const QRectF& plot, std::span<const float> bins, QColor color) {
    ViewerTrace line;
    const auto step = plot.width() / static_cast<double>(bins.size());
    for (std::size_t i = 0; i < bins.size(); ++i) {
        const auto power = static_cast<double>(bins[i]);
        if (!std::isfinite(power) || power < 0.0) {
            line.gap();
            continue;
        }
        const auto db = std::clamp(fft::powerToDb(power, 1.0), static_cast<double>(floorDb), 0.0);
        const QPointF point(plot.left() + static_cast<double>(i) * step,
                            plot.top() + plot.height() * db / floorDb);
        line.append(point);
    }
    painter.setPen(QPen(color, 0));
    painter.drawPath(line.path());
}

} // namespace

FullSpanPrototype::FullSpanPrototype(QWidget* parent)
    : QWidget(parent), scanDetails_(new QLabel(parent)), cursorHint_(*this, [this](QPointF point) { return cursorText(point); }) {
    setMinimumSize(320, 220);
    poll_.setInterval(25);
    connect(&poll_, &QTimer::timeout, this, &FullSpanPrototype::collectScan);
}

FullSpanPrototype::~FullSpanPrototype() { beginShutdown(); }

void FullSpanPrototype::setSource(std::shared_ptr<const io::IIqDataSource> source, bool live) {
    if (closing_ || source_ == source) {
        return;
    }
    stop_.request_stop();
    source_ = std::move(source);
    live_ = live;
    selectedBand_.reset();
    bandDrag_.reset();
    unsetCursor();
    cursorHint_.reset();
    nextLiveRange_.reset();
    requestedLiveRange_.reset();
    const auto snapshot = source_ ? source_->snapshot() : io::SourceSnapshot{};
    metadata_ = snapshot.segments.empty() ? io::RecordingMetadata{} : snapshot.segments.front().metadata;
    spectrum_.reset();
    scanDetails_->clear();
    failed_ = false;
    startScan();
    update();
}

void FullSpanPrototype::refreshLive(const io::SourceSnapshot& snapshot, bool follow) {
    if (!live_ || snapshot.segments.empty()) {
        return;
    }
    metadata_ = snapshot.segments.front().metadata;
    if (!follow && (spectrum_ || nextLiveRange_)) {
        return;
    }
    constexpr std::uint64_t maxLiveSamples = 16 * fftSize;
    const auto count = std::min(snapshot.available.count(), maxLiveSamples);
    if (count >= fftSize) {
        nextLiveRange_ = io::SampleRange{{snapshot.available.end.value - count}, snapshot.available.end};
        startScan();
    }
}

void FullSpanPrototype::showEvent(QShowEvent* event) {
    QWidget::showEvent(event);
    startScan();
}

void FullSpanPrototype::hideEvent(QHideEvent* event) {
    bandDrag_.reset();
    unsetCursor();
    QWidget::hideEvent(event);
}

void FullSpanPrototype::startScan() {
    if (closing_ || !isVisible() || !source_ || pending_.valid() ||
        (live_ ? !nextLiveRange_ || nextLiveRange_ == requestedLiveRange_ : spectrum_.has_value() || failed_)) {
        return;
    }
    stop_ = std::stop_source{};
    try {
        requestedLiveRange_ = nextLiveRange_;
        pending_ = std::async(std::launch::async,
                              [source = source_, stop = stop_.get_token(), range = requestedLiveRange_] {
                                  return scan(*source, stop, range);
                              });
        pendingSource_ = source_;
        poll_.start();
    } catch (const std::exception&) {
        failed_ = true;
        update();
    }
}

void FullSpanPrototype::collectScan() {
    if (pending_.wait_for(std::chrono::seconds::zero()) != std::future_status::ready) {
        return;
    }
    poll_.stop();
    try {
        auto result = pending_.get();
        if (source_ == pendingSource_ && !closing_) {
            if (auto* spectrum = std::get_if<fft::FullSpanSpectrum>(&result)) {
                spectrum_ = std::move(*spectrum);
                scanDetails_->setText(QStringLiteral("%1 Hann windows")
                                          .arg(static_cast<qulonglong>(spectrum_->windows)));
                failed_ = false;
            } else {
                failed_ = true;
            }
        }
    } catch (const std::exception&) {
        failed_ = source_ == pendingSource_ && !closing_;
    }
    pendingSource_.reset();
    startScan();
    update();
}

void FullSpanPrototype::beginShutdown() {
    closing_ = true;
    stop_.request_stop();
}

bool FullSpanPrototype::shutdownComplete() {
    return !pending_.valid() || pending_.wait_for(std::chrono::seconds::zero()) == std::future_status::ready;
}

std::optional<double> FullSpanPrototype::peakFrequencyHz() const {
    if (!spectrum_) {
        return std::nullopt;
    }
    const auto maximum = std::ranges::max_element(spectrum_->peak);
    const auto bin = static_cast<std::size_t>(maximum - spectrum_->peak.begin());
    return spectrum_->frequency.baseband(bin).hz;
}

void FullSpanPrototype::onBandChanged(BandChanged handler) { bandChanged_ = std::move(handler); }

void FullSpanPrototype::clearBand() {
    bandDrag_.reset();
    unsetCursor();
    if (selectedBand_) {
        selectedBand_.reset();
        if (bandChanged_) {
            bandChanged_(std::nullopt);
        }
    }
    update();
}

QRect FullSpanPrototype::plotArea() const { return viewerPlotRect(*this); }

coordinates::BasebandFrequency FullSpanPrototype::frequencyAt(double x) const {
    const auto plot = plotArea();
    const auto unit = std::clamp((x - plot.left()) / plot.width(), 0.0, 1.0);
    return {(unit - 0.5) * metadata_.sampleRateHz};
}

QString FullSpanPrototype::frequencyLabel(double baseband, bool withUnit) const {
    if (metadata_.centerFrequencyHz) {
        const auto label = QString::number((*metadata_.centerFrequencyHz + baseband) / 1e6, 'f', 4);
        return withUnit ? label + QStringLiteral(" MHz") : label;
    }
    const auto label = QString::number(baseband / 1000, 'g', withUnit ? 5 : 4);
    return withUnit ? label + QStringLiteral(" kHz") : label;
}

QString FullSpanPrototype::cursorText(QPointF point) const {
    const auto plot = plotArea();
    if (!spectrum_ || !QRectF(plot).contains(point)) {
        return {};
    }
    const auto level = (point.y() - plot.top()) / plot.height() * floorDb;
    return QStringLiteral("%1; %2 dBFS").arg(frequencyLabel(frequencyAt(point.x()).hz),
                                              QString::number(level, 'f', 1));
}

std::pair<double, double> FullSpanPrototype::bandEdges(coordinates::BasebandBand band) const {
    const auto plot = plotArea();
    const auto x = [&](double hz) { return plot.left() + (hz / metadata_.sampleRateHz + 0.5) * plot.width(); };
    return {x(band.first.hz), x(band.end.hz)};
}

std::optional<SelectionEdge> FullSpanPrototype::edgeAt(QPointF point) const {
    return selectedBand_ ? selectionEdgeAt(point, plotArea(), bandEdges(*selectedBand_)) : std::nullopt;
}

coordinates::BasebandBand FullSpanPrototype::draggedBand(const PlotSelectionDrag& drag) const {
    const auto [left, right] = drag.edges();
    auto band = coordinates::BasebandBand{frequencyAt(left), frequencyAt(right)};
    if (selectedBand_) {
        if (drag.edge() == SelectionEdge::Left) {
            band.end = selectedBand_->end;
        } else if (drag.edge() == SelectionEdge::Right) {
            band.first = selectedBand_->first;
        }
    }
    return band;
}

void FullSpanPrototype::updateEdgeCursor(QPointF point) {
    if (edgeAt(point)) {
        setCursor(Qt::SizeHorCursor);
    } else if (cursor().shape() == Qt::SizeHorCursor) {
        unsetCursor();
    }
}

void FullSpanPrototype::mousePressEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton && spectrum_ && plotArea().contains(event->position().toPoint())) {
        const auto x = event->position().x();
        if (const auto edge = edgeAt(event->position()); edge && selectedBand_) {
            bandDrag_.emplace(x, bandEdges(*selectedBand_), *edge);
            setCursor(Qt::SizeHorCursor);
        } else {
            bandDrag_.emplace(x);
        }
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
}

void FullSpanPrototype::mouseMoveEvent(QMouseEvent* event) {
    if (bandDrag_) {
        bandDrag_->move(event->position().x(), plotArea());
        update();
        event->accept();
        return;
    }
    updateEdgeCursor(event->position());
    QWidget::mouseMoveEvent(event);
}

void FullSpanPrototype::mouseReleaseEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton && bandDrag_) {
        bandDrag_->move(event->position().x(), plotArea());
        if (bandDrag_->moved()) {
            const auto selection = draggedBand(*bandDrag_);
            if (selection.first.hz < selection.end.hz) {
                selectedBand_ = selection;
                if (bandChanged_) {
                    bandChanged_(selectedBand_);
                }
            }
        } else if (!bandDrag_->edge() && plotArea().contains(event->position().toPoint())) {
            clearBand();
        }
        bandDrag_.reset();
        updateEdgeCursor(event->position());
        update();
        event->accept();
        return;
    }
    QWidget::mouseReleaseEvent(event);
}

void FullSpanPrototype::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.fillRect(rect(), palette().window());
    const auto plot = plotArea();
    painter.fillRect(plot, QColor(21, 28, 38));
    for (int i = 0; i <= 4; ++i) {
        const auto x = plot.left() + i * plot.width() / 4;
        painter.setPen(QColor(160, 176, 195, 55));
        painter.drawLine(x, plot.top(), x, plot.bottom());
        painter.setPen(palette().text().color());
        const auto baseband = (i / 4.0 - 0.5) * metadata_.sampleRateHz;
        painter.drawText(QRect(x - 38, plot.bottom() + 5, 76, 18), Qt::AlignCenter,
                         frequencyLabel(baseband, false));
    }
    for (int i = 0; i <= 5; ++i) {
        const auto y = plot.top() + i * plot.height() / 5;
        painter.setPen(QColor(160, 176, 195, 55));
        painter.drawLine(plot.left(), y, plot.right(), y);
        painter.setPen(palette().text().color());
        painter.drawText(QRect(2, y - 10, plot.left() - 8, 20), Qt::AlignRight | Qt::AlignVCenter,
                         QString::number(i * floorDb / 5));
    }
    painter.setPen(palette().text().color());
    painter.drawText(QRect(plot.left(), plot.bottom() + 25, plot.width(), 18), Qt::AlignCenter,
                     metadata_.centerFrequencyHz ? QStringLiteral("RF frequency (MHz)")
                                                 : QStringLiteral("Baseband frequency (kHz)"));

    if (!spectrum_) {
        painter.setPen(Qt::white);
        painter.drawText(plot, Qt::AlignCenter,
                         failed_ ? QStringLiteral("Spectrum unavailable")
                                 : live_ ? QStringLiteral("Waiting for live spectrum…")
                                         : QStringLiteral("Scanning recording…"));
        return;
    }
    const auto band =
        bandDrag_ && bandDrag_->moved() ? std::optional{draggedBand(*bandDrag_)} : selectedBand_;
    painter.setClipRect(plot);
    if (band) {
        const auto [left, right] = bandEdges(*band);
        const QRectF selection(left, plot.top(), right - left, plot.height());
        painter.fillRect(selection, QColor(83, 207, 240, 38));
        painter.setPen(QColor(83, 207, 240));
        painter.drawRect(selection);
    }
    drawTrace(painter, plot, spectrum_->mean, meanPowerColor);
    drawTrace(painter, plot, spectrum_->peak, peakPowerColor);
    if (band) {
        const auto widthHz = band->end.hz - band->first.hz;
        const auto delta = metadata_.centerFrequencyHz
                               ? QString::number(widthHz / 1e6, 'f', 4) + QStringLiteral(" MHz")
                               : QString::number(widthHz / 1000, 'g', 5) + QStringLiteral(" kHz");
        drawSelectionDelta(painter, plot.adjusted(0, 24, 0, 0), bandEdges(*band), delta);
        const auto [left, right] = bandEdges(*band);
        const auto center = (left + right) / 2.0;
        painter.setPen(QPen(QColor(160, 176, 195, 160), 0, Qt::DashLine));
        painter.drawLine(QPointF(center, plot.top()), QPointF(center, plot.bottom()));
        const auto label = QStringLiteral("BC");
        const auto metrics = painter.fontMetrics();
        const auto width = metrics.horizontalAdvance(label) + 10;
        const auto x = std::clamp(qRound(center) - width / 2, plot.left(),
                                  std::max(plot.left(), plot.right() - width));
        const QRect badge(x, plot.top() + 6, width, metrics.height() + 2);
        painter.fillRect(badge, QColor(21, 28, 38, 225));
        painter.setPen(QColor(190, 208, 222));
        painter.drawText(badge, Qt::AlignCenter, label);
    }
}

} // namespace iqscope::app
