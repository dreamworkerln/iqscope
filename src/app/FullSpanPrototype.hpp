#pragma once

#include "PlotCursorHint.hpp"
#include "PlotSelectionDrag.hpp"
#include "iqscope/coordinates/FrequencyCoordinates.hpp"
#include "iqscope/fft/FullSpanSpectrum.hpp"

#include <QTimer>
#include <QWidget>
#include <functional>
#include <future>
#include <optional>

class QCheckBox;

namespace iqscope::app {

class FullSpanPrototype final : public QWidget {
  public:
    using BandChanged = std::function<void(std::optional<coordinates::BasebandBand>)>;

    explicit FullSpanPrototype(QWidget* parent);
    void onBandChanged(BandChanged handler);
    void clearBand();
    ~FullSpanPrototype() override;

    void setSource(std::shared_ptr<const io::IIqDataSource> source, bool live = false);
    void refreshLive(const io::SourceSnapshot& snapshot, bool follow);
    void beginShutdown();
    [[nodiscard]] bool shutdownComplete();
    [[nodiscard]] std::optional<double> peakFrequencyHz() const;

  protected:
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;

  private:
    void startScan();
    void collectScan();
    void syncFrequencyMode();
    [[nodiscard]] bool showsRfFrequency() const;
    [[nodiscard]] QRect plotArea() const;
    [[nodiscard]] coordinates::BasebandFrequency frequencyAt(double x) const;
    [[nodiscard]] QString frequencyLabel(double baseband, bool withUnit = true) const;
    [[nodiscard]] QString cursorText(QPointF point) const;
    [[nodiscard]] std::pair<double, double> bandEdges(coordinates::BasebandBand band) const;
    [[nodiscard]] std::optional<SelectionEdge> edgeAt(QPointF point) const;
    [[nodiscard]] coordinates::BasebandBand draggedBand() const;
    void updateEdgeCursor(QPointF point);

    std::shared_ptr<const io::IIqDataSource> source_;
    std::shared_ptr<const io::IIqDataSource> pendingSource_;
    std::future<fft::FullSpanReadResult> pending_;
    std::optional<fft::FullSpanSpectrum> spectrum_;
    std::stop_source stop_;
    QTimer poll_;
    QCheckBox* centerAtZero_;
    io::RecordingMetadata metadata_;
    BandChanged bandChanged_;
    std::optional<coordinates::BasebandBand> selectedBand_;
    std::optional<PlotSelectionDrag> bandDrag_;
    std::optional<io::SampleRange> nextLiveRange_;
    std::optional<io::SampleRange> requestedLiveRange_;
    bool preferBaseband_{};
    bool live_{};
    bool failed_{};
    bool closing_{};
    PlotCursorHint cursorHint_;
};

} // namespace iqscope::app
