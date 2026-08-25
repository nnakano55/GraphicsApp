#pragma once

#include <glm/ext/vector_float3.hpp>

enum class SpecularModel : int {
    Phong = 0,
    BlinnPhong = 1,
    MODEL_COUNT = 2
};

namespace LightingHelpers {
const char* GetSpecularModelName(SpecularModel model);
}

struct LightingSettings {
    glm::vec3 ambientColor{1.0f};
    float ambientIntensity = 0.1f;
    glm::vec3 lightPosition{-0.5, 1.0, 0.3};
    glm::vec3 lightColor{1.0, 1.0, 1.0};
    SpecularModel specularModel = SpecularModel::Phong;
};

