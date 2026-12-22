
#include "ShadowCamera.hpp"

#include <algorithm>
#include <cmath>
#include <glm/ext/matrix_float4x4.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <limits>

glm::mat4 ShadowCamera::computeLightViewProjection(const glm::vec3& dirToLight, const Aabb& casterBounds) {
    // An invalid scene bounds has no useful fitted projection yet. Identity
    // keeps callers safe until the first renderable asset is available.
    if (!casterBounds.isValid() || glm::dot(dirToLight, dirToLight) < 1.0e-8f) {
        return glm::mat4(1.0f);
    }

    const glm::vec3 lightDirection = glm::normalize(dirToLight);
    const glm::vec3 center = casterBounds.center();
    const float radius = std::max(glm::length(casterBounds.extent()), 1.0f);

    // Place the light camera one radius away from the bounds, looking in the
    // surface-to-light direction. Pick a non-parallel up vector near the poles.
    const glm::vec3 eye = center - lightDirection * (radius + 1.0f);
    const glm::vec3 up = std::abs(glm::dot(lightDirection, glm::vec3(0.0f, 1.0f, 0.0f))) > 0.99f
        ? glm::vec3(0.0f, 0.0f, 1.0f)
        : glm::vec3(0.0f, 1.0f, 0.0f);
    const glm::mat4 view = glm::lookAt(eye, center, up);

    glm::vec3 lightMin(std::numeric_limits<float>::max());
    glm::vec3 lightMax(std::numeric_limits<float>::lowest());
    for (int x = 0; x < 2; ++x) {
        for (int y = 0; y < 2; ++y) {
            for (int z = 0; z < 2; ++z) {
                const glm::vec3 corner(
                    x ? casterBounds.max.x : casterBounds.min.x,
                    y ? casterBounds.max.y : casterBounds.min.y,
                    z ? casterBounds.max.z : casterBounds.min.z
                );
                const glm::vec3 lightCorner = glm::vec3(view * glm::vec4(corner, 1.0f));
                lightMin = glm::min(lightMin, lightCorner);
                lightMax = glm::max(lightMax, lightCorner);
            }
        }
    }

    // Orthographic projections cannot represent a zero-width interval, which
    // is possible for a flat plane or a single-point bounds.
    constexpr float kMinExtent = 0.01f;
    if (lightMax.x - lightMin.x < kMinExtent) {
        const float middle = (lightMin.x + lightMax.x) * 0.5f;
        lightMin.x = middle - kMinExtent * 0.5f;
        lightMax.x = middle + kMinExtent * 0.5f;
    }
    if (lightMax.y - lightMin.y < kMinExtent) {
        const float middle = (lightMin.y + lightMax.y) * 0.5f;
        lightMin.y = middle - kMinExtent * 0.5f;
        lightMax.y = middle + kMinExtent * 0.5f;
    }

    const float nearPlane = std::max(0.01f, -lightMax.z);
    const float farPlane = std::max(nearPlane + kMinExtent, -lightMin.z);
    return glm::ortho(
        lightMin.x, lightMax.x,
        lightMin.y, lightMax.y,
        nearPlane, farPlane
    ) * view;
}
