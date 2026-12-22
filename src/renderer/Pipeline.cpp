
#include <array>
#include "Pipeline.hpp"
#include "VulkanContext.hpp"
#include <stdexcept>

Pipeline::Pipeline(
    VulkanContext& context,
    VkExtent2D swapchainExtent,
    VkFormat swapchainImageFormat,
    VkFormat depthFormat,
    const std::array<VkDescriptorSetLayout, 2>& descriptorSetLayouts
) : m_context(context) {
    try {
        createRenderPass(swapchainImageFormat, depthFormat);
        createGraphicsPipeline(swapchainExtent, descriptorSetLayouts);
    } catch (const std::exception& e) {
        cleanup();
        throw std::runtime_error(
            std::string("failed to createGraphicsPipeline: ") + e.what()
        );
    }
}

Pipeline::~Pipeline() {
    cleanup();
}

VkRenderPass Pipeline::getRenderPass() const {
    return m_renderPass;
}

VkPipelineLayout Pipeline::getLayout() const {
    return m_pipelineLayout;
}

VkPipeline Pipeline::getHandle() const {
    return m_pipeline;
}
