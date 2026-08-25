#include "Renderer.hpp"
#include "Swapchain.hpp"
#include "renderer/GlmTypes.hpp"
#include "renderer/VulkanContext.hpp"
#include <algorithm>
#include <glm/ext/matrix_float3x3.hpp>
#include <glm/ext/matrix_float4x4.hpp>
#include <glm/matrix.hpp>
#include <memory>
#include <vulkan/vulkan_core.h>

Renderer::Renderer(Window& window, VulkanContext& context)
    : m_window(window),
      m_context(context)
{
    // 1. Creates VkSwapchainKHR and swapchain image views only.
    m_swapchain = std::make_unique<Swapchain>(
        m_context,
        m_window
    );

    // 2. Descriptor set layout must exist before pipeline layout creation.
    m_descriptors = std::make_unique<DescriptorManager>(
        m_context,
        MAX_FRAMES_IN_FLIGHT
    );

    // 3. Pipeline/render pass can now use swapchain properties.
    const VkFormat depthFormat = m_context.findDepthFormat();

    m_pipeline = std::make_unique<Pipeline>(
        m_context,
        m_swapchain->getExtent(),
        m_swapchain->getImageFormat(),
        depthFormat,
        m_descriptors->getLayout()
    );

    // 4. Create depth/MSAA resources and framebuffers.
    m_swapchain->createFrameBuffers(m_pipeline->getRenderPass());

    // 5. Create scene resources after core rendering objects.
    //m_model = std::make_unique<Model>(
    //    m_context,
    //    "assets/models/viking_room.obj"
    //);

    // Continue initialization:
    createUniformBuffers();
    createTexture();
    configureDescriptorSets();
    createCommandBuffers();
    createSyncObjects();

    // 6. The UI layer goes last: it needs the render pass and the swapchain
    //    image count.
    const uint32_t minImageCount = std::max(
        2u,
        m_context.getSwapChainSupportDetails().capabilities.minImageCount
    );

    m_imgui = std::make_unique<ImGuiLayer>(
        m_context,
        m_window,
        m_pipeline->getRenderPass(),
        minImageCount,
        static_cast<uint32_t>(m_swapchain->getImageViews().size())
    );
}

Renderer::~Renderer() {
    m_context.waitIdle();

    // Before m_pipeline, whose render pass ImGui built its pipeline against,
    // and before m_context, which is a by-value member destroyed after this
    // body has run.
    m_imgui.reset();

    const VkDevice device = m_context.getDevice();

    for (VkSemaphore semaphore : m_renderFinishedSemaphores) {
        vkDestroySemaphore(device, semaphore, nullptr);
    }

    for (VkSemaphore semaphore : m_imageAvailableSemaphores) {
        vkDestroySemaphore(device, semaphore, nullptr);
    }

    for (VkFence fence : m_inFlightFences) {
        vkDestroyFence(device, fence, nullptr);
    }

    if (m_textureSampler != VK_NULL_HANDLE) {
        vkDestroySampler(device, m_textureSampler, nullptr);
        m_textureSampler = VK_NULL_HANDLE;
    }

    m_textureImage.reset();
    m_swapchain.reset();   // framebuffers before render pass
    m_pipeline.reset();
    m_descriptors.reset();
}

void Renderer::drawFrame(
    const Camera& camera, 
    const LightingSettings& lightingSettings,
    const Scene& scene
) {

    if (m_resetRequested) {
        m_resetRequested = false;
        resetRenderer();
        // The draw data just built belongs to the destroyed backend. Skip this
        // frame; the next one starts on the new ImGui layer.
        return;
    }

    // Close the UI frame here rather than at the recording site: ImGui asserts
    // if a NewFrame() is not matched by a Render() before the next NewFrame(),
    // and the VK_ERROR_OUT_OF_DATE_KHR path below returns early without ever
    // recording a command buffer.
    m_imgui->endFrame();

    VkDevice device = m_context.getDevice();
    vkWaitForFences(device, 1, &m_inFlightFences[m_currentFrame], VK_TRUE, UINT64_MAX);

    uint32_t imageIndex;
    VkResult result = vkAcquireNextImageKHR(
        device,
        m_swapchain->getHandle(),
        UINT64_MAX,
        m_imageAvailableSemaphores[m_currentFrame],
        VK_NULL_HANDLE,
        &imageIndex
    );

    if (result == VK_ERROR_OUT_OF_DATE_KHR) {
        recreateSwapchain();
        return;
    } else if (result != VK_SUCCESS && result != VK_SUBOPTIMAL_KHR) {
        throw std::runtime_error("failed to aquire swap chain image");
    }

    updateUniformBuffer(m_currentFrame, camera, lightingSettings);

    // only reset the fence if we are submitting work
    vkResetFences(device, 1, &m_inFlightFences[m_currentFrame]);

    vkResetCommandBuffer(m_commandBuffers[m_currentFrame], 0);
    recordCommandBuffer(m_commandBuffers[m_currentFrame], imageIndex, scene);

    VkSubmitInfo submitInfo{};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;

    VkSemaphore waitSemaphores[] = {m_imageAvailableSemaphores[m_currentFrame]};
    VkPipelineStageFlags waitStages[] = {VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT};
    submitInfo.waitSemaphoreCount = 1;
    submitInfo.pWaitSemaphores = waitSemaphores;
    submitInfo.pWaitDstStageMask = waitStages;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &m_commandBuffers[m_currentFrame];

    VkSemaphore signalSemaphores[] = {m_renderFinishedSemaphores[imageIndex]};
    submitInfo.signalSemaphoreCount = 1;
    submitInfo.pSignalSemaphores = signalSemaphores;


    if (vkQueueSubmit(m_context.getGraphicsQueue(), 1, &submitInfo, m_inFlightFences[m_currentFrame]) != VK_SUCCESS) {
        throw std::runtime_error("failed to submit draw command buffer");
    }

    VkPresentInfoKHR presentInfo{};
    presentInfo.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
    presentInfo.waitSemaphoreCount = 1;
    presentInfo.pWaitSemaphores = signalSemaphores;

    VkSwapchainKHR swapChains[] = {m_swapchain->getHandle()};
    presentInfo.swapchainCount = 1;
    presentInfo.pSwapchains = swapChains;
    presentInfo.pImageIndices = &imageIndex;
    presentInfo.pResults = nullptr;

    result = vkQueuePresentKHR(m_context.getPresentQueue(), &presentInfo);

    if (
        result == VK_ERROR_OUT_OF_DATE_KHR || 
        result == VK_SUBOPTIMAL_KHR ||
        m_window.wasBufferResized()
    ) {
        m_window.resetFrameBufferResizedFlag();
        recreateSwapchain();
    } else if (result != VK_SUCCESS) {
        throw std::runtime_error("failed to present swap chain image");
    }

    m_currentFrame = (m_currentFrame + 1) % MAX_FRAMES_IN_FLIGHT;
}

void Renderer::waitIdle() {
    m_context.waitIdle();
}

void Renderer::updateUniformBuffer(uint32_t currentFrame, const Camera& camera, const LightingSettings& lightingSettings) {
    const VkExtent2D extent = m_swapchain->getExtent();

    if (extent.height == 0) {
        return;
    }

    FrameUniforms ubo{};
    ubo.view = camera.getViewMatrix();
    ubo.projection = camera.getProjectionMatrix(
        static_cast<float>(extent.width) /
        static_cast<float>(extent.height)
    );
    ubo.cameraPosition = camera.getPosition();
    ubo.ambientColor = lightingSettings.ambientColor;
    ubo.ambientIntensity = lightingSettings.ambientIntensity;
    ubo.lightPosition = lightingSettings.lightPosition;
    ubo.lightColor = lightingSettings.lightColor;
    ubo.specularModel = (int)lightingSettings.specularModel;

    m_uniformBuffers[currentFrame].uploadData(&ubo, sizeof(ubo));
}

void Renderer::requestReset() {
    m_resetRequested = true;
}
