#include "cpu.h"

namespace pb {

void Cpu::reset() {
    r_ = Registers{};
    ime_ = false;
    imeScheduled_ = false;
    halted_ = false;
    haltBug_ = false;
    locked_ = false;
}

std::uint8_t Cpu::fetch() {
    const auto value = read(r_.pc);
    if (haltBug_)
        haltBug_ = false;
    else
        ++r_.pc;
    return value;
}

std::uint16_t Cpu::fetch16() {
    const auto lo = fetch();
    const auto hi = fetch();
    return static_cast<std::uint16_t>(lo | (hi << 8));
}

void Cpu::push(std::uint16_t value) {
    write(--r_.sp, static_cast<std::uint8_t>(value >> 8));
    write(--r_.sp, static_cast<std::uint8_t>(value & 0xFF));
}

std::uint16_t Cpu::pop() {
    const auto lo = read(r_.sp++);
    const auto hi = read(r_.sp++);
    return static_cast<std::uint16_t>(lo | (hi << 8));
}

std::uint8_t Cpu::getR(int index) {
    switch (index) {
        case 0: return r_.b;
        case 1: return r_.c;
        case 2: return r_.d;
        case 3: return r_.e;
        case 4: return r_.h;
        case 5: return r_.l;
        case 6: return read(r_.hl());
        default: return r_.a;
    }
}

void Cpu::setR(int index, std::uint8_t value) {
    switch (index) {
        case 0: r_.b = value; break;
        case 1: r_.c = value; break;
        case 2: r_.d = value; break;
        case 3: r_.e = value; break;
        case 4: r_.h = value; break;
        case 5: r_.l = value; break;
        case 6: write(r_.hl(), value); break;
        default: r_.a = value; break;
    }
}

std::uint16_t Cpu::getRp(int index) const {
    switch (index) {
        case 0: return r_.bc();
        case 1: return r_.de();
        case 2: return r_.hl();
        default: return r_.sp;
    }
}

void Cpu::setRp(int index, std::uint16_t value) {
    switch (index) {
        case 0: r_.setBc(value); break;
        case 1: r_.setDe(value); break;
        case 2: r_.setHl(value); break;
        default: r_.sp = value; break;
    }
}

bool Cpu::condition(int cc) const {
    switch (cc) {
        case 0: return !flag(FlagZ);
        case 1: return flag(FlagZ);
        case 2: return !flag(FlagC);
        default: return flag(FlagC);
    }
}

void Cpu::alu(int op, std::uint8_t v) {
    const auto a = r_.a;
    switch (op) {
        case 0: {
            const unsigned result = a + v;
            r_.a = static_cast<std::uint8_t>(result);
            setFlags(r_.a == 0, false, ((a & 0xF) + (v & 0xF)) > 0xF, result > 0xFF);
            break;
        }
        case 1: {
            const unsigned carry = flag(FlagC) ? 1 : 0;
            const unsigned result = a + v + carry;
            r_.a = static_cast<std::uint8_t>(result);
            setFlags(r_.a == 0, false, ((a & 0xF) + (v & 0xF) + carry) > 0xF, result > 0xFF);
            break;
        }
        case 2:
        case 7: {
            const int result = a - v;
            if (op == 2) r_.a = static_cast<std::uint8_t>(result);
            setFlags(static_cast<std::uint8_t>(result) == 0, true, (a & 0xF) < (v & 0xF), result < 0);
            break;
        }
        case 3: {
            const int carry = flag(FlagC) ? 1 : 0;
            const int result = a - v - carry;
            r_.a = static_cast<std::uint8_t>(result);
            setFlags(r_.a == 0, true, ((a & 0xF) - (v & 0xF) - carry) < 0, result < 0);
            break;
        }
        case 4:
            r_.a = a & v;
            setFlags(r_.a == 0, false, true, false);
            break;
        case 5:
            r_.a = a ^ v;
            setFlags(r_.a == 0, false, false, false);
            break;
        default:
            r_.a = a | v;
            setFlags(r_.a == 0, false, false, false);
            break;
    }
}

std::uint8_t Cpu::inc(std::uint8_t v) {
    const auto result = static_cast<std::uint8_t>(v + 1);
    r_.f = static_cast<std::uint8_t>((r_.f & FlagC) | (result == 0 ? FlagZ : 0) | ((v & 0xF) == 0xF ? FlagH : 0));
    return result;
}

std::uint8_t Cpu::dec(std::uint8_t v) {
    const auto result = static_cast<std::uint8_t>(v - 1);
    r_.f = static_cast<std::uint8_t>((r_.f & FlagC) | FlagN | (result == 0 ? FlagZ : 0) | ((v & 0xF) == 0 ? FlagH : 0));
    return result;
}

void Cpu::addHl(std::uint16_t v) {
    const auto hl = r_.hl();
    const unsigned result = hl + v;
    r_.f = static_cast<std::uint8_t>((r_.f & FlagZ) | (((hl & 0xFFF) + (v & 0xFFF)) > 0xFFF ? FlagH : 0) | (result > 0xFFFF ? FlagC : 0));
    r_.setHl(static_cast<std::uint16_t>(result));
    idle();
}

std::uint16_t Cpu::addSpSigned() {
    const auto offset = static_cast<std::int8_t>(fetch());
    const auto sp = r_.sp;
    const auto u = static_cast<std::uint8_t>(offset);
    setFlags(false, false, ((sp & 0xF) + (u & 0xF)) > 0xF, ((sp & 0xFF) + u) > 0xFF);
    return static_cast<std::uint16_t>(sp + offset);
}

void Cpu::daa() {
    auto a = r_.a;
    bool carry = flag(FlagC);
    if (!flag(FlagN)) {
        if (carry || a > 0x99) {
            a = static_cast<std::uint8_t>(a + 0x60);
            carry = true;
        }
        if (flag(FlagH) || (a & 0x0F) > 0x09) a = static_cast<std::uint8_t>(a + 0x06);
    } else {
        if (carry) a = static_cast<std::uint8_t>(a - 0x60);
        if (flag(FlagH)) a = static_cast<std::uint8_t>(a - 0x06);
    }
    r_.a = a;
    r_.f = static_cast<std::uint8_t>((a == 0 ? FlagZ : 0) | (r_.f & FlagN) | (carry ? FlagC : 0));
}

std::uint8_t Cpu::rotateShift(int op, std::uint8_t v) {
    std::uint8_t result = 0;
    bool carry = false;
    switch (op) {
        case 0:
            carry = (v & 0x80) != 0;
            result = static_cast<std::uint8_t>((v << 1) | (v >> 7));
            break;
        case 1:
            carry = (v & 1) != 0;
            result = static_cast<std::uint8_t>((v >> 1) | (v << 7));
            break;
        case 2:
            carry = (v & 0x80) != 0;
            result = static_cast<std::uint8_t>((v << 1) | (flag(FlagC) ? 1 : 0));
            break;
        case 3:
            carry = (v & 1) != 0;
            result = static_cast<std::uint8_t>((v >> 1) | (flag(FlagC) ? 0x80 : 0));
            break;
        case 4:
            carry = (v & 0x80) != 0;
            result = static_cast<std::uint8_t>(v << 1);
            break;
        case 5:
            carry = (v & 1) != 0;
            result = static_cast<std::uint8_t>((v >> 1) | (v & 0x80));
            break;
        case 6: result = static_cast<std::uint8_t>((v << 4) | (v >> 4)); break;
        default:
            carry = (v & 1) != 0;
            result = static_cast<std::uint8_t>(v >> 1);
            break;
    }
    setFlags(result == 0, false, false, carry);
    return result;
}

void Cpu::executeCb() {
    const auto op = fetch();
    const int reg = op & 7;
    const int bit = (op >> 3) & 7;
    const auto value = getR(reg);
    switch (op >> 6) {
        case 0: setR(reg, rotateShift(bit, value)); break;
        case 1: r_.f = static_cast<std::uint8_t>((r_.f & FlagC) | FlagH | (((value >> bit) & 1) == 0 ? FlagZ : 0)); break;
        case 2: setR(reg, static_cast<std::uint8_t>(value & ~(1 << bit))); break;
        default: setR(reg, static_cast<std::uint8_t>(value | (1 << bit))); break;
    }
}

void Cpu::serviceInterrupt() {
    ime_ = false;
    idle();
    idle();
    write(--r_.sp, static_cast<std::uint8_t>(r_.pc >> 8));
    const auto pending = bus_.pendingInterrupts();
    write(--r_.sp, static_cast<std::uint8_t>(r_.pc & 0xFF));
    if (pending == 0) {
        r_.pc = 0;
        return;
    }
    for (int i = 0; i < 5; ++i) {
        if ((pending & (1 << i)) != 0) {
            bus_.interruptFlags() &= static_cast<std::uint8_t>(~(1 << i));
            r_.pc = static_cast<std::uint16_t>(0x40 + i * 8);
            return;
        }
    }
}

void Cpu::halt() {
    if (!ime_ && bus_.pendingInterrupts() != 0)
        haltBug_ = true;
    else
        halted_ = true;
}

void Cpu::step() {
    lastOpcode_ = 0;
    if (locked_) {
        idle();
        return;
    }
    if (halted_) {
        idle();
        if (bus_.pendingInterrupts() == 0) return;
        halted_ = false;
    }
    if (ime_ && bus_.pendingInterrupts() != 0) {
        serviceInterrupt();
        return;
    }
    const bool enableAfter = imeScheduled_;
    imeScheduled_ = false;
    const auto opcode = fetch();
    lastOpcode_ = opcode;
    execute(opcode);
    if (enableAfter && opcode != 0xF3) ime_ = true;
}

void Cpu::execute(std::uint8_t op) {
    if (op >= 0x40 && op < 0x80) {
        if (op == 0x76) return halt();
        return setR((op >> 3) & 7, getR(op & 7));
    }
    if (op >= 0x80 && op < 0xC0) return alu((op >> 3) & 7, getR(op & 7));

    const int y = (op >> 3) & 7;
    const int p = y >> 1;
    switch (op) {
        case 0x00: return;
        case 0x01:
        case 0x11:
        case 0x21:
        case 0x31: return setRp(p, fetch16());
        case 0x02: return write(r_.bc(), r_.a);
        case 0x12: return write(r_.de(), r_.a);
        case 0x22:
            write(r_.hl(), r_.a);
            r_.setHl(static_cast<std::uint16_t>(r_.hl() + 1));
            return;
        case 0x32:
            write(r_.hl(), r_.a);
            r_.setHl(static_cast<std::uint16_t>(r_.hl() - 1));
            return;
        case 0x0A: r_.a = read(r_.bc()); return;
        case 0x1A: r_.a = read(r_.de()); return;
        case 0x2A:
            r_.a = read(r_.hl());
            r_.setHl(static_cast<std::uint16_t>(r_.hl() + 1));
            return;
        case 0x3A:
            r_.a = read(r_.hl());
            r_.setHl(static_cast<std::uint16_t>(r_.hl() - 1));
            return;
        case 0x03:
        case 0x13:
        case 0x23:
        case 0x33:
            setRp(p, static_cast<std::uint16_t>(getRp(p) + 1));
            idle();
            return;
        case 0x0B:
        case 0x1B:
        case 0x2B:
        case 0x3B:
            setRp(p, static_cast<std::uint16_t>(getRp(p) - 1));
            idle();
            return;
        case 0x09:
        case 0x19:
        case 0x29:
        case 0x39: return addHl(getRp(p));
        case 0x04:
        case 0x0C:
        case 0x14:
        case 0x1C:
        case 0x24:
        case 0x2C:
        case 0x34:
        case 0x3C: return setR(y, inc(getR(y)));
        case 0x05:
        case 0x0D:
        case 0x15:
        case 0x1D:
        case 0x25:
        case 0x2D:
        case 0x35:
        case 0x3D: return setR(y, dec(getR(y)));
        case 0x06:
        case 0x0E:
        case 0x16:
        case 0x1E:
        case 0x26:
        case 0x2E:
        case 0x36:
        case 0x3E: return setR(y, fetch());
        case 0x07:
            r_.a = rotateShift(0, r_.a);
            r_.f &= static_cast<std::uint8_t>(~FlagZ);
            return;
        case 0x0F:
            r_.a = rotateShift(1, r_.a);
            r_.f &= static_cast<std::uint8_t>(~FlagZ);
            return;
        case 0x17:
            r_.a = rotateShift(2, r_.a);
            r_.f &= static_cast<std::uint8_t>(~FlagZ);
            return;
        case 0x1F:
            r_.a = rotateShift(3, r_.a);
            r_.f &= static_cast<std::uint8_t>(~FlagZ);
            return;
        case 0x27: return daa();
        case 0x2F:
            r_.a = static_cast<std::uint8_t>(~r_.a);
            r_.f |= FlagN | FlagH;
            return;
        case 0x37: r_.f = static_cast<std::uint8_t>((r_.f & FlagZ) | FlagC); return;
        case 0x3F: r_.f = static_cast<std::uint8_t>((r_.f & FlagZ) | (flag(FlagC) ? 0 : FlagC)); return;
        case 0x08: {
            const auto address = fetch16();
            write(address, static_cast<std::uint8_t>(r_.sp & 0xFF));
            write(static_cast<std::uint16_t>(address + 1), static_cast<std::uint8_t>(r_.sp >> 8));
            return;
        }
        case 0x10:
            (void)fetch();
            bus_.timer().writeDiv();
            return;
        case 0x18: {
            const auto offset = static_cast<std::int8_t>(fetch());
            idle();
            r_.pc = static_cast<std::uint16_t>(r_.pc + offset);
            return;
        }
        case 0x20:
        case 0x28:
        case 0x30:
        case 0x38: {
            const auto offset = static_cast<std::int8_t>(fetch());
            if (condition(y - 4)) {
                idle();
                r_.pc = static_cast<std::uint16_t>(r_.pc + offset);
            }
            return;
        }
        case 0xC0:
        case 0xC8:
        case 0xD0:
        case 0xD8:
            idle();
            if (condition(y)) {
                r_.pc = pop();
                idle();
            }
            return;
        case 0xC9:
            r_.pc = pop();
            idle();
            return;
        case 0xD9:
            r_.pc = pop();
            idle();
            ime_ = true;
            return;
        case 0xC1:
        case 0xD1:
        case 0xE1: setRp(p, pop()); return;
        case 0xF1: r_.setAf(pop()); return;
        case 0xC5:
        case 0xD5:
        case 0xE5:
            idle();
            push(getRp(p));
            return;
        case 0xF5:
            idle();
            push(r_.af());
            return;
        case 0xC2:
        case 0xCA:
        case 0xD2:
        case 0xDA: {
            const auto address = fetch16();
            if (condition(y)) {
                idle();
                r_.pc = address;
            }
            return;
        }
        case 0xC3:
            r_.pc = fetch16();
            idle();
            return;
        case 0xE9: r_.pc = r_.hl(); return;
        case 0xC4:
        case 0xCC:
        case 0xD4:
        case 0xDC: {
            const auto address = fetch16();
            if (condition(y)) {
                idle();
                push(r_.pc);
                r_.pc = address;
            }
            return;
        }
        case 0xCD: {
            const auto address = fetch16();
            idle();
            push(r_.pc);
            r_.pc = address;
            return;
        }
        case 0xC7:
        case 0xCF:
        case 0xD7:
        case 0xDF:
        case 0xE7:
        case 0xEF:
        case 0xF7:
        case 0xFF:
            idle();
            push(r_.pc);
            r_.pc = static_cast<std::uint16_t>(y * 8);
            return;
        case 0xC6:
        case 0xCE:
        case 0xD6:
        case 0xDE:
        case 0xE6:
        case 0xEE:
        case 0xF6:
        case 0xFE: return alu(y, fetch());
        case 0xCB: return executeCb();
        case 0xE0: write(static_cast<std::uint16_t>(0xFF00 | fetch()), r_.a); return;
        case 0xF0: r_.a = read(static_cast<std::uint16_t>(0xFF00 | fetch())); return;
        case 0xE2: write(static_cast<std::uint16_t>(0xFF00 | r_.c), r_.a); return;
        case 0xF2: r_.a = read(static_cast<std::uint16_t>(0xFF00 | r_.c)); return;
        case 0xEA: write(fetch16(), r_.a); return;
        case 0xFA: r_.a = read(fetch16()); return;
        case 0xE8:
            r_.sp = addSpSigned();
            idle();
            idle();
            return;
        case 0xF8:
            r_.setHl(addSpSigned());
            idle();
            return;
        case 0xF9:
            r_.sp = r_.hl();
            idle();
            return;
        case 0xF3:
            ime_ = false;
            imeScheduled_ = false;
            return;
        case 0xFB: imeScheduled_ = true; return;
        default: locked_ = true; return;
    }
}

void Cpu::save(StateWriter& w) const {
    w.put(r_);
    w.put(ime_);
    w.put(imeScheduled_);
    w.put(halted_);
    w.put(haltBug_);
    w.put(locked_);
}

void Cpu::load(StateReader& r) {
    r.get(r_);
    r_.f &= 0xF0;
    r.get(ime_);
    r.get(imeScheduled_);
    r.get(halted_);
    r.get(haltBug_);
    r.get(locked_);
}

}  // namespace pb
