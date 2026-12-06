#pragma once

#include <cstdint>
#include <deque>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <vector>

#include "bus.h"
#include "cpu.h"

namespace pb {

enum class StopReason : std::uint8_t { FrameDone, Breakpoint, Watchpoint, Locked, Budget };

struct RunResult {
    StopReason reason = StopReason::FrameDone;
    std::uint16_t pc = 0;
    WatchHit watch{};
};

class GameBoy {
public:
    static constexpr std::uint32_t CyclesPerFrame = 70224;
    static constexpr std::uint32_t ClockHz = 4194304;

    explicit GameBoy(std::vector<std::uint8_t> rom, int sampleRate = 48000);

    void reset();
    RunResult runFrame();
    RunResult runCycles(std::uint64_t cycles);
    void stepInstruction();
    RunResult stepOver();
    RunResult runUntilReturn();

    void setButton(Button button, bool pressed) { bus_.setJoypad(button, pressed); }

    [[nodiscard]] const CartridgeInfo& cartridge() const { return bus_.cart().info(); }
    [[nodiscard]] const Ppu::Frame& frame() const { return bus_.ppu().frame(); }
    [[nodiscard]] std::uint64_t frameCount() const { return bus_.ppu().frameCount(); }
    [[nodiscard]] std::uint64_t cycles() const { return bus_.cycles(); }
    Cpu& cpu() { return cpu_; }
    [[nodiscard]] const Cpu& cpu() const { return cpu_; }
    Bus& bus() { return bus_; }
    [[nodiscard]] const Bus& bus() const { return bus_; }
    Apu& apu() { return bus_.apu(); }
    [[nodiscard]] std::uint8_t peek(std::uint16_t address) const { return bus_.peek(address); }

    std::set<std::uint16_t>& breakpoints() { return breakpoints_; }
    void toggleBreakpoint(std::uint16_t address);
    void setSoftwareBreakpoint(bool enabled) { softwareBreak_ = enabled; }
    [[nodiscard]] bool softwareBreakpoint() const { return softwareBreak_; }
    void setWatchpoint(std::uint16_t address, bool on);
    [[nodiscard]] std::vector<std::uint16_t> watchpoints() const;

    [[nodiscard]] std::vector<std::uint8_t> saveState() const;
    void loadState(std::span<const std::uint8_t> data);
    [[nodiscard]] std::span<const std::uint8_t> batteryRam() const { return bus_.cart().ram(); }
    bool loadBatteryRam(std::span<const std::uint8_t> data) { return bus_.cart().loadRam(data); }
    [[nodiscard]] std::uint32_t romChecksum() const { return romChecksum_; }

    void enableRewind(std::size_t frames) {
        rewindCapacity_ = frames;
        if (frames == 0) rewind_.clear();
    }
    bool rewindFrame();
    [[nodiscard]] std::size_t rewindDepth() const { return rewind_.size(); }

private:
    RunResult run(std::uint64_t untilCycle, bool stopAtFrame, std::optional<std::uint16_t> stopSp);
    void captureRewind();

    std::uint32_t romChecksum_ = 0;
    Bus bus_;
    Cpu cpu_;
    std::set<std::uint16_t> breakpoints_;
    bool softwareBreak_ = false;
    std::deque<std::pair<std::uint64_t, std::vector<std::uint8_t>>> rewind_;
    std::size_t rewindCapacity_ = 0;
    std::uint64_t lastRewindFrame_ = 0;
};

}  // namespace pb
