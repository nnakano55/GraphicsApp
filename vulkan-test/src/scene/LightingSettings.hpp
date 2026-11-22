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
const char* GetSpecularModelName(SpecularModel model);
const char* GetDebugViewName(DebugView view);
const glm::vec3 DirectionToLight(float azimuthDeg, float elevationDeg);
}

struct LightingSettings {
    // TODO(S1): directional light for shadows - azimuthDeg, elevationDeg
    // (clamped to (0, 90]) and a helper returning dirToLight:
    //   (cos(el) cos(az), cos(el) sin(az), sin(el))   - Z-up world.
    // Point-light shadows need a cube map; out of scope. Doc: B2, S1.
    glm::vec3 ambientColor{1.0f};
    float ambientIntensity = 0.1f;
    glm::vec3 lightPosition{-0.5, 1.0, 0.3};
    glm::vec3 lightColor{1.0, 1.0, 1.0};
    SpecularModel specularModel = SpecularModel::Phong;
    DebugView debugView = DebugView::Lit;
    float azimuthDeg = 0.0f;
    float elevationDeg = 0.0f;
};

