#include <gtest/gtest.h>

#include "core/io.h"

TEST(Timer, IncrementsAtTheSelectedRate) {
    pb::Timer t;
    std::uint8_t ifr = 0;
    t.setCounter(0);
    t.writeTac(0x05);
    for (int i = 0; i < 4; ++i) t.tickM(ifr);
    EXPECT_EQ(t.readTima(), 1);
}

TEST(Timer, OverflowReloadsOneCycleLaterAndRaisesInterrupt) {
    pb::Timer t;
    std::uint8_t ifr = 0;
    t.setCounter(0);
    t.writeTma(0x80);
    t.writeTima(0xFF);
    t.writeTac(0x05);
    for (int i = 0; i < 4; ++i) t.tickM(ifr);
    EXPECT_EQ(t.readTima(), 0x00);
    EXPECT_EQ(ifr & 0x04, 0);
    t.tickM(ifr);
    EXPECT_EQ(t.readTima(), 0x80);
    EXPECT_EQ(ifr & 0x04, 0x04);
}

TEST(Timer, WritingTimaDuringOverflowCancelsReload) {
    pb::Timer t;
    std::uint8_t ifr = 0;
    t.setCounter(0);
    t.writeTma(0x80);
    t.writeTima(0xFF);
    t.writeTac(0x05);
    for (int i = 0; i < 4; ++i) t.tickM(ifr);
    t.writeTima(0x10);
    t.tickM(ifr);
    EXPECT_EQ(t.readTima(), 0x10);
    EXPECT_EQ(ifr & 0x04, 0);
}

TEST(Timer, DivResetCanTriggerAnIncrement) {
    pb::Timer t;
    t.setCounter(0x0008);
    t.writeTac(0x05);
    t.writeDiv();
    EXPECT_EQ(t.readTima(), 1);
    EXPECT_EQ(t.readDiv(), 0);
}

TEST(Joypad, PressRaisesInterruptOnlyWhenSelected) {
    pb::Joypad j;
    std::uint8_t ifr = 0;
    j.write(0x20);
    j.setPressed(pb::Button::A, true, ifr);
    EXPECT_EQ(ifr & 0x10, 0);
    j.write(0x10);
    EXPECT_EQ(j.read() & 0x0F, 0x0E);
    j.setPressed(pb::Button::B, true, ifr);
    EXPECT_EQ(ifr & 0x10, 0x10);
}

TEST(Serial, CapturesOutgoingBytesAndCompletesTransfer) {
    pb::Serial s;
    std::uint8_t ifr = 0;
    s.writeData('H');
    s.writeControl(0x81);
    for (int i = 0; i < 1024; ++i) s.tickM(ifr);
    EXPECT_EQ(s.output(), "H");
    EXPECT_EQ(ifr & 0x08, 0x08);
    EXPECT_EQ(s.readControl() & 0x80, 0);
}
