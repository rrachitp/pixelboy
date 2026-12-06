#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

#include "state.h"

namespace pb {

enum class MbcKind : std::uint8_t { None, Mbc1, Mbc2, Mbc3, Mbc5 };

struct CartridgeInfo {
    std::string title;
    std::uint8_t type = 0;
    MbcKind mbc = MbcKind::None;
    std::size_t romBanks = 2;
    std::size_t ramBytes = 0;
    bool battery = false;
    bool rtc = false;
    bool rumble = false;
    bool cgbOnly = false;
    bool cgbSupported = false;
    bool headerChecksumOk = false;
    std::uint8_t headerChecksum = 0;
    [[nodiscard]] std::string typeName() const;
};

class LoadError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

class Cartridge {
public:
    static constexpr std::size_t MaxRomSize = 8U * 1024U * 1024U;

    static std::unique_ptr<Cartridge> load(std::vector<std::uint8_t> rom);
    static CartridgeInfo parseHeader(std::span<const std::uint8_t> rom);

    [[nodiscard]] const CartridgeInfo& info() const { return info_; }
    [[nodiscard]] std::uint8_t read(std::uint16_t address) const;
    void write(std::uint16_t address, std::uint8_t value);

    [[nodiscard]] std::span<const std::uint8_t> ram() const { return ram_; }
    [[nodiscard]] bool loadRam(std::span<const std::uint8_t> data);
    [[nodiscard]] std::size_t romBank() const;

    void resetBanks();
    void tickRtc(std::uint32_t cycles);
    void setRtcSeconds(std::uint64_t unixSeconds);

    void save(StateWriter& w) const;
    void load(StateReader& r);

private:
    Cartridge(std::vector<std::uint8_t> rom, CartridgeInfo info);
    [[nodiscard]] std::size_t ramOffset(std::uint16_t address) const;
    void latchRtc();

    std::vector<std::uint8_t> rom_;
    std::vector<std::uint8_t> ram_;
    CartridgeInfo info_;
    bool ramEnabled_ = false;
    std::uint16_t romBankReg_ = 1;
    std::uint8_t ramBankReg_ = 0;
    std::uint8_t bankMode_ = 0;
    std::uint8_t latchPrev_ = 0xFF;
    std::array<std::uint8_t, 5> rtc_{};
    std::array<std::uint8_t, 5> rtcLatched_{};
    std::uint32_t rtcCycles_ = 0;
};

}  // namespace pb
