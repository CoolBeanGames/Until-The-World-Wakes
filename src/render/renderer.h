#pragma once
#include <string>
#include <vector>
#include "core/math.h"
#include "render/vulkan_context.h"

namespace utww {

struct BlockTextureSet;
struct MeshData;
struct OverlayVertex;

// Unlit textured voxel pass plus an alpha-blended 2D overlay, both in the
// context's single render pass.
class Renderer {
 public:
  bool init(VulkanContext& vk, const BlockTextureSet& textures, const MeshData& mesh, std::string& error);
  void draw(VkCommandBuffer cmd, const Mat4& viewProj, const std::vector<OverlayVertex>& overlay);
  void shutdown();

 private:
  static constexpr uint32_t kMaxOverlayVerts = 1024;
  bool loadShader(const char* name, VkShaderModule& out, std::string& error);
  bool createPipelines(std::string& error);

  VulkanContext* vk_ = nullptr;
  GpuImage texture_;
  VkSampler sampler_ = VK_NULL_HANDLE;
  VkDescriptorSetLayout setLayout_ = VK_NULL_HANDLE;
  VkDescriptorPool descPool_ = VK_NULL_HANDLE;
  VkDescriptorSet set_ = VK_NULL_HANDLE;
  VkPipelineLayout worldLayout_ = VK_NULL_HANDLE, overlayLayout_ = VK_NULL_HANDLE;
  VkPipeline worldPipe_ = VK_NULL_HANDLE, overlayPipe_ = VK_NULL_HANDLE;
  GpuBuffer vertices_, indices_;
  uint32_t indexCount_ = 0;
  GpuBuffer overlay_[VulkanContext::kFramesInFlight];
};

} // namespace utww
