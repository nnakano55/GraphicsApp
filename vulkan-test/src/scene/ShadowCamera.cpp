
#include "ShadowCamera.hpp"
#include <glm/ext/matrix_float4x4.hpp>

ShadowCamera::ShadowCamera() {
}

ShadowCamera::~ShadowCamera() {
}

glm::mat4 ShadowCamera::computeLightViewProjection(const glm::vec3& dirToLight, const Aabb& casterBounds) {
    // TODO
    // - check aabb validity
    // - no vulkan or globals
    if (!casterBounds.isValid()) {
        // what to do when dealing in invalid caster bounds
        return glm::mat4();
    }
    // what do I do here
}
