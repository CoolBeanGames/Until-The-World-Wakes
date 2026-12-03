#pragma once
#include "core/math.h"

namespace utww {

class VoxelMap;
struct InputState;

// First-person walker: a 0.6 x 1.8 x 0.6 box with gravity, resolved against
// the voxel grid one axis at a time.
class Player {
 public:
  void spawn(Vec3 feet, float yaw, float pitch = 0);
  void update(const VoxelMap& map, const InputState& in, float dt);
  Vec3 eye() const { return {pos_.x, pos_.y + kEyeHeight, pos_.z}; }
  Vec3 forward() const;
  Vec3 position() const { return pos_; }

 private:
  static constexpr float kHalfWidth = 0.3f, kHeight = 1.8f, kEyeHeight = 1.62f;
  bool moveAxis(const VoxelMap& map, int axis, float delta);

  Vec3 pos_{}, vel_{}, spawn_{};
  float yaw_ = 0, pitch_ = 0, spawnYaw_ = 0;
  bool onGround_ = false;
};

} // namespace utww
