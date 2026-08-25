
#include "Scene.hpp"
#include "renderer/GlmTypes.hpp"
#include "scene/RenderObject.hpp"
#include <memory>

Scene::Scene(VulkanContext& context) {
    Transform transform{};
    RenderObject renderObj {
        std::make_shared<Model>(context, "assets/models/viking_room.obj"),
        transform
    };
    m_objects.push_back(renderObj);
}

std::vector<RenderObject>& Scene::objects() {
    return m_objects;
}

const std::vector<RenderObject>& Scene::objects() const {
    return m_objects;
}
