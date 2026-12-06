#include "cartridge.h"

#include <algorithm>

namespace pb {

namespace {
constexpr std::uint32_t CyclesPerSecond = 4194304;

std::size_t ramSizeFromCode(std::uint8_t code) {
    switch (code) {
        case 0x01: return 2 * 1024;
        case 0x02: return 8 * 1024;
        case 0x03: return 32 * 1024;
        case 0x04: return 128 * 1024;
        case 0x05: return 64 * 1024;
        default: return 0;
    }
}
}  // namespace

std::string CartridgeInfo::typeName() const {
    std::string name;
    switch (mbc) {
        case MbcKind::None: name = "ROM only"; break;
        case MbcKind::Mbc1: name = "MBC1"; break;
        case MbcKind::Mbc2: name = "MBC2"; break;
        case MbcKind::Mbc3: name = "MBC3"; break;
        case MbcKind::Mbc5: name = "MBC5"; break;
    }
    if (ramBytes > 0) name += "+RAM";
    if (rtc) name += "+RTC";
    if (rumble) name += "+RUMBLE";
    if (battery) name += "+BATTERY";
    return name;
}

CartridgeInfo Cartridge::parseHeader(std::span<const std::uint8_t> rom) {
    if (rom.size() < 0x150) throw LoadError("File is too small to be a Game Boy ROM.");
    if (rom.size() > MaxRomSize) throw LoadError("File is larger than 8 MB, which no Game Boy cartridge supports.");

    CartridgeInfo info;
    for (std::size_t i = 0x134; i < 0x144; ++i) {
        const auto c = rom[i];
        if (c == 0) break;
        if (i >= 0x13F && (c & 0x80) != 0) break;
        info.title.push_back(c >= 0x20 && c < 0x7F ? static_cast<char>(c) : '?');
    }
    while (!info.title.empty() && info.title.back() == ' ') info.title.pop_back();
    info.cgbSupported = (rom[0x143] & 0x80) != 0;
    info.cgbOnly = rom[0x143] == 0xC0;
    info.type = rom[0x147];

    std::uint8_t sum = 0;
    for (std::size_t i = 0x134; i <= 0x14C; ++i) sum = static_cast<std::uint8_t>(sum - rom[i] - 1);
    info.headerChecksum = rom[0x14D];
    info.headerChecksumOk = sum == rom[0x14D];

    const auto ramCode = rom[0x149];
    switch (info.type) {
        case 0x00: break;
        case 0x08: info.ramBytes = ramSizeFromCode(ramCode); break;
        case 0x09:
            info.ramBytes = ramSizeFromCode(ramCode);
            info.battery = true;
            break;
        case 0x01: info.mbc = MbcKind::Mbc1; break;
        case 0x02:
            info.mbc = MbcKind::Mbc1;
            info.ramBytes = ramSizeFromCode(ramCode);
            break;
        case 0x03:
            info.mbc = MbcKind::Mbc1;
            info.ramBytes = ramSizeFromCode(ramCode);
            info.battery = true;
            break;
        case 0x05:
            info.mbc = MbcKind::Mbc2;
            info.ramBytes = 512;
            break;
        case 0x06:
            info.mbc = MbcKind::Mbc2;
            info.ramBytes = 512;
            info.battery = true;
            break;
        case 0x0F:
            info.mbc = MbcKind::Mbc3;
            info.rtc = true;
            info.battery = true;
            break;
        case 0x10:
            info.mbc = MbcKind::Mbc3;
            info.rtc = true;
            info.battery = true;
            info.ramBytes = ramSizeFromCode(ramCode);
            break;
        case 0x11: info.mbc = MbcKind::Mbc3; break;
        case 0x12:
            info.mbc = MbcKind::Mbc3;
            info.ramBytes = ramSizeFromCode(ramCode);
            break;
        case 0x13:
            info.mbc = MbcKind::Mbc3;
            info.ramBytes = ramSizeFromCode(ramCode);
            info.battery = true;
            break;
        case 0x19: info.mbc = MbcKind::Mbc5; break;
        case 0x1A:
            info.mbc = MbcKind::Mbc5;
            info.ramBytes = ramSizeFromCode(ramCode);
            break;
        case 0x1B:
            info.mbc = MbcKind::Mbc5;
            info.ramBytes = ramSizeFromCode(ramCode);
            info.battery = true;
            break;
        case 0x1C:
            info.mbc = MbcKind::Mbc5;
            info.rumble = true;
            break;
        case 0x1D:
            info.mbc = MbcKind::Mbc5;
            info.rumble = true;
            info.ramBytes = ramSizeFromCode(ramCode);
            break;
        case 0x1E:
            info.mbc = MbcKind::Mbc5;
            info.rumble = true;
            info.ramBytes = ramSizeFromCode(ramCode);
            info.battery = true;
            break;
        default: throw LoadError("This cartridge type (0x" + std::to_string(info.type) + ") is not supported yet.");
    }

    const auto romCode = rom[0x148];
    const std::size_t declared = romCode <= 8 ? (std::size_t{32} * 1024) << romCode : rom.size();
    std::size_t banks = std::max<std::size_t>(2, (std::max(declared, rom.size()) + 0x3FFF) / 0x4000);
    std::size_t pow2 = 2;
    while (pow2 < banks) pow2 <<= 1;
    info.romBanks = pow2;
    return info;
}

std::unique_ptr<Cartridge> Cartridge::load(std::vector<std::uint8_t> rom) {
    auto info = parseHeader(rom);
    return std::unique_ptr<Cartridge>(new Cartridge(std::move(rom), std::move(info)));
}

Cartridge::Cartridge(std::vector<std::uint8_t> rom, CartridgeInfo info) : rom_(std::move(rom)), info_(std::move(info)) {
    rom_.resize(info_.romBanks * 0x4000, 0xFF);
    ram_.assign(info_.ramBytes, 0xFF);
}

std::size_t Cartridge::romBank() const {
    switch (info_.mbc) {
        case MbcKind::Mbc1: return ((static_cast<std::size_t>(ramBankReg_ & 3) << 5) | (romBankReg_ & 0x1F)) & (info_.romBanks - 1);
        case MbcKind::Mbc2:
        case MbcKind::Mbc3:
        case MbcKind::Mbc5: return romBankReg_ & (info_.romBanks - 1);
        case MbcKind::None: return 1;
    }
    return 1;
}

std::uint8_t Cartridge::read(std::uint16_t address) const {
    if (address < 0x4000) {
        std::size_t bank = 0;
        if (info_.mbc == MbcKind::Mbc1 && bankMode_ == 1) bank = (static_cast<std::size_t>(ramBankReg_ & 3) << 5) & (info_.romBanks - 1);
        return rom_[bank * 0x4000 + address];
    }
    if (address < 0x8000) return rom_[romBank() * 0x4000 + (address - 0x4000)];
    if (address >= 0xA000 && address < 0xC000) {
        if (!ramEnabled_) return 0xFF;
        if (info_.mbc == MbcKind::Mbc3 && ramBankReg_ >= 0x08 && ramBankReg_ <= 0x0C) return rtcLatched_[ramBankReg_ - 0x08];
        if (ram_.empty()) return 0xFF;
        if (info_.mbc == MbcKind::Mbc2) return static_cast<std::uint8_t>(0xF0 | (ram_[address & 0x1FF] & 0x0F));
        return ram_[ramOffset(address)];
    }
    return 0xFF;
}

std::size_t Cartridge::ramOffset(std::uint16_t address) const {
    std::size_t bank = 0;
    switch (info_.mbc) {
        case MbcKind::Mbc1: bank = bankMode_ == 1 ? (ramBankReg_ & 3) : 0; break;
        case MbcKind::Mbc3: bank = ramBankReg_ & 3; break;
        case MbcKind::Mbc5: bank = ramBankReg_ & 0x0F; break;
        default: break;
    }
    return (bank * 0x2000 + (address - 0xA000)) % ram_.size();
}

void Cartridge::write(std::uint16_t address, std::uint8_t value) {
    if (address >= 0xA000 && address < 0xC000) {
        if (!ramEnabled_) return;
        if (info_.mbc == MbcKind::Mbc3 && ramBankReg_ >= 0x08 && ramBankReg_ <= 0x0C) {
            rtc_[ramBankReg_ - 0x08] = value;
            if (ramBankReg_ == 0x08) rtcCycles_ = 0;
            return;
        }
        if (ram_.empty()) return;
        if (info_.mbc == MbcKind::Mbc2) {
            ram_[address & 0x1FF] = static_cast<std::uint8_t>(value & 0x0F);
            return;
        }
        ram_[ramOffset(address)] = value;
        return;
    }
    if (address >= 0x8000) return;

    switch (info_.mbc) {
        case MbcKind::None: return;
        case MbcKind::Mbc1:
            if (address < 0x2000)
                ramEnabled_ = (value & 0x0F) == 0x0A;
            else if (address < 0x4000)
                romBankReg_ = static_cast<std::uint16_t>((value & 0x1F) == 0 ? 1 : (value & 0x1F));
            else if (address < 0x6000)
                ramBankReg_ = value & 3;
            else
                bankMode_ = value & 1;
            return;
        case MbcKind::Mbc2:
            if (address < 0x4000) {
                if ((address & 0x100) == 0)
                    ramEnabled_ = (value & 0x0F) == 0x0A;
                else
                    romBankReg_ = static_cast<std::uint16_t>((value & 0x0F) == 0 ? 1 : (value & 0x0F));
            }
            return;
        case MbcKind::Mbc3:
            if (address < 0x2000)
                ramEnabled_ = (value & 0x0F) == 0x0A;
            else if (address < 0x4000)
                romBankReg_ = static_cast<std::uint16_t>((value & 0x7F) == 0 ? 1 : (value & 0x7F));
            else if (address < 0x6000)
                ramBankReg_ = value;
            else {
                if (latchPrev_ == 0 && value == 1) latchRtc();
                latchPrev_ = value;
            }
            return;
        case MbcKind::Mbc5:
            if (address < 0x2000)
                ramEnabled_ = value == 0x0A;
            else if (address < 0x3000)
                romBankReg_ = static_cast<std::uint16_t>((romBankReg_ & 0x100) | value);
            else if (address < 0x4000)
                romBankReg_ = static_cast<std::uint16_t>((romBankReg_ & 0xFF) | ((value & 1) << 8));
            else if (address < 0x6000)
                ramBankReg_ = static_cast<std::uint8_t>(value & (info_.rumble ? 0x07 : 0x0F));
            return;
    }
}

void Cartridge::latchRtc() {
    rtcLatched_ = rtc_;
}

void Cartridge::resetBanks() {
    ramEnabled_ = false;
    romBankReg_ = 1;
    ramBankReg_ = 0;
    bankMode_ = 0;
    latchPrev_ = 0xFF;
}

void Cartridge::tickRtc(std::uint32_t cycles) {
    if (!info_.rtc || (rtc_[4] & 0x40) != 0) return;
    rtcCycles_ += cycles;
    while (rtcCycles_ >= CyclesPerSecond) {
        rtcCycles_ -= CyclesPerSecond;
        rtc_[0] = static_cast<std::uint8_t>((rtc_[0] + 1) & 0x3F);
        if (rtc_[0] != 60) continue;
        rtc_[0] = 0;
        rtc_[1] = static_cast<std::uint8_t>((rtc_[1] + 1) & 0x3F);
        if (rtc_[1] != 60) continue;
        rtc_[1] = 0;
        rtc_[2] = static_cast<std::uint8_t>((rtc_[2] + 1) & 0x1F);
        if (rtc_[2] != 24) continue;
        rtc_[2] = 0;
        unsigned day = rtc_[3] | ((rtc_[4] & 1U) << 8);
        ++day;
        if (day > 0x1FF) {
            day = 0;
            rtc_[4] |= 0x80;
        }
        rtc_[3] = static_cast<std::uint8_t>(day & 0xFF);
        rtc_[4] = static_cast<std::uint8_t>((rtc_[4] & 0xFE) | ((day >> 8) & 1));
    }
}

void Cartridge::setRtcSeconds(std::uint64_t seconds) {
    rtc_[0] = static_cast<std::uint8_t>(seconds % 60);
    rtc_[1] = static_cast<std::uint8_t>((seconds / 60) % 60);
    rtc_[2] = static_cast<std::uint8_t>((seconds / 3600) % 24);
    const auto days = (seconds / 86400) % 512;
    rtc_[3] = static_cast<std::uint8_t>(days & 0xFF);
    rtc_[4] = static_cast<std::uint8_t>((rtc_[4] & 0xFE) | ((days >> 8) & 1));
}

bool Cartridge::loadRam(std::span<const std::uint8_t> data) {
    if (ram_.empty()) return false;
    if (data.size() != ram_.size() && data.size() != ram_.size() + 48) return false;
    std::copy_n(data.begin(), ram_.size(), ram_.begin());
    return true;
}

void Cartridge::save(StateWriter& w) const {
    w.putBytes(ram_);
    w.put(ramEnabled_);
    w.put(romBankReg_);
    w.put(ramBankReg_);
    w.put(bankMode_);
    w.put(latchPrev_);
    w.put(rtc_);
    w.put(rtcLatched_);
    w.put(rtcCycles_);
}

void Cartridge::load(StateReader& r) {
    r.getBytes(ram_, ram_.size());
    r.get(ramEnabled_);
    r.get(romBankReg_);
    r.get(ramBankReg_);
    r.get(bankMode_);
    r.get(latchPrev_);
    r.get(rtc_);
    r.get(rtcLatched_);
    r.get(rtcCycles_);
}

}  // namespace pb
