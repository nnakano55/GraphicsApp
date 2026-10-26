
#pragma once

#include "VulkanContext.hpp"
#include <atomic>
#include <cstdint>
#include <vulkan/vulkan_core.h>

class Buffer {
public:
    Buffer(
        VulkanContext& context,
        VkDeviceSize size,
        VkBufferUsageFlags usage,
        VkMemoryPropertyFlags properties
    );

    ~Buffer();

    Buffer(const Buffer&) = delete;
    Buffer& operator=(const Buffer&) = delete;

    Buffer(Buffer&& other) noexcept;
    Buffer& operator=(Buffer&& other) noexcept;

    VkBuffer getHandle() const;
    VkDeviceMemory getMemory() const;
    VkDeviceSize getSize() const;

    void uploadData(const void* data, VkDeviceSize size, VkDeviceSize offset = 0);

    // Process-wide totals over every live Buffer, for the profiler overlay.
    // Bytes are what the driver actually allocated (memRequirements.size),
    // which is often more than the size that was asked for.
    static uint32_t liveCount();
    static uint64_t liveBytes();

private:
    void destroy() noexcept;

    void createBuffer(
        VkDeviceSize size,
        VkBufferUsageFlags usage
    ) {
        VkDevice device = m_context->getDevice();
        VkBufferCreateInfo bufferInfo{};
        bufferInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
        bufferInfo.size = size;
        bufferInfo.usage = usage;
        bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

        if (vkCreateBuffer(device, &bufferInfo, nullptr, &m_buffer) != VK_SUCCESS) {
            throw std::runtime_error("failed to create buffer");
        }

        VkMemoryRequirements memRequirements;
        vkGetBufferMemoryRequirements(device, m_buffer, &memRequirements);

        VkMemoryAllocateInfo allocInfo{};
        allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
        allocInfo.allocationSize = memRequirements.size;
        allocInfo.memoryTypeIndex = m_context->findMemoryType(memRequirements.memoryTypeBits, m_memoryProperties);

        if (vkAllocateMemory(device, &allocInfo, nullptr, &m_memory) != VK_SUCCESS) {
            throw std::runtime_error("failed to allocate buffer memory");
        }

        vkBindBufferMemory(device, m_buffer, m_memory, 0);

        // Count this buffer in only here, after the allocation succeeded - a
        // throw above must not leave the counters inflated. The matching
        // decrement lives in destroy().
        m_allocationSize = allocInfo.allocationSize;
        s_liveCount += 1;
        s_liveBytes += m_allocationSize;
    }

private:
    VulkanContext* m_context = nullptr;
    VkBuffer m_buffer = VK_NULL_HANDLE;
    VkDeviceMemory m_memory = VK_NULL_HANDLE;
    VkDeviceSize m_size = 0;
    VkDeviceSize m_allocationSize = 0;  // 0 until counted in by createBuffer()
    VkMemoryPropertyFlags m_memoryProperties = 0;

    // Atomics although every Buffer is created on the main thread today: the
    // day a worker builds a staging buffer, plain ints would silently tear.
    static std::atomic<uint32_t> s_liveCount;
    static std::atomic<uint64_t> s_liveBytes;
};

