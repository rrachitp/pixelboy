#include <gtest/gtest.h>

#include <array>

#include "core/disasm.h"

namespace {
std::string dis(std::array<std::uint8_t, 3> bytes) {
    return pb::disassemble([&](std::uint16_t a) { return bytes[a % 3]; }, 0).text;
}
}  // namespace

TEST(Disasm, FormatsCommonInstructions) {
    EXPECT_EQ(dis({0x00, 0, 0}), "NOP");
    EXPECT_EQ(dis({0x3E, 0x12, 0}), "LD A,$12");
    EXPECT_EQ(dis({0x21, 0x34, 0x12}), "LD HL,$1234");
    EXPECT_EQ(dis({0xCD, 0x00, 0x40}), "CALL $4000");
    EXPECT_EQ(dis({0x18, 0xFE, 0}), "JR $0000");
    EXPECT_EQ(dis({0xCB, 0x7C, 0}), "BIT 7,H");
    EXPECT_EQ(dis({0xF1, 0, 0}), "POP AF");
    EXPECT_EQ(dis({0xE0, 0x40, 0}), "LDH ($FF40),A");
    EXPECT_EQ(dis({0x76, 0, 0}), "HALT");
    EXPECT_EQ(dis({0xD3, 0, 0}), "DB $D3");
}

TEST(Disasm, LengthsMatchOperandCounts) {
    int total = 0;
    for (int op = 0; op < 256; ++op) total += pb::instructionLength(static_cast<std::uint8_t>(op));
    EXPECT_EQ(total, 256 + 27 + 2 * 17);
    EXPECT_EQ(pb::instructionLength(0xC3), 3);
    EXPECT_EQ(pb::instructionLength(0xF8), 2);
    EXPECT_EQ(pb::instructionLength(0x08), 3);
}
