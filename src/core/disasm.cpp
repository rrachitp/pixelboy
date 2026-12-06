#include "disasm.h"

#include <array>
#include <cstdio>

namespace pb {

namespace {
constexpr std::array<const char*, 8> R = {"B", "C", "D", "E", "H", "L", "(HL)", "A"};
constexpr std::array<const char*, 4> RP = {"BC", "DE", "HL", "SP"};
constexpr std::array<const char*, 4> RP2 = {"BC", "DE", "HL", "AF"};
constexpr std::array<const char*, 4> CC = {"NZ", "Z", "NC", "C"};
constexpr std::array<const char*, 8> ALU = {"ADD A,", "ADC A,", "SUB ", "SBC A,", "AND ", "XOR ", "OR ", "CP "};
constexpr std::array<const char*, 8> ROT = {"RLC", "RRC", "RL", "RR", "SLA", "SRA", "SWAP", "SRL"};

std::string hex8(std::uint8_t v) {
    char buf[8];
    std::snprintf(buf, sizeof buf, "$%02X", v);
    return buf;
}

std::string hex16(std::uint16_t v) {
    char buf[8];
    std::snprintf(buf, sizeof buf, "$%04X", v);
    return buf;
}

bool isIllegal(std::uint8_t op) {
    switch (op) {
        case 0xD3:
        case 0xDB:
        case 0xDD:
        case 0xE3:
        case 0xE4:
        case 0xEB:
        case 0xEC:
        case 0xED:
        case 0xF4:
        case 0xFC:
        case 0xFD: return true;
        default: return false;
    }
}
}  // namespace

int instructionLength(std::uint8_t op) {
    if (isIllegal(op)) return 1;
    if (op == 0xCB || op == 0x10 || op == 0x18 || op == 0xE0 || op == 0xF0 || op == 0xE8 || op == 0xF8) return 2;
    if ((op & 0xE7) == 0x20) return 2;
    if ((op & 0xC7) == 0x06 || (op & 0xC7) == 0xC6) return 2;
    if ((op & 0xCF) == 0x01) return 3;
    if (op == 0x08 || op == 0xC3 || op == 0xCD || op == 0xEA || op == 0xFA) return 3;
    if ((op & 0xE7) == 0xC2 || (op & 0xE7) == 0xC4) return 3;
    return 1;
}

Disassembly disassemble(const std::function<std::uint8_t(std::uint16_t)>& read, std::uint16_t address) {
    const auto op = read(address);
    const auto n = read(static_cast<std::uint16_t>(address + 1));
    const auto nn = static_cast<std::uint16_t>(n | (read(static_cast<std::uint16_t>(address + 2)) << 8));
    const int y = (op >> 3) & 7;
    const int p = y >> 1;
    Disassembly d;
    d.length = instructionLength(op);
    const auto rel = static_cast<std::uint16_t>(address + 2 + static_cast<std::int8_t>(n));
    std::string& t = d.text;

    if (op >= 0x40 && op < 0x80) {
        t = op == 0x76 ? "HALT" : std::string("LD ") + R[static_cast<std::size_t>(y)] + "," + R[op & 7U];
        return d;
    }
    if (op >= 0x80 && op < 0xC0) {
        t = std::string(ALU[static_cast<std::size_t>(y)]) + R[op & 7U];
        return d;
    }
    if (op == 0xCB) {
        const int b = (n >> 3) & 7;
        const auto* reg = R[n & 7U];
        switch (n >> 6) {
            case 0: t = std::string(ROT[static_cast<std::size_t>(b)]) + " " + reg; break;
            case 1: t = "BIT " + std::to_string(b) + "," + reg; break;
            case 2: t = "RES " + std::to_string(b) + "," + reg; break;
            default: t = "SET " + std::to_string(b) + "," + reg; break;
        }
        return d;
    }
    if (isIllegal(op)) {
        t = "DB " + hex8(op);
        return d;
    }
    switch (op) {
        case 0x00: t = "NOP"; break;
        case 0x01:
        case 0x11:
        case 0x21:
        case 0x31: t = std::string("LD ") + RP[static_cast<std::size_t>(p)] + "," + hex16(nn); break;
        case 0x02: t = "LD (BC),A"; break;
        case 0x12: t = "LD (DE),A"; break;
        case 0x22: t = "LD (HL+),A"; break;
        case 0x32: t = "LD (HL-),A"; break;
        case 0x0A: t = "LD A,(BC)"; break;
        case 0x1A: t = "LD A,(DE)"; break;
        case 0x2A: t = "LD A,(HL+)"; break;
        case 0x3A: t = "LD A,(HL-)"; break;
        case 0x03:
        case 0x13:
        case 0x23:
        case 0x33: t = std::string("INC ") + RP[static_cast<std::size_t>(p)]; break;
        case 0x0B:
        case 0x1B:
        case 0x2B:
        case 0x3B: t = std::string("DEC ") + RP[static_cast<std::size_t>(p)]; break;
        case 0x09:
        case 0x19:
        case 0x29:
        case 0x39: t = std::string("ADD HL,") + RP[static_cast<std::size_t>(p)]; break;
        case 0x07: t = "RLCA"; break;
        case 0x0F: t = "RRCA"; break;
        case 0x17: t = "RLA"; break;
        case 0x1F: t = "RRA"; break;
        case 0x27: t = "DAA"; break;
        case 0x2F: t = "CPL"; break;
        case 0x37: t = "SCF"; break;
        case 0x3F: t = "CCF"; break;
        case 0x08: t = "LD (" + hex16(nn) + "),SP"; break;
        case 0x10: t = "STOP"; break;
        case 0x18:
            t = "JR " + hex16(rel);
            d.isJump = true;
            d.target = rel;
            break;
        case 0x20:
        case 0x28:
        case 0x30:
        case 0x38:
            t = std::string("JR ") + CC[static_cast<std::size_t>(y - 4)] + "," + hex16(rel);
            d.isJump = true;
            d.target = rel;
            break;
        case 0xC0:
        case 0xC8:
        case 0xD0:
        case 0xD8: t = std::string("RET ") + CC[static_cast<std::size_t>(y)]; break;
        case 0xC9: t = "RET"; break;
        case 0xD9: t = "RETI"; break;
        case 0xC1:
        case 0xD1:
        case 0xE1:
        case 0xF1: t = std::string("POP ") + RP2[static_cast<std::size_t>(p)]; break;
        case 0xC5:
        case 0xD5:
        case 0xE5:
        case 0xF5: t = std::string("PUSH ") + RP2[static_cast<std::size_t>(p)]; break;
        case 0xC2:
        case 0xCA:
        case 0xD2:
        case 0xDA:
            t = std::string("JP ") + CC[static_cast<std::size_t>(y)] + "," + hex16(nn);
            d.isJump = true;
            d.target = nn;
            break;
        case 0xC3:
            t = "JP " + hex16(nn);
            d.isJump = true;
            d.target = nn;
            break;
        case 0xE9: t = "JP HL"; break;
        case 0xC4:
        case 0xCC:
        case 0xD4:
        case 0xDC:
            t = std::string("CALL ") + CC[static_cast<std::size_t>(y)] + "," + hex16(nn);
            d.isCall = true;
            d.target = nn;
            break;
        case 0xCD:
            t = "CALL " + hex16(nn);
            d.isCall = true;
            d.target = nn;
            break;
        case 0xC6:
        case 0xCE:
        case 0xD6:
        case 0xDE:
        case 0xE6:
        case 0xEE:
        case 0xF6:
        case 0xFE: t = std::string(ALU[static_cast<std::size_t>(y)]) + hex8(n); break;
        case 0xE0: t = "LDH (" + hex16(static_cast<std::uint16_t>(0xFF00 | n)) + "),A"; break;
        case 0xF0: t = "LDH A,(" + hex16(static_cast<std::uint16_t>(0xFF00 | n)) + ")"; break;
        case 0xE2: t = "LD ($FF00+C),A"; break;
        case 0xF2: t = "LD A,($FF00+C)"; break;
        case 0xEA: t = "LD (" + hex16(nn) + "),A"; break;
        case 0xFA: t = "LD A,(" + hex16(nn) + ")"; break;
        case 0xE8: t = "ADD SP," + std::to_string(static_cast<std::int8_t>(n)); break;
        case 0xF8:
            t = "LD HL,SP" + std::string(static_cast<std::int8_t>(n) >= 0 ? "+" : "") + std::to_string(static_cast<std::int8_t>(n));
            break;
        case 0xF9: t = "LD SP,HL"; break;
        case 0xF3: t = "DI"; break;
        case 0xFB: t = "EI"; break;
        default:
            if ((op & 0xC7) == 0x04)
                t = std::string("INC ") + R[static_cast<std::size_t>(y)];
            else if ((op & 0xC7) == 0x05)
                t = std::string("DEC ") + R[static_cast<std::size_t>(y)];
            else if ((op & 0xC7) == 0x06)
                t = std::string("LD ") + R[static_cast<std::size_t>(y)] + "," + hex8(n);
            else if ((op & 0xC7) == 0xC7) {
                t = "RST " + hex8(static_cast<std::uint8_t>(y * 8));
                d.isCall = true;
                d.target = static_cast<std::uint16_t>(y * 8);
            } else
                t = "DB " + hex8(op);
            break;
    }
    return d;
}

}  // namespace pb
