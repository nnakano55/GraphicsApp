
#include <filesystem>
#include "Model.hpp"

#include <cstdlib>
#include <glm/detail/qualifier.hpp>
#include <glm/ext/quaternion_geometric.hpp>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_float4.hpp>
#include <glm/geometric.hpp>
#include <stdexcept>
#include <string>
#include <unordered_map>

#include <tiny_obj_loader.h>

Model::Model(VulkanContext& context, const std::filesystem::path& path) {
    loadModel(context, path);
}

Model::Model(VulkanContext& context, CpuModelData data) {
    // m_bounds = data.bounds;
    // The worker thread already computed it in AssetManager::loadObjCpu(), so
    // there is nothing to recompute here - just carry it across before the
    // vertex data is consumed below.
    m_bounds = data.bounds;
    m_meshes.reserve(data.meshes.size());
    
    for (CpuMeshData& meshData : data.meshes) {
        if (meshData.vertices.empty() || meshData.indices.empty()) {
            continue;
        }

        m_meshes.emplace_back(context, meshData.vertices, meshData.indices);
    }

    if (m_meshes.empty()) {
        throw std::runtime_error("CPU model contains no drawable geometry");
    }
}

const std::vector<Mesh>& Model::getMeshes() const {
    return m_meshes;
}

const Aabb& Model::getBounds() const {
    return m_bounds;
}

void Model::loadModel(
    VulkanContext& context,
    const std::filesystem::path& path
) {
    tinyobj::attrib_t attrib;
    std::vector<tinyobj::shape_t> shapes;
    std::vector<tinyobj::material_t> materials;
    std::string err;
    std::string warn;

    if (!tinyobj::LoadObj(&attrib, &shapes, &materials, &warn, &err, path.string().c_str())) {
        throw std::runtime_error(
            "Failed to load model " + path.string() + ": " + (err.empty() ? warn : err)
        );
    }

    m_meshes.reserve(shapes.size());

    for (const auto& shape : shapes) {
        // Dedup is per-mesh: indices below are offsets into this shape's
        // vertex buffer, so the map must not survive across shapes.
        std::unordered_map<Vertex, uint32_t> uniqueVertices;
        std::vector<Vertex> vertices;
        std::vector<uint32_t> indices;

        indices.reserve(shape.mesh.indices.size());

        for (const auto& index : shape.mesh.indices) {
            if (index.vertex_index < 0) {
                throw std::runtime_error(
                    "Model " + path.string() + " has a face without position data"
                );
            }

            Vertex vertex{};
            vertex.pos = {
                attrib.vertices[3 * index.vertex_index + 0],
                attrib.vertices[3 * index.vertex_index + 1],
                attrib.vertices[3 * index.vertex_index + 2],
            };

            // texcoord_index is -1 for faces with no UVs; indexing attrib.texcoords
            // with it reads out of bounds.
            if (index.texcoord_index >= 0) {
                vertex.texCoord = {
                    attrib.texcoords[2 * index.texcoord_index + 0],
                    1.0f - attrib.texcoords[2 * index.texcoord_index + 1],
                };
            } else {
                vertex.texCoord = {0.0f, 0.0f};
            }

            if (index.normal_index >= 0) {
                const std::size_t offset = 3 * static_cast<std::size_t>(index.normal_index);

                vertex.normal = {
                    attrib.normals[offset + 0],
                    attrib.normals[offset + 1],
                    attrib.normals[offset + 2]
                };
            }

            vertex.color = {1.0f, 1.0f, 1.0f};

            // m_bounds.expand(vertex.pos);
            // This is the direct-from-path constructor, which nothing calls
            // right now - the file dialog goes through AssetManager instead.
            // It still compiles, so leaving it out here means this path ships
            // an invalid AABB and its models are never culled.
            m_bounds.expand(vertex.pos);

            auto [it, inserted] = uniqueVertices.try_emplace(
                vertex,
                static_cast<uint32_t>(vertices.size())
            );

            if (inserted) {
                vertices.push_back(vertex);
            }

            indices.push_back(it->second);
        }

        generateSmoothNormals(vertices, indices);

        // Mesh rejects empty geometry; a shape can legitimately carry none
        // (e.g. an OBJ group holding only material or smoothing directives).
        if (vertices.empty() || indices.empty()) {
            continue;
        }

        m_meshes.emplace_back(context, vertices, indices);
    }

    if (m_meshes.empty()) {
        throw std::runtime_error(
            "Model " + path.string() + " contains no drawable geometry"
        );
    }
}

void Model::generateSmoothNormals(std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices) {
    for (Vertex& vertex : vertices) {
        vertex.normal = glm::vec3(0.0f);
    }

    for (std::size_t i = 0; i + 2 < indices.size(); i += 3) {
        const uint32_t i0 = indices[i + 0];
        const uint32_t i1 = indices[i + 1];
        const uint32_t i2 = indices[i + 2];

        const glm::vec3& p0 = vertices[i0].pos;
        const glm::vec3& p1 = vertices[i1].pos;
        const glm::vec3& p2 = vertices[i2].pos;

        const glm::vec3 weightedNormal = glm::cross(p1 - p0, p2 - p0);

        // Do not normalize here. Its length is proportional to triangle area,
        // so larger faces contribute more.
        vertices[i0].normal += weightedNormal;
        vertices[i1].normal += weightedNormal;
        vertices[i2].normal += weightedNormal;
    }

    for (Vertex& vertex : vertices) {
        const float lengthSquared = glm::dot(vertex.normal, vertex.normal);

        if (lengthSquared > 0.0f) {
            vertex.normal = glm::normalize(vertex.normal);
        } else {
            vertex.normal = glm::vec3(0.0f, 1.0f, 0.0f);
        }
    }
}

void Model::generateTangents(std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices) {

    std::vector<glm::vec3> tangents(vertices.size(), glm::vec3(0.0f));
    std::vector<glm::vec3> bitangents(vertices.size(), glm::vec3(0.0f));

    for (std::size_t i = 0; i + 2 < indices.size(); i += 3) {
        const uint32_t i0 = indices[i + 0];
        const uint32_t i1 = indices[i + 1];
        const uint32_t i2 = indices[i + 2];

        const glm::vec3& p0 = vertices[i0].pos;
        const glm::vec3& p1 = vertices[i1].pos;
        const glm::vec3& p2 = vertices[i2].pos;

        const glm::vec2& uv0 = vertices[i0].texCoord;
        const glm::vec2& uv1 = vertices[i1].texCoord;
        const glm::vec2& uv2 = vertices[i2].texCoord;

        const glm::vec3& e1 = p1 - p0;
        const glm::vec3& e2 = p2 - p0;

        float du1 = uv1.x - uv0.x; // how far u changes along edge 1
        float dv1 = uv1.y - uv0.y; // how far v changes along edge 1
        float du2 = uv2.x - uv0.x; // same for edge 2
        float dv2 = uv2.y - uv0.y;

        float det = du1 * dv2 - du2 * dv1;
        if (std::abs(det) < 1e-8f)
            continue; // UVs collapsed: no defined tangent
        
        float r = 1.0f / det;
        glm::vec3 T = r * (dv2 * e1 - dv1 * e2);
        glm::vec3 B = r * (du1 * e2 - du2 * e1);

        tangents[i0] += T;  tangents[i1] += T;  tangents[i2] += T;
        bitangents[i0] += B;  bitangents[i1] += B;  bitangents[i2] += B;
    }

    for (size_t i = 0; i < vertices.size(); i++) {
        const glm::vec3 N = vertices[i].normal;

        // Gram-Schmidt: remove the part of T(tangent) that points along the N(normal)
        glm::vec3 T = tangents[i] - N * glm::dot(N, tangents[i]);

        if (glm::dot(T, T) < 1e-12f) {
            // no usable UVs around this vertex: any vector perpendicular to N
            const glm::vec3 axis = glm::abs(N.z) < 0.9f ? glm::vec3(0, 0, 1) : glm::vec3(1, 0, 0);
            T = glm::cross(N, axis);
        }

        T = glm::normalize(T);

        // +1 when (N, T, B) is right-handed, -1 for mirrored UVs
        const float w = glm::dot(glm::cross(N, T), bitangents[i]) < 0.0f ? -1.0f : 1.0f;

        vertices[i].tangent = glm::vec4(T, w);
    }

}

