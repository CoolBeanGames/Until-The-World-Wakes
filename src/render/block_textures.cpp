#include "render/block_textures.h"
#include <SDL3/SDL.h>
#include "core/assets.h"
#include "world/block.h"

namespace utww {

namespace {

constexpr uint32_t kTile = BlockTextureSet::kTileSize;
constexpr int kAtlasW = 64, kAtlasH = 32;

void fillChecker(uint8_t* layer) {
  for (uint32_t y = 0; y < kTile; ++y)
    for (uint32_t x = 0; x < kTile; ++x) {
      bool on = ((x / 4) + (y / 4)) & 1;
      uint8_t* p = layer + (y * kTile + x) * 4;
      p[0] = on ? 255 : 20; p[1] = 0; p[2] = on ? 255 : 20; p[3] = 255;
    }
}

} // namespace

BlockTextureSet loadBlockTextures() {
  BlockTextureSet set;
  set.layers = kBlockMaterials * FaceCount;
  const size_t layerBytes = kTile * kTile * 4;
  std::vector<uint8_t> base(layerBytes * set.layers);

  for (int m = 1; m <= kBlockMaterials; ++m) {
    Block b = Block(m);
    const char* file = blockAtlasFile(b);
    RgbaImage img;
    std::string err;
    bool ok = loadPng(file, img, err);
    if (ok && (img.width != kAtlasW || img.height != kAtlasH)) {
      err = std::string(file) + " is " + std::to_string(img.width) + "x" + std::to_string(img.height) +
            ", expected 64x32 (3x2 grid of 16x16 face tiles plus a padding column)";
      ok = false;
    }
    int translucent = 0;
    for (int f = 0; f < FaceCount; ++f) {
      uint8_t* dst = base.data() + layerBytes * blockLayer(b, Face(f));
      if (!ok) { fillChecker(dst); continue; }
      int ox = kFaceTile[f][0] * kTile, oy = kFaceTile[f][1] * kTile;
      for (uint32_t y = 0; y < kTile; ++y)
        for (uint32_t x = 0; x < kTile; ++x) {
          const uint8_t* src = img.pixels.data() + ((oy + y) * img.width + ox + x) * 4;
          uint8_t* d = dst + (y * kTile + x) * 4;
          d[0] = src[0]; d[1] = src[1]; d[2] = src[2]; d[3] = 255;
          if (src[3] != 255) ++translucent;
        }
    }
    if (!ok) set.problems.push_back(err);
    else if (translucent) set.problems.push_back(std::string(file) + " has " + std::to_string(translucent) +
                                                 " non-opaque pixels in face tiles; drawn as opaque");
    else SDL_Log("Loaded %s", file);
  }

  // Box-filtered mips keep distant faces from shimmering under nearest sampling.
  set.levels.push_back(std::move(base));
  for (uint32_t size = kTile / 2; size >= 1; size /= 2) {
    const auto& prev = set.levels.back();
    uint32_t ps = size * 2;
    std::vector<uint8_t> next(size_t(size) * size * 4 * set.layers);
    for (uint32_t l = 0; l < set.layers; ++l)
      for (uint32_t y = 0; y < size; ++y)
        for (uint32_t x = 0; x < size; ++x)
          for (int c = 0; c < 4; ++c) {
            auto at = [&](uint32_t px, uint32_t py) {
              return uint32_t(prev[((size_t(l) * ps + py) * ps + px) * 4 + c]);
            };
            uint32_t sum = at(2 * x, 2 * y) + at(2 * x + 1, 2 * y) + at(2 * x, 2 * y + 1) +
                           at(2 * x + 1, 2 * y + 1);
            next[((size_t(l) * size + y) * size + x) * 4 + c] = uint8_t((sum + 2) / 4);
          }
    set.levels.push_back(std::move(next));
  }
  return set;
}

} // namespace utww
