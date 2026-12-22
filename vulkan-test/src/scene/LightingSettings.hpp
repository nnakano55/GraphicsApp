#pragma once

#include <glm/ext/vector_float3.hpp>

enum class SpecularModel : int {
    Phong = 0,
    BlinnPhong = 1,
    MODEL_COUNT = 2
};

enum class DebugView : int {
    Lit = 0,
    Normal = 1,
    Tangent = 2,
    Handedness = 3,
    MappedNormal = 4,
    ShadowFactor = 5,
    LightspaceDepth = 6,
    MODEL_COUNT = 7
};

namespace LightingHelpers {
// Lowest sun elevation DirectionToLight() allows; the UI slider uses it too.
inline constexpr float kMinElevationDeg = 1.0f;

const char* GetSpecularModelName(SpecularModel model);
const char* GetDebugViewName(DebugView view);
const glm::vec3 DirectionToLight(float azimuthDeg, float elevationDeg);
}

struct LightingSettings {
    glm::vec3 ambientColor{1.0f};
    float ambientIntensity = 0.1f;
    glm::vec3 lightColor{1.0, 1.0, 1.0};
    SpecularModel specularModel = SpecularModel::Phong;
    DebugView debugView = DebugView::Lit;

    // Directional light (doc: B2, S1), turned into a direction by
    // LightingHelpers::DirectionToLight(). Azimuth: degrees around +Z from
    // +X. Elevation: degrees above the XY plane, clamped to (0, 90].
    float azimuthDeg = 45.0f;
    float elevationDeg = 50.0f;
};

