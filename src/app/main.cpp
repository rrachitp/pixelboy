#include <QApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>

#include "AppSettings.h"
#include "MainWindow.h"
#include "kit/Theme.h"

namespace {

int renderScreenshots(const QString& outDir, const QSize& size) {
    QTemporaryDir temp;
    pb::app::AppSettings settings(temp.path() + QStringLiteral("/settings.ini"));
    settings.theme.motion = pb::theme::Motion::None;
    QDir().mkpath(outDir);
    pb::app::MainWindow window(settings, false);
    window.resize(size);
    window.show();
    QApplication::processEvents();
    window.navigate("play");
    QApplication::processEvents();
    window.grab().save(outDir + QStringLiteral("/empty-light.png"));
    window.playDemo();
    QApplication::processEvents();
    window.controller()->advanceFrames(150);
    window.controller()->setPaused(true);
    window.controller()->toggleBreakpoint(0x0190);
    QApplication::processEvents();
    for (const auto mode : {pb::theme::Mode::Light, pb::theme::Mode::Dark}) {
        settings.theme.mode = mode;
        settings.theme.screen = mode == pb::theme::Mode::Dark ? pb::theme::ScreenPalette::Accent : pb::theme::ScreenPalette::Classic;
        pb::app::ThemeManager::instance().apply(settings.theme);
        QApplication::processEvents();
        const auto suffix = mode == pb::theme::Mode::Light ? QStringLiteral("light") : QStringLiteral("dark");
        for (const auto& page : {QStringLiteral("play"), QStringLiteral("debugger"), QStringLiteral("video"), QStringLiteral("audio"),
                                 QStringLiteral("settings")}) {
            window.navigate(page);
            if (page == "debugger") window.controller()->requestDebug(0xC000);
            if (page == "audio") {
                window.controller()->setPaused(false);
                window.controller()->advanceFrames(2);
            }
            for (int i = 0; i < 5; ++i) QApplication::processEvents();
            window.grab().save(QStringLiteral("%1/%2-%3.png").arg(outDir, page, suffix));
        }
    }
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    QApplication::setApplicationName(QStringLiteral("pixelboy"));
    QApplication::setOrganizationName(QStringLiteral("rrachitp"));
    QApplication::setApplicationVersion(QStringLiteral(PIXELBOY_VERSION));
    QApplication app(argc, argv);
    QApplication::setStyle(QStringLiteral("Fusion"));

    const auto args = QApplication::arguments();
    const auto shots = args.indexOf(QStringLiteral("--screenshots"));
    if (shots >= 0 && shots + 1 < args.size()) {
        QSize size(1320, 860);
        const auto sizeIndex = args.indexOf(QStringLiteral("--size"));
        if (sizeIndex >= 0 && sizeIndex + 1 < args.size()) {
            const auto parts = args[sizeIndex + 1].split('x');
            if (parts.size() == 2) size = QSize(parts[0].toInt(), parts[1].toInt());
        }
        return renderScreenshots(args[shots + 1], size);
    }

    pb::app::AppSettings settings;
    pb::app::MainWindow window(settings);
    window.show();
    for (int i = 1; i < args.size(); ++i) {
        if (!args[i].startsWith("--") && QFileInfo(args[i]).isFile()) {
            window.openRom(args[i]);
            break;
        }
    }
    return QApplication::exec();
}
