
#include "LightingSettings.hpp"
#include <algorithm>
#include <cmath>
#include <glm/ext/vector_float3.hpp>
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

// TODO(S1): directional light for shadows - azimuthDeg, elevationDeg
// (clamped to (0, 90]) and a helper returning dirToLight:
//   (cos(el) cos(az), cos(el) sin(az), sin(el))   - Z-up world.
// Point-light shadows need a cube map; out of scope. Doc: B2, S1.
const glm::vec3 DirectionToLight(float azimuthDeg, float elevationDeg) {
    
    // azimuth is horizontal degrees so clamping to 90 is not only unnessesary, but just wrong
    // azimuthDeg = std::clamp(azimuthDeg, 0.0f, 90.0f);
    elevationDeg = std::clamp(elevationDeg, 0.0f, 90.0f);

    float cosAzimuth = std::cos(azimuthDeg);
    float cosElevation = std::cos(elevationDeg);
    float sinAzimuth = std::sin(azimuthDeg);
    float sinElevation = std::sin(elevationDeg);

    return glm::vec3(cosElevation * cosAzimuth, cosElevation * sinAzimuth, sinElevation); // Z-up
}

}
