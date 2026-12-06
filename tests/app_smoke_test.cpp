#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include "AppSettings.h"
#include "MainWindow.h"
#include "kit/Theme.h"

class AppSmokeTest : public QObject {
    Q_OBJECT

private slots:
    void demoRunsAndEveryPageOpens() {
        QTemporaryDir dir;
        pb::app::AppSettings settings(dir.path() + "/settings.ini");
        pb::app::MainWindow window(settings, false);
        window.show();
        QSignalSpy frames(window.controller(), &pb::app::EmulatorController::frameReady);
        QSignalSpy loaded(window.controller(), &pb::app::EmulatorController::romLoaded);
        window.playDemo();
        QCOMPARE(loaded.count(), 1);
        window.controller()->advanceFrames(30);
        QVERIFY(frames.count() >= 1);
        const auto image = frames.last().first().value<QImage>();
        QCOMPARE(image.size(), QSize(160, 144));
        QVERIFY(image.pixel(0, 0) != image.pixel(80, 130));
        for (const auto& page : {"play", "debugger", "video", "audio", "settings"}) {
            window.navigate(page);
            QCoreApplication::processEvents();
            QCOMPARE(window.currentPage(), QString::fromLatin1(page));
        }
    }

    void themeAndSettingsPersist() {
        QTemporaryDir dir;
        const auto ini = dir.path() + "/settings.ini";
        {
            pb::app::AppSettings settings(ini);
            settings.theme.mode = pb::theme::Mode::Dark;
            settings.theme.seed = 0xFFDC2626;
            settings.volume = 42;
            settings.keys.insert(4, Qt::Key_K);
            settings.save();
        }
        pb::app::AppSettings reloaded(ini);
        QCOMPARE(static_cast<int>(reloaded.theme.mode), static_cast<int>(pb::theme::Mode::Dark));
        QCOMPARE(reloaded.theme.seed, 0xFFDC2626U);
        QCOMPARE(reloaded.volume, 42);
        QCOMPARE(reloaded.keys.value(4), static_cast<int>(Qt::Key_K));
        pb::app::ThemeManager::instance().apply(reloaded.theme);
        QVERIFY(pb::app::ThemeManager::instance().dark());
    }

    void corruptSettingsFallBackToDefaults() {
        QTemporaryDir dir;
        const auto ini = dir.path() + "/settings.ini";
        QFile file(ini);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("[theme]\nmode=99\nseed=not-a-colour\n[audio]\nvolume=900\n[ui]\nlastPage=../../etc\n");
        file.close();
        pb::app::AppSettings settings(ini);
        QCOMPARE(static_cast<int>(settings.theme.mode), static_cast<int>(pb::theme::Mode::System));
        QCOMPARE(settings.theme.seed, 0xFF2563EBU);
        QCOMPARE(settings.volume, 100);
        QCOMPARE(settings.lastPage, QStringLiteral("play"));
    }

    void saveStatesRoundTripThroughFiles() {
        QTemporaryDir dir;
        pb::app::AppSettings settings(dir.path() + "/settings.ini");
        pb::app::MainWindow window(settings, false);
        QSignalSpy messages(window.controller(), &pb::app::EmulatorController::message);
        window.playDemo();
        window.controller()->advanceFrames(10);
        window.controller()->saveState(2);
        window.controller()->advanceFrames(10);
        window.controller()->loadState(2);
        window.controller()->loadState(3);
        QStringList texts;
        for (const auto& m : messages) texts << m.first().toString();
        QVERIFY(texts.contains("Saved state to slot 2."));
        QVERIFY(texts.contains("Loaded state from slot 2."));
        QVERIFY(texts.contains("Slot 3 is empty."));
    }
};

QTEST_MAIN(AppSmokeTest)
#include "app_smoke_test.moc"
