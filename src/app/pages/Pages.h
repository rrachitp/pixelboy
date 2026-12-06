#pragma once

#include <QCheckBox>
#include <QComboBox>
#include <QGridLayout>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QSlider>
#include <QSpinBox>
#include <QTableWidget>
#include <QWidget>
#include <array>

#include "../AppSettings.h"
#include "../EmulatorController.h"
#include "../kit/Widgets.h"

namespace pb::app {

class ScreenWidget : public QWidget {
    Q_OBJECT

public:
    explicit ScreenWidget(QWidget* parent = nullptr);
    void setFrame(const QImage& frame);
    [[nodiscard]] bool hasFrame() const { return !frame_.isNull(); }

signals:
    void fileDropped(const QString& path);

protected:
    void paintEvent(QPaintEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dropEvent(QDropEvent* event) override;

private:
    QImage frame_;
};

class PlayPage : public QWidget {
    Q_OBJECT

public:
    PlayPage(AppSettings& settings, QWidget* parent = nullptr);
    void setRom(const RomInfo& info);
    void setFrame(const QImage& frame);
    void setStats(double fps, double speed);
    void setPaused(bool paused);
    void refreshRecent();
    [[nodiscard]] int slot() const;

signals:
    void openRequested();
    void demoRequested();
    void recentRequested(const QString& path);
    void pauseToggled();
    void resetRequested();
    void saveStateRequested(int slot);
    void loadStateRequested(int slot);
    void screenshotRequested();

private:
    AppSettings& settings_;
    ScreenWidget* screen_;
    QWidget* empty_;
    QWidget* screenFrame_;
    QListWidget* recent_;
    QLabel* title_;
    QLabel* chips_;
    QLabel* stats_;
    QPushButton* pause_;
    QComboBox* slot_;
    QList<QWidget*> romActions_;
};

class DebuggerPage : public QWidget {
    Q_OBJECT

public:
    explicit DebuggerPage(QWidget* parent = nullptr);
    void setSnapshot(const DebugSnapshot& snapshot);

signals:
    void runToggled();
    void stepRequested();
    void stepOverRequested();
    void stepOutRequested();
    void frameRequested();
    void breakpointToggled(quint16 address);
    void watchpointChanged(quint16 address, bool on);
    void memoryRequested(quint16 address);
    void softwareBreakChanged(bool on);

private:
    QTableWidget* disasm_;
    QTableWidget* memory_;
    QLineEdit* memoryAddress_;
    QLabel* registers_;
    QLabel* flags_;
    QLabel* status_;
    QListWidget* breakpoints_;
    QListWidget* watchpoints_;
    QLineEdit* addBreak_;
    QLineEdit* addWatch_;
    QPlainTextEdit* serial_;
    QPushButton* run_;
    DebugSnapshot last_;
};

class VideoPage : public QWidget {
    Q_OBJECT

public:
    explicit VideoPage(QWidget* parent = nullptr);
    void setSnapshot(const VideoSnapshot& snapshot, const std::array<QRgb, 4>& palette);

protected:
    void resizeEvent(QResizeEvent* event) override;

private:
    void arrange(bool wide);

    QLabel* tiles_;
    QLabel* map_;
    QTableWidget* oam_;
    QLabel* registers_;
    QGridLayout* grid_ = nullptr;
    QWidget* tilesCard_ = nullptr;
    QWidget* mapCard_ = nullptr;
    QWidget* oamCard_ = nullptr;
    int arranged_ = -1;
};

class ScopeWidget : public QWidget {
    Q_OBJECT

public:
    ScopeWidget(int channel, QWidget* parent = nullptr);
    void setSamples(const QVector<float>& samples);

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    int channel_;
    QVector<float> samples_;
};

class AudioPage : public QWidget {
    Q_OBJECT

public:
    AudioPage(AppSettings& settings, QWidget* parent = nullptr);
    void setScope(const QVector<float>& samples);
    void setAudioAvailable(bool available);

signals:
    void muteChanged(int channel, bool muted);
    void volumeChanged(int volume);

private:
    std::array<ScopeWidget*, 4> scopes_{};
    QLabel* status_;
};

class SettingsPage : public QWidget {
    Q_OBJECT

public:
    SettingsPage(AppSettings& settings, QWidget* parent = nullptr);
    void sync();

signals:
    void themeChanged();
    void emulationChanged();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void updateTheme(const std::function<void(pb::theme::Prefs&)>& change);
    void buildPreview();

    AppSettings& settings_;
    Segmented* mode_;
    Segmented* style_;
    Segmented* contrast_;
    Segmented* motion_;
    Segmented* screen_;
    Segmented* speed_;
    QComboBox* vision_;
    QCheckBox* bold_;
    QCheckBox* windowsAccent_;
    QLineEdit* hex_;
    QList<SwatchButton*> swatches_;
    QWidget* preview_;
    QLabel* modeNote_;
    QCheckBox* rewind_;
    QSpinBox* rewindSeconds_;
    QSlider* volume_;
    std::array<QPushButton*, 8> keyButtons_{};
    int capturing_ = -1;
    bool syncing_ = false;
};

}  // namespace pb::app
