#include <gtest/gtest.h>

#include "helpers.h"

using pbtest::makeRom;
using pbtest::steps;

TEST(Cpu, PostBootRegisters) {
    pb::GameBoy gb(makeRom({0x00}));
    const auto& r = gb.cpu().regs();
    EXPECT_EQ(r.af(), 0x01B0);
    EXPECT_EQ(r.bc(), 0x0013);
    EXPECT_EQ(r.de(), 0x00D8);
    EXPECT_EQ(r.hl(), 0x014D);
    EXPECT_EQ(r.sp, 0xFFFE);
    EXPECT_EQ(r.pc, 0x0100);
}

TEST(Cpu, LoadsArithmeticAndFlags) {
    pb::GameBoy gb(makeRom({0x3E, 0x0F, 0xC6, 0x01, 0x06, 0xFF, 0x80, 0xD6, 0x10}));
    steps(gb, 2);
    EXPECT_EQ(gb.cpu().regs().a, 0x10);
    EXPECT_EQ(gb.cpu().regs().f, 0x20);
    steps(gb, 2);
    EXPECT_EQ(gb.cpu().regs().a, 0x0F);
    EXPECT_EQ(gb.cpu().regs().f, 0x10);
    steps(gb, 1);
    EXPECT_EQ(gb.cpu().regs().a, 0xFF);
    EXPECT_EQ(gb.cpu().regs().f, 0x50);
}

TEST(Cpu, DaaAdjustsBcdAddition) {
    pb::GameBoy gb(makeRom({0x3E, 0x45, 0xC6, 0x38, 0x27}));
    steps(gb, 3);
    EXPECT_EQ(gb.cpu().regs().a, 0x83);
}

TEST(Cpu, PopAfClearsLowNibbleAndPushPopRoundTrips) {
    pb::GameBoy gb(makeRom({0x01, 0xFF, 0x12, 0xC5, 0xF1, 0xC5, 0xD1}));
    steps(gb, 5);
    EXPECT_EQ(gb.cpu().regs().af(), 0x12F0);
    EXPECT_EQ(gb.cpu().regs().de(), 0x12FF);
    EXPECT_EQ(gb.cpu().regs().sp, 0xFFFE);
}

TEST(Cpu, CallAndReturnUseTheStackAndTakeSixAndFourCycles) {
    auto rom = makeRom({0xCD, 0x00, 0x02});
    rom[0x200] = 0xC9;
    pb::GameBoy g(rom);
    const auto c0 = g.cycles();
    g.stepInstruction();
    EXPECT_EQ(g.cycles() - c0, 24U);
    EXPECT_EQ(g.cpu().regs().pc, 0x0200);
    EXPECT_EQ(g.peek(0xFFFD), 0x01);
    EXPECT_EQ(g.peek(0xFFFC), 0x03);
    const auto c1 = g.cycles();
    g.stepInstruction();
    EXPECT_EQ(g.cycles() - c1, 16U);
    EXPECT_EQ(g.cpu().regs().pc, 0x0103);
}

TEST(Cpu, AddSpSignedSetsHalfAndCarryFromLowByte) {
    pb::GameBoy gb(makeRom({0x31, 0xFF, 0x00, 0xE8, 0x01}));
    steps(gb, 2);
    EXPECT_EQ(gb.cpu().regs().sp, 0x0100);
    EXPECT_EQ(gb.cpu().regs().f, 0x30);
}

TEST(Cpu, EiTakesEffectAfterTheNextInstruction) {
    pb::GameBoy gb(makeRom({0x3E, 0x01, 0xE0, 0xFF, 0xE0, 0x0F, 0xFB, 0x00, 0x00}));
    steps(gb, 4);
    EXPECT_FALSE(gb.cpu().ime());
    EXPECT_EQ(gb.cpu().regs().pc, 0x0107);
    steps(gb, 1);
    EXPECT_TRUE(gb.cpu().ime());
    steps(gb, 1);
    EXPECT_EQ(gb.cpu().regs().pc, 0x0040);
    EXPECT_FALSE(gb.cpu().ime());
}

TEST(Cpu, HaltBugRepeatsTheNextByte) {
    pb::GameBoy gb(makeRom({0x3E, 0x04, 0xE0, 0xFF, 0xE0, 0x0F, 0x76, 0x3C, 0x00}));
    steps(gb, 3);
    gb.stepInstruction();
    gb.stepInstruction();
    gb.stepInstruction();
    EXPECT_EQ(gb.cpu().regs().a, 0x06);
}

TEST(Cpu, HaltWaitsForAnInterrupt) {
    pb::GameBoy gb(makeRom({0x3E, 0x04, 0xE0, 0xFF, 0x3E, 0x05, 0xE0, 0x07, 0x76, 0x3C}));
    steps(gb, 5);
    EXPECT_TRUE(gb.cpu().halted());
    for (int i = 0; i < 20000 && gb.cpu().halted(); ++i) gb.stepInstruction();
    EXPECT_FALSE(gb.cpu().halted());
}

TEST(Cpu, IllegalOpcodeLocksTheCpu) {
    pb::GameBoy gb(makeRom({0xD3}));
    gb.stepInstruction();
    EXPECT_TRUE(gb.cpu().locked());
    const auto pc = gb.cpu().regs().pc;
    steps(gb, 10);
    EXPECT_EQ(gb.cpu().regs().pc, pc);
}

TEST(Cpu, CbBitResSetOnHl) {
    pb::GameBoy gb(makeRom({0x21, 0x00, 0xC0, 0x36, 0x80, 0xCB, 0x7E, 0xCB, 0xBE, 0xCB, 0xC6, 0x7E}));
    steps(gb, 3);
    EXPECT_EQ(gb.cpu().regs().f & 0x80, 0);
    steps(gb, 3);
    EXPECT_EQ(gb.cpu().regs().a, 0x01);
}
