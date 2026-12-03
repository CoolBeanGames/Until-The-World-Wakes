#pragma once
#include <SDL3/SDL.h>

namespace utww {

// Unified input state fed by keyboard/mouse, touch and gamepad events.
struct InputState {
  float moveX = 0, moveY = 0;   // -1..1, +Y = forward
  float lookDX = 0, lookDY = 0; // accumulated this frame
  bool jump = false;
  bool quit = false;
};

class Input {
 public:
  void handleEvent(const SDL_Event& e);
  void beginFrame();
  const InputState& state() const { return state_; }

 private:
  InputState state_;
  bool keyW_ = false, keyA_ = false, keyS_ = false, keyD_ = false;
  SDL_Gamepad* pad_ = nullptr;
  void updateMove();
};

} // namespace utww