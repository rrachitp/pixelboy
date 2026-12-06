#include "png.h"

#include <array>
#include <fstream>

namespace pb {

namespace {
std::uint32_t crc(const std::uint8_t* data, std::size_t size, std::uint32_t c = 0xFFFFFFFFU) {
    for (std::size_t i = 0; i < size; ++i) {
        c ^= data[i];
        for (int k = 0; k < 8; ++k) c = (c >> 1) ^ (0xEDB88320U & (0U - (c & 1U)));
    }
    return c;
}

void be32(std::vector<std::uint8_t>& out, std::uint32_t v) {
    for (int s = 24; s >= 0; s -= 8) out.push_back(static_cast<std::uint8_t>(v >> s));
}

void chunk(std::vector<std::uint8_t>& out, const char* type, const std::vector<std::uint8_t>& data) {
    be32(out, static_cast<std::uint32_t>(data.size()));
    const auto start = out.size();
    out.insert(out.end(), type, type + 4);
    out.insert(out.end(), data.begin(), data.end());
    be32(out, ~crc(out.data() + start, out.size() - start));
}
}  // namespace

std::vector<std::uint8_t> encodePng(const Ppu::Frame& frame) {
    static constexpr std::array<std::uint8_t, 4> Shades = {0xE0, 0xA8, 0x60, 0x18};
    std::vector<std::uint8_t> raw;
    raw.reserve((Ppu::Width + 1) * Ppu::Height);
    for (int y = 0; y < Ppu::Height; ++y) {
        raw.push_back(0);
        for (int x = 0; x < Ppu::Width; ++x) {
            const int index = y * Ppu::Width + x;
            raw.push_back(Shades[frame[static_cast<std::size_t>(index)] & 3U]);
        }
    }
    std::vector<std::uint8_t> z = {0x78, 0x01};
    std::size_t pos = 0;
    while (pos < raw.size()) {
        const auto len = std::min<std::size_t>(65535, raw.size() - pos);
        z.push_back(pos + len == raw.size() ? 1 : 0);
        z.push_back(static_cast<std::uint8_t>(len & 0xFF));
        z.push_back(static_cast<std::uint8_t>(len >> 8));
        z.push_back(static_cast<std::uint8_t>(~len & 0xFF));
        z.push_back(static_cast<std::uint8_t>((~len >> 8) & 0xFF));
        z.insert(z.end(), raw.begin() + static_cast<std::ptrdiff_t>(pos), raw.begin() + static_cast<std::ptrdiff_t>(pos + len));
        pos += len;
    }
    std::uint32_t a = 1, b = 0;
    for (auto v : raw) {
        a = (a + v) % 65521;
        b = (b + a) % 65521;
    }
    be32(z, (b << 16) | a);

    std::vector<std::uint8_t> out = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
    std::vector<std::uint8_t> header;
    be32(header, Ppu::Width);
    be32(header, Ppu::Height);
    header.insert(header.end(), {8, 0, 0, 0, 0});
    chunk(out, "IHDR", header);
    chunk(out, "IDAT", z);
    chunk(out, "IEND", {});
    return out;
}

bool writePng(const std::string& path, const Ppu::Frame& frame) {
    const auto data = encodePng(frame);
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
    return static_cast<bool>(out);
}

}  // namespace pb
