
#pragma once
#include "../renderer/GlmTypes.hpp"
#include "../renderer/Buffer.hpp"
#include <memory>


class Mesh {
public:
    Mesh(
        VulkanContext& context,
        const std::vector<Vertex>& vertices,
        const std::vector<uint32_t>& indices
    );

    Mesh(const Mesh&) = delete;
    Mesh& operator=(const Mesh&) = delete;

    Mesh(Mesh&&) noexcept = default;
    Mesh& operator=(Mesh&&) noexcept = default;

    VkBuffer getVertexBuffer() const;
    VkBuffer getIndexBuffer() const;
    uint32_t getIndexCount() const;

private:
    std::unique_ptr<Buffer> m_vertexBuffer;
    std::unique_ptr<Buffer> m_indexBuffer;
    uint32_t m_indexCount = 0;
    
};

