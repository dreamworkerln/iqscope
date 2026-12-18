#pragma once

#include <QDialog>
#include <QThreadPool>

class QPlainTextEdit;
class QPushButton;
class QShowEvent;

namespace iqscope::app {

class SystemInfoDialog final : public QDialog {
  public:
    explicit SystemInfoDialog(QWidget* parent);
    ~SystemInfoDialog() override;

  protected:
    void showEvent(QShowEvent* event) override;

  private:
    QPlainTextEdit* summary_;
    QPushButton* copy_;
    QThreadPool collector_;
    bool reading_ = false;
};

} // namespace iqscope::app
