#pragma once

#include <chrono>
#include "Window.hpp"
#include "FrameStats.hpp"
#include "../utils/CpuTimer.hpp"
#include "../utils/Profile.hpp"
#include "../utils/RollingStat.hpp"
#include "../renderer/Renderer.hpp"
#include "../scene/InputController.hpp"
#include "../scene/Camera.hpp"
#include "../scene/AssetManager.hpp"
#include "../scene/Frustum.hpp"
#include "renderer/GlmTypes.hpp"
#include "renderer/GpuProfiler.hpp"
#include "renderer/Texture.hpp"
#include "renderer/VulkanContext.hpp"
#include "scene/AssetHandle.hpp"
#include "scene/LightingSettings.hpp"
#include "scene/Scene.hpp"

#include <ImGuiFileDialog.h>
#include <algorithm>
#include <cstring>
#include <glm/ext/vector_float3.hpp>
#include <imgui.h>
#include <imgui_internal.h>
#include <iostream>
#include <ostream>
#include <utility>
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

        // The UI draws before drawFrame() runs, so the overlay always shows
        // the previous frame's numbers. The history push therefore happens
        // after drawFrame(), or the graph would lag by two.
        CpuTimer phaseTimer;
        while (!m_window.shouldClose()) {
            m_window.pollEvents();

            const auto now = std::chrono::steady_clock::now();
            const float deltaTime = std::chrono::duration<float>(now - lastTime).count();
            lastTime = now;

            FrameTimings timings{};
            timings.frameMs = deltaTime * 1000.0f;

            phaseTimer.restart();
            {
                PROFILE_ZONE("Update");

                // Opens the UI frame. WantCaptureMouse/WantCaptureKeyboard are
                // recomputed inside it, so this must precede the read below
                m_renderer.beginUiFrame();

                // write UI
                drawSceneUi();
                drawMaterialUi();
                drawAssetLoadingUi();
                drawProfilerUi();

                const ImGuiIO& io = ImGui::GetIO();
                m_input.update(
                    m_window,
                    m_camera,
                    deltaTime,
                    !io.WantCaptureMouse,
                    !io.WantCaptureKeyboard
                );
            }
            timings.updateMs = phaseTimer.elapsedMs();

            phaseTimer.restart();
            {
                PROFILE_ZONE("Uploads");
                m_assets.processGpuUploads(m_context, 1);

                // Must come after processGpuUploads: that call is what promotes a
                // decoded texture to AssetState::Ready.
                publishTexture();
                publishNormalMap();
            }
            timings.uploadMs = phaseTimer.elapsedMs();

            phaseTimer.restart();
            {
                PROFILE_ZONE("Build render list");
                buildRenderList(m_renderList);
            }
            timings.buildListMs = phaseTimer.elapsedMs();

            phaseTimer.restart();
            {
                PROFILE_ZONE("drawFrame");
                m_renderer.drawFrame(
                    m_camera,
                    m_lightingSettings,
                    m_material,
                    m_renderList
                );  // closes the UI frame
            }
            timings.drawFrameMs = phaseTimer.elapsedMs();

            timings.workMs = timings.updateMs + timings.uploadMs
                + timings.buildListMs + timings.drawFrameMs;
            m_frameTimings = timings;

            pushHistories();

            // Last statement of the loop body: Tracy groups everything between
            // two FrameMarks into one frame.
            PROFILE_FRAME();
        }

        m_renderer.waitIdle();
    }

    void pushHistories() {
        m_frameTimeHistory.push(m_frameTimings.frameMs);
        m_cpuWorkHistory.push(m_frameTimings.workMs);
        m_updateHistory.push(m_frameTimings.updateMs);
        m_uploadHistory.push(m_frameTimings.uploadMs);
        m_buildListHistory.push(m_frameTimings.buildListMs);
        m_drawFrameHistory.push(m_frameTimings.drawFrameMs);

        const RenderStats& stats = m_renderer.getStats();
        m_fenceWaitHistory.push(stats.fenceWaitMs);
        m_acquireHistory.push(stats.acquireMs);
        m_recordHistory.push(stats.recordMs);
        m_submitPresentHistory.push(stats.submitPresentMs);

        // GPU results only change when a slot is collected, and may be empty
        // (unsupported, or the first frames). Look scopes up by name rather
        // than position, so adding a scope never shifts the graph.
        const std::vector<GpuScopeTiming>& gpu = m_renderer.getGpuTimings();
        for (const GpuScopeTiming& scope : gpu) {
            if (std::strcmp(scope.name, "Frame") == 0) {
                m_gpuTimeHistory.push(scope.ms);
            } else if (std::strcmp(scope.name, "Scene") == 0) {
                m_gpuSceneHistory.push(scope.ms);
            } else if (std::strcmp(scope.name, "ImGui") == 0) {
                m_gpuImGuiHistory.push(scope.ms);
            }
        }
    }

    // Not const: it updates the cull counters the UI reads back.
    void buildRenderList(std::vector<ResolvedRenderObject>& result);

    // Polls the most recently requested texture and hands it to the renderer
    // the first frame it is ready. Same shape as buildRenderList()'s
    // tryGetModel() poll: the UI thread never waits on a loader.
    void publishTexture() {
        if (!m_pendingTextureHandle || m_activeTextureHandle.id == m_pendingTextureHandle.id) {
            return;
        }

        auto texture = m_assets.tryGetTexture(m_pendingTextureHandle);
        if (texture == NULL) {
            return;
        }

        if (m_assets.getState(m_pendingTextureHandle) == AssetState::Failed) {
            std::cerr << "Failed to publish texture:\n"<< m_assets.getError(m_pendingTextureHandle) << std::endl;
            m_pendingTextureHandle = {};
            return;
        }

        m_renderer.setTexture(std::move(texture));
        m_activeTextureHandle = m_pendingTextureHandle;
    }

    void publishNormalMap() {
        if (!m_pendingNormalMapTextureHandle || m_activeNormalMapTextureHandle.id == m_pendingNormalMapTextureHandle.id) {
            return;
        }

        auto texture = m_assets.tryGetTexture(m_pendingNormalMapTextureHandle);
        if (texture == NULL) {
            return;
        }

        if (m_assets.getState(m_pendingNormalMapTextureHandle) == AssetState::Failed) {
            std::cerr << "Failed to publish texture:\n"<< m_assets.getError(m_pendingNormalMapTextureHandle) << std::endl;
            m_pendingNormalMapTextureHandle = {};
            return;
        }

        m_renderer.setNormalMap(std::move(texture));
        m_activeNormalMapTextureHandle = m_pendingNormalMapTextureHandle;
    }

    void drawSceneUi() {
        ImVec2 displaySize = ImGui::GetIO().DisplaySize;
        ImGui::SetNextWindowPos(ImVec2(displaySize.x - 10.0f, 10.0f), ImGuiCond_Always, ImVec2(1.0f, 0.0f));
        ImGui::SetNextWindowSize(ImVec2(400, 350), ImGuiCond_FirstUseEver);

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

        // Directional light (S1). Azimuth wraps; elevation stays above the
        // horizon (DirectionToLight() clamps it too).
        ImGui::SliderFloat("Light azimuth", &m_lightingSettings.azimuthDeg, 0.0f, 360.0f, "%.0f deg");
        ImGui::SliderFloat("Light elevation", &m_lightingSettings.elevationDeg,
            LightingHelpers::kMinElevationDeg, 90.0f, "%.0f deg");

        ImGui::ColorEdit3("Light color", &m_lightingSettings.lightColor.x);



        // TODO(N2): debug view combo (lit / normal / tangent / handedness /
        // mapped normal / shadow factor / light-space depth).
        if (ImGui::BeginCombo("Debug View", LightingHelpers::GetDebugViewName(m_lightingSettings.debugView))) {
            for (int n = 0; n < (int)DebugView::MODEL_COUNT; n++) {
                DebugView view = (DebugView)n;
                bool is_selected = (m_lightingSettings.debugView == view);

                if (ImGui::Selectable(LightingHelpers::GetDebugViewName(view), is_selected)) {
                    m_lightingSettings.debugView = view;
                }

                if (is_selected) {
                    ImGui::SetItemDefaultFocus();
                }
            }
            ImGui::EndCombo();
        }

        // TODO(S9): "Shadows" section - enable, map size, constant/slope
        // bias, normal offset, PCF mode, texel world size (read-only).
        // frustum ui
        ImGui::Checkbox("Frustum culling", &m_cullingEnabled);
        ImGui::Checkbox("Freeze frustum", &m_freezeFrustum);

        ImGui::End();
    }

    void drawMaterialUi() {
        ImVec2 displaySize = ImGui::GetIO().DisplaySize;
        ImGui::SetNextWindowPos(ImVec2(displaySize.x - 10.0f, 350.0f), ImGuiCond_Always, ImVec2(1.0f, 0.0f));
        ImGui::SetNextWindowSize(ImVec2(400, 250), ImGuiCond_FirstUseEver);
        ImGui::Begin("Material Settings", NULL, ImGuiWindowFlags_NoMove);

        ImGui::ColorEdit3("Base color", &m_material.baseColor.x);
        ImGui::ColorEdit3("Specular color", &m_material.specularColor.x);
        ImGui::SliderFloat("Specular strength", &m_material.specularStrength, 0.0f, 1.0f);
        ImGui::SliderFloat("Shininess", &m_material.shininess, 0.0f, 100.0f);
        // TODO(N6): normal strength slider (0 = flat), enable, flip green.
        ImGui::SliderFloat("Normal strength", &m_material.normalStrength, 0.0f, 1.0f);
        ImGui::Checkbox("Flip green", &m_material.flipGreen);
        ImGui::Checkbox("Normal Map Enabled", &m_material.normalMapEnabled);

        ImGui::End();
    }

    // One row of a "phase | avg | min | max" table.
    template <std::size_t N>
    static void statRow(const char* label, const RollingStat<N>& stat) {
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(label);
        ImGui::TableNextColumn();
        ImGui::Text("%.3f", stat.average());
        ImGui::TableNextColumn();
        ImGui::Text("%.3f", stat.min());
        ImGui::TableNextColumn();
        ImGui::Text("%.3f", stat.max());
    }

    static bool beginStatTable(const char* id) {
        if (!ImGui::BeginTable(id, 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
            return false;
        }
        ImGui::TableSetupColumn("ms");
        ImGui::TableSetupColumn("avg");
        ImGui::TableSetupColumn("min");
        ImGui::TableSetupColumn("max");
        ImGui::TableHeadersRow();
        return true;
    }

    void drawProfilerUi() {
        ImGui::SetNextWindowPos(ImVec2(10.0f, 10.0f), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize(ImVec2(420, 520), ImGuiCond_FirstUseEver);

        // Everything read here is plain data, no Vulkan calls, so the window
        // costs only CPU - and the "ImGui" GPU scope shows its GPU cost.
        if (!ImGui::Begin("Profiler")) {
            ImGui::End();
            return;
        }

        // 1. Frame. Fixed 0..33 ms scale: an auto-scaled graph makes a 0.1 ms
        // wobble look like a spike.
        const float frameAvg = m_frameTimeHistory.average();
        ImGui::Text("Frame %.2f ms avg (%.2f / %.2f)  %.0f FPS",
            frameAvg,
            m_frameTimeHistory.min(),
            m_frameTimeHistory.max(),
            frameAvg > 0.0f ? 1000.0f / frameAvg : 0.0f);
        ImGui::PlotLines("##frame", m_frameTimeHistory.data(), m_frameTimeHistory.size(),
            m_frameTimeHistory.offset(), "CPU frame", 0.0f, 33.3f, ImVec2(-1.0f, 60.0f));

        if (m_renderer.isGpuProfilingSupported()) {
            ImGui::Text("GPU   %.2f ms avg", m_gpuTimeHistory.average());
            ImGui::PlotLines("##gpu", m_gpuTimeHistory.data(), m_gpuTimeHistory.size(),
                m_gpuTimeHistory.offset(), "GPU frame", 0.0f, 33.3f, ImVec2(-1.0f, 60.0f));
        }

        // 2. CPU phases. The renderer's own breakdown sits indented under
        // drawFrame.
        if (ImGui::CollapsingHeader("CPU", ImGuiTreeNodeFlags_DefaultOpen)) {
            if (beginStatTable("##cpu")) {
                statRow("frame", m_frameTimeHistory);
                statRow("work", m_cpuWorkHistory);
                statRow("  update", m_updateHistory);
                statRow("  uploads", m_uploadHistory);
                statRow("  build list", m_buildListHistory);
                statRow("  drawFrame", m_drawFrameHistory);
                statRow("    fence wait", m_fenceWaitHistory);
                statRow("    acquire", m_acquireHistory);
                statRow("    record", m_recordHistory);
                statRow("    submit+present", m_submitPresentHistory);
                ImGui::EndTable();
            }
        }

        // 3. GPU scopes.
        if (ImGui::CollapsingHeader("GPU", ImGuiTreeNodeFlags_DefaultOpen)) {
            if (!m_renderer.isGpuProfilingSupported()) {
                ImGui::TextDisabled("Timestamps not supported on this queue");
            } else if (beginStatTable("##gpu")) {
                statRow("Frame", m_gpuTimeHistory);
                statRow("  Scene", m_gpuSceneHistory);
                statRow("  ImGui", m_gpuImGuiHistory);
                ImGui::EndTable();
            }
        }

        // 4. Workload. Instantaneous counts: they only change when the scene
        // does, so there is nothing to average.
        if (ImGui::CollapsingHeader("Workload", ImGuiTreeNodeFlags_DefaultOpen)) {
            const RenderStats& stats = m_renderer.getStats();
            ImGui::Text("objects    %u (drawn %u / culled %u)",
                stats.objects, m_drawnObjectCount, m_culledObjectCount);
            ImGui::Text("draw calls %u", stats.drawCalls);
            ImGui::Text("triangles  %llu", static_cast<unsigned long long>(stats.triangles));
            ImGui::Text("VB binds   %u   IB binds %u", stats.vertexBufferBinds, stats.indexBufferBinds);
        }

        // 5. Resources.
        if (ImGui::CollapsingHeader("Resources")) {
            const ResourceStats resources = m_renderer.getResourceStats();
            ImGui::Text("buffers     %u (%.2f MiB)",
                resources.liveBuffers,
                static_cast<double>(resources.liveBufferBytes) / (1024.0 * 1024.0));
            ImGui::Text("allocations %u / %u",
                resources.liveDeviceAllocations, resources.maxDeviceAllocations);
            ImGui::Text("desc. sets  %u / %u",
                resources.descriptorSetsAllocated, resources.descriptorSetCapacity);
        }

        // 6. Assets.
        if (ImGui::CollapsingHeader("Assets")) {
            ImGui::Text("jobs pending %zu, workers busy %zu",
                m_assets.getPendingJobCount(), m_assets.getBusyWorkerCount());

            const auto& loads = m_assets.getRecentLoads();
            if (loads.empty()) {
                ImGui::TextDisabled("No loads yet");
            } else if (ImGui::BeginTable("##loads", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
                ImGui::TableSetupColumn("file");
                ImGui::TableSetupColumn("queue ms");
                ImGui::TableSetupColumn("cpu ms");
                ImGui::TableSetupColumn("upload ms");
                ImGui::TableHeadersRow();

                for (const AssetLoadTiming& load : loads) {
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    ImGui::Text("%s%s", load.isTexture ? "[tex] " : "", load.name.c_str());
                    ImGui::TableNextColumn();
                    ImGui::Text("%.2f", load.queueWaitMs);
                    ImGui::TableNextColumn();
                    ImGui::Text("%.2f", load.cpuMs);
                    ImGui::TableNextColumn();
                    ImGui::Text("%.2f", load.uploadMs);
                }
                ImGui::EndTable();
            }
        }

        ImGui::End();
    }

    void drawAssetLoadingUi() {
        ImVec2 displaySize = ImGui::GetIO().DisplaySize;
        ImGui::SetNextWindowPos(ImVec2(displaySize.x - 10.0f, 600.0f), ImGuiCond_Always, ImVec2(1.0f, 0.0f));
        ImGui::SetNextWindowSize(ImVec2(400, 250), ImGuiCond_FirstUseEver);
        ImGui::Begin("AssetLoader", NULL, ImGuiWindowFlags_NoMove);

        if (ImGui::Button("Load Model")) {
            ImGui::SetNextWindowSize(ImVec2(600, 450), ImGuiCond_FirstUseEver);
            ImGuiFileDialog::Instance()->OpenDialog(
                "ChooseModel",
                "Choose File",
                ".obj"
            );
        }

        if (ImGui::Button("Load Texture")) {
            ImGui::SetNextWindowSize(ImVec2(600, 450), ImGuiCond_FirstUseEver);
            ImGuiFileDialog::Instance()->OpenDialog(
                "ChooseTexture",
                "Choose File",
                ".png,.jpg,.jpeg,.bmp"
            );
        }

        // TODO(N3d): "Load Normal Map" button -> loadTextureAsync(path,
        // Linear), and publishNormalMap() beside publishTexture().
        // TODO(S0): per-object transform widgets - every load lands at
        // Transform{}, so casters and receivers overlap at the origin.

        if (ImGui::Button("Load Normal Map")) {
            ImGui::SetNextWindowSize(ImVec2(600, 450), ImGuiCond_FirstUseEver);
            ImGuiFileDialog::Instance()->OpenDialog(
                "ChooseNormalMap",
                "Choose File",
                ".png,.jpg,.jpeg,.bmp"
            );
        }

        drawNormalMapTestSceneUi();

        if (ImGuiFileDialog::Instance()->Display("ChooseModel")) {
            if (ImGuiFileDialog::Instance()->IsOk()) {
                std::string filePathName = ImGuiFileDialog::Instance()->GetFilePathName();
                ModelHandle handle = m_assets.loadModelAsync(filePathName);
                m_scene.addObject(handle, Transform{});
            }
            ImGuiFileDialog::Instance()->Close();
        }

        if (ImGuiFileDialog::Instance()->Display("ChooseTexture")) {
            if (ImGuiFileDialog::Instance()->IsOk()) {
                std::string filePathName = ImGuiFileDialog::Instance()->GetFilePathName();
                m_pendingTextureHandle = m_assets.loadTextureAsync(filePathName, ColorSpace::Srgb);
            }
            ImGuiFileDialog::Instance()->Close();
        }

        if (ImGuiFileDialog::Instance()->Display("ChooseNormalMap")) {
            if (ImGuiFileDialog::Instance()->IsOk()) {
                std::string filePathName = ImGuiFileDialog::Instance()->GetFilePathName();
                m_pendingNormalMapTextureHandle = m_assets.loadTextureAsync(filePathName, ColorSpace::Linear);
            }
            ImGuiFileDialog::Instance()->Close();
        }

        ImGui::End();
    }

    // Normal-mapping test scene (doc: S0, N5 "Done when", "Test assets"):
    // the S0 ground plane with an ambientCG (CC0) brick set. The paths are
    // CWD-relative like every other asset, so run from the build directory.
    static constexpr const char* kTestPlanePath = "assets/models/plane.obj";
    static constexpr const char* kTestColorPath = "assets/textures/bricks105/color.jpg";
    static constexpr const char* kTestNormalGlPath = "assets/textures/bricks105/normal_gl.jpg";
    static constexpr const char* kTestNormalDxPath = "assets/textures/bricks105/normal_dx.jpg";

    void drawNormalMapTestSceneUi() {
        ImGui::SeparatorText("Normal map test");

        if (ImGui::Button("Load normal-map test scene")) {
            loadNormalMapTestScene();
        }

        // The GL/DX switch deliberately leaves "Flip green" alone: the check
        // is that DX + flip green looks identical to GL without it.
        ImGui::BeginDisabled(!m_normalTestSceneLoaded);
        int variant = m_normalTestUseDx ? 1 : 0;
        bool changed = ImGui::RadioButton("NormalGL", &variant, 0);
        ImGui::SameLine();
        changed |= ImGui::RadioButton("NormalDX", &variant, 1);
        if (changed) {
            m_normalTestUseDx = variant == 1;
            m_pendingNormalMapTextureHandle = m_assets.loadTextureAsync(
                m_normalTestUseDx ? kTestNormalDxPath : kTestNormalGlPath,
                ColorSpace::Linear
            );
        }
        ImGui::EndDisabled();
    }

    void loadNormalMapTestScene() {
        // Model loads are not deduplicated (each adds an object), so add the
        // plane only once. Textures are, so re-requesting them is free.
        if (!m_normalTestSceneLoaded) {
            m_scene.addObject(m_assets.loadModelAsync(kTestPlanePath), Transform{});
            m_normalTestSceneLoaded = true;
        }

        m_pendingTextureHandle = m_assets.loadTextureAsync(kTestColorPath, ColorSpace::Srgb);
        m_pendingNormalMapTextureHandle = m_assets.loadTextureAsync(
            m_normalTestUseDx ? kTestNormalDxPath : kTestNormalGlPath,
            ColorSpace::Linear
        );

        // Look down at the plane's centre from above and to the side. The
        // camera is yaw/pitch driven: direction (-4,-4,-3) is yaw -135,
        // pitch asin(-3/sqrt(41)) = -27.9 degrees.
        m_camera.setPosition(glm::vec3(4.0f, 4.0f, 3.0f));
        m_camera.setRotation(-135.0f, -27.9f);
    }

private:
    bool m_normalTestSceneLoaded = false;
    bool m_normalTestUseDx = false;

    Window m_window;
    VulkanContext m_context;
    Renderer m_renderer;
    AssetManager m_assets;
    Scene m_scene;
    Camera m_camera;
    InputController m_input;
    std::chrono::steady_clock::time_point m_lastFrameTime;
    std::vector<VkSampleCountFlagBits> m_sampleCounts;
    std::vector<const char*> m_sampleCountNames;
    LightingSettings m_lightingSettings;
    std::vector<ResolvedRenderObject> m_renderList;

    // Culling state. m_frozenFrustum is only meaningful while m_freezeFrustum
    // is set; buildRenderList() captures it on the frame freezing turns on.
    bool m_cullingEnabled = true;
    bool m_freezeFrustum = false;
    bool m_hasFrozenFrustum = false;
    Frustum m_frozenFrustum;

    // Rebuilt every frame by buildRenderList(), read by drawProfilerUi().
    uint32_t m_drawnObjectCount = 0;
    uint32_t m_culledObjectCount = 0;

    // Last texture the user picked, and the last one actually handed to the
    // renderer. They differ only while a decode/upload is in flight.
    TextureHandle m_pendingTextureHandle{};
    TextureHandle m_activeTextureHandle{};

    TextureHandle m_pendingNormalMapTextureHandle{};
    TextureHandle m_activeNormalMapTextureHandle{};

    // one material for whole env for now
    Material m_material;

    // Profiling. Timings for the current frame, and ~4 s of history at 60 Hz
    // for the graphs and averages. Filled by pushHistories().
    FrameTimings m_frameTimings;
    RollingStat<240> m_frameTimeHistory;
    RollingStat<240> m_cpuWorkHistory;
    RollingStat<240> m_updateHistory;
    RollingStat<240> m_uploadHistory;
    RollingStat<240> m_buildListHistory;
    RollingStat<240> m_drawFrameHistory;
    RollingStat<240> m_fenceWaitHistory;
    RollingStat<240> m_acquireHistory;
    RollingStat<240> m_recordHistory;
    RollingStat<240> m_submitPresentHistory;
    RollingStat<240> m_gpuTimeHistory;
    RollingStat<240> m_gpuSceneHistory;
    RollingStat<240> m_gpuImGuiHistory;
};

