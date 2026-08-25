#pragma once

#include "Mesh.hpp"

#include <filesystem>
#include <vector>

class Model {
public:
    Model(
        VulkanContext& context,
        const std::filesystem::path& path
    );

    Model(const Model&) = delete;
    Model& operator=(const Model&) = delete;

    Model(Model&&) noexcept = default;
    Model& operator=(Model&&) noexcept = default;

    const std::vector<Mesh>& getMeshes() const;

private:
    void loadModel(VulkanContext& context, const std::filesystem::path& path);

    void generateSmoothNormals(std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices);

private:
    std::vector<Mesh> m_meshes;

};
