#pragma once

#include <cstdint>
#include <functional>
#include <string>

#include "state.h"

namespace pb {

namespace irq {
constexpr std::uint8_t VBlank = 0x01;
constexpr std::uint8_t Stat = 0x02;
constexpr std::uint8_t Timer = 0x04;
constexpr std::uint8_t Serial = 0x08;
constexpr std::uint8_t Joypad = 0x10;
}  // namespace irq

class Timer {
public:
    std::function<void()> onFrameSequencerTick;

    void tickM(std::uint8_t& interruptFlags);
    [[nodiscard]] std::uint8_t readDiv() const { return static_cast<std::uint8_t>(div_ >> 8); }
    [[nodiscard]] std::uint8_t readTima() const { return tima_; }
    [[nodiscard]] std::uint8_t readTma() const { return tma_; }
    [[nodiscard]] std::uint8_t readTac() const { return static_cast<std::uint8_t>(0xF8 | tac_); }
    [[nodiscard]] std::uint16_t counter() const { return div_; }
    void writeDiv();
    void writeTima(std::uint8_t value);
    void writeTma(std::uint8_t value);
    void writeTac(std::uint8_t value);
    void setCounter(std::uint16_t value) { div_ = value; }

    void save(StateWriter& w) const;
    void load(StateReader& r);

private:
    [[nodiscard]] bool selectedBit(std::uint16_t counter, std::uint8_t tac) const;
    void increment();
    void checkSequencer(std::uint16_t before, std::uint16_t after);

    std::uint16_t div_ = 0xABCC;
    std::uint8_t tima_ = 0;
    std::uint8_t tma_ = 0;
    std::uint8_t tac_ = 0;
    bool overflowPending_ = false;
    bool reloading_ = false;
};

enum class Button : std::uint8_t { Right, Left, Up, Down, A, B, Select, Start };

class Joypad {
public:
    void setPressed(Button button, bool pressed, std::uint8_t& interruptFlags);
    [[nodiscard]] std::uint8_t read() const;
    void write(std::uint8_t value) { select_ = static_cast<std::uint8_t>(value & 0x30); }
    [[nodiscard]] std::uint8_t pressedMask() const { return pressed_; }

    void save(StateWriter& w) const;
    void load(StateReader& r);

private:
    std::uint8_t select_ = 0x30;
    std::uint8_t pressed_ = 0;
};

class Serial {
public:
    static constexpr std::size_t MaxOutput = 64 * 1024;

    void tickM(std::uint8_t& interruptFlags);
    [[nodiscard]] std::uint8_t readData() const { return data_; }
    [[nodiscard]] std::uint8_t readControl() const { return static_cast<std::uint8_t>(control_ | 0x7E); }
    void writeData(std::uint8_t value) { data_ = value; }
    void writeControl(std::uint8_t value);
    [[nodiscard]] const std::string& output() const { return output_; }
    void clearOutput() { output_.clear(); }

    void save(StateWriter& w) const;
    void load(StateReader& r);

private:
    std::uint8_t data_ = 0;
    std::uint8_t control_ = 0;
    std::uint32_t remaining_ = 0;
    std::string output_;
};

}  // namespace pb
