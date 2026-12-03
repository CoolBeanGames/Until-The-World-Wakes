#include "render/vulkan_context.h"
#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>
#include <vector>

namespace utww {

bool VulkanContext::init(SDL_Window* window) {
  Uint32 extCount = 0;
  const char* const* exts = SDL_Vulkan_GetInstanceExtensions(&extCount);
  if (!exts) { SDL_Log("Vulkan extensions unavailable: %s", SDL_GetError()); return false; }

  VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
  app.pApplicationName = "Until The World Wakes";
  app.apiVersion = VK_API_VERSION_1_1;
  VkInstanceCreateInfo ci{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
  ci.pApplicationInfo = &app;
  ci.enabledExtensionCount = extCount;
  ci.ppEnabledExtensionNames = exts;
  if (vkCreateInstance(&ci, nullptr, &instance_) != VK_SUCCESS) {
    SDL_Log("vkCreateInstance failed");
    return false;
  }
  if (!SDL_Vulkan_CreateSurface(window, instance_, nullptr, &surface_)) {
    SDL_Log("Surface creation failed: %s", SDL_GetError());
    return false;
  }

  uint32_t n = 0;
  vkEnumeratePhysicalDevices(instance_, &n, nullptr);
  if (n == 0) { SDL_Log("No Vulkan devices"); return false; }
  std::vector<VkPhysicalDevice> devs(n);
  vkEnumeratePhysicalDevices(instance_, &n, devs.data());
  physical_ = devs[0];
  for (auto d : devs) {
    VkPhysicalDeviceProperties p;
    vkGetPhysicalDeviceProperties(d, &p);
    if (p.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) { physical_ = d; break; }
  }
  VkPhysicalDeviceProperties p;
  vkGetPhysicalDeviceProperties(physical_, &p);
  deviceName_ = p.deviceName;
  apiVersion_ = p.apiVersion;
  return true;
}

void VulkanContext::shutdown() {
  if (surface_) SDL_Vulkan_DestroySurface(instance_, surface_, nullptr);
  if (instance_) vkDestroyInstance(instance_, nullptr);
  surface_ = VK_NULL_HANDLE;
  instance_ = VK_NULL_HANDLE;
}

} // namespace utww