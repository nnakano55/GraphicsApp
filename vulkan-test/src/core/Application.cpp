
#include <memory>
#include <thread>
#include "Application.hpp"
#include "scene/Aabb.hpp"
#include "scene/Scene.hpp"
#include <vector>
#include <vulkan/vulkan_core.h>

Application::Application() : 
    m_window(1280, 720, "Vulkan"),
    m_context(m_window, true),
    m_renderer(m_window, m_context),
    m_assets(std::max(1u, std::thread::hardware_concurrency() - 1)),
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

// TODO(S5): buildShadowCasters() - every Ready object, its world AABB merged
// into the caster bounds that computeLightViewProjection() fits to (S4).
// Optionally cull against Frustum::fromViewProjection(lightViewProjection):
// the plane extraction works unchanged for an ortho projection. Doc: B3, S5.
void Application::buildRenderList(std::vector<ResolvedRenderObject>& result) {
    result.clear();
    result.reserve(m_scene.objects().size());

    m_drawnObjectCount = 0;
    m_culledObjectCount = 0;

    // aspectRatio is 0 while the window is minimized - skip culling that frame
    // rather than dividing by it. updateUniformBuffer() bails on the same
    // condition, so there is nothing to stay in sync with.
    const float aspectRatio = m_renderer.getAspectRatio();
    const bool cull = m_cullingEnabled && aspectRatio > 0.0f;

    // Order matters: projection * view, not view * projection.
    Frustum frustum;
    if (cull) {
        frustum = Frustum::fromViewProjection(
            m_camera.getProjectionMatrix(aspectRatio) * m_camera.getViewMatrix()
        );
    }

    // Freeze: capture the live frustum on the frame the checkbox turns on,
    // then keep culling against it while the camera moves away.
    if (m_freezeFrustum) {
        if (!m_hasFrozenFrustum && cull) {
            m_frozenFrustum = frustum;
            m_hasFrozenFrustum = true;
        }
        if (m_hasFrozenFrustum) {
            frustum = m_frozenFrustum;
        }
    } else {
        m_hasFrozenFrustum = false;
    }

    for (const RenderObject& object : m_scene.objects()) {
        std::shared_ptr<const Model> model =
            m_assets.tryGetModel(object.model);

        if (!model) {
            continue;
        }

        const glm::mat4 modelMatrix =
            object.transform.matrix();

        const glm::mat3 normal3 =
            glm::transpose(
                glm::inverse(glm::mat3(modelMatrix))
            );

        // Must come after modelMatrix is computed - the bounds are model space
        // and have to be moved into the world before any plane test means
        // anything. transformAabb() already passes an invalid AABB straight
        // through, and intersects() answers true for one, so a model that
        // never reported bounds is drawn rather than silently dropped.
        if (cull) {
            const Aabb worldBounds = transformAabb(model->getBounds(), modelMatrix);

            if (!frustum.intersects(worldBounds)) {
                m_culledObjectCount++;
                continue;
            }
        }

        m_drawnObjectCount++;

        result.push_back({
            .model = std::move(model),
            .modelMatrix = modelMatrix,
            .normalMatrix = glm::mat4(normal3)
        });
    }
}

