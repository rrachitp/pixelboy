#include "ppu.h"

#include <algorithm>

#include "io.h"

namespace pb {

void Ppu::reset() {
    *this = Ppu{};
    line_ = 0;
    dot_ = 0;
    mode_ = 2;
}

void Ppu::setMode(int mode) {
    mode_ = mode;
}

std::uint8_t Ppu::readRegister(std::uint16_t address) const {
    switch (address) {
        case 0xFF40: return lcdc_;
        case 0xFF41: {
            const auto coincidence = lyRegister() == lyc_ ? 0x04 : 0x00;
            const auto mode = lcdOn() ? mode_ : 0;
            return static_cast<std::uint8_t>(0x80 | (stat_ & 0x78) | coincidence | mode);
        }
        case 0xFF42: return scy_;
        case 0xFF43: return scx_;
        case 0xFF44: return lcdOn() ? lyRegister() : 0;
        case 0xFF45: return lyc_;
        case 0xFF47: return bgp_;
        case 0xFF48: return obp0_;
        case 0xFF49: return obp1_;
        case 0xFF4A: return wy_;
        case 0xFF4B: return wx_;
        default: return 0xFF;
    }
}

void Ppu::writeRegister(std::uint16_t address, std::uint8_t value, std::uint8_t& interruptFlags) {
    switch (address) {
        case 0xFF40: {
            const bool wasOn = lcdOn();
            lcdc_ = value;
            if (wasOn && !lcdOn()) {
                line_ = 0;
                dot_ = 0;
                mode_ = 0;
                statLine_ = false;
                back_.fill(0);
                front_.fill(0);
            } else if (!wasOn && lcdOn()) {
                line_ = 0;
                dot_ = 4;
                mode_ = 0;
                windowLine_ = 0;
                windowTriggered_ = wy_ == 0;
                skipFrame_ = true;
                updateStat(interruptFlags);
            }
            break;
        }
        case 0xFF41:
            stat_ = static_cast<std::uint8_t>(value & 0x78);
            if (lcdOn()) updateStat(interruptFlags);
            break;
        case 0xFF42: scy_ = value; break;
        case 0xFF43: scx_ = value; break;
        case 0xFF45:
            lyc_ = value;
            if (lcdOn()) updateStat(interruptFlags);
            break;
        case 0xFF47: bgp_ = value; break;
        case 0xFF48: obp0_ = value; break;
        case 0xFF49: obp1_ = value; break;
        case 0xFF4A: wy_ = value; break;
        case 0xFF4B: wx_ = value; break;
        default: break;
    }
}

std::uint8_t Ppu::cpuReadVram(std::uint16_t address) const {
    if (lcdOn() && mode_ == 3) return 0xFF;
    return vram_[address & 0x1FFF];
}

void Ppu::cpuWriteVram(std::uint16_t address, std::uint8_t value) {
    if (lcdOn() && mode_ == 3) return;
    vram_[address & 0x1FFF] = value;
}

std::uint8_t Ppu::cpuReadOam(std::uint16_t address) const {
    if (dmaActive_ || (lcdOn() && (mode_ == 2 || mode_ == 3))) return 0xFF;
    return oam_[address - 0xFE00];
}

void Ppu::cpuWriteOam(std::uint16_t address, std::uint8_t value) {
    if (dmaActive_ || (lcdOn() && (mode_ == 2 || mode_ == 3))) return;
    oam_[address - 0xFE00] = value;
}

void Ppu::updateStat(std::uint8_t& interruptFlags) {
    const bool lycMatch = lyRegister() == lyc_;
    const bool line = ((stat_ & 0x40) != 0 && lycMatch) || ((stat_ & 0x08) != 0 && mode_ == 0) || ((stat_ & 0x10) != 0 && mode_ == 1) ||
                      ((stat_ & 0x20) != 0 && mode_ == 2) || ((stat_ & 0x20) != 0 && line_ == 144 && dot_ < 4);
    if (line && !statLine_) interruptFlags |= irq::Stat;
    statLine_ = line;
}

void Ppu::selectSprites() {
    spriteCount_ = 0;
    const int height = (lcdc_ & 0x04) != 0 ? 16 : 8;
    for (int i = 0; i < 40 && spriteCount_ < 10; ++i) {
        const int y = oam_[static_cast<std::size_t>(i) * 4] - 16;
        if (line_ >= y && line_ < y + height) sprites_[static_cast<std::size_t>(spriteCount_++)] = static_cast<std::uint8_t>(i);
    }
    std::stable_sort(sprites_.begin(), sprites_.begin() + spriteCount_,
                     [this](std::uint8_t a, std::uint8_t b) { return oam_[a * 4U + 1] < oam_[b * 4U + 1]; });
}

void Ppu::startLine() {
    if (line_ == wy_) windowTriggered_ = true;
    selectSprites();
}

void Ppu::renderLine() {
    std::array<std::uint8_t, Width> bgIndex{};
    auto* out = back_.data() + static_cast<std::ptrdiff_t>(line_) * Width;
    const bool bgOn = (lcdc_ & 0x01) != 0;
    const bool windowOn = bgOn && (lcdc_ & 0x20) != 0 && windowTriggered_ && wx_ <= 166;
    bool windowUsed = false;
    const bool unsignedTiles = (lcdc_ & 0x10) != 0;

    auto tilePixel = [&](std::uint16_t mapBase, int px, int py) -> std::uint8_t {
        const int mapIndex = mapBase - 0x8000 + (py / 8) * 32 + (px / 8);
        const auto tile = vram_[static_cast<std::size_t>(mapIndex)];
        const int tileAddr = unsignedTiles ? tile * 16 : 0x1000 + static_cast<std::int8_t>(tile) * 16;
        const int rowOffset = tileAddr + (py % 8) * 2;
        const auto row = static_cast<std::size_t>(rowOffset);
        const int bit = 7 - (px % 8);
        return static_cast<std::uint8_t>(((vram_[row] >> bit) & 1) | (((vram_[row + 1] >> bit) & 1) << 1));
    };

    for (int x = 0; x < Width; ++x) {
        std::uint8_t idx = 0;
        if (bgOn) {
            if (windowOn && x >= wx_ - 7) {
                windowUsed = true;
                idx = tilePixel((lcdc_ & 0x40) != 0 ? 0x9C00 : 0x9800, x - (wx_ - 7), windowLine_);
            } else {
                idx = tilePixel((lcdc_ & 0x08) != 0 ? 0x9C00 : 0x9800, (x + scx_) & 0xFF, (line_ + scy_) & 0xFF);
            }
        }
        bgIndex[static_cast<std::size_t>(x)] = idx;
        out[x] = static_cast<std::uint8_t>((bgp_ >> (idx * 2)) & 3);
    }
    if (windowUsed) ++windowLine_;

    if ((lcdc_ & 0x02) == 0) return;
    const int height = (lcdc_ & 0x04) != 0 ? 16 : 8;
    for (int x = 0; x < Width; ++x) {
        for (int s = 0; s < spriteCount_; ++s) {
            const auto* o = &oam_[sprites_[static_cast<std::size_t>(s)] * 4U];
            const int sx = o[1] - 8;
            if (x < sx || x >= sx + 8) continue;
            const auto flags = o[3];
            int row = line_ - (o[0] - 16);
            if ((flags & 0x40) != 0) row = height - 1 - row;
            auto tile = o[2];
            if (height == 16) tile = static_cast<std::uint8_t>(tile & 0xFE);
            const int tileOffset = tile * 16 + row * 2;
            const auto addr = static_cast<std::size_t>(tileOffset);
            int bit = x - sx;
            if ((flags & 0x20) == 0) bit = 7 - bit;
            const auto idx = static_cast<std::uint8_t>(((vram_[addr] >> bit) & 1) | (((vram_[addr + 1] >> bit) & 1) << 1));
            if (idx == 0) continue;
            if ((flags & 0x80) == 0 || bgIndex[static_cast<std::size_t>(x)] == 0) {
                const auto palette = (flags & 0x10) != 0 ? obp1_ : obp0_;
                out[x] = static_cast<std::uint8_t>((palette >> (idx * 2)) & 3);
            }
            break;
        }
    }
}

void Ppu::tickM(std::uint8_t& interruptFlags) {
    if (!lcdOn()) return;
    for (int i = 0; i < 4; ++i) {
        ++dot_;
        if (line_ < 144) {
            if (dot_ == 80) {
                setMode(3);
                renderLine();
                int length = 172 + (scx_ & 7) + spriteCount_ * 6;
                if ((lcdc_ & 0x20) != 0 && windowTriggered_ && wx_ <= 166) length += 6;
                mode3End_ = 80 + std::min(length, 289);
            } else if (dot_ == mode3End_) {
                setMode(0);
            }
        }
        if (dot_ == DotsPerLine) {
            dot_ = 0;
            ++line_;
            if (line_ == 144) {
                setMode(1);
                interruptFlags |= irq::VBlank;
                if (!skipFrame_) front_ = back_;
                skipFrame_ = false;
                ++frames_;
            } else if (line_ == Lines) {
                line_ = 0;
                windowLine_ = 0;
                windowTriggered_ = false;
                setMode(2);
                startLine();
            } else if (line_ < 144) {
                setMode(2);
                startLine();
            }
        }
    }
    updateStat(interruptFlags);
}

void Ppu::save(StateWriter& w) const {
    w.put(vram_);
    w.put(oam_);
    w.put(back_);
    w.put(front_);
    w.put(sprites_);
    w.put(spriteCount_);
    for (auto v : {lcdc_, stat_, scy_, scx_, lyc_, bgp_, obp0_, obp1_, wy_, wx_}) w.put(v);
    w.put(line_);
    w.put(dot_);
    w.put(mode_);
    w.put(mode3End_);
    w.put(windowLine_);
    w.put(windowTriggered_);
    w.put(statLine_);
    w.put(dmaActive_);
    w.put(skipFrame_);
    w.put(frames_);
}

void Ppu::load(StateReader& r) {
    r.get(vram_);
    r.get(oam_);
    r.get(back_);
    r.get(front_);
    r.get(sprites_);
    r.get(spriteCount_);
    if (spriteCount_ < 0 || spriteCount_ > 10) throw StateError("bad sprite count");
    for (auto* v : {&lcdc_, &stat_, &scy_, &scx_, &lyc_, &bgp_, &obp0_, &obp1_, &wy_, &wx_}) r.get(*v);
    r.get(line_);
    r.get(dot_);
    r.get(mode_);
    r.get(mode3End_);
    r.get(windowLine_);
    r.get(windowTriggered_);
    r.get(statLine_);
    r.get(dmaActive_);
    r.get(skipFrame_);
    r.get(frames_);
    if (line_ < 0 || line_ >= Lines || dot_ < 0 || dot_ >= DotsPerLine || mode_ < 0 || mode_ > 3) throw StateError("bad PPU timing state");
}

}  // namespace pb
