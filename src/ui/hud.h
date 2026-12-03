#pragma once
#include <cstdint>
#include <vector>

namespace utww {

struct TouchControls;

// 2D overlay vertex in clip space. uv spans -1..1 across round shapes (the
// fragment shader cuts a disc) and is 0 for plain rectangles.
struct OverlayVertex {
  float pos[2];
  float uv[2];
  uint8_t color[4];
};

// Crosshair plus, when visible, the touch stick and jump button.
void buildHud(const TouchControls& touch, float width, float height, std::vector<OverlayVertex>& out);

} // namespace utww
