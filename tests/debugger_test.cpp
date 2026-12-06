#include <gtest/gtest.h>

#include "helpers.h"

using pbtest::makeRom;

TEST(Debugger, BreakpointStopsBeforeTheInstruction) {
    pb::GameBoy gb(makeRom({0x00, 0x00, 0x3C, 0x18, 0xFB}));
    gb.toggleBreakpoint(0x0102);
    const auto result = gb.runFrame();
    EXPECT_EQ(result.reason, pb::StopReason::Breakpoint);
    EXPECT_EQ(gb.cpu().regs().pc, 0x0102);
    EXPECT_EQ(gb.cpu().regs().a, 0x01);
    const auto again = gb.runFrame();
    EXPECT_EQ(again.reason, pb::StopReason::Breakpoint);
    EXPECT_EQ(gb.cpu().regs().a, 0x02);
}

TEST(Debugger, StepOverRunsTheWholeCall) {
    auto rom = makeRom({0xCD, 0x00, 0x02, 0x00});
    rom[0x200] = 0x3C;
    rom[0x201] = 0x3C;
    rom[0x202] = 0xC9;
    pb::GameBoy gb(rom);
    gb.stepOver();
    EXPECT_EQ(gb.cpu().regs().pc, 0x0103);
    EXPECT_EQ(gb.cpu().regs().a, 0x03);
}

TEST(Debugger, RunUntilReturnStopsAfterRet) {
    auto rom = makeRom({0xCD, 0x00, 0x02, 0x00});
    rom[0x200] = 0x3C;
    rom[0x201] = 0xC9;
    pb::GameBoy gb(rom);
    gb.stepInstruction();
    gb.runUntilReturn();
    EXPECT_EQ(gb.cpu().regs().pc, 0x0103);
}

TEST(Debugger, WatchpointReportsTheAccess) {
    pb::GameBoy gb(makeRom({0x3E, 0x77, 0xEA, 0x34, 0xC1, 0x18, 0xFE}));
    gb.setWatchpoint(0xC134, true);
    const auto result = gb.runFrame();
    EXPECT_EQ(result.reason, pb::StopReason::Watchpoint);
    EXPECT_EQ(result.watch.address, 0xC134);
    EXPECT_TRUE(result.watch.write);
    EXPECT_EQ(result.watch.value, 0x77);
    EXPECT_EQ(gb.watchpoints().size(), 1U);
    gb.setWatchpoint(0xC134, false);
    EXPECT_TRUE(gb.watchpoints().empty());
}
