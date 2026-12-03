#pragma once
#include <string>
#include <vulkan/vulkan.h>

struct SDL_Window;

namespace utww {

// Phase 0: instance + surface + physical device selection. Swapchain and the
// voxel renderer build on this.
class VulkanContext {
 public:
  bool init(SDL_Window* window);
  void shutdown();
  const std::string& deviceName() const { return deviceName_; }
  uint32_t apiVersion() const { return apiVersion_; }

 private:
  VkInstance instance_ = VK_NULL_HANDLE;
  VkSurfaceKHR surface_ = VK_NULL_HANDLE;
  VkPhysicalDevice physical_ = VK_NULL_HANDLE;
  std::string deviceName_;
  uint32_t apiVersion_ = 0;
};

} // namespace utww