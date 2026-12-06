#include "testrom.h"

#include "gameboy.h"

namespace pb {

const char* verdictName(TestVerdict verdict) {
    switch (verdict) {
        case TestVerdict::Passed: return "PASS";
        case TestVerdict::Failed: return "FAIL";
        case TestVerdict::Timeout: return "TIMEOUT";
        case TestVerdict::Error: return "ERROR";
    }
    return "?";
}

TestOutcome runTestRom(std::vector<std::uint8_t> rom, double timeoutSeconds) {
    TestOutcome outcome;
    try {
        GameBoy gb(std::move(rom));
        gb.setSoftwareBreakpoint(true);
        const auto budget = static_cast<std::uint64_t>(timeoutSeconds * GameBoy::ClockHz);
        while (gb.cycles() < budget) {
            const auto result = gb.runCycles(GameBoy::CyclesPerFrame);
            outcome.emulatedSeconds = static_cast<double>(gb.cycles()) / GameBoy::ClockHz;

            const auto& r = gb.cpu().regs();
            if (result.reason == StopReason::Breakpoint) {
                if (r.b == 3 && r.c == 5 && r.d == 8 && r.e == 13 && r.h == 21 && r.l == 34) {
                    outcome.verdict = TestVerdict::Passed;
                    outcome.detail = "mooneye: fibonacci registers";
                    return outcome;
                }
                if (r.b == 0x42 && r.c == 0x42 && r.d == 0x42 && r.e == 0x42 && r.h == 0x42 && r.l == 0x42) {
                    outcome.verdict = TestVerdict::Failed;
                    outcome.detail = "mooneye: failure signature";
                    return outcome;
                }
            }

            const auto& serial = gb.bus().serial().output();
            if (serial.find("Passed") != std::string::npos) {
                outcome.verdict = TestVerdict::Passed;
                outcome.detail = serial;
                return outcome;
            }
            if (serial.find("Failed") != std::string::npos) {
                outcome.verdict = TestVerdict::Failed;
                outcome.detail = serial;
                return outcome;
            }

            if (gb.peek(0xA001) == 0xDE && gb.peek(0xA002) == 0xB0 && gb.peek(0xA003) == 0x61) {
                const auto status = gb.peek(0xA000);
                if (status != 0x80) {
                    std::string text;
                    for (std::uint16_t a = 0xA004; a < 0xB000; ++a) {
                        const auto c = gb.peek(a);
                        if (c == 0) break;
                        text.push_back(static_cast<char>(c));
                    }
                    outcome.verdict = status == 0 ? TestVerdict::Passed : TestVerdict::Failed;
                    outcome.detail = text;
                    return outcome;
                }
            }
            if (gb.cpu().locked()) {
                outcome.verdict = TestVerdict::Failed;
                outcome.detail = "CPU locked by an illegal opcode";
                return outcome;
            }
        }
        outcome.detail = gb.bus().serial().output();
    } catch (const std::exception& ex) {
        outcome.verdict = TestVerdict::Error;
        outcome.detail = ex.what();
    }
    return outcome;
}

}  // namespace pb
