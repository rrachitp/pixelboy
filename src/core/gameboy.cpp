#include "gameboy.h"

#include <algorithm>
#include <array>
#include <cstring>

#include "disasm.h"

namespace pb {

namespace {
constexpr std::array<char, 4> Magic = {'P', 'X', 'B', 'Y'};
constexpr std::uint32_t StateVersion = 1;

std::uint32_t crc32(std::span<const std::uint8_t> data) {
    std::uint32_t crc = 0xFFFFFFFFU;
    for (auto byte : data) {
        crc ^= byte;
        for (int i = 0; i < 8; ++i) crc = (crc >> 1) ^ (0xEDB88320U & (0U - (crc & 1U)));
    }
    return ~crc;
}
}  // namespace

GameBoy::GameBoy(std::vector<std::uint8_t> rom, int sampleRate)
    : romChecksum_(crc32(rom)), bus_(Cartridge::load(std::move(rom))), cpu_(bus_) {
    bus_.apu().setSampleRate(sampleRate);
}

void GameBoy::reset() {
    bus_.powerCycle();
    cpu_.reset();
    rewind_.clear();
}

void GameBoy::toggleBreakpoint(std::uint16_t address) {
    if (!breakpoints_.erase(address)) breakpoints_.insert(address);
}

void GameBoy::setWatchpoint(std::uint16_t address, bool on) {
    bus_.watchpoints()[address] = on;
    const auto& w = bus_.watchpoints();
    bus_.setWatchEnabled(std::any_of(w.begin(), w.end(), [](bool b) { return b; }));
}

std::vector<std::uint16_t> GameBoy::watchpoints() const {
    std::vector<std::uint16_t> result;
    const auto& w = bus_.watchpoints();
    for (std::size_t i = 0; i < w.size(); ++i) {
        if (w[i]) result.push_back(static_cast<std::uint16_t>(i));
    }
    return result;
}

RunResult GameBoy::run(std::uint64_t untilCycle, bool stopAtFrame, std::optional<std::uint16_t> stopSp) {
    const auto startFrame = bus_.ppu().frameCount();
    const auto startCycles = bus_.cycles();
    bool first = true;
    while (true) {
        const auto pc = cpu_.regs().pc;
        if (!first && !cpu_.halted() && breakpoints_.contains(pc)) return {StopReason::Breakpoint, pc, {}};
        if (stopSp && !first && cpu_.regs().sp > *stopSp) return {StopReason::Breakpoint, pc, {}};
        first = false;
        cpu_.step();
        if (softwareBreak_ && cpu_.lastOpcode() == 0x40 && !cpu_.halted()) return {StopReason::Breakpoint, cpu_.regs().pc, {}};
        WatchHit hit;
        if (bus_.takeWatchHit(hit)) return {StopReason::Watchpoint, cpu_.regs().pc, hit};
        if (cpu_.locked()) return {StopReason::Locked, cpu_.regs().pc, {}};
        if (stopAtFrame && bus_.ppu().frameCount() != startFrame) break;
        if (stopAtFrame && !bus_.ppu().lcdOn() && bus_.cycles() - startCycles >= CyclesPerFrame) break;
        if (bus_.cycles() >= untilCycle) return {StopReason::Budget, cpu_.regs().pc, {}};
    }
    captureRewind();
    return {StopReason::FrameDone, cpu_.regs().pc, {}};
}

RunResult GameBoy::runFrame() {
    return run(bus_.cycles() + CyclesPerFrame * 2ULL, true, std::nullopt);
}

RunResult GameBoy::runCycles(std::uint64_t cycles) {
    return run(bus_.cycles() + cycles, false, std::nullopt);
}

void GameBoy::stepInstruction() {
    cpu_.step();
    WatchHit ignored;
    (void)bus_.takeWatchHit(ignored);
}

RunResult GameBoy::stepOver() {
    const auto pc = cpu_.regs().pc;
    const auto op = bus_.peek(pc);
    const bool isCall = op == 0xCD || op == 0xC4 || op == 0xCC || op == 0xD4 || op == 0xDC || (op & 0xC7) == 0xC7;
    if (!isCall) {
        stepInstruction();
        return {StopReason::Breakpoint, cpu_.regs().pc, {}};
    }
    const auto next = static_cast<std::uint16_t>(pc + instructionLength(op));
    const bool had = breakpoints_.contains(next);
    breakpoints_.insert(next);
    auto result = run(bus_.cycles() + ClockHz * 10ULL, false, std::nullopt);
    if (!had) breakpoints_.erase(next);
    return result;
}

RunResult GameBoy::runUntilReturn() {
    return run(bus_.cycles() + ClockHz * 10ULL, false, cpu_.regs().sp);
}

std::vector<std::uint8_t> GameBoy::saveState() const {
    StateWriter w;
    w.put(Magic);
    w.put(StateVersion);
    w.put(romChecksum_);
    cpu_.save(w);
    bus_.save(w);
    return w.take();
}

void GameBoy::loadState(std::span<const std::uint8_t> data) {
    const auto backup = saveState();
    try {
        StateReader r(data);
        std::array<char, 4> magic{};
        std::uint32_t version = 0;
        std::uint32_t checksum = 0;
        r.get(magic);
        if (magic != Magic) throw StateError("not a pixelboy save state");
        r.get(version);
        if (version != StateVersion) throw StateError("save state is from an incompatible version");
        r.get(checksum);
        if (checksum != romChecksum_) throw StateError("save state belongs to a different game");
        cpu_.load(r);
        bus_.load(r);
        if (!r.done()) throw StateError("save state has trailing data");
    } catch (const StateError&) {
        StateReader restore(backup);
        std::array<char, 4> magic{};
        std::uint32_t version = 0;
        std::uint32_t checksum = 0;
        restore.get(magic);
        restore.get(version);
        restore.get(checksum);
        cpu_.load(restore);
        bus_.load(restore);
        throw;
    }
}

void GameBoy::captureRewind() {
    if (rewindCapacity_ == 0) return;
    const auto frame = bus_.ppu().frameCount();
    if (frame - lastRewindFrame_ < 2) return;
    lastRewindFrame_ = frame;
    rewind_.emplace_back(frame, saveState());
    while (rewind_.size() > rewindCapacity_) rewind_.pop_front();
}

bool GameBoy::rewindFrame() {
    while (!rewind_.empty() && rewind_.back().first >= bus_.ppu().frameCount()) rewind_.pop_back();
    if (rewind_.empty()) return false;
    auto state = std::move(rewind_.back().second);
    rewind_.pop_back();
    loadState(state);
    lastRewindFrame_ = bus_.ppu().frameCount();
    return true;
}

}  // namespace pb
