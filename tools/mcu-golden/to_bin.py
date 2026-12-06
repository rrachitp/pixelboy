"""Convert the compressed MCU golden JSON (see generate.mjs) into tests/data/mcu-golden.bin.

Layout (little endian): b"MCUG", u32 role count, then for each role: u8 length + ASCII name,
u32 scheme count, then per scheme: u32 seed, u8 variant index, u8 dark, f64 contrast, u32 colour per role.
"""
import gzip
import json
import struct
import sys

VARIANTS = ["Monochrome", "Neutral", "TonalSpot", "Vibrant", "Expressive", "Fidelity"]


def snake(name: str) -> str:
    return "".join("_" + c.lower() if c.isupper() else c for c in name)


def main(src: str, dst: str) -> None:
    data = json.loads(gzip.open(src).read())
    roles = data["roles"]
    out = bytearray(b"MCUG")
    out += struct.pack("<I", len(roles))
    for role in roles:
        name = snake(role).encode()
        out += struct.pack("<B", len(name)) + name
    out += struct.pack("<I", len(data["schemes"]))
    for seed, variant, dark, contrast, colors in data["schemes"]:
        out += struct.pack("<IBBd", int(seed[1:], 16) | 0xFF000000, VARIANTS.index(variant), 1 if dark else 0, contrast)
        out += b"".join(struct.pack("<I", int(colors[i * 8:i * 8 + 8], 16)) for i in range(len(roles)))
    open(dst, "wb").write(out)


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])
