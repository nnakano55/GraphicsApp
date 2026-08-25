#pragma once

#include "renderer/VulkanContext.hpp"
#include "scene/RenderObject.hpp"
#include <vector>

class Scene {
public:
    Scene(VulkanContext& context);
    std::vector<RenderObject>& objects();
    const std::vector<RenderObject>& objects() const;

private:
    std::vector<RenderObject> m_objects;
    
};

