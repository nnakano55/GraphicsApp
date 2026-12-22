
#include "LightingSettings.hpp"
#include <algorithm>
#include <cmath>
#include <glm/ext/vector_float3.hpp>
#include <glm/trigonometric.hpp>
#include <stdexcept>

namespace LightingHelpers {
const char* GetSpecularModelName(SpecularModel model) {
    switch (model) {
        case SpecularModel::Phong: return "Phong";
        case SpecularModel::BlinnPhong: return "Blinn Phong";
        default: throw std::runtime_error("invalid SpecularModel value");
    }
}

const char* GetDebugViewName(DebugView view) {
    switch (view) {
        case DebugView::Lit: return "Lit";
        case DebugView::Normal: return "Normal";
        case DebugView::Tangent: return "Tangent";
        case DebugView::Handedness: return "Handedness";
        case DebugView::MappedNormal: return "MappedNormal";
        case DebugView::ShadowFactor: return "ShadowFactor";
        case DebugView::LightspaceDepth: return "LightspaceDepth";
        default: throw std::runtime_error("invalid DebugView value");
    }
}

// Directional light (doc: B2, S1). Returns the unit direction from the
// surface TOWARD the light:
//   (cos(el) cos(az), cos(el) sin(az), sin(el))   - Z-up world.
// Point-light shadows need a cube map; out of scope.
const glm::vec3 DirectionToLight(float azimuthDeg, float elevationDeg) {
    // Azimuth wraps around the horizon, so it needs no clamp. Elevation must
    // stay in (0, 90]: a sun at or below the horizon lights the underside of
    // the ground plane and casts a shadow map of nothing.
    elevationDeg = std::clamp(elevationDeg, kMinElevationDeg, 90.0f);

    // std::cos/std::sin take radians.
    const float azimuth = glm::radians(azimuthDeg);
    const float elevation = glm::radians(elevationDeg);

    float cosAzimuth = std::cos(azimuth);
    float cosElevation = std::cos(elevation);
    float sinAzimuth = std::sin(azimuth);
    float sinElevation = std::sin(elevation);

    return glm::vec3(cosElevation * cosAzimuth, cosElevation * sinAzimuth, sinElevation); // Z-up
}

}
