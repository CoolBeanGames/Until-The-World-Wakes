#pragma once
#include <vector>
#include "core/math.h"
#include "world/block.h"

namespace utww {

// Small fixed-size voxel volume. One block = one world unit, Y up, block
// (x,y,z) spans [x,x+1) etc.
class VoxelMap {
 public:
  static constexpr int kSizeX = 48, kSizeY = 24, kSizeZ = 48;

  VoxelMap() : blocks_(size_t(kSizeX) * kSizeY * kSizeZ, Block::Air) {}

  Block get(int x, int y, int z) const {
    if (!inside(x, y, z)) return Block::Air;
    return blocks_[index(x, y, z)];
  }
  void set(int x, int y, int z, Block b) {
    if (inside(x, y, z)) blocks_[index(x, y, z)] = b;
  }
  void fill(int x0, int y0, int z0, int x1, int y1, int z1, Block b); // inclusive
  // Out-of-range sideways or below counts as solid so the player stays inside.
  bool solid(int x, int y, int z) const {
    if (y >= kSizeY) return false;
    if (y < 0 || x < 0 || z < 0 || x >= kSizeX || z >= kSizeZ) return true;
    return blocks_[index(x, y, z)] != Block::Air;
  }

  void buildTestLevel();
  Vec3 spawnPoint() const { return spawn_; }
  float spawnYaw() const { return spawnYaw_; }

 private:
  static bool inside(int x, int y, int z) {
    return x >= 0 && y >= 0 && z >= 0 && x < kSizeX && y < kSizeY && z < kSizeZ;
  }
  static size_t index(int x, int y, int z) { return (size_t(y) * kSizeZ + z) * kSizeX + x; }

  std::vector<Block> blocks_;
  Vec3 spawn_{};
  float spawnYaw_ = 0;
};

} // namespace utww
