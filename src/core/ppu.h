#pragma once

#include <array>
#include <cstdint>

#include "state.h"

namespace pb {

class Ppu {
public:
    static constexpr int Width = 160;
    static constexpr int Height = 144;
    static constexpr int DotsPerLine = 456;
    static constexpr int Lines = 154;

    using Frame = std::array<std::uint8_t, Width * Height>;

    void reset();
    void tickM(std::uint8_t& interruptFlags);

    [[nodiscard]] std::uint8_t readRegister(std::uint16_t address) const;
    void writeRegister(std::uint16_t address, std::uint8_t value, std::uint8_t& interruptFlags);

    [[nodiscard]] std::uint8_t cpuReadVram(std::uint16_t address) const;
    void cpuWriteVram(std::uint16_t address, std::uint8_t value);
    [[nodiscard]] std::uint8_t cpuReadOam(std::uint16_t address) const;
    void cpuWriteOam(std::uint16_t address, std::uint8_t value);
    void dmaWriteOam(std::uint8_t index, std::uint8_t value) { oam_[index] = value; }
    void setDmaActive(bool active) { dmaActive_ = active; }

    [[nodiscard]] const std::array<std::uint8_t, 0x2000>& vram() const { return vram_; }
    [[nodiscard]] const std::array<std::uint8_t, 0xA0>& oam() const { return oam_; }
    [[nodiscard]] const Frame& frame() const { return front_; }
    [[nodiscard]] std::uint64_t frameCount() const { return frames_; }
    [[nodiscard]] int mode() const { return mode_; }
    [[nodiscard]] int line() const { return line_; }
    [[nodiscard]] int dot() const { return dot_; }
    [[nodiscard]] bool lcdOn() const { return (lcdc_ & 0x80) != 0; }

    void save(StateWriter& w) const;
    void load(StateReader& r);

private:
    void setMode(int mode);
    void startLine();
    void selectSprites();
    void renderLine();
    void updateStat(std::uint8_t& interruptFlags);
    [[nodiscard]] std::uint8_t lyRegister() const { return (line_ == 153 && dot_ >= 4) ? 0 : static_cast<std::uint8_t>(line_); }

    std::array<std::uint8_t, 0x2000> vram_{};
    std::array<std::uint8_t, 0xA0> oam_{};
    Frame back_{};
    Frame front_{};
    std::array<std::uint8_t, 10> sprites_{};
    int spriteCount_ = 0;

    std::uint8_t lcdc_ = 0x91;
    std::uint8_t stat_ = 0x00;
    std::uint8_t scy_ = 0;
    std::uint8_t scx_ = 0;
    std::uint8_t lyc_ = 0;
    std::uint8_t bgp_ = 0xFC;
    std::uint8_t obp0_ = 0xFF;
    std::uint8_t obp1_ = 0xFF;
    std::uint8_t wy_ = 0;
    std::uint8_t wx_ = 0;

    int line_ = 0;
    int dot_ = 0;
    int mode_ = 2;
    int mode3End_ = 252;
    int windowLine_ = 0;
    bool windowTriggered_ = false;
    bool statLine_ = false;
    bool dmaActive_ = false;
    bool skipFrame_ = false;
    std::uint64_t frames_ = 0;
};

}  // namespace pb
