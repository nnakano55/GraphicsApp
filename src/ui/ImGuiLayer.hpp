#pragma once

#include "../renderer/VulkanContext.hpp"

#include <cstdint>
#include <vulkan/vulkan.h>

class Window;

// Owns the Dear ImGui context, its GLFW and Vulkan backends, and the descriptor
// pool those backends allocate texture sets from. Same RAII contract as
// Swapchain/Pipeline/DescriptorManager: construct to initialize, destroy to tear
// down.
//
// Takes a bare VkRenderPass rather than a Pipeline reference so this header does
// not have to include Pipeline.hpp.
class ImGuiLayer {
public:
    ImGuiLayer(
        VulkanContext& context,
        Window& window,
        VkRenderPass renderPass,
        uint32_t minImageCount,
        uint32_t imageCount
    );
    ~ImGuiLayer();

    ImGuiLayer(const ImGuiLayer&) = delete;
    ImGuiLayer& operator=(const ImGuiLayer&) = delete;

    // Opens a UI frame. Must run before any ImGui::* widget calls and before
    // io.WantCaptureMouse/WantCaptureKeyboard are read, since those are
    // recomputed inside ImGui::NewFrame().
    void beginFrame();

    // Turns this frame's widget calls into draw data. Every beginFrame() must be
    // matched by exactly one endFrame() before the next beginFrame(), even if
    // the frame is subsequently dropped.
    void endFrame();

    // Must be recorded inside an active render pass compatible with the one
    // passed to the constructor, at subpass 0.
    void recordDrawCommands(VkCommandBuffer commandBuffer);

private:
    void createDescriptorPool();

    VulkanContext& m_context;
    VkDescriptorPool m_descriptorPool = VK_NULL_HANDLE;
};
