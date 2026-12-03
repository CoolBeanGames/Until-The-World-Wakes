#include "render/vulkan_context.h"
#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>
#include <algorithm>
#include <cstring>

namespace utww {

namespace {

bool wantValidation() {
#ifndef NDEBUG
  return true;
#else
  const char* v = SDL_getenv("UTWW_VALIDATION");
  return v && v[0] == '1';
#endif
}

bool hasLayer(const char* name) {
  uint32_t n = 0;
  vkEnumerateInstanceLayerProperties(&n, nullptr);
  std::vector<VkLayerProperties> layers(n);
  vkEnumerateInstanceLayerProperties(&n, layers.data());
  for (auto& l : layers)
    if (std::strcmp(l.layerName, name) == 0) return true;
  return false;
}

bool hasInstanceExtension(const char* name) {
  uint32_t n = 0;
  vkEnumerateInstanceExtensionProperties(nullptr, &n, nullptr);
  std::vector<VkExtensionProperties> exts(n);
  vkEnumerateInstanceExtensionProperties(nullptr, &n, exts.data());
  for (auto& e : exts)
    if (std::strcmp(e.extensionName, name) == 0) return true;
  return false;
}

bool isSrgb(VkFormat f) {
  return f == VK_FORMAT_B8G8R8A8_SRGB || f == VK_FORMAT_R8G8B8A8_SRGB ||
         f == VK_FORMAT_A8B8G8R8_SRGB_PACK32;
}

bool hasStencil(VkFormat f) {
  return f == VK_FORMAT_D24_UNORM_S8_UINT || f == VK_FORMAT_D32_SFLOAT_S8_UINT ||
         f == VK_FORMAT_D16_UNORM_S8_UINT;
}

} // namespace

VKAPI_ATTR VkBool32 VKAPI_CALL VulkanContext::debugCallback(
    VkDebugUtilsMessageSeverityFlagBitsEXT severity, VkDebugUtilsMessageTypeFlagsEXT,
    const VkDebugUtilsMessengerCallbackDataEXT* data, void* user) {
  auto* self = static_cast<VulkanContext*>(user);
  bool error = severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
  if (error) ++self->validationErrors_;
  SDL_Log("[vk %s] %s", error ? "ERROR" : "warn", data->pMessage);
  return VK_FALSE;
}

bool VulkanContext::init(SDL_Window* window) {
  window_ = window;
  if (!createInstance()) return false;
  if (!SDL_Vulkan_CreateSurface(window, instance_, nullptr, &surface_)) {
    SDL_Log("Surface creation failed: %s", SDL_GetError());
    return false;
  }
  if (!pickDevice() || !createDevice() || !chooseFormats() || !createRenderPass()) return false;
  rebuildPending_ = true;
  return true;
}

bool VulkanContext::createInstance() {
  Uint32 sdlCount = 0;
  const char* const* sdlExts = SDL_Vulkan_GetInstanceExtensions(&sdlCount);
  if (!sdlExts) { SDL_Log("Vulkan extensions unavailable: %s", SDL_GetError()); return false; }
  std::vector<const char*> exts(sdlExts, sdlExts + sdlCount);
  std::vector<const char*> layers;
  bool validation = wantValidation();
  if (validation) {
    if (hasLayer("VK_LAYER_KHRONOS_validation") && hasInstanceExtension(VK_EXT_DEBUG_UTILS_EXTENSION_NAME)) {
      layers.push_back("VK_LAYER_KHRONOS_validation");
      exts.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
    } else {
      SDL_Log("Validation requested but VK_LAYER_KHRONOS_validation is not available");
      validation = false;
    }
  }

  VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
  app.pApplicationName = "Until The World Wakes";
  app.apiVersion = VK_API_VERSION_1_1;
  VkInstanceCreateInfo ci{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
  ci.pApplicationInfo = &app;
  ci.enabledExtensionCount = uint32_t(exts.size());
  ci.ppEnabledExtensionNames = exts.data();
  ci.enabledLayerCount = uint32_t(layers.size());
  ci.ppEnabledLayerNames = layers.data();
  VkResult r = vkCreateInstance(&ci, nullptr, &instance_);
  if (r != VK_SUCCESS) {
    SDL_Log("vkCreateInstance failed (%d)", r);
    return false;
  }
  if (validation) {
    VkDebugUtilsMessengerCreateInfoEXT mi{VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT};
    mi.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT |
                         VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
    mi.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT |
                     VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
                     VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
    mi.pfnUserCallback = debugCallback;
    mi.pUserData = this;
    auto create = reinterpret_cast<PFN_vkCreateDebugUtilsMessengerEXT>(
        vkGetInstanceProcAddr(instance_, "vkCreateDebugUtilsMessengerEXT"));
    if (create) create(instance_, &mi, nullptr, &messenger_);
    SDL_Log("Vulkan validation layer enabled");
  }
  return true;
}

bool VulkanContext::pickDevice() {
  uint32_t n = 0;
  vkEnumeratePhysicalDevices(instance_, &n, nullptr);
  if (n == 0) { SDL_Log("No Vulkan devices"); return false; }
  std::vector<VkPhysicalDevice> devs(n);
  vkEnumeratePhysicalDevices(instance_, &n, devs.data());

  int bestScore = -1;
  for (auto d : devs) {
    uint32_t qn = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(d, &qn, nullptr);
    std::vector<VkQueueFamilyProperties> qs(qn);
    vkGetPhysicalDeviceQueueFamilyProperties(d, &qn, qs.data());
    int family = -1;
    for (uint32_t i = 0; i < qn && family < 0; ++i) {
      VkBool32 present = VK_FALSE;
      vkGetPhysicalDeviceSurfaceSupportKHR(d, i, surface_, &present);
      if ((qs[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) && present) family = int(i);
    }
    if (family < 0) continue;
    VkPhysicalDeviceProperties p;
    vkGetPhysicalDeviceProperties(d, &p);
    int score = p.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? 2 : 1;
    if (score > bestScore) {
      bestScore = score;
      physical_ = d;
      queueFamily_ = uint32_t(family);
      deviceName_ = p.deviceName;
      apiVersion_ = p.apiVersion;
    }
  }
  if (!physical_) { SDL_Log("No Vulkan device can present to this window"); return false; }
  return true;
}

bool VulkanContext::createDevice() {
  float prio = 1.f;
  VkDeviceQueueCreateInfo qi{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
  qi.queueFamilyIndex = queueFamily_;
  qi.queueCount = 1;
  qi.pQueuePriorities = &prio;
  const char* ext = VK_KHR_SWAPCHAIN_EXTENSION_NAME;
  VkDeviceCreateInfo di{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
  di.queueCreateInfoCount = 1;
  di.pQueueCreateInfos = &qi;
  di.enabledExtensionCount = 1;
  di.ppEnabledExtensionNames = &ext;
  if (vkCreateDevice(physical_, &di, nullptr, &device_) != VK_SUCCESS) {
    SDL_Log("vkCreateDevice failed");
    return false;
  }
  vkGetDeviceQueue(device_, queueFamily_, 0, &queue_);

  VkCommandPoolCreateInfo pi{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
  pi.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
  pi.queueFamilyIndex = queueFamily_;
  vkCreateCommandPool(device_, &pi, nullptr, &pool_);
  VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
  ai.commandPool = pool_;
  ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
  ai.commandBufferCount = kFramesInFlight;
  vkAllocateCommandBuffers(device_, &ai, cmds_);
  VkSemaphoreCreateInfo si{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
  VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
  fi.flags = VK_FENCE_CREATE_SIGNALED_BIT;
  for (uint32_t i = 0; i < kFramesInFlight; ++i) {
    vkCreateSemaphore(device_, &si, nullptr, &acquired_[i]);
    vkCreateFence(device_, &fi, nullptr, &inFlight_[i]);
  }
  return true;
}

bool VulkanContext::chooseFormats() {
  uint32_t n = 0;
  vkGetPhysicalDeviceSurfaceFormatsKHR(physical_, surface_, &n, nullptr);
  if (n == 0) { SDL_Log("Surface reports no formats"); return false; }
  std::vector<VkSurfaceFormatKHR> formats(n);
  vkGetPhysicalDeviceSurfaceFormatsKHR(physical_, surface_, &n, formats.data());
  surfaceFormat_ = formats[0];
  if (surfaceFormat_.format == VK_FORMAT_UNDEFINED)
    surfaceFormat_ = {VK_FORMAT_B8G8R8A8_SRGB, VK_COLOR_SPACE_SRGB_NONLINEAR_KHR};
  for (auto& f : formats)
    if (isSrgb(f.format) && f.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) { surfaceFormat_ = f; break; }
  srgb_ = isSrgb(surfaceFormat_.format);

  for (VkFormat f : {VK_FORMAT_D32_SFLOAT, VK_FORMAT_D24_UNORM_S8_UINT, VK_FORMAT_D16_UNORM}) {
    VkFormatProperties fp;
    vkGetPhysicalDeviceFormatProperties(physical_, f, &fp);
    if (fp.optimalTilingFeatures & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT) { depthFormat_ = f; break; }
  }
  if (depthFormat_ == VK_FORMAT_UNDEFINED) { SDL_Log("No depth format"); return false; }
  SDL_Log("Swapchain format %d (%s), depth format %d", surfaceFormat_.format,
          srgb_ ? "sRGB" : "UNORM", depthFormat_);
  return true;
}

bool VulkanContext::createRenderPass() {
  VkAttachmentDescription att[2]{};
  att[0].format = surfaceFormat_.format;
  att[0].samples = VK_SAMPLE_COUNT_1_BIT;
  att[0].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
  att[0].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
  att[0].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
  att[0].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
  att[0].initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
  att[0].finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
  att[1] = att[0];
  att[1].format = depthFormat_;
  att[1].storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
  att[1].finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
  VkAttachmentReference colorRef{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
  VkAttachmentReference depthRef{1, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
  VkSubpassDescription sub{};
  sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
  sub.colorAttachmentCount = 1;
  sub.pColorAttachments = &colorRef;
  sub.pDepthStencilAttachment = &depthRef;
  // One depth image is shared by all frames in flight, so order its writes too.
  VkSubpassDependency dep{};
  dep.srcSubpass = VK_SUBPASS_EXTERNAL;
  dep.dstSubpass = 0;
  dep.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
                     VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
  dep.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
                     VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
  dep.srcAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
  dep.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT |
                      VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT |
                      VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
  VkRenderPassCreateInfo ri{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
  ri.attachmentCount = 2;
  ri.pAttachments = att;
  ri.subpassCount = 1;
  ri.pSubpasses = &sub;
  ri.dependencyCount = 1;
  ri.pDependencies = &dep;
  return vkCreateRenderPass(device_, &ri, nullptr, &renderPass_) == VK_SUCCESS;
}

bool VulkanContext::createSwapchain() {
  if (!surface_) return false;
  VkSurfaceCapabilitiesKHR caps;
  VkResult r = vkGetPhysicalDeviceSurfaceCapabilitiesKHR(physical_, surface_, &caps);
  if (r != VK_SUCCESS) { SDL_Log("Surface capabilities failed (%d)", r); return false; }
  VkExtent2D ext = caps.currentExtent;
  if (ext.width == UINT32_MAX) {
    int w = 0, h = 0;
    SDL_GetWindowSizeInPixels(window_, &w, &h);
    ext.width = std::clamp(uint32_t(w), caps.minImageExtent.width, caps.maxImageExtent.width);
    ext.height = std::clamp(uint32_t(h), caps.minImageExtent.height, caps.maxImageExtent.height);
  }
  if (ext.width == 0 || ext.height == 0) return false;

  vkDeviceWaitIdle(device_);
  destroySwapchain(true);

  uint32_t count = caps.minImageCount + 1;
  if (caps.maxImageCount > 0) count = std::min(count, caps.maxImageCount);
  // Identity lets the compositor handle device rotation; it costs a little on
  // some phones but keeps projection and touch UI in window space.
  VkSurfaceTransformFlagBitsKHR transform =
      (caps.supportedTransforms & VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR)
          ? VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR : caps.currentTransform;
  VkCompositeAlphaFlagBitsKHR alpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
  if (!(caps.supportedCompositeAlpha & alpha)) {
    for (auto a : {VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR, VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR,
                   VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR})
      if (caps.supportedCompositeAlpha & a) { alpha = a; break; }
  }

  VkSwapchainKHR old = swapchain_;
  VkSwapchainCreateInfoKHR ci{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
  ci.surface = surface_;
  ci.minImageCount = count;
  ci.imageFormat = surfaceFormat_.format;
  ci.imageColorSpace = surfaceFormat_.colorSpace;
  ci.imageExtent = ext;
  ci.imageArrayLayers = 1;
  ci.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
  ci.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
  ci.preTransform = transform;
  ci.compositeAlpha = alpha;
  ci.presentMode = VK_PRESENT_MODE_FIFO_KHR;
  ci.clipped = VK_TRUE;
  ci.oldSwapchain = old;
  r = vkCreateSwapchainKHR(device_, &ci, nullptr, &swapchain_);
  if (old) vkDestroySwapchainKHR(device_, old, nullptr);
  if (r != VK_SUCCESS) {
    swapchain_ = VK_NULL_HANDLE;
    SDL_Log("vkCreateSwapchainKHR failed (%d)", r);
    return false;
  }
  extent_ = ext;

  vkGetSwapchainImagesKHR(device_, swapchain_, &count, nullptr);
  images_.resize(count);
  vkGetSwapchainImagesKHR(device_, swapchain_, &count, images_.data());
  VkImageAspectFlags depthAspect = VK_IMAGE_ASPECT_DEPTH_BIT;
  if (hasStencil(depthFormat_)) depthAspect |= VK_IMAGE_ASPECT_STENCIL_BIT;
  if (!createImage(ext.width, ext.height, 1, 1, depthFormat_,
                   VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, depthAspect, VK_IMAGE_VIEW_TYPE_2D, depth_))
    return false;
  VkSemaphoreCreateInfo si{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
  for (VkImage img : images_) {
    VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    vi.image = img;
    vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vi.format = surfaceFormat_.format;
    vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    VkImageView view;
    vkCreateImageView(device_, &vi, nullptr, &view);
    views_.push_back(view);
    VkImageView atts[2] = {view, depth_.view};
    VkFramebufferCreateInfo fi{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
    fi.renderPass = renderPass_;
    fi.attachmentCount = 2;
    fi.pAttachments = atts;
    fi.width = ext.width;
    fi.height = ext.height;
    fi.layers = 1;
    VkFramebuffer fb;
    vkCreateFramebuffer(device_, &fi, nullptr, &fb);
    framebuffers_.push_back(fb);
    VkSemaphore sem;
    vkCreateSemaphore(device_, &si, nullptr, &sem);
    renderDone_.push_back(sem);
  }
  rebuildPending_ = false;
  SDL_Log("Swapchain %ux%u, %u images, transform %d", ext.width, ext.height, count, transform);
  return true;
}

void VulkanContext::destroySwapchain(bool keepHandle) {
  for (auto fb : framebuffers_) vkDestroyFramebuffer(device_, fb, nullptr);
  for (auto v : views_) vkDestroyImageView(device_, v, nullptr);
  for (auto s : renderDone_) vkDestroySemaphore(device_, s, nullptr);
  framebuffers_.clear();
  views_.clear();
  renderDone_.clear();
  images_.clear();
  destroyImage(depth_);
  if (!keepHandle && swapchain_) {
    vkDestroySwapchainKHR(device_, swapchain_, nullptr);
    swapchain_ = VK_NULL_HANDLE;
  }
}

void VulkanContext::releaseSurface() {
  if (!device_) return;
  vkDeviceWaitIdle(device_);
  destroySwapchain(false);
  if (surface_) SDL_Vulkan_DestroySurface(instance_, surface_, nullptr);
  surface_ = VK_NULL_HANDLE;
}

bool VulkanContext::restoreSurface() {
  if (surface_) return true;
  // On Android the native window can arrive a little after the foreground
  // event, so callers retry until this succeeds.
  if (!SDL_Vulkan_CreateSurface(window_, instance_, nullptr, &surface_)) {
    surface_ = VK_NULL_HANDLE;
    return false;
  }
  VkBool32 present = VK_FALSE;
  vkGetPhysicalDeviceSurfaceSupportKHR(physical_, queueFamily_, surface_, &present);
  if (!present) SDL_Log("Warning: restored surface reports no present support");
  rebuildPending_ = true;
  return true;
}

VkCommandBuffer VulkanContext::beginFrame(const float clearColor[4]) {
  if (!surface_) return VK_NULL_HANDLE;
  if (SDL_GetWindowFlags(window_) & (SDL_WINDOW_MINIMIZED | SDL_WINDOW_HIDDEN)) return VK_NULL_HANDLE;
  if ((rebuildPending_ || !swapchain_) && !createSwapchain()) return VK_NULL_HANDLE;

  vkWaitForFences(device_, 1, &inFlight_[frame_], VK_TRUE, UINT64_MAX);
  VkResult r = vkAcquireNextImageKHR(device_, swapchain_, UINT64_MAX, acquired_[frame_],
                                     VK_NULL_HANDLE, &imageIndex_);
  if (r == VK_ERROR_OUT_OF_DATE_KHR) { rebuildPending_ = true; return VK_NULL_HANDLE; }
  if (r == VK_ERROR_SURFACE_LOST_KHR) { releaseSurface(); restoreSurface(); return VK_NULL_HANDLE; }
  if (r != VK_SUCCESS && r != VK_SUBOPTIMAL_KHR) {
    SDL_Log("vkAcquireNextImageKHR failed (%d)", r);
    return VK_NULL_HANDLE;
  }
  vkResetFences(device_, 1, &inFlight_[frame_]);

  VkCommandBuffer cmd = cmds_[frame_];
  vkResetCommandBuffer(cmd, 0);
  VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
  vkBeginCommandBuffer(cmd, &bi);
  VkClearValue clears[2]{};
  std::memcpy(clears[0].color.float32, clearColor, sizeof(float) * 4);
  clears[1].depthStencil = {1.f, 0};
  VkRenderPassBeginInfo rp{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
  rp.renderPass = renderPass_;
  rp.framebuffer = framebuffers_[imageIndex_];
  rp.renderArea.extent = extent_;
  rp.clearValueCount = 2;
  rp.pClearValues = clears;
  vkCmdBeginRenderPass(cmd, &rp, VK_SUBPASS_CONTENTS_INLINE);
  VkViewport vp{0, 0, float(extent_.width), float(extent_.height), 0, 1};
  VkRect2D sc{{0, 0}, extent_};
  vkCmdSetViewport(cmd, 0, 1, &vp);
  vkCmdSetScissor(cmd, 0, 1, &sc);
  return cmd;
}

void VulkanContext::endFrame() {
  VkCommandBuffer cmd = cmds_[frame_];
  vkCmdEndRenderPass(cmd);
  vkEndCommandBuffer(cmd);
  VkPipelineStageFlags wait = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
  VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
  si.waitSemaphoreCount = 1;
  si.pWaitSemaphores = &acquired_[frame_];
  si.pWaitDstStageMask = &wait;
  si.commandBufferCount = 1;
  si.pCommandBuffers = &cmd;
  si.signalSemaphoreCount = 1;
  si.pSignalSemaphores = &renderDone_[imageIndex_];
  vkQueueSubmit(queue_, 1, &si, inFlight_[frame_]);

  VkPresentInfoKHR pi{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
  pi.waitSemaphoreCount = 1;
  pi.pWaitSemaphores = &renderDone_[imageIndex_];
  pi.swapchainCount = 1;
  pi.pSwapchains = &swapchain_;
  pi.pImageIndices = &imageIndex_;
  VkResult r = vkQueuePresentKHR(queue_, &pi);
  if (r == VK_ERROR_OUT_OF_DATE_KHR) rebuildPending_ = true;
  else if (r == VK_ERROR_SURFACE_LOST_KHR) { releaseSurface(); restoreSurface(); }
  frame_ = (frame_ + 1) % kFramesInFlight;
}

bool VulkanContext::findMemoryType(uint32_t bits, VkMemoryPropertyFlags props, uint32_t& out) const {
  VkPhysicalDeviceMemoryProperties mp;
  vkGetPhysicalDeviceMemoryProperties(physical_, &mp);
  for (uint32_t i = 0; i < mp.memoryTypeCount; ++i)
    if ((bits & (1u << i)) && (mp.memoryTypes[i].propertyFlags & props) == props) { out = i; return true; }
  return false;
}

bool VulkanContext::createBuffer(VkDeviceSize size, VkBufferUsageFlags usage,
                                 VkMemoryPropertyFlags props, GpuBuffer& out) {
  VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
  bi.size = size;
  bi.usage = usage;
  bi.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
  if (vkCreateBuffer(device_, &bi, nullptr, &out.buffer) != VK_SUCCESS) return false;
  VkMemoryRequirements req;
  vkGetBufferMemoryRequirements(device_, out.buffer, &req);
  VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
  ai.allocationSize = req.size;
  if (!findMemoryType(req.memoryTypeBits, props, ai.memoryTypeIndex) ||
      vkAllocateMemory(device_, &ai, nullptr, &out.memory) != VK_SUCCESS) {
    SDL_Log("Buffer memory allocation failed (%llu bytes)", (unsigned long long)size);
    destroyBuffer(out);
    return false;
  }
  vkBindBufferMemory(device_, out.buffer, out.memory, 0);
  out.size = size;
  if (props & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT) vkMapMemory(device_, out.memory, 0, size, 0, &out.mapped);
  return true;
}

void VulkanContext::destroyBuffer(GpuBuffer& b) {
  if (b.buffer) vkDestroyBuffer(device_, b.buffer, nullptr);
  if (b.memory) vkFreeMemory(device_, b.memory, nullptr);
  b = {};
}

bool VulkanContext::uploadBuffer(const void* data, VkDeviceSize size, VkBufferUsageFlags usage,
                                 GpuBuffer& out) {
  GpuBuffer staging;
  if (!createBuffer(size, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                    VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, staging))
    return false;
  std::memcpy(staging.mapped, data, size_t(size));
  if (!createBuffer(size, usage | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                    VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, out)) {
    destroyBuffer(staging);
    return false;
  }
  VkCommandBuffer cmd = beginOneShot();
  VkBufferCopy region{0, 0, size};
  vkCmdCopyBuffer(cmd, staging.buffer, out.buffer, 1, &region);
  endOneShot(cmd);
  destroyBuffer(staging);
  return true;
}

bool VulkanContext::createImage(uint32_t w, uint32_t h, uint32_t mips, uint32_t layers,
                                VkFormat format, VkImageUsageFlags usage, VkImageAspectFlags aspect,
                                VkImageViewType viewType, GpuImage& out) {
  VkImageCreateInfo ii{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  ii.imageType = VK_IMAGE_TYPE_2D;
  ii.format = format;
  ii.extent = {w, h, 1};
  ii.mipLevels = mips;
  ii.arrayLayers = layers;
  ii.samples = VK_SAMPLE_COUNT_1_BIT;
  ii.tiling = VK_IMAGE_TILING_OPTIMAL;
  ii.usage = usage;
  ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
  if (vkCreateImage(device_, &ii, nullptr, &out.image) != VK_SUCCESS) return false;
  VkMemoryRequirements req;
  vkGetImageMemoryRequirements(device_, out.image, &req);
  VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
  ai.allocationSize = req.size;
  if (!findMemoryType(req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, ai.memoryTypeIndex) ||
      vkAllocateMemory(device_, &ai, nullptr, &out.memory) != VK_SUCCESS) {
    SDL_Log("Image memory allocation failed");
    destroyImage(out);
    return false;
  }
  vkBindImageMemory(device_, out.image, out.memory, 0);
  VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
  vi.image = out.image;
  vi.viewType = viewType;
  vi.format = format;
  vi.subresourceRange = {aspect, 0, mips, 0, layers};
  return vkCreateImageView(device_, &vi, nullptr, &out.view) == VK_SUCCESS;
}

void VulkanContext::destroyImage(GpuImage& img) {
  if (img.view) vkDestroyImageView(device_, img.view, nullptr);
  if (img.image) vkDestroyImage(device_, img.image, nullptr);
  if (img.memory) vkFreeMemory(device_, img.memory, nullptr);
  img = {};
}

bool VulkanContext::createTextureArray(uint32_t size, uint32_t layers, VkFormat format,
                                       const std::vector<std::vector<uint8_t>>& levels, GpuImage& out) {
  uint32_t mips = uint32_t(levels.size());
  if (!createImage(size, size, mips, layers, format,
                   VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                   VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_VIEW_TYPE_2D_ARRAY, out))
    return false;
  VkDeviceSize total = 0;
  for (auto& l : levels) total += l.size();
  GpuBuffer staging;
  if (!createBuffer(total, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                    VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, staging))
    return false;
  std::vector<VkBufferImageCopy> regions;
  VkDeviceSize offset = 0;
  for (uint32_t m = 0; m < mips; ++m) {
    std::memcpy(static_cast<uint8_t*>(staging.mapped) + offset, levels[m].data(), levels[m].size());
    VkBufferImageCopy c{};
    c.bufferOffset = offset;
    c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, m, 0, layers};
    c.imageExtent = {std::max(1u, size >> m), std::max(1u, size >> m), 1};
    regions.push_back(c);
    offset += levels[m].size();
  }

  VkCommandBuffer cmd = beginOneShot();
  VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
  b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  b.image = out.image;
  b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, mips, 0, layers};
  b.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
  b.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
  b.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
  vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0,
                       0, nullptr, 0, nullptr, 1, &b);
  vkCmdCopyBufferToImage(cmd, staging.buffer, out.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                         uint32_t(regions.size()), regions.data());
  b.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
  b.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
  b.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
  b.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
  vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0,
                       0, nullptr, 0, nullptr, 1, &b);
  endOneShot(cmd);
  destroyBuffer(staging);
  return true;
}

VkCommandBuffer VulkanContext::beginOneShot() {
  VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
  ai.commandPool = pool_;
  ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
  ai.commandBufferCount = 1;
  VkCommandBuffer cmd;
  vkAllocateCommandBuffers(device_, &ai, &cmd);
  VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
  vkBeginCommandBuffer(cmd, &bi);
  return cmd;
}

void VulkanContext::endOneShot(VkCommandBuffer cmd) {
  vkEndCommandBuffer(cmd);
  VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
  si.commandBufferCount = 1;
  si.pCommandBuffers = &cmd;
  vkQueueSubmit(queue_, 1, &si, VK_NULL_HANDLE);
  vkQueueWaitIdle(queue_);
  vkFreeCommandBuffers(device_, pool_, 1, &cmd);
}

void VulkanContext::shutdown() {
  if (device_) {
    vkDeviceWaitIdle(device_);
    destroySwapchain(false);
    for (uint32_t i = 0; i < kFramesInFlight; ++i) {
      vkDestroySemaphore(device_, acquired_[i], nullptr);
      vkDestroyFence(device_, inFlight_[i], nullptr);
    }
    if (renderPass_) vkDestroyRenderPass(device_, renderPass_, nullptr);
    if (pool_) vkDestroyCommandPool(device_, pool_, nullptr);
    vkDestroyDevice(device_, nullptr);
  }
  if (surface_) SDL_Vulkan_DestroySurface(instance_, surface_, nullptr);
  if (messenger_) {
    auto destroy = reinterpret_cast<PFN_vkDestroyDebugUtilsMessengerEXT>(
        vkGetInstanceProcAddr(instance_, "vkDestroyDebugUtilsMessengerEXT"));
    if (destroy) destroy(instance_, messenger_, nullptr);
  }
  if (instance_) vkDestroyInstance(instance_, nullptr);
  device_ = VK_NULL_HANDLE;
  surface_ = VK_NULL_HANDLE;
  messenger_ = VK_NULL_HANDLE;
  instance_ = VK_NULL_HANDLE;
}

} // namespace utww
