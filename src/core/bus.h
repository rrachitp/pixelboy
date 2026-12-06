#pragma once

#include <array>
#include <cstdint>
#include <memory>

#include "apu.h"
#include "cartridge.h"
#include "io.h"
#include "ppu.h"
#include "state.h"

namespace pb {

struct WatchHit {
    std::uint16_t address = 0;
    bool write = false;
    std::uint8_t value = 0;
};

class Bus {
public:
    explicit Bus(std::unique_ptr<Cartridge> cart);

    void reset();
    void powerCycle();
    void tick();
    [[nodiscard]] std::uint8_t read(std::uint16_t address);
    void write(std::uint16_t address, std::uint8_t value);
    [[nodiscard]] std::uint8_t peek(std::uint16_t address) const;
    void poke(std::uint16_t address, std::uint8_t value);

    [[nodiscard]] std::uint8_t pendingInterrupts() const { return static_cast<std::uint8_t>(ie_ & if_ & 0x1F); }
    [[nodiscard]] std::uint8_t ie() const { return ie_; }
    std::uint8_t& interruptFlags() { return if_; }
    void setJoypad(Button button, bool pressed) { joypad_.setPressed(button, pressed, if_); }

    Cartridge& cart() { return *cart_; }
    [[nodiscard]] const Cartridge& cart() const { return *cart_; }
    Ppu& ppu() { return ppu_; }
    [[nodiscard]] const Ppu& ppu() const { return ppu_; }
    Apu& apu() { return apu_; }
    [[nodiscard]] const Apu& apu() const { return apu_; }
    Timer& timer() { return timer_; }
    Serial& serial() { return serial_; }
    [[nodiscard]] const Serial& serial() const { return serial_; }
    [[nodiscard]] const Joypad& joypad() const { return joypad_; }
    [[nodiscard]] std::uint64_t cycles() const { return cycles_; }

    std::array<bool, 0x10000>& watchpoints() { return watch_; }
    [[nodiscard]] const std::array<bool, 0x10000>& watchpoints() const { return watch_; }
    void setWatchEnabled(bool enabled) { watchEnabled_ = enabled; }
    [[nodiscard]] bool takeWatchHit(WatchHit& hit);

    void save(StateWriter& w) const;
    void load(StateReader& r);

private:
    [[nodiscard]] static bool onVramBus(std::uint16_t address) { return address >= 0x8000 && address < 0xA000; }
    [[nodiscard]] bool dmaConflict(std::uint16_t address) const {
        if (!dmaActive_ || address >= 0xFE00) return false;
        return onVramBus(address) == onVramBus(dmaSource_);
    }
    void checkWatch(std::uint16_t address, bool write, std::uint8_t value);

    std::unique_ptr<Cartridge> cart_;
    Ppu ppu_;
    Apu apu_;
    Timer timer_;
    Joypad joypad_;
    Serial serial_;
    std::array<std::uint8_t, 0x2000> wram_{};
    std::array<std::uint8_t, 0x7F> hram_{};
    std::uint8_t ie_ = 0;
    std::uint8_t if_ = 0xE1;
    std::uint64_t cycles_ = 0;

    bool dmaActive_ = false;
    std::uint16_t dmaSource_ = 0;
    std::uint8_t dmaIndex_ = 0;
    std::uint8_t dmaStartDelay_ = 0;
    std::uint16_t dmaPendingSource_ = 0;
    std::uint8_t dmaReg_ = 0xFF;
    std::uint8_t dmaByte_ = 0xFF;
    bool dmaPendingStart_ = false;

    std::array<bool, 0x10000> watch_{};
    bool watchEnabled_ = false;
    bool watchHit_ = false;
    WatchHit lastHit_{};
};

}  // namespace pb
