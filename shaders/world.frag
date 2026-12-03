#version 450

layout(set = 0, binding = 0) uniform sampler2DArray blockTextures;

layout(location = 0) in vec2 vUV;
layout(location = 1) flat in uint vLayer;
layout(location = 2) in float vLight;

layout(location = 0) out vec4 outColor;

void main() {
  vec4 albedo = texture(blockTextures, vec3(vUV, float(vLayer)));
  outColor = vec4(albedo.rgb * vLight, 1.0);
}
