
#include "LightingSettings.hpp"
#include <stdexcept>

namespace LightingHelpers {
const char* GetSpecularModelName(SpecularModel model) {
    switch (model) {
        case SpecularModel::Phong: return "Phong";
        case SpecularModel::BlinnPhong: return "Blinn Phong";
        default: throw new std::runtime_error("invalid SpecularModel value");
    }
}
}
