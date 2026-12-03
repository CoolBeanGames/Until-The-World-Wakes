#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include <vulkan/vulkan.h>

struct SDL_Window;

namespace utww {

struct GpuBuffer {
  VkBuffer buffer = VK_NULL_HANDLE;
  VkDeviceMemory memory = VK_NULL_HANDLE;
  VkDeviceSize size = 0;
  void* mapped = nullptr; // set for host-visible buffers
};

struct GpuImage {
  VkImage image = VK_NULL_HANDLE;
  VkDeviceMemory memory = VK_NULL_HANDLE;
  VkImageView view = VK_NULL_HANDLE;
};

// Owns instance, device, surface, swapchain, depth buffer and the single
// render pass. A frame is beginFrame() -> record draws -> endFrame().
class VulkanContext {
 public:
  static constexpr uint32_t kFramesInFlight = 2;

  bool init(SDL_Window* window);
  void shutdown();

  // Returns null when nothing should be drawn (minimized, backgrounded,
  // swapchain being rebuilt). Otherwise the render pass is already begun.
  VkCommandBuffer beginFrame(const float clearColor[4]);
  void endFrame();

  void requestSwapchainRebuild() { rebuildPending_ = true; }
  // Android destroys the native window in the background; the surface must go
  // with it and be recreated on return.
  void releaseSurface();
  bool restoreSurface();
  bool hasSurface() const { return surface_ != VK_NULL_HANDLE; }

  bool createBuffer(VkDeviceSize size, VkBufferUsageFlags usage, VkMemoryPropertyFlags props,
                    GpuBuffer& out);
  bool uploadBuffer(const void* data, VkDeviceSize size, VkBufferUsageFlags usage, GpuBuffer& out);
  void destroyBuffer(GpuBuffer& b);
  // levels[mip] holds all layers of that mip, tightly packed RGBA8.
  bool createTextureArray(uint32_t size, uint32_t layers, VkFormat format,
                          const std::vector<std::vector<uint8_t>>& levels, GpuImage& out);
  void destroyImage(GpuImage& img);

  VkDevice device() const { return device_; }
  VkRenderPass renderPass() const { return renderPass_; }
  VkExtent2D extent() const { return extent_; }
  bool srgbSwapchain() const { return srgb_; }
  uint32_t frameIndex() const { return frame_; }
  const std::string& deviceName() const { return deviceName_; }
  uint32_t apiVersion() const { return apiVersion_; }
  uint32_t validationErrors() const { return validationErrors_; }
  bool validationEnabled() const { return messenger_ != VK_NULL_HANDLE; }
  void waitIdle() const { if (device_) vkDeviceWaitIdle(device_); }

 private:
  bool createInstance();
  bool pickDevice();
  bool createDevice();
  bool chooseFormats();
  bool createRenderPass();
  bool createSwapchain();
  void destroySwapchain(bool keepHandle);
  bool findMemoryType(uint32_t bits, VkMemoryPropertyFlags props, uint32_t& out) const;
  bool createImage(uint32_t w, uint32_t h, uint32_t mips, uint32_t layers, VkFormat format,
                   VkImageUsageFlags usage, VkImageAspectFlags aspect, VkImageViewType viewType,
                   GpuImage& out);
  VkCommandBuffer beginOneShot();
  void endOneShot(VkCommandBuffer cmd);
  static VKAPI_ATTR VkBool32 VKAPI_CALL debugCallback(
      VkDebugUtilsMessageSeverityFlagBitsEXT severity, VkDebugUtilsMessageTypeFlagsEXT types,
      const VkDebugUtilsMessengerCallbackDataEXT* data, void* user);

  SDL_Window* window_ = nullptr;
  VkInstance instance_ = VK_NULL_HANDLE;
  VkDebugUtilsMessengerEXT messenger_ = VK_NULL_HANDLE;
  VkSurfaceKHR surface_ = VK_NULL_HANDLE;
  VkPhysicalDevice physical_ = VK_NULL_HANDLE;
  VkDevice device_ = VK_NULL_HANDLE;
  VkQueue queue_ = VK_NULL_HANDLE;
  uint32_t queueFamily_ = 0;
  VkCommandPool pool_ = VK_NULL_HANDLE;

  VkSurfaceFormatKHR surfaceFormat_{};
  VkFormat depthFormat_ = VK_FORMAT_UNDEFINED;
  bool srgb_ = false;
  VkRenderPass renderPass_ = VK_NULL_HANDLE;

  VkSwapchainKHR swapchain_ = VK_NULL_HANDLE;
  VkExtent2D extent_{};
  std::vector<VkImage> images_;
  std::vector<VkImageView> views_;
  std::vector<VkFramebuffer> framebuffers_;
  std::vector<VkSemaphore> renderDone_; // per swapchain image
  GpuImage depth_;
  bool rebuildPending_ = false;

  VkCommandBuffer cmds_[kFramesInFlight]{};
  VkSemaphore acquired_[kFramesInFlight]{};
  VkFence inFlight_[kFramesInFlight]{};
  uint32_t frame_ = 0;
  uint32_t imageIndex_ = 0;

  std::string deviceName_;
  uint32_t apiVersion_ = 0;
  uint32_t validationErrors_ = 0;
};

} // namespace utww
