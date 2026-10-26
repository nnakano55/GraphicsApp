#include "ShadowMap.hpp"

#include <stdexcept>
#include <vulkan/vulkan_core.h>

// Skeleton: nothing constructs a ShadowMap yet (that is S6). Every create*
// below is a stub, so constructing one today gives an object whose handles
// are all VK_NULL_HANDLE.

ShadowMap::ShadowMap(
    VulkanContext& context,
    VkDescriptorSetLayout frameSetLayout,
    uint32_t size
) : m_context(context), m_size(size) {
    try {
        m_format = chooseFormat();
        createImage();
        createSampler();
        createRenderPass();
        createFramebuffer();
        createPipeline(frameSetLayout);
    } catch (...) {
        // The destructor does not run for a throwing constructor.
        cleanup();
        throw;
    }
}

ShadowMap::~ShadowMap() {
    cleanup();
}

VkImageView ShadowMap::getImageView() const {
    return m_image ? m_image->getImageView() : VK_NULL_HANDLE;
}

VkFormat ShadowMap::chooseFormat() const {
    // TODO(S2): see the header.
    return VK_FORMAT_D32_SFLOAT;
}

void ShadowMap::createImage() {
    // TODO(S2): see the header.
}

void ShadowMap::createSampler() {
    // TODO(S2): see the header.
}

void ShadowMap::createRenderPass() {
    // TODO(S3a): see the header.
}

void ShadowMap::createFramebuffer() {
    // TODO(S3a): see the header.
}

void ShadowMap::createPipeline(VkDescriptorSetLayout frameSetLayout) {
    // TODO(S3b): see the header.
    (void)frameSetLayout;
}

void ShadowMap::cleanup() {
    const VkDevice device = m_context.getDevice();

    // Reverse creation order. The Image destroys its own view and memory.
    if (m_pipeline != VK_NULL_HANDLE) {
        vkDestroyPipeline(device, m_pipeline, nullptr);
        m_pipeline = VK_NULL_HANDLE;
    }
    if (m_pipelineLayout != VK_NULL_HANDLE) {
        vkDestroyPipelineLayout(device, m_pipelineLayout, nullptr);
        m_pipelineLayout = VK_NULL_HANDLE;
    }
    if (m_framebuffer != VK_NULL_HANDLE) {
        vkDestroyFramebuffer(device, m_framebuffer, nullptr);
        m_framebuffer = VK_NULL_HANDLE;
    }
    if (m_renderPass != VK_NULL_HANDLE) {
        vkDestroyRenderPass(device, m_renderPass, nullptr);
        m_renderPass = VK_NULL_HANDLE;
    }
    if (m_sampler != VK_NULL_HANDLE) {
        vkDestroySampler(device, m_sampler, nullptr);
        m_sampler = VK_NULL_HANDLE;
    }
    m_image.reset();
}
