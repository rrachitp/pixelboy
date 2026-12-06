#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "ppu.h"

namespace pb {

std::vector<std::uint8_t> encodePng(const Ppu::Frame& frame);
bool writePng(const std::string& path, const Ppu::Frame& frame);

}  // namespace pb
