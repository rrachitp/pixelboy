#pragma once

#include <QElapsedTimer>
#include <QImage>
#include <QObject>
#include <QString>
#include <QTimer>
#include <QVector>
#include <array>
#include <memory>
#include <set>
#include <vector>

#include "core/gameboy.h"

class QAudioSink;
class QIODevice;

namespace pb::app {

struct DisasmLine {
    quint16 address = 0;
    QString bytes;
    QString text;
};

struct DebugSnapshot {
    Registers regs;
    bool ime = false;
    bool halted = false;
    bool locked = false;
    bool paused = false;
    quint64 cycles = 0;
    quint64 frames = 0;
    int ly = 0;
    int mode = 0;
    quint8 ie = 0;
    quint8 iflag = 0;
    QVector<DisasmLine> disasm;
    quint16 memoryAddress = 0;
    QByteArray memory;
    QVector<quint16> breakpoints;
    QVector<quint16> watchpoints;
    QString serial;
    QString stopReason;
};

struct VideoSnapshot {
    QByteArray vram;
    QByteArray oam;
    quint8 lcdc = 0, scx = 0, scy = 0, wx = 0, wy = 0, bgp = 0, obp0 = 0, obp1 = 0;
};

struct RomInfo {
    QString path;
    QString title;
    QString type;
    int romKb = 0;
    int ramKb = 0;
    bool battery = false;
    bool checksumOk = true;
};

class EmulatorController : public QObject {
    Q_OBJECT

public:
    explicit EmulatorController(QObject* parent = nullptr);
    ~EmulatorController() override;

    static constexpr double FrameRate = 4194304.0 / 70224.0;
    static QImage renderFrame(const Ppu::Frame& frame, const std::array<QRgb, 4>& palette);

public slots:
    void start();
    void shutdown();
    void loadRom(const QString& path);
    void loadRomData(const QByteArray& data, const QString& label);
    void setPaused(bool paused);
    void reset();
    void step();
    void stepOver();
    void stepOut();
    void runOneFrame();
    void toggleBreakpoint(quint16 address);
    void setWatchpoint(quint16 address, bool on);
    void setSoftwareBreakpoint(bool on);
    void saveState(int slot);
    void loadState(int slot);
    void setButton(int button, bool pressed);
    void setFastForward(bool on, int speed);
    void setRewinding(bool on);
    void setRewind(bool enabled, int seconds);
    void setVolume(int volume);
    void setMuted(int channel, bool muted);
    void setPalette(QRgb c0, QRgb c1, QRgb c2, QRgb c3);
    void requestDebug(quint16 memoryAddress);
    void requestVideo();
    void saveScreenshot(const QString& path);
    void setDataDir(const QString& dir);
    void advanceFrames(int count);

signals:
    void romLoaded(const pb::app::RomInfo& info);
    void frameReady(const QImage& frame);
    void stats(double fps, double speedPercent);
    void debugReady(const pb::app::DebugSnapshot& snapshot);
    void videoReady(const pb::app::VideoSnapshot& snapshot);
    void scopeReady(const QVector<float>& samples);
    void stopped(const QString& reason);
    void message(const QString& text, int kind);
    void pausedChanged(bool paused);
    void audioAvailable(bool available);

private:
    void tick();
    void runFrames(int count);
    void emitFrame();
    void pushAudio();
    void saveBattery();
    void handleStop(const RunResult& result);
    [[nodiscard]] QString savePath(const QString& extension) const;
    void openAudio();

    std::unique_ptr<GameBoy> gb_;
    QTimer* timer_ = nullptr;
    QElapsedTimer clock_;
    double framesDue_ = 0;
    qint64 lastTick_ = 0;
    bool paused_ = false;
    bool fastForward_ = false;
    int fastSpeed_ = 3;
    bool rewinding_ = false;
    bool rewindEnabled_ = true;
    int rewindSeconds_ = 10;
    bool softwareBreak_ = false;
    int volume_ = 80;
    std::array<QRgb, 4> palette_{0xFF9BBC0F, 0xFF8BAC0F, 0xFF306230, 0xFF0F380F};
    QString romPath_;
    QString dataDir_;
    QString lastStop_;
    QAudioSink* sink_ = nullptr;
    QIODevice* audioOut_ = nullptr;
    int framesThisSecond_ = 0;
    qint64 statsStart_ = 0;
    quint64 statsCycles_ = 0;
    qint64 lastBatterySave_ = 0;
    quint16 disasmAnchor_ = 0x100;
};

}  // namespace pb::app

Q_DECLARE_METATYPE(pb::app::DebugSnapshot)
Q_DECLARE_METATYPE(pb::app::VideoSnapshot)
Q_DECLARE_METATYPE(pb::app::RomInfo)
