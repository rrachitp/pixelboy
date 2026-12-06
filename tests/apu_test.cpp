#include <gtest/gtest.h>

#include "core/apu.h"

TEST(Apu, RegistersReadBackWithHardwareMasks) {
    pb::Apu apu;
    apu.write(0xFF26, 0x80);
    apu.write(0xFF11, 0x00);
    EXPECT_EQ(apu.read(0xFF11), 0x3F);
    EXPECT_EQ(apu.read(0xFF13), 0xFF);
    EXPECT_EQ(apu.read(0xFF15), 0xFF);
    EXPECT_EQ(apu.read(0xFF26) & 0x70, 0x70);
}

TEST(Apu, PowerOffClearsRegistersAndIgnoresWrites) {
    pb::Apu apu;
    apu.write(0xFF26, 0x80);
    apu.write(0xFF12, 0xF0);
    apu.write(0xFF26, 0x00);
    EXPECT_EQ(apu.read(0xFF12), 0x00);
    apu.write(0xFF12, 0xF0);
    EXPECT_EQ(apu.read(0xFF12), 0x00);
    EXPECT_EQ(apu.read(0xFF26), 0x70);
}

TEST(Apu, TriggerEnablesChannelAndLengthCounterStopsIt) {
    pb::Apu apu;
    apu.write(0xFF26, 0x80);
    apu.write(0xFF12, 0xF0);
    apu.write(0xFF11, 0x3E);
    apu.write(0xFF14, 0xC0);
    EXPECT_TRUE(apu.channelOn(0));
    for (int i = 0; i < 8; ++i) apu.frameSequencerStep();
    EXPECT_FALSE(apu.channelOn(0));
}

TEST(Apu, ProducesSamplesAtTheRequestedRate) {
    pb::Apu apu(48000);
    for (int i = 0; i < 4194304 / 4 / 10; ++i) apu.tickM();
    const auto samples = apu.takeSamples();
    EXPECT_NEAR(static_cast<double>(samples.size()) / 2.0, 4800.0, 2.0);
}

TEST(Apu, MutedChannelIsSilent) {
    pb::Apu apu(48000);
    apu.write(0xFF26, 0x80);
    apu.write(0xFF24, 0x77);
    apu.write(0xFF25, 0x11);
    apu.write(0xFF12, 0xF0);
    apu.write(0xFF11, 0x80);
    apu.write(0xFF13, 0x00);
    apu.write(0xFF14, 0x87);
    apu.setMuted(0, true);
    for (int i = 0; i < 20000; ++i) apu.tickM();
    auto samples = apu.takeSamples();
    int peak = 0;
    for (std::size_t i = samples.size() / 2; i < samples.size(); ++i) peak = std::max(peak, std::abs(static_cast<int>(samples[i])));
    EXPECT_LT(peak, 200);
}
