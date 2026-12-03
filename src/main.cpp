#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <string>

#include "platform/input.h"
#include "render/vulkan_context.h"

int main(int, char**) {
  if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD | SDL_INIT_EVENTS)) {
    SDL_Log("SDL_Init failed: %s", SDL_GetError());
    return 1;
  }
  SDL_Window* window = SDL_CreateWindow("Until The World Wakes", 1280, 720,
                                        SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE);
  if (!window) {
    SDL_Log("Window failed: %s", SDL_GetError());
    return 1;
  }

  utww::VulkanContext vk;
  if (!vk.init(window)) return 1;
  SDL_Log("GPU: %s (Vulkan %u.%u)", vk.deviceName().c_str(),
          VK_API_VERSION_MAJOR(vk.apiVersion()), VK_API_VERSION_MINOR(vk.apiVersion()));
  SDL_SetWindowTitle(window, ("Until The World Wakes - " + vk.deviceName()).c_str());

  utww::Input input;
  while (!input.state().quit) {
    input.beginFrame();
    SDL_Event e;
    while (SDL_PollEvent(&e)) input.handleEvent(e);
    SDL_Delay(16);
  }

  vk.shutdown();
  SDL_DestroyWindow(window);
  SDL_Quit();
  return 0;
}