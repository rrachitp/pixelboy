#include <gtest/gtest.h>

#include "core/png.h"
#include "core/testrom.h"
#include "helpers.h"

using pbtest::makeRom;

TEST(State, SaveAndLoadRestoresExactly) {
    pb::GameBoy gb(makeRom({0x3C, 0x18, 0xFD}, 0x03, 0x00, 0x02));
    for (int i = 0; i < 5; ++i) gb.runFrame();
    const auto state = gb.saveState();
    const auto a = gb.cpu().regs().a;
    const auto cycles = gb.cycles();
    for (int i = 0; i < 3; ++i) gb.runFrame();
    EXPECT_NE(gb.cycles(), cycles);
    gb.loadState(state);
    EXPECT_EQ(gb.cpu().regs().a, a);
    EXPECT_EQ(gb.cycles(), cycles);
    EXPECT_EQ(gb.saveState(), state);
}

TEST(State, RejectsCorruptTruncatedAndForeignStatesWithoutChangingTheGame) {
    pb::GameBoy gb(makeRom({0x3C, 0x18, 0xFD}));
    gb.runFrame();
    const auto good = gb.saveState();
    gb.runFrame();
    const auto before = gb.saveState();

    auto truncated = good;
    truncated.resize(truncated.size() / 2);
    EXPECT_THROW(gb.loadState(truncated), pb::StateError);
    auto badMagic = good;
    badMagic[0] = 'X';
    EXPECT_THROW(gb.loadState(badMagic), pb::StateError);
    pb::GameBoy other(makeRom({0x00, 0x00}, 0x00, 0x00, 0x00, "OTHER"));
    EXPECT_THROW(gb.loadState(other.saveState()), pb::StateError);
    EXPECT_EQ(gb.saveState(), before);
}

TEST(State, RewindStepsBackInTime) {
    pb::GameBoy gb(makeRom({0x3C, 0x18, 0xFD}));
    gb.enableRewind(60);
    for (int i = 0; i < 20; ++i) gb.runFrame();
    const auto frames = gb.frameCount();
    EXPECT_GT(gb.rewindDepth(), 5U);
    EXPECT_TRUE(gb.rewindFrame());
    EXPECT_LT(gb.frameCount(), frames);
}

TEST(Png, EncodesAValidImage) {
    pb::Ppu::Frame frame{};
    frame[0] = 3;
    const auto png = pb::encodePng(frame);
    ASSERT_GT(png.size(), 100U);
    EXPECT_EQ(png[1], 'P');
    EXPECT_EQ(png[2], 'N');
    EXPECT_EQ(png[3], 'G');
    const std::string tail(png.end() - 8, png.end() - 4);
    EXPECT_EQ(tail, "IEND");
}

TEST(TestRom, DetectsMooneyePassAndFail) {
    auto pass = makeRom({0x06, 3, 0x0E, 5, 0x16, 8, 0x1E, 13, 0x26, 21, 0x2E, 34, 0x40, 0x18, 0xFE});
    EXPECT_EQ(pb::runTestRom(pass, 2).verdict, pb::TestVerdict::Passed);
    auto fail = makeRom({0x06, 0x42, 0x48, 0x50, 0x58, 0x60, 0x68, 0x40, 0x18, 0xFE});
    EXPECT_EQ(pb::runTestRom(fail, 2).verdict, pb::TestVerdict::Failed);
    auto hang = makeRom({0x18, 0xFE});
    EXPECT_EQ(pb::runTestRom(hang, 1).verdict, pb::TestVerdict::Timeout);
}

TEST(TestRom, DetectsBlarggSerialOutput) {
    auto rom = makeRom({0x21, 0x00, 0x02, 0x2A, 0xB7, 0x28, 0x0D, 0xE0, 0x01, 0x3E, 0x81,
                        0xE0, 0x02, 0xF0, 0x02, 0x87, 0x38, 0xFB, 0x18, 0xEF, 0x18, 0xFE});
    const char* text = "Passed\n";
    for (std::size_t i = 0; text[i] != 0; ++i) rom[0x200 + i] = static_cast<std::uint8_t>(text[i]);
    const auto outcome = pb::runTestRom(rom, 5);
    EXPECT_EQ(outcome.verdict, pb::TestVerdict::Passed) << outcome.detail;
}
