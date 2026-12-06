#include "bus.h"

namespace pb {

Bus::Bus(std::unique_ptr<Cartridge> cart) : cart_(std::move(cart)) {
    timer_.onFrameSequencerTick = [this] { apu_.frameSequencerStep(); };
    reset();
}

void Bus::reset() {
    wram_.fill(0);
    hram_.fill(0);
    ie_ = 0;
    if_ = 0xE1;
    dmaActive_ = false;
    dmaStartDelay_ = 0;
    struct IoValue {
        std::uint16_t address;
        std::uint8_t value;
    };
    static constexpr std::array<IoValue, 21> PostBoot = {{
        {0xFF10, 0x80}, {0xFF11, 0xBF}, {0xFF12, 0xF3}, {0xFF14, 0xBF}, {0xFF16, 0x3F}, {0xFF17, 0x00}, {0xFF19, 0xBF},
        {0xFF1A, 0x7F}, {0xFF1B, 0xFF}, {0xFF1C, 0x9F}, {0xFF1E, 0xBF}, {0xFF20, 0xFF}, {0xFF21, 0x00}, {0xFF22, 0x00},
        {0xFF23, 0xBF}, {0xFF24, 0x77}, {0xFF25, 0xF3}, {0xFF26, 0xF1}, {0xFF40, 0x91}, {0xFF47, 0xFC}, {0xFF05, 0x00},
    }};
    for (const auto& [address, value] : PostBoot) {
        if (address >= 0xFF10 && address <= 0xFF26)
            apu_.write(address, value);
        else if (address >= 0xFF40)
            ppu_.writeRegister(address, value, if_);
    }
    apu_.write(0xFF14, 0x3F);
    apu_.write(0xFF19, 0x3F);
    apu_.write(0xFF1E, 0x3F);
    apu_.write(0xFF23, 0x3F);
}

void Bus::powerCycle() {
    const auto rate = apu_.sampleRate();
    ppu_ = Ppu{};
    apu_ = Apu(rate);
    auto callback = std::move(timer_.onFrameSequencerTick);
    timer_ = Timer{};
    timer_.onFrameSequencerTick = std::move(callback);
    joypad_ = Joypad{};
    serial_ = Serial{};
    cart_->resetBanks();
    cycles_ = 0;
    reset();
}

void Bus::tick() {
    cycles_ += 4;
    timer_.tickM(if_);
    serial_.tickM(if_);
    ppu_.tickM(if_);
    apu_.tickM();
    cart_->tickRtc(4);

    if (dmaActive_) {
        const auto src = static_cast<std::uint16_t>(dmaSource_ + dmaIndex_);
        const auto value = src >= 0xE000 ? wram_[(src - 0xE000) & 0x1FFF] : peek(src);
        dmaByte_ = value;
        ppu_.dmaWriteOam(dmaIndex_, value);
        if (++dmaIndex_ == 0xA0) {
            dmaActive_ = false;
            ppu_.setDmaActive(false);
        }
    }
    if (dmaStartDelay_ > 0) --dmaStartDelay_;
    if (dmaStartDelay_ == 0 && dmaPendingStart_) {
        dmaPendingStart_ = false;
        dmaActive_ = true;
        dmaSource_ = dmaPendingSource_;
        dmaIndex_ = 0;
        ppu_.setDmaActive(true);
    }
}

std::uint8_t Bus::peek(std::uint16_t address) const {
    if (address < 0x8000) return cart_->read(address);
    if (address < 0xA000) return ppu_.vram()[address - 0x8000];
    if (address < 0xC000) return cart_->read(address);
    if (address < 0xE000) return wram_[address - 0xC000];
    if (address < 0xFE00) return wram_[address - 0xE000];
    if (address < 0xFEA0) return ppu_.oam()[address - 0xFE00];
    if (address < 0xFF00) return 0x00;
    if (address >= 0xFF80 && address < 0xFFFF) return hram_[address - 0xFF80];
    if (address == 0xFFFF) return ie_;
    switch (address) {
        case 0xFF00: return joypad_.read();
        case 0xFF01: return serial_.readData();
        case 0xFF02: return serial_.readControl();
        case 0xFF04: return timer_.readDiv();
        case 0xFF05: return timer_.readTima();
        case 0xFF06: return timer_.readTma();
        case 0xFF07: return timer_.readTac();
        case 0xFF0F: return static_cast<std::uint8_t>(0xE0 | if_);
        case 0xFF46: return dmaReg_;
        default: break;
    }
    if (address >= 0xFF10 && address <= 0xFF3F) return apu_.read(address);
    if (address >= 0xFF40 && address <= 0xFF4B) return ppu_.readRegister(address);
    return 0xFF;
}

std::uint8_t Bus::read(std::uint16_t address) {
    if (dmaConflict(address)) {
        checkWatch(address, false, dmaByte_);
        return dmaByte_;
    }
    std::uint8_t value = 0;
    if (address >= 0x8000 && address < 0xA000)
        value = ppu_.cpuReadVram(address);
    else if (address >= 0xFE00 && address < 0xFEA0)
        value = ppu_.cpuReadOam(address);
    else
        value = peek(address);
    checkWatch(address, false, value);
    return value;
}

void Bus::write(std::uint16_t address, std::uint8_t value) {
    checkWatch(address, true, value);
    if (dmaConflict(address)) return;
    poke(address, value);
}

void Bus::poke(std::uint16_t address, std::uint8_t value) {
    if (address < 0x8000) {
        cart_->write(address, value);
        return;
    }
    if (address < 0xA000) return ppu_.cpuWriteVram(address, value);
    if (address < 0xC000) return cart_->write(address, value);
    if (address < 0xE000) {
        wram_[address - 0xC000] = value;
        return;
    }
    if (address < 0xFE00) {
        wram_[address - 0xE000] = value;
        return;
    }
    if (address < 0xFEA0) return ppu_.cpuWriteOam(address, value);
    if (address < 0xFF00) return;
    if (address >= 0xFF80 && address < 0xFFFF) {
        hram_[address - 0xFF80] = value;
        return;
    }
    if (address == 0xFFFF) {
        ie_ = value;
        return;
    }
    switch (address) {
        case 0xFF00: joypad_.write(value); return;
        case 0xFF01: serial_.writeData(value); return;
        case 0xFF02: serial_.writeControl(value); return;
        case 0xFF04: timer_.writeDiv(); return;
        case 0xFF05: timer_.writeTima(value); return;
        case 0xFF06: timer_.writeTma(value); return;
        case 0xFF07: timer_.writeTac(value); return;
        case 0xFF0F: if_ = static_cast<std::uint8_t>(value & 0x1F); return;
        case 0xFF46:
            dmaReg_ = value;
            dmaPendingSource_ = static_cast<std::uint16_t>(value << 8);
            dmaStartDelay_ = 2;
            dmaPendingStart_ = true;
            return;
        default: break;
    }
    if (address >= 0xFF10 && address <= 0xFF3F) return apu_.write(address, value);
    if (address >= 0xFF40 && address <= 0xFF4B) return ppu_.writeRegister(address, value, if_);
}

void Bus::checkWatch(std::uint16_t address, bool write, std::uint8_t value) {
    if (!watchEnabled_ || !watch_[address] || watchHit_) return;
    watchHit_ = true;
    lastHit_ = {address, write, value};
}

bool Bus::takeWatchHit(WatchHit& hit) {
    if (!watchHit_) return false;
    hit = lastHit_;
    watchHit_ = false;
    return true;
}

void Bus::save(StateWriter& w) const {
    cart_->save(w);
    ppu_.save(w);
    apu_.save(w);
    timer_.save(w);
    joypad_.save(w);
    serial_.save(w);
    w.put(wram_);
    w.put(hram_);
    w.put(ie_);
    w.put(if_);
    w.put(cycles_);
    w.put(dmaActive_);
    w.put(dmaSource_);
    w.put(dmaIndex_);
    w.put(dmaStartDelay_);
    w.put(dmaPendingSource_);
    w.put(dmaReg_);
    w.put(dmaByte_);
    w.put(dmaPendingStart_);
}

void Bus::load(StateReader& r) {
    cart_->load(r);
    ppu_.load(r);
    apu_.load(r);
    timer_.load(r);
    joypad_.load(r);
    serial_.load(r);
    r.get(wram_);
    r.get(hram_);
    r.get(ie_);
    r.get(if_);
    r.get(cycles_);
    r.get(dmaActive_);
    r.get(dmaSource_);
    r.get(dmaIndex_);
    r.get(dmaStartDelay_);
    r.get(dmaPendingSource_);
    r.get(dmaReg_);
    r.get(dmaByte_);
    r.get(dmaPendingStart_);
    if (dmaIndex_ >= 0xA0) dmaActive_ = false;
}

}  // namespace pb
