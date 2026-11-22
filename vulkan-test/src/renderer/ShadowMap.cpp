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
    // TODO(S2): see the header.
    
    const std::vector<VkFormat> candidates = {VK_FORMAT_D32_SFLOAT, VK_FORMAT_D16_UNORM};

    VkPhysicalDevice physicalDevice = m_context.getPhysicalDevice();

    VkImageTiling tiling = VK_IMAGE_TILING_OPTIMAL;

    VkFormatFeatureFlags features = VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT;

    // reused code from VulkanContext.cpp, might make it a reuseable static helper method
    // also is this even correct?
    for(VkFormat format : candidates) {
        VkFormatProperties props;
        vkGetPhysicalDeviceFormatProperties(physicalDevice, format, &props);

        if (tiling == VK_IMAGE_TILING_LINEAR && (props.linearTilingFeatures & features) == features) {
            return format;
        } else if (tiling == VK_IMAGE_TILING_OPTIMAL && (props.optimalTilingFeatures & features) == features) {
            return format;
        }

    }

    throw std::runtime_error("failed to find supported format");
}

void ShadowMap::createImage() {
    // TODO(S2): see the header.
}

void ShadowMap::createSampler() {
    // TODO(S2): see the header.
}


// TODO(S3a): one depth attachment (CLEAR / STORE, UNDEFINED ->
// SAMPLED_LAYOUT), no colour attachments, and BOTH external
// dependencies - comment every field with what it protects. Doc: C3.
void ShadowMap::createRenderPass() {
    // copied from Pipeline.cpp, pretty clueless honestly
    // I don't think it makes sense to have msaa samples on shadow mapping, unless I'm wrong
    //VkSampleCountFlagBits msaaSamples = m_context.getMsaaSamples();
    //const bool useResolve = msaaSamples != VK_SAMPLE_COUNT_1_BIT;
    // TODO: remove unnecessary code

    // I have no idea if this is correct
    const VkFormat depthFormat = m_context.findDepthFormat();

    // keep one depth attachment
    VkAttachmentDescription depthAttachment{};
    depthAttachment.format = depthFormat; // but what is the format?
    depthAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    depthAttachment.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    depthAttachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    depthAttachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    depthAttachment.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    depthAttachment.finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;

    VkAttachmentReference depthAttachmentRef{};
    depthAttachmentRef.attachment = 1;
    depthAttachmentRef.layout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;

    VkAttachmentReference colorAttachmentResolveRef{};
    colorAttachmentResolveRef.attachment = 2;
    colorAttachmentResolveRef.layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;

    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.pDepthStencilAttachment = &depthAttachmentRef;

    VkSubpassDependency dependency{};
    dependency.srcSubpass = VK_SUBPASS_EXTERNAL;
    dependency.dstSubpass = 0;
    dependency.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
    dependency.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    dependency.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
    dependency.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;

    std::vector<VkAttachmentDescription> attachments {depthAttachment};
    VkRenderPassCreateInfo renderPassInfo{};
    renderPassInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    renderPassInfo.attachmentCount = static_cast<uint32_t>(attachments.size());
    renderPassInfo.pAttachments = attachments.data();
    renderPassInfo.subpassCount = 1;
    renderPassInfo.pSubpasses = &subpass;
    renderPassInfo.dependencyCount = 1;
    renderPassInfo.pDependencies = &dependency;

    if (vkCreateRenderPass(m_context.getDevice(), &renderPassInfo, nullptr, &m_renderPass) != VK_SUCCESS) {
        throw std::runtime_error("failed to create render pass");
    }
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
