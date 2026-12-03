#pragma once
#include <cstdint>

namespace utww {

enum class Block : uint8_t { Air, Grass, Dirt, Stone, Sand, Ore, Count };

// Face order used by the mesher and texture array layers.
enum Face : uint8_t { PosX, NegX, PosY, NegY, PosZ, NegZ, FaceCount };

constexpr int kBlockMaterials = int(Block::Count) - 1; // excludes Air

// Atlas file per material, relative to the asset root. Each is a 64x32 sheet of
// 16x16 tiles: row 0 top, bottom, left; row 1 right, front, back; column 3 is
// unused padding. Front is -Z, left is -X.
inline const char* blockAtlasFile(Block b) {
  switch (b) {
    case Block::Grass: return "textures/blocks/grass.png";
    case Block::Dirt: return "textures/blocks/dirt.png";
    case Block::Stone: return "textures/blocks/stone.png";
    case Block::Sand: return "textures/blocks/sand.png";
    case Block::Ore: return "textures/blocks/ore.png";
    default: return nullptr;
  }
}

// Tile column/row of each Face in the atlas.
constexpr uint8_t kFaceTile[FaceCount][2] = {
    {0, 1}, // PosX = right
    {2, 0}, // NegX = left
    {0, 0}, // PosY = top
    {1, 0}, // NegY = bottom
    {2, 1}, // PosZ = back
    {1, 1}, // NegZ = front
};

inline uint32_t blockLayer(Block b, Face f) { return uint32_t(int(b) - 1) * FaceCount + f; }

} // namespace utww
