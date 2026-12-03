#include "render/renderer.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cstddef>
#include <cstring>
#include "core/assets.h"
#include "render/block_textures.h"
#include "ui/hud.h"
#include "world/mesher.h"

namespace utww {

bool Renderer::init(VulkanContext& vk, const BlockTextureSet& textures, const MeshData& mesh,
                    std::string& error) {
  vk_ = &vk;
  VkDevice dev = vk.device();

  // Texture format follows the swapchain so colours pass through unchanged.
  VkFormat texFormat = vk.srgbSwapchain() ? VK_FORMAT_R8G8B8A8_SRGB : VK_FORMAT_R8G8B8A8_UNORM;
  if (!vk.createTextureArray(BlockTextureSet::kTileSize, textures.layers, texFormat, textures.levels, texture_)) {
    error = "Could not create block texture array";
    return false;
  }
  VkSamplerCreateInfo si{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
  si.magFilter = VK_FILTER_NEAREST;
  si.minFilter = VK_FILTER_NEAREST;
  si.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
  si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
  si.maxLod = float(textures.levels.size() - 1);
  vkCreateSampler(dev, &si, nullptr, &sampler_);

  VkDescriptorSetLayoutBinding binding{0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1,
                                       VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
  VkDescriptorSetLayoutCreateInfo li{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
  li.bindingCount = 1;
  li.pBindings = &binding;
  vkCreateDescriptorSetLayout(dev, &li, nullptr, &setLayout_);
  VkDescriptorPoolSize ps{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1};
  VkDescriptorPoolCreateInfo pi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
  pi.maxSets = 1;
  pi.poolSizeCount = 1;
  pi.pPoolSizes = &ps;
  vkCreateDescriptorPool(dev, &pi, nullptr, &descPool_);
  VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
  ai.descriptorPool = descPool_;
  ai.descriptorSetCount = 1;
  ai.pSetLayouts = &setLayout_;
  vkAllocateDescriptorSets(dev, &ai, &set_);
  VkDescriptorImageInfo ii{sampler_, texture_.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
  VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
  w.dstSet = set_;
  w.descriptorCount = 1;
  w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
  w.pImageInfo = &ii;
  vkUpdateDescriptorSets(dev, 1, &w, 0, nullptr);

  if (mesh.indices.empty()) { error = "Level mesh is empty"; return false; }
  if (!vk.uploadBuffer(mesh.vertices.data(), mesh.vertices.size() * sizeof(BlockVertex),
                       VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, vertices_) ||
      !vk.uploadBuffer(mesh.indices.data(), mesh.indices.size() * sizeof(uint32_t),
                       VK_BUFFER_USAGE_INDEX_BUFFER_BIT, indices_)) {
    error = "Could not upload level mesh";
    return false;
  }
  indexCount_ = uint32_t(mesh.indices.size());
  for (auto& b : overlay_)
    if (!vk.createBuffer(kMaxOverlayVerts * sizeof(OverlayVertex), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                         VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, b)) {
      error = "Could not create overlay buffer";
      return false;
    }
  return createPipelines(error);
}

bool Renderer::loadShader(const char* name, VkShaderModule& out, std::string& error) {
  std::vector<uint8_t> code;
  if (!loadAsset(name, code, error)) return false;
  uint32_t magic = 0;
  if (code.size() >= 4) std::memcpy(&magic, code.data(), 4);
  if (code.size() % 4 != 0 || magic != 0x07230203) {
    error = std::string("'") + assetPath(name) + "' is not valid SPIR-V";
    return false;
  }
  VkShaderModuleCreateInfo ci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
  ci.codeSize = code.size();
  ci.pCode = reinterpret_cast<const uint32_t*>(code.data());
  if (vkCreateShaderModule(vk_->device(), &ci, nullptr, &out) != VK_SUCCESS) {
    error = std::string("vkCreateShaderModule failed for ") + name;
    return false;
  }
  return true;
}

bool Renderer::createPipelines(std::string& error) {
  VkDevice dev = vk_->device();
  VkShaderModule wv = VK_NULL_HANDLE, wf = VK_NULL_HANDLE, ov = VK_NULL_HANDLE, of = VK_NULL_HANDLE;
  bool ok = loadShader("shaders/world.vert.spv", wv, error) && loadShader("shaders/world.frag.spv", wf, error) &&
            loadShader("shaders/overlay.vert.spv", ov, error) && loadShader("shaders/overlay.frag.spv", of, error);

  if (ok) {
    VkPushConstantRange pc{VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(Mat4)};
    VkPipelineLayoutCreateInfo li{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    li.setLayoutCount = 1;
    li.pSetLayouts = &setLayout_;
    li.pushConstantRangeCount = 1;
    li.pPushConstantRanges = &pc;
    vkCreatePipelineLayout(dev, &li, nullptr, &worldLayout_);
    VkPipelineLayoutCreateInfo oli{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    vkCreatePipelineLayout(dev, &oli, nullptr, &overlayLayout_);

    VkPipelineShaderStageCreateInfo stages[2]{};
    for (auto& s : stages) { s.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO; s.pName = "main"; }
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;

    VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    vp.viewportCount = 1;
    vp.scissorCount = 1;
    VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    rs.polygonMode = VK_POLYGON_MODE_FILL;
    rs.cullMode = VK_CULL_MODE_BACK_BIT;
    rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    rs.lineWidth = 1.f;
    VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
    ds.depthTestEnable = VK_TRUE;
    ds.depthWriteEnable = VK_TRUE;
    ds.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
    VkPipelineColorBlendAttachmentState blend{};
    blend.colorWriteMask = 0xF;
    VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    cb.attachmentCount = 1;
    cb.pAttachments = &blend;
    VkDynamicState dyn[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dy{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    dy.dynamicStateCount = 2;
    dy.pDynamicStates = dyn;

    VkVertexInputBindingDescription wb{0, sizeof(BlockVertex), VK_VERTEX_INPUT_RATE_VERTEX};
    VkVertexInputAttributeDescription wa[4] = {
        {0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(BlockVertex, pos)},
        {1, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(BlockVertex, uv)},
        {2, 0, VK_FORMAT_R32_UINT, offsetof(BlockVertex, layer)},
        {3, 0, VK_FORMAT_R8G8B8A8_UINT, offsetof(BlockVertex, face)},
    };
    VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    vi.vertexBindingDescriptionCount = 1;
    vi.pVertexBindingDescriptions = &wb;
    vi.vertexAttributeDescriptionCount = 4;
    vi.pVertexAttributeDescriptions = wa;

    VkGraphicsPipelineCreateInfo gp{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    gp.stageCount = 2;
    gp.pStages = stages;
    gp.pVertexInputState = &vi;
    gp.pInputAssemblyState = &ia;
    gp.pViewportState = &vp;
    gp.pRasterizationState = &rs;
    gp.pMultisampleState = &ms;
    gp.pDepthStencilState = &ds;
    gp.pColorBlendState = &cb;
    gp.pDynamicState = &dy;
    gp.layout = worldLayout_;
    gp.renderPass = vk_->renderPass();
    stages[0].module = wv;
    stages[1].module = wf;
    ok = vkCreateGraphicsPipelines(dev, VK_NULL_HANDLE, 1, &gp, nullptr, &worldPipe_) == VK_SUCCESS;

    VkVertexInputBindingDescription ob{0, sizeof(OverlayVertex), VK_VERTEX_INPUT_RATE_VERTEX};
    VkVertexInputAttributeDescription oa[3] = {
        {0, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(OverlayVertex, pos)},
        {1, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(OverlayVertex, uv)},
        {2, 0, VK_FORMAT_R8G8B8A8_UNORM, offsetof(OverlayVertex, color)},
    };
    vi.pVertexBindingDescriptions = &ob;
    vi.vertexAttributeDescriptionCount = 3;
    vi.pVertexAttributeDescriptions = oa;
    rs.cullMode = VK_CULL_MODE_NONE;
    ds.depthTestEnable = VK_FALSE;
    ds.depthWriteEnable = VK_FALSE;
    blend.blendEnable = VK_TRUE;
    blend.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
    blend.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    blend.colorBlendOp = VK_BLEND_OP_ADD;
    blend.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    blend.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    blend.alphaBlendOp = VK_BLEND_OP_ADD;
    gp.layout = overlayLayout_;
    stages[0].module = ov;
    stages[1].module = of;
    ok = ok && vkCreateGraphicsPipelines(dev, VK_NULL_HANDLE, 1, &gp, nullptr, &overlayPipe_) == VK_SUCCESS;
    if (!ok) error = "Graphics pipeline creation failed";
  }
  for (VkShaderModule m : {wv, wf, ov, of})
    if (m) vkDestroyShaderModule(dev, m, nullptr);
  return ok;
}

void Renderer::draw(VkCommandBuffer cmd, const Mat4& viewProj, const std::vector<OverlayVertex>& overlay) {
  VkDeviceSize zero = 0;
  vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, worldPipe_);
  vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, worldLayout_, 0, 1, &set_, 0, nullptr);
  vkCmdPushConstants(cmd, worldLayout_, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(Mat4), viewProj.m);
  vkCmdBindVertexBuffers(cmd, 0, 1, &vertices_.buffer, &zero);
  vkCmdBindIndexBuffer(cmd, indices_.buffer, 0, VK_INDEX_TYPE_UINT32);
  vkCmdDrawIndexed(cmd, indexCount_, 1, 0, 0, 0);

  uint32_t count = uint32_t(std::min<size_t>(overlay.size(), kMaxOverlayVerts));
  if (count == 0) return;
  GpuBuffer& buf = overlay_[vk_->frameIndex()];
  std::memcpy(buf.mapped, overlay.data(), count * sizeof(OverlayVertex));
  vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, overlayPipe_);
  vkCmdBindVertexBuffers(cmd, 0, 1, &buf.buffer, &zero);
  vkCmdDraw(cmd, count, 1, 0, 0);
}

void Renderer::shutdown() {
  if (!vk_) return;
  VkDevice dev = vk_->device();
  vk_->waitIdle();
  for (VkPipeline p : {worldPipe_, overlayPipe_})
    if (p) vkDestroyPipeline(dev, p, nullptr);
  for (VkPipelineLayout l : {worldLayout_, overlayLayout_})
    if (l) vkDestroyPipelineLayout(dev, l, nullptr);
  if (descPool_) vkDestroyDescriptorPool(dev, descPool_, nullptr);
  if (setLayout_) vkDestroyDescriptorSetLayout(dev, setLayout_, nullptr);
  if (sampler_) vkDestroySampler(dev, sampler_, nullptr);
  vk_->destroyImage(texture_);
  vk_->destroyBuffer(vertices_);
  vk_->destroyBuffer(indices_);
  for (auto& b : overlay_) vk_->destroyBuffer(b);
  vk_ = nullptr;
}

} // namespace utww
