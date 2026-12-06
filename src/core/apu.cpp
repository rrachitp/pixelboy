#include "apu.h"

#include <algorithm>
#include <cmath>

namespace pb {

namespace {
constexpr std::int64_t ClockRate = 4194304;
constexpr std::array<std::uint8_t, 0x17> ReadMasks = {0x80, 0x3F, 0x00, 0xFF, 0xBF, 0xFF, 0x3F, 0x00, 0xFF, 0xBF, 0x7F, 0xFF,
                                                      0x9F, 0xFF, 0xBF, 0xFF, 0xFF, 0x00, 0x00, 0xBF, 0x00, 0x00, 0x70};
constexpr std::array<std::uint8_t, 4> DutyPatterns = {0b00000001, 0b10000001, 0b10000111, 0b01111110};
constexpr std::array<std::uint8_t, 8> NoiseDivisors = {8, 16, 32, 48, 64, 80, 96, 112};
constexpr std::size_t MaxBufferedSamples = 48000 * 2;
}  // namespace

void Apu::Envelope::trigger(std::uint8_t r) {
    volume = static_cast<std::uint8_t>(r >> 4);
    increase = (r & 0x08) != 0;
    period = r & 7;
    timer = period == 0 ? 8 : period;
    running = true;
}

void Apu::Envelope::step() {
    if (period == 0 || !running) return;
    if (--timer != 0) return;
    timer = period;
    if (increase && volume < 15)
        ++volume;
    else if (!increase && volume > 0)
        --volume;
    else
        running = false;
}

bool Apu::channelOn(int channel) const {
    switch (channel) {
        case 0: return ch1_.enabled;
        case 1: return ch2_.enabled;
        case 2: return ch3_.enabled;
        case 3: return ch4_.enabled;
        default: return false;
    }
}

std::uint8_t Apu::read(std::uint16_t address) const {
    if (address >= 0xFF30 && address <= 0xFF3F) return regs_[address - 0xFF10];
    if (address < 0xFF10 || address > 0xFF26) return 0xFF;
    const auto index = static_cast<std::size_t>(address - 0xFF10);
    if (address == 0xFF26) {
        std::uint8_t status = power_ ? 0x80 : 0x00;
        if (ch1_.enabled) status |= 1;
        if (ch2_.enabled) status |= 2;
        if (ch3_.enabled) status |= 4;
        if (ch4_.enabled) status |= 8;
        return static_cast<std::uint8_t>(status | ReadMasks[index]);
    }
    return static_cast<std::uint8_t>(regs_[index] | ReadMasks[index]);
}

void Apu::powerOff() {
    for (std::size_t i = 0; i <= 0x15; ++i) regs_[i] = 0;
    const auto l1 = ch1_.length, l2 = ch2_.length, l3 = ch3_.length, l4 = ch4_.length;
    ch1_ = {};
    ch2_ = {};
    ch3_ = {};
    ch4_ = {};
    ch1_.length = l1;
    ch2_.length = l2;
    ch3_.length = l3;
    ch4_.length = l4;
}

void Apu::write(std::uint16_t address, std::uint8_t value) {
    if (address >= 0xFF30 && address <= 0xFF3F) {
        regs_[address - 0xFF10] = value;
        return;
    }
    if (address < 0xFF10 || address > 0xFF26) return;
    if (address == 0xFF26) {
        const bool on = (value & 0x80) != 0;
        if (power_ && !on) powerOff();
        if (!power_ && on) frameStep_ = 0;
        power_ = on;
        return;
    }
    if (!power_) {
        switch (address) {
            case 0xFF11: ch1_.length = static_cast<std::uint16_t>(64 - (value & 0x3F)); break;
            case 0xFF16: ch2_.length = static_cast<std::uint16_t>(64 - (value & 0x3F)); break;
            case 0xFF1B: ch3_.length = static_cast<std::uint16_t>(256 - value); break;
            case 0xFF20: ch4_.length = static_cast<std::uint16_t>(64 - (value & 0x3F)); break;
            default: break;
        }
        return;
    }
    regs_[address - 0xFF10] = value;
    switch (address) {
        case 0xFF10:
            if (ch1_.negateUsed && (value & 0x08) == 0) ch1_.enabled = false;
            break;
        case 0xFF11:
            ch1_.duty = static_cast<std::uint8_t>(value >> 6);
            ch1_.length = static_cast<std::uint16_t>(64 - (value & 0x3F));
            break;
        case 0xFF16:
            ch2_.duty = static_cast<std::uint8_t>(value >> 6);
            ch2_.length = static_cast<std::uint16_t>(64 - (value & 0x3F));
            break;
        case 0xFF12:
            ch1_.dac = (value & 0xF8) != 0;
            if (!ch1_.dac) ch1_.enabled = false;
            break;
        case 0xFF17:
            ch2_.dac = (value & 0xF8) != 0;
            if (!ch2_.dac) ch2_.enabled = false;
            break;
        case 0xFF21:
            ch4_.dac = (value & 0xF8) != 0;
            if (!ch4_.dac) ch4_.enabled = false;
            break;
        case 0xFF1A:
            ch3_.dac = (value & 0x80) != 0;
            if (!ch3_.dac) ch3_.enabled = false;
            break;
        case 0xFF1B: ch3_.length = static_cast<std::uint16_t>(256 - value); break;
        case 0xFF20: ch4_.length = static_cast<std::uint16_t>(64 - (value & 0x3F)); break;
        case 0xFF13: ch1_.freq = static_cast<std::uint16_t>((ch1_.freq & 0x700) | value); break;
        case 0xFF18: ch2_.freq = static_cast<std::uint16_t>((ch2_.freq & 0x700) | value); break;
        case 0xFF1D: ch3_.freq = static_cast<std::uint16_t>((ch3_.freq & 0x700) | value); break;
        case 0xFF14: writeTrigger(0, value); break;
        case 0xFF19: writeTrigger(1, value); break;
        case 0xFF1E: writeTrigger(2, value); break;
        case 0xFF23: writeTrigger(3, value); break;
        default: break;
    }
}

void Apu::writeTrigger(int channel, std::uint8_t value) {
    const bool lengthEnable = (value & 0x40) != 0;
    const bool trigger = (value & 0x80) != 0;
    const bool extraClock = (frameStep_ & 1) == 1;
    const std::uint16_t max = channel == 2 ? 256 : 64;

    auto applyLength = [&](bool& enabledFlag, bool& chEnabled, std::uint16_t& length) {
        const bool wasEnabled = enabledFlag;
        enabledFlag = lengthEnable;
        if (extraClock && !wasEnabled && lengthEnable && length > 0) {
            --length;
            if (length == 0 && !trigger) chEnabled = false;
        }
        if (trigger && length == 0) length = (lengthEnable && extraClock) ? static_cast<std::uint16_t>(max - 1) : max;
    };

    switch (channel) {
        case 0:
        case 1: {
            auto& ch = channel == 0 ? ch1_ : ch2_;
            ch.freq = static_cast<std::uint16_t>((ch.freq & 0xFF) | ((value & 7) << 8));
            applyLength(ch.lengthEnabled, ch.enabled, ch.length);
            if (!trigger) return;
            ch.enabled = ch.dac;
            ch.timer = (2048 - ch.freq) * 4;
            ch.env.trigger(reg(channel == 0 ? 0xFF12 : 0xFF17));
            if (channel == 0) {
                const auto nr10 = reg(0xFF10);
                const int period = (nr10 >> 4) & 7;
                const int shift = nr10 & 7;
                ch.shadow = ch.freq;
                ch.sweepTimer = static_cast<std::uint8_t>(period == 0 ? 8 : period);
                ch.sweepEnabled = period != 0 || shift != 0;
                ch.negateUsed = false;
                if (shift != 0) (void)sweepCalc();
            }
            break;
        }
        case 2:
            ch3_.freq = static_cast<std::uint16_t>((ch3_.freq & 0xFF) | ((value & 7) << 8));
            applyLength(ch3_.lengthEnabled, ch3_.enabled, ch3_.length);
            if (!trigger) return;
            ch3_.enabled = ch3_.dac;
            ch3_.timer = (2048 - ch3_.freq) * 2 + 6;
            ch3_.pos = 0;
            break;
        default:
            applyLength(ch4_.lengthEnabled, ch4_.enabled, ch4_.length);
            if (!trigger) return;
            ch4_.enabled = ch4_.dac;
            ch4_.lfsr = 0x7FFF;
            ch4_.timer = (NoiseDivisors[reg(0xFF22) & 7] << (reg(0xFF22) >> 4));
            ch4_.env.trigger(reg(0xFF21));
            break;
    }
}

std::uint16_t Apu::sweepCalc() {
    const auto nr10 = reg(0xFF10);
    const int shift = nr10 & 7;
    const bool negate = (nr10 & 0x08) != 0;
    const int delta = ch1_.shadow >> shift;
    int next = ch1_.shadow;
    if (negate) {
        next -= delta;
        ch1_.negateUsed = true;
    } else {
        next += delta;
    }
    if (next > 2047) ch1_.enabled = false;
    return static_cast<std::uint16_t>(std::clamp(next, 0, 2047));
}

void Apu::clockSweep() {
    if (--ch1_.sweepTimer != 0) return;
    const auto nr10 = reg(0xFF10);
    const int period = (nr10 >> 4) & 7;
    ch1_.sweepTimer = static_cast<std::uint8_t>(period == 0 ? 8 : period);
    if (!ch1_.sweepEnabled || period == 0) return;
    const auto next = sweepCalc();
    if (ch1_.enabled && (nr10 & 7) != 0) {
        ch1_.shadow = next;
        ch1_.freq = next;
        regs_[0x03] = static_cast<std::uint8_t>(next & 0xFF);
        regs_[0x04] = static_cast<std::uint8_t>((regs_[0x04] & 0xF8) | ((next >> 8) & 7));
        (void)sweepCalc();
    }
}

void Apu::clockLength() {
    auto clock = [](bool lengthEnabled, std::uint16_t& length, bool& enabled) {
        if (!lengthEnabled || length == 0) return;
        --length;
        if (length == 0) enabled = false;
    };
    clock(ch1_.lengthEnabled, ch1_.length, ch1_.enabled);
    clock(ch2_.lengthEnabled, ch2_.length, ch2_.enabled);
    clock(ch3_.lengthEnabled, ch3_.length, ch3_.enabled);
    clock(ch4_.lengthEnabled, ch4_.length, ch4_.enabled);
}

void Apu::frameSequencerStep() {
    if (!power_) return;
    if ((frameStep_ & 1) == 0) clockLength();
    if (frameStep_ == 2 || frameStep_ == 6) clockSweep();
    if (frameStep_ == 7) {
        ch1_.env.step();
        ch2_.env.step();
        ch4_.env.step();
    }
    frameStep_ = static_cast<std::uint8_t>((frameStep_ + 1) & 7);
}

std::array<float, 4> Apu::channelOutputs() const {
    std::array<float, 4> out{};
    auto dac = [](bool on, int digital) { return on ? static_cast<float>(digital) / 7.5F - 1.0F : 0.0F; };
    const int s1 = ch1_.enabled ? ((DutyPatterns[ch1_.duty] >> (7 - ch1_.dutyPos)) & 1) * ch1_.env.volume : 0;
    const int s2 = ch2_.enabled ? ((DutyPatterns[ch2_.duty] >> (7 - ch2_.dutyPos)) & 1) * ch2_.env.volume : 0;
    const int shift = (reg(0xFF1C) >> 5) & 3;
    const int s3 = ch3_.enabled && shift != 0 ? (ch3_.sample >> (shift - 1)) : 0;
    const int s4 = ch4_.enabled ? ((~ch4_.lfsr) & 1) * ch4_.env.volume : 0;
    out[0] = dac(ch1_.dac, s1);
    out[1] = dac(ch2_.dac, s2);
    out[2] = dac(ch3_.dac, s3);
    out[3] = dac(ch4_.dac, s4);
    return out;
}

void Apu::tickM() {
    if (power_) {
        auto runSquare = [](Square& ch) {
            ch.timer -= 4;
            while (ch.timer <= 0) {
                ch.timer += (2048 - ch.freq) * 4;
                ch.dutyPos = static_cast<std::uint8_t>((ch.dutyPos + 1) & 7);
            }
        };
        runSquare(ch1_);
        runSquare(ch2_);
        ch3_.timer -= 4;
        while (ch3_.timer <= 0) {
            ch3_.timer += (2048 - ch3_.freq) * 2;
            ch3_.pos = static_cast<std::uint8_t>((ch3_.pos + 1) & 31);
            const auto byte = regs_[0x20 + (ch3_.pos >> 1)];
            ch3_.sample = static_cast<std::uint8_t>((ch3_.pos & 1) != 0 ? (byte & 0x0F) : (byte >> 4));
        }
        ch4_.timer -= 4;
        while (ch4_.timer <= 0) {
            const auto nr43 = reg(0xFF22);
            ch4_.timer += NoiseDivisors[nr43 & 7] << (nr43 >> 4);
            const auto bit = static_cast<std::uint16_t>((ch4_.lfsr ^ (ch4_.lfsr >> 1)) & 1);
            ch4_.lfsr = static_cast<std::uint16_t>((ch4_.lfsr >> 1) | (bit << 14));
            if ((nr43 & 0x08) != 0) ch4_.lfsr = static_cast<std::uint16_t>((ch4_.lfsr & ~0x40) | (bit << 6));
        }
    }

    const auto outputs = channelOutputs();
    const auto nr51 = reg(0xFF25);
    const auto nr50 = reg(0xFF24);
    float left = 0;
    float right = 0;
    for (int c = 0; c < 4; ++c) {
        if (muted_[static_cast<std::size_t>(c)]) continue;
        const auto v = outputs[static_cast<std::size_t>(c)];
        if ((nr51 & (0x10 << c)) != 0) left += v;
        if ((nr51 & (0x01 << c)) != 0) right += v;
    }
    left *= static_cast<float>(((nr50 >> 4) & 7) + 1) / 8.0F;
    right *= static_cast<float>((nr50 & 7) + 1) / 8.0F;
    accLeft_ += left;
    accRight_ += right;
    ++accCount_;

    sampleClock_ += static_cast<std::int64_t>(sampleRate_) * 4;
    if (sampleClock_ < ClockRate) return;
    sampleClock_ -= ClockRate;

    const float scale = volume_ * 0.25F / static_cast<float>(accCount_);
    float l = accLeft_ * scale;
    float r = accRight_ * scale;
    accLeft_ = accRight_ = 0;
    accCount_ = 0;
    const float charge = std::pow(0.999958F, static_cast<float>(ClockRate) / static_cast<float>(sampleRate_));
    const float outL = l - capLeft_;
    const float outR = r - capRight_;
    capLeft_ = l - outL * charge;
    capRight_ = r - outR * charge;
    for (int c = 0; c < 4; ++c)
        scope_[static_cast<std::size_t>(c)][static_cast<std::size_t>(scopePos_)] = outputs[static_cast<std::size_t>(c)];
    scopePos_ = (scopePos_ + 1) % ScopeLength;
    if (out_.size() >= MaxBufferedSamples) out_.erase(out_.begin(), out_.begin() + static_cast<std::ptrdiff_t>(out_.size() / 2));
    out_.push_back(static_cast<std::int16_t>(std::clamp(outL, -1.0F, 1.0F) * 32767.0F));
    out_.push_back(static_cast<std::int16_t>(std::clamp(outR, -1.0F, 1.0F) * 32767.0F));
}

std::vector<std::int16_t> Apu::takeSamples() {
    std::vector<std::int16_t> result;
    result.swap(out_);
    return result;
}

std::array<float, Apu::ScopeLength> Apu::scope(int channel) const {
    std::array<float, ScopeLength> result{};
    if (channel < 0 || channel > 3) return result;
    const auto& src = scope_[static_cast<std::size_t>(channel)];
    for (int i = 0; i < ScopeLength; ++i)
        result[static_cast<std::size_t>(i)] = src[static_cast<std::size_t>((scopePos_ + i) % ScopeLength)];
    return result;
}

void Apu::save(StateWriter& w) const {
    w.put(regs_);
    w.put(ch1_);
    w.put(ch2_);
    w.put(ch3_);
    w.put(ch4_);
    w.put(power_);
    w.put(frameStep_);
    w.put(sampleClock_);
    w.put(capLeft_);
    w.put(capRight_);
}

void Apu::load(StateReader& r) {
    r.get(regs_);
    r.get(ch1_);
    r.get(ch2_);
    r.get(ch3_);
    r.get(ch4_);
    r.get(power_);
    r.get(frameStep_);
    r.get(sampleClock_);
    r.get(capLeft_);
    r.get(capRight_);
    frameStep_ &= 7;
    ch1_.duty &= 3;
    ch2_.duty &= 3;
    ch1_.dutyPos &= 7;
    ch2_.dutyPos &= 7;
    ch3_.pos &= 31;
    if (sampleClock_ < 0 || sampleClock_ >= ClockRate) sampleClock_ = 0;
    out_.clear();
    accLeft_ = accRight_ = 0;
    accCount_ = 0;
}

}  // namespace pb
