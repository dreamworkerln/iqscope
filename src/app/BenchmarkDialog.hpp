#pragma once

#include <QDialog>
#include <QThreadPool>
#include <stop_token>

class QComboBox;
class QPlainTextEdit;
class QProgressBar;
class QPushButton;
class QTreeWidget;
class QTreeWidgetItem;

namespace iqscope::app {

struct BenchmarkRun;
struct BenchmarkDiagnostics;
struct BenchmarkReportFiles;

class BenchmarkDialog final : public QDialog {
  public:
    explicit BenchmarkDialog(QWidget* parent, BenchmarkDiagnostics& diagnostics);
    ~BenchmarkDialog() override;

    void beginShutdown();
    [[nodiscard]] bool shutdownComplete();

  private:
    void updateControls();
    void updateRunButton();
    void setScenarioSelection(Qt::CheckState state);
    void startRun();
    void finishRun(const BenchmarkRun& run, const BenchmarkReportFiles& files);

    BenchmarkDiagnostics& diagnostics_;
    QComboBox* profile_;
    QTreeWidget* scenarios_;
    QTreeWidgetItem* resourceBudget_;
    QTreeWidgetItem* spectral_;
    QTreeWidgetItem* contention_;
    QTreeWidgetItem* cache_;
    QTreeWidgetItem* iqIo_;
    QTreeWidgetItem* gui_;
    QTreeWidgetItem* scheduledTiles_;
    QTreeWidgetItem* stftDeduplication_;
    QTreeWidgetItem* stftPrefetchLod_;
    QPushButton* selectAllButton_;
    QPushButton* clearSelectionButton_;
    QPushButton* runButton_;
    QPushButton* cancelButton_;
    QPushButton* openFolderButton_;
    QProgressBar* progress_;
    QPlainTextEdit* results_;
    QString reportDirectory_;
    QThreadPool worker_;
    std::stop_source stop_;
    bool running_ = false;
    bool closing_ = false;
};

} // namespace iqscope::app
