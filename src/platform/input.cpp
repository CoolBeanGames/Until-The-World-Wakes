#include "platform/input.h"

namespace utww {

void Input::updateMove() {
  float x = (keyD_ ? 1.f : 0.f) - (keyA_ ? 1.f : 0.f);
  float y = (keyW_ ? 1.f : 0.f) - (keyS_ ? 1.f : 0.f);
  if (pad_) {
    auto axis = [&](SDL_GamepadAxis a) {
      float v = SDL_GetGamepadAxis(pad_, a) / 32767.f;
      return (v > -0.15f && v < 0.15f) ? 0.f : v;
    };
    float px = axis(SDL_GAMEPAD_AXIS_LEFTX);
    float py = -axis(SDL_GAMEPAD_AXIS_LEFTY);
    if (px != 0.f || py != 0.f) { x = px; y = py; }
  }
  state_.moveX = x;
  state_.moveY = y;
}

void Input::beginFrame() {
  state_.lookDX = state_.lookDY = 0;
  state_.jump = false;
}

void Input::handleEvent(const SDL_Event& e) {
  switch (e.type) {
    case SDL_EVENT_QUIT: state_.quit = true; break;
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP: {
      bool down = e.type == SDL_EVENT_KEY_DOWN;
      switch (e.key.scancode) {
        case SDL_SCANCODE_W: keyW_ = down; break;
        case SDL_SCANCODE_A: keyA_ = down; break;
        case SDL_SCANCODE_S: keyS_ = down; break;
        case SDL_SCANCODE_D: keyD_ = down; break;
        case SDL_SCANCODE_SPACE: if (down) state_.jump = true; break;
        case SDL_SCANCODE_ESCAPE: if (down) state_.quit = true; break;
        default: break;
      }
      break;
    }
    case SDL_EVENT_MOUSE_MOTION:
      state_.lookDX += e.motion.xrel;
      state_.lookDY += e.motion.yrel;
      break;
    case SDL_EVENT_FINGER_MOTION:
      // Touch look: drag anywhere. Virtual sticks/buttons come with the UI layer.
      state_.lookDX += e.tfinger.dx * 1000.f;
      state_.lookDY += e.tfinger.dy * 1000.f;
      break;
    case SDL_EVENT_GAMEPAD_ADDED:
      if (!pad_) pad_ = SDL_OpenGamepad(e.gdevice.which);
      break;
    case SDL_EVENT_GAMEPAD_REMOVED:
      if (pad_ && SDL_GetGamepadID(pad_) == e.gdevice.which) {
        SDL_CloseGamepad(pad_);
        pad_ = nullptr;
      }
      break;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
      if (e.gbutton.button == SDL_GAMEPAD_BUTTON_SOUTH) state_.jump = true;
      break;
    default: break;
  }
  updateMove();
}

} // namespace utww