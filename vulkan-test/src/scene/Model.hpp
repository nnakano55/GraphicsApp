#pragma once

#include "Mesh.hpp"
#include "Aabb.hpp"
#include "renderer/GlmTypes.hpp"

#include <filesystem>
#include <vector>

struct CpuMeshData {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;

    // Model space, filled during the CPU load pass. Frustum culling needs it
    // on the main thread, so it has to ride along with the vertex data rather
    // than be recomputed after the vertices are handed to the GPU.
    Aabb bounds;
};

struct CpuModelData {
    std::vector<CpuMeshData> meshes;

    // Union of every mesh's bounds.
    Aabb bounds;
};

class Model {
public:
    Model(
        VulkanContext& context,
        const std::filesystem::path& path
    );

    Model(
        VulkanContext& context,
        CpuModelData data
    );

    Model(const Model&) = delete;
    Model& operator=(const Model&) = delete;

    Model(Model&&) noexcept = default;
    Model& operator=(Model&&) noexcept = default;

    const std::vector<Mesh>& getMeshes() const;

    // Model space. Invalid when the load path failed to fill it, which callers
    // must treat as "always visible".
    const Aabb& getBounds() const;

    static void generateSmoothNormals(std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices);

    static void generateTangents(std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices);

private:
    void loadModel(VulkanContext& context, const std::filesystem::path& path);


private:
    std::vector<Mesh> m_meshes;
    Aabb m_bounds;

};
