#include "ShadowMap.hpp"

#include <stdexcept>
#include <vector>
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
    const std::vector<VkFormat> candidates = {VK_FORMAT_D32_SFLOAT, VK_FORMAT_D16_UNORM};

    VkPhysicalDevice physicalDevice = m_context.getPhysicalDevice();

    const VkFormatFeatureFlags requiredFeatures =
        VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT |
        VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT;
    const VkFormatFeatureFlags preferredFeatures =
        requiredFeatures | VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;

    auto supports = [&](VkFormat format, VkFormatFeatureFlags features) {
        VkFormatProperties props;
        vkGetPhysicalDeviceFormatProperties(physicalDevice, format, &props);
        return (props.optimalTilingFeatures & features) == features;
    };

    for (VkFormat format : candidates) {
        if (supports(format, preferredFeatures)) {
            return format;
        }
    }

    for (VkFormat format : candidates) {
        if (supports(format, requiredFeatures)) {
            return format;
        }
    }

    throw std::runtime_error("failed to find supported format");
}

void ShadowMap::createImage() {
}

void ShadowMap::createSampler() {
}


void ShadowMap::createRenderPass() {
    // The shadow map has one depth attachment. It is stored in a sampled
    // layout when the pass ends so the main pass can read it.
    VkAttachmentDescription depthAttachment{};
    depthAttachment.format = m_format;
    depthAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    depthAttachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    depthAttachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    depthAttachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    depthAttachment.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    depthAttachment.finalLayout = SAMPLED_LAYOUT;

    VkAttachmentReference depthAttachmentRef{};
    depthAttachmentRef.attachment = 0;
    depthAttachmentRef.layout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;

    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.pDepthStencilAttachment = &depthAttachmentRef;

    VkSubpassDependency dependencies[2]{};
    dependencies[0].srcSubpass = VK_SUBPASS_EXTERNAL;
    dependencies[0].dstSubpass = 0;
    dependencies[0].srcStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
    dependencies[0].srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
    dependencies[0].dstStageMask = VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
    dependencies[0].dstAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;

    dependencies[1].srcSubpass = 0;
    dependencies[1].dstSubpass = VK_SUBPASS_EXTERNAL;
    dependencies[1].srcStageMask = VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
    dependencies[1].srcAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    dependencies[1].dstStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
    dependencies[1].dstAccessMask = VK_ACCESS_SHADER_READ_BIT;

    VkRenderPassCreateInfo renderPassInfo{};
    renderPassInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    renderPassInfo.attachmentCount = 1;
    renderPassInfo.pAttachments = &depthAttachment;
    renderPassInfo.subpassCount = 1;
    renderPassInfo.pSubpasses = &subpass;
    renderPassInfo.dependencyCount = 2;
    renderPassInfo.pDependencies = dependencies;

    if (vkCreateRenderPass(m_context.getDevice(), &renderPassInfo, nullptr, &m_renderPass) != VK_SUCCESS) {
        throw std::runtime_error("failed to create render pass");
    }
}

void ShadowMap::createFramebuffer() {
}

void ShadowMap::createPipeline(VkDescriptorSetLayout frameSetLayout) {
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
