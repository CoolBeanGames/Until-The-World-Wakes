#include "core/assets.h"
#include <SDL3/SDL.h>

namespace utww {

std::string assetPath(const std::string& name) {
#ifdef __ANDROID__
  return name; // SDL_IOFromFile resolves relative paths against APK assets.
#else
  const char* base = SDL_GetBasePath();
  return std::string(base ? base : "") + "assets/" + name;
#endif
}

bool loadAsset(const std::string& name, std::vector<uint8_t>& out, std::string& error) {
  std::string path = assetPath(name);
  size_t size = 0;
  void* data = SDL_LoadFile(path.c_str(), &size);
  if (!data) {
    error = "missing asset '" + path + "': " + SDL_GetError();
    return false;
  }
  auto* bytes = static_cast<uint8_t*>(data);
  out.assign(bytes, bytes + size);
  SDL_free(data);
  return true;
}

bool loadPng(const std::string& name, RgbaImage& out, std::string& error) {
  std::string path = assetPath(name);
  SDL_IOStream* io = SDL_IOFromFile(path.c_str(), "rb");
  if (!io) {
    error = "missing asset '" + path + "': " + SDL_GetError();
    return false;
  }
  SDL_Surface* loaded = SDL_LoadPNG_IO(io, true);
  if (!loaded) {
    error = "bad PNG '" + path + "': " + SDL_GetError();
    return false;
  }
  // ABGR8888 is R,G,B,A in memory order on little-endian targets.
  SDL_Surface* rgba = SDL_ConvertSurface(loaded, SDL_PIXELFORMAT_ABGR8888);
  SDL_DestroySurface(loaded);
  if (!rgba) {
    error = "cannot convert '" + path + "' to RGBA: " + SDL_GetError();
    return false;
  }
  out.width = rgba->w;
  out.height = rgba->h;
  out.pixels.resize(size_t(rgba->w) * rgba->h * 4);
  for (int y = 0; y < rgba->h; ++y)
    SDL_memcpy(out.pixels.data() + size_t(y) * rgba->w * 4,
               static_cast<uint8_t*>(rgba->pixels) + size_t(y) * rgba->pitch, size_t(rgba->w) * 4);
  SDL_DestroySurface(rgba);
  return true;
}

void reportAssetProblem(const std::string& message, bool fatal) {
  static bool shown = false;
  SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Asset problem: %s", message.c_str());
  if (shown && !fatal) return;
  shown = true;
  SDL_ShowSimpleMessageBox(fatal ? SDL_MESSAGEBOX_ERROR : SDL_MESSAGEBOX_WARNING,
                           "Until The World Wakes - asset problem", message.c_str(), nullptr);
}

} // namespace utww
