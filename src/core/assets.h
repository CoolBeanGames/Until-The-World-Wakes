#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace utww {

// Assets live in one source folder (repo assets/). Windows ships it as
// <exe dir>/assets/, Android packs it as the APK asset root. Names are always
// relative, e.g. "textures/blocks/grass.png".
std::string assetPath(const std::string& name);
bool loadAsset(const std::string& name, std::vector<uint8_t>& out, std::string& error);

struct RgbaImage {
  int width = 0, height = 0;
  std::vector<uint8_t> pixels; // tightly packed RGBA8
};
bool loadPng(const std::string& name, RgbaImage& out, std::string& error);

// Logs and, once per run, shows a message box so problems are visible on
// devices without a console.
void reportAssetProblem(const std::string& message, bool fatal);

} // namespace utww
