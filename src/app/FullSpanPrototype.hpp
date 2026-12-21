#pragma once

#include "iqscope/fft/FullSpanSpectrum.hpp"

#include <QTimer>
#include <QWidget>
#include <future>
#include <optional>

namespace iqscope::app {

class FullSpanPrototype final : public QWidget {
  public:
    explicit FullSpanPrototype(QWidget* parent);
    ~FullSpanPrototype() override;

    void setSource(std::shared_ptr<const io::IIqDataSource> source, bool live = false);
    void refreshLive(const io::SourceSnapshot& snapshot, bool follow);
    void beginShutdown();
    [[nodiscard]] bool shutdownComplete();
    [[nodiscard]] std::optional<double> peakFrequencyHz() const;

  protected:
    void showEvent(QShowEvent* event) override;
    void paintEvent(QPaintEvent* event) override;

  private:
    void startScan();
    void collectScan();

    std::shared_ptr<const io::IIqDataSource> source_;
    std::shared_ptr<const io::IIqDataSource> pendingSource_;
    std::future<fft::FullSpanReadResult> pending_;
    std::optional<fft::FullSpanSpectrum> spectrum_;
    std::stop_source stop_;
    QTimer poll_;
    io::RecordingMetadata metadata_;
    std::optional<io::SampleRange> nextLiveRange_;
    std::optional<io::SampleRange> requestedLiveRange_;
    bool live_{};
    bool failed_{};
    bool closing_{};
};

} // namespace iqscope::app
