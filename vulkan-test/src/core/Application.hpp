#pragma once

#include "Window.hpp"
#include "../renderer/Renderer.hpp"
#include "../scene/InputController.hpp"
#include "../scene/Camera.hpp"
#include "renderer/VulkanContext.hpp"
#include "scene/LightingSettings.hpp"
#include "scene/Scene.hpp"

#include <algorithm>
#include <glm/ext/vector_float3.hpp>
#include <imgui.h>
#include <vector>
#include <vulkan/vulkan_core.h>

class Application {
public:
    Application();
    ~Application();

    Application(const Application &) = delete;
    Application &operator=(const Application &) = delete;

    void run();

private:
    void mainLoop() {
        auto lastTime = std::chrono::steady_clock::now();

        while (!m_window.shouldClose()) {
            m_window.pollEvents();

            const auto now = std::chrono::steady_clock::now();
            const float deltaTime = std::chrono::duration<float>(now - lastTime).count();
            lastTime = now;

            // Opens the UI frame. WantCaptureMouse/WantCaptureKeyboard are
            // recomputed inside it, so this must precede the read below
            m_renderer.beginUiFrame();

            // write UI
            drawUi();

            const ImGuiIO& io = ImGui::GetIO();
            m_input.update(
                m_window,
                m_camera,
                deltaTime,
                !io.WantCaptureMouse,
                !io.WantCaptureKeyboard
            );

            m_renderer.drawFrame(m_camera, m_lightingSettings, m_scene);  // closes the UI frame
        }

        m_renderer.waitIdle();
    }

    void drawUi() {
        ImVec2 displaySize = ImGui::GetIO().DisplaySize;
        ImGui::SetNextWindowPos(ImVec2(displaySize.x - 10.0f, 10.0f), ImGuiCond_Always, ImVec2(1.0f, 0.0f));
        ImGui::SetNextWindowSize(ImVec2(400, 250), ImGuiCond_FirstUseEver);

        ImGui::Begin("Renderer Settings", NULL, ImGuiWindowFlags_NoMove);

        float fov = m_camera.getFov();
        if (ImGui::SliderFloat("fov", &fov, 20.0f, 100.0f)) {
            m_camera.setFov(fov);
        }

        glm::vec3 position = m_camera.getPosition();
        if (ImGui::Button("reset position")) {
            position.x = 2.0f;
            position.y = 2.0f;
            position.z = 2.0f;
            m_camera.setPosition(position);
        }

        if (ImGui::SliderFloat3("Camera position", &position.x, -5.0, 5.0)) {
            m_camera.setPosition(position);
        }

        // msaa samples selector
        VkSampleCountFlagBits samples = m_context.getMsaaSamples();
        auto sampleIt = std::find(m_sampleCounts.begin(), m_sampleCounts.end(), samples);
        static int currentSampleIndex = sampleIt != m_sampleCounts.end()
            ? static_cast<int>(sampleIt - m_sampleCounts.begin())
            : 0;
        const char* currentPreview = m_sampleCountNames.empty() ? "" : m_sampleCountNames[currentSampleIndex];

        if (ImGui::BeginCombo("MSAA samples", currentPreview)) {
            for (int i = 0; i < static_cast<int>(m_sampleCountNames.size()); i++) {
                const bool isSelected = currentSampleIndex == i;

                if (ImGui::Selectable(m_sampleCountNames[i], isSelected)) {
                    currentSampleIndex = i;
                    m_context.setMsaaSamples(m_sampleCounts[i]);
                    m_renderer.requestReset();
                }

                if (isSelected) {
                    ImGui::SetItemDefaultFocus();
                }
            }
            ImGui::EndCombo();
        }

        if (ImGui::BeginCombo("Specular Model", LightingHelpers::GetSpecularModelName(m_lightingSettings.specularModel))) {
            for (int n = 0; n < (int)SpecularModel::MODEL_COUNT; n++) {
                SpecularModel specularModel = (SpecularModel)n;
                bool is_selected = (m_lightingSettings.specularModel == specularModel);

                if (ImGui::Selectable(LightingHelpers::GetSpecularModelName(specularModel), is_selected)) {
                    m_lightingSettings.specularModel = specularModel;
                }

                if (is_selected) {
                    ImGui::SetItemDefaultFocus();
                }
            }
            ImGui::EndCombo();
        }

        ImGui::ColorEdit3("Ambient color", &m_lightingSettings.ambientColor.x);

        ImGui::SliderFloat("Ambient intensity", &m_lightingSettings.ambientIntensity, 0.0f, 1.0f);

        ImGui::SliderFloat3("Light position", &m_lightingSettings.lightPosition.x, -1.0f, 1.0f);

        ImGui::ColorEdit3("Light color", &m_lightingSettings.lightColor.x);

        ImGui::End();
    }

private:
    Window m_window;
    VulkanContext m_context;
    Renderer m_renderer;
    Scene m_scene;
    Camera m_camera;
    InputController m_input;
    std::chrono::steady_clock::time_point m_lastFrameTime;
    std::vector<VkSampleCountFlagBits> m_sampleCounts;
    std::vector<const char*> m_sampleCountNames;
    LightingSettings m_lightingSettings;

    
};

