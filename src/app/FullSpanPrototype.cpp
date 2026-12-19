#include "FullSpanPrototype.hpp"

#include <QPainter>
#include <QPainterPath>
#include <QShowEvent>
#include <algorithm>
#include <cmath>

namespace iqscope::app {
namespace {

constexpr std::size_t fftSize = 1024;
constexpr int floorDb = -100;
const QColor peakColor(83, 207, 240);
const QColor meanColor(244, 179, 78);

fft::FullSpanReadResult scan(const io::IIqDataSource& source, std::stop_token stop) {
    const auto snapshot = source.snapshot();
    if (snapshot.segments.size() != 1 || stop.stop_requested()) {
        return stop.stop_requested() ? io::ReadError::Cancelled : io::ReadError::Discontinuity;
    }
    fft::FftPlanManager manager;
    fft::FftContext context(manager, fftSize, 2 * fftSize * sizeof(std::complex<float>));
    fft::Window window(fft::WindowType::Hann, fftSize, fftSize * sizeof(float));
    return fft::computeFullSpanSpectrum(source, snapshot.segments.front().id, context, window, stop);
}

void drawTrace(QPainter& painter, const QRectF& plot, std::span<const float> bins, QColor color) {
    QPainterPath line;
    const auto step = plot.width() / static_cast<double>(bins.size());
    bool previousValid = false;
    for (std::size_t i = 0; i < bins.size(); ++i) {
        const auto power = static_cast<double>(bins[i]);
        if (!std::isfinite(power) || power < 0.0) {
            previousValid = false;
            continue;
        }
        const auto db = std::clamp(fft::powerToDb(power, 1.0), static_cast<double>(floorDb), 0.0);
        const QPointF point(plot.left() + static_cast<double>(i) * step,
                            plot.top() + plot.height() * db / floorDb);
        if (previousValid) {
            line.lineTo(point);
        } else {
            line.moveTo(point);
        }
        previousValid = true;
    }
    painter.setPen(QPen(color, 1.4));
    painter.drawPath(line);
}

void drawLegend(QPainter& painter, const QPoint& origin, QColor color, const QString& name) {
    painter.setPen(QPen(color, 2));
    painter.drawLine(origin + QPoint(0, -4), origin + QPoint(19, -4));
    painter.drawText(origin + QPoint(25, 0), name);
}

} // namespace

FullSpanPrototype::FullSpanPrototype(QWidget* parent) : QWidget(parent) {
    setMinimumSize(320, 220);
    poll_.setInterval(25);
    connect(&poll_, &QTimer::timeout, this, &FullSpanPrototype::collectScan);
}

FullSpanPrototype::~FullSpanPrototype() { beginShutdown(); }

void FullSpanPrototype::setSource(std::shared_ptr<const io::IIqDataSource> source) {
    if (closing_ || source_ == source) {
        return;
    }
    stop_.request_stop();
    source_ = std::move(source);
    if (source_) {
        const auto snapshot = source_->snapshot();
        sampleRate_ = snapshot.segments.empty() ? 0.0 : snapshot.segments.front().metadata.sampleRateHz;
    } else {
        sampleRate_ = 0.0;
    }
    spectrum_.reset();
    failed_ = false;
    startScan();
    update();
}

void FullSpanPrototype::showEvent(QShowEvent* event) {
    QWidget::showEvent(event);
    startScan();
}

void FullSpanPrototype::startScan() {
    if (closing_ || !isVisible() || !source_ || pending_.valid() || spectrum_ || failed_) {
        return;
    }
    stop_ = std::stop_source{};
    try {
        pending_ = std::async(std::launch::async,
                              [source = source_, stop = stop_.get_token()] { return scan(*source, stop); });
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

void FullSpanPrototype::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.fillRect(rect(), palette().window());
    const auto plot = rect().adjusted(73, 42, -38, -57);
    painter.fillRect(plot, QColor(21, 28, 38));
    const auto sampleRate = spectrum_ ? spectrum_->frequency.metadata().sampleRateHz : sampleRate_;
    for (int i = 0; i <= 4; ++i) {
        const auto x = plot.left() + i * plot.width() / 4;
        painter.setPen(QColor(160, 176, 195, 55));
        painter.drawLine(x, plot.top(), x, plot.bottom());
        painter.setPen(palette().text().color());
        const auto khz = (i / 4.0 - 0.5) * sampleRate / 1000.0;
        painter.drawText(QRect(x - 34, plot.bottom() + 5, 68, 18), Qt::AlignCenter,
                         QString::number(khz, 'g', 4));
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
    painter.drawText(QRect(10, plot.top() - 29, 55, 20), Qt::AlignRight, QStringLiteral("dBFS"));
    painter.drawText(QRect(plot.left(), plot.bottom() + 25, plot.width(), 18), Qt::AlignCenter,
                     QStringLiteral("Baseband frequency (kHz)"));

    drawLegend(painter, {plot.left(), 26}, QColor(48, 147, 187), QStringLiteral("Peak hold"));
    drawLegend(painter, {plot.left() + 105, 26}, QColor(188, 118, 22), QStringLiteral("Mean power"));
    if (!spectrum_) {
        painter.setPen(Qt::white);
        painter.drawText(plot, Qt::AlignCenter,
                         failed_ ? QStringLiteral("Spectrum unavailable")
                                 : QStringLiteral("Scanning recording…"));
        return;
    }
    painter.setPen(palette().text().color());
    const auto detail = QStringLiteral("%1 Hann windows").arg(static_cast<qulonglong>(spectrum_->windows));
    painter.drawText(QRect(plot.left() + 224, 8, plot.width() - 224, 26), Qt::AlignRight | Qt::AlignVCenter,
                     detail);
    painter.setClipRect(plot);
    painter.setRenderHint(QPainter::Antialiasing);
    drawTrace(painter, plot, spectrum_->mean, meanColor);
    drawTrace(painter, plot, spectrum_->peak, peakColor);
}

} // namespace iqscope::app
