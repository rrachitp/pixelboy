#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "state.h"

namespace pb {

class Apu {
public:
    static constexpr int ScopeLength = 512;

    explicit Apu(int sampleRate = 48000) : sampleRate_(sampleRate) {}

    void setSampleRate(int rate) { sampleRate_ = rate > 8000 ? rate : 8000; }
    [[nodiscard]] int sampleRate() const { return sampleRate_; }
    void tickM();
    void frameSequencerStep();

    [[nodiscard]] std::uint8_t read(std::uint16_t address) const;
    void write(std::uint16_t address, std::uint8_t value);

    std::vector<std::int16_t> takeSamples();
    [[nodiscard]] std::size_t pendingSamples() const { return out_.size() / 2; }
    void setMuted(int channel, bool muted) {
        if (channel >= 0 && channel < 4) muted_[static_cast<std::size_t>(channel)] = muted;
    }
    [[nodiscard]] bool muted(int channel) const { return channel >= 0 && channel < 4 && muted_[static_cast<std::size_t>(channel)]; }
    void setVolume(float volume) { volume_ = volume < 0 ? 0 : (volume > 1 ? 1 : volume); }
    [[nodiscard]] bool channelOn(int channel) const;
    [[nodiscard]] std::array<float, ScopeLength> scope(int channel) const;

    void save(StateWriter& w) const;
    void load(StateReader& r);

private:
    struct Envelope {
        std::uint8_t volume = 0;
        std::uint8_t period = 0;
        std::uint8_t timer = 0;
        bool increase = false;
        bool running = false;
        void trigger(std::uint8_t reg);
        void step();
    };

    struct Square {
        bool enabled = false;
        bool dac = false;
        bool lengthEnabled = false;
        std::uint16_t length = 0;
        std::uint8_t duty = 0;
        std::uint8_t dutyPos = 0;
        std::uint16_t freq = 0;
        std::int32_t timer = 0;
        Envelope env;
        bool sweepEnabled = false;
        std::uint16_t shadow = 0;
        std::uint8_t sweepTimer = 0;
        bool negateUsed = false;
    };

    struct Wave {
        bool enabled = false;
        bool dac = false;
        bool lengthEnabled = false;
        std::uint16_t length = 0;
        std::uint16_t freq = 0;
        std::int32_t timer = 0;
        std::uint8_t pos = 0;
        std::uint8_t sample = 0;
    };

    struct Noise {
        bool enabled = false;
        bool dac = false;
        bool lengthEnabled = false;
        std::uint16_t length = 0;
        std::int32_t timer = 0;
        std::uint16_t lfsr = 0x7FFF;
        Envelope env;
    };

    [[nodiscard]] std::uint8_t reg(std::uint16_t address) const { return regs_[address - 0xFF10]; }
    [[nodiscard]] std::uint16_t sweepCalc();
    void clockLength();
    void clockSweep();
    void writeTrigger(int channel, std::uint8_t value);
    void powerOff();
    [[nodiscard]] std::array<float, 4> channelOutputs() const;

    int sampleRate_;
    std::array<std::uint8_t, 0x30> regs_{};
    Square ch1_;
    Square ch2_;
    Wave ch3_;
    Noise ch4_;
    bool power_ = true;
    std::uint8_t frameStep_ = 0;
    std::int64_t sampleClock_ = 0;
    float accLeft_ = 0;
    float accRight_ = 0;
    int accCount_ = 0;
    float capLeft_ = 0;
    float capRight_ = 0;
    float volume_ = 0.8F;
    std::array<bool, 4> muted_{};
    std::vector<std::int16_t> out_;
    std::array<std::array<float, ScopeLength>, 4> scope_{};
    int scopePos_ = 0;
};

}  // namespace pb
