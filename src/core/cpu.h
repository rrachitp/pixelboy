#pragma once

#include <cstdint>

#include "bus.h"
#include "state.h"

namespace pb {

struct Registers {
    std::uint8_t a = 0x01, f = 0xB0, b = 0x00, c = 0x13, d = 0x00, e = 0xD8, h = 0x01, l = 0x4D;
    std::uint16_t sp = 0xFFFE;
    std::uint16_t pc = 0x0100;

    [[nodiscard]] std::uint16_t af() const { return static_cast<std::uint16_t>((a << 8) | f); }
    [[nodiscard]] std::uint16_t bc() const { return static_cast<std::uint16_t>((b << 8) | c); }
    [[nodiscard]] std::uint16_t de() const { return static_cast<std::uint16_t>((d << 8) | e); }
    [[nodiscard]] std::uint16_t hl() const { return static_cast<std::uint16_t>((h << 8) | l); }
    void setAf(std::uint16_t v) {
        a = static_cast<std::uint8_t>(v >> 8);
        f = static_cast<std::uint8_t>(v & 0xF0);
    }
    void setBc(std::uint16_t v) {
        b = static_cast<std::uint8_t>(v >> 8);
        c = static_cast<std::uint8_t>(v);
    }
    void setDe(std::uint16_t v) {
        d = static_cast<std::uint8_t>(v >> 8);
        e = static_cast<std::uint8_t>(v);
    }
    void setHl(std::uint16_t v) {
        h = static_cast<std::uint8_t>(v >> 8);
        l = static_cast<std::uint8_t>(v);
    }
};

class Cpu {
public:
    explicit Cpu(Bus& bus) : bus_(bus) {}

    void step();
    void reset();

    Registers& regs() { return r_; }
    [[nodiscard]] const Registers& regs() const { return r_; }
    [[nodiscard]] bool ime() const { return ime_; }
    [[nodiscard]] bool halted() const { return halted_; }
    [[nodiscard]] bool locked() const { return locked_; }
    [[nodiscard]] std::uint8_t lastOpcode() const { return lastOpcode_; }

    void save(StateWriter& w) const;
    void load(StateReader& r);

private:
    static constexpr std::uint8_t FlagZ = 0x80;
    static constexpr std::uint8_t FlagN = 0x40;
    static constexpr std::uint8_t FlagH = 0x20;
    static constexpr std::uint8_t FlagC = 0x10;

    std::uint8_t read(std::uint16_t address) {
        bus_.tick();
        return bus_.read(address);
    }
    void write(std::uint16_t address, std::uint8_t value) {
        bus_.tick();
        bus_.write(address, value);
    }
    void idle() { bus_.tick(); }
    std::uint8_t fetch();
    std::uint16_t fetch16();
    void push(std::uint16_t value);
    std::uint16_t pop();

    std::uint8_t getR(int index);
    void setR(int index, std::uint8_t value);
    [[nodiscard]] std::uint16_t getRp(int index) const;
    void setRp(int index, std::uint16_t value);
    [[nodiscard]] bool condition(int cc) const;
    void setFlags(bool z, bool n, bool h, bool c) {
        r_.f = static_cast<std::uint8_t>((z ? FlagZ : 0) | (n ? FlagN : 0) | (h ? FlagH : 0) | (c ? FlagC : 0));
    }
    [[nodiscard]] bool flag(std::uint8_t mask) const { return (r_.f & mask) != 0; }

    void alu(int op, std::uint8_t value);
    std::uint8_t inc(std::uint8_t value);
    std::uint8_t dec(std::uint8_t value);
    void addHl(std::uint16_t value);
    std::uint16_t addSpSigned();
    void daa();
    void execute(std::uint8_t opcode);
    void executeCb();
    std::uint8_t rotateShift(int op, std::uint8_t value);
    void serviceInterrupt();
    void halt();

    Bus& bus_;
    Registers r_;
    bool ime_ = false;
    bool imeScheduled_ = false;
    bool halted_ = false;
    bool haltBug_ = false;
    bool locked_ = false;
    std::uint8_t lastOpcode_ = 0;
};

}  // namespace pb
