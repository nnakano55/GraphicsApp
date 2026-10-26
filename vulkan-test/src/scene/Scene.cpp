
#include "Scene.hpp"
#include "renderer/GlmTypes.hpp"
#include "scene/AssetHandle.hpp"
#include "scene/RenderObject.hpp"

Scene::Scene(VulkanContext& context) : m_context(context) {
}

void Scene::addObject(ModelHandle handle, Transform transform) {
    RenderObject renderObj {
        handle,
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
