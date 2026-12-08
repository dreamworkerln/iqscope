#include "iqscope/Version.hpp"

#include <QApplication>
#include <QLabel>
#include <QMainWindow>
#include <QString>
#include <QTimer>

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("IQScope"));
    const auto version = iqscope::version();
    app.setApplicationVersion(
        QString::fromLatin1(version.data(), static_cast<qsizetype>(version.size())));

    QMainWindow window;
    window.setWindowTitle(QStringLiteral("IQScope"));
    auto* label = new QLabel(QStringLiteral("IQScope — Viewer development skeleton"), &window);
    label->setAlignment(Qt::AlignCenter);
    window.setCentralWidget(label);
    window.resize(960, 600);
    window.show();
    if (app.arguments().contains(QStringLiteral("--smoke-test"))) {
        QTimer::singleShot(0, &app, &QApplication::quit);
    }
    return app.exec();
}
