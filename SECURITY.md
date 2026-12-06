# Security

pixelboy loads ROM files, save files and save states, which may come from untrusted sources. It never opens a
network connection.

Design choices that matter for security:

- **ROM loading is bounded.** Files larger than 8 MB are rejected before reading. The cartridge header is
  validated (ROM size code, RAM size code, cartridge type) and every bank switch is masked to the banks that
  actually exist, so a malformed header cannot cause out-of-range reads.
- **Save states are validated before use.** States start with a magic number and version, carry a CRC32 of the
  ROM they belong to, and are size-limited to 4 MB. Every field is read through a bounds-checked reader; if any
  check fails, the emulator is restored to the exact state it was in before the load.
- **Battery saves are size-checked** against the cartridge's RAM size and written atomically (`QSaveFile`), so a
  crash during a save cannot leave a half-written file.
- **Settings are validated.** Every value read from `pixelboy.ini` is range-checked with a safe default.
- **Serial output is capped** at 64 KB so a ROM cannot grow memory without bound.
- **No code execution from data.** The emulator interprets Game Boy code only; there is no dynamic code
  generation, scripting or plugin loading.
- Compiled with all warnings as errors (`-Wall -Wextra -Wconversion -Wsign-conversion -Werror`; with MSVC, `/W4 /WX` for
  the emulator core, theme and CLI, and `/W4` for the Qt app and tests)
  and checked with clang-tidy's bugprone and static-analyser checks in CI.

Please report vulnerabilities privately through GitHub's "Report a vulnerability" on this repository.
