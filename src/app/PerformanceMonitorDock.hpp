#pragma once

#include <QDockWidget>
#include <QElapsedTimer>
#include <QThreadPool>
#include <QTimer>
#include <array>

class QHideEvent;
class QLabel;
class QShowEvent;

namespace iqscope::app {

class PerformanceMonitorDock final : public QDockWidget {
  public:
    explicit PerformanceMonitorDock(QWidget* parent);
    ~PerformanceMonitorDock() override;

  protected:
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;

  private:
    QWidget* createMemoryPage(QWidget* parent);
    void sampleMemory();

    std::array<QLabel*, 7> memoryValues_{};
    QThreadPool sampler_;
    QTimer timer_;
    QElapsedTimer lastSample_;
    bool samplePending_ = false;
};

} // namespace iqscope::app
