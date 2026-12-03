#include "platform/input.h"
#include <algorithm>
#include <cmath>

namespace utww {

namespace {
constexpr float kTouchLookScale = 1.25f; // touch drag pixels -> mouse pixels
constexpr float kPadLookSpeed = 900.f;   // right stick full tilt, pixels/s
} // namespace

void Input::setWindow(SDL_Window* window) {
  window_ = window;
#ifdef __ANDROID__
  touch_.visible = true;
#else
  setCaptured(true);
#endif
  layoutTouch();
}

void Input::setCaptured(bool on) {
  if (window_) SDL_SetWindowRelativeMouseMode(window_, on);
  captured_ = on;
}

void Input::layoutTouch() {
  int w = 1, h = 1;
  if (window_) SDL_GetWindowSizeInPixels(window_, &w, &h);
  winW_ = float(std::max(w, 1));
  winH_ = float(std::max(h, 1));
  float u = std::min(winW_, winH_);
  touch_.stickRadius = 0.13f * u;
  touch_.jumpRadius = 0.085f * u;
  touch_.jumpX = winW_ - 0.08f * u - touch_.jumpRadius;
  touch_.jumpY = winH_ - 0.12f * u - touch_.jumpRadius;
  if (!touch_.stickActive) {
    touch_.stickX = touch_.knobX = 0.07f * u + touch_.stickRadius;
    touch_.stickY = touch_.knobY = winH_ - 0.07f * u - touch_.stickRadius;
  }
}

void Input::updateMove() {
  float x = (keyD_ ? 1.f : 0.f) - (keyA_ ? 1.f : 0.f);
  float y = (keyW_ ? 1.f : 0.f) - (keyS_ ? 1.f : 0.f);
  if (touchMoveX_ != 0.f || touchMoveY_ != 0.f) { x = touchMoveX_; y = touchMoveY_; }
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
}

void Input::update(float dt) {
  layoutTouch();
  bool padJump = false;
  if (pad_) {
    auto axis = [&](SDL_GamepadAxis a) {
      float v = SDL_GetGamepadAxis(pad_, a) / 32767.f;
      return (v > -0.15f && v < 0.15f) ? 0.f : v;
    };
    state_.lookDX += axis(SDL_GAMEPAD_AXIS_RIGHTX) * kPadLookSpeed * dt;
    state_.lookDY += axis(SDL_GAMEPAD_AXIS_RIGHTY) * kPadLookSpeed * dt;
    padJump = SDL_GetGamepadButton(pad_, SDL_GAMEPAD_BUTTON_SOUTH);
  }
  updateMove();
  state_.jump = keySpace_ || touch_.jumpHeld || padJump;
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
        case SDL_SCANCODE_SPACE: keySpace_ = down; break;
        case SDL_SCANCODE_ESCAPE:
          // First Esc frees the mouse; Esc again with the mouse free quits.
          if (down && !e.key.repeat) {
            if (captured_) setCaptured(false);
            else state_.quit = true;
          }
          break;
        case SDL_SCANCODE_AC_BACK: if (down) state_.quit = true; break;
        default: break;
      }
      break;
    }
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
      if (e.button.which != SDL_TOUCH_MOUSEID && !captured_) setCaptured(true);
      break;
    case SDL_EVENT_MOUSE_MOTION:
      if (captured_ && e.motion.which != SDL_TOUCH_MOUSEID) {
        state_.lookDX += e.motion.xrel;
        state_.lookDY += e.motion.yrel;
      }
      break;
    case SDL_EVENT_WINDOW_FOCUS_LOST:
    case SDL_EVENT_DID_ENTER_BACKGROUND:
      // Releases can be lost while unfocused; drop all held input.
      keyW_ = keyA_ = keyS_ = keyD_ = keySpace_ = false;
      hasMoveFinger_ = hasLookFinger_ = hasJumpFinger_ = false;
      touch_.stickActive = touch_.jumpHeld = false;
      touchMoveX_ = touchMoveY_ = 0;
      layoutTouch();
      break;
    case SDL_EVENT_FINGER_DOWN: {
      touch_.visible = true;
      layoutTouch();
      float px = e.tfinger.x * winW_, py = e.tfinger.y * winH_;
      float jdx = px - touch_.jumpX, jdy = py - touch_.jumpY;
      if (!hasJumpFinger_ && std::sqrt(jdx * jdx + jdy * jdy) < touch_.jumpRadius * 1.4f) {
        jumpFinger_ = e.tfinger.fingerID;
        hasJumpFinger_ = true;
        touch_.jumpHeld = true;
      } else if (!hasMoveFinger_ && px < winW_ * 0.45f) {
        // Floating stick: it re-centres under the thumb, kept fully on screen.
        moveFinger_ = e.tfinger.fingerID;
        hasMoveFinger_ = true;
        touch_.stickActive = true;
        float r = touch_.stickRadius;
        touch_.stickX = touch_.knobX = std::clamp(px, r, winW_ - r);
        touch_.stickY = touch_.knobY = std::clamp(py, r, winH_ - r);
      } else if (!hasLookFinger_) {
        lookFinger_ = e.tfinger.fingerID;
        hasLookFinger_ = true;
      }
      break;
    }
    case SDL_EVENT_FINGER_MOTION:
      if (hasMoveFinger_ && e.tfinger.fingerID == moveFinger_) {
        float dx = e.tfinger.x * winW_ - touch_.stickX;
        float dy = e.tfinger.y * winH_ - touch_.stickY;
        float len = std::sqrt(dx * dx + dy * dy), r = touch_.stickRadius;
        if (len > r) { dx *= r / len; dy *= r / len; }
        touch_.knobX = touch_.stickX + dx;
        touch_.knobY = touch_.stickY + dy;
        touchMoveX_ = dx / r;
        touchMoveY_ = -dy / r;
      } else if (hasLookFinger_ && e.tfinger.fingerID == lookFinger_) {
        state_.lookDX += e.tfinger.dx * winW_ * kTouchLookScale;
        state_.lookDY += e.tfinger.dy * winH_ * kTouchLookScale;
      }
      break;
    case SDL_EVENT_FINGER_UP:
    case SDL_EVENT_FINGER_CANCELED:
      if (hasMoveFinger_ && e.tfinger.fingerID == moveFinger_) {
        hasMoveFinger_ = false;
        touch_.stickActive = false;
        touchMoveX_ = touchMoveY_ = 0;
        layoutTouch();
      } else if (hasLookFinger_ && e.tfinger.fingerID == lookFinger_) {
        hasLookFinger_ = false;
      } else if (hasJumpFinger_ && e.tfinger.fingerID == jumpFinger_) {
        hasJumpFinger_ = false;
        touch_.jumpHeld = false;
      }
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
    default: break;
  }
}

} // namespace utww
