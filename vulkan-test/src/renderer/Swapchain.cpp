
#include "Swapchain.hpp"

Swapchain::Swapchain(VulkanContext& context, Window& window, VkRenderPass renderPass) : m_context(context), m_window(window) {
    createSwapChain();
    createImageViews();
}

Swapchain::~Swapchain() {
    cleanup();
}

void Swapchain::recreate(VkRenderPass renderPass) {
    cleanup();
    createSwapChain();
    createImageViews();
    createColorResources();
    createDepthResources();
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
