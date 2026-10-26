
#include "LightingSettings.hpp"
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
}
