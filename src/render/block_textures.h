#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace utww {

// CPU-side texture array: one 16x16 layer per (material, face), with a full
// mip chain. levels[mip] packs all layers of that mip as RGBA8.
struct BlockTextureSet {
  static constexpr uint32_t kTileSize = 16;
  uint32_t layers = 0;
  std::vector<std::vector<uint8_t>> levels;
  std::vector<std::string> problems;
};

// Loads and validates every block atlas. A missing or malformed atlas is
// replaced by a magenta checker and reported in problems.
BlockTextureSet loadBlockTextures();

} // namespace utww
