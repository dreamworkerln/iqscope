#pragma once

#include <QDialog>

namespace iqscope::app {

class BenchmarkDialog final : public QDialog {
  public:
    explicit BenchmarkDialog(QWidget* parent);
};

} // namespace iqscope::app
