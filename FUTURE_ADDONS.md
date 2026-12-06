# Future add-ons

A backlog of improvements, written so a contributor (human or AI) can pick one up without extra context.
Each item says why it matters, where the code goes, a suggested approach, and how to tell it's done.

## How to work on this repo

1. Read `README.md` (architecture and design notes), then `src/core/gameboy.h`, `src/core/bus.h` and `src/core/cpu.h`.
2. Keep the layering: `src/core` and `src/theme` must not include Qt. Only `src/app` uses Qt. The app talks to the
   emulator only through `EmulatorController`, which lives on a worker thread. UI → controller calls go through
   `MainWindow::call()` (queued); controller → UI goes through signals that carry copies of the data, never pointers.
3. Timing model: the CPU calls `Bus::tick()` once per M-cycle *before* each memory access. New hardware must be
   ticked from `Bus::tick()` and must save and restore all of its state in `save(StateWriter&)` / `load(StateReader&)`.
   If you add fields, bump `StateVersion` in `gameboy.cpp` and keep rejecting old versions cleanly.
4. Definition of done for every item:
   - `cmake --build build` is clean (warnings are errors on GCC and MSVC), `clang-format --dry-run --Werror` and
     `run-clang-tidy -p build 'src/(core|theme|cli)/.*\.cpp'` are clean.
   - `ctest --test-dir build` passes, including every ROM in `tests/accuracy.txt` (fetch them with
     `tools/fetch_test_roms.sh`). Add newly passing ROMs to `accuracy.txt`; never remove one to make CI pass.
   - New logic has GoogleTest cases in `tests/`; new UI has a check in `tests/app_smoke_test.cpp`.
   - UI uses `ThemeManager` colours and `kit/Widgets.h` helpers, never hard-coded colours.
   - Screenshots regenerated with `QT_QPA_PLATFORM=offscreen build/src/app/pixelboy --screenshots docs/screenshots`
     and checked at `--size 1320x860` and `--size 960x640` for overlap or clipping.
   - README feature and accuracy tables updated with numbers from an actual run; item moved to "Done" here.
5. Security rules: anything read from disk (ROMs, saves, states, settings, cheat files, scripts) is untrusted.
   Check sizes before reading, use `StateReader`-style bounds-checked parsing, write files with `QSaveFile`, and never
   include commercial ROMs or boot ROMs in the repository, tests or releases.

Priorities: **P1** next release, **P2** soon, **P3** later.

---

## P1

### F1. Wave RAM quirks (dmg_sound 09, 10, 12)
- **Why:** these are the three failing Blargg sound tests; some games read wave RAM while channel 3 plays.
- **Where:** `src/core/apu.cpp` (`Wave` channel, `read`/`write` for 0xFF30–0xFF3F), `tests/apu_test.cpp`.
- **Approach:** while channel 3 is on, CPU access to wave RAM goes to the byte the channel is currently reading,
  and on DMG only during the cycle the channel fetches it (otherwise reads return 0xFF and writes are ignored).
  Retriggering while the channel reads a sample corrupts the first 4 bytes (test 10). Track the exact
  fetch cycle by counting the channel's period in 2 MHz units rather than M-cycles. References: Pan Docs
  "Audio details", SameBoy `apu.c`.
- **Done when:** `dmg_sound/rom_singles/09`, `10` and `12` pass and are added to `accuracy.txt`.

### F2. OAM corruption bug (oam_bug 5 of 8 failing)
- **Why:** some games trigger it by accident with `INC/DEC rr` on 0xFE00–0xFEFF during mode 2; it is the
  largest single accuracy gap left among Blargg's tests.
- **Where:** `src/core/bus.cpp` (new `oamBugTrigger(address, kind)`), `src/core/cpu.cpp` (16-bit INC/DEC, PUSH/POP,
  LD A,(HL+/-)), `src/core/ppu.h` (expose the current OAM row being scanned).
- **Approach:** follow the write/read/read-during-increment corruption patterns from Pan Docs "OAM Corruption Bug".
  The PPU must expose which 8-byte row it is accessing in mode 2 (row = (cycles in mode 2) / 4 + 1).
- **Done when:** `oam_bug/rom_singles` 2, 4, 5, 7 and 8 pass, or the README lists exactly which still fail and why.

### F3. Pixel-FIFO PPU
- **Why:** the scanline renderer can't produce mid-line effects or exact mode 3 lengths. Most of the failing
  Mooneye PPU tests (`hblank_ly_scx_timing`, `intr_2_mode0_timing_sprites`, `lcdon_timing`, …) need it.
- **Where:** `src/core/ppu.cpp` / `ppu.h`; keep the public interface (`frame()`, `tick()`, register access) unchanged.
- **Approach:** implement the background fetcher (4 steps × 2 dots), the BG FIFO and sprite FIFO, SCX fine-scroll
  discard, window trigger (WX/WY with the line counter), and sprite fetch penalties (6–11 dots). Mode 3 then ends
  when 160 pixels are pushed. Keep the old renderer behind a `#define` for one release to compare outputs.
  Reference: Pan Docs "Rendering", "Pixel FIFO"; the Mooneye `ppu/` tests as targets.
- **Done when:** frames from the demo ROM and `cpu_instrs` are identical to before; at least 4 more Mooneye PPU
  tests pass; frame rate stays above 600 fps headless.

### F4. Game Boy Color (CGB) support
- **Why:** roughly half of the commercial library needs or benefits from CGB mode.
- **Where:** `cartridge.cpp` (CGB flag at 0x143), `bus.cpp` (WRAM banks via SVBK, VRAM bank via VBK, KEY1 double
  speed, HDMA 0xFF51–0xFF55), `ppu.cpp` (BG attributes, colour palettes via BCPS/BCPD/OCPS/OCPD, priority rules),
  `cpu.cpp` (STOP for speed switch), `app` (RGB555 frames, colour correction toggle in Settings).
- **Approach:** add `Model { Dmg, Cgb }` chosen from the header with a Settings override. Change the frame buffer
  from 2-bit shades to RGB555 and convert in the app. HDMA steps once per HBlank. Do it after F3; it
  shares the fetcher.
- **Done when:** Blargg `cgb_sound` and `interrupt_time` pass; Mooneye `acceptance` still at least 78/94; new
  CGB-specific unit tests; Video page shows both VRAM banks and the 16 palettes.

## P2

### F5. Exact power-on state (boot_div, boot_hwio, boot_sclk_align)
- **Why:** three Mooneye tests check the exact DIV phase and register values after the boot ROM.
- **Where:** `src/core/bus.cpp` (`powerCycle`), `src/core/io.cpp` (Timer `div_` start value, Serial clock phase).
- **Approach:** compare DMG0/DMG/MGB values from Pan Docs "Power Up Sequence" and Mooneye's expected values; the
  DIV low bits must match the cycle count of the real boot ROM at hand-off (0xABCC is close but not exact for every
  model). Add a `Model` field (DMG, MGB) to select the table.
- **Done when:** the three tests pass for the DMG model and are in `accuracy.txt`.

### F6. Optional user-supplied boot ROM
- **Why:** shows the Nintendo logo scroll and gives exact power-on timing for users who own a boot ROM dump.
- **Where:** `bus.cpp` (map 0x0000–0x00FF until 0xFF50 is written), `AppSettings`, Settings › Emulation.
- **Approach:** the user selects a 256-byte file; check the size and SHA-256 against the known DMG/MGB hashes and
  refuse anything else. Never ship or download one.
- **Done when:** with a boot ROM the logo scrolls and the game starts; without one, behaviour is unchanged.

### F7. Remaining CPU/interrupt timing (di_timing, halt_ime*_timing, intr_timing, rapid_toggle)
- **Where:** `cpu.cpp` (interrupt dispatch, HALT exit), `io.cpp` (timer reload/IF edge on rapid TAC toggles).
- **Approach:** dispatch takes 5 M-cycles and must sample IF/IE at a specific cycle; HALT exit with IME=0 adds
  one cycle; `rapid_toggle` needs the TAC-change falling-edge glitch for every TAC transition. Write a unit test
  reproducing each case before changing code.
- **Done when:** each listed test passes without any other regressions.

### F8. MBC1 multicart and more mappers (MBC1M, MBC6, MBC7, HuC1, HuC3, MMM01)
- **Where:** `cartridge.cpp`; MBC1M detection by checking for the Nintendo logo at 0x40104 in 1 MB carts.
- **Done when:** `mbc1/multicart_rom_8Mb` passes; each mapper has unit tests with synthetic ROMs from `helpers.h`.

### F9. Gamepad support
- **Why:** most players want a controller.
- **Where:** `src/app/Gamepad.{h,cpp}` (new). Qt 6 has no gamepad module, so use XInput on Windows
  (`XInputGetState`, polled every frame) behind an interface; SDL3 as an optional CMake dependency for other platforms.
- **Done when:** a controller works on Windows with remappable buttons in Settings › Controls; no new hard
  dependency on Linux CI.

### F10. Link cable over the network
- **Why:** trading and versus play.
- **Where:** `io.cpp` (Serial with an external clock interface), `src/app/LinkSession.{h,cpp}`.
- **Approach:** lockstep over TCP on the LAN: exchange one byte per transfer with the remote emulator and pause
  emulation until the other side answers. Opt-in only, bound to a user-chosen port, with an explicit "Host / Join"
  dialog. The app stays network-free unless this is turned on.
- **Done when:** two local instances can complete Tetris 2-player; unit test with a loopback serial pair.

## P3

### F11. Debugger upgrades
- Conditional breakpoints (`A == 0x12 && [FF44] >= 0x90`): a tiny expression parser in `src/core/expr.{h,cpp}`
  with unit tests; no `eval`.
- Labels from `.sym` files (RGBDS/no$gmb format), shown in disassembly; bounded file size.
- Call stack view built from CALL/RET tracking; memory search and cheat finder; trace logger that writes the
  Gameboy Doctor format to compare against reference logs (`--trace` in the CLI).
- Done when each is unit-tested and visible on the Debugger page without crowding it at 960×640.

### F12. Cheats (Game Genie and GameShark)
- **Where:** `src/core/cheats.{h,cpp}` (ROM patch for Game Genie, RAM write per frame for GameShark), Play page sheet.
- **Done when:** codes parse with validation, can be toggled per game, and are saved next to the battery save.

### F13. Shaders and display options
- LCD grid, ghosting (frame blending) and scale filters through a `QOpenGLWidget` or `QRhi` path, plus integer
  scaling and a fullscreen mode (`F11`). Keep the current CPU path as the fallback.

### F14. Lua scripting
- Sandboxed Lua 5.4 (no `io`/`os`/`require`), with an API to read and write memory, register frame callbacks and draw
  text overlays. Scripts are only loaded from a file the user picks. Instruction count limit per frame.

### F15. Audio recording and movie (input) recording
- WAV export of the mixed output and per channel from the Audio page; input movies (`.pbm`: header with ROM CRC,
  then one joypad byte per frame) for deterministic replays and regression tests.

### F16. Packaging
- MSIX or Inno Setup installer with file association for `.gb`; winget manifest; code signing in the release
  workflow when a certificate secret is present.

---

## Done
- 0.1.0: DMG core (CPU, timer, PPU, APU, MBC1/2/3/5), debugger, video and audio views, save states, rewind,
  fast-forward, Material You theming, CLI, accuracy tests in CI.
