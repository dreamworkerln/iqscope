#include "SpectrogramPrototype.hpp"
#include "PlotCursorHint.hpp"
#include "PlotSelectionDrag.hpp"
#include "ViewerCompute.hpp"
#include "ViewerTimeScroll.hpp"
#include "ViewerViewport.hpp"

#include "PrototypeSignal.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QHBoxLayout>
#include <QHideEvent>
#include <QImage>
#include <QInputDialog>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QResizeEvent>
#include <QShowEvent>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QTimer>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <algorithm>
#include <array>
#include <cmath>
#include <numeric>

namespace iqscope::app {
namespace {

using Clock = std::chrono::steady_clock;
constexpr fft::StftDimensions defaultStft{256, 64};
// Keep the amount of visible STFT work bounded independently of file size.
constexpr std::uint64_t maxVisibleFrames = demoSpectrogramFrames;
constexpr std::uint64_t maxLiveFrames = 1024;
constexpr int defaultLiveFrames = 256;
constexpr int minimumVisibleFrames = 16;
constexpr int rowsPerTile = 64;
constexpr int imageFloorDb = -150;
constexpr int minimumContrastDb = 15;

struct DisplayLevels {
    int low;
    int high;
    bool operator==(const DisplayLevels&) const = default;
};

constexpr DisplayLevels defaultLevels{-90, 0};

bool sameGrid(fft::StftDimensions a, fft::StftDimensions b) {
    return a.windowSize == b.windowSize && a.hopSize == b.hopSize;
}
constexpr auto priority = TaskPriority::Visible;
constexpr std::uint64_t group = 1;

struct Runtime {
    explicit Runtime(std::shared_ptr<ViewerCompute> owner)
        : compute(std::move(owner)), pipeline(compute->stftCache, compute->scheduler, compute->limits),
          prefetch(pipeline, compute->budget) {}

    std::shared_ptr<ViewerCompute> compute;
    StftTilePipeline pipeline;
    StftPrefetch prefetch;
    StftConsumer consumer;
};

struct Tile {
    fft::StftTilePlan exact;
    std::optional<fft::StftTilePlan> preview;
    StftRequestHandle exactHandle{};
    StftRequestHandle previewHandle{};
    QImage image{};
    bool approximate{};
    bool failed{};
    qint64 observed{};
    qint64 available{};
    resources::MemoryReservation previewMemory{};
    QImage displayedPreview{};

    [[nodiscard]] bool showsSparse() const { return approximate || !displayedPreview.isNull(); }

    [[nodiscard]] const QImage& displayedImage() const {
        return displayedPreview.isNull() ? image : displayedPreview;
    }
};

struct RasterTile {
    fft::StftTileKey key;
    fft::StftFrameRange frames;
    QImage image;
};

struct RasterView {
    resources::MemoryReservation memory;
    std::vector<RasterTile> tiles;
    std::uint8_t level;
    fft::StftFrameRange viewport;
    fft::StftDimensions grid;

    [[nodiscard]] fft::StftFrameRange coverage() const {
        return {tiles.front().frames.first, tiles.back().frames.end};
    }

    [[nodiscard]] bool covers(fft::StftFrameRange visible) const {
        auto covered = visible.first;
        for (const auto& tile : tiles) {
            if (tile.frames.end <= covered) {
                continue;
            }
            if (tile.frames.first > covered) {
                return false;
            }
            covered = tile.frames.end;
            if (covered >= visible.end) {
                return true;
            }
        }
        return false;
    }
};

QImage makeImage(const fft::StftBlock& tile) {
    const auto bins = tile.realBins();
    const auto binCount = static_cast<int>(tile.metadata().grid.windowSize());
    const auto columns = static_cast<int>(bins.size() / static_cast<std::size_t>(binCount));
    QImage image(columns, binCount, QImage::Format_Indexed8);
    image.fill(0);
    for (int row = 0; row < binCount; ++row) {
        auto* line = image.scanLine(row);
        const auto bin = static_cast<std::size_t>(binCount - 1 - row);
        for (int column = 0; column < columns; ++column) {
            const auto power = bins[static_cast<std::size_t>(column) * static_cast<std::size_t>(binCount) + bin];
            if (std::isfinite(power) && power >= 0.0F) {
                const auto db = power > 0.0F ? 10.0 * std::log10(static_cast<double>(power)) : imageFloorDb;
                const auto normalized = std::clamp((db - imageFloorDb) / -imageFloorDb, 0.0, 1.0);
                line[column] = static_cast<uchar>(1 + std::lround(254.0 * normalized));
            }
        }
    }
    return image;
}

QList<QRgb> colorTable(DisplayLevels levels, bool grayscale) {
    QList<QRgb> colors(256);
    colors[0] = qRgb(21, 28, 38);
    for (int i = 1; i < 256; ++i) {
        const auto db = imageFloorDb + (-imageFloorDb) * (i - 1) / 254.0;
        const auto value = std::clamp((db - levels.low) / (levels.high - levels.low), 0.0, 1.0);
        const auto intensity = static_cast<int>(std::lround(value * 255));
        colors[i] = grayscale ? qRgb(intensity, intensity, intensity)
                              : QColor::fromHsv(static_cast<int>(std::lround((1.0 - value) * 259)), 230,
                                                31 + static_cast<int>(std::lround(224 * value)))
                                    .rgb();
    }
    return colors;
}

} // namespace

class SpectrogramCanvas final : public QWidget {
  public:
    SpectrogramCanvas(QWidget* parent, std::shared_ptr<ViewerCompute> compute)
        : QWidget(parent), runtime_(std::make_unique<Runtime>(std::move(compute))),
          timeScroll_(new QScrollBar(Qt::Horizontal, parent)),
          frequencyScroll_(new QScrollBar(Qt::Vertical, parent)),
          cursorHint_(*this, [this](QPointF point) { return cursorText(point); }) {
        setMinimumSize(320, 220);
        setObjectName(QStringLiteral("spectrogramPlot"));
        timeScroll_->setObjectName(QStringLiteral("spectrogramTimeScroll"));
        timeScroll_->setAccessibleName(QStringLiteral("Spectrogram time scroll"));
        connect(timeScroll_, &QScrollBar::valueChanged, this, [this](int value) {
            const auto span = std::min(count_, maxWindow());
            const auto room = frameCount_ - frameFloor_ - static_cast<std::uint64_t>(span);
            const auto offset = timeScrollOffset(value, timeScroll_->maximum(), room);
            setRange(static_cast<std::int64_t>(frameFloor_ + offset), span);
        });
        frequencyScroll_->setObjectName(QStringLiteral("spectrogramFrequencyScroll"));
        frequencyScroll_->setAccessibleName(QStringLiteral("Spectrogram frequency scroll"));
        connect(frequencyScroll_, &QScrollBar::valueChanged, this, [this](int value) {
            const auto maximum = frequencyScroll_->maximum();
            if (maximum != 0) {
                setFrequencyView((1.0 - frequencySpan_) * value / maximum, frequencySpan_);
            }
        });
        syncTimeScroll();
        syncFrequencyScroll();
        timer_.setInterval(25);
        connect(&timer_, &QTimer::timeout, this, [this] { tick(); });
        zoomPaintDelay_.setSingleShot(true);
        zoomPaintDelay_.setInterval(75);
        connect(&zoomPaintDelay_, &QTimer::timeout, this, [this] { update(); });
    }

    void setSource(std::shared_ptr<const io::IIqDataSource> source, bool live) {
        if (!runtime_ || source_ == source) {
            return;
        }
        zoomPaintDelay_.stop();
        if (source_) {
            runtime_->prefetch.clear();
            tiles_.clear();
            presentation_.clear();
            overview_.reset();
            runtime_->pipeline.removeSource(source_->snapshot().id);
        }
        source_ = std::move(source);
        changingDetail_ = false;
        prefetchDeferred_ = false;
        frameCount_ = 0;
        frameFloor_ = 0;
        live_ = live;
        liveFrames_ = defaultLiveFrames;
        liveSnapshot_ = {};
        historyExpired_ = false;
        followLive_ = live;
        contrastDirty_ = true;
        sampleRate_ = 0;
        displayedFrames_ = {};
        displayedGrid_ = grid_;
        timeDrag_.reset();
        timeSelection_.reset();
        cursorHint_.reset();
        frequencyBand_.reset();
        setFrequencyView(0.0, 1.0);
        centerFrequency_.reset();
        if (source_) {
            const auto snapshot = source_->snapshot();
            if (!live_ && !snapshot.segments.empty()) {
                const auto& segment = snapshot.segments.front();
                frameCount_ = fft::StftGrid(segment.range, grid_).frameCount();
                sampleRate_ = segment.metadata.sampleRateHz;
                centerFrequency_ = segment.metadata.centerFrequencyHz;
            }
            const auto changed = runtime_->pipeline.advanceRevision(snapshot.id, revision_);
            Q_ASSERT(changed);
            (void)changed;
        }
        start_ = 0;
        count_ = maxWindow();
        syncTimeScroll();
        panDrag_.reset();
        unsetCursor();
        level_.reset();
        planned_.reset();
        invalidateView();
        update();
    }

    void refreshLive(const io::SourceSnapshot& snapshot, bool follow) {
        if (!live_ || !source_ || snapshot.segments.empty()) {
            return;
        }
        const auto oldEnd = frameCount_;
        const auto oldFloor = frameFloor_;
        const auto& segment = snapshot.segments.front();
        setLiveFrameBounds(snapshot);
        followLive_ = follow;
        sampleRate_ = segment.metadata.sampleRateHz;
        centerFrequency_ = segment.metadata.centerFrequencyHz;
        liveSnapshot_ = snapshot;
        if (frameCount_ == frameFloor_) {
            return;
        }
        if (follow && !snapshot.completed && isVisible() && count_ != 0 &&
            static_cast<std::uint64_t>(start_) >= frameFloor_ && !presentsExactViewport() &&
            (dirty_ || !tiles_.empty()) && std::ranges::none_of(tiles_, &Tile::failed)) {
            // Finish the current viewport before jumping to the latest publication.
            // Do not repeatedly cancel visible work if the renderer falls behind.
            syncTimeScroll();
            return;
        }
        if (follow || count_ == 0) {
            const auto span = std::min(liveFrames_, maxWindow());
            setRange(static_cast<std::int64_t>(frameCount_) - span, span);
        } else if (static_cast<std::uint64_t>(start_) < frameFloor_) {
            historyExpired_ = true;
            update();
        }
        if (frameCount_ != oldEnd || frameFloor_ != oldFloor) {
            dirty_ = true;
            syncTimeScroll();
        }
    }

    void setFrequencyBand(std::optional<coordinates::BasebandBand> band) {
        frequencyBand_ = band;
        contrastDirty_ = true;
        setFrequencyView(0.0, 1.0);
        cursorHint_.reset();
        update();
    }

    void onTimeSelection(std::function<void()> started, std::function<void(std::optional<io::SampleRange>)> selected) {
        timeSelectionStarted_ = std::move(started);
        timeSelected_ = std::move(selected);
    }

    void clearTimeSelection() {
        if (timeDrag_) {
            timeDrag_.reset();
            unsetCursor();
        }
        if (timeSelection_) {
            timeSelection_.reset();
            if (timeSelected_) {
                timeSelected_(std::nullopt);
            }
            update();
        }
    }

    void setGrid(int window, int hop) {
        const fft::StftDimensions grid{static_cast<std::uint64_t>(window), static_cast<std::uint64_t>(hop)};
        if (sameGrid(grid, grid_)) {
            return;
        }

        const auto center = sampleAt(visibleFrames(), 0.5, grid_);
        const auto span = static_cast<long double>(count_) * grid_.hopSize;
        const auto liveSpan = static_cast<long double>(liveFrames_) * grid_.hopSize;
        grid_ = grid;
        liveFrames_ = resizedFrameCount(liveSpan, maxLiveFrames);
        if (!source_ || !runtime_) {
            return;
        }

        const auto snapshot = live_ ? liveSnapshot_ : source_->snapshot();
        if (live_) {
            setLiveFrameBounds(snapshot);
        } else {
            frameCount_ = snapshot.segments.empty() ? 0 :
                fft::StftGrid(snapshot.segments.front().range, grid_).frameCount();
        }

        count_ = live_ && followLive_ ? std::min(liveFrames_, maxWindow()) :
            resizedFrameCount(span, maxWindow());
        const auto first = (center - grid_.windowSize / 2.0L) / grid_.hopSize - count_ / 2.0L;
        const auto end = static_cast<std::int64_t>(frameCount_) - count_;
        start_ = live_ && followLive_ ? end :
            std::llround(std::clamp(first, static_cast<long double>(frameFloor_), static_cast<long double>(end)));

        historyExpired_ = false;
        runtime_->prefetch.clear();
        runtime_->consumer.advanceGeneration();
        tiles_.clear();
        // Keep the previous complete raster with its own time grid until replacement.
        overview_.reset();
        presentation_.requestAtomic(atomicUpdates_);
        changingDetail_ = atomicUpdates_;
        prefetchDeferred_ = false;
        recordedComplete_ = false;
        level_.reset();
        planned_.reset();
        direction_ = StftPan::Still;
        zoomPaintDelay_.stop();
        timeDrag_.reset();
        panDrag_.reset();
        cursorHint_.reset();
        unsetCursor();
        syncTimeScroll();
        invalidateView();
        update();
    }

    void setDisplayOptions(DisplayLevels manual, bool grayscale, bool automatic) {
        const bool wasAutomatic = autoContrast_;
        autoContrast_ = automatic;
        grayscale_ = grayscale;
        if (!automatic || !wasAutomatic) {
            activeLevels_ = manual;
        }
        applyColors();
        contrastDirty_ = automatic;
        lastContrast_ = {};
        contrastViewChanged_ = {};
    }

    void onAutoLevels(std::function<void(DisplayLevels)> handler) { autoLevelsChanged_ = std::move(handler); }

    void applyColors() {
        colors_ = colorTable(activeLevels_, grayscale_);
        for (auto& tile : tiles_) {
            if (!tile.image.isNull()) {
                tile.image.setColorTable(colors_);
            }
            if (!tile.displayedPreview.isNull()) {
                tile.displayedPreview.setColorTable(colors_);
            }
        }
        for (auto* saved : {presentation_.complete(), overview_ ? &*overview_ : nullptr}) {
            if (saved) {
                for (auto& tile : saved->tiles) {
                    tile.image.setColorTable(colors_);
                }
            }
        }
        update();
    }

    void setAtomicUpdates(bool enabled) {
        atomicUpdates_ = enabled;
        if (!enabled) {
            zoomPaintDelay_.stop();
            presentation_.confirm();
            releaseDisplayedPreviews();
        } else {
            presentation_.requestAtomic(!presentsExactViewport());
        }
        update();
    }

    void setPrefetchEnabled(bool enabled) {
        prefetchEnabled_ = enabled;
        if (!runtime_) {
            return;
        }
        if (!enabled) {
            runtime_->prefetch.clear();
            prefetchDeferred_ = false;
        } else if (planned_) {
            updatePrefetch(*planned_);
        }
    }

    [[nodiscard]] QScrollBar* timeScroll() const { return timeScroll_; }
    [[nodiscard]] QScrollBar* frequencyScroll() const { return frequencyScroll_; }

    void reset() {
        if (live_) liveFrames_ = maxWindow();
        setRange(start_, maxWindow());
    }

    void fitFrequency() { setFrequencyView(0.0, 1.0); }

    [[nodiscard]] bool canCenterFrequency() const { return sampleRate_ > 0.0; }

    void centerFrequency() {
        if (canCenterFrequency()) {
            setFrequencyView((1.0 - frequencySpan_) / 2.0, frequencySpan_);
        }
    }

    void goToTime() {
        if (count_ == 0) {
            return;
        }
        const auto frameSeconds = static_cast<double>(grid_.hopSize) / sampleRate_;
        const auto toSeconds = [frameSeconds](std::int64_t frame) { return static_cast<double>(frame) * frameSeconds; };
        bool accepted = false;
        const double seconds = QInputDialog::getDouble(
            this, QStringLiteral("Go to time"), QStringLiteral("Window start (s)"), toSeconds(start_),
            toSeconds(static_cast<std::int64_t>(frameFloor_)),
            toSeconds(static_cast<std::int64_t>(frameCount_) - count_), 9, &accepted);
        if (accepted) {
            setRange(std::llround(seconds / frameSeconds), count_);
        }
    }

    void zoom(double factor, double anchor) {
        if (count_ == 0 || factor <= 0 || !std::isfinite(factor)) {
            return;
        }
        const auto maxCount = maxWindow();
        const auto lower = std::min(minimumVisibleFrames, maxCount);
        const auto newCount = static_cast<int>(std::lround(
            std::clamp(count_ * factor, static_cast<double>(lower), static_cast<double>(maxCount))));
        if (live_) liveFrames_ = newCount;
        const auto newStart = start_ + std::llround((count_ - newCount) * anchor);
        setRange(newStart, newCount);
    }

    [[nodiscard]] SpectrogramPrototype::Snapshot snapshot() {
        auto result = stats_;
        result.showingPreviousView = previousView() != nullptr;
        result.fullViewReady = !historyExpired_ && !result.showingPreviousView && presentsExactViewport();
        if (runtime_) {
            result.scheduler = runtime_->pipeline.scheduler().snapshot();
            result.prefetch = runtime_->prefetch.snapshot();
        }
        return result;
    }

    [[nodiscard]] fft::StftFrameRange visibleFrames() const {
        return {static_cast<std::uint64_t>(start_), static_cast<std::uint64_t>(start_ + count_)};
    }

    void beginShutdown() {
        if (!runtime_) {
            return;
        }
        timer_.stop();
        zoomPaintDelay_.stop();
        tiles_.clear();
        presentation_.clear();
        overview_.reset();
        runtime_->prefetch.clear();
        const auto source = std::move(source_);
        drain_ = std::async(std::launch::async, [runtime = std::move(runtime_), source]() mutable {
            if (source) {
                runtime->pipeline.removeSource(source->snapshot().id);
            }
            runtime.reset();
        });
        setEnabled(false);
    }

    [[nodiscard]] bool shutdownComplete() {
        return !drain_.valid() || drain_.wait_for(std::chrono::seconds::zero()) == std::future_status::ready;
    }

  protected:
    void showEvent(QShowEvent* event) override {
        QWidget::showEvent(event);
        if (runtime_) {
            timer_.start();
        }
    }

    void hideEvent(QHideEvent* event) override {
        timeDrag_.reset();
        panDrag_.reset();
        unsetCursor();
        timer_.stop();
        zoomPaintDelay_.stop();
        if (runtime_) {
            tiles_.clear();
            presentation_.clear();
            overview_.reset();
            runtime_->prefetch.clear();
            runtime_->consumer.advanceGeneration();
            planned_.reset();
            invalidateView();
            runtime_->pipeline.scheduler().notifyResourcesChanged();
        }
        QWidget::hideEvent(event);
    }

    void resizeEvent(QResizeEvent* event) override {
        QWidget::resizeEvent(event);
        dirty_ = true;
    }

    void wheelEvent(QWheelEvent* event) override {
        if (!plot().contains(event->position().toPoint()) || event->angleDelta().y() == 0) {
            QWidget::wheelEvent(event);
            return;
        }
        const auto area = plot();
        const auto factor = std::pow(0.8, event->angleDelta().y() / 120.0);
        if (event->modifiers().testFlag(Qt::ControlModifier)) {
            zoomFrequency(factor, (event->position().y() - area.top()) / area.height());
        } else {
            zoom(factor, (event->position().x() - area.left()) / area.width());
        }
        event->accept();
    }

    void mousePressEvent(QMouseEvent* event) override {
        if (event->button() == Qt::LeftButton && plot().contains(event->position().toPoint())) {
            const auto x = event->position().x();
            const auto edge = timeEdgeAt(event->position());
            if (edge || (event->modifiers().testFlag(Qt::ShiftModifier) && displayedFrames_.count() != 0)) {
                const auto drag = edge ? PlotSelectionDrag(x, timeEdges(*timeSelection_, plot(), displayedFrames_, displayedGrid_), *edge)
                                       : PlotSelectionDrag(x);
                timeDrag_ = TimeDrag{displayedFrames_, displayedGrid_, drag};
                if (timeSelectionStarted_) {
                    timeSelectionStarted_();
                }
                setCursor(edge ? Qt::SizeHorCursor : Qt::CrossCursor);
                event->accept();
                return;
            }
            panDrag_ = PanDrag{event->position(), start_, frequencyTop_, std::nullopt};
            event->accept();
        }
    }

    void mouseMoveEvent(QMouseEvent* event) override {
        if (timeDrag_) {
            timeDrag_->selection.move(event->position().x(), plot());
            update();
            event->accept();
            return;
        }
        if (panDrag_) {
            const auto delta = panDrag_->origin - event->position();
            if (!panDrag_->axis && std::max(std::abs(delta.x()), std::abs(delta.y())) >= selectionDragThreshold) {
                panDrag_->axis = std::abs(delta.y()) > std::abs(delta.x()) ? PanAxis::Frequency : PanAxis::Time;
                setCursor(Qt::ClosedHandCursor);
            }
            if (panDrag_->axis == PanAxis::Time) {
                setRange(panDrag_->startFrame + std::llround(delta.x() * count_ / plot().width()), count_);
            } else if (panDrag_->axis == PanAxis::Frequency) {
                setFrequencyView(panDrag_->frequencyTop + delta.y() * frequencySpan_ / plot().height(),
                                 frequencySpan_, FrequencyLimit::Margin);
            }
            return;
        }
        updateTimeEdgeCursor(event->position());
    }

    void mouseReleaseEvent(QMouseEvent* event) override {
        if (event->button() == Qt::LeftButton && timeDrag_) {
            timeDrag_->selection.move(event->position().x(), plot());
            if (timeDrag_->selection.moved()) {
                const auto range = draggedRange();
                if (range.count() != 0) {
                    timeSelection_ = range;
                    if (timeSelected_) {
                        timeSelected_(range);
                    }
                }
            } else if (!timeDrag_->selection.edge()) {
                clearTimeSelection();
            }
            timeDrag_.reset();
            unsetCursor();
            updateTimeEdgeCursor(event->position());
            update();
            event->accept();
            return;
        }
        if (event->button() == Qt::LeftButton && panDrag_) {
            const auto delta = panDrag_->origin - event->position();
            if (!panDrag_->axis && std::max(std::abs(delta.x()), std::abs(delta.y())) < selectionDragThreshold &&
                plot().contains(event->position().toPoint())) {
                clearTimeSelection();
            }
            if (panDrag_->axis == PanAxis::Time) {
                direction_ = StftPan::Still;
                dirty_ = true;
            }
            panDrag_.reset();
            unsetCursor();
            updateTimeEdgeCursor(event->position());
        }
    }

    void paintEvent(QPaintEvent*) override {
        QPainter painter(this);
        painter.fillRect(rect(), palette().window());
        const auto area = plot();
        displayedFrames_ = {};
        painter.fillRect(area, QColor(21, 28, 38));
        if (count_ == 0 || historyExpired_) {
            painter.setPen(Qt::white);
            const auto status = historyExpired_ ? QStringLiteral("Selected history has expired") :
                live_ ? QStringLiteral("Waiting for I/Q samples…") :
                        QStringLiteral("Recording is too short for a full STFT window");
            painter.drawText(area, Qt::AlignCenter, status);
            return;
        }
        bool sparse = false;
        int missing = 0;
        bool failed = false;
        const bool atomicReplay = atomicUpdates_ && live_;
        const bool waitingForLiveFrame = atomicReplay && !presentsExactViewport();
        const auto* previous = atomicReplay ? nullptr : previousView();
        auto viewport = visibleFrames();
        if (waitingForLiveFrame || (!atomicReplay && !previous && zoomPaintDelay_.isActive())) {
            previous = presentation_.complete();
            if (previous) {
                // Keep the held frame on its own time scale until its replacement is ready.
                viewport = previous->viewport;
            }
        }
        if (previous && !sameGrid(previous->grid, grid_)) {
            viewport = previous->viewport;
        } else if (previous && !changingDetail_) {
            const auto covered = previous->coverage();
            if (covered.end <= viewport.first || viewport.end <= covered.first) {
                // A jump with no overlap holds the last complete frame and its time axis.
                viewport = previous->viewport;
            }
        }
        displayedFrames_ = viewport;
        displayedGrid_ = previous ? previous->grid : grid_;
        const auto scale = static_cast<double>(area.width()) / static_cast<double>(viewport.count());
        const bool awaitingPlan = atomicUpdates_ && changingDetail_ && dirty_ && !presentsExactViewport();
        painter.save();
        painter.setClipRect(area);
        const auto bandTop = std::clamp(frequencyTop_, 0.0, 1.0);
        const auto bandBottom = std::clamp(frequencyTop_ + frequencySpan_, 0.0, 1.0);
        const auto displayY = [&](double bandPosition) {
            return area.top() + area.height() * std::clamp((bandPosition - frequencyTop_) / frequencySpan_, 0.0, 1.0);
        };
        const auto dataTop = displayY(bandTop);
        const auto dataBottom = displayY(bandBottom);
        const auto areaBottom = area.top() + area.height();
        const QColor blankFrequency(42, 48, 57);
        if (frequencyTop_ < 0.0) {
            painter.fillRect(QRectF(area.left(), area.top(), area.width(), dataTop - area.top()), blankFrequency);
        }
        if (frequencyTop_ + frequencySpan_ > 1.0) {
            painter.fillRect(QRectF(area.left(), dataBottom, area.width(), areaBottom - dataBottom), blankFrequency);
        }
        const auto fractionTop = 0.5 - frequencyForBandFraction(bandTop) / sampleRate_;
        const auto fractionHeight =
            (frequencyForBandFraction(bandTop) - frequencyForBandFraction(bandBottom)) / sampleRate_;
        const bool cropped = frequencyBand_ || frequencySpan_ < 1.0 || frequencyTop_ != 0.0;
        const auto paintTile = [&](fft::StftFrameRange frames, const QImage& image) {
            if (dataTop >= dataBottom) {
                return;
            }
            const auto x = area.left() +
                           (static_cast<double>(frames.first) - static_cast<double>(viewport.first)) * scale;
            const QRectF target(x, dataTop, static_cast<double>(frames.count()) * scale, dataBottom - dataTop);
            if (cropped) {
                const QRectF sourceRect(0, fractionTop * image.height(), image.width(),
                                        fractionHeight * image.height());
                painter.drawImage(target, image, sourceRect);
            } else {
                painter.drawImage(target, image);
            }
        };
        if (previous) {
            for (const auto& tile : previous->tiles) {
                paintTile(tile.frames, tile.image);
            }
        } else if (!awaitingPlan && !waitingForLiveFrame) {
            for (const auto& tile : tiles_) {
                if (tile.image.isNull()) {
                    ++missing;
                    failed = failed || tile.failed;
                    continue;
                }
                sparse = sparse || tile.showsSparse();
                paintTile(tile.exact.request().frames, tile.displayedImage());
            }
        }
        drawTimeSelection(painter, area, viewport);
        painter.setPen(QColor(160, 176, 195, 55));
        for (int i = 1; i < 4; ++i) {
            const auto x = area.left() + i * area.width() / 4;
            const auto y = area.top() + i * area.height() / 4;
            painter.drawLine(x, area.top(), x, area.bottom());
            painter.drawLine(area.left(), y, area.right(), y);
        }
        drawSelectionCenter(painter, area);
        QString status;
        if (failed || (waitingForLiveFrame && !dirty_ && std::ranges::any_of(tiles_, &Tile::failed))) {
            status = QStringLiteral("Some tiles could not be calculated");
        } else if (previous && !waitingForLiveFrame) {
            status = QStringLiteral("Preparing view…");
        } else if (sparse) {
            status = QStringLiteral("Sparse Preview · refining");
        } else if (!previous && (waitingForLiveFrame || awaitingPlan || missing > 0 || tiles_.empty())) {
            status = QStringLiteral("Calculating…");
        }
        if (!status.isEmpty()) {
            const auto tag = painter.fontMetrics().boundingRect(status).adjusted(-8, -4, 8, 4);
            const QRect badge(area.topLeft() + QPoint(8, 8), tag.size());
            painter.fillRect(badge, QColor(21, 28, 38, 225));
            painter.setPen(Qt::white);
            painter.drawText(badge, Qt::AlignCenter, status);
        }
        painter.restore();
        drawAxes(painter, area, viewport);
    }

  private:
    enum class PanAxis { Time, Frequency };
    enum class FrequencyLimit { Band, Margin };

    struct PanDrag {
        QPointF origin;
        std::int64_t startFrame;
        double frequencyTop;
        std::optional<PanAxis> axis;
    };

    struct TimeDrag {
        fft::StftFrameRange viewport;
        fft::StftDimensions grid;
        PlotSelectionDrag selection;
    };

    io::SampleRange draggedRange() const {
        const auto area = plot();
        const auto [left, right] = timeDrag_->selection.edges();
        const auto fraction = [&](double x) {
            return std::clamp((x - area.left()) / area.width(), 0.0, 1.0);
        };
        io::SampleRange range{
            {static_cast<std::uint64_t>(std::floor(sampleAt(timeDrag_->viewport, fraction(left), timeDrag_->grid)))},
            {static_cast<std::uint64_t>(std::ceil(sampleAt(timeDrag_->viewport, fraction(right), timeDrag_->grid)))}};
        if (timeDrag_->selection.edge() == SelectionEdge::Left) {
            range.end = timeSelection_->end;
        } else if (timeDrag_->selection.edge() == SelectionEdge::Right) {
            range.first = timeSelection_->first;
        }
        return range;
    }

    static std::pair<double, double> timeEdges(io::SampleRange range, const QRect& area,
                                               fft::StftFrameRange viewport, fft::StftDimensions grid) {
        const auto start = sampleAt(viewport, 0.0, grid);
        const auto end = sampleAt(viewport, 1.0, grid);
        const auto x = [&](auto sample) {
            return area.left() + static_cast<double>((sample.value - start) / (end - start)) * area.width();
        };
        return {x(range.first), x(range.end)};
    }

    std::optional<SelectionEdge> timeEdgeAt(QPointF point) const {
        if (!timeSelection_ || displayedFrames_.count() == 0) {
            return std::nullopt;
        }
        const auto area = plot();
        return selectionEdgeAt(point, area, timeEdges(*timeSelection_, area, displayedFrames_, displayedGrid_));
    }

    void updateTimeEdgeCursor(QPointF point) {
        if (timeEdgeAt(point)) {
            setCursor(Qt::SizeHorCursor);
        } else if (cursor().shape() == Qt::SizeHorCursor) {
            unsetCursor();
        }
    }

    void drawTimeSelection(QPainter& painter, const QRect& area, fft::StftFrameRange viewport) const {
        const auto selection = timeDrag_ && timeDrag_->selection.moved() ? std::optional{draggedRange()} : timeSelection_;
        if (!selection || selection->count() == 0) {
            return;
        }
        const auto [first, end] = timeEdges(*selection, area, viewport, displayedGrid_);
        const auto left = std::max(first, static_cast<double>(area.left()));
        const auto right = std::min(end, static_cast<double>(area.right() + 1));
        if (left >= right) {
            return;
        }
        painter.fillRect(QRectF(left, area.top(), right - left, area.height()), QColor(83, 207, 240, 38));
        painter.setPen(QColor(83, 207, 240));
        for (const auto edge : {first, end}) {
            if (edge >= left && edge <= right) {
                painter.drawLine(QPointF(edge, area.top()), QPointF(edge, area.bottom()));
            }
        }
    }

    void setLiveFrameBounds(const io::SourceSnapshot& snapshot) {
        if (snapshot.segments.empty()) {
            frameFloor_ = frameCount_ = 0;
            return;
        }
        const auto& segment = snapshot.segments.front();
        const auto coverage = fft::StftGrid(segment.range, grid_).containedIn(snapshot.available);
        // Every supported live display LOD has a tile width dividing this
        // alignment. Keep the expired partial tile outside the viewport.
        constexpr std::uint64_t liveTileAlignment = 512;
        frameFloor_ = coverage.first == 0 ? 0 :
            std::min(coverage.end, (1 + (coverage.first - 1) / liveTileAlignment) * liveTileAlignment);
        frameCount_ = coverage.end;
    }

    int resizedFrameCount(long double samples, int limit) const {
        const auto minimum = std::min(minimumVisibleFrames, limit);
        return static_cast<int>(std::llround(std::clamp(samples / grid_.hopSize,
                                                        static_cast<long double>(minimum),
                                                        static_cast<long double>(limit))));
    }

    void syncTimeScroll() {
        const auto start = std::max(frameFloor_, static_cast<std::uint64_t>(start_));
        updateTimeScroll(*timeScroll_, frameCount_ - frameFloor_, start - frameFloor_,
                         static_cast<std::uint64_t>(count_));
    }

    void syncFrequencyScroll() {
        const QSignalBlocker block(frequencyScroll_);
        constexpr int scrollbarUnits = 1'000'000;
        const int page = std::clamp(qRound(std::min(frequencySpan_, 1.0) * scrollbarUnits), 1, scrollbarUnits);
        frequencyScroll_->setRange(0, scrollbarUnits - page);
        frequencyScroll_->setPageStep(page);
        frequencyScroll_->setSingleStep(std::max(1, page / 10));
        frequencyScroll_->setValue(qRound(std::clamp(frequencyTop_, 0.0, 1.0) * scrollbarUnits));
        frequencyScroll_->setEnabled(frequencyScroll_->maximum() != 0);
    }

    void setFrequencyView(double top, double span, FrequencyLimit limit = FrequencyLimit::Band) {
        const auto extra = 1.0 - span;
        // A wider view can move the selected band within the plot while keeping it visible.
        const auto margin = limit == FrequencyLimit::Margin && span <= 1.0 ? span / 2.0 : 0.0;
        top = std::clamp(top, std::min(0.0, extra) - margin, std::max(0.0, extra) + margin);
        if (frequencyTop_ != top || frequencySpan_ != span) {
            frequencyTop_ = top;
            contrastDirty_ = true;
            contrastViewChanged_ = Clock::now();
            frequencySpan_ = span;
            syncFrequencyScroll();
            update();
        }
    }

    void zoomFrequency(double factor, double anchor) {
        if (sampleRate_ <= 0.0 || !std::isfinite(factor) || factor <= 0.0) {
            return;
        }
        const auto bandWidth = frequencyBand_ ? frequencyBand_->end.hz - frequencyBand_->first.hz : sampleRate_;
        // The narrowest view is one bin of the stored STFT.
        const auto minimum = std::min(1.0, sampleRate_ / (static_cast<double>(grid_.windowSize) * bandWidth));
        const auto maximum = std::max(1.0, sampleRate_ / bandWidth);
        const auto span = std::clamp(frequencySpan_ * factor, minimum, maximum);
        const bool usingMargin = frequencySpan_ <= 1.0 &&
                                 (frequencyTop_ < 0.0 || frequencyTop_ > 1.0 - frequencySpan_);
        const auto limit = usingMargin ? FrequencyLimit::Margin : FrequencyLimit::Band;
        setFrequencyView(frequencyTop_ + (frequencySpan_ - span) * anchor, span, limit);
    }

    [[nodiscard]] int maxWindow() const {
        constexpr std::uint64_t maxVisibleBins = maxVisibleFrames * 1024;
        const auto offlineLimit = std::min(maxVisibleFrames, maxVisibleBins / grid_.windowSize);
        return static_cast<int>(std::min(frameCount_ - frameFloor_, live_ ? maxLiveFrames : offlineLimit));
    }

    QString frequencyLabel(double baseband) const {
        return centerFrequency_ ? QString::number((*centerFrequency_ + baseband) / 1e6, 'f', 4) +
                                     QStringLiteral(" MHz")
                                : QString::number(baseband / 1000, 'g', 4) + QStringLiteral(" kHz");
    }

    double frequencyForBandFraction(double fraction) const {
        return frequencyBand_ ? std::lerp(frequencyBand_->end.hz, frequencyBand_->first.hz, fraction)
                              : (0.5 - fraction) * sampleRate_;
    }

    double frequencyAt(double verticalFraction) const {
        return frequencyForBandFraction(frequencyTop_ + frequencySpan_ * verticalFraction);
    }

    static long double sampleAt(fft::StftFrameRange viewport, double horizontalFraction, fft::StftDimensions grid) {
        const auto frame = static_cast<long double>(viewport.first) + static_cast<long double>(viewport.count()) *
                           horizontalFraction;
        return frame * grid.hopSize + grid.windowSize / 2.0L;
    }

    double timeAt(fft::StftFrameRange viewport, double horizontalFraction) const {
        return static_cast<double>(sampleAt(viewport, horizontalFraction, displayedGrid_) / sampleRate_);
    }

    QString cursorText(QPointF point) const {
        const auto area = plot();
        if (displayedFrames_.count() == 0 || sampleRate_ <= 0.0 || !QRectF(area).contains(point)) {
            return {};
        }
        const auto seconds = timeAt(displayedFrames_, (point.x() - area.left()) / area.width());
        const auto frequency = frequencyAt((point.y() - area.top()) / area.height());
        return QStringLiteral("%1 s; %2").arg(QString::number(seconds, 'f', 6), frequencyLabel(frequency));
    }

    QRect plot() const {
        constexpr int minimumMargin = 76;
        constexpr int labelPadding = 12;
        const auto metrics = fontMetrics();
        const auto labelWidth = [&](double frequency) { return metrics.horizontalAdvance(frequencyLabel(frequency)); };
        // Reserve room for the capture range and its blank margins during frequency pan.
        int width = std::max(labelWidth(-sampleRate_), labelWidth(sampleRate_));
        for (int tick = 0; tick <= 4; ++tick) {
            width = std::max(width, labelWidth(frequencyAt(tick / 4.0)));
        }
        const int margin = std::max(minimumMargin, width + labelPadding);
        return rect().adjusted(margin, 12, -38, -46);
    }

    void drawSelectionCenter(QPainter& painter, const QRect& area) const {
        const auto fraction = (0.5 - frequencyTop_) / frequencySpan_;
        if (!frequencyBand_ || fraction <= 0.0 || fraction >= 1.0) {
            return;
        }
        const auto y = area.top() + area.height() * fraction;
        painter.setPen(QPen(QColor(160, 176, 195, 160), 0, Qt::DashLine));
        painter.drawLine(QPointF(area.left(), y), QPointF(area.right(), y));
        const auto label = QStringLiteral("BC");
        const auto metrics = painter.fontMetrics();
        const auto width = metrics.horizontalAdvance(label) + 10;
        const auto labelY = std::max(area.top() + 2, qRound(y) - metrics.height() - 3);
        const QRect badge(area.right() - width - 6, labelY, width, metrics.height() + 2);
        painter.fillRect(badge, QColor(21, 28, 38, 225));
        painter.setPen(QColor(190, 208, 222));
        painter.drawText(badge, Qt::AlignCenter, label);
    }

    void drawAxes(QPainter& painter, const QRect& area, fft::StftFrameRange viewport) const {
        const auto frames = static_cast<double>(viewport.count());
        painter.setPen(palette().text().color());
        painter.drawRect(area);
        const auto tickSamples = static_cast<double>(displayedGrid_.hopSize) * frames / 4.0;
        const int decimals = static_cast<int>(std::clamp(
            std::ceil(std::log10(sampleRate_ / tickSamples)) + 1, frames < 256 ? 3.0 : 2.0, 9.0));
        for (int i = 0; i <= 4; ++i) {
            const auto x = area.left() + i * area.width() / 4;
            const auto y = area.top() + i * area.height() / 4;
            const auto fraction = i / 4.0;
            const auto seconds = timeAt(viewport, fraction);
            painter.drawText(QRect(x - 47, area.bottom() + 4, 94, 18), Qt::AlignCenter,
                             QString::number(seconds, 'f', decimals));
            painter.drawText(QRect(2, y - 9, area.left() - 8, 18), Qt::AlignRight | Qt::AlignVCenter,
                             frequencyLabel(frequencyAt(fraction)));
        }
        painter.drawText(QRect(area.left(), area.bottom() + 22, area.width(), 18), Qt::AlignCenter,
                         QStringLiteral("Time (s)"));
    }

    [[nodiscard]] bool presentsExactViewport() const {
        const auto pixels = static_cast<std::size_t>(std::clamp(plot().width(), 1, 1024));
        if (!level_ ||
            (dirty_ && chooseStftLod(static_cast<std::uint64_t>(count_), pixels, level_) != level_)) {
            return false;
        }
        const auto visible = visibleFrames();
        auto covered = visible.first;
        for (const auto& tile : tiles_) {
            const auto frames = tile.exact.request().frames;
            if (frames.end <= covered) {
                continue;
            }
            if (frames.first > covered || tile.failed || tile.approximate || tile.image.isNull()) {
                return false;
            }
            covered = frames.end;
            if (covered >= visible.end) {
                return true;
            }
        }
        return false;
    }

    [[nodiscard]] bool completeTarget() const {
        return !tiles_.empty() && std::ranges::all_of(tiles_, [](const Tile& tile) {
            return !tile.failed && !tile.approximate && !tile.image.isNull();
        });
    }

    [[nodiscard]] const RasterView* previousView() const {
        const auto* previous = presentation_.preview(!dirty_ && std::ranges::any_of(tiles_, &Tile::failed));
        if (previous && !sameGrid(previous->grid, grid_)) {
            return previous;
        }
        const auto visible = visibleFrames();
        // At the same scale, keep the detailed overlap while the new edge is calculated.
        // The coarser overview is useful only during a change of zoom or detail.
        if (!previous || !changingDetail_ || previous->covers(visible)) {
            return previous;
        }
        return overview_ && overview_->covers(visible) ? &*overview_ : nullptr;
    }

    [[nodiscard]] QImage retainedRaster(const fft::StftTilePlan& plan) const {
        for (const auto* view : {presentation_.complete(), overview_ ? &*overview_ : nullptr}) {
            if (!view) {
                continue;
            }
            const auto found = std::ranges::find_if(view->tiles, [&](const RasterTile& entry) {
                return entry.key == plan.key() && entry.frames == plan.request().frames;
            });
            if (found != view->tiles.end()) {
                return found->image;
            }
        }
        return {};
    }

    void rememberCompleteTarget() {
        // Current tiles already own their raster. Account for keeping a full
        // view alive after the next LOD replaces those tiles.
        const auto level = level_.value_or(0);
        const fft::StftFrameRange target{tiles_.front().exact.request().frames.first,
                                        tiles_.back().exact.request().frames.end};
        if (auto old = presentation_.takeComplete(); old && sameGrid(old->grid, grid_) &&
            (old->level != level || old->coverage() != target) &&
            (!overview_ || old->coverage().count() >= overview_->coverage().count())) {
            // Keep the widest completed range available across intermediate wheel zoom levels.
            overview_.emplace(std::move(*old));
        }
        presentation_.confirm();
        std::size_t bytes = tiles_.size() * sizeof(RasterTile);
        for (const auto& tile : tiles_) {
            bytes += static_cast<std::size_t>(tile.image.sizeInBytes());
        }
        auto memory = runtime_->compute->budget.tryReserve(
            {bytes, resources::MemoryCategory::Other, resources::MemoryAccuracy::Estimated});
        if (memory.reservation) {
            RasterView view{std::move(memory.reservation), {}, level, visibleFrames(), grid_};
            view.tiles.reserve(tiles_.size());
            for (const auto& tile : tiles_) {
                view.tiles.push_back({tile.exact.key(), tile.exact.request().frames, tile.image});
            }
            presentation_.publish(std::move(view));
        }
        recordedComplete_ = true;
        runtime_->pipeline.scheduler().notifyResourcesChanged();
    }

    void releaseDisplayedPreviews() {
        bool released = false;
        for (auto& tile : tiles_) {
            if (!tile.displayedPreview.isNull()) {
                tile.displayedPreview = {};
                tile.previewMemory = {};
                released = true;
            }
        }
        if (released && runtime_) {
            runtime_->pipeline.scheduler().notifyResourcesChanged();
        }
    }

    void invalidateView() {
        since_ = Clock::now();
        stats_ = {};
        contrastDirty_ = true;
        contrastViewChanged_ = since_;
        dirty_ = true;
    }

    void setRange(std::int64_t start, int count) {
        count = std::min(count, maxWindow());
        if (!runtime_ || count == 0) {
            return;
        }
        start = std::clamp(start, static_cast<std::int64_t>(frameFloor_), static_cast<std::int64_t>(frameCount_) - count);
        if (start == start_ && count == count_ && !historyExpired_) {
            return;
        }
        historyExpired_ = false;
        direction_ = start > start_ ? StftPan::Forward : start < start_ ? StftPan::Backward : StftPan::Still;
        const bool zoom = count != count_;
        releaseDisplayedPreviews();
        changingDetail_ = changingDetail_ || zoom;
        start_ = start;
        count_ = count;
        invalidateView();
        if (!zoom && presentsExactViewport()) {
            presentation_.confirm();
        } else {
            presentation_.requestAtomic(atomicUpdates_);
        }
        const bool waitingForPlan = atomicUpdates_ && zoom && !previousView() && !presentsExactViewport();
        if (waitingForPlan && presentation_.complete()) {
            const bool alreadyHolding = zoomPaintDelay_.isActive();
            zoomPaintDelay_.start();
            if (!alreadyHolding) {
                update();
            }
        } else {
            zoomPaintDelay_.stop();
            if (!waitingForPlan) {
                update();
            }
        }
        syncTimeScroll();
    }

    void updatePrefetch(const StftPrefetchViewport& view) {
        if (!prefetchEnabled_) {
            return;
        }
        if (changingDetail_ && previousView()) {
            runtime_->prefetch.clear();
            prefetchDeferred_ = true;
        } else {
            runtime_->prefetch.update(source_, view, group);
            prefetchDeferred_ = false;
        }
    }

    void planView() {
        dirty_ = false;
        const auto source = live_ ? liveSnapshot_ : source_->snapshot();
        if (source.segments.empty()) {
            return;
        }
        const auto segment = source.segments.front().id;
        const auto pixels = static_cast<std::size_t>(std::clamp(plot().width(), 1, 1024));
        const auto level = chooseStftLod(static_cast<std::uint64_t>(count_), pixels, level_);
        if (level != level_) {
            changingDetail_ = changingDetail_ || level_.has_value();
            presentation_.requestAtomic(atomicUpdates_ && level_.has_value());
            since_ = Clock::now();
            stats_ = {};
            level_ = level;
        }
        fft::StftTileSettings settings{static_cast<std::size_t>(grid_.windowSize),
                                       grid_.hopSize,
                                       fft::WindowType::Hann,
                                       fft::SpectrumQuantity::TonePower,
                                       rowsPerTile * static_cast<std::size_t>(grid_.windowSize) * sizeof(float),
                                       {.level = level_.value_or(0)}};
        auto sparse = settings;
        sparse.lod.mode = fft::StftLodMode::Sparse;
        sparse.lod.previewSamples = 2;
        auto geometry = source;
        geometry.available.first = source.segments.front().range.first;
        const auto origin = fft::planStftTile(geometry, segment, revision_, settings, 0);
        if (!origin) {
            return;
        }
        const auto visible = visibleFrames();
        const auto tilePlan =
            planViewportTiles(visible.first, visible.end, frameCount_, origin->key().framesPerTile);
        const auto [first, end] = tilePlan.visible;
        const StftPrefetchViewport view{segment, revision_,  settings,         first,
                                        end,     direction_, tilePlan.corridor};
        if (planned_ && planned_->settings.lod == settings.lod && planned_->firstVisibleTile == first &&
            planned_->endVisibleTile == end && (!live_ || plannedFrameEnd_ == frameCount_) &&
            std::ranges::none_of(tiles_, &Tile::failed)) {
            if (planned_->direction != direction_ || planned_->corridor != view.corridor) {
                updatePrefetch(view);
                planned_ = view;
            }
            return;
        }
        const auto* previous = previousView();
        const bool previousCoversViewport = previous && sameGrid(previous->grid, grid_) && previous->covers(visible);
        std::vector<Tile> next;
        next.reserve(static_cast<std::size_t>(end - first));
        for (auto index = first; index < end; ++index) {
            auto exact = fft::planStftTile(source, segment, revision_, settings, index);
            if (!exact) {
                continue;
            }
            const auto existing = std::ranges::find_if(
                tiles_, [&](const auto& tile) {
                    return !tile.failed && tile.exact.key() == exact->key() &&
                           tile.exact.request().frames == exact->request().frames;
                });
            if (existing != tiles_.end()) {
                next.push_back(std::move(*existing));
                continue;
            }
            auto image = retainedRaster(*exact);
            std::optional<fft::StftTilePlan> preview;
            if (image.isNull() && !previousCoversViewport && settings.lod.level >= 2 &&
                !runtime_->pipeline.contains(*exact)) {
                preview = fft::planStftTile(source, segment, revision_, sparse, index);
            }
            Tile tile{std::move(*exact), std::move(preview)};
            tile.image = std::move(image);
            next.push_back(std::move(tile));
        }
        tiles_ = std::move(next); // obsolete subscriptions cancel here
        recordedComplete_ = false;
        for (auto& tile : tiles_) {
            if (tile.preview && tile.image.isNull() && !tile.previewHandle && !tile.exactHandle &&
                !runtime_->pipeline.contains(tile.exact)) {
                tile.previewHandle = submit(*tile.preview);
            }
        }
        for (auto& tile : tiles_) {
            if ((tile.image.isNull() || tile.approximate) && !tile.exactHandle) {
                tile.exactHandle = submit(tile.exact);
                tile.failed = !tile.exactHandle;
            }
        }
        updatePrefetch(view);
        planned_ = view;
        plannedFrameEnd_ = frameCount_;
    }

    StftRequestHandle submit(const fft::StftTilePlan& plan) {
        return runtime_->pipeline.submit(source_, plan, runtime_->consumer, priority, group).request;
    }

    bool acceptImage(Tile& tile, bool holdSparse) {
        if (!tile.image.isNull() && !tile.approximate) {
            return false;
        }
        auto lease = tile.exactHandle.acquire();
        const bool approximate = !lease;
        if (!lease && tile.image.isNull()) {
            lease = tile.previewHandle.acquire();
        }
        if (!lease) {
            if (tile.exactHandle) {
                const auto done = tile.exactHandle.completion();
                if (done.wait_for(std::chrono::seconds::zero()) == std::future_status::ready) {
                    const auto outcome = done.get();
                    tile.failed = outcome != TaskOutcome::Completed;
                    if (!tile.failed) {
                        tile.exactHandle = submit(tile.exact);
                        tile.failed = !tile.exactHandle;
                    }
                }
            }
            return tile.failed;
        }
        if (holdSparse && tile.approximate && !approximate) {
            // Keep a visible Sparse tile while its Exact replacement is being assembled.
            auto memory = runtime_->compute->budget.tryReserve(
                {static_cast<std::size_t>(tile.image.sizeInBytes()), resources::MemoryCategory::Other,
                 resources::MemoryAccuracy::Estimated});
            if (memory.reservation) {
                tile.previewMemory = std::move(memory.reservation);
                tile.displayedPreview = std::move(tile.image);
            }
        }
        tile.image = makeImage(*lease);
        tile.image.setColorTable(colors_);
        tile.approximate = approximate;
        if (approximate) {
            for (const auto& row : lease->metadata().coverage) {
                tile.observed += static_cast<qint64>(row.observedFrames);
                tile.available += static_cast<qint64>(row.availableFrames);
            }
        } else {
            runtime_->prefetch.markUsed(tile.exact);
            tile.previewHandle = {};
        }
        return true;
    }

    void updateAutoContrast() {
        using namespace std::chrono_literals;
        const auto now = Clock::now();
        if (!autoContrast_ || !contrastDirty_ || panDrag_ || now - lastContrast_ < 200ms ||
            (!live_ && now - contrastViewChanged_ < 120ms)) {
            return;
        }
        lastContrast_ = now;
        contrastDirty_ = false;
        const auto bandFraction = [&](double edge) {
            const auto bandPosition = std::clamp(frequencyTop_ + frequencySpan_ * edge, 0.0, 1.0);
            return std::clamp(frequencyForBandFraction(bandPosition) / sampleRate_ + 0.5, 0.0, 1.0);
        };
        const auto high = bandFraction(0.0);
        const auto low = bandFraction(1.0);
        if (high <= low) {
            return;
        }

        const auto visible = visibleFrames();
        const auto aggregation = fft::stftFramesPerAggregate(level_.value_or(0));
        const auto dx = static_cast<int>(1 + (visible.count() - 1) / (aggregation * 512));
        using Histogram = std::array<unsigned, 256>;
        Histogram pixels{};
        Histogram columnPeaks{};
        std::vector<std::pair<uchar, uchar>> peaks;
        for (const auto& tile : tiles_) {
            const auto frames = tile.exact.request().frames;
            const auto first = std::max(visible.first, frames.first);
            const auto end = std::min(visible.end, frames.end);
            if (first >= end) {
                continue;
            }

            // Anchor the sampling grid to the data so a small pan keeps the same samples.
            const auto& image = tile.image;
            const auto columns = static_cast<double>(image.width()) / static_cast<double>(frames.count());
            const int x0 = static_cast<int>(std::floor(static_cast<double>(first - frames.first) * columns));
            const int x1 = std::min(image.width(),
                                    static_cast<int>(std::ceil(static_cast<double>(end - frames.first) * columns)));
            const int y0 = static_cast<int>(std::floor((1.0 - high) * image.height()));
            const int y1 = static_cast<int>(std::ceil((1.0 - low) * image.height()));
            const int dy = std::max(1, (y1 - y0 + 511) / 512);
            const auto columnOffset = static_cast<int>((frames.first / aggregation + static_cast<unsigned>(x0)) %
                                                       static_cast<unsigned>(dx));
            const int firstX = x0 + (dx - columnOffset) % dx;
            const int firstY = y0 + (dy - y0 % dy) % dy;
            peaks.assign(static_cast<std::size_t>(image.width()), {});
            for (int y = firstY; y < y1; y += dy) {
                const auto* row = image.constScanLine(y);
                for (int x = firstX; x < x1; x += dx) {
                    const auto value = row[x];
                    ++pixels[value];
                    auto& [strongest, second] = peaks[static_cast<std::size_t>(x)];
                    if (value >= strongest) {
                        second = strongest;
                        strongest = value;
                    } else {
                        second = std::max(second, value);
                    }
                }
            }
            // A trace can cover few pixels but be present in many columns. The
            // second bin keeps one isolated bright bin from setting every column's peak.
            for (int x = firstX; x < x1; x += dx) {
                const auto [strongest, second] = peaks[static_cast<std::size_t>(x)];
                ++columnPeaks[second != 0 ? second : strongest];
            }
        }

        const auto percentileDb = [](const Histogram& histogram, double part) -> std::optional<int> {
            // Index zero is missing data, not a low-power observation.
            const auto samples = std::accumulate(histogram.begin() + 1, histogram.end(), 0U);
            if (samples == 0) {
                return std::nullopt;
            }
            const auto rank = static_cast<unsigned>(std::ceil(samples * part));
            unsigned cumulative = 0;
            for (std::size_t i = 1; i < histogram.size(); ++i) {
                cumulative += histogram[i];
                if (cumulative >= rank) {
                    return imageFloorDb + qRound(-imageFloorDb * static_cast<double>(i - 1) / 254.0);
                }
            }
            return std::nullopt;
        };
        const auto background = percentileDb(pixels, 0.5);
        if (!background) {
            return;
        }
        const int brightPixels = percentileDb(pixels, 0.995).value_or(*background);
        const int tracePeak = percentileDb(columnPeaks, 0.98).value_or(brightPixels);
        const int ceiling = std::clamp(std::max({brightPixels + 1, tracePeak + 3, *background + 24}),
                                       imageFloorDb + minimumContrastDb, 0);
        constexpr int maxAutoRangeDb = 34;
        const int floor = std::clamp(std::max(*background + 8, ceiling - maxAutoRangeDb),
                                     imageFloorDb, ceiling - minimumContrastDb);
        const DisplayLevels levels{floor, ceiling};
        if (std::abs(levels.low - activeLevels_.low) < 2 && std::abs(levels.high - activeLevels_.high) < 2) {
            return;
        }
        activeLevels_ = levels;
        applyColors();
        if (autoLevelsChanged_) {
            autoLevelsChanged_(levels);
        }
    }

    void tick() {
        if (!source_ || count_ == 0 || historyExpired_) {
            return;
        }
        const bool showingPrevious = previousView() != nullptr;
        const bool replanned = dirty_;
        if (dirty_) {
            planView();
        }
        const bool holdSparse = atomicUpdates_ && previousView() == nullptr &&
                                std::ranges::none_of(tiles_, &Tile::failed);
        bool redraw = false;
        int ready = 0;
        for (auto& tile : tiles_) {
            if (!tile.failed && acceptImage(tile, holdSparse)) {
                redraw = true;
                if (++ready == 4) {
                    break;
                }
            }
        }
        const bool complete = completeTarget();
        const bool failed = std::ranges::any_of(tiles_, &Tile::failed);
        if (complete || failed) {
            releaseDisplayedPreviews();
        }
        if (complete) {
            contrastDirty_ = contrastDirty_ || replanned || redraw;
            updateAutoContrast();
            changingDetail_ = false;
            if (!recordedComplete_) {
                rememberCompleteTarget();
            } else {
                if (auto* saved = presentation_.complete()) {
                    saved->viewport = visibleFrames();
                }
                presentation_.confirm();
            }
        }
        const bool keepsPrevious = previousView() != nullptr;
        if (zoomPaintDelay_.isActive()) {
            if (keepsPrevious || complete || failed) {
                zoomPaintDelay_.stop();
                update();
            } else {
                return;
            }
        }
        if (prefetchDeferred_ && !keepsPrevious && planned_) {
            updatePrefetch(*planned_);
        }
        // Report the quality currently being presented, including a brief Sparse Preview.
        qint64 observed = 0;
        qint64 available = 0;
        const auto elapsed =
            std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - since_).count();
        for (const auto& tile : tiles_) {
            if (keepsPrevious || tile.image.isNull()) {
                continue;
            }
            if (tile.showsSparse()) {
                if (!stats_.firstPreviewNs) {
                    stats_.firstPreviewNs = elapsed;
                }
                observed += tile.observed;
                available += tile.available;
            } else if (!stats_.firstExactNs) {
                stats_.firstExactNs = elapsed;
            }
        }
        if (available > 0) {
            stats_.observedFrames = observed;
            stats_.availableFrames = available;
        }
        // A replan can recover rasters immediately without accepting an
        // image from a completed job. Publish that view, or wait for data.
        const bool replannedWithContent = replanned &&
            (!atomicUpdates_ || !changingDetail_ || std::ranges::any_of(tiles_, [](const Tile& tile) {
                return tile.failed || !tile.image.isNull();
            }));
        if (showingPrevious != keepsPrevious || (!keepsPrevious && (redraw || replannedWithContent))) {
            update();
        }
    }

    std::unique_ptr<Runtime> runtime_;
    QScrollBar* timeScroll_;
    QScrollBar* frequencyScroll_;
    std::future<void> drain_;
    std::shared_ptr<const io::IIqDataSource> source_;
    std::vector<Tile> tiles_;
    ViewportPresentation<RasterView> presentation_;
    std::optional<RasterView> overview_;
    QTimer timer_;
    QTimer zoomPaintDelay_;
    fft::StftDimensions grid_ = defaultStft;
    fft::StftDimensions displayedGrid_ = defaultStft;
    DisplayLevels activeLevels_ = defaultLevels;
    QList<QRgb> colors_ = colorTable(defaultLevels, false);
    std::function<void(DisplayLevels)> autoLevelsChanged_;
    Clock::time_point lastContrast_{};
    Clock::time_point contrastViewChanged_{};
    bool autoContrast_{};
    bool grayscale_{};
    bool contrastDirty_ = true;
    std::optional<std::uint8_t> level_;
    std::optional<StftPrefetchViewport> planned_;
    SpectrogramPrototype::Snapshot stats_;
    Clock::time_point since_{};
    std::optional<PanDrag> panDrag_;
    std::int64_t start_{};
    int count_{};
    std::uint64_t frameCount_{};
    std::uint64_t frameFloor_{};
    std::uint64_t plannedFrameEnd_{};
    io::SourceSnapshot liveSnapshot_;
    int liveFrames_ = defaultLiveFrames;
    bool live_{};
    bool followLive_{};
    bool historyExpired_{};
    double sampleRate_{};
    std::optional<double> centerFrequency_;
    std::optional<coordinates::BasebandBand> frequencyBand_;
    // Normalized coordinates measured downwards from the upper edge of the allowed band.
    double frequencyTop_{};
    double frequencySpan_ = 1.0;
    fft::StftFrameRange displayedFrames_{};
    std::optional<TimeDrag> timeDrag_;
    std::optional<io::SampleRange> timeSelection_;
    std::function<void()> timeSelectionStarted_;
    std::function<void(std::optional<io::SampleRange>)> timeSelected_;
    const std::uint64_t revision_ = 1;
    StftPan direction_ = StftPan::Still;
    bool dirty_ = true;
    bool recordedComplete_ = false;
    bool prefetchDeferred_ = false;
    bool changingDetail_ = false;
    bool atomicUpdates_ = true;
    bool prefetchEnabled_ = true;
    PlotCursorHint cursorHint_;
};

SpectrogramPrototype::SpectrogramPrototype(QWidget* parent, std::shared_ptr<ViewerCompute> compute)
    : QWidget(parent), canvas_(new SpectrogramCanvas(this, std::move(compute))) {
    auto* layout = new QVBoxLayout(this);
    auto* settings = new QHBoxLayout;
    layout->addLayout(settings);
    auto* fftSize = new QComboBox(this);
    fftSize->setObjectName(QStringLiteral("spectrogramFftSize"));
    fftSize->setToolTip(QStringLiteral("Hann window size in I/Q samples."));
    for (const auto size : {128, 256, 512, 1024, 2048, 4096}) {
        fftSize->addItem(QString::number(size), size);
    }
    fftSize->setCurrentIndex(fftSize->findData(static_cast<int>(defaultStft.windowSize)));
    auto* hop = new QSpinBox(this);
    hop->setObjectName(QStringLiteral("spectrogramHop"));
    hop->setToolTip(QStringLiteral("Number of I/Q samples between STFT windows."));
    hop->setRange(1, static_cast<int>(defaultStft.windowSize));
    hop->setValue(static_cast<int>(defaultStft.hopSize));
    hop->setKeyboardTracking(false);
    auto* palette = new QComboBox(this);
    palette->addItems({QStringLiteral("Color"), QStringLiteral("Grayscale")});
    auto* autoContrast = new QCheckBox(QStringLiteral("Auto contrast"), this);
    autoContrast->setObjectName(QStringLiteral("spectrogramAutoContrast"));
    autoContrast->setToolTip(QStringLiteral("Estimate display levels from the visible time and frequency range."));

    const auto levelControl = [this](const QString& name, const QString& hint, int minimum, int maximum, int value) {
        auto* level = new QSpinBox(this);
        level->setObjectName(name);
        level->setToolTip(hint);
        level->setRange(minimum, maximum);
        level->setValue(value);
        level->setKeyboardTracking(false);
        level->setSuffix(QStringLiteral(" dBFS"));
        return level;
    };
    auto* low = levelControl(QStringLiteral("spectrogramLowLevel"), QStringLiteral("Lower display level."),
                             imageFloorDb, -1, defaultLevels.low);
    auto* high = levelControl(QStringLiteral("spectrogramHighLevel"), QStringLiteral("Upper display level."),
                              imageFloorDb + 1, 0, defaultLevels.high);
    const auto addSetting = [this, settings](const QString& name, QWidget* control) {
        auto* label = new QLabel(name, this);
        label->setBuddy(control);
        settings->addWidget(label);
        settings->addWidget(control);
    };
    addSetting(QStringLiteral("FFT"), fftSize);
    addSetting(QStringLiteral("Hop"), hop);
    settings->addWidget(palette);
    settings->addWidget(autoContrast);
    addSetting(QStringLiteral("Low"), low);
    addSetting(QStringLiteral("High"), high);
    settings->addStretch();
    auto* controls = new QHBoxLayout;
    layout->addLayout(controls);
    auto* zoomIn = new QPushButton(QStringLiteral("Zoom in"), this);
    zoomIn->setObjectName(QStringLiteral("spectrogramZoomIn"));
    zoomIn->setToolTip(QStringLiteral("Show a shorter time interval."));
    auto* zoomOut = new QPushButton(QStringLiteral("Zoom out"), this);
    zoomOut->setToolTip(QStringLiteral("Show a longer time interval."));
    auto* reset = new QPushButton(QStringLiteral("Fit time window"), this);
    reset->setToolTip(QStringLiteral("Restore the widest time view."));
    auto* fitFrequency = new QPushButton(QStringLiteral("Fit frequency"), this);
    fitFrequency->setObjectName(QStringLiteral("spectrogramFitFrequency"));
    fitFrequency->setToolTip(QStringLiteral("Show the entire selected frequency band."));
    centerFrequencyButton_ = new QPushButton(QStringLiteral("Center on Fc"), this);
    centerFrequencyButton_->setObjectName(QStringLiteral("spectrogramCenterOnFc"));
    centerFrequencyButton_->setEnabled(false);
    fullBandButton_ = new QPushButton(QStringLiteral("Full band"), this);
    fullBandButton_->setObjectName(QStringLiteral("spectrogramFullBand"));
    fullBandButton_->setToolTip(QStringLiteral("Clear the Full Span selection and show the capture band."));
    fullBandButton_->setEnabled(false);
    auto* goTo = new QPushButton(QStringLiteral("Go to time…"), this);
    goTo->setToolTip(QStringLiteral("Set the start of the visible time interval."));
    const auto option = [&](const QString& name, const QString& id, const QString& hint, auto setter) {
        auto* check = new QCheckBox(name, this);
        check->setObjectName(id);
        check->setToolTip(hint);
        check->setChecked(true);
        controls->addWidget(check);
        connect(check, &QCheckBox::toggled, canvas_, setter);
    };
    option(QStringLiteral("Atomic updates"), QStringLiteral("spectrogramAtomicUpdates"),
           QStringLiteral("Show the new view when its visible tiles are ready."),
           &SpectrogramCanvas::setAtomicUpdates);
    option(QStringLiteral("Prefetch ±50%"), QStringLiteral("spectrogramPrefetch"),
           QStringLiteral("Prepare nearby tiles on both sides at lower priority."),
           &SpectrogramCanvas::setPrefetchEnabled);
    controls->addStretch();
    controls->addWidget(zoomIn);
    controls->addWidget(zoomOut);
    controls->addWidget(reset);
    controls->addWidget(fitFrequency);
    controls->addWidget(centerFrequencyButton_);
    controls->addWidget(fullBandButton_);
    controls->addWidget(goTo);
    auto* plotLayout = new QHBoxLayout;
    plotLayout->addWidget(canvas_, 1);
    plotLayout->addWidget(canvas_->frequencyScroll());
    layout->addLayout(plotLayout, 1);
    layout->addWidget(canvas_->timeScroll());

    const auto changeGrid = [this, fftSize, hop] {
        const auto size = fftSize->currentData().toInt();
        const QSignalBlocker blocker(hop);
        hop->setMaximum(size);
        canvas_->setGrid(size, hop->value());
    };
    connect(fftSize, &QComboBox::currentIndexChanged, canvas_, changeGrid);
    connect(hop, &QSpinBox::valueChanged, canvas_, changeGrid);

    const auto setLevelControls = [low, high](DisplayLevels levels) {
        const QSignalBlocker blockLow(low);
        const QSignalBlocker blockHigh(high);
        low->setValue(levels.low);
        high->setValue(levels.high);
    };
    canvas_->onAutoLevels(setLevelControls);
    const auto applyDisplay = [this, palette, autoContrast, low, high] {
        canvas_->setDisplayOptions({low->value(), high->value()}, palette->currentIndex() == 1,
                                   autoContrast->isChecked());
    };
    connect(palette, &QComboBox::currentIndexChanged, canvas_, applyDisplay);
    connect(low, &QSpinBox::valueChanged, canvas_, [low, high, setLevelControls, applyDisplay](int value) {
        setLevelControls({value, std::max(high->value(), value + 1)});
        applyDisplay();
    });
    connect(high, &QSpinBox::valueChanged, canvas_, [low, setLevelControls, applyDisplay](int value) {
        setLevelControls({std::min(low->value(), value - 1), value});
        applyDisplay();
    });
    connect(autoContrast, &QCheckBox::toggled, canvas_,
            [this, low, high, palette, setLevelControls, manual = defaultLevels](bool enabled) mutable {
        if (enabled) {
            manual = {low->value(), high->value()};
        } else {
            setLevelControls(manual);
        }
        low->setReadOnly(enabled);
        high->setReadOnly(enabled);
        canvas_->setDisplayOptions(manual, palette->currentIndex() == 1, enabled);
    });
    connect(zoomIn, &QPushButton::clicked, canvas_, [this] { canvas_->zoom(0.5, 0.5); });
    connect(zoomOut, &QPushButton::clicked, canvas_, [this] { canvas_->zoom(2.0, 0.5); });
    connect(reset, &QPushButton::clicked, canvas_, &SpectrogramCanvas::reset);
    connect(fitFrequency, &QPushButton::clicked, canvas_, &SpectrogramCanvas::fitFrequency);
    connect(centerFrequencyButton_, &QPushButton::clicked, canvas_, &SpectrogramCanvas::centerFrequency);
    connect(goTo, &QPushButton::clicked, canvas_, &SpectrogramCanvas::goToTime);
    updateFrequencyBandControls(false);
}

void SpectrogramPrototype::setSource(std::shared_ptr<const io::IIqDataSource> source, bool live) {
    canvas_->setSource(std::move(source), live);
    updateFrequencyBandControls(false);
    centerFrequencyButton_->setEnabled(canvas_->canCenterFrequency());
}

void SpectrogramPrototype::setFrequencyBand(std::optional<coordinates::BasebandBand> band) {
    canvas_->setFrequencyBand(band);
    updateFrequencyBandControls(band.has_value());
}

void SpectrogramPrototype::updateFrequencyBandControls(bool hasBand) {
    fullBandButton_->setEnabled(hasBand);
    centerFrequencyButton_->setText(hasBand ? QStringLiteral("Center band") : QStringLiteral("Center on Fc"));
    centerFrequencyButton_->setToolTip(hasBand ? QStringLiteral("Center the frequency view on the Full Span selection.") :
                                                QStringLiteral("Center the frequency view on the capture center (Fc)."));
}

void SpectrogramPrototype::onFullBand(std::function<void()> handler) {
    connect(fullBandButton_, &QPushButton::clicked, this, std::move(handler));
}

void SpectrogramPrototype::onTimeSelection(std::function<void()> started,
                                           std::function<void(std::optional<io::SampleRange>)> selected) {
    canvas_->onTimeSelection(std::move(started), std::move(selected));
}

void SpectrogramPrototype::refreshLive(const io::SourceSnapshot& snapshot, bool follow) {
    canvas_->refreshLive(snapshot, follow);
    centerFrequencyButton_->setEnabled(canvas_->canCenterFrequency());
}

void SpectrogramPrototype::clearTimeSelection() { canvas_->clearTimeSelection(); }

void SpectrogramPrototype::beginShutdown() {
    setEnabled(false);
    canvas_->beginShutdown();
}

bool SpectrogramPrototype::shutdownComplete() { return canvas_->shutdownComplete(); }

SpectrogramPrototype::Snapshot SpectrogramPrototype::snapshot() { return canvas_->snapshot(); }

fft::StftFrameRange SpectrogramPrototype::visibleFrames() const { return canvas_->visibleFrames(); }

} // namespace iqscope::app
