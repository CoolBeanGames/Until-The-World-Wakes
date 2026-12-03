#include "world/mesher.h"

namespace utww {

namespace {

struct FaceDef {
  int nx, ny, nz;
  // Corners as offsets within the unit cube, ordered bottom-left,
  // bottom-right, top-right, top-left as seen from outside (counter-clockwise).
  // Side faces keep image-up = world-up; top/bottom have image-up = -Z.
  int corner[4][3];
};

constexpr FaceDef kFaces[FaceCount] = {
    {1, 0, 0, {{1, 0, 1}, {1, 0, 0}, {1, 1, 0}, {1, 1, 1}}},  // PosX
    {-1, 0, 0, {{0, 0, 0}, {0, 0, 1}, {0, 1, 1}, {0, 1, 0}}}, // NegX
    {0, 1, 0, {{0, 1, 1}, {1, 1, 1}, {1, 1, 0}, {0, 1, 0}}},  // PosY
    {0, -1, 0, {{1, 0, 1}, {0, 0, 1}, {0, 0, 0}, {1, 0, 0}}}, // NegY
    {0, 0, 1, {{0, 0, 1}, {1, 0, 1}, {1, 1, 1}, {0, 1, 1}}},  // PosZ
    {0, 0, -1, {{1, 0, 0}, {0, 0, 0}, {0, 1, 0}, {1, 1, 0}}}, // NegZ
};
constexpr float kCornerUV[4][2] = {{0, 1}, {1, 1}, {1, 0}, {0, 0}};

} // namespace

MeshData buildMesh(const VoxelMap& map) {
  MeshData mesh;
  for (int y = 0; y < VoxelMap::kSizeY; ++y)
    for (int z = 0; z < VoxelMap::kSizeZ; ++z)
      for (int x = 0; x < VoxelMap::kSizeX; ++x) {
        Block b = map.get(x, y, z);
        if (b == Block::Air) continue;
        for (int f = 0; f < FaceCount; ++f) {
          const FaceDef& fd = kFaces[f];
          int ax = x + fd.nx, ay = y + fd.ny, az = z + fd.nz;
          if (ay < 0 || map.get(ax, ay, az) != Block::Air) continue;
          uint32_t base = uint32_t(mesh.vertices.size());
          for (int c = 0; c < 4; ++c) {
            BlockVertex v{};
            v.pos[0] = float(x + fd.corner[c][0]);
            v.pos[1] = float(y + fd.corner[c][1]);
            v.pos[2] = float(z + fd.corner[c][2]);
            v.uv[0] = kCornerUV[c][0];
            v.uv[1] = kCornerUV[c][1];
            v.layer = blockLayer(b, Face(f));
            v.face = uint8_t(f);
            v.light = 255;
            mesh.vertices.push_back(v);
          }
          for (uint32_t i : {0u, 1u, 2u, 0u, 2u, 3u}) mesh.indices.push_back(base + i);
        }
      }
  return mesh;
}

} // namespace utww
