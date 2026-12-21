#pragma once

#include "StftPrefetch.hpp"

#include <QWidget>

namespace iqscope::app {

class ViewerCompute;
class SpectrogramCanvas;

class SpectrogramPrototype final : public QWidget {
  public:
    SpectrogramPrototype(QWidget* parent, std::shared_ptr<ViewerCompute> compute);
    void setSource(std::shared_ptr<const io::IIqDataSource> source, bool live = false);
    void refreshLive(const io::SourceSnapshot& snapshot, bool follow);
    void beginShutdown();
    [[nodiscard]] bool shutdownComplete();

    struct Snapshot {
        std::optional<SchedulerSnapshot> scheduler;
        std::optional<StftPrefetchSnapshot> prefetch;
        std::optional<qint64> firstPreviewNs;
        std::optional<qint64> firstExactNs;
        qint64 observedFrames{};
        qint64 availableFrames{};
        bool fullViewReady{};
        bool showingPreviousView{};
    };
    [[nodiscard]] Snapshot snapshot();
    [[nodiscard]] fft::StftFrameRange visibleFrames() const;

  private:
    SpectrogramCanvas* canvas_;
};

} // namespace iqscope::app
