#pragma once
#include <SDL3/SDL.h>

namespace utww {

// Unified input state fed by keyboard/mouse, touch and gamepad events.
struct InputState {
  float moveX = 0, moveY = 0;   // -1..1, +Y = forward
  float lookDX = 0, lookDY = 0; // pixels-equivalent, accumulated this frame
  bool jump = false;            // held
  bool quit = false;
};

// On-screen touch controls, in window pixels. Drawn by the HUD.
struct TouchControls {
  bool visible = false;
  float stickX = 0, stickY = 0, stickRadius = 0;
  float knobX = 0, knobY = 0;
  bool stickActive = false;
  float jumpX = 0, jumpY = 0, jumpRadius = 0;
  bool jumpHeld = false;
};

class Input {
 public:
  void setWindow(SDL_Window* window);
  void handleEvent(const SDL_Event& e);
  void beginFrame();
  void update(float dt); // per-frame polling (gamepad sticks, touch layout)
  const InputState& state() const { return state_; }
  const TouchControls& touch() const { return touch_; }
  bool mouseCaptured() const { return captured_; }
  void setTouchVisible(bool on) { touch_.visible = on; }

 private:
  void setCaptured(bool on);
  void layoutTouch();
  void updateMove();

  SDL_Window* window_ = nullptr;
  InputState state_;
  TouchControls touch_;
  bool captured_ = false;
  bool keyW_ = false, keyA_ = false, keyS_ = false, keyD_ = false, keySpace_ = false;
  SDL_Gamepad* pad_ = nullptr;
  SDL_FingerID moveFinger_ = 0, lookFinger_ = 0, jumpFinger_ = 0;
  bool hasMoveFinger_ = false, hasLookFinger_ = false, hasJumpFinger_ = false;
  float touchMoveX_ = 0, touchMoveY_ = 0;
  float winW_ = 1, winH_ = 1;
};

} // namespace utww
