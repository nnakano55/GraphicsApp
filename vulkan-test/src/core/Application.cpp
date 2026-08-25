
#include "Application.hpp"
#include "scene/Scene.hpp"
#include <vector>
#include <vulkan/vulkan_core.h>

Application::Application() : 
    m_window(1280, 720, "Vulkan"),
    m_context(m_window, true),
    m_renderer(m_window, m_context),
    m_scene(m_context) {
    m_window.setCursorPosCallback([this](double x, double y) {
        m_input.onMouseMove(x, y);
    });

    m_window.setScrollCallback([this](double xOffset, double yOffset) {
        m_input.onScroll(xOffset, yOffset);
    });

    m_sampleCounts = m_context.getUsableMsaaSamples();
    for (VkSampleCountFlagBits sample : m_sampleCounts) {
        switch (sample) {
            case VK_SAMPLE_COUNT_1_BIT: m_sampleCountNames.push_back("VK_SAMPLE_COUNT_1_BIT"); break;
            case VK_SAMPLE_COUNT_2_BIT: m_sampleCountNames.push_back("VK_SAMPLE_COUNT_2_BIT"); break;
            case VK_SAMPLE_COUNT_4_BIT: m_sampleCountNames.push_back("VK_SAMPLE_COUNT_4_BIT"); break;
            case VK_SAMPLE_COUNT_8_BIT: m_sampleCountNames.push_back("VK_SAMPLE_COUNT_8_BIT"); break;
            case VK_SAMPLE_COUNT_16_BIT: m_sampleCountNames.push_back("VK_SAMPLE_COUNT_16_BIT"); break;
            case VK_SAMPLE_COUNT_32_BIT: m_sampleCountNames.push_back("VK_SAMPLE_COUNT_32_BIT"); break;
            case VK_SAMPLE_COUNT_64_BIT: m_sampleCountNames.push_back("VK_SAMPLE_COUNT_64_BIT"); break;
            case VK_SAMPLE_COUNT_FLAG_BITS_MAX_ENUM: break;
        }
    }
}

Application::~Application() {
}

void Application::run() {
    mainLoop();
}

