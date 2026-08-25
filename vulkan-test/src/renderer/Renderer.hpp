#pragma once

#include "../core/Window.hpp"
#include "scene/LightingSettings.hpp"
#include "GlmTypes.hpp"
#include "VulkanContext.hpp"
#include "Swapchain.hpp"
#include "Pipeline.hpp"
#include "Descriptor.hpp"
#include "Buffer.hpp"
#include "../scene/Model.hpp"
#include "../scene/Camera.hpp"
#include "../scene/Mesh.hpp"
#include "../ui/ImGuiLayer.hpp"
#include "scene/RenderObject.hpp"
#include "scene/Scene.hpp"
#include <glm/ext/matrix_float3x3.hpp>
#include <glm/ext/matrix_float4x4.hpp>
#include <glm/matrix.hpp>
#include <stb_image.h>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>
#include <vulkan/vulkan_core.h>

class Renderer {
public:
    Renderer(Window& window, VulkanContext& context);
    ~Renderer();

    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    void drawFrame(const Camera& camera, const LightingSettings& LightingSettings, const Scene& scene);
    void waitIdle();

    // Opens the UI frame. Must be called before any ImGui::* widget calls and
    // before io.WantCaptureMouse/WantCaptureKeyboard are read; drawFrame()
    // closes it again.
    void beginUiFrame() { 
        m_imgui->beginFrame(); 
    }

    void updateUniformBuffer(uint32_t currentFrame, const Camera& camera, const LightingSettings& LightingSettings);

    void requestReset();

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
        const Scene& scene
    ) {
        VkCommandBufferBeginInfo beginInfo{};
        beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        beginInfo.flags = 0;
        beginInfo.pInheritanceInfo = nullptr;

        if (vkBeginCommandBuffer(commandBuffer, &beginInfo) != VK_SUCCESS) {
            throw std::runtime_error("failed to begin recording command buffer");
        }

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

        VkDescriptorSet descriptorSet = m_descriptors->getSet(m_currentFrame);
        vkCmdBindDescriptorSets(
            commandBuffer,
            VK_PIPELINE_BIND_POINT_GRAPHICS,
            m_pipeline->getLayout(),
            0,
            1, 
            &descriptorSet,
            0,
            nullptr
        );

        for (const RenderObject& object : scene.objects()) {
            if (!object.model) {
                continue;
            }

            ObjectPushConstants constants{};
            constants.model = object.transform.matrix();
        
            const glm::mat3 normal3 = glm::transpose(glm::inverse(glm::mat3(constants.model)));

            constants.normal = glm::mat4(normal3);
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

        // The UI goes last so it composites over the scene inside the same
        // subpass. ImGui sets its own viewport and scissor, so the letterboxed
        // viewport above does not leak into it.
        m_imgui->recordDrawCommands(commandBuffer);

        vkCmdEndRenderPass(commandBuffer);

        if (vkEndCommandBuffer(commandBuffer) != VK_SUCCESS) {
            throw std::runtime_error("failed to record command buffer");
        }
    }

    void drawModel(VkCommandBuffer commandBuffer, Model& model) {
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

            vkCmdBindIndexBuffer(
                commandBuffer,
                mesh.getIndexBuffer(),
                0,                  // byte offset
                VK_INDEX_TYPE_UINT32
            );

            vkCmdDrawIndexed(
                commandBuffer,
                mesh.getIndexCount(),
                1,                  // instance count
                0,                  // first index
                0,                  // vertex offset
                0                   // first instance
            );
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

    void createTexture() {
        const std::string TEXTURE_PATH = "assets/textures/viking_room.png";

        int texWidth, texHeight, texChannels;
        stbi_uc* pixels = stbi_load(TEXTURE_PATH.c_str(), &texWidth, &texHeight, &texChannels, STBI_rgb_alpha);
        VkDeviceSize imageSize = texWidth * texHeight * 4;

        // log2 calulates how many times the dimentions can be divided by 2
        // floor handlers cases where largest dimention is not a power of 2
        // 1 is added at the end so that the original image has a mip level of its own
        uint32_t mipLevels = static_cast<uint32_t>(std::floor(log2(std::max(texWidth, texHeight)))) + 1;

        if (!pixels) {
            throw std::runtime_error("failed to load texture image");
        }

        Buffer staging(
            m_context,
            imageSize,
            VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
            VK_MEMORY_PROPERTY_HOST_COHERENT_BIT
        );

        staging.uploadData(pixels, imageSize);

        m_textureImage = std::make_unique<Image>(
            m_context,
            static_cast<uint32_t>(texWidth),
            static_cast<uint32_t>(texHeight),
            VK_FORMAT_R8G8B8A8_SRGB,
            VK_IMAGE_TILING_OPTIMAL,
            VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
            VK_IMAGE_USAGE_TRANSFER_DST_BIT |
            VK_IMAGE_USAGE_SAMPLED_BIT,
            VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
            VK_IMAGE_ASPECT_COLOR_BIT,
            mipLevels
        );

        m_context.transitionImageLayout(
            m_textureImage->getImage(),
            VK_FORMAT_R8G8B8A8_SRGB,
            VK_IMAGE_LAYOUT_UNDEFINED,
            VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            mipLevels
        );

        m_context.copyBufferToImage(
            staging.getHandle(),
            m_textureImage->getImage(),
            static_cast<uint32_t>(texWidth),
            static_cast<uint32_t>(texHeight)
        );

        m_context.generateMipmaps(
            m_textureImage->getImage(),
            VK_FORMAT_R8G8B8A8_SRGB,
            texWidth,
            texHeight,
            mipLevels
        );

        stbi_image_free(pixels);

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
            m_descriptors->updateDescriptorSet(
                i,
                m_uniformBuffers[i],
                sizeof(FrameUniforms),
                m_textureImage->getImageView(),
                m_textureSampler
            );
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
        m_pipeline = std::make_unique<Pipeline>(
            m_context,
            m_swapchain->getExtent(),
            m_swapchain->getImageFormat(),
            m_context.findDepthFormat(),
            m_descriptors->getLayout()
        );

        // Allocates the MSAA colour and depth attachments at the context's current
        // sample count, then the framebuffers.
        m_swapchain->createFrameBuffers(m_pipeline->getRenderPass());
    }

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
    Window& m_window;
    VulkanContext& m_context;

    std::unique_ptr<Swapchain> m_swapchain;
    std::unique_ptr<DescriptorManager> m_descriptors;
    std::unique_ptr<Pipeline> m_pipeline;
    std::unique_ptr<ImGuiLayer> m_imgui;

    std::vector<VkCommandBuffer> m_commandBuffers;

    std::vector<Buffer> m_uniformBuffers;

    std::vector<VkSemaphore> m_imageAvailableSemaphores;
    std::vector<VkSemaphore> m_renderFinishedSemaphores;
    std::vector<VkFence> m_inFlightFences;

    std::unique_ptr<Image> m_textureImage;
    VkSampler m_textureSampler = VK_NULL_HANDLE;

    uint32_t m_currentFrame = 0;
    bool m_resetRequested = false;

    float m_ambient = 0.2f;

};

