#pragma once

#include "VulkanContext.hpp"
#include "Image.hpp"

#include <cstdint>
#include <memory>
#include <vulkan/vulkan_core.h>

// Everything the shadow pass needs, in one place: the depth image the light
// renders into, the comparison sampler the main pass reads it with, and the
// render pass, framebuffer and depth-only pipeline that fill it.
//
// Deliberately separate from Swapchain and Pipeline: those are rebuilt on
// resize and on an MSAA change, and none of this depends on either. Created
// once by Renderer (after DescriptorManager, whose frame set layout the
// pipeline layout uses at set 0) and destroyed before it.
//
// See docs/normal-mapping-and-shadows.md, Part C and steps S2/S3.
class ShadowMap {
public:
    ShadowMap(
        VulkanContext& context,
        VkDescriptorSetLayout frameSetLayout,
        uint32_t size = 2048
    );
    ~ShadowMap();

    ShadowMap(const ShadowMap&) = delete;
    ShadowMap& operator=(const ShadowMap&) = delete;

    uint32_t getSize() const { return m_size; }
    VkFormat getFormat() const { return m_format; }

    // For the frame descriptor set (S7). The layout must match the render
    // pass's finalLayout.
    VkImageView getImageView() const;
    VkSampler getSampler() const { return m_sampler; }
    static constexpr VkImageLayout SAMPLED_LAYOUT = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

    // For recording the pass (S6).
    VkRenderPass getRenderPass() const { return m_renderPass; }
    VkFramebuffer getFramebuffer() const { return m_framebuffer; }
    VkPipeline getPipeline() const { return m_pipeline; }
    VkPipelineLayout getPipelineLayout() const { return m_pipelineLayout; }

private:
    // TODO(S2): D32_SFLOAT preferred, then D16_UNORM. Must support
    // DEPTH_STENCIL_ATTACHMENT_BIT | SAMPLED_IMAGE_BIT with optimal tiling;
    // prefer one that also has SAMPLED_IMAGE_FILTER_LINEAR_BIT (hardware
    // 2x2 PCF). Not findDepthFormat(): that may return a depth/stencil
    // format. Doc: C1.
    VkFormat chooseFormat() const;

    // TODO(S2): m_size x m_size, 1 sample, 1 mip,
    // usage DEPTH_STENCIL_ATTACHMENT | SAMPLED, view aspect DEPTH only.
    void createImage();

    // TODO(S2): compare sampler - LINEAR, CLAMP_TO_BORDER,
    // FLOAT_OPAQUE_WHITE border, compareEnable, LESS_OR_EQUAL, no
    // anisotropy. Doc: C6.
    void createSampler();

    // TODO(S3a): one depth attachment (CLEAR / STORE, UNDEFINED ->
    // SAMPLED_LAYOUT), no colour attachments, and BOTH external
    // dependencies - comment every field with what it protects. Doc: C3.
    void createRenderPass();

    // TODO(S3a): one attachment (the depth view), m_size x m_size, 1 layer.
    void createFramebuffer();

    // TODO(S3b): vertex stage only (assets/shaders/shadow_vert.spv), one
    // vertex attribute (position, stride sizeof(Vertex)), depth bias on,
    // dynamic VIEWPORT / SCISSOR / DEPTH_BIAS, 1 sample, no colour blend
    // attachments. Layout: set 0 = frameSetLayout, push constant range =
    // ObjectPushConstants. Doc: C5.
    void createPipeline(VkDescriptorSetLayout frameSetLayout);

    void cleanup();

private:
    VulkanContext& m_context;
    uint32_t m_size;
    VkFormat m_format = VK_FORMAT_UNDEFINED;

    std::unique_ptr<Image> m_image;
    VkSampler m_sampler = VK_NULL_HANDLE;
    VkRenderPass m_renderPass = VK_NULL_HANDLE;
    VkFramebuffer m_framebuffer = VK_NULL_HANDLE;
    VkPipelineLayout m_pipelineLayout = VK_NULL_HANDLE;
    VkPipeline m_pipeline = VK_NULL_HANDLE;
};
