
#include "Swapchain.hpp"

Swapchain::Swapchain(VulkanContext& context, Window& window) : m_context(context), m_window(window) {
    createSwapChain();
    createImageViews();
}

Swapchain::~Swapchain() {
    cleanup();
}

void Swapchain::createFrameBuffers(VkRenderPass renderPass) {

    if (!m_frameBuffers.empty()) {
        throw std::runtime_error("framebuffers already created");
    }

    createColorResources();
    createDepthResources();

    m_frameBuffers.resize(m_imageViews.size());

    for (size_t i = 0; i < m_imageViews.size(); i++) {
        std::vector<VkImageView> attachments;
        if (m_colorImage) {
            attachments.push_back(m_colorImage->getImageView());
        } else {
            attachments.push_back(m_imageViews[i]);   // colour attachment 0
        }
        attachments.push_back(m_depthImage->getImageView());
        if (m_colorImage) {
            attachments.push_back(m_imageViews[i]);   // resolve attachment 2
        }

        VkFramebufferCreateInfo frameBufferInfo{};
        frameBufferInfo.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
        frameBufferInfo.renderPass = renderPass;
        frameBufferInfo.attachmentCount = static_cast<uint32_t>(attachments.size());
        frameBufferInfo.pAttachments = attachments.data();
        frameBufferInfo.width = m_extent.width;
        frameBufferInfo.height = m_extent.height;
        frameBufferInfo.layers = 1;

        if (vkCreateFramebuffer(m_context.getDevice(), &frameBufferInfo, nullptr, &m_frameBuffers[i]) != VK_SUCCESS) {
            throw std::runtime_error("failed to create framebuffer");
        }
    }
}

void Swapchain::recreate(VkRenderPass renderPass) {
    cleanup();
    createSwapChain();
    createImageViews();
    createFrameBuffers(renderPass);
}

VkSwapchainKHR Swapchain::getHandle() const {
    return m_swapchain;
}

VkFormat Swapchain::getImageFormat() const {
    return m_imageFormat;
}

VkExtent2D Swapchain::getExtent() const {
    return m_extent;
}

const std::vector<VkImageView>& Swapchain::getImageViews() const {
    return m_imageViews;
}

const std::vector<VkFramebuffer>& Swapchain::getFrameBuffers() const {
    return m_frameBuffers;
}
