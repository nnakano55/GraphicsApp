#pragma once

#include "renderer/GlmTypes.hpp"
#include "scene/Model.hpp"
#include <memory>

struct RenderObject {
    std::shared_ptr<Model> model;
    Transform transform;
};

