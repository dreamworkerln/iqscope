#pragma once

#include "StftPrefetch.hpp"
#include "iqscope/coordinates/FrequencyCoordinates.hpp"

#include <QWidget>
#include <functional>

class QPushButton;

namespace iqscope::app {

class ViewerCompute;
class SpectrogramCanvas;

class SpectrogramPrototype final : public QWidget {
  public:
    SpectrogramPrototype(QWidget* parent, std::shared_ptr<ViewerCompute> compute);
    void setSource(std::shared_ptr<const io::IIqDataSource> source, bool live = false);
    void refreshLive(const io::SourceSnapshot& sourceState, bool follow);
    void setFrequencyBand(std::optional<coordinates::BasebandBand> band);
    void onFullBand(std::function<void()> handler);
    void onTimeSelection(std::function<void()> started, std::function<void(std::optional<io::SampleRange>)> selected);
    void clearTimeSelection();
    QWidget* createSurfacePage();
    void showSurface(QWidget* page);
    void setTimeLimit(std::optional<io::SampleRange> range);
    void beginShutdown();
    [[nodiscard]] bool shutdownComplete();

    struct Snapshot {
        std::optional<SchedulerSnapshot> scheduler;
        std::optional<StftPrefetchSnapshot> prefetch;
#ifdef IQSCOPE_PROFILING
        std::optional<qint64> firstPreviewNs;
        std::optional<qint64> firstExactNs;
#endif
        qint64 observedFrames{};
        qint64 availableFrames{};
        bool exactTilePresented{};
        bool fullViewReady{};
        bool showingPreviousView{};
        std::size_t prefetchedRasters{};
        std::uint64_t rasterPrefetchHits{};
        std::uint64_t visibleRasterBuilds{};
#ifdef IQSCOPE_PROFILING
        qint64 rasterBuildNs{};
#endif
    };
    [[nodiscard]] Snapshot snapshot();
    [[nodiscard]] fft::StftFrameRange visibleFrames() const;
    [[nodiscard]] io::SampleRange visibleSamples() const;

  private:
    QWidget* body_{};
    QWidget* surfaceTools_{};
    QWidget* cameraTools_{};
    SpectrogramCanvas* canvas_;
    QPushButton* fullBandButton_;
    QPushButton* centerFrequencyButton_;

    void updateFrequencyBandControls(bool hasBand);
};

} // namespace iqscope::app
