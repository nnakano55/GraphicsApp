#include <array>
#include "Renderer.hpp"
#include "Swapchain.hpp"
#include "renderer/GlmTypes.hpp"
#include "renderer/RenderStats.hpp"
#include "renderer/VulkanContext.hpp"
#include "utils/VulkanDebugUtils.hpp"
#include <algorithm>
#include <cstdint>
#include <glm/ext/matrix_float3x3.hpp>
#include <glm/ext/matrix_float4x4.hpp>
#include <glm/matrix.hpp>
#include <memory>
#include <string>
#include <utility>
#include <vector>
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
        MAX_FRAMES_IN_FLIGHT,
        64
    );

    // 3. Pipeline/render pass can now use swapchain properties.
    const VkFormat depthFormat = m_context.findDepthFormat();
    const std::array<VkDescriptorSetLayout, 2> layouts{
        m_descriptors->getFrameLayout(),
        m_descriptors->getMaterialLayout()
    };
    m_pipeline = std::make_unique<Pipeline>(
        m_context,
        m_swapchain->getExtent(),
        m_swapchain->getImageFormat(),
        depthFormat,
        layouts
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
    createMaterialBuffers();
    createTextureSampler();
    m_pendingTexture = createDefaultTexture();
    m_pendingNormalMap = createDefaultNormalMap();
    configureDescriptorSets();
    createCommandBuffers();
    createSyncObjects();

    m_gpuProfiler = std::make_unique<GpuProfiler>(m_context, MAX_FRAMES_IN_FLIGHT);

    VkPhysicalDeviceProperties properties{};
    vkGetPhysicalDeviceProperties(m_context.getPhysicalDevice(), &properties);
    m_maxMemoryAllocationCount = properties.limits.maxMemoryAllocationCount;

    nameDebugObjects();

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

    // Owns query pools on the device.
    m_gpuProfiler.reset();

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

    // Textures own Images, which need the device alive.
    m_frameTextures = {};
    m_frameNormalMaps = {};
    m_pendingTexture.reset();
    m_pendingNormalMap.reset();

    m_swapchain.reset();   // framebuffers before render pass
    m_pipeline.reset();
    m_descriptors.reset();
}

void Renderer::drawFrame(
    const Camera& camera, 
    const LightingSettings& lightingSettings,
    const Material& material,
    std::vector<ResolvedRenderObject> renderList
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

    // Reset here rather than in recordCommandBuffer(): the early returns below
    // would otherwise leave last frame's draw counts on screen for a frame
    // that drew nothing. The Tracy zones share the overlay's phase names.
    m_stats = {};

    const VkDevice device = m_context.getDevice();
    CpuTimer phaseTimer;

    {
        PROFILE_ZONE("Fence wait");
        vkWaitForFences(device, 1, &m_inFlightFences[m_currentFrame], VK_TRUE, UINT64_MAX);
    }
    m_stats.fenceWaitMs = phaseTimer.elapsedMs();

    // The first moment the fence proves this slot's previous timestamps are
    // written.
    m_gpuProfiler->collect(m_currentFrame);

    // The fence proves the GPU is done reading this frame's descriptor sets,
    // so this is the one point in the frame where rewriting them is legal.
    refreshMaterialTextures(m_currentFrame);

    uint32_t imageIndex;

    VkResult result;

    phaseTimer.restart();
    {
        PROFILE_ZONE("Acquire");
        result = vkAcquireNextImageKHR(
            device,
            m_swapchain->getHandle(),
            UINT64_MAX,
            m_imageAvailableSemaphores[m_currentFrame],
            VK_NULL_HANDLE,
            &imageIndex
        );
    }
    m_stats.acquireMs = phaseTimer.elapsedMs();

    if (result == VK_ERROR_OUT_OF_DATE_KHR) {
        recreateSwapchain();
        return;
    } else if (result != VK_SUCCESS && result != VK_SUBOPTIMAL_KHR) {
        throw std::runtime_error("failed to aquire swap chain image");
    }

    updateUniformBuffer(m_currentFrame, camera, lightingSettings);
    updateMaterialBuffer(m_currentFrame, material);

    // only reset the fence if we are submitting work
    vkResetFences(device, 1, &m_inFlightFences[m_currentFrame]);

    vkResetCommandBuffer(m_commandBuffers[m_currentFrame], 0);

    phaseTimer.restart();
    {
        PROFILE_ZONE("Record");
        recordCommandBuffer(m_commandBuffers[m_currentFrame], imageIndex, renderList);
    }
    m_stats.recordMs = phaseTimer.elapsedMs();

    phaseTimer.restart();
    PROFILE_ZONE("Submit + present");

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

    m_stats.submitPresentMs = phaseTimer.elapsedMs();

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

float Renderer::getAspectRatio() const {
    const VkExtent2D extent = m_swapchain->getExtent();

    if (extent.height == 0) {
        return 0.0f;
    }

    return static_cast<float>(extent.width) /
           static_cast<float>(extent.height);
}

void Renderer::updateUniformBuffer(
    uint32_t currentFrame,
    const Camera& camera,
    const LightingSettings& lightingSettings
) {
    const float aspectRatio = getAspectRatio();

    if (aspectRatio == 0.0f) {
        return;
    }

    FrameUniforms ubo{};
    ubo.view = camera.getViewMatrix();

    // Same call, same argument as the culling frustum in
    // Application::buildRenderList(). Route both through getAspectRatio() so
    // they cannot drift apart: a mismatch pops objects at the screen edge.
    ubo.projection = camera.getProjectionMatrix(aspectRatio);
    ubo.cameraPosition = camera.getPosition();
    ubo.ambientColor = lightingSettings.ambientColor;
    ubo.ambientIntensity = lightingSettings.ambientIntensity;
    ubo.lightDirection = LightingHelpers::DirectionToLight(
        lightingSettings.azimuthDeg,
        lightingSettings.elevationDeg
    );
    ubo.lightColor = lightingSettings.lightColor;
    ubo.specularModel = (int)lightingSettings.specularModel;

    // TODO(S7): lightViewProjection (computed by
    // Application, design rule 2), shadowParams, debugView.
    ubo.debugView = (int)lightingSettings.debugView;

    m_uniformBuffers[currentFrame].uploadData(&ubo, sizeof(ubo));
}

void Renderer::updateMaterialBuffer(uint32_t currentFrame, const Material& material) {
    MaterialUniform data = material.toUniform();
    m_materialUniformBuffers[currentFrame].uploadData(
        &data,
        sizeof(data)
    );
}

void Renderer::setTexture(std::shared_ptr<const Texture> texture) {
    if (texture == nullptr) {
        return;
    }
    
    m_pendingTexture = std::move(texture);
}

void Renderer::setNormalMap(std::shared_ptr<const Texture> texture) {
    if (texture == nullptr) {
        return;
    }
    
    m_pendingNormalMap = std::move(texture);
}

void Renderer::refreshMaterialTextures(uint32_t frameIndex) {
    if (m_frameTextures[frameIndex] == m_pendingTexture &&
        m_frameNormalMaps[frameIndex] == m_pendingNormalMap) {
        return;
    }

    // N4a: pass m_pendingNormalMap->getImageView() as binding 2 here too.
    m_descriptors->updateMaterialSet(
        m_materialDescriptorSets[frameIndex],
        m_materialUniformBuffers[frameIndex],
        sizeof(MaterialUniform),
        m_pendingTexture->getImageView(),
        m_pendingNormalMap->getImageView(),
        m_textureSampler
    );

    m_frameTextures[frameIndex] = m_pendingTexture;
    m_frameNormalMaps[frameIndex] = m_pendingNormalMap;
}


void Renderer::requestReset() {
    m_resetRequested = true;
}

ResourceStats Renderer::getResourceStats() const {
    ResourceStats stats{};

    // Image does its own vkAllocateMemory too and is not counted yet, so
    // liveDeviceAllocations undercounts until Image gets Buffer's counters.
    stats.liveBuffers = Buffer::liveCount();
    stats.liveBufferBytes = Buffer::liveBytes();

    stats.liveDeviceAllocations = stats.liveBuffers;
    stats.maxDeviceAllocations = m_maxMemoryAllocationCount;
    stats.descriptorSetsAllocated = m_descriptors->getAllocatedSetCount();
    stats.descriptorSetCapacity = m_descriptors->getSetCapacity();

    return stats;
}

void Renderer::nameDebugObjects() {
    const VkDevice device = m_context.getDevice();

    // Non-dispatchable handles are pointers on 64-bit, so reinterpret_cast is
    // the right conversion; see setDebugObjectName().
    auto name = [device](VkObjectType type, auto handle, const std::string& text) {
        setDebugObjectName(device, type, reinterpret_cast<uint64_t>(handle), text.c_str());
    };

    for (uint32_t i = 0; i < MAX_FRAMES_IN_FLIGHT; ++i) {
        const std::string index = std::to_string(i);
        name(VK_OBJECT_TYPE_BUFFER, m_uniformBuffers[i].getHandle(), "Frame UBO " + index);
        name(VK_OBJECT_TYPE_BUFFER, m_materialUniformBuffers[i].getHandle(), "Material UBO " + index);
        name(VK_OBJECT_TYPE_COMMAND_BUFFER, m_commandBuffers[i], "Frame command buffer " + index);
        name(VK_OBJECT_TYPE_FENCE, m_inFlightFences[i], "In-flight fence " + index);
    }

    name(VK_OBJECT_TYPE_SAMPLER, m_textureSampler, "Texture sampler");
    name(VK_OBJECT_TYPE_PIPELINE, m_pipeline->getHandle(), "Scene pipeline");
    name(VK_OBJECT_TYPE_PIPELINE_LAYOUT, m_pipeline->getLayout(), "Scene pipeline layout");
    name(VK_OBJECT_TYPE_RENDER_PASS, m_pipeline->getRenderPass(), "Main render pass");
}
