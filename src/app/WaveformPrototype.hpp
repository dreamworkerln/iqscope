#pragma once

#include "iqscope/io/IIqDataSource.hpp"

#include <QWidget>

namespace iqscope::app {

class ViewerCompute;
class WaveformCanvas;

class WaveformPrototype final : public QWidget {
  public:
    WaveformPrototype(QWidget* parent, std::shared_ptr<ViewerCompute> compute);
    void setSource(std::shared_ptr<const io::IIqDataSource> source, bool live = false);
    void refreshLive(const io::SourceSnapshot& snapshot, bool follow);
    void setTimeSelection(std::optional<io::SampleRange> range);
    void beginShutdown();
    [[nodiscard]] bool shutdownComplete();
    [[nodiscard]] bool viewReady() const;
    [[nodiscard]] io::SampleRange visibleRange() const;

  private:
    WaveformCanvas* canvas_;
};

} // namespace iqscope::app
