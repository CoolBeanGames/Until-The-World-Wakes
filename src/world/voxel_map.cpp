#include "world/voxel_map.h"

namespace utww {

void VoxelMap::fill(int x0, int y0, int z0, int x1, int y1, int z1, Block b) {
  for (int y = y0; y <= y1; ++y)
    for (int z = z0; z <= z1; ++z)
      for (int x = x0; x <= x1; ++x) set(x, y, z, b);
}

// Hand-placed test area. Ground surface is y=6 (grass at y=5). The tall stone
// tower in the middle is visible from everywhere; north (-Z) is the spawn side.
void VoxelMap::buildTestLevel() {
  const int X = kSizeX - 1, Z = kSizeZ - 1;
  fill(0, 0, 0, X, 2, Z, Block::Stone);
  fill(0, 3, 0, X, 4, Z, Block::Dirt);
  fill(0, 5, 0, X, 5, Z, Block::Grass);

  // Boundary wall, three blocks high so it can't be jumped.
  fill(0, 6, 0, X, 8, 0, Block::Stone);
  fill(0, 6, Z, X, 8, Z, Block::Stone);
  fill(0, 6, 0, 0, 8, Z, Block::Stone);
  fill(X, 6, 0, X, 8, Z, Block::Stone);

  // Central tower with ore bands.
  fill(22, 6, 26, 25, 15, 29, Block::Stone);
  fill(22, 9, 26, 25, 9, 29, Block::Ore);
  fill(22, 13, 26, 25, 13, 29, Block::Ore);
  fill(23, 6, 26, 24, 7, 26, Block::Air); // doorway facing spawn
  fill(23, 6, 27, 24, 7, 28, Block::Air);

  // Colonnade of stone pillars at different heights.
  for (int i = 0; i < 5; ++i) fill(6 + i * 4, 6, 14, 6 + i * 4, 6 + i, 14, Block::Stone);

  // Plateau reached by a three-step grass staircase.
  fill(6, 6, 30, 14, 7, 40, Block::Dirt);
  fill(6, 8, 30, 14, 8, 40, Block::Grass);
  for (int s = 0; s < 3; ++s) {
    int x = 17 - s;
    if (s > 0) fill(x, 6, 33, x, 5 + s, 35, Block::Dirt);
    fill(x, 6 + s, 33, x, 6 + s, 35, Block::Grass);
  }

  // Bare dirt mound and an exposed ore outcrop.
  fill(26, 6, 12, 28, 6, 14, Block::Dirt);
  fill(34, 6, 10, 38, 8, 12, Block::Stone);
  set(35, 7, 10, Block::Ore);
  set(37, 6, 10, Block::Ore);
  set(36, 8, 11, Block::Ore);
  set(38, 7, 11, Block::Ore);

  // Sand beach with a two-deep pit (one sand step to climb out) and a pyramid.
  fill(30, 4, 30, 44, 5, 44, Block::Sand);
  fill(34, 4, 34, 40, 5, 40, Block::Air);
  set(37, 4, 34, Block::Sand);
  fill(38, 6, 20, 42, 6, 24, Block::Sand);
  fill(39, 7, 21, 41, 7, 23, Block::Sand);
  set(40, 8, 22, Block::Sand);

  spawn_ = {24.5f, 6.f, 6.5f};
  spawnYaw_ = 0; // facing +Z, toward the tower
}

} // namespace utww
