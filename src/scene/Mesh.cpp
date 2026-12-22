
#include "Mesh.hpp"
#include <memory>

namespace {

Buffer createDeviceLocalBuffer(
    VulkanContext& context,
    const void* sourceData,
    VkDeviceSize size,
    VkBufferUsageFlags finalUsage
) {
    Buffer staging(
        context,
        size,
        VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
            VK_MEMORY_PROPERTY_HOST_COHERENT_BIT
    );

    staging.uploadData(sourceData, size);

    Buffer destination(
        context,
        size,
        VK_BUFFER_USAGE_TRANSFER_DST_BIT | finalUsage,
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT
    );

    context.copyBuffer(
        staging.getHandle(),
        destination.getHandle(),
        size
    );

    return destination;
}

}

Mesh::Mesh(
    VulkanContext& context,
    const std::vector<Vertex>& vertices,
    const std::vector<uint32_t>& indices
) : m_indexCount(indices.size()) {

    if (vertices.empty() || indices.empty()) {
        throw std::invalid_argument(
            "Mesh requires non-empty vertices and indices"
        );
    }

    m_vertexBuffer = std::make_unique<Buffer>(
        createDeviceLocalBuffer(
            context, 
            vertices.data(),
            sizeof(vertices[0]) * vertices.size(),
            VK_BUFFER_USAGE_VERTEX_BUFFER_BIT
        )
    );

    m_indexBuffer = std::make_unique<Buffer>(
        createDeviceLocalBuffer(
            context,
            indices.data(),
            sizeof(indices[0]) * indices.size(),
            VK_BUFFER_USAGE_INDEX_BUFFER_BIT
        )
    );
}

VkBuffer Mesh::getVertexBuffer() const {
    return m_vertexBuffer->getHandle();
}

VkBuffer Mesh::getIndexBuffer() const {
    return m_indexBuffer->getHandle();
}

uint32_t Mesh::getIndexCount() const {
    return m_indexCount;
}

