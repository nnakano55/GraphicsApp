
#pragma once

#include "scene/Aabb.hpp"
#include <glm/ext/matrix_float4x4.hpp>
class ShadowCamera {

public:
    ShadowCamera() = default;
    ShadowCamera(ShadowCamera  &&) = default;
    ShadowCamera(const ShadowCamera &) = default;
    ShadowCamera&operator=(ShadowCamera  &&) = default;
    ShadowCamera&operator=(const ShadowCamera &) = default;
    ~ShadowCamera() = default;

    glm::mat4 computeLightViewProjection(const glm::vec3& dirToLight, const Aabb& casterBounds);
};

