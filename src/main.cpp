#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <cmath>
#include <string>
#include <vector>

#include "core/assets.h"
#include "core/math.h"
#include "game/player.h"
#include "platform/input.h"
#include "render/block_textures.h"
#include "render/renderer.h"
#include "render/vulkan_context.h"
#include "ui/hud.h"
#include "world/mesher.h"
#include "world/voxel_map.h"

namespace {

#ifdef __ANDROID__
constexpr const char* kControls =
    "Controls: left thumb = move stick, drag right side = look, round button = jump";
#else
constexpr const char* kControls =
    "Controls: WASD move, mouse look, Space jump, Esc frees mouse (Esc again quits), click to recapture";
#endif

float srgbToLinear(float c) {
  return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f);
}

float envSeconds(const char* name) {
  const char* v = SDL_getenv(name);
  return v ? float(SDL_atof(v)) : 0.f;
}

} // namespace

int main(int, char**) {
  SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
  SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");
  if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD | SDL_INIT_EVENTS)) {
    SDL_Log("SDL_Init failed: %s", SDL_GetError());
    return 1;
  }
  SDL_Window* window = SDL_CreateWindow("Until The World Wakes", 1280, 720,
                                        SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
  if (!window) {
    SDL_Log("Window failed: %s", SDL_GetError());
    return 1;
  }

  utww::VulkanContext vk;
  if (!vk.init(window)) {
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Until The World Wakes",
                             "Vulkan initialisation failed. A Vulkan 1.1 capable GPU and driver are required.", window);
    return 1;
  }
  SDL_Log("GPU: %s (Vulkan %u.%u)", vk.deviceName().c_str(),
          VK_API_VERSION_MAJOR(vk.apiVersion()), VK_API_VERSION_MINOR(vk.apiVersion()));
#ifndef __ANDROID__
  SDL_SetWindowTitle(window, ("Until The World Wakes - WASD/mouse/Space, Esc frees mouse - " + vk.deviceName()).c_str());
#endif

  utww::BlockTextureSet textures = utww::loadBlockTextures();
  if (!textures.problems.empty()) {
    std::string msg = "Some block textures could not be used (shown as magenta checkers):";
    for (auto& p : textures.problems) msg += "\n- " + p;
    utww::reportAssetProblem(msg, false);
  }
  utww::VoxelMap map;
  map.buildTestLevel();
  utww::MeshData mesh = utww::buildMesh(map);
  SDL_Log("Level mesh: %zu faces, %zu vertices", mesh.indices.size() / 6, mesh.vertices.size());

  utww::Renderer renderer;
  std::string error;
  if (!renderer.init(vk, textures, mesh, error)) {
    utww::reportAssetProblem(error, true);
    renderer.shutdown();
    vk.shutdown();
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 1;
  }

  utww::Player player;
  player.spawn(map.spawnPoint(), map.spawnYaw());
  // UTWW_SPAWN="x,y,z,yawDeg,pitchDeg" overrides the start view (test captures).
  if (const char* s = SDL_getenv("UTWW_SPAWN")) {
    float x, y, z, yaw, pitch;
    if (SDL_sscanf(s, "%f,%f,%f,%f,%f", &x, &y, &z, &yaw, &pitch) == 5)
      player.spawn({x, y, z}, yaw * SDL_PI_F / 180.f, pitch * SDL_PI_F / 180.f);
  }
  utww::Input input;
  input.setWindow(window);
  if (SDL_getenv("UTWW_SHOW_TOUCH")) input.setTouchVisible(true);
  SDL_Log("%s", kControls);

  const float skySrgb[3] = {0.55f, 0.72f, 0.90f};
  float sky[4] = {skySrgb[0], skySrgb[1], skySrgb[2], 1.f};
  if (vk.srgbSwapchain())
    for (int i = 0; i < 3; ++i) sky[i] = srgbToLinear(skySrgb[i]);

  // Smoke-test hooks: UTWW_AUTOQUIT=<s> exits after s seconds, UTWW_AUTOWALK=<s>
  // walks forward for s seconds and logs the position.
  const float autoQuit = envSeconds("UTWW_AUTOQUIT"), autoWalk = envSeconds("UTWW_AUTOWALK");

  std::vector<utww::OverlayVertex> hud;
  bool background = false;
  Uint64 last = SDL_GetTicksNS(), start = last, statsStart = last;
  uint32_t frames = 0;
  float nextPosLog = 1.f;
  while (!input.state().quit) {
    input.beginFrame();
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
      input.handleEvent(e);
      switch (e.type) {
        case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
        case SDL_EVENT_WINDOW_RESIZED:
          vk.requestSwapchainRebuild();
          break;
        case SDL_EVENT_WILL_ENTER_BACKGROUND:
          background = true;
          break;
        case SDL_EVENT_DID_ENTER_BACKGROUND:
          background = true;
          vk.releaseSurface();
          SDL_Log("Entered background, surface released");
          break;
        case SDL_EVENT_DID_ENTER_FOREGROUND:
          background = false;
          SDL_Log("Entered foreground");
          break;
        default: break;
      }
    }
    if (input.state().quit) break;

    Uint64 now = SDL_GetTicksNS();
    float dt = SDL_min(float(double(now - last) / 1e9), 0.1f);
    float elapsed = float(double(now - start) / 1e9);
    last = now;
    if (autoQuit > 0 && elapsed > autoQuit) break;
    if (background) { SDL_Delay(20); continue; }
    if (!vk.hasSurface() && !vk.restoreSurface()) { SDL_Delay(20); continue; }

    input.update(dt);
    utww::InputState in = input.state();
    if (autoWalk > 0) {
      in.moveY = elapsed < autoWalk ? 1.f : 0.f;
      in.lookDX = in.lookDY = 0;
    }
    player.update(map, in, dt);
    if (autoWalk > 0 && elapsed > nextPosLog) {
      utww::Vec3 p = player.position();
      SDL_Log("t=%.0fs player at (%.2f, %.2f, %.2f)", elapsed, p.x, p.y, p.z);
      nextPosLog += 1.f;
    }

    VkCommandBuffer cmd = vk.beginFrame(sky);
    if (!cmd) { SDL_Delay(20); continue; }
    VkExtent2D ext = vk.extent();
    float aspect = float(ext.width) / float(ext.height);
    utww::Mat4 viewProj = utww::perspective(1.2f, aspect, 0.05f, 200.f) *
                          utww::lookDir(player.eye(), player.forward(), {0, 1, 0});
    utww::buildHud(input.touch(), float(ext.width), float(ext.height), hud);
    renderer.draw(cmd, viewProj, hud);
    vk.endFrame();

    ++frames;
    if (now - statsStart > 5'000'000'000ull) {
      SDL_Log("%.1f fps", frames / (double(now - statsStart) / 1e9));
      frames = 0;
      statsStart = now;
    }
  }

  renderer.shutdown();
  if (vk.validationEnabled()) SDL_Log("Validation errors reported: %u", vk.validationErrors());
  vk.shutdown();
  SDL_DestroyWindow(window);
  SDL_Quit();
  SDL_Log("Clean exit");
  return 0;
}
