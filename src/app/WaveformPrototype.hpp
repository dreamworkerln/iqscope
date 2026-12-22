#pragma once

#include "iqscope/io/IIqDataSource.hpp"

#include <QWidget>
#include <cstdint>
#include <functional>

namespace iqscope::app {

class ViewerCompute;
class WaveformCanvas;

class WaveformPrototype final : public QWidget {
  public:
    enum class Display : std::uint8_t { Iq, Power };

    WaveformPrototype(QWidget* parent, std::shared_ptr<ViewerCompute> compute, Display display = Display::Iq);
    void setSource(std::shared_ptr<const io::IIqDataSource> source, bool live = false);
    void refreshLive(const io::SourceSnapshot& snapshot, bool follow);
    void setTimeSelection(std::optional<io::SampleRange> range);
    void onTimeSelection(std::function<void()> started,
                         std::function<void(std::optional<io::SampleRange>)> selected);
    void clearTimeSelection();
    void beginShutdown();
    [[nodiscard]] bool shutdownComplete();
    [[nodiscard]] bool viewReady() const;
    [[nodiscard]] io::SampleRange visibleRange() const;
    [[nodiscard]] io::SampleRange displayedRange() const;
    [[nodiscard]] bool viewSettled() const;

  private:
    WaveformCanvas* canvas_;
};

} // namespace iqscope::app
