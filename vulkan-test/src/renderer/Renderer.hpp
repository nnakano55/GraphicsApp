#pragma once

#include "../core/Window.hpp"
#include "scene/LightingSettings.hpp"
#include "GlmTypes.hpp"
#include "VulkanContext.hpp"
#include "Swapchain.hpp"
#include "Pipeline.hpp"
#include "Descriptor.hpp"
#include "Buffer.hpp"
#include "Texture.hpp"
#include "GpuProfiler.hpp"
#include "RenderStats.hpp"
#include "../utils/CpuTimer.hpp"
#include "../utils/Profile.hpp"
#include "../scene/Model.hpp"
#include "../scene/Camera.hpp"
#include "../scene/Mesh.hpp"
#include "../ui/ImGuiLayer.hpp"
#include <glm/ext/matrix_float3x3.hpp>
#include <glm/ext/matrix_float4x4.hpp>
#include <glm/matrix.hpp>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>
#include <vulkan/vulkan_core.h>

struct ResolvedRenderObject {
    std::shared_ptr<const Model> model;
    glm::mat4 modelMatrix;
    glm::mat4 normalMatrix;
};

class Renderer {
public:
    Renderer(Window& window, VulkanContext& context);
    ~Renderer();

    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    void drawFrame(
        const Camera& camera,
        const LightingSettings& LightingSettings,
        const Material& material,
    // TODO(S5): + const std::vector<ResolvedRenderObject>& shadowCasters - NOT
    // the camera-culled list: an object behind the camera still casts into
    // view. By const&; leave renderList's copy for the profiling
    // investigation.
        std::vector<ResolvedRenderObject> renderList
    );

    void waitIdle();

    // Opens the UI frame. Must be called before any ImGui::* widget calls and
    // before io.WantCaptureMouse/WantCaptureKeyboard are read; drawFrame()
    // closes it again.
    void beginUiFrame() { 
        m_imgui->beginFrame(); 
    }

    // Aspect ratio of the swapchain, i.e. exactly what updateUniformBuffer()
    // feeds Camera::getProjectionMatrix(). Application needs it to build a
    // culling frustum that matches the one the vertex shader sees.
    // Returns 0.0f while the extent has zero height (minimized window).
    float getAspectRatio() const;

    void updateUniformBuffer(uint32_t currentFrame, const Camera& camera, const LightingSettings& LightingSettings);
    void updateMaterialBuffer(uint32_t currentFrame, const Material& material);

    // Hands the renderer a texture that AssetManager has already uploaded.
    // Takes effect over the next MAX_FRAMES_IN_FLIGHT frames, as each frame's
    // descriptor set comes free; never stalls the device.
    void setTexture(std::shared_ptr<const Texture> texture);

    // TODO(N3c): setNormalMap(), same contract as setTexture().
    void setNormalMap(std::shared_ptr<const Texture> texture);

    void requestReset();

    // Profiling read-backs, for the overlay. getStats() describes the most
    // recent drawFrame(); GPU timings lag it by MAX_FRAMES_IN_FLIGHT frames
    // (see GpuProfiler.hpp).
    const RenderStats& getStats() const { return m_stats; }
    ResourceStats getResourceStats() const;
    const std::vector<GpuScopeTiming>& getGpuTimings() const { return m_gpuProfiler->getResults(); }
    bool isGpuProfilingSupported() const { return m_gpuProfiler->isSupported(); }

private:
    void createCommandBuffers() {
        m_commandBuffers.resize(MAX_FRAMES_IN_FLIGHT);
        VkCommandBufferAllocateInfo allocInfo{};
        allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        allocInfo.commandPool = m_context.getCommandPool();
        allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        allocInfo.commandBufferCount = (uint32_t) m_commandBuffers.size();

        if (vkAllocateCommandBuffers(m_context.getDevice(), &allocInfo, m_commandBuffers.data()) != VK_SUCCESS) {
            throw std::runtime_error("failed to allocate command buffer");
        }
    }

    void createMaterialBuffers() {
        m_materialUniformBuffers.clear();
        m_materialUniformBuffers.reserve(MAX_FRAMES_IN_FLIGHT);

        for (uint32_t i = 0; i < MAX_FRAMES_IN_FLIGHT; ++i) {
            m_materialUniformBuffers.emplace_back(
                m_context,
                sizeof(MaterialUniform),
                VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                VK_MEMORY_PROPERTY_HOST_COHERENT_BIT
            );
        }
    }

    void createSyncObjects() {

        m_imageAvailableSemaphores.assign(
            MAX_FRAMES_IN_FLIGHT,
            VK_NULL_HANDLE
        );

        m_inFlightFences.assign(
            MAX_FRAMES_IN_FLIGHT,
            VK_NULL_HANDLE
        );

        m_renderFinishedSemaphores.assign(
            m_swapchain->getImageViews().size(),
            VK_NULL_HANDLE
        );

        m_imageAvailableSemaphores.resize(MAX_FRAMES_IN_FLIGHT);
        // renderFinished is used as the present wait semaphore, so it must be
        // per swapchain image (indexed by imageIndex), not per frame in flight.
        size_t swapchainSize = m_swapchain->getImageViews().size();
        m_renderFinishedSemaphores.resize(swapchainSize);
        m_inFlightFences.resize(MAX_FRAMES_IN_FLIGHT);

        VkSemaphoreCreateInfo semaphoreInfo{};
        semaphoreInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;

        VkFenceCreateInfo fenceInfo{};
        fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        fenceInfo.flags = VK_FENCE_CREATE_SIGNALED_BIT;

        VkDevice device = m_context.getDevice();

        for (size_t i = 0; i < MAX_FRAMES_IN_FLIGHT; i++) {
            if (vkCreateSemaphore(device, &semaphoreInfo, nullptr, &m_imageAvailableSemaphores[i]) != VK_SUCCESS
                || vkCreateFence(device, &fenceInfo, nullptr, &m_inFlightFences[i]) != VK_SUCCESS) {
                throw std::runtime_error("failed to create synchronization object for a frame");
            }
        }

        for (size_t i = 0; i < swapchainSize; i++) {
            if (vkCreateSemaphore(device, &semaphoreInfo, nullptr, &m_renderFinishedSemaphores[i]) != VK_SUCCESS) {
                throw std::runtime_error("failed to create render-finished semaphore");
            }
        }
    }

    void recordCommandBuffer(
        VkCommandBuffer commandBuffer,
        uint32_t imageIndex,
        const std::vector<ResolvedRenderObject> renderList
    ) {
        VkCommandBufferBeginInfo beginInfo{};
        beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        beginInfo.flags = 0;
        beginInfo.pInheritanceInfo = nullptr;

        if (vkBeginCommandBuffer(commandBuffer, &beginInfo) != VK_SUCCESS) {
            throw std::runtime_error("failed to begin recording command buffer");
        }

        // First command in the buffer, outside the render pass: query resets
        // are illegal inside one.
        m_gpuProfiler->beginFrame(commandBuffer, m_currentFrame);

        m_stats.objects = static_cast<uint32_t>(renderList.size());

        const auto& swapChainFrameBuffers = m_swapchain->getFrameBuffers();
        VkExtent2D swapChainExtent = m_swapchain->getExtent();

        VkRenderPassBeginInfo renderPassInfo{};
        renderPassInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
        renderPassInfo.renderPass = m_pipeline->getRenderPass();
        renderPassInfo.framebuffer = swapChainFrameBuffers[imageIndex];
        renderPassInfo.renderArea.offset = {0, 0};
        renderPassInfo.renderArea.extent = swapChainExtent;

        std::array<VkClearValue, 2> clearValues{};
        clearValues[0].color = {{0.0f, 0.0f, 0.0f, 1.0f}};
        clearValues[1].depthStencil = {1.0f, 0};

        renderPassInfo.clearValueCount = static_cast<uint32_t>(clearValues.size());
        renderPassInfo.pClearValues = clearValues.data();

        VkPipeline graphicsPipeline = m_pipeline->getHandle();

        // TODO(S6): the shadow pass goes here, before the main render pass and
        // inside the "Frame" zone - move frameZone out so it wraps both:
        //   GpuZone "Shadow" { begin shadow render pass, bind shadow pipeline,
        //   viewport/scissor = shadow map size (dynamic state carries over
        //   between passes!), vkCmdSetDepthBias, bind set 0, draw every
        //   caster, end }. Doc: C8, S6.
        {
            // Whole-frame zone. Its own block so it closes before
            // vkEndCommandBuffer: a timestamp written after End is an error.
            GpuZone frameZone(*m_gpuProfiler, commandBuffer, m_currentFrame, "Frame");

            vkCmdBeginRenderPass(commandBuffer, &renderPassInfo, VK_SUBPASS_CONTENTS_INLINE);
            vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, graphicsPipeline);

            // Letterbox/pillarbox the viewport to a fixed aspect ratio so the
            // geometry renders correctly regardless of the actual window size
            // (the compositor may size the window to anything; we don't fight it).
            float targetAspect = static_cast<float>(m_window.getWidth()) / static_cast<float>(m_window.getHeight());
            float w = static_cast<float>(swapChainExtent.width);
            float h = static_cast<float>(swapChainExtent.height);
            float vpW = w, vpH = h, vpX = 0.0f, vpY = 0.0f;
            if (w / h > targetAspect) { // window too wide -> pillarbox (bars left/right)
                vpW = h * targetAspect;
                vpX = (w - vpW) * 0.5f;
            } else {                    // window too tall -> letterbox (bars top/bottom)
                vpH = w / targetAspect;
                vpY = (h - vpH) * 0.5f;
            }

            VkViewport viewport{};
            viewport.x = vpX;
            viewport.y = vpY;
            viewport.width = vpW;
            viewport.height = vpH;
            viewport.minDepth = 0.0f;
            viewport.maxDepth = 1.0f;
            vkCmdSetViewport(commandBuffer, 0, 1, &viewport);

            VkRect2D scissor{};
            scissor.offset = {0, 0};
            scissor.extent = swapChainExtent;
            vkCmdSetScissor(commandBuffer, 0, 1, &scissor);

            std::array<VkDescriptorSet, 2> descriptorSets{
                m_descriptors->getFrameSet(m_currentFrame),
                m_materialDescriptorSets.at(m_currentFrame)
            };

            vkCmdBindDescriptorSets(
                commandBuffer,
                VK_PIPELINE_BIND_POINT_GRAPHICS,
                m_pipeline->getLayout(),
                0,
                static_cast<uint32_t>(descriptorSets.size()),
                descriptorSets.data(),
                0,
                nullptr
            );

            // Scene vs ImGui is the first split worth having: the overlay
            // itself is not free. Both zones open and close inside the render
            // pass, as their debug labels must.
            {
                GpuZone sceneZone(*m_gpuProfiler, commandBuffer, m_currentFrame, "Scene");

                for (const ResolvedRenderObject& object : renderList) {
                    if (!object.model) {
                        continue;
                    }

                    ObjectPushConstants constants{};
                    constants.model = object.modelMatrix;
                    constants.normal = object.normalMatrix;

                    vkCmdPushConstants(
                        commandBuffer,
                        m_pipeline->getLayout(),
                        VK_SHADER_STAGE_VERTEX_BIT,
                        0,
                        sizeof(ObjectPushConstants),
                        &constants
                    );

                    drawModel(commandBuffer, *object.model);
                }
            }

            // The UI goes last so it composites over the scene inside the same
            // subpass. ImGui sets its own viewport and scissor, so the letterboxed
            // viewport above does not leak into it.
            {
                GpuZone imguiZone(*m_gpuProfiler, commandBuffer, m_currentFrame, "ImGui");
                m_imgui->recordDrawCommands(commandBuffer);
            }

            vkCmdEndRenderPass(commandBuffer);
        }

        if (vkEndCommandBuffer(commandBuffer) != VK_SUCCESS) {
            throw std::runtime_error("failed to record command buffer");
        }
    }

    // TODO(S6): shadow draws must not land in drawCalls/triangles - count them
    // in RenderStats::shadowDrawCalls/shadowTriangles instead.
    void drawModel(VkCommandBuffer commandBuffer, const Model& model) {
        // Counted at each vkCmd* call, not per mesh up front, so the numbers
        // stay true the day a draw is skipped or batched. Triangle-list
        // topology only - true for the one pipeline here.
        for (const Mesh& mesh : model.getMeshes()) {
            VkBuffer vertexBuffer = mesh.getVertexBuffer();
            constexpr VkDeviceSize vertexOffset = 0;

            vkCmdBindVertexBuffers(
                commandBuffer,
                0,                  // first binding
                1,                  // buffer count
                &vertexBuffer,
                &vertexOffset
            );
            m_stats.vertexBufferBinds++;

            vkCmdBindIndexBuffer(
                commandBuffer,
                mesh.getIndexBuffer(),
                0,                  // byte offset
                VK_INDEX_TYPE_UINT32
            );
            m_stats.indexBufferBinds++;

            vkCmdDrawIndexed(
                commandBuffer,
                mesh.getIndexCount(),
                1,                  // instance count
                0,                  // first index
                0,                  // vertex offset
                0                   // first instance
            );
            m_stats.drawCalls++;
            m_stats.triangles += mesh.getIndexCount() / 3;
        }
    }

    void recreateSwapchain() {
        waitWhileMinimized();

        // Required before destroying the old swapchain resources and semaphores.
        m_context.waitIdle();

        m_swapchain->recreate(
            m_pipeline->getRenderPass()
        );

        recreateRenderFinishedSemaphores();
    }

    void createUniformBuffers() {
        m_uniformBuffers.clear();
        m_uniformBuffers.reserve(MAX_FRAMES_IN_FLIGHT);

        for (uint32_t i = 0; i < MAX_FRAMES_IN_FLIGHT; ++i) {
            m_uniformBuffers.emplace_back(
                m_context,
                sizeof(FrameUniforms),
                VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                VK_MEMORY_PROPERTY_HOST_COHERENT_BIT
            );
        }
    }

    // A single texel, so the material descriptor is valid before any file has
    // been chosen. 126 is the current grey placeholder; 255 everywhere would
    // make sampling a no-op against baseColor instead.
    // TODO(N3c): createDefaultNormalMap() - 1x1 {128, 128, 255, 255}, UNORM.
    // Decodes to (0, 0, 1): "unchanged vertex normal", so a scene with no
    // normal map looks exactly like today. Doc: design rule 1.
    std::shared_ptr<Texture> createDefaultTexture() {
        CpuTextureData data;
        data.width = 1;
        data.height = 1;
        data.pixels = {126, 126, 126, 126};

        return std::make_shared<Texture>(m_context, data, ColorSpace::Srgb);
    }
    
    std::shared_ptr<Texture> createDefaultNormalMap() {
        CpuTextureData data;
        data.width = 1;
        data.height = 1;
        data.pixels = {128, 128, 255, 255};

        return std::make_shared<Texture>(m_context, data, ColorSpace::Linear);
    }

    // Rebinds frame `frameIndex`'s material set to m_pendingTexture, if it is
    // not already bound to it. Defined in Renderer.cpp.
    // TODO(N3c): compare BOTH textures against what this frame's set
    // references, and rewrite the set if either differs.
    void refreshMaterialTextures(uint32_t frameIndex);

    void createTextureSampler() {
        VkPhysicalDeviceProperties properties{};
        vkGetPhysicalDeviceProperties(m_context.getPhysicalDevice(), &properties);

        VkSamplerCreateInfo samplerInfo{};
        samplerInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
        samplerInfo.magFilter = VK_FILTER_LINEAR;
        samplerInfo.minFilter = VK_FILTER_LINEAR;
        samplerInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT;
        samplerInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_REPEAT;
        samplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
        samplerInfo.anisotropyEnable = VK_TRUE;
        samplerInfo.maxAnisotropy = properties.limits.maxSamplerAnisotropy;
        samplerInfo.borderColor = VK_BORDER_COLOR_INT_OPAQUE_BLACK;
        samplerInfo.unnormalizedCoordinates = VK_FALSE;
        samplerInfo.compareEnable = VK_FALSE;
        samplerInfo.compareOp = VK_COMPARE_OP_ALWAYS;
        samplerInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
        samplerInfo.minLod = 0.0f;
        samplerInfo.maxLod = VK_LOD_CLAMP_NONE;
        samplerInfo.mipLodBias = 0.0f;

        if (vkCreateSampler(m_context.getDevice(), &samplerInfo, nullptr, &m_textureSampler) != VK_SUCCESS) {
            throw std::runtime_error("failed to create texture sampler");
        }
    }

    void configureDescriptorSets() {
        for (uint32_t i = 0; i < MAX_FRAMES_IN_FLIGHT; ++i) {
            m_descriptors->updateFrameSet(
                i,
                m_uniformBuffers[i],
                sizeof(FrameUniforms)
            );
        }

        m_materialDescriptorSets = m_descriptors->allocateMaterialSets(MAX_FRAMES_IN_FLIGHT);

        // Nothing is in flight yet during construction, so every frame can be
        // bound up front. After this, rebinding only ever happens through
        // refreshMaterialTexture() behind that frame's fence.
        for (uint32_t i = 0; i < MAX_FRAMES_IN_FLIGHT; ++i) {
            m_descriptors->updateMaterialSet(
                m_materialDescriptorSets[i],
                m_materialUniformBuffers[i],
                sizeof(MaterialUniform),
                m_pendingTexture->getImageView(),
                m_pendingNormalMap->getImageView(),
                m_textureSampler
            );

            m_frameTextures[i] = m_pendingTexture;
            m_frameNormalMaps[i] = m_pendingNormalMap;
        }
    }


    void recreateRenderFinishedSemaphores() {
        const VkDevice device = m_context.getDevice();

        // recreateSwapchain() waits for the device to become idle before calling
        // this method, so none of these semaphores are still in use.
        for (VkSemaphore semaphore : m_renderFinishedSemaphores) {
            if (semaphore != VK_NULL_HANDLE) {
                vkDestroySemaphore(device, semaphore, nullptr);
            }
        }

        m_renderFinishedSemaphores.clear();

        const std::size_t imageCount =
            m_swapchain->getImageViews().size();

        if (imageCount == 0) {
            throw std::runtime_error(
                "Cannot create render-finished semaphores for an empty swapchain"
            );
        }

        // Initialize handles to null so partial-failure cleanup is safe.
        m_renderFinishedSemaphores.assign(
            imageCount,
            VK_NULL_HANDLE
        );

        VkSemaphoreCreateInfo semaphoreInfo{};
        semaphoreInfo.sType =
            VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;

        for (std::size_t i = 0; i < imageCount; ++i) {
            if (vkCreateSemaphore(
                device,
                &semaphoreInfo,
                nullptr,
                &m_renderFinishedSemaphores[i]
            ) != VK_SUCCESS) {

                // Clean up semaphores created earlier in this loop.
                for (VkSemaphore createdSemaphore
                : m_renderFinishedSemaphores) {
                    if (createdSemaphore != VK_NULL_HANDLE) {
                        vkDestroySemaphore(
                            device,
                            createdSemaphore,
                            nullptr
                        );
                    }
                }

                m_renderFinishedSemaphores.clear();

                throw std::runtime_error(
                    "Failed to recreate render-finished semaphores"
                );
            }
        }
    }

    void createRenderTargets() {
        m_swapchain = std::make_unique<Swapchain>(m_context, m_window);
        const std::array<VkDescriptorSetLayout, 2> layouts{
            m_descriptors->getFrameLayout(),
            m_descriptors->getMaterialLayout()
        };
        m_pipeline = std::make_unique<Pipeline>(
            m_context,
            m_swapchain->getExtent(),
            m_swapchain->getImageFormat(),
            m_context.findDepthFormat(),
            layouts
        );

        // Allocates the MSAA colour and depth attachments at the context's current
        // sample count, then the framebuffers.
        m_swapchain->createFrameBuffers(m_pipeline->getRenderPass());
    }

    // Names the long-lived objects so RenderDoc and the validation layers show
    // "Frame UBO 0" instead of a raw handle. Defined in Renderer.cpp. Called
    // again after resetRenderer(), which recreates the pipeline.
    void nameDebugObjects();

    void createImGuiLayer() {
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

    void resetRenderer() {
        waitWhileMinimized();
        m_context.waitIdle();

        // Reverse dependency order. ImGui built its pipeline against the render
        // pass, and the framebuffers reference it too, so both die before
        // m_pipeline that owns it.
        m_imgui.reset();
        m_swapchain.reset();
        m_pipeline.reset();

        createRenderTargets();

        // Swapchain image count may differ, and renderFinished is indexed by
        // image index.
        recreateRenderFinishedSemaphores();

        createImGuiLayer();

        nameDebugObjects();
    }

    void waitWhileMinimized() {
        int width = 0;
        int height = 0;

        glfwGetFramebufferSize(
            m_window.getHandle(),
            &width,
            &height
        );

        while (width == 0 || height == 0) {
            glfwWaitEvents();

            glfwGetFramebufferSize(
                m_window.getHandle(),
                &width,
                &height
            );
        }
    }

private:
    static constexpr int MAX_FRAMES_IN_FLIGHT = 2;
    static constexpr uint32_t MAX_MATERIALS = 64;
    Window& m_window;
    VulkanContext& m_context;

    std::unique_ptr<Swapchain> m_swapchain;
    std::unique_ptr<DescriptorManager> m_descriptors;
    std::unique_ptr<Pipeline> m_pipeline;
    std::unique_ptr<ImGuiLayer> m_imgui;
    std::unique_ptr<GpuProfiler> m_gpuProfiler;
    // TODO(S6): std::unique_ptr<ShadowMap> m_shadowMap - created after
    // m_descriptors (uses its frame layout), destroyed before it, and NOT
    // touched by resetRenderer(): it depends on neither swapchain nor MSAA.

    RenderStats m_stats;
    uint32_t m_maxMemoryAllocationCount = 0;

    std::vector<VkCommandBuffer> m_commandBuffers;

    std::vector<Buffer> m_uniformBuffers;

    std::vector<VkSemaphore> m_imageAvailableSemaphores;
    std::vector<VkSemaphore> m_renderFinishedSemaphores;
    std::vector<VkFence> m_inFlightFences;

    // What setTexture() wants bound. Swapped on the main thread at any time.
    std::shared_ptr<const Texture> m_pendingTexture;

    // What each frame's material descriptor set actually references. Holding a
    // shared_ptr per slot keeps a replaced texture alive until every frame has
    // been rebound off it, which is what makes the swap stall-free.
    std::array<std::shared_ptr<const Texture>, MAX_FRAMES_IN_FLIGHT> m_frameTextures;

    std::shared_ptr<const Texture> m_pendingNormalMap;
    std::array<std::shared_ptr<const Texture>, MAX_FRAMES_IN_FLIGHT> m_frameNormalMaps;

    // One sampler shared by every texture; outlives all of them.
    VkSampler m_textureSampler = VK_NULL_HANDLE;

    uint32_t m_currentFrame = 0;
    bool m_resetRequested = false;

    float m_ambient = 0.2f;

    std::vector<Buffer> m_materialUniformBuffers;
    std::vector<VkDescriptorSet> m_materialDescriptorSets;

};

