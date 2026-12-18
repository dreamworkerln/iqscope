#include "iqscope/Version.hpp"

#include "LoggingSettings.hpp"
#include "QtLogBridge.hpp"

#include <QAction>
#include <QApplication>
#include <QLabel>
#include <QMainWindow>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMetaObject>
#include <QSettings>
#include <QString>
#include <QStringList>
#include <cstdlib>

namespace {

QString toQString(std::string_view value) {
    return QString::fromUtf8(value.data(), static_cast<qsizetype>(value.size()));
}

std::string_view worktreeLabel(iqscope::GitWorktree worktree) {
    switch (worktree) {
    case iqscope::GitWorktree::Clean:
        return "clean";
    case iqscope::GitWorktree::Dirty:
        return "dirty";
    case iqscope::GitWorktree::Unknown:
        return "unknown";
    }
    return "unknown";
}

QString buildDetails(const iqscope::BuildInfo& build) {
    return QStringList{
        QStringLiteral("Version: ") + toQString(build.version),
        QStringLiteral("Git SHA: ") + toQString(build.gitSha),
        QStringLiteral("Short SHA: ") + toQString(build.gitShortSha),
        QStringLiteral("Branch: ") + toQString(build.gitBranch),
        QStringLiteral("Worktree: ") + toQString(worktreeLabel(build.gitWorktree)),
        QStringLiteral("Built (UTC): ") + toQString(build.buildTimestampUtc),
        QStringLiteral("Configuration: ") + toQString(build.configuration),
        QStringLiteral("Architecture: ") + toQString(build.targetArchitecture),
        QStringLiteral("Compiler: ") + toQString(build.compiler) + u' ' + toQString(build.compilerVersion),
        QStringLiteral("C++ standard: ") + toQString(build.cppStandard),
        QStringLiteral("Qt (compile time): ") + toQString(build.qtVersion),
        QStringLiteral("FFTW: ") + toQString(build.fftwVersion),
        QStringLiteral("Sanitizer: ") + toQString(build.sanitizer),
        QStringLiteral("GUI enabled: ") + toQString(build.guiEnabled ? "yes" : "no"),
        QStringLiteral("Tests enabled: ") + toQString(build.testsEnabled ? "yes" : "no"),
    }
        .join(u'\n');
}

void showAbout(QMainWindow& window) {
    auto* dialog = new QMessageBox(QMessageBox::Information, QStringLiteral("About IQScope"), {},
                                   QMessageBox::Ok, &window);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowModality(Qt::WindowModal);
    dialog->setTextFormat(Qt::PlainText);
    dialog->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
    dialog->setText(buildDetails(iqscope::buildInfo()));
    dialog->show();
}

} // namespace

int main(int argc, char* argv[]) {
    QSettings settings(QSettings::UserScope, QStringLiteral("IQScope"), QStringLiteral("IQScope"));
    iqscope::logging::Logger logger(iqscope::app::readLogConfig(settings));
    iqscope::app::applyLogLevels(settings, logger);
    const iqscope::app::QtLogBridge bridge(logger);
    QApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("IQScope"));
    app.setApplicationName(QStringLiteral("IQScope"));
    const auto version = iqscope::version();
    app.setApplicationVersion(QString::fromLatin1(version.data(), static_cast<qsizetype>(version.size())));

    QMainWindow window;
    window.setWindowTitle(QStringLiteral("IQScope"));
    auto* help = window.menuBar()->addMenu(QStringLiteral("&Help"));
    auto* about = help->addAction(QStringLiteral("&About IQScope"));
    QObject::connect(about, &QAction::triggered, &window, [&window] { showAbout(window); });
    auto* label = new QLabel(QStringLiteral("IQScope — Viewer development skeleton"), &window);
    label->setAlignment(Qt::AlignCenter);
    window.setCentralWidget(label);
    window.resize(960, 600);
    window.show();
    if (app.arguments().contains(QStringLiteral("--smoke-test"))) {
        about->trigger();
        auto* dialog = window.findChild<QMessageBox*>();
        const auto shaLine = QStringLiteral("Git SHA: ") + toQString(iqscope::buildInfo().gitSha);
        if (dialog == nullptr || !dialog->isVisible() || !dialog->text().contains(shaLine)) {
            logger.log(iqscope::logging::Category::App, iqscope::logging::Level::Error,
                       "Failed to display BuildInfo in Help > About");
            return EXIT_FAILURE;
        }
        dialog->close();
        if (!QMetaObject::invokeMethod(&app, "quit", Qt::QueuedConnection)) {
            logger.log(iqscope::logging::Category::App, iqscope::logging::Level::Error,
                       "Failed to queue application quit for smoke test");
            return EXIT_FAILURE;
        }
    }
    logger.log(iqscope::logging::Category::App, iqscope::logging::Level::Info, "Viewer started");
    return app.exec();
}
