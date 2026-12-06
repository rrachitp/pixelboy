#include <gtest/gtest.h>

#include "helpers.h"

using pbtest::makeRom;

TEST(Cartridge, ParsesHeader) {
    const auto rom = makeRom({0x00}, 0x03, 0x02, 0x03, "POKEDEMO");
    const auto info = pb::Cartridge::parseHeader(rom);
    EXPECT_EQ(info.title, "POKEDEMO");
    EXPECT_EQ(info.mbc, pb::MbcKind::Mbc1);
    EXPECT_TRUE(info.battery);
    EXPECT_EQ(info.romBanks, 8U);
    EXPECT_EQ(info.ramBytes, 32U * 1024U);
    EXPECT_TRUE(info.headerChecksumOk);
    EXPECT_EQ(info.typeName(), "MBC1+RAM+BATTERY");
}

TEST(Cartridge, RejectsBadFiles) {
    EXPECT_THROW((void)pb::Cartridge::parseHeader(std::vector<std::uint8_t>(0x100)), pb::LoadError);
    auto camera = makeRom({0x00}, 0xFC);
    EXPECT_THROW((void)pb::Cartridge::parseHeader(camera), pb::LoadError);
    std::vector<std::uint8_t> huge(pb::Cartridge::MaxRomSize + 1);
    EXPECT_THROW((void)pb::Cartridge::parseHeader(huge), pb::LoadError);
}

TEST(Cartridge, Mbc1BanksRomAndTreatsZeroAsOne) {
    auto rom = makeRom({0x00}, 0x01, 0x04);
    for (std::size_t bank = 0; bank < 32; ++bank) rom[bank * 0x4000 + 0x10] = static_cast<std::uint8_t>(bank);
    auto cart = pb::Cartridge::load(rom);
    EXPECT_EQ(cart->read(0x4010), 1);
    cart->write(0x2000, 0x05);
    EXPECT_EQ(cart->read(0x4010), 5);
    cart->write(0x2000, 0x00);
    EXPECT_EQ(cart->read(0x4010), 1);
    cart->write(0x2000, 0x3F);
    EXPECT_EQ(cart->read(0x4010), 31);
}

TEST(Cartridge, Mbc1RamNeedsEnableAndBanksInMode1) {
    auto cart = pb::Cartridge::load(makeRom({0x00}, 0x03, 0x00, 0x03));
    cart->write(0xA000, 0x42);
    EXPECT_EQ(cart->read(0xA000), 0xFF);
    cart->write(0x0000, 0x0A);
    cart->write(0xA000, 0x42);
    cart->write(0x6000, 0x01);
    cart->write(0x4000, 0x02);
    cart->write(0xA000, 0x99);
    EXPECT_EQ(cart->read(0xA000), 0x99);
    cart->write(0x4000, 0x00);
    EXPECT_EQ(cart->read(0xA000), 0x42);
}

TEST(Cartridge, Mbc5UsesNineBankBitsAndAllowsBankZero) {
    auto rom = makeRom({0x00}, 0x19, 0x08);
    rom[0x100 * 0x4000 + 1] = 0xAB;
    rom[0x10] = 0xCD;
    auto cart = pb::Cartridge::load(rom);
    cart->write(0x2000, 0x00);
    cart->write(0x3000, 0x01);
    EXPECT_EQ(cart->read(0x4001), 0xAB);
    cart->write(0x3000, 0x00);
    EXPECT_EQ(cart->read(0x4010), 0xCD);
}

TEST(Cartridge, Mbc2RamIsFourBitsWide) {
    auto cart = pb::Cartridge::load(makeRom({0x00}, 0x06));
    cart->write(0x0000, 0x0A);
    cart->write(0xA000, 0xAB);
    EXPECT_EQ(cart->read(0xA000), 0xFB);
    EXPECT_EQ(cart->read(0xA200), 0xFB);
}

TEST(Cartridge, Mbc3RtcTicksAndLatches) {
    auto cart = pb::Cartridge::load(makeRom({0x00}, 0x10, 0x00, 0x02));
    cart->write(0x0000, 0x0A);
    cart->setRtcSeconds(59);
    for (int i = 0; i < 4; ++i) cart->tickRtc(1048576);
    cart->write(0x6000, 0x00);
    cart->write(0x6000, 0x01);
    cart->write(0x4000, 0x08);
    EXPECT_EQ(cart->read(0xA000), 0);
    cart->write(0x4000, 0x09);
    EXPECT_EQ(cart->read(0xA000), 1);
}

TEST(Cartridge, BatteryRamLoadChecksSize) {
    auto cart = pb::Cartridge::load(makeRom({0x00}, 0x03, 0x00, 0x02));
    EXPECT_FALSE(cart->loadRam(std::vector<std::uint8_t>(100)));
    std::vector<std::uint8_t> ram(8192, 0x5A);
    EXPECT_TRUE(cart->loadRam(ram));
    EXPECT_EQ(cart->ram()[123], 0x5A);
}
