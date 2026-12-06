#pragma once

#include <cstdint>
#include <functional>
#include <string>

namespace pb {

struct Disassembly {
    std::string text;
    int length = 1;
    bool isCall = false;
    bool isJump = false;
    std::uint16_t target = 0;
};

int instructionLength(std::uint8_t opcode);
Disassembly disassemble(const std::function<std::uint8_t(std::uint16_t)>& read, std::uint16_t address);

}  // namespace pb
