#include "SpectrogramPrototype.hpp"
#include "SpectrogramSurface.hpp"
#ifdef IQSCOPE_PROFILING
#include "ViewerWheelTrace.hpp"
#endif
#include <QKeyEvent>
#include <QGuiApplication>
#include "PlotCursorHint.hpp"
#include "PlotSelectionDrag.hpp"
#include "ViewerCompute.hpp"
#include "ViewerPlotLayout.hpp"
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
#include <cstdint>
#include <limits>
#include <numeric>

namespace iqscope::app {
namespace {

using Clock = std::chrono::steady_clock;
constexpr fft::StftDimensions defaultStft{256, 64};
// Initial file view only. Fit and manual zoom use the available STFT interval.
constexpr std::uint64_t initialVisibleFrames = demoSpectrogramFrames;
// Limit the rendered time/frequency cells, not the number of input frames.
constexpr std::uint64_t maxVisibleRasterBins = 8ULL * 1024 * 1024;
constexpr std::uint64_t maxLiveFrames = 1024;
// Avoid flooding the visible queue with exact tiles for a very dense grid.
constexpr auto maxExactVisibleFrames = 64 * fft::maxExactStftFramesPerTile;
// A Sparse overview can have many narrow tiles on grids shared with Exact.
constexpr int overviewBatchSize = 32;
constexpr int defaultLiveFrames = 256;
constexpr std::int64_t minimumVisibleFrames = 16;
constexpr int rowsPerTile = 64;
constexpr int imageFloorDb = -150;
constexpr int minimumContrastDb = 15;

using DisplayLevels = SpectrogramLevels;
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

struct PreparedRaster {
    resources::MemoryReservation memory;
    RasterTile tile;
};

struct RasterView {
    resources::MemoryReservation memory;
    std::vector<RasterTile> tiles;
    std::uint8_t level;
    io::SampleRange samples{};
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
            const auto bounds = viewFrameBounds();
            const auto span = std::min(count_, maxWindow());
            const auto room = bounds.count() - static_cast<std::uint64_t>(span);
            const auto offset = timeScrollOffset(value, timeScroll_->maximum(), room);
            setRange(static_cast<std::int64_t>(bounds.first + offset), span);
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
            clearRasterPrefetch();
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
        displayedSamples_ = {};
        extendedWindow_ = 0;
        timeDrag_.reset();
        panDrag_.reset();
        timeSelection_.reset();
        inactiveSelection_.reset();
        inactiveViewport_ = {};
        overviewLimit_.reset();
        timeLimit_.reset();
        cursorHint_.reset();
        frequencyBand_.reset();
        setFrequencyView(0.0, 1.0);
        centerFrequency_.reset();
        if (source_) {
            const auto sourceState = source_->snapshot();
            if (!live_ && !sourceState.segments.empty()) {
                const auto& segment = sourceState.segments.front();
                frameCount_ = fft::StftGrid(segment.range, grid_).frameCount();
                sampleRate_ = segment.metadata.sampleRateHz;
                centerFrequency_ = segment.metadata.centerFrequencyHz;
            }
            const auto changed = runtime_->pipeline.advanceRevision(sourceState.id, revision_);
            Q_ASSERT(changed);
            (void)changed;
        }
        start_ = 0;
        count_ = std::min<std::int64_t>(initialVisibleFrames, maxWindow());
        visibleSamples_ = frameSamples(visibleFrames(), grid_);
        syncTimeScroll();
        unsetCursor();
        level_.reset();
        planned_.reset();
        invalidateView();
        update();
    }

    void refreshLive(const io::SourceSnapshot& sourceState, bool follow) {
        if (!live_ || !source_ || sourceState.segments.empty()) {
            return;
        }
        const auto oldEnd = frameCount_;
        const auto oldFloor = frameFloor_;
        const auto& segment = sourceState.segments.front();
        setLiveFrameBounds(sourceState);
        followLive_ = follow;
        sampleRate_ = segment.metadata.sampleRateHz;
        centerFrequency_ = segment.metadata.centerFrequencyHz;
        liveSnapshot_ = sourceState;
        if (frameCount_ == frameFloor_) {
            return;
        }
        if (follow && !sourceState.completed && isVisible() && count_ != 0 &&
            static_cast<std::uint64_t>(start_) >= frameFloor_ && !presentsTargetViewport() &&
            (dirty_ || !tiles_.empty()) && std::ranges::none_of(tiles_, &Tile::failed)) {
            // Finish the current viewport before jumping to the latest publication.
            // Do not repeatedly cancel visible work if the renderer falls behind.
            syncTimeScroll();
            return;
        }
        if (timeLimit_) {
            const auto bounds = viewFrameBounds();
            if (bounds.count() == 0) {
                historyExpired_ = true;
                update();
            } else {
                const auto span = count_ > 0 ? count_ : maxWindow();
                setRange(start_, span);
            }
        } else if (follow || count_ == 0) {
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
        surfaceDirty_ = true;
        contrastDirty_ = true;
        setFrequencyView(0.0, 1.0);
        cursorHint_.reset();
        update();
    }

    void onTimeSelection(std::function<void()> started, std::function<void(std::optional<io::SampleRange>)> selected) {
        timeSelectionStarted_ = std::move(started);
        timeSelected_ = std::move(selected);
    }

    void notifyTimeSelection() {
        // Only the 2D interval drives other instruments. The 3D interval
        // measures a duration inside that parent interval.
        if (surfaceMode_)
            return;
        inactiveSelection_.reset();
        inactiveViewport_ = {};
        if (timeSelected_)
            timeSelected_(timeSelection_);
    }

    void clearActiveSelection() {
        if (timeDrag_) {
            timeDrag_.reset();
            unsetCursor();
        }
        if (timeSelection_) {
            timeSelection_.reset();
            notifyTimeSelection();
            update();
        }
    }

    void clearTimeSelection() {
        if (surfaceMode_ && inactiveSelection_) {
            inactiveSelection_.reset();
            inactiveViewport_ = {};
            timeLimit_ = overviewLimit_;
            if (timeSelected_)
                timeSelected_(std::nullopt);
            invalidateView();
            syncTimeScroll();
        }
        clearActiveSelection();
    }

    void setTimeLimit(std::optional<io::SampleRange> range) {
        if (overviewLimit_ == range) {
            return;
        }
        overviewLimit_ = range;
        clearTimeSelection();
        inactiveSelection_.reset();
        inactiveViewport_ = {};
        timeLimit_ = range;
        extendedWindow_ = 0;
        panDrag_.reset();
        unsetCursor();
        presentation_.clear();
        overview_.reset();
        zoomPaintDelay_.stop();

        const auto bounds = viewFrameBounds();
        const auto span = maxWindow();
        if (span > 0) {
            setRange(range ? static_cast<std::int64_t>(bounds.first) : start_,
                     range || count_ == 0 ? span : count_);
        } else {
            count_ = 0;
            visibleSamples_ = {};
            start_ = static_cast<std::int64_t>(bounds.first);
            historyExpired_ = false;
            if (runtime_) {
                runtime_->prefetch.clear();
            }
            clearRasterPrefetch();
            tiles_.clear();
            planned_.reset();
        }
        syncTimeScroll();
        update();
    }

    void setGrid(int window, int hop) {
        const fft::StftDimensions grid{static_cast<std::uint64_t>(window), static_cast<std::uint64_t>(hop)};
        if (sameGrid(grid, grid_)) {
            return;
        }

        const auto samples = visibleSamples_;
        const auto liveSpan = static_cast<long double>(liveFrames_) * grid_.hopSize;
        grid_ = grid;
        liveFrames_ = resizedFrameCount(liveSpan, maxLiveFrames);
        if (!source_ || !runtime_) {
            return;
        }

        const auto sourceState = live_ ? liveSnapshot_ : source_->snapshot();
        if (live_) {
            setLiveFrameBounds(sourceState);
        } else {
            frameCount_ = sourceState.segments.empty()
                              ? 0
                              : fft::StftGrid(sourceState.segments.front().range, grid_).frameCount();
        }

        const auto bounds = viewFrameBounds();
        extendedWindow_ = 0;
        if (live_ && followLive_) {
            count_ = std::min(liveFrames_, maxWindow());
            start_ = static_cast<std::int64_t>(bounds.end) - count_;
            visibleSamples_ = frameSamples(visibleFrames(), grid_);
        } else {
            restoreSampleViewport(samples, bounds);
        }

        historyExpired_ = false;
        runtime_->prefetch.clear();
        clearRasterPrefetch();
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

    void onLevelsChanged(std::function<void(DisplayLevels)> handler) { levelsChanged_ = std::move(handler); }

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
        for (auto& prepared : preparedRasters_) {
            prepared.tile.image.setColorTable(colors_);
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
            presentation_.requestAtomic(!presentsTargetViewport());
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
            clearRasterPrefetch();
            prefetchDeferred_ = false;
        } else if (planned_) {
            updatePrefetch(*planned_);
        }
    }

    [[nodiscard]] QScrollBar* timeScroll() const { return timeScroll_; }
    [[nodiscard]] QScrollBar* frequencyScroll() const { return frequencyScroll_; }

    void reset() {
        extendedWindow_ = 0;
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
        const auto bounds = viewFrameBounds();
        if (bounds.count() < static_cast<std::uint64_t>(count_)) {
            return;
        }
        bool accepted = false;
        const double seconds =
            QInputDialog::getDouble(this, QStringLiteral("Go to time"), QStringLiteral("Window start (s)"),
                                    toSeconds(start_), toSeconds(static_cast<std::int64_t>(bounds.first)),
                                    toSeconds(static_cast<std::int64_t>(bounds.end) - count_), 9, &accepted);
        if (accepted) {
            setRange(std::llround(seconds / frameSeconds), count_);
        }
    }

    void zoom(ViewZoom viewZoom) {
        const auto [factor, anchor] = viewZoom;
        if (count_ == 0 || factor <= 0 || !std::isfinite(factor)) {
            return;
        }
        const auto maxCount = maxWindow();
        const auto lower = std::min(minimumVisibleFrames, maxCount);
        const auto scaled = static_cast<long double>(count_) * factor;
        const auto newCount = std::llround(
            std::clamp(scaled, static_cast<long double>(lower), static_cast<long double>(maxCount)));
        if (live_) liveFrames_ = newCount;
        const auto newStart = start_ + std::llround(static_cast<long double>(count_ - newCount) * anchor);
        setRange(newStart, newCount);
    }

    [[nodiscard]] SpectrogramPrototype::Snapshot snapshot() {
        auto result = stats_;
        result.prefetchedRasters = preparedRasters_.size();
        result.rasterPrefetchHits = rasterPrefetchHits_;
        result.visibleRasterBuilds = visibleRasterBuilds_;
#ifdef IQSCOPE_PROFILING
        result.rasterBuildNs = rasterBuildNs_;
#endif
        result.showingPreviousView = previousView() != nullptr;
        result.fullViewReady = !historyExpired_ && !result.showingPreviousView && presentsTargetViewport();
        if (runtime_) {
            result.scheduler = runtime_->pipeline.scheduler().snapshot();
            result.prefetch = runtime_->prefetch.snapshot();
        }
        return result;
    }

    [[nodiscard]] io::SampleRange visibleSamples() const { return visibleSamples_; }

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
        clearRasterPrefetch();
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
        if (surfaceMode_) {
            setFocus(Qt::TabFocusReason);
        }
        if (runtime_) {
            timer_.start();
        }
    }

    void hideEvent(QHideEvent* event) override {
        if (surface_) {
            surface_->stopMotion();
        }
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
            clearRasterPrefetch();
            runtime_->consumer.advanceGeneration();
            planned_.reset();
            invalidateView();
            runtime_->pipeline.scheduler().notifyResourcesChanged();
        }
        QWidget::hideEvent(event);
    }

    void mouseDoubleClickEvent(QMouseEvent* event) override {
        if (surface_ && surface_->isVisible() && event->button() == Qt::MiddleButton) {
            panDrag_.reset();
            unsetCursor();
            surface_->resetCamera();
            return;
        }
        QWidget::mouseDoubleClickEvent(event);
    }

    void resizeEvent(QResizeEvent* event) override {
        if (surface_)
            surface_->setGeometry(rect());
        QWidget::resizeEvent(event);
        dirty_ = true;
    }

    QPointF mapped(QPointF point) const {
        if (!surface_ || !surface_->isVisible())
            return point;
        const auto f = surface_->dataPoint(point);
        const auto area = plot();
        return area.topLeft() + QPointF(std::clamp(f.x(), 0., 1.) * (area.width() - 1),
                                        std::clamp(1 - f.y(), 0., 1.) * (area.height() - 1));
    }
    void keyPressEvent(QKeyEvent* event) override {
        if (surface_ && surface_->isVisible() && surface_->key(event))
            return;
        QWidget::keyPressEvent(event);
    }
    void keyReleaseEvent(QKeyEvent* event) override {
        if (surface_ && surface_->isVisible() && surface_->key(event))
            return;
        QWidget::keyReleaseEvent(event);
    }
    void focusOutEvent(QFocusEvent* event) override {
        if (surface_)
            surface_->stopMotion();
        QWidget::focusOutEvent(event);
    }
    void wheelEvent(QWheelEvent* event) override {
        const bool in3d = surface_ && surface_->isVisible();
#ifdef IQSCOPE_PROFILING
        wheeltrace::input(*event, in3d, in3d && surface_->usesNativeWheel());
#endif
        if (in3d && surface_->wheel(event)) {
            event->accept();
            return;
        }
        const auto modifiers = event->modifiers();
        const auto angle = event->angleDelta();
        // Qt on X11 can report Alt+wheel as horizontal scrolling.
        const auto delta = modifiers == Qt::AltModifier && angle.y() == 0 ? angle.x() : angle.y();
        if (!plot().contains(mapped(event->position()).toPoint()) || delta == 0) {
            QWidget::wheelEvent(event);
            return;
        }
        const auto area = plot();
        const double steps = delta / 120.0;
        const double factor = std::pow(0.8, steps);
        const ViewZoom time{factor, (mapped(event->position()).x() - area.left()) / area.width()};
        const ViewZoom frequency{factor, (mapped(event->position()).y() - area.top()) / area.height()};
        switch (modifiers.toInt()) {
        case Qt::ControlModifier:
            zoom(time);
            break;
        case Qt::ShiftModifier:
            setRange(start_ - std::llround(steps * wheelPanFraction * static_cast<double>(count_)), count_);
            break;
        case Qt::AltModifier:
            zoomFrequency(frequency);
            break;
        default:
            QWidget::wheelEvent(event);
            return;
        }
#ifdef IQSCOPE_PROFILING
        if (wheeltrace::enabled)
            wheeltrace::log("WTRACE viewport t_us=%lld id=%llu first=%lld count=%lld span_y=%.6f",
                  wheeltrace::nowUs(), static_cast<qulonglong>(wheeltrace::inputId),
                  static_cast<qlonglong>(start_), static_cast<qlonglong>(count_), frequencySpan_);
#endif
        event->accept();
    }

    void mousePressEvent(QMouseEvent* event) override {
        if (surface_ && surface_->isVisible())
            setFocus(Qt::MouseFocusReason);
        if (surface_ && surface_->isVisible() && surface_->mouse(event))
            return;
        if (event->button() == Qt::MiddleButton && !timeDrag_ && count_ > 0 &&
            plot().contains(mapped(event->position()).toPoint())) {
            panDrag_ = PanDrag{event->position(), start_, frequencyTop_};
            setCursor(Qt::ClosedHandCursor);
            event->accept();
            return;
        }
        if (panDrag_ || event->button() != Qt::LeftButton ||
            !plot().contains(mapped(event->position()).toPoint()) || displayedSamples_.count() == 0) {
            QWidget::mousePressEvent(event);
            return;
        }
        const auto x = mapped(event->position()).x();
        const auto edge = timeEdgeAt(mapped(event->position()));
        const auto drag =
            edge && timeSelection_
                ? PlotSelectionDrag(x, timeEdges(*timeSelection_, plot(), displayedSamples_), *edge)
                : PlotSelectionDrag(x);
        timeDrag_ = TimeDrag{displayedSamples_, drag};
        if (!surfaceMode_ && timeSelectionStarted_) {
            timeSelectionStarted_();
        }
        setCursor(edge ? Qt::SizeHorCursor : Qt::CrossCursor);
        event->accept();
    }

    void mouseMoveEvent(QMouseEvent* event) override {
        if (surface_ && surface_->isVisible() && surface_->mouse(event))
            return;
        if (timeDrag_) {
            timeDrag_->selection.move(mapped(event->position()).x(), plot());
            update();
            event->accept();
            return;
        }
        if (const auto drag = panDrag_) {
            const auto area = plot();
            const auto delta = drag->origin - event->position();
            setRange(drag->startFrame + std::llround(delta.x() * static_cast<double>(count_) / area.width()), count_);
            setFrequencyView(drag->frequencyTop + delta.y() * frequencySpan_ / area.height(),
                             frequencySpan_, FrequencyLimit::Margin);
            event->accept();
            return;
        }
        updateTimeEdgeCursor(mapped(event->position()));
    }

    void mouseReleaseEvent(QMouseEvent* event) override {
        if (surface_ && surface_->isVisible() && surface_->mouse(event))
            return;
        if (event->button() == Qt::MiddleButton && panDrag_) {
            panDrag_.reset();
            direction_ = StftPan::Still;
            dirty_ = true;
            unsetCursor();
            updateTimeEdgeCursor(mapped(event->position()));
            event->accept();
            return;
        }
        if (event->button() == Qt::LeftButton && timeDrag_) {
            timeDrag_->selection.move(mapped(event->position()).x(), plot());
            if (timeDrag_->selection.moved()) {
                const auto range = draggedRange(*timeDrag_);
                if (range.count() != 0) {
                    timeSelection_ = range;
                    notifyTimeSelection();
                }
            } else if (!timeDrag_->selection.edge()) {
                clearActiveSelection();
            }
            timeDrag_.reset();
            unsetCursor();
            updateTimeEdgeCursor(mapped(event->position()));
            update();
            event->accept();
            return;
        }
    }

    void paintEvent(QPaintEvent*) override {
        if (surfaceMode_ && !surface_) {
            displayedSamples_=visibleSamples_;
            QPainter painter(this);
            painter.fillRect(rect(),palette().window());
            painter.drawText(rect(),Qt::AlignCenter,QStringLiteral("3D Spectrogram requires an OpenGL display"));
            return;
        }
        if(surface_ && surface_->isVisible()){
            refreshSurface();
            return;
        }
        QPainter painter(this);
        painter.fillRect(rect(), palette().window());
        const auto area = plot();
        displayedSamples_ = {};
        painter.fillRect(area, QColor(21, 28, 38));
        if (visibleSamples_.count() == 0 || historyExpired_) {
            painter.setPen(Qt::white);
            const auto status = historyExpired_ ? QStringLiteral("Selected history has expired")
                                : timeLimit_
                                    ? QStringLiteral("Selection is too short for the current STFT grid")
                                : live_ ? QStringLiteral("Waiting for I/Q samples…")
                                        : QStringLiteral("Recording is too short for a full STFT window");
            painter.drawText(area, Qt::AlignCenter, status);
            return;
        }
        bool sparse = false;
        int missing = 0;
        bool failed = false;
        const bool atomicReplay = atomicUpdates_ && live_;
        const bool waitingForLiveFrame = atomicReplay && !presentsTargetViewport();
        const auto* previous = atomicReplay ? nullptr : previousView();
        auto viewport = visibleSamples_;
        if (waitingForLiveFrame || (!atomicReplay && !previous && zoomPaintDelay_.isActive())) {
            previous = presentation_.complete();
            if (previous) {
                viewport = previous->samples;
            }
        }
        // A grid change or cold pan holds the complete raster and its matching time axis.
        if (previous &&
            (!sameGrid(previous->grid, grid_) || (!changingDetail_ && !previous->covers(visibleFrames())))) {
            viewport = previous->samples;
        }
        displayedSamples_ = viewport;
        const auto rasterGrid = previous ? previous->grid : grid_;
        const auto scale = static_cast<double>(area.width()) / static_cast<double>(viewport.count());
        const bool awaitingPlan = atomicUpdates_ && changingDetail_ && dirty_ && !presentsTargetViewport();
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
            const auto samples = frameSamples(frames, rasterGrid);
            const auto x = area.left() +
                           static_cast<double>(sampleOffset(samples.first, viewport)) * scale;
            const QRectF target(x, dataTop, static_cast<double>(samples.count()) * scale, dataBottom - dataTop);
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
        } else if (previous ? previous->tiles.front().key.lod.mode == fft::StftLodMode::Sparse
                            : displayingSparseOverview()) {
            status = !live_ && !previous && count_ == maxWindow() &&
                             static_cast<std::uint64_t>(count_) < viewFrameBounds().count()
                         ? QStringLiteral("Sparse overview · increase Hop to fit the full interval")
                         : QStringLiteral("Sparse overview · zoom in for exact detail");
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
#ifdef IQSCOPE_PROFILING
        if (wheeltrace::enabled && wheeltrace::inputId)
            wheeltrace::log("WTRACE paint2d t_us=%lld id=%llu previous=%d missing=%d samples=%llu",
                  wheeltrace::nowUs(), static_cast<qulonglong>(wheeltrace::inputId), previous != nullptr,
                  missing, static_cast<qulonglong>(viewport.count()));
#endif
    }

  private:
    enum class FrequencyLimit : std::uint8_t { Band, Margin };

    struct PanDrag {
        QPointF origin;
        std::int64_t startFrame;
        double frequencyTop;
    };

    struct TimeDrag {
        io::SampleRange viewport;
        PlotSelectionDrag selection;
    };

    io::SampleRange draggedRange(const TimeDrag& drag) const {
        const auto area = plot();
        const auto [left, right] = drag.selection.edges();
        const auto fraction = [&](double x) {
            return std::clamp((x - area.left()) / area.width(), 0.0, 1.0);
        };
        io::SampleRange range{
            {static_cast<std::uint64_t>(std::floor(sampleAt(drag.viewport, fraction(left))))},
            {static_cast<std::uint64_t>(std::ceil(sampleAt(drag.viewport, fraction(right))))}};
        if (timeSelection_ && drag.selection.edge() == SelectionEdge::Left) {
            range.end = timeSelection_->end;
        } else if (timeSelection_ && drag.selection.edge() == SelectionEdge::Right) {
            range.first = timeSelection_->first;
        }
        if (timeLimit_) {
            range.first.value = std::max(range.first.value, timeLimit_->first.value);
            range.end.value = std::min(range.end.value, timeLimit_->end.value);
        }
        return range;
    }

    static std::pair<double, double> timeEdges(io::SampleRange range, const QRect& area,
                                               io::SampleRange viewport) {
        const auto x = [&](io::SampleIndex sample) {
            const auto fraction = sampleOffset(sample, viewport) / viewport.count();
            return area.left() + static_cast<double>(fraction) * area.width();
        };
        return {x(range.first), x(range.end)};
    }

    std::optional<SelectionEdge> timeEdgeAt(QPointF point) const {
        if (!timeSelection_ || displayedSamples_.count() == 0) {
            return std::nullopt;
        }
        const auto area = plot();
        return selectionEdgeAt(point, area, timeEdges(*timeSelection_, area, displayedSamples_));
    }

    void updateTimeEdgeCursor(QPointF point) {
        if (timeEdgeAt(point)) {
            setCursor(Qt::SizeHorCursor);
        } else if (cursor().shape() == Qt::SizeHorCursor) {
            unsetCursor();
        }
    }

    void drawTimeSelection(QPainter& painter, const QRect& area, io::SampleRange viewport) const {
        const auto selection = timeDrag_ && timeDrag_->selection.moved()
                                   ? std::optional{draggedRange(*timeDrag_)}
                                   : timeSelection_;
        if (!selection || selection->count() == 0 || viewport.count() == 0 || sampleRate_ <= 0) {
            return;
        }
        drawTimeRangeSelection(painter, area, timeEdges(*selection, area, viewport),
                               static_cast<double>(selection->count()) / sampleRate_);
    }

    void setLiveFrameBounds(const io::SourceSnapshot& sourceState) {
        if (sourceState.segments.empty()) {
            frameFloor_ = frameCount_ = 0;
            return;
        }
        const auto& segment = sourceState.segments.front();
        const auto coverage = fft::StftGrid(segment.range, grid_).containedIn(sourceState.available);
        // Every supported live display LOD has a tile width dividing this
        // alignment. Keep the expired partial tile outside the viewport.
        const auto liveTileAlignment = extendedWindow_ > maxLiveFrames
                                           ? fft::maxExactStftFramesPerTile : 512;
        frameFloor_ = coverage.first == 0 ? 0 :
            std::min(coverage.end, (1 + (coverage.first - 1) / liveTileAlignment) * liveTileAlignment);
        frameCount_ = coverage.end;
    }

    std::int64_t resizedFrameCount(long double samples, std::int64_t limit) const {
        const auto minimum = std::min(minimumVisibleFrames, limit);
        const auto frames = std::clamp(samples / grid_.hopSize, static_cast<long double>(minimum),
                                       static_cast<long double>(limit));
        return std::llround(frames);
    }

    fft::StftFrameRange viewFrameBounds() const {
        if (!timeLimit_) {
            return {frameFloor_, frameCount_};
        }
        const auto [first, end] = *timeLimit_;
        const auto frameAt = [&](io::SampleIndex sample) {
            return (static_cast<long double>(sample.value) - grid_.windowSize / 2.0L) / grid_.hopSize;
        };
        const auto clampFrame = [&](long double frame) {
            return static_cast<std::uint64_t>(std::clamp(frame, static_cast<long double>(frameFloor_),
                                                         static_cast<long double>(frameCount_)));
        };
        const auto floor = clampFrame(std::ceil(frameAt(first)));
        return {floor, std::max(floor, clampFrame(std::floor(frameAt(end))))};
    }

    void syncTimeScroll() {
        const auto bounds = viewFrameBounds();
        const auto start = std::max(bounds.first, static_cast<std::uint64_t>(start_));
        updateTimeScroll(*timeScroll_, bounds.count(), start - bounds.first,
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
        const auto margin = limit == FrequencyLimit::Margin && span <= 1.0 ? span / 2.0 : 0.0;
        top = std::clamp(top, std::min(0.0, extra) - margin, std::max(0.0, extra) + margin);
        if (frequencyTop_ != top || frequencySpan_ != span) {
            frequencyTop_ = top;
            surfaceDirty_ = true;
            contrastDirty_ = true;
            contrastViewChanged_ = Clock::now();
            frequencySpan_ = span;
            syncFrequencyScroll();
            update();
        }
    }

    void zoomFrequency(ViewZoom viewZoom) {
        const auto [factor, anchor] = viewZoom;
        if (sampleRate_ <= 0.0 || !std::isfinite(factor) || factor <= 0.0) {
            return;
        }
        const auto bandWidth = frequencyBand_ ? frequencyBand_->end.hz - frequencyBand_->first.hz : sampleRate_;
        // The narrowest view is one bin of the stored STFT.
        const auto minimum = std::min(1.0, sampleRate_ / (static_cast<double>(grid_.windowSize) * bandWidth));
        // At maximum zoom-out the active band occupies half the plot height.
        constexpr double maximum = 2.0;
        const auto span = std::clamp(frequencySpan_ * factor, minimum, maximum);
        if (span > 1.0) {
            setFrequencyView((1.0 - span) / 2.0, span);
            return;
        }
        const bool usingMargin = frequencySpan_ <= 1.0 &&
                                 (frequencyTop_ < 0.0 || frequencyTop_ > 1.0 - frequencySpan_);
        setFrequencyView(frequencyTop_ + (frequencySpan_ - span) * anchor, span,
                         usingMargin ? FrequencyLimit::Margin : FrequencyLimit::Band);
    }

    [[nodiscard]] std::int64_t maxWindow() const {
        const auto frames = viewFrameBounds().count();
        if (live_) {
            return static_cast<std::int64_t>(std::min(frames, std::max(maxLiveFrames, extendedWindow_)));
        }
        // The maximum sparse level still has to fit the existing raster budget.
        const auto columns = maxVisibleRasterBins / grid_.windowSize;
        const auto capacity = columns * fft::stftFramesPerAggregate(fft::maxSparseStftLod);
        return static_cast<std::int64_t>(std::min(frames, capacity));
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

    static io::SampleRange frameSamples(fft::StftFrameRange viewport, fft::StftDimensions grid) {
        const auto halfWindow = grid.windowSize / 2;
        const auto last = std::numeric_limits<std::uint64_t>::max();
        const auto sample = [&](std::uint64_t frame) {
            return io::SampleIndex{frame <= (last - halfWindow) / grid.hopSize
                                       ? frame * grid.hopSize + halfWindow : last};
        };
        return {sample(viewport.first), sample(viewport.end)};
    }

    void restoreSampleViewport(io::SampleRange samples, fft::StftFrameRange bounds) {
        if (samples.count() == 0 || bounds.count() == 0) {
            start_ = static_cast<std::int64_t>(bounds.first);
            count_ = maxWindow();
            visibleSamples_ = frameSamples(visibleFrames(), grid_);
            return;
        }

        const auto available = frameSamples(bounds, grid_);
        // Preserve the requested interval except where the new grid has no data at an edge.
        const auto width = std::min(samples.count(), available.count());
        const auto first = std::clamp(samples.first.value, available.first.value, available.end.value - width);
        visibleSamples_ = {{first}, {first + width}};
        const auto halfWindow = grid_.windowSize / 2;
        const auto begin = (first - halfWindow) / grid_.hopSize;
        const auto offset = first + width - halfWindow;
        const auto end = offset / grid_.hopSize + (offset % grid_.hopSize != 0);
        start_ = static_cast<std::int64_t>(begin);
        count_ = static_cast<std::int64_t>(end - begin);
        if (live_) {
            extendedWindow_ = end - begin;
        } else if (count_ > maxWindow()) {
            // Even the coarsest Sparse LOD cannot cover this span within the raster budget.
            const auto limit = maxWindow();
            start_ += (count_ - limit) / 2;
            count_ = limit;
            visibleSamples_ = frameSamples(visibleFrames(), grid_);
        }
    }

    static long double sampleOffset(io::SampleIndex sample, io::SampleRange viewport) {
        return static_cast<long double>(sample.value) - viewport.first.value;
    }

    static long double sampleAt(io::SampleRange viewport, double fraction) {
        return static_cast<long double>(viewport.first.value) + static_cast<long double>(viewport.count()) * fraction;
    }

    double timeAt(io::SampleRange viewport, double fraction) const {
        return static_cast<double>(sampleAt(viewport, fraction) / sampleRate_);
    }

    QString cursorText(QPointF point) const {
        // The surface labels the depth-picked point itself. A floating 2D hint
        // can become the X11 wheel target when the pointer crosses its window.
        if (surfaceMode_)
            return {};
        const auto area = plot();
        if (displayedSamples_.count() == 0 || sampleRate_ <= 0.0 || !QRectF(area).contains(point)) {
            return {};
        }
        const auto seconds = timeAt(displayedSamples_, (point.x() - area.left()) / area.width());
        const auto frequency = frequencyAt((point.y() - area.top()) / area.height());
        return QStringLiteral("%1 s; %2").arg(QString::number(seconds, 'f', 6), frequencyLabel(frequency));
    }

    QRect plot() const { return viewerPlotRect(*this); }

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

    void drawAxes(QPainter& painter, const QRect& area, io::SampleRange viewport) const {
        painter.setPen(palette().text().color());
        painter.drawRect(area);
        const auto tickSamples = static_cast<double>(viewport.count()) / 4.0;
        const int decimals =
            static_cast<int>(std::clamp(std::ceil(std::log10(sampleRate_ / tickSamples)) + 1, 2.0, 9.0));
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

    [[nodiscard]] std::optional<std::uint8_t> viewportLod() const {
        // The raster budget controls detail, independently of the time interval.
        // Leave room for the extra rows permitted by LOD hysteresis.
        const auto maxPixels = static_cast<int>(maxVisibleRasterBins / (3 * grid_.windowSize));
        const auto pixels =
            static_cast<std::size_t>(std::clamp(plot().width(), 1, std::clamp(maxPixels, 1, 1024)));
        const auto frames = static_cast<std::uint64_t>(count_);
        return chooseStftLod(frames, pixels, level_);
    }

    [[nodiscard]] bool needsSparseOverview() const {
        return static_cast<std::uint64_t>(count_) > maxExactVisibleFrames ||
               level_.value_or(0) > fft::maxExactStftLod;
    }

    [[nodiscard]] bool displayingSparseOverview() const {
        return !tiles_.empty() && tiles_.front().exact.key().lod.mode == fft::StftLodMode::Sparse;
    }

    [[nodiscard]] bool presentsTargetViewport() const {
        if (!level_ || (dirty_ && (viewportLod() != level_ || needsSparseOverview() != displayingSparseOverview()))) {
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
        const auto bytes = std::accumulate(tiles_.begin(), tiles_.end(), tiles_.size() * sizeof(RasterTile),
                                           [](std::size_t sum, const Tile& tile) {
                                               return sum + static_cast<std::size_t>(tile.image.sizeInBytes());
                                           });
        auto memory = runtime_->compute->budget.tryReserve(
            {bytes, resources::MemoryCategory::Other, resources::MemoryAccuracy::Estimated});
        if (memory.reservation) {
            RasterView view{std::move(memory.reservation), {}, level, visibleSamples_, grid_};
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
        contrastViewChanged_ = Clock::now();
#ifdef IQSCOPE_PROFILING
        since_ = contrastViewChanged_;
#endif
        stats_ = {};
        contrastDirty_ = true;
        dirty_ = true;
    }

    void setRange(std::int64_t start, std::int64_t count) {
        count = std::min(count, maxWindow());
        if (!runtime_ || count == 0) {
            return;
        }
        const auto bounds = viewFrameBounds();
        start = std::clamp(start, static_cast<std::int64_t>(bounds.first),
                           static_cast<std::int64_t>(bounds.end) - count);
        if (start == start_ && count == count_ && !historyExpired_) {
            return;
        }
        historyExpired_ = false;
        direction_ = start > start_ ? StftPan::Forward : start < start_ ? StftPan::Backward : StftPan::Still;
        const bool scaleChanged = count != count_;
        releaseDisplayedPreviews();
        changingDetail_ = changingDetail_ || scaleChanged;
        start_ = start;
        count_ = count;
        visibleSamples_ = frameSamples(visibleFrames(), grid_);
        invalidateView();
        if (!scaleChanged && !presentsTargetViewport() && preparedViewportReady()) {
            // Promote already rasterized neighbors before the next paint.
            planView();
            if (completeTarget()) {
                rememberCompleteTarget();
            }
        }
        if (!scaleChanged && presentsTargetViewport()) {
            presentation_.confirm();
        } else {
            presentation_.requestAtomic(atomicUpdates_);
        }
        const bool waitingForPlan =
            atomicUpdates_ && scaleChanged && !previousView() && !presentsTargetViewport();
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
            rasterCandidates_ = runtime_->prefetch.update(group, source_, view);
            std::erase_if(preparedRasters_, [&](const PreparedRaster& raster) {
                return std::ranges::none_of(
                    rasterCandidates_, [&](const auto& plan) { return matchesRaster(raster.tile, plan); });
            });
            std::erase_if(rasterCandidates_, [&](const auto& plan) {
                return std::ranges::any_of(preparedRasters_, [&](const PreparedRaster& raster) {
                    return matchesRaster(raster.tile, plan);
                });
            });
            prefetchDeferred_ = false;
        }
    }

    static bool matchesRaster(const RasterTile& tile, const fft::StftTilePlan& plan) {
        return tile.key == plan.key() && tile.frames == plan.request().frames;
    }

    void clearRasterPrefetch() {
        rasterCandidates_.clear();
        preparedRasters_.clear();
    }

    bool preparedViewportReady() const {
        // Live publication can replace the partial tail of a tile between ticks.
        if (live_ || preparedRasters_.empty() || viewportLod() != level_) {
            return false;
        }
        const auto visible = visibleFrames();
        auto next = visible.first;
        const auto containsFrame = [&](fft::StftFrameRange range) {
            return range.first <= next && next < range.end;
        };
        while (next < visible.end) {
            const auto current = std::ranges::find_if(tiles_, [&](const Tile& tile) {
                return !tile.failed && !tile.approximate && !tile.image.isNull() &&
                       containsFrame(tile.exact.request().frames);
            });
            if (current != tiles_.end()) {
                next = current->exact.request().frames.end;
                continue;
            }
            const auto prepared = std::ranges::find_if(preparedRasters_, [&](const PreparedRaster& raster) {
                return containsFrame(raster.tile.frames);
            });
            if (prepared == preparedRasters_.end()) {
                return false;
            }
            next = prepared->tile.frames.end;
        }
        return true;
    }

    QImage takePreparedRaster(const fft::StftTilePlan& plan) {
        const auto ready = std::ranges::find_if(
            preparedRasters_, [&](const PreparedRaster& raster) { return matchesRaster(raster.tile, plan); });
        if (ready == preparedRasters_.end()) {
            return {};
        }
        auto image = std::move(ready->tile.image);
        preparedRasters_.erase(ready);
        ++rasterPrefetchHits_;
        runtime_->prefetch.markUsed(plan);
        return image;
    }

    void prepareNeighborRaster() {
        if (rasterCandidates_.empty()) {
            return;
        }
        constexpr auto maxPrefetchedRasterBytes = std::size_t{24} << 20U;
        const auto used = std::accumulate(
            preparedRasters_.begin(), preparedRasters_.end(), std::size_t{},
            [](std::size_t sum, const PreparedRaster& raster) { return sum + raster.memory.bytes(); });
        // At most one conversion per idle timer tick. Visible work wins.
        const bool prefetchActive = runtime_->prefetch.snapshot().active != 0;
        for (auto it = rasterCandidates_.begin(); it != rasterCandidates_.end(); ++it) {
            auto image = retainedRaster(*it);
            cache::CacheLease<fft::StftBlock> lease;
            if (image.isNull()) {
                lease = runtime_->pipeline.acquire(*it);
            }
            if (image.isNull() && !lease) {
                continue;
            }
            const auto bins = it->key().fftSize;
            const auto columns = lease ? lease->realBins().size() / bins : 0;
            const auto bytes =
                sizeof(PreparedRaster) + 256 * sizeof(QRgb) +
                (lease ? bins * ((columns + 3) / 4 * 4) : static_cast<std::size_t>(image.sizeInBytes()));
            if (bytes > maxPrefetchedRasterBytes - used) {
                return;
            }
            auto reservation = runtime_->compute->budget.tryReserve(
                {bytes, resources::MemoryCategory::Other, resources::MemoryAccuracy::Estimated});
            if (!reservation.reservation) {
                return;
            }
            if (lease) {
                image = timedRaster(*lease);
                image.setColorTable(colors_);
            }
            if (!image.isNull()) {
                preparedRasters_.push_back({std::move(reservation.reservation),
                                            {it->key(), it->request().frames, std::move(image)}});
            }
            rasterCandidates_.erase(it);
            return;
        }
        if (!prefetchActive) {
            rasterCandidates_.clear();
        }
    }

    QImage timedRaster(const fft::StftBlock& block) {
#ifdef IQSCOPE_PROFILING
        const auto start = Clock::now();
#endif
        auto image = makeImage(block);
#ifdef IQSCOPE_PROFILING
        rasterBuildNs_ += std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - start).count();
#endif
        return image;
    }

    void planView() {
        dirty_ = false;
        const auto source = live_ ? liveSnapshot_ : source_->snapshot();
        if (source.segments.empty()) {
            return;
        }
        const auto segment = source.segments.front().id;
        const auto level = viewportLod();
        if (level != level_) {
            clearRasterPrefetch();
            changingDetail_ = changingDetail_ || level_.has_value();
            presentation_.requestAtomic(atomicUpdates_ && level_.has_value());
#ifdef IQSCOPE_PROFILING
            since_ = Clock::now();
#endif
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
        const bool sparseOnly = needsSparseOverview();
        if (sparseOnly) {
            settings = sparse;
            // Sample at roughly one FFT window per time step, within the Sparse budget.
            const auto samples = fft::stftFramesPerAggregate(settings.lod.level) * grid_.hopSize;
            settings.lod.previewSamples = static_cast<std::uint16_t>(std::clamp<std::uint64_t>(
                1 + (samples - 1) / grid_.windowSize, fft::defaultSparseStftSamples, fft::maxSparseStftSamples));
        }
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
            auto image = takePreparedRaster(*exact);
            if (image.isNull()) {
                image = retainedRaster(*exact);
            }
            std::optional<fft::StftTilePlan> preview;
            if (!sparseOnly && image.isNull() && !previousCoversViewport && settings.lod.level >= 2 &&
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
        submitVisibleTiles();
        updatePrefetch(view);
        planned_ = view;
        plannedFrameEnd_ = frameCount_;
    }

    void submitVisibleTiles() {
        const bool overview = displayingSparseOverview();
        int outstanding = 0;
        for (auto& tile : tiles_) {
            if (tile.failed || (!tile.image.isNull() && !tile.approximate)) {
                continue;
            }
            if (!tile.exactHandle) {
                tile.exactHandle = submit(tile.exact);
                tile.failed = !tile.exactHandle;
            }
            if (overview && ++outstanding >= overviewBatchSize) {
                break;
            }
        }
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
        ++visibleRasterBuilds_;
        tile.image = timedRaster(*lease);
        tile.image.setColorTable(colors_);
        tile.approximate = approximate;
        if (approximate || tile.exact.key().lod.mode == fft::StftLodMode::Sparse) {
            tile.observed = tile.available = 0;
            for (const auto& row : lease->metadata().coverage) {
                tile.observed += static_cast<qint64>(row.observedFrames);
                tile.available += static_cast<qint64>(row.availableFrames);
            }
        }
        if (!approximate) {
            runtime_->prefetch.markUsed(tile.exact);
            tile.previewHandle = {};
        }
        return true;
    }

    void updateAutoContrast() {
        using namespace std::chrono_literals;
        const auto now = Clock::now();
        if (!autoContrast_ || !contrastDirty_ || timeDrag_ || panDrag_ || now - lastContrast_ < 200ms ||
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
        if (aggregation == 0 || visible.count() == 0) {
            return;
        }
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
        if (levelsChanged_) {
            levelsChanged_(levels);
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
        const auto overview = displayingSparseOverview();
        const auto tickStart = Clock::now();
        int ready = 0;
        for (auto& tile : tiles_) {
            if (!tile.failed && tile.exactHandle && acceptImage(tile, holdSparse)) {
                ++ready;
                if ((!overview && ready == 4) || Clock::now() - tickStart >= std::chrono::milliseconds(5)) {
                    break;
                }
            }
        }
        const bool redraw = ready != 0;
        const bool complete = completeTarget();
        if (overview && redraw && !complete) {
            submitVisibleTiles();
        }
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
                    saved->samples = visibleSamples_;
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
        if (complete && ready == 0) {
            prepareNeighborRaster();
        }
        // Report the quality currently being presented, including a brief Sparse Preview.
        qint64 observed = 0;
        qint64 available = 0;
#ifdef IQSCOPE_PROFILING
        const auto elapsed =
            std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - since_).count();
#endif
        for (const auto& tile : tiles_) {
            if (keepsPrevious || tile.image.isNull()) {
                continue;
            }
            if (tile.showsSparse() || tile.exact.key().lod.mode == fft::StftLodMode::Sparse) {
#ifdef IQSCOPE_PROFILING
                if (!stats_.firstPreviewNs) {
                    stats_.firstPreviewNs = elapsed;
                }
#endif
                observed += tile.observed;
                available += tile.available;
            } else if (!stats_.exactTilePresented) {
                stats_.exactTilePresented = true;
#ifdef IQSCOPE_PROFILING
                stats_.firstExactNs = elapsed;
#endif
            }
        }
        if (available > 0) {
            stats_.observedFrames = observed;
            stats_.availableFrames = available;
        }
        // A replan can recover rasters immediately without accepting an
        // image from a completed job. Publish that view, or wait for data.
        const bool replannedWithContent = replanned && (!atomicUpdates_ || !changingDetail_ ||
                                                        std::ranges::any_of(tiles_, [](const Tile& tile) {
                                                            return tile.failed || !tile.image.isNull();
                                                        }));
        if (surface_ && surface_->isVisible() && (ready || replanned)) {
            surfaceDirty_ = true;
            update();
        }
        if (showingPrevious != keepsPrevious || (!keepsPrevious && (redraw || replannedWithContent))) {
            update();
        }
    }

    void refreshSurface() {
        displayedSamples_ = visibleSamples_;
        const auto frames = visibleFrames();
        if (dirty_ && runtime_ && source_ && !historyExpired_ && frames.count())
            return;
        if (!runtime_ || !source_ || historyExpired_ || !frames.count() || sampleRate_ <= 0 || !level_) {
            surface_->beginGrid(2, 2);
            surface_->publish();
            return;
        }
        std::optional<std::pair<double, double>> edges;
        const auto selected = timeDrag_ ? std::optional{draggedRange(*timeDrag_)} : timeSelection_;
        if (selected) {
            const auto [a, b] = timeEdges(*selected, plot(), visibleSamples_);
            edges = {{(a - plot().left()) / plot().width(), (b - plot().left()) / plot().width()}};
        }
        const auto span = fft::stftFramesPerAggregate(*level_);
        const auto aggregates = (frames.end - 1) / span - frames.first / span + 1;
        const int nx = static_cast<int>(std::clamp<std::uint64_t>(aggregates, 2, 1024));
        const auto n = grid_.windowSize;
        // Use the same integer bin interval for the mesh size and its row indices.
        // Rounding the bandwidth up and projecting bin centres independently can
        // skip a row across every STFT frame when the band edges are fractional.
        const auto binEdge = [&](double fraction) {
            return (frequencyAt(fraction) / sampleRate_ + .5) * static_cast<double>(n);
        };
        const int first = qFloor(binEdge(1));
        const int endBin = qCeil(binEdge(0));
        const int binCount = std::max(1, endBin - first);
        const int ny = std::clamp(binCount, 2, 512);
        const auto firstBin = static_cast<size_t>(std::max(first, 0));
        const auto lastBin = std::min(n, static_cast<std::uint64_t>(std::max(endBin, 0)));
        surface_->describe(
            timeAt(visibleSamples_, 0), timeAt(visibleSamples_, 1),
            [this](double y) { return frequencyLabel(frequencyAt(1 - y)); }, colors_, activeLevels_,
            imageFloorDb,
            displayingSparseOverview() || std::ranges::any_of(tiles_, &Tile::showsSparse), edges);
        if (!surfaceDirty_)
            return;
        surfaceDirty_ = false;
        surface_->beginGrid(nx, ny);
        for (const auto& tile : tiles_) {
            auto lease = runtime_->pipeline.acquire(tile.exact);
            if (!lease && tile.approximate && tile.preview)
                lease = runtime_->pipeline.acquire(*tile.preview);
            const auto& raster = tile.image;
            if (!lease && raster.isNull())
                continue;
            const auto bins = lease ? lease->realBins() : std::span<const float>{};
            const auto rows = lease ? bins.size() / n : static_cast<size_t>(raster.width());
            const auto range = tile.exact.request().frames;
            const auto stride =
                fft::stftFramesPerAggregate(lease ? lease->metadata().lod.level : tile.exact.key().lod.level);
            for (size_t row = 0; row < rows; ++row) {
                const auto start = range.first + row * stride;
                const auto end = std::min(start + stride, range.end);
                if (start >= frames.end || end <= frames.first)
                    continue;
                const auto offset = start / span - frames.first / span;
                const int x = static_cast<int>(offset * static_cast<std::uint64_t>(nx) / aggregates);
                for (size_t bin = firstBin; bin < lastBin; ++bin) {
                    const int y = (static_cast<int>(bin) - first) * ny / binCount;
                    float power{};
                    if (lease) {
                        power = bins[row * n + bin];
                    } else {
                        const int index = raster.constScanLine(static_cast<int>(n - 1 - bin))[row];
                        if (index == 0)
                            continue;
                        power = rasterPower_[static_cast<size_t>(index)];
                    }
                    surface_->accumulate(x, y, power);
                    // One visible bin still needs two vertices to span its width.
                    if (binCount == 1)
                        surface_->accumulate(x, 1, power);
                }
            }
        }
        surface_->publish();
    }

  public:
    void prepareSurface(QHBoxLayout* tools, QVBoxLayout* cameras) {
        // Qt 6.4 can recreate a shown top-level window when its first
        // QOpenGLWidget is added. Register the hidden child before show().
        const auto platform = QGuiApplication::platformName();
        if (platform == QStringLiteral("offscreen") || platform == QStringLiteral("minimal"))
            return;
        surface_ = new SpectrogramSurface(this);
        surface_->hide();
        surface_->tools(tools, cameras);
        surface_->setGeometry(rect());
    }

    void switchSurface(bool enabled) {
        if (enabled == surfaceMode_)
            return;
        timeDrag_.reset();
        panDrag_.reset();
        cursorHint_.reset();
        surfaceMode_ = enabled;
        std::swap(timeSelection_, inactiveSelection_);
        const auto& parent = enabled ? inactiveSelection_ : timeSelection_;
        timeLimit_ = enabled && parent ? parent : overviewLimit_;
        if (parent) {
            const auto previous = visibleSamples_;
            extendedWindow_ = 0;
            restoreSampleViewport(inactiveViewport_, viewFrameBounds());
            inactiveViewport_ = previous;
            presentation_.clear();
            overview_.reset();
            displayedSamples_ = {};
            invalidateView();
            syncTimeScroll();
        }
        if (surface_) {
            surface_->stopMotion();
            surface_->setVisible(enabled);
        }
        setFocusPolicy(enabled ? Qt::StrongFocus : Qt::NoFocus);

        setMouseTracking(true);
        surfaceDirty_ = true;
        update();
    }

  private:
    // A retained raster may outlive its numeric cache entry. Its index encodes
    // dB before contrast and palette mapping. Never resubmit STFT from paint.
    inline static const auto rasterPower_ = []() noexcept {
        std::array<float, 256> table{};
        for (size_t i = 1; i < table.size(); ++i) {
            table[i] =
                static_cast<float>(std::pow(10., imageFloorDb * (255. - static_cast<double>(i)) / 2540.));
        }
        return table;
    }();
    SpectrogramSurface* surface_{};
    bool surfaceDirty_ = true;
    std::unique_ptr<Runtime> runtime_;
    QScrollBar* timeScroll_;
    QScrollBar* frequencyScroll_;
    std::future<void> drain_;
    std::shared_ptr<const io::IIqDataSource> source_;
    std::vector<Tile> tiles_;
    std::vector<fft::StftTilePlan> rasterCandidates_;
    std::vector<PreparedRaster> preparedRasters_;
    std::uint64_t rasterPrefetchHits_{};
    std::uint64_t visibleRasterBuilds_{};
#ifdef IQSCOPE_PROFILING
    qint64 rasterBuildNs_{};
#endif
    ViewportPresentation<RasterView> presentation_;
    std::optional<RasterView> overview_;
    QTimer timer_;
    QTimer zoomPaintDelay_;
    fft::StftDimensions grid_ = defaultStft;
    DisplayLevels activeLevels_ = defaultLevels;
    QList<QRgb> colors_ = colorTable(defaultLevels, false);
    std::function<void(DisplayLevels)> levelsChanged_;
    Clock::time_point lastContrast_{};
    Clock::time_point contrastViewChanged_{};
    bool autoContrast_{};
    bool grayscale_{};
    bool contrastDirty_ = true;
    std::optional<std::uint8_t> level_;
    std::optional<StftPrefetchViewport> planned_;
    SpectrogramPrototype::Snapshot stats_;
#ifdef IQSCOPE_PROFILING
    Clock::time_point since_{};
#endif
    std::int64_t start_{};
    std::int64_t count_{};
    std::uint64_t extendedWindow_{};
    io::SampleRange visibleSamples_;
    std::uint64_t frameCount_{};
    std::uint64_t frameFloor_{};
    std::uint64_t plannedFrameEnd_{};
    io::SourceSnapshot liveSnapshot_;
    std::int64_t liveFrames_ = defaultLiveFrames;
    bool live_{};
    bool followLive_{};
    bool historyExpired_{};
    double sampleRate_{};
    std::optional<double> centerFrequency_;
    std::optional<coordinates::BasebandBand> frequencyBand_;
    // Normalized coordinates measured downwards from the upper edge of the allowed band.
    double frequencyTop_{};
    double frequencySpan_ = 1.0;
    io::SampleRange displayedSamples_;
    std::optional<TimeDrag> timeDrag_;
    std::optional<PanDrag> panDrag_;
    bool surfaceMode_{};
    std::optional<io::SampleRange> inactiveSelection_;
    io::SampleRange inactiveViewport_;
    std::optional<io::SampleRange> overviewLimit_;
    std::optional<io::SampleRange> timeSelection_;
    std::optional<io::SampleRange> timeLimit_;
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
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0,0,0,0);
    body_=new QWidget(this);
    outer->addWidget(body_);
    auto* layout = new QVBoxLayout(body_);
    auto* header = addViewerPlotHeader(*layout);
    auto* settings = new QHBoxLayout;
    auto* headerRow = new QHBoxLayout;
    header->addLayout(headerRow);
    auto* rows = new QVBoxLayout;
    headerRow->addLayout(rows, 1);
    rows->addLayout(settings);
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

    struct LevelControl {
        QString name;
        QString hint;
        int minimum;
        int maximum;
        int value;
    };
    const auto levelControl = [this](const LevelControl& config) {
        auto* level = new QSpinBox(this);
        level->setObjectName(config.name);
        level->setToolTip(config.hint);
        level->setRange(config.minimum, config.maximum);
        level->setValue(config.value);
        level->setKeyboardTracking(false);
        level->setSuffix(QStringLiteral(" dBFS"));
        return level;
    };
    auto* low = levelControl({QStringLiteral("spectrogramLowLevel"), QStringLiteral("Lower display level."),
                              imageFloorDb, -1, defaultLevels.low});
    auto* high = levelControl({QStringLiteral("spectrogramHighLevel"), QStringLiteral("Upper display level."),
                               imageFloorDb + 1, 0, defaultLevels.high});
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
    rows->addLayout(controls);
    surfaceTools_=new QWidget;
    auto* surfaceLayout = new QHBoxLayout(surfaceTools_);
    surfaceLayout->setContentsMargins(0, 0, 0, 0);
    settings->addWidget(surfaceTools_);
    surfaceTools_->hide();
    cameraTools_ = new QWidget;
    auto* cameras = new QVBoxLayout(cameraTools_);
    cameras->setContentsMargins(0, 0, 0, 0);
    cameras->setSpacing(0);
    headerRow->addWidget(cameraTools_);
    cameraTools_->hide();
    canvas_->prepareSurface(surfaceLayout, cameras);
    auto* zoomIn = new QPushButton(QStringLiteral("Zoom in"), this);
    zoomIn->setObjectName(QStringLiteral("spectrogramZoomIn"));
    zoomIn->setToolTip(QStringLiteral("Show a shorter time interval."));
    auto* zoomOut = new QPushButton(QStringLiteral("Zoom out"), this);
    zoomOut->setToolTip(QStringLiteral("Show a longer time interval."));
    auto* reset = new QPushButton(QStringLiteral("Fit time window"), this);
    reset->setObjectName(QStringLiteral("spectrogramFitTime"));
    reset->setToolTip(QStringLiteral("Fit the recording or the selected time interval. "
                                     "Sparse overviews can miss short signals."));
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
        controls->addWidget(check);
        connect(check, &QCheckBox::toggled, canvas_, setter);
    };
    option({QStringLiteral("Atomic updates"), QStringLiteral("spectrogramAtomicUpdates"),
            QStringLiteral("Show the new view when its visible tiles are ready.")},
           &SpectrogramCanvas::setAtomicUpdates);
    option({QStringLiteral("Prefetch ±100%"), QStringLiteral("spectrogramPrefetch"),
            QStringLiteral("Prepare nearby tiles on both sides at lower priority.")},
           &SpectrogramCanvas::setPrefetchEnabled);
    controls->addStretch();
    controls->addWidget(zoomIn);
    controls->addWidget(zoomOut);
    controls->addWidget(reset);
    controls->addWidget(fitFrequency);
    controls->addWidget(centerFrequencyButton_);
    controls->addWidget(fullBandButton_);
    controls->addWidget(goTo);
    addViewerPlot(*layout, *canvas_,
                  {.time = canvas_->timeScroll(), .frequency = canvas_->frequencyScroll()});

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
    canvas_->onLevelsChanged(setLevelControls);
    const auto applyDisplay = [this, palette, autoContrast, low, high] {
        canvas_->setDisplayOptions({low->value(), high->value()}, palette->currentIndex() == 1,
                                   autoContrast->isChecked());
    };
    connect(palette, &QComboBox::currentIndexChanged, canvas_, applyDisplay);
    connect(low, &QSpinBox::valueChanged, canvas_, [high, setLevelControls, applyDisplay](int value) {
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
    connect(zoomIn, &QPushButton::clicked, canvas_,
            [this] { canvas_->zoom({.factor = 0.5, .anchor = 0.5}); });
    connect(zoomOut, &QPushButton::clicked, canvas_,
            [this] { canvas_->zoom({.factor = 2.0, .anchor = 0.5}); });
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

QWidget* SpectrogramPrototype::createSurfacePage() {
    auto* page = new QWidget;
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    return page;
}

void SpectrogramPrototype::showSurface(QWidget* page) {
    auto* dest = page ? page : this;
    if (body_->parentWidget() == dest)
        return;
    dest->layout()->addWidget(body_);
    canvas_->switchSurface(page != nullptr);
    surfaceTools_->setVisible(page != nullptr);
    cameraTools_->setVisible(page != nullptr);
    body_->show();
    if (page) {
        canvas_->setFocus(Qt::TabFocusReason);
    }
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

void SpectrogramPrototype::refreshLive(const io::SourceSnapshot& sourceState, bool follow) {
    canvas_->refreshLive(sourceState, follow);
    centerFrequencyButton_->setEnabled(canvas_->canCenterFrequency());
}

void SpectrogramPrototype::clearTimeSelection() { canvas_->clearTimeSelection(); }

void SpectrogramPrototype::setTimeLimit(std::optional<io::SampleRange> range) {
    canvas_->setTimeLimit(range);
}

void SpectrogramPrototype::beginShutdown() {
    setEnabled(false);
    canvas_->beginShutdown();
}

bool SpectrogramPrototype::shutdownComplete() { return canvas_->shutdownComplete(); }

SpectrogramPrototype::Snapshot SpectrogramPrototype::snapshot() { return canvas_->snapshot(); }

fft::StftFrameRange SpectrogramPrototype::visibleFrames() const { return canvas_->visibleFrames(); }

io::SampleRange SpectrogramPrototype::visibleSamples() const { return canvas_->visibleSamples(); }

} // namespace iqscope::app
