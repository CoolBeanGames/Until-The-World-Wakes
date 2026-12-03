#include "game/player.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include "platform/input.h"
#include "world/voxel_map.h"

namespace utww {

namespace {
constexpr float kLookSensitivity = 0.0025f; // radians per pixel
constexpr float kWalkSpeed = 4.5f;
constexpr float kGravity = 25.f;
constexpr float kJumpSpeed = 8.2f; // clears one block
constexpr float kMaxFall = 40.f;
constexpr float kMaxPitch = 1.55f;
constexpr float kEps = 1e-4f;
} // namespace

void Player::spawn(Vec3 feet, float yaw, float pitch) {
  pos_ = spawn_ = feet;
  yaw_ = spawnYaw_ = yaw;
  pitch_ = pitch;
  vel_ = {};
}

Vec3 Player::forward() const {
  float cp = std::cos(pitch_);
  return {std::sin(yaw_) * cp, std::sin(pitch_), std::cos(yaw_) * cp};
}

void Player::update(const VoxelMap& map, const InputState& in, float dt) {
  yaw_ -= in.lookDX * kLookSensitivity;
  pitch_ = std::clamp(pitch_ - in.lookDY * kLookSensitivity, -kMaxPitch, kMaxPitch);

  Vec3 fwd{std::sin(yaw_), 0, std::cos(yaw_)};
  Vec3 right{-std::cos(yaw_), 0, std::sin(yaw_)};
  Vec3 wish = fwd * in.moveY + right * in.moveX;
  float len = std::sqrt(dot(wish, wish));
  if (len > 1.f) wish = wish * (1.f / len);
  vel_.x = wish.x * kWalkSpeed;
  vel_.z = wish.z * kWalkSpeed;
  if (in.jump && onGround_) vel_.y = kJumpSpeed;
  vel_.y = std::max(vel_.y - kGravity * dt, -kMaxFall);

  // Sub-step so no single move crosses more than a fraction of a block.
  float maxMove = std::max({std::fabs(vel_.x), std::fabs(vel_.y), std::fabs(vel_.z)}) * dt;
  int steps = std::max(1, int(std::ceil(maxMove / 0.25f)));
  float h = dt / float(steps);
  onGround_ = false;
  for (int i = 0; i < steps; ++i) {
    if (moveAxis(map, 0, vel_.x * h)) vel_.x = 0;
    if (moveAxis(map, 2, vel_.z * h)) vel_.z = 0;
    float vy = vel_.y;
    if (moveAxis(map, 1, vy * h)) {
      if (vy < 0) onGround_ = true;
      vel_.y = 0;
    }
  }
  if (pos_.y < -8.f) spawn(spawn_, spawnYaw_);
}

// Moves along one axis and pushes back out of any overlapped solid block.
bool Player::moveAxis(const VoxelMap& map, int axis, float delta) {
  if (delta == 0.f) return false;
  pos_[axis] += delta;
  Vec3 lo{pos_.x - kHalfWidth, pos_.y, pos_.z - kHalfWidth};
  Vec3 hi{pos_.x + kHalfWidth, pos_.y + kHeight, pos_.z + kHalfWidth};
  int x0 = int(std::floor(lo.x + kEps)), x1 = int(std::floor(hi.x - kEps));
  int y0 = int(std::floor(lo.y + kEps)), y1 = int(std::floor(hi.y - kEps));
  int z0 = int(std::floor(lo.z + kEps)), z1 = int(std::floor(hi.z - kEps));
  bool hit = false;
  int edge = delta > 0 ? INT32_MAX : INT32_MIN;
  for (int y = y0; y <= y1; ++y)
    for (int z = z0; z <= z1; ++z)
      for (int x = x0; x <= x1; ++x) {
        if (!map.solid(x, y, z)) continue;
        int c = axis == 0 ? x : (axis == 1 ? y : z);
        edge = delta > 0 ? std::min(edge, c) : std::max(edge, c);
        hit = true;
      }
  if (!hit) return false;
  float below = axis == 1 ? 0.f : kHalfWidth;  // box extent on the negative side
  float above = axis == 1 ? kHeight : kHalfWidth;
  pos_[axis] = delta > 0 ? float(edge) - above : float(edge + 1) + below;
  return true;
}

} // namespace utww
