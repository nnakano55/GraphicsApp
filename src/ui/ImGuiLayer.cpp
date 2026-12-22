
#include "ImGuiLayer.hpp"
#include "../core/Window.hpp"

#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_vulkan.h>

#include <cstdio>
#include <cstdlib>
#include <stdexcept>

namespace {

// Called from inside ImGui's C++ code, so it must not throw across it.
void checkVkResult(VkResult result) {
    if (result == VK_SUCCESS) {
        return;
    }

    std::fprintf(stderr, "[imgui] VkResult = %d\n", static_cast<int>(result));

    if (result < 0) {
        std::abort();
    }
}

} // namespace

ImGuiLayer::ImGuiLayer(
    VulkanContext& context,
    Window& window,
    VkRenderPass renderPass,
    uint32_t minImageCount,
    uint32_t imageCount
) : m_context(context) {
    createDescriptorPool();

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();

    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.IniFilename = nullptr;  // don't drop an imgui.ini into the build directory
    ImGui::StyleColorsDark();

    // install_callbacks = true: ImGui registers its own GLFW callbacks and chain
    // calls whatever was registered before it. Window's constructor already
    // registered framebufferSize/cursorPos/scroll, and Application constructs
    // m_window before m_renderer, so ImGui sees those as the previous callbacks
    // and keeps forwarding to them. ImGui additionally installs
    // mouseButton/key/char/focus/cursorEnter/monitor callbacks that Window never
    // registered, so there is nothing to conflict with.
    if (!ImGui_ImplGlfw_InitForVulkan(window.getHandle(), true)) {
        ImGui::DestroyContext();
        vkDestroyDescriptorPool(m_context.getDevice(), m_descriptorPool, nullptr);
        throw std::runtime_error("failed to initialize the ImGui GLFW backend");
    }

    const QueueFamilyIndices indices = m_context.getQueueFamilyIndices();

    ImGui_ImplVulkan_InitInfo initInfo{};
    // Must match VkApplicationInfo::apiVersion. Leaving this at 0 makes the
    // backend assume VK_HEADER_VERSION_COMPLETE, which the instance does not
    // actually support.
    initInfo.ApiVersion = VK_API_VERSION_1_0;
    initInfo.Instance = m_context.getInstance();
    initInfo.PhysicalDevice = m_context.getPhysicalDevice();
    initInfo.Device = m_context.getDevice();
    initInfo.QueueFamily = indices.graphicsFamily.value();
    initInfo.Queue = m_context.getGraphicsQueue();
    initInfo.DescriptorPool = m_descriptorPool;
    initInfo.DescriptorPoolSize = 0;  // mutually exclusive with DescriptorPool
    initInfo.RenderPass = renderPass;
    initInfo.Subpass = 0;             // Pipeline creates exactly one subpass
    initInfo.MinImageCount = minImageCount;
    initInfo.ImageCount = imageCount;
    // Must match the sample count of the render pass attachments, otherwise
    // ImGui's pipeline is incompatible with the subpass it draws into.
    initInfo.MSAASamples = m_context.getMsaaSamples();
    initInfo.PipelineCache = VK_NULL_HANDLE;
    initInfo.UseDynamicRendering = false;  // Pipeline uses a real VkRenderPass
    initInfo.Allocator = nullptr;
    initInfo.CheckVkResultFn = checkVkResult;
    initInfo.MinAllocationSize = 1024 * 1024;

    if (!ImGui_ImplVulkan_Init(&initInfo)) {
        ImGui_ImplGlfw_Shutdown();
        ImGui::DestroyContext();
        vkDestroyDescriptorPool(m_context.getDevice(), m_descriptorPool, nullptr);
        throw std::runtime_error("failed to initialize the ImGui Vulkan backend");
    }

    // No ImGui_ImplVulkan_CreateFontsTexture() call: that function was removed
    // in 1.92.0. The font atlas is now created and uploaded lazily from
    // ImGui_ImplVulkan_RenderDrawData(), which walks ImDrawData::Textures and
    // uploads any whose status is not already OK.
}

ImGuiLayer::~ImGuiLayer() {
    // The Vulkan backend destroys its buffers, images and descriptor sets
    // immediately, with no deferred-deletion queue, so nothing may still be in
    // flight when we get here.
    m_context.waitIdle();

    ImGui_ImplVulkan_Shutdown();  // frees its texture sets back into m_descriptorPool
    ImGui_ImplGlfw_Shutdown();    // restores the GLFW callbacks it chained; needs GLFW alive
    ImGui::DestroyContext();

    if (m_descriptorPool != VK_NULL_HANDLE) {
        vkDestroyDescriptorPool(m_context.getDevice(), m_descriptorPool, nullptr);
        m_descriptorPool = VK_NULL_HANDLE;
    }
}

void ImGuiLayer::createDescriptorPool() {
    // A dedicated pool, not DescriptorManager's, for two reasons:
    //  1. ImGui frees individual descriptor sets when removing a texture, which
    //     requires VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT.
    //     DescriptorManager's pool does not set that flag.
    //  2. DescriptorManager sizes maxSets to the frames-in-flight count and
    //     allocates all of them up front, so there is no room left.
    constexpr uint32_t MAX_TEXTURES = 16;

    VkDescriptorPoolSize poolSize{};
    poolSize.type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    poolSize.descriptorCount = MAX_TEXTURES;

    VkDescriptorPoolCreateInfo poolInfo{};
    poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    poolInfo.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
    poolInfo.maxSets = MAX_TEXTURES;
    poolInfo.poolSizeCount = 1;
    poolInfo.pPoolSizes = &poolSize;

    if (vkCreateDescriptorPool(m_context.getDevice(), &poolInfo, nullptr, &m_descriptorPool) != VK_SUCCESS) {
        throw std::runtime_error("failed to create the ImGui descriptor pool");
    }
}

void ImGuiLayer::beginFrame() {
    ImGui_ImplVulkan_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();
}

void ImGuiLayer::endFrame() {
    ImGui::Render();
}

void ImGuiLayer::recordDrawCommands(VkCommandBuffer commandBuffer) {
    if (ImDrawData* drawData = ImGui::GetDrawData()) {
        // Binds its own pipeline and issues vkCmdSetViewport over the full
        // framebuffer plus a vkCmdSetScissor per draw command, so the
        // letterboxed viewport the scene pass leaves behind does not affect it.
        ImGui_ImplVulkan_RenderDrawData(drawData, commandBuffer);
    }
}
