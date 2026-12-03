#pragma once
#include <cstdint>
#include <vector>
#include "world/voxel_map.h"

namespace utww {

// GPU vertex for block faces. uv is in tile units (0..1 per block face, may
// exceed 1 once faces are merged). light is a placeholder (255 = unlit full
// bright) reserved for vertex lighting/AO later.
struct BlockVertex {
  float pos[3];
  float uv[2];
  uint32_t layer;
  uint8_t face;
  uint8_t light;
  uint8_t reserved[2];
};
static_assert(sizeof(BlockVertex) == 28);

struct MeshData {
  std::vector<BlockVertex> vertices;
  std::vector<uint32_t> indices;
};

// One mesh for the whole map; faces touching another solid block are culled.
MeshData buildMesh(const VoxelMap& map);

} // namespace utww
