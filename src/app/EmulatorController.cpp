#include "EmulatorController.h"

#include <QAudioDevice>
#include <QAudioFormat>
#include <QAudioSink>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMediaDevices>
#include <QRegularExpression>
#include <QSaveFile>
#include <span>

#include "core/disasm.h"

namespace pb::app {

namespace {

bool writeAtomically(const QString& path, std::span<const std::uint8_t> bytes) {
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) return false;
    const auto size = static_cast<qint64>(bytes.size());
    if (file.write(reinterpret_cast<const char*>(bytes.data()), size) != size) {
        file.cancelWriting();
        return false;
    }
    return file.commit();
}
constexpr int SampleRate = 48000;

QString hexBytes(const GameBoy& gb, quint16 address, int length) {
    QString s;
    for (int i = 0; i < length; ++i)
        s += QStringLiteral("%1 ").arg(gb.peek(static_cast<quint16>(address + i)), 2, 16, QLatin1Char('0')).toUpper();
    return s.trimmed();
}
}  // namespace

EmulatorController::EmulatorController(QObject* parent) : QObject(parent) {}

EmulatorController::~EmulatorController() = default;

QImage EmulatorController::renderFrame(const Ppu::Frame& frame, const std::array<QRgb, 4>& palette) {
    QImage image(Ppu::Width, Ppu::Height, QImage::Format_RGB32);
    for (int y = 0; y < Ppu::Height; ++y) {
        auto* line = reinterpret_cast<QRgb*>(image.scanLine(y));
        for (int x = 0; x < Ppu::Width; ++x) line[x] = palette[frame[static_cast<std::size_t>(y * Ppu::Width + x)] & 3U];
    }
    return image;
}

void EmulatorController::start() {
    timer_ = new QTimer(this);
    timer_->setTimerType(Qt::PreciseTimer);
    timer_->setInterval(4);
    connect(timer_, &QTimer::timeout, this, &EmulatorController::tick);
    clock_.start();
    openAudio();
    timer_->start();
}

void EmulatorController::openAudio() {
    const auto device = QMediaDevices::defaultAudioOutput();
    if (device.isNull()) {
        emit audioAvailable(false);
        return;
    }
    QAudioFormat format;
    format.setSampleRate(SampleRate);
    format.setChannelCount(2);
    format.setSampleFormat(QAudioFormat::Int16);
    if (!device.isFormatSupported(format)) {
        emit audioAvailable(false);
        return;
    }
    sink_ = new QAudioSink(device, format, this);
    sink_->setBufferSize(SampleRate * 4 / 10);
    audioOut_ = sink_->start();
    emit audioAvailable(audioOut_ != nullptr);
}

void EmulatorController::shutdown() {
    saveBattery();
    if (timer_ != nullptr) timer_->stop();
    if (sink_ != nullptr) sink_->stop();
}

void EmulatorController::setDataDir(const QString& dir) {
    dataDir_ = dir;
}

QString EmulatorController::savePath(const QString& extension) const {
    if (!gb_ || dataDir_.isEmpty()) return {};
    auto title = QString::fromStdString(gb_->cartridge().title);
    title.replace(QRegularExpression(QStringLiteral("[^A-Za-z0-9_-]")), QStringLiteral("_"));
    if (title.isEmpty()) title = QStringLiteral("game");
    QDir().mkpath(dataDir_ + QStringLiteral("/saves"));
    return QStringLiteral("%1/saves/%2-%3.%4").arg(dataDir_, title).arg(gb_->romChecksum(), 8, 16, QLatin1Char('0')).arg(extension);
}

void EmulatorController::loadRom(const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        emit message(tr("Could not open %1.").arg(QFileInfo(path).fileName()), 3);
        return;
    }
    if (file.size() > static_cast<qint64>(Cartridge::MaxRomSize)) {
        emit message(tr("That file is larger than any Game Boy cartridge (8 MB)."), 3);
        return;
    }
    romPath_ = path;
    loadRomData(file.readAll(), path);
}

void EmulatorController::loadRomData(const QByteArray& data, const QString& label) {
    saveBattery();
    try {
        std::vector<std::uint8_t> rom(data.begin(), data.end());
        auto gb = std::make_unique<GameBoy>(std::move(rom), SampleRate);
        gb_ = std::move(gb);
    } catch (const std::exception& ex) {
        emit message(tr("Could not load the ROM: %1").arg(QString::fromUtf8(ex.what())), 3);
        return;
    }
    romPath_ = label;
    gb_->setSoftwareBreakpoint(softwareBreak_);
    gb_->enableRewind(rewindEnabled_ ? static_cast<std::size_t>(rewindSeconds_ * 30) : 0);
    gb_->apu().setVolume(static_cast<float>(volume_) / 100.0F);
    gb_->bus().cart().setRtcSeconds(static_cast<std::uint64_t>(QDateTime::currentSecsSinceEpoch()));
    const auto& info = gb_->cartridge();
    if (info.battery) {
        QFile sav(savePath(QStringLiteral("sav")));
        if (sav.open(QIODevice::ReadOnly) && sav.size() <= 256 * 1024) {
            const auto bytes = sav.readAll();
            std::vector<std::uint8_t> ram(bytes.begin(), bytes.end());
            if (!gb_->loadBatteryRam(ram)) emit message(tr("The battery save didn't match this game and was ignored."), 2);
        }
    }
    framesDue_ = 0;
    lastTick_ = clock_.elapsed();
    lastBatterySave_ = lastTick_;
    disasmAnchor_ = 0x100;
    lastStop_.clear();
    RomInfo r;
    r.path = label;
    r.title = QString::fromStdString(info.title);
    r.type = QString::fromStdString(info.typeName());
    r.romKb = static_cast<int>(info.romBanks * 16);
    r.ramKb = static_cast<int>(info.ramBytes / 1024);
    r.battery = info.battery;
    r.checksumOk = info.headerChecksumOk;
    emit romLoaded(r);
    setPaused(false);
    emitFrame();
}

void EmulatorController::setPaused(bool paused) {
    paused_ = paused;
    framesDue_ = 0;
    lastTick_ = clock_.elapsed();
    if (sink_ != nullptr && audioOut_ != nullptr && paused) {
        sink_->reset();
        audioOut_ = sink_->start();
    }
    emit pausedChanged(paused_);
    if (paused_) requestDebug(0xC000);
}

void EmulatorController::reset() {
    if (!gb_) return;
    saveBattery();
    gb_->reset();
    disasmAnchor_ = 0x100;
    emitFrame();
    emit message(tr("Game reset."), 0);
}

void EmulatorController::handleStop(const RunResult& result) {
    switch (result.reason) {
        case StopReason::Breakpoint: lastStop_ = tr("Stopped at breakpoint $%1").arg(result.pc, 4, 16, QLatin1Char('0')).toUpper(); break;
        case StopReason::Watchpoint:
            lastStop_ = tr("Watchpoint: %1 $%2 = $%3")
                            .arg(result.watch.write ? tr("write to") : tr("read from"))
                            .arg(result.watch.address, 4, 16, QLatin1Char('0'))
                            .arg(result.watch.value, 2, 16, QLatin1Char('0'))
                            .toUpper();
            break;
        case StopReason::Locked: lastStop_ = tr("The CPU locked up on an illegal opcode."); break;
        default: return;
    }
    paused_ = true;
    emit pausedChanged(true);
    emit stopped(lastStop_);
    requestDebug(0xC000);
}

void EmulatorController::runFrames(int count) {
    for (int i = 0; i < count && gb_ && !paused_; ++i) {
        const auto result = gb_->runFrame();
        ++framesThisSecond_;
        if (result.reason != StopReason::FrameDone && result.reason != StopReason::Budget) {
            handleStop(result);
            break;
        }
    }
}

void EmulatorController::tick() {
    const auto now = clock_.elapsed();
    const auto dt = now - lastTick_;
    lastTick_ = now;
    if (!gb_ || paused_) return;

    if (rewinding_) {
        if (gb_->rewindFrame()) emitFrame();
        (void)gb_->apu().takeSamples();
        return;
    }

    const double speed = fastForward_ ? fastSpeed_ : 1.0;
    framesDue_ += static_cast<double>(dt) / 1000.0 * FrameRate * speed;
    if (framesDue_ > 8) framesDue_ = 8;
    const int count = static_cast<int>(framesDue_);
    if (count <= 0) return;
    framesDue_ -= count;
    runFrames(count);
    emitFrame();
    pushAudio();

    if (now - statsStart_ >= 1000) {
        const double seconds = static_cast<double>(now - statsStart_) / 1000.0;
        const double emulated = static_cast<double>(gb_->cycles() - statsCycles_) / GameBoy::ClockHz;
        emit stats(framesThisSecond_ / seconds, emulated / seconds * 100.0);
        QVector<float> scope;
        scope.reserve(4 * Apu::ScopeLength);
        for (int c = 0; c < 4; ++c) {
            const auto s = gb_->apu().scope(c);
            scope += QVector<float>(s.begin(), s.end());
        }
        emit scopeReady(scope);
        framesThisSecond_ = 0;
        statsStart_ = now;
        statsCycles_ = gb_->cycles();
    }
    if (now - lastBatterySave_ > 60000) {
        saveBattery();
        lastBatterySave_ = now;
    }
}

void EmulatorController::pushAudio() {
    auto samples = gb_->apu().takeSamples();
    if (fastForward_ || audioOut_ == nullptr || samples.empty()) return;
    const auto bytes = static_cast<qint64>(samples.size() * sizeof(std::int16_t));
    const auto free = sink_->bytesFree();
    const auto toWrite = std::min(bytes, free - free % 4);
    if (toWrite > 0) audioOut_->write(reinterpret_cast<const char*>(samples.data()), toWrite);
}

void EmulatorController::emitFrame() {
    if (!gb_) return;
    emit frameReady(renderFrame(gb_->frame(), palette_));
}

void EmulatorController::advanceFrames(int count) {
    if (!gb_) return;
    for (int i = 0; i < count; ++i) gb_->runFrame();
    (void)gb_->apu().takeSamples();
    emitFrame();
    QVector<float> scope;
    for (int c = 0; c < 4; ++c) {
        const auto s = gb_->apu().scope(c);
        scope += QVector<float>(s.begin(), s.end());
    }
    emit scopeReady(scope);
}

void EmulatorController::step() {
    if (!gb_) return;
    paused_ = true;
    gb_->stepInstruction();
    lastStop_ = tr("Stepped one instruction");
    emit pausedChanged(true);
    emitFrame();
    requestDebug(0xFFFF);
}

void EmulatorController::stepOver() {
    if (!gb_) return;
    paused_ = true;
    const auto result = gb_->stepOver();
    lastStop_ = result.reason == StopReason::Watchpoint ? tr("Watchpoint hit") : tr("Stepped over");
    emit pausedChanged(true);
    emitFrame();
    requestDebug(0xFFFF);
}

void EmulatorController::stepOut() {
    if (!gb_) return;
    paused_ = true;
    gb_->runUntilReturn();
    lastStop_ = tr("Returned from the current routine");
    emit pausedChanged(true);
    emitFrame();
    requestDebug(0xFFFF);
}

void EmulatorController::runOneFrame() {
    if (!gb_) return;
    paused_ = true;
    const auto result = gb_->runFrame();
    lastStop_ = tr("Ran one frame");
    if (result.reason != StopReason::FrameDone) handleStop(result);
    emit pausedChanged(true);
    emitFrame();
    requestDebug(0xFFFF);
}

void EmulatorController::toggleBreakpoint(quint16 address) {
    if (!gb_) return;
    gb_->toggleBreakpoint(address);
    requestDebug(0xFFFF);
}

void EmulatorController::setWatchpoint(quint16 address, bool on) {
    if (!gb_) return;
    gb_->setWatchpoint(address, on);
    requestDebug(0xFFFF);
}

void EmulatorController::setSoftwareBreakpoint(bool on) {
    softwareBreak_ = on;
    if (gb_) gb_->setSoftwareBreakpoint(on);
}

void EmulatorController::saveState(int slot) {
    if (!gb_ || slot < 1 || slot > 4) return;
    const auto path = savePath(QStringLiteral("ss%1").arg(slot));
    const auto state = gb_->saveState();
    if (writeAtomically(path, state)) {
        emit message(tr("Saved state to slot %1.").arg(slot), 1);
        return;
    }
    emit message(tr("Could not save the state."), 3);
}

void EmulatorController::loadState(int slot) {
    if (!gb_ || slot < 1 || slot > 4) return;
    QFile file(savePath(QStringLiteral("ss%1").arg(slot)));
    if (!file.open(QIODevice::ReadOnly)) {
        emit message(tr("Slot %1 is empty.").arg(slot), 2);
        return;
    }
    if (file.size() > 4 * 1024 * 1024) {
        emit message(tr("That save state is too large to be valid."), 3);
        return;
    }
    const auto bytes = file.readAll();
    try {
        gb_->loadState(std::span(reinterpret_cast<const std::uint8_t*>(bytes.constData()), static_cast<std::size_t>(bytes.size())));
        emitFrame();
        emit message(tr("Loaded state from slot %1.").arg(slot), 1);
    } catch (const StateError& ex) {
        emit message(tr("That save state can't be loaded: %1").arg(QString::fromUtf8(ex.what())), 3);
    }
}

void EmulatorController::setButton(int button, bool pressed) {
    if (gb_ && button >= 0 && button < 8) gb_->setButton(static_cast<Button>(button), pressed);
}

void EmulatorController::setFastForward(bool on, int speed) {
    fastForward_ = on;
    fastSpeed_ = std::clamp(speed, 2, 8);
}

void EmulatorController::setRewinding(bool on) {
    rewinding_ = on && rewindEnabled_;
}

void EmulatorController::setRewind(bool enabled, int seconds) {
    rewindEnabled_ = enabled;
    rewindSeconds_ = std::clamp(seconds, 2, 60);
    if (gb_) gb_->enableRewind(enabled ? static_cast<std::size_t>(rewindSeconds_ * 30) : 0);
}

void EmulatorController::setVolume(int volume) {
    volume_ = std::clamp(volume, 0, 100);
    if (gb_) gb_->apu().setVolume(static_cast<float>(volume_) / 100.0F);
}

void EmulatorController::setMuted(int channel, bool muted) {
    if (gb_) gb_->apu().setMuted(channel, muted);
}

void EmulatorController::setPalette(QRgb c0, QRgb c1, QRgb c2, QRgb c3) {
    palette_ = {c0, c1, c2, c3};
    emitFrame();
}

void EmulatorController::requestDebug(quint16 memoryAddress) {
    if (!gb_) return;
    static quint16 lastMemory = 0xC000;
    if (memoryAddress != 0xFFFF) lastMemory = static_cast<quint16>(memoryAddress & 0xFFF0);
    DebugSnapshot s;
    s.regs = gb_->cpu().regs();
    s.ime = gb_->cpu().ime();
    s.halted = gb_->cpu().halted();
    s.locked = gb_->cpu().locked();
    s.paused = paused_;
    s.cycles = gb_->cycles();
    s.frames = gb_->frameCount();
    s.ly = gb_->bus().ppu().line();
    s.mode = gb_->bus().ppu().mode();
    s.ie = gb_->bus().ie();
    s.iflag = gb_->peek(0xFF0F);
    const auto pc = s.regs.pc;
    bool anchorOk = false;
    auto addr = disasmAnchor_;
    for (int i = 0; i < 40; ++i) {
        if (addr == pc) anchorOk = true;
        addr = static_cast<quint16>(addr + instructionLength(gb_->peek(addr)));
    }
    if (!anchorOk || static_cast<int>(pc) - static_cast<int>(disasmAnchor_) > 90) disasmAnchor_ = pc;
    addr = disasmAnchor_;
    for (int i = 0; i < 64; ++i) {
        const auto d = disassemble([this](std::uint16_t a) { return gb_->peek(a); }, addr);
        s.disasm.push_back({addr, hexBytes(*gb_, addr, d.length), QString::fromStdString(d.text)});
        addr = static_cast<quint16>(addr + d.length);
    }
    s.memoryAddress = lastMemory;
    s.memory.resize(256);
    for (int i = 0; i < 256; ++i) s.memory[i] = static_cast<char>(gb_->peek(static_cast<quint16>(lastMemory + i)));
    for (auto b : gb_->breakpoints()) s.breakpoints.push_back(b);
    for (auto w : gb_->watchpoints()) s.watchpoints.push_back(w);
    s.serial = QString::fromLatin1(gb_->bus().serial().output().c_str()).right(2000);
    s.stopReason = lastStop_;
    emit debugReady(s);
}

void EmulatorController::requestVideo() {
    if (!gb_) return;
    VideoSnapshot v;
    const auto& vram = gb_->bus().ppu().vram();
    const auto& oam = gb_->bus().ppu().oam();
    v.vram = QByteArray(reinterpret_cast<const char*>(vram.data()), static_cast<qsizetype>(vram.size()));
    v.oam = QByteArray(reinterpret_cast<const char*>(oam.data()), static_cast<qsizetype>(oam.size()));
    v.lcdc = gb_->peek(0xFF40);
    v.scy = gb_->peek(0xFF42);
    v.scx = gb_->peek(0xFF43);
    v.bgp = gb_->peek(0xFF47);
    v.obp0 = gb_->peek(0xFF48);
    v.obp1 = gb_->peek(0xFF49);
    v.wy = gb_->peek(0xFF4A);
    v.wx = gb_->peek(0xFF4B);
    emit videoReady(v);
}

void EmulatorController::saveScreenshot(const QString& path) {
    if (!gb_) return;
    const auto image =
        renderFrame(gb_->frame(), palette_).scaled(Ppu::Width * 4, Ppu::Height * 4, Qt::IgnoreAspectRatio, Qt::FastTransformation);
    emit message(image.save(path) ? tr("Screenshot saved.") : tr("Could not save the screenshot."), image.isNull() ? 3 : 1);
}

void EmulatorController::saveBattery() {
    if (!gb_ || !gb_->cartridge().battery) return;
    const auto path = savePath(QStringLiteral("sav"));
    if (path.isEmpty()) return;
    const auto ram = gb_->batteryRam();
    if (!writeAtomically(path, gb_->batteryRam())) emit message(tr("Could not write the battery save."), 3);
}

}  // namespace pb::app
