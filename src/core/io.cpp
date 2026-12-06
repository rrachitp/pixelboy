#include "io.h"

namespace pb {

bool Timer::selectedBit(std::uint16_t counter, std::uint8_t tac) const {
    if ((tac & 0x04) == 0) return false;
    static constexpr std::uint8_t Bits[4] = {9, 3, 5, 7};
    return ((counter >> Bits[tac & 3]) & 1) != 0;
}

void Timer::increment() {
    if (tima_ == 0xFF) {
        tima_ = 0;
        overflowPending_ = true;
    } else {
        ++tima_;
    }
}

void Timer::checkSequencer(std::uint16_t before, std::uint16_t after) {
    if ((before & 0x1000) != 0 && (after & 0x1000) == 0 && onFrameSequencerTick) onFrameSequencerTick();
}

void Timer::tickM(std::uint8_t& interruptFlags) {
    reloading_ = false;
    if (overflowPending_) {
        overflowPending_ = false;
        tima_ = tma_;
        interruptFlags |= irq::Timer;
        reloading_ = true;
    }
    const auto before = div_;
    div_ = static_cast<std::uint16_t>(div_ + 4);
    if (selectedBit(before, tac_) && !selectedBit(div_, tac_)) increment();
    checkSequencer(before, div_);
}

void Timer::writeDiv() {
    const auto before = div_;
    div_ = 0;
    if (selectedBit(before, tac_)) increment();
    checkSequencer(before, div_);
}

void Timer::writeTima(std::uint8_t value) {
    if (reloading_) return;
    tima_ = value;
    overflowPending_ = false;
}

void Timer::writeTma(std::uint8_t value) {
    tma_ = value;
    if (reloading_) tima_ = value;
}

void Timer::writeTac(std::uint8_t value) {
    const bool before = selectedBit(div_, tac_);
    tac_ = static_cast<std::uint8_t>(value & 7);
    if (before && !selectedBit(div_, tac_)) increment();
}

void Timer::save(StateWriter& w) const {
    w.put(div_);
    w.put(tima_);
    w.put(tma_);
    w.put(tac_);
    w.put(overflowPending_);
    w.put(reloading_);
}

void Timer::load(StateReader& r) {
    r.get(div_);
    r.get(tima_);
    r.get(tma_);
    r.get(tac_);
    r.get(overflowPending_);
    r.get(reloading_);
}

void Joypad::setPressed(Button button, bool pressed, std::uint8_t& interruptFlags) {
    const auto bit = static_cast<std::uint8_t>(1U << static_cast<unsigned>(button));
    const auto before = read();
    pressed_ = pressed ? static_cast<std::uint8_t>(pressed_ | bit) : static_cast<std::uint8_t>(pressed_ & ~bit);
    const auto after = read();
    if ((before & ~after & 0x0F) != 0) interruptFlags |= irq::Joypad;
}

std::uint8_t Joypad::read() const {
    std::uint8_t low = 0x0F;
    if ((select_ & 0x10) == 0) low &= static_cast<std::uint8_t>(~(pressed_ & 0x0F));
    if ((select_ & 0x20) == 0) low &= static_cast<std::uint8_t>(~(pressed_ >> 4));
    return static_cast<std::uint8_t>(0xC0 | select_ | (low & 0x0F));
}

void Joypad::save(StateWriter& w) const {
    w.put(select_);
    w.put(pressed_);
}

void Joypad::load(StateReader& r) {
    r.get(select_);
    r.get(pressed_);
}

void Serial::writeControl(std::uint8_t value) {
    control_ = static_cast<std::uint8_t>(value & 0x81);
    if ((control_ & 0x81) == 0x81) {
        if (output_.size() < MaxOutput) output_.push_back(static_cast<char>(data_));
        remaining_ = 4096 / 4;
    }
}

void Serial::tickM(std::uint8_t& interruptFlags) {
    if (remaining_ == 0) return;
    if (--remaining_ == 0) {
        data_ = 0xFF;
        control_ &= 0x7F;
        interruptFlags |= irq::Serial;
    }
}

void Serial::save(StateWriter& w) const {
    w.put(data_);
    w.put(control_);
    w.put(remaining_);
}

void Serial::load(StateReader& r) {
    r.get(data_);
    r.get(control_);
    r.get(remaining_);
}

}  // namespace pb
