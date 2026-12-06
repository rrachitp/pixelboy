#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace pb {

enum class TestVerdict : std::uint8_t { Passed, Failed, Timeout, Error };

struct TestOutcome {
    TestVerdict verdict = TestVerdict::Timeout;
    std::string detail;
    double emulatedSeconds = 0;
};

TestOutcome runTestRom(std::vector<std::uint8_t> rom, double timeoutSeconds = 60.0);
const char* verdictName(TestVerdict verdict);

}  // namespace pb
