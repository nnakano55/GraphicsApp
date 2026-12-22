#include "GpuProfiler.hpp"

#include "../utils/VulkanDebugUtils.hpp"

#include <array>
#include <cstdint>
#include <stdexcept>
#include <vector>
#include <vulkan/vulkan_core.h>

GpuProfiler::GpuProfiler(VulkanContext& context, uint32_t framesInFlight)
    : m_context(context),
      m_frames(framesInFlight) {
    VkPhysicalDevice physicalDevice = m_context.getPhysicalDevice();

    // Timestamps are per queue family. Two-call pattern: on the second call
    // `count` is the capacity of the array, so it must be passed again.
    uint32_t count = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(physicalDevice, &count, nullptr);

    std::vector<VkQueueFamilyProperties> familyProps(count);
    vkGetPhysicalDeviceQueueFamilyProperties(physicalDevice, &count, familyProps.data());

    const uint32_t graphicsFamily = m_context.getQueueFamilyIndices()
        .graphicsFamily
        .value();

    // 0 means this queue cannot write timestamps at all; stay unsupported and
    // every other method no-ops.
    const uint32_t validBits = familyProps[graphicsFamily].timestampValidBits;
    if (validBits == 0) {
        return;
    }

    // validBits is a bit count; the mask is that many low bits set. Shifting a
    // 64-bit value by 64 is undefined, hence the special case.
    m_timestampMask = validBits >= 64 ? ~0ull : (1ull << validBits) - 1;

    // Nanoseconds per tick. Not 1 on most hardware.
    VkPhysicalDeviceProperties properties{};
    vkGetPhysicalDeviceProperties(physicalDevice, &properties);
    m_nanosecondsPerTick = properties.limits.timestampPeriod;

    const VkDevice device = m_context.getDevice();
    for (FrameSlot& frame : m_frames) {
        VkQueryPoolCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO;
        info.queryType = VK_QUERY_TYPE_TIMESTAMP;
        info.queryCount = MAX_SCOPES * 2;

        if (vkCreateQueryPool(device, &info, nullptr, &frame.pool) != VK_SUCCESS) {
            // The destructor does not run for a throwing constructor, so free
            // the pools earlier slots already made.
            for (FrameSlot& created : m_frames) {
                if (created.pool != VK_NULL_HANDLE) {
                    vkDestroyQueryPool(device, created.pool, nullptr);
                    created.pool = VK_NULL_HANDLE;
                }
            }
            throw std::runtime_error("failed to create GPU profiler query pool");
        }
    }

    // Last, so a throw above leaves the object reporting "unsupported".
    m_supported = true;
}

GpuProfiler::~GpuProfiler() {
    const VkDevice device = m_context.getDevice();

    for (FrameSlot& frame : m_frames) {
        if (frame.pool != VK_NULL_HANDLE) {
            vkDestroyQueryPool(device, frame.pool, nullptr);
            frame.pool = VK_NULL_HANDLE;
        }
    }
}

void GpuProfiler::collect(uint32_t frameIndex) {
    if (!m_supported) {
        return;
    }

    FrameSlot& frame = m_frames[frameIndex];

    // Nothing written since the last collect: keep showing the last good frame.
    if (!frame.hasResults || frame.names.empty()) {
        return;
    }

    const uint32_t queryCount = static_cast<uint32_t>(frame.names.size()) * 2;
    std::vector<uint64_t> ticks(queryCount);

    // No WAIT_BIT: the fence already proved this slot's work completed.
    // Anything but VK_SUCCESS (i.e. VK_NOT_READY) means skip this frame.
    const VkResult result = vkGetQueryPoolResults(
        m_context.getDevice(),
        frame.pool,
        0,
        queryCount,
        sizeof(uint64_t) * ticks.size(),
        ticks.data(),
        sizeof(uint64_t),
        VK_QUERY_RESULT_64_BIT
    );

    frame.hasResults = false;

    if (result != VK_SUCCESS) {
        return;
    }

    m_results.clear();

    for (std::size_t i = 0; i < frame.names.size(); i++) {
        // Subtract in integer ticks first: the absolute values are ~1e12 and a
        // float only has 24 bits of mantissa.
        const uint64_t begin = ticks[2 * i] & m_timestampMask;
        const uint64_t end = ticks[2 * i + 1] & m_timestampMask;
        const uint64_t elapsed = (end - begin) & m_timestampMask;  // survives one wrap

        m_results.push_back(GpuScopeTiming{
            .name = frame.names[i],
            .ms = static_cast<float>(static_cast<double>(elapsed) * m_nanosecondsPerTick / 1e6)
        });
    }
}

void GpuProfiler::beginFrame(VkCommandBuffer commandBuffer, uint32_t frameIndex) {
    if (!m_supported) {
        return;
    }

    // Queries must be reset before every write, and resets are illegal inside
    // a render pass - hence its own call straight after vkBeginCommandBuffer.
    FrameSlot& frame = m_frames[frameIndex];
    vkCmdResetQueryPool(commandBuffer, frame.pool, 0, MAX_SCOPES * 2);
    frame.names.clear();
    frame.hasResults = true;
}

uint32_t GpuProfiler::beginScope(VkCommandBuffer commandBuffer, uint32_t frameIndex, const char* name) {
    if (!m_supported) {
        return INVALID_SCOPE;
    }

    FrameSlot& frame = m_frames[frameIndex];

    if (frame.names.size() == MAX_SCOPES) {
        return INVALID_SCOPE;
    }

    const uint32_t scope = static_cast<uint32_t>(frame.names.size());
    frame.names.push_back(name);

    // TOP_OF_PIPE here and BOTTOM_OF_PIPE in endScope() bracket everything
    // recorded in between. Drivers may round stages, so treat sub-0.01 ms
    // differences as noise.
    vkCmdWriteTimestamp(commandBuffer, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, frame.pool, 2 * scope);

    return scope;
}

void GpuProfiler::endScope(VkCommandBuffer commandBuffer, uint32_t frameIndex, uint32_t scope) {
    if (!m_supported || scope == INVALID_SCOPE) {
        return;
    }

    FrameSlot& frame = m_frames[frameIndex];
    vkCmdWriteTimestamp(commandBuffer, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, frame.pool, 2 * scope + 1);
}

GpuZone::GpuZone(
    GpuProfiler& profiler,
    VkCommandBuffer commandBuffer,
    uint32_t frameIndex,
    const char* name
) : m_profiler(profiler),
    m_commandBuffer(commandBuffer),
    m_frameIndex(frameIndex),
    m_scope(profiler.beginScope(commandBuffer, frameIndex, name)) {
    beginDebugLabel(commandBuffer, name);
}

GpuZone::~GpuZone() {
    endDebugLabel(m_commandBuffer);
    m_profiler.endScope(m_commandBuffer, m_frameIndex, m_scope);
}
