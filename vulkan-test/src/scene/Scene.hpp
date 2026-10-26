#pragma once

#include "renderer/GlmTypes.hpp"
#include "renderer/VulkanContext.hpp"
#include "scene/AssetHandle.hpp"
#include "scene/RenderObject.hpp"
#include <vector>

class Scene {
public:
    Scene(VulkanContext& context);
    std::vector<RenderObject>& objects();
    const std::vector<RenderObject>& objects() const;
    void addObject(ModelHandle handle, Transform transform);

private:
    VulkanContext& m_context;
    std::vector<RenderObject> m_objects;
    
};

