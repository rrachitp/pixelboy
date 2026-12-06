#include <cstdio>
#include <cstring>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <vector>

#include "../core/disasm.h"
#include "../core/gameboy.h"
#include "../core/png.h"
#include "../core/testrom.h"

namespace {

constexpr const char* Usage = R"(pixelboy-cli: headless companion to the pixelboy emulator.

Usage:
  pixelboy-cli info ROM
  pixelboy-cli test ROM [--timeout SECONDS]
  pixelboy-cli run ROM [--frames N] [--screenshot OUT.png]
  pixelboy-cli disasm ROM [--from ADDRESS] [--count N]
  pixelboy-cli --version | --help
)";

std::vector<std::uint8_t> readFile(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("cannot open " + path);
    in.seekg(0, std::ios::end);
    const auto size = static_cast<std::size_t>(in.tellg());
    if (size > pb::Cartridge::MaxRomSize) throw std::runtime_error("file is larger than 8 MB");
    in.seekg(0);
    std::vector<std::uint8_t> data(size);
    in.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(size));
    return data;
}

bool option(const std::vector<std::string>& args, const char* name, std::string& value) {
    for (std::size_t i = 0; i + 1 < args.size(); ++i) {
        if (args[i] == name) {
            value = args[i + 1];
            return true;
        }
    }
    return false;
}

}  // namespace

int main(int argc, char** argv) {
    std::vector<std::string> args(argv + 1, argv + argc);
    if (args.empty() || args[0] == "--help" || args[0] == "-h") {
        std::fputs(Usage, args.empty() ? stderr : stdout);
        return args.empty() ? 2 : 0;
    }
    if (args[0] == "--version") {
        std::puts("pixelboy-cli " PIXELBOY_VERSION);
        return 0;
    }
    if (args.size() < 2) {
        std::fputs(Usage, stderr);
        return 2;
    }
    try {
        const auto& command = args[0];
        auto rom = readFile(args[1]);
        std::string value;
        if (command == "info") {
            const auto info = pb::Cartridge::parseHeader(rom);
            std::printf("Title:    %s\nType:     %s (0x%02X)\nROM:      %zu KB (%zu banks)\nRAM:      %zu KB\nChecksum: %s\n",
                        info.title.c_str(), info.typeName().c_str(), info.type, info.romBanks * 16, info.romBanks, info.ramBytes / 1024,
                        info.headerChecksumOk ? "ok" : "mismatch");
            return 0;
        }
        if (command == "test") {
            double timeout = 60;
            if (option(args, "--timeout", value)) timeout = std::stod(value);
            const auto outcome = pb::runTestRom(std::move(rom), timeout);
            std::printf("%s  %.1fs  %s\n", pb::verdictName(outcome.verdict), outcome.emulatedSeconds, outcome.detail.c_str());
            if (outcome.verdict == pb::TestVerdict::Passed) return 0;
            return outcome.verdict == pb::TestVerdict::Failed ? 1 : 2;
        }
        if (command == "run") {
            int frames = 300;
            if (option(args, "--frames", value)) frames = std::stoi(value);
            pb::GameBoy gb(std::move(rom));
            for (int i = 0; i < frames; ++i) gb.runFrame();
            if (option(args, "--screenshot", value)) {
                if (!pb::writePng(value, gb.frame())) throw std::runtime_error("could not write " + value);
                std::printf("Wrote %s\n", value.c_str());
            }
            return 0;
        }
        if (command == "disasm") {
            int from = 0x100;
            int count = 20;
            if (option(args, "--from", value)) from = std::stoi(value, nullptr, 0);
            if (option(args, "--count", value)) count = std::stoi(value);
            pb::GameBoy gb(std::move(rom));
            auto address = static_cast<std::uint16_t>(from);
            for (int i = 0; i < count; ++i) {
                const auto d = pb::disassemble([&](std::uint16_t a) { return gb.peek(a); }, address);
                std::printf("%04X  %s\n", address, d.text.c_str());
                address = static_cast<std::uint16_t>(address + d.length);
            }
            return 0;
        }
        std::fputs(Usage, stderr);
        return 2;
    } catch (const std::exception& ex) {
        std::fprintf(stderr, "error: %s\n", ex.what());
        return 1;
    }
}
