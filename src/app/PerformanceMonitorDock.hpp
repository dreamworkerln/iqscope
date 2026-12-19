#pragma once

#include <QDockWidget>
#include <QElapsedTimer>
#include <QThreadPool>
#include <QTimer>
#include <array>

class QComboBox;
class QHideEvent;
class QLabel;
class QShowEvent;

namespace iqscope::app {

struct BenchmarkDiagnostics;
class SpectrogramPrototype;

class PerformanceMonitorDock final : public QDockWidget {
  public:
    explicit PerformanceMonitorDock(QWidget* parent, BenchmarkDiagnostics& diagnostics,
                                    SpectrogramPrototype& viewer);
    ~PerformanceMonitorDock() override;

    void beginShutdown();
    [[nodiscard]] bool shutdownComplete();

  protected:
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;

  private:
    QWidget* createMemoryPage(QWidget* parent);
    void sampleMemory();
    void refreshDiagnostics();

    BenchmarkDiagnostics& diagnostics_;
    SpectrogramPrototype& viewer_;
    QComboBox* source_{};
    std::array<QLabel*, 8> schedulerValues_{};
    std::array<QLabel*, 8> prefetchValues_{};

    std::array<QLabel*, 7> memoryValues_{};
    QThreadPool sampler_;
    QTimer timer_;
    QElapsedTimer lastSample_;
    bool samplePending_ = false;
    bool closing_ = false;
};

} // namespace iqscope::app
