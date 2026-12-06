#pragma once

#include <QMainWindow>
#include <QStackedWidget>
#include <QThread>
#include <QTimer>
#include <functional>

#include "AppSettings.h"
#include "EmulatorController.h"
#include "kit/Widgets.h"
#include "pages/Pages.h"

namespace pb::app {

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(AppSettings& settings, bool threaded = true, QWidget* parent = nullptr);
    ~MainWindow() override;

    void navigate(const QString& key);
    void openRom(const QString& path);
    void playDemo();
    EmulatorController* controller() { return controller_; }
    [[nodiscard]] QString currentPage() const { return current_; }

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void closeEvent(QCloseEvent* event) override;

private:
    void call(std::function<void(EmulatorController*)> fn);
    void applyTheme();
    void togglePause();
    void openDialog();
    void showMessage(const QString& text, int kind);
    [[nodiscard]] bool typingInField() const;

    AppSettings& settings_;
    EmulatorController* controller_;
    QThread thread_;
    bool threaded_;
    NavRail* rail_;
    QStackedWidget* stack_;
    PlayPage* play_;
    DebuggerPage* debugger_;
    VideoPage* video_;
    AudioPage* audio_;
    SettingsPage* settingsPage_;
    Toast* toast_;
    QPushButton* themeToggle_;
    QTimer refresh_;
    QString current_ = QStringLiteral("play");
    bool paused_ = false;
    bool romLoaded_ = false;
    std::array<QRgb, 4> palette_{};
};

}  // namespace pb::app
