#include "ui/hud.h"
#include <algorithm>
#include "platform/input.h"

namespace utww {

namespace {

struct Painter {
  float w, h;
  std::vector<OverlayVertex>& out;

  void quad(float x0, float y0, float x1, float y1, uint32_t rgba, bool round) {
    auto vert = [&](float x, float y, float u, float v) {
      OverlayVertex o{};
      o.pos[0] = x / w * 2.f - 1.f;
      o.pos[1] = y / h * 2.f - 1.f;
      o.uv[0] = round ? u : 0.f;
      o.uv[1] = round ? v : 0.f;
      o.color[0] = uint8_t(rgba >> 24);
      o.color[1] = uint8_t(rgba >> 16);
      o.color[2] = uint8_t(rgba >> 8);
      o.color[3] = uint8_t(rgba);
      out.push_back(o);
    };
    vert(x0, y0, -1, -1); vert(x1, y0, 1, -1); vert(x1, y1, 1, 1);
    vert(x0, y0, -1, -1); vert(x1, y1, 1, 1); vert(x0, y1, -1, 1);
  }
  void disc(float cx, float cy, float r, uint32_t rgba) { quad(cx - r, cy - r, cx + r, cy + r, rgba, true); }
};

} // namespace

void buildHud(const TouchControls& touch, float width, float height, std::vector<OverlayVertex>& out) {
  out.clear();
  Painter p{width, height, out};
  float s = std::max(1.f, std::min(width, height) / 720.f);
  float cx = width * 0.5f, cy = height * 0.5f, len = 10.f * s, th = 1.5f * s;
  p.quad(cx - len - s, cy - th - s, cx + len + s, cy + th + s, 0x00000080, false);
  p.quad(cx - th - s, cy - len - s, cx + th + s, cy + len + s, 0x00000080, false);
  p.quad(cx - len, cy - th, cx + len, cy + th, 0xFFFFFFE0, false);
  p.quad(cx - th, cy - len, cx + th, cy + len, 0xFFFFFFE0, false);

  if (!touch.visible) return;
  p.disc(touch.stickX, touch.stickY, touch.stickRadius, touch.stickActive ? 0xFFFFFF50 : 0xFFFFFF30);
  p.disc(touch.knobX, touch.knobY, touch.stickRadius * 0.45f, touch.stickActive ? 0xFFFFFFC0 : 0xFFFFFF80);
  p.disc(touch.jumpX, touch.jumpY, touch.jumpRadius, touch.jumpHeld ? 0x80D0FFC0 : 0x80D0FF60);
  // Up-arrow-ish mark on the jump button.
  float a = touch.jumpRadius * 0.35f;
  p.quad(touch.jumpX - a * 0.25f, touch.jumpY - a, touch.jumpX + a * 0.25f, touch.jumpY + a, 0xFFFFFFD0, false);
  p.quad(touch.jumpX - a, touch.jumpY - a, touch.jumpX + a, touch.jumpY - a * 0.5f, 0xFFFFFFD0, false);
}

} // namespace utww
