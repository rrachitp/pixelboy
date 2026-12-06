#include <gtest/gtest.h>

#include "helpers.h"

using pbtest::makeRom;

TEST(Ppu, FrameTakes70224CyclesAndRaisesVBlank) {
    pb::GameBoy gb(makeRom({0x18, 0xFE}));
    gb.runFrame();
    const auto start = gb.cycles();
    gb.runFrame();
    const auto elapsed = gb.cycles() - start;
    EXPECT_GE(elapsed, 70224U - 12U);
    EXPECT_LE(elapsed, 70224U + 12U);
    EXPECT_NE(gb.peek(0xFF0F) & 0x01, 0);
}

TEST(Ppu, ModesFollowTheScanlineSequence) {
    pb::GameBoy gb(makeRom({0x18, 0xFE}));
    gb.runFrame();
    std::vector<int> seen;
    for (int i = 0; i < 3000; ++i) {
        gb.bus().tick();
        const int mode = gb.peek(0xFF41) & 3;
        if (seen.empty() || seen.back() != mode) seen.push_back(mode);
    }
    ASSERT_GE(seen.size(), 3U);
    for (std::size_t i = 1; i < seen.size(); ++i) {
        const int a = seen[i - 1], b = seen[i];
        EXPECT_TRUE((a == 2 && b == 3) || (a == 3 && b == 0) || (a == 0 && b == 2) || (a == 0 && b == 1) || (a == 1 && b == 2))
            << a << "->" << b;
    }
}

TEST(Ppu, RendersBackgroundTileThroughThePalette) {
    pb::GameBoy gb(makeRom({0x18, 0xFE}));
    auto& bus = gb.bus();
    bus.poke(0xFF40, 0x00);
    for (std::uint16_t i = 0; i < 16; i += 2) {
        bus.poke(static_cast<std::uint16_t>(0x8010 + i), 0xFF);
        bus.poke(static_cast<std::uint16_t>(0x8011 + i), 0xFF);
    }
    bus.poke(0x9800, 0x01);
    bus.poke(0xFF47, 0b11100100);
    bus.poke(0xFF40, 0x91);
    gb.runFrame();
    gb.runFrame();
    EXPECT_EQ(gb.frame()[0], 3);
    EXPECT_EQ(gb.frame()[8], 0);
    EXPECT_EQ(gb.frame()[7 * 160 + 7], 3);
}

TEST(Ppu, VramIsBlockedDuringMode3) {
    pb::GameBoy gb(makeRom({0x18, 0xFE}));
    gb.runFrame();
    while ((gb.peek(0xFF41) & 3) != 3) gb.bus().tick();
    gb.bus().write(0x8000, 0x55);
    EXPECT_EQ(gb.bus().read(0x8000), 0xFF);
    EXPECT_EQ(gb.peek(0x8000), 0x00);
}
