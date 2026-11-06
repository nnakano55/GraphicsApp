
#include <atomic>
#include "Buffer.hpp"
#include <stdexcept>
#include <vulkan/vulkan_core.h>

std::atomic<uint32_t> Buffer::s_liveCount{0};
std::atomic<uint64_t> Buffer::s_liveBytes{0};

uint32_t Buffer::liveCount() {
    return s_liveCount.load(std::memory_order_relaxed);
}

uint64_t Buffer::liveBytes() {
    return s_liveBytes.load(std::memory_order_relaxed);
}

Buffer::Buffer(
    VulkanContext& context,
    VkDeviceSize size,
    VkBufferUsageFlags usage,
    VkMemoryPropertyFlags properties
) : m_context(&context), m_size(size), m_memoryProperties(properties) {
    createBuffer(size, usage);
}

Buffer::~Buffer() {
    destroy();
}

void Buffer::destroy() noexcept {
    if (m_context == nullptr) {
        return;
    }

    VkDevice device = m_context->getDevice();
    vkDestroyBuffer(device, m_buffer, nullptr);
    vkFreeMemory(device, m_memory, nullptr);

    // Only a buffer createBuffer() actually counted in. A moved-from Buffer
    // never reaches here (m_context is null), so no double decrement.
    if (m_allocationSize != 0) {
        s_liveCount -= 1;
        s_liveBytes -= m_allocationSize;
    }

    m_buffer = VK_NULL_HANDLE;
    m_memory = VK_NULL_HANDLE;
    m_context = nullptr;
    m_size = 0;
    m_allocationSize = 0;
    m_memoryProperties = 0;
}

Buffer::Buffer(Buffer&& other) noexcept :
    m_context(other.m_context),
    m_buffer(other.m_buffer),
    m_memory(other.m_memory),
    m_size(other.m_size),
    m_allocationSize(other.m_allocationSize),
    m_memoryProperties(other.m_memoryProperties) {
    other.m_buffer = VK_NULL_HANDLE;
    other.m_memory = VK_NULL_HANDLE;
    other.m_context = nullptr;
    other.m_size = 0;
    other.m_allocationSize = 0;
    other.m_memoryProperties = 0;
}

Buffer& Buffer::operator=(Buffer&& other) noexcept {
    if (this != &other) {
        destroy();

        m_context = other.m_context;
        m_buffer = other.m_buffer;
        m_memory = other.m_memory;
        m_size = other.m_size;
        m_allocationSize = other.m_allocationSize;
        m_memoryProperties = other.m_memoryProperties;

        other.m_buffer = VK_NULL_HANDLE;
        other.m_memory = VK_NULL_HANDLE;
        other.m_context = nullptr;
        other.m_size = 0;
        other.m_allocationSize = 0;
        other.m_memoryProperties = 0;
    }

    return *this;
}

VkBuffer Buffer::getHandle() const {
    return m_buffer;
}

VkDeviceMemory Buffer::getMemory() const {
    return m_memory;
}

VkDeviceSize Buffer::getSize() const {
    return m_size;
}

void Buffer::uploadData(const void* data, VkDeviceSize size, VkDeviceSize offset) {
    if (data == nullptr) {
        throw std::runtime_error("Buffer::uploadData received null data pointer");
    }

    if (m_context == nullptr ||
        m_buffer == VK_NULL_HANDLE ||
        m_memory == VK_NULL_HANDLE) {
        throw std::runtime_error("Buffer::uploadData called on invalid buffer");
    }

    if (offset > m_size || size > m_size - offset) {
        throw std::runtime_error("Buffer::uploadData size exceeds buffer size");
    }

    if (!(m_memoryProperties & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT)) {
        throw std::runtime_error("Buffer::uploadData called on non-host-visible buffer");
    }

    void* mappedData = nullptr;
    VkDevice device = m_context->getDevice();
    if (vkMapMemory(device, m_memory, 0, size, 0, &mappedData) != VK_SUCCESS) {
        throw std::runtime_error("failed to map buffer memory");
    }

    memcpy(mappedData, data, static_cast<size_t>(size));

    if (!(m_memoryProperties & VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)) {
        VkMappedMemoryRange mappedRange{};
        mappedRange.sType = VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE;
        mappedRange.memory = m_memory;
        mappedRange.offset = offset;
        mappedRange.size = size;

        vkFlushMappedMemoryRanges(
            m_context->getDevice(),
            1,
            &mappedRange
        );
    }

    vkUnmapMemory(device, m_memory);
}

