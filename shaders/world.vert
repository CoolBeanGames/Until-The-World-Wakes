#version 450

layout(push_constant) uniform Push { mat4 viewProj; } pc;

layout(location = 0) in vec3 inPos;
layout(location = 1) in vec2 inUV;
layout(location = 2) in uint inLayer;
layout(location = 3) in uvec4 inFaceLight; // x: face id, y: light 0-255, zw: reserved

layout(location = 0) out vec2 vUV;
layout(location = 1) flat out uint vLayer;
layout(location = 2) out float vLight;

void main() {
  vUV = inUV;
  vLayer = inLayer;
  vLight = float(inFaceLight.y) / 255.0;
  gl_Position = pc.viewProj * vec4(inPos, 1.0);
}
