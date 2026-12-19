#pragma once

#include "iqscope/io/IIqDataSource.hpp"

#include <QWidget>

namespace iqscope::app {

class WaveformCanvas;

class WaveformPrototype final : public QWidget {
  public:
    explicit WaveformPrototype(QWidget* parent);
    void setSource(std::shared_ptr<const io::IIqDataSource> source);
    void beginShutdown();
    [[nodiscard]] bool shutdownComplete();
    [[nodiscard]] bool viewReady() const;
    [[nodiscard]] io::SampleRange visibleRange() const;

  private:
    WaveformCanvas* canvas_;
};

} // namespace iqscope::app
