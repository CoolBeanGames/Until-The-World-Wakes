#version 450

layout(location = 0) in vec2 vUV;
layout(location = 1) in vec4 vColor;

layout(location = 0) out vec4 outColor;

void main() {
  // uv is zero for rectangles; round shapes fade out at radius 1.
  float d = length(vUV);
  float a = 1.0 - smoothstep(0.92, 1.0, d);
  outColor = vec4(vColor.rgb, vColor.a * a);
}
