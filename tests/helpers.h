#pragma once

#include <cstdint>
#include <initializer_list>
#include <vector>

#include "core/gameboy.h"

namespace pbtest {

inline std::vector<std::uint8_t> makeRom(std::initializer_list<std::uint8_t> code, std::uint8_t type = 0x00, std::uint8_t romCode = 0x00,
                                         std::uint8_t ramCode = 0x00, const char* title = "TEST") {
    std::vector<std::uint8_t> rom((std::size_t{32} * 1024) << romCode, 0x00);
    std::size_t i = 0x100;
    for (auto b : code) rom[i++] = b;
    for (std::size_t t = 0; title[t] != 0 && t < 15; ++t) rom[0x134 + t] = static_cast<std::uint8_t>(title[t]);
    rom[0x147] = type;
    rom[0x148] = romCode;
    rom[0x149] = ramCode;
    std::uint8_t sum = 0;
    for (std::size_t a = 0x134; a <= 0x14C; ++a) sum = static_cast<std::uint8_t>(sum - rom[a] - 1);
    rom[0x14D] = sum;
    return rom;
}

inline void steps(pb::GameBoy& gb, int count) {
    for (int i = 0; i < count; ++i) gb.stepInstruction();
}

}  // namespace pbtest
