# pixelboy

[![CI](https://github.com/rrachitp/pixelboy/actions/workflows/ci.yml/badge.svg)](https://github.com/rrachitp/pixelboy/actions/workflows/ci.yml)
![C++20](https://img.shields.io/badge/C%2B%2B-20-00599C)
![Qt 6](https://img.shields.io/badge/UI-Qt%206-41CD52)
[![License: MIT](https://img.shields.io/badge/License-MIT-green.svg)](LICENSE)

A Game Boy (DMG) emulator with a built-in debugger, written in C++20 with a Qt 6 desktop UI. The core is
timed per machine cycle and checked against the public Blargg and Mooneye test ROMs on every CI run. The
debugger lets you step through code, set breakpoints and watchpoints, and see video memory and the four sound
channels live.

| | Light | Dark |
|---|---|---|
| Play | ![Play, light](docs/screenshots/play-light.png) | ![Play, dark](docs/screenshots/play-dark.png) |
| Debugger | ![Debugger, light](docs/screenshots/debugger-light.png) | ![Debugger, dark](docs/screenshots/debugger-dark.png) |
| Video memory | ![Video, light](docs/screenshots/video-light.png) | ![Video, dark](docs/screenshots/video-dark.png) |
| Settings | ![Settings, light](docs/screenshots/settings-light.png) | ![Settings, dark](docs/screenshots/settings-dark.png) |

The screenshots are rendered by the app itself (`pixelboy --screenshots docs/screenshots`) running the included
homebrew demo ROM.

## Features

| Area | What you get |
|---|---|
| Emulation | SM83 CPU timed per M-cycle (HALT bug, EI delay, interrupt dispatch quirks), timer with falling-edge detection, scanline PPU with mode timing and STAT interrupts, OAM DMA with bus conflicts, 4-channel APU at 48 kHz |
| Cartridges | ROM only, MBC1, MBC2, MBC3 with real-time clock, MBC5 (with rumble variants); battery saves written atomically every 60 s and on exit |
| Play | Save states in 4 slots, rewind (hold `R`), fast-forward (hold `Space`), pause, reset, PNG screenshots, recent games, remappable keys |
| Debugger | Disassembly that follows the PC, breakpoints (double-click a line), memory watchpoints, step / step over / step out / run one frame, registers and flags, live memory viewer, serial (link cable) output, optional break on `LD B,B` |
| Video memory | All 384 tiles, background map with the visible area outlined, 40-entry sprite table with previews, LCD register read-out |
| Audio | Live oscilloscope for each channel, per-channel mute, master volume |
| Appearance | Material You dynamic colour: light, dark or system; 12 accents, a custom colour or your Windows accent; six palette styles; four screen palettes (classic green, pocket grey, accent tint, high contrast) |
| Accessibility | Contrast levels (follows Windows high contrast), reduced or no motion, bold focus rings, colour-vision-safe status colours, full keyboard use, dark title bar on Windows |
| CLI | `pixelboy-cli` for cartridge info, headless runs with screenshots, disassembly and test-ROM checks |

## Accuracy

Measured with `pixelboy-cli test` on the test suites pinned in `tools/fetch_test_roms.*`:

| Suite | Result |
|---|---|
| Blargg `cpu_instrs` | 11 / 11 |
| Blargg `instr_timing` | pass |
| Blargg `mem_timing`, `mem_timing-2` | 3 / 3, 3 / 3 |
| Blargg `dmg_sound` | 9 / 12 (fails 09, 10, 12: wave RAM access quirks) |
| Blargg `oam_bug` | 3 / 8 (OAM corruption is not emulated) |
| Mooneye acceptance (DMG) + emulator-only MBC tests | 78 / 94 |

The Mooneye tests that still fail: `boot_div`, `boot_hwio`, `boot_sclk_align`, `di_timing`,
`halt_ime0_nointr_timing`, `halt_ime1_timing2`, `intr_timing`, `rapid_toggle`, `ppu/hblank_ly_scx_timing`,
`ppu/intr_1_2_timing`, `ppu/intr_2_0_timing`, `ppu/intr_2_mode0_timing_sprites`, `ppu/lcdon_timing`,
`ppu/lcdon_write_timing`, `ppu/stat_lyc_onoff` and `mbc1/multicart_rom_8Mb`. Most of these need a pixel-FIFO PPU
or exact boot-ROM state; both are listed in [FUTURE_ADDONS.md](FUTURE_ADDONS.md).

Every passing ROM is listed in `tests/accuracy.txt` and runs as its own ctest case, so a regression fails CI.
Headless speed is about 1,200–1,600 frames per second (20–27× real time) on a single 2.1 GHz Xeon vCPU.

## Quick start (Windows)

Requires Visual Studio 2022 or newer (or Build Tools) with **Desktop development with C++**, and CMake.

```bat
setup.bat        :: finds Qt 6 (or installs Qt 6.8.3 into .qt\ with aqtinstall) and builds
run.bat          :: start pixelboy
build_exe.bat    :: optional: portable dist\pixelboy\ folder with the Qt DLLs
```

Click **Play the demo** to try the included homebrew ROM, or **Open ROM** for your own `.gb` files. pixelboy
does not include or need a boot ROM and does not come with any commercial games.

| Keys | Action |
|---|---|
| Arrows, `X`, `Z`, `Enter`, `Backspace` | D-pad, A, B, Start, Select (remappable in Settings) |
| hold `Space` / hold `R` / `P` | Fast-forward / rewind / pause |
| `F2` / `F4` | Save / load state in the selected slot |
| `F9`, `F7`, `F8`, `Shift+F8`, `F6` | Pause, step, step over, step out, run one frame |
| `F12` | Screenshot |
| `Ctrl+O`, `Ctrl+R`, `Ctrl+T`, `Ctrl+1`–`Ctrl+5` | Open ROM, reset, toggle light/dark, switch pages |

Settings are stored in `%APPDATA%\rrachitp\pixelboy.ini`; save files and states go to `%APPDATA%\rrachitp\pixelboy\saves`, named after the game title and ROM checksum.

## CLI

```bat
pixelboy-cli info game.gb
pixelboy-cli run game.gb --frames 600 --screenshot frame.png
pixelboy-cli disasm game.gb --from 0150 --count 40
pixelboy-cli test cpu_instrs.gb --timeout 120
```

`test` exits with 0 on pass, 1 on fail and 2 on timeout or error. It recognises Blargg results (serial output and the
`$A000` signature) and Mooneye results (the `LD B,B` breakpoint with the Fibonacci register pattern).

## Architecture

```mermaid
flowchart LR
    subgraph core [pixelboy_core, no Qt]
        CPU[Cpu<br/>SM83, per M-cycle] -->|read/write + tick| BUS[Bus<br/>memory map, DMA,<br/>watchpoints]
        BUS --> CART[Cartridge<br/>MBC1/2/3/5, RTC]
        BUS --> PPU[Ppu]
        BUS --> APU[Apu]
        BUS --> IO[Timer, Joypad, Serial]
        GB[GameBoy<br/>frames, states, rewind,<br/>breakpoints] --> CPU
    end
    GB --> CLI[pixelboy-cli]
    GB --> EC[EmulatorController<br/>worker thread, pacing,<br/>audio, saves]
    EC -->|frames, debug snapshots| UI[Qt Widgets UI<br/>Play, Debugger, Video,<br/>Audio, Settings]
    UI -->|queued calls| EC
    P[Prefs + Windows signals] --> TH[pixelboy_theme<br/>MCU dynamic colour] --> UI
```

## Project structure

```
pixelboy/
├── src/
│   ├── core/          # emulator: cpu, bus, ppu, apu, io, cartridge, gameboy, disasm, png, testrom (no Qt)
│   ├── theme/         # Material Color Utilities port, prefs, resolver, tokens, screen palettes (no Qt)
│   ├── cli/           # pixelboy-cli
│   └── app/           # Qt 6 app: EmulatorController, MainWindow, kit/ (theme, widgets), pages/
├── tests/             # GoogleTest unit tests, Qt smoke test, accuracy.txt, MCU golden data
├── tools/
│   ├── fetch_test_roms.sh / .ps1   # downloads the pinned test suites
│   └── mcu-golden/                 # regenerates the colour reference data
├── demo/              # make_demo.py and the generated homebrew demo ROM
├── docs/screenshots/
├── assets/            # icon.ico, icon.png
├── setup.bat · run.bat · build_exe.bat
└── FUTURE_ADDONS.md · SECURITY.md · THIRD_PARTY_NOTICES.md · LICENSE
```

## Design notes

- **The CPU drives the clock.** Every memory access by the CPU first advances the rest of the machine by one
  M-cycle, then reads or writes. That one rule gives correct timing for instructions, the timer, DMA and most
  PPU interactions without a separate scheduler. I tried access-then-tick as well, and it passed one Mooneye
  test fewer.
- **The core has no Qt dependency.** `pixelboy_core` is plain C++20, so it is unit-tested without a display and
  used unchanged by the CLI. The app runs it on a worker thread and only receives finished frames, audio and
  debug snapshots, so the UI never blocks emulation.
- **Tests stop on a breakpoint, not on a frame count.** Mooneye ROMs signal their result with `LD B,B`; the
  emulator can stop right after that opcode, so each accuracy test takes milliseconds instead of a fixed number
  of frames.
- **DMA models bus conflicts.** During OAM DMA the CPU sees the byte being copied when it reads from the same
  bus, rather than reads simply being blocked. Blocking all reads made games and tests hang.
- **Save states fail safe.** A state is tied to the ROM by CRC32, versioned and parsed with bounds checks; if
  anything is wrong, the emulator restores its previous state instead of continuing half-loaded.
- **Real Material You colour.** `src/theme` is a C++ port of Google's Material Color Utilities. A golden test
  compares 53,280 colour values against the official TypeScript package and all of them match exactly.
- **Qt Widgets, not QML.** The UI is mostly dense tables, hex views and pixel images, which Widgets handles
  well and with fewer moving parts. The styling is a stylesheet generated from the theme tokens.

## Development

```bash
bash tools/fetch_test_roms.sh test-roms
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DPIXELBOY_TEST_ROMS=$PWD/test-roms
cmake --build build                       # warnings are errors (GCC/Clang; MSVC for core, theme and CLI)
ctest --test-dir build -j 4               # 51 unit/app tests + 94 accuracy ROMs
ctest --test-dir build -LE accuracy       # without test ROMs
clang-format --dry-run --Werror $(git ls-files 'src/*.cpp' 'src/*.h' 'tests/*.cpp' 'tests/*.h' | grep -v IconData.h)
run-clang-tidy -p build 'src/(core|theme|cli)/.*\.cpp'
QT_QPA_PLATFORM=offscreen build/src/app/pixelboy --screenshots docs/screenshots
python3 demo/make_demo.py                 # regenerates the demo ROM
```

On Ubuntu 24.04 the dependencies are `qt6-base-dev qt6-multimedia-dev qt6-svg-dev libgtest-dev ninja-build`.
CI runs clang-format, clang-tidy, the build and all tests (including the accuracy ROMs) on Windows (MSVC, Qt 6.8)
and Ubuntu (GCC, Qt 6.4). Pushing a `v*` tag builds a portable Windows zip into a draft GitHub release.

Ideas for what to build next are in [FUTURE_ADDONS.md](FUTURE_ADDONS.md).

## Licence

MIT © rrachitp. Third-party components are listed in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
