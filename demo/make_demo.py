"""Build demo/pixelboy-demo.gb, a small original homebrew ROM (MIT) used for screenshots and smoke tests.

It scrolls a checkerboard, bounces a ball sprite with a blip on every bounce, and shows a title bar in the window
layer. No boot logo is included, so the ROM runs in emulators that skip the boot ROM (like pixelboy) but not on
real hardware. Run: python demo/make_demo.py
"""
from pathlib import Path

GLYPHS = {
    " ": ["     "] * 7,
    "P": ["XXXX ", "X   X", "X   X", "XXXX ", "X    ", "X    ", "X    "],
    "I": [" XXX ", "  X  ", "  X  ", "  X  ", "  X  ", "  X  ", " XXX "],
    "X": ["X   X", "X   X", " X X ", "  X  ", " X X ", "X   X", "X   X"],
    "E": ["XXXXX", "X    ", "X    ", "XXXX ", "X    ", "X    ", "XXXXX"],
    "L": ["X    ", "X    ", "X    ", "X    ", "X    ", "X    ", "XXXXX"],
    "B": ["XXXX ", "X   X", "X   X", "XXXX ", "X   X", "X   X", "XXXX "],
    "O": [" XXX ", "X   X", "X   X", "X   X", "X   X", "X   X", " XXX "],
    "Y": ["X   X", "X   X", " X X ", "  X  ", "  X  ", "  X  ", "  X  "],
    "H": ["X   X", "X   X", "X   X", "XXXXX", "X   X", "X   X", "X   X"],
    "M": ["X   X", "XX XX", "X X X", "X   X", "X   X", "X   X", "X   X"],
    "R": ["XXXX ", "X   X", "X   X", "XXXX ", "X X  ", "X  X ", "X   X"],
    "W": ["X   X", "X   X", "X   X", "X X X", "X X X", "XX XX", "X   X"],
    "D": ["XXXX ", "X   X", "X   X", "X   X", "X   X", "X   X", "XXXX "],
    "-": ["     ", "     ", "     ", "XXXXX", "     ", "     ", "     "],
}


def tile(rows):
    """rows: 8 strings of 8 chars with colour digits 0-3."""
    out = bytearray()
    for row in rows:
        lo = hi = 0
        for x, c in enumerate(row):
            v = int(c)
            lo |= (v & 1) << (7 - x)
            hi |= ((v >> 1) & 1) << (7 - x)
        out += bytes([lo, hi])
    return out


def glyph_tile(ch):
    rows = ["3" * 8]
    for r in GLYPHS[ch]:
        rows.append("3" + "".join("0" if c == "X" else "3" for c in r) + "33")
    return tile(rows)


def ball_tiles():
    size = 16
    grid = [["0"] * size for _ in range(size)]
    for y in range(size):
        for x in range(size):
            dx, dy = x - 7.5, y - 7.5
            d = (dx * dx + dy * dy) ** 0.5
            if d <= 7.6:
                grid[y][x] = "1" if d < 4.2 and dx < 1 and dy < 1 else ("2" if d < 6.4 else "3")
            if 2.5 < x < 6 and 2.5 < y < 6:
                grid[y][x] = "1"
    parts = []
    for ty in (0, 8):
        for tx in (0, 8):
            parts.append(tile(["".join(grid[ty + y][tx:tx + 8]) for y in range(8)]))
    return parts


class Asm:
    def __init__(self, origin):
        self.origin = origin
        self.code = bytearray()
        self.labels = {}
        self.fix = []

    @property
    def pc(self):
        return self.origin + len(self.code)

    def label(self, name):
        self.labels[name] = self.pc

    def b(self, *data):
        self.code += bytes(data)

    def jr(self, opcode, name):
        self.b(opcode, 0)
        self.fix.append(("rel", len(self.code) - 1, name))

    def abs16(self, opcode, name):
        self.b(opcode, 0, 0)
        self.fix.append(("abs", len(self.code) - 2, name))

    def ld16(self, opcode, name):
        self.abs16(opcode, name)

    def resolve(self):
        for kind, at, name in self.fix:
            target = self.labels[name]
            if kind == "rel":
                off = target - (self.origin + at + 1)
                assert -128 <= off <= 127, name
                self.code[at] = off & 0xFF
            else:
                self.code[at] = target & 0xFF
                self.code[at + 1] = target >> 8


def build():
    tiles = bytearray()
    tiles += tile(["00000000"] * 8)
    tiles += tile(["11111111"] * 8)
    tiles += tile(["00000000", "00000000", "00022000", "00222200", "00222200", "00022000", "00000000", "00000000"])
    tiles += tile(["33333333"] * 8)
    ball = ball_tiles()
    for t in ball:
        tiles += t
    text_chars = sorted(GLYPHS)
    font_base = len(tiles) // 16
    for ch in text_chars:
        tiles += glyph_tile(ch)
    char_tile = {ch: font_base + i for i, ch in enumerate(text_chars)}

    bgmap = bytearray()
    for y in range(32):
        for x in range(32):
            bgmap.append(1 if ((x // 2) + (y // 2)) % 2 == 0 else 2)

    winmap = bytearray([3] * 1024)

    def put(row, text):
        start = (20 - len(text)) // 2
        for i, ch in enumerate(text):
            winmap[row * 32 + start + i] = char_tile[ch]

    put(1, "PIXELBOY")
    put(2, "HOMEBREW DEMO")

    a = Asm(0x150)
    a.b(0xF3, 0x31, 0xFE, 0xFF)
    a.label("wait_vb")
    a.b(0xF0, 0x44, 0xFE, 0x90)
    a.jr(0x38, "wait_vb")
    a.b(0xAF, 0xE0, 0x40)
    for dest, src, size in ((0x8000, "tiles", len(tiles)), (0x9800, "bgmap", 1024), (0x9C00, "winmap", 1024)):
        a.b(0x21, dest & 0xFF, dest >> 8)
        a.ld16(0x11, src)
        a.b(0x01, size & 0xFF, size >> 8)
        a.abs16(0xCD, "copy")
    a.b(0x21, 0x00, 0xFE, 0x06, 0xA0, 0xAF)
    a.label("clr")
    a.b(0x22, 0x05)
    a.jr(0x20, "clr")
    for i, t in enumerate((4, 5, 6, 7)):
        a.b(0x3E, t, 0xEA, 0x02 + i * 4, 0xFE)
    for addr, value in ((0xC000, 0x40), (0xC001, 0x30), (0xC002, 0x01), (0xC003, 0x01), (0xC004, 0x00)):
        a.b(0x3E, value, 0xEA, addr & 0xFF, addr >> 8)
    for reg, value in ((0x47, 0xE4), (0x48, 0xE4), (0x4A, 112), (0x4B, 7), (0x26, 0x80), (0x24, 0x77), (0x25, 0xFF), (0x40, 0xF3), (0xFF, 0x01)):
        a.b(0x3E, value, 0xE0, reg)
    a.b(0xAF, 0xE0, 0x0F, 0xFB)

    a.label("main")
    a.b(0x76, 0x00)
    a.b(0xF0, 0x43, 0x3C, 0xE0, 0x43)
    a.b(0xFA, 0x04, 0xC0, 0x3C, 0xEA, 0x04, 0xC0, 0xE6, 0x01)
    a.jr(0x20, "noscy")
    a.b(0xF0, 0x42, 0x3C, 0xE0, 0x42)
    a.label("noscy")
    for pos, vel, limit, name in ((0x00, 0x02, 144, "x"), (0x01, 0x03, 96, "y")):
        a.b(0xFA, pos, 0xC0, 0x47)
        a.b(0x21, vel, 0xC0, 0x86)
        a.b(0xEA, pos, 0xC0, 0xFE, limit)
        a.jr(0x38, name + "ok")
        a.b(0x7E, 0x2F, 0x3C, 0x77)
        a.b(0x78, 0x86, 0xEA, pos, 0xC0)
        a.abs16(0xCD, "blip")
        a.label(name + "ok")
    a.b(0xFA, 0x01, 0xC0, 0xC6, 0x10, 0xEA, 0x00, 0xFE, 0xEA, 0x04, 0xFE, 0xC6, 0x08, 0xEA, 0x08, 0xFE, 0xEA, 0x0C, 0xFE)
    a.b(0xFA, 0x00, 0xC0, 0xC6, 0x08, 0xEA, 0x01, 0xFE, 0xEA, 0x09, 0xFE, 0xC6, 0x08, 0xEA, 0x05, 0xFE, 0xEA, 0x0D, 0xFE)
    a.abs16(0xC3, "main")

    a.label("blip")
    a.b(0x3E, 0x00, 0xE0, 0x10, 0x3E, 0x80, 0xE0, 0x11, 0x3E, 0xF2, 0xE0, 0x12)
    a.b(0xFA, 0x04, 0xC0, 0xF6, 0x80, 0xE0, 0x13, 0x3E, 0x86, 0xE0, 0x14, 0xC9)

    a.label("copy")
    a.b(0x1A, 0x22, 0x13, 0x0B, 0x78, 0xB1)
    a.jr(0x20, "copy")
    a.b(0xC9)

    a.label("tiles")
    a.code += tiles
    a.label("bgmap")
    a.code += bgmap
    a.label("winmap")
    a.code += winmap
    a.resolve()

    rom = bytearray(32 * 1024)
    rom[0x40] = 0xD9
    rom[0x100:0x104] = bytes([0x00, 0xC3, 0x50, 0x01])
    title = b"PIXELBOY DEMO"
    rom[0x134:0x134 + len(title)] = title
    rom[0x147] = 0x00
    rom[0x148] = 0x00
    rom[0x149] = 0x00
    rom[0x14B] = 0x00
    rom[0x150:0x150 + len(a.code)] = a.code
    checksum = 0
    for i in range(0x134, 0x14D):
        checksum = (checksum - rom[i] - 1) & 0xFF
    rom[0x14D] = checksum
    total = sum(rom) - rom[0x14E] - rom[0x14F]
    rom[0x14E] = (total >> 8) & 0xFF
    rom[0x14F] = total & 0xFF
    return bytes(rom)


if __name__ == "__main__":
    out = Path(__file__).with_name("pixelboy-demo.gb")
    out.write_bytes(build())
    print(f"Wrote {out} ({out.stat().st_size} bytes)")
