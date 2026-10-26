#pragma once

#include "VulkanContext.hpp"

#include <cstdint>
#include <vector>
#include <vulkan/vulkan_core.h>

struct GpuScopeTiming {
    const char* name = nullptr;  // string literal passed to beginScope()
    float ms = 0.0f;
};

// GPU pass timings from Vulkan timestamp queries.
//
// One VkQueryPool per frame in flight. A frame slot's queries are written while
// its command buffer executes and read back the next time the CPU comes around
// to that slot - after vkWaitForFences has proved the GPU finished it. So the
// numbers shown are MAX_FRAMES_IN_FLIGHT frames old, and reading them never
// stalls. Do not "fix" that with VK_QUERY_RESULT_WAIT_BIT: waiting on the
// frame just submitted serialises CPU and GPU and distorts the thing you are
// trying to measure.
//
// Each scope uses two queries: 2*i for its start, 2*i + 1 for its end.
//
// Per-frame call order (Renderer::drawFrame / recordCommandBuffer):
//
//   vkWaitForFences(slot)
//   collect(slot)              read back what this slot recorded last time
//   vkBeginCommandBuffer
//   beginFrame(cmd, slot)      reset this slot's queries - OUTSIDE a render pass
//   { GpuZone ... }            any number of scopes, may nest, may sit inside
//                              a render pass
//   vkEndCommandBuffer
//
// Every method is a no-op while isSupported() is false, so the renderer can
// call them unconditionally.
class GpuProfiler {
public:
    GpuProfiler(VulkanContext& context, uint32_t framesInFlight);
    ~GpuProfiler();

    GpuProfiler(const GpuProfiler&) = delete;
    GpuProfiler& operator=(const GpuProfiler&) = delete;

    bool isSupported() const { return m_supported; }

    void collect(uint32_t frameIndex);
    void beginFrame(VkCommandBuffer commandBuffer, uint32_t frameIndex);

    // Returns a scope id for endScope(), or INVALID_SCOPE when the slot is out
    // of queries. endScope() ignores INVALID_SCOPE, so callers need not check.
    uint32_t beginScope(VkCommandBuffer commandBuffer, uint32_t frameIndex, const char* name);
    void endScope(VkCommandBuffer commandBuffer, uint32_t frameIndex, uint32_t scope);

    // Most recent completed frame, in the order the scopes were opened.
    const std::vector<GpuScopeTiming>& getResults() const { return m_results; }

    static constexpr uint32_t MAX_SCOPES = 16;
    static constexpr uint32_t INVALID_SCOPE = UINT32_MAX;

private:
    struct FrameSlot {
        VkQueryPool pool = VK_NULL_HANDLE;

        // names[i] belongs to scope i; its size is the slot's scope count.
        std::vector<const char*> names;

        // True between beginFrame() and the collect() that consumes it. Guards
        // the first MAX_FRAMES_IN_FLIGHT frames, and frames dropped by a
        // swapchain recreate, where nothing was ever written: reading
        // never-written queries is undefined.
        bool hasResults = false;
    };

    VulkanContext& m_context;
    std::vector<FrameSlot> m_frames;
    std::vector<GpuScopeTiming> m_results;

    bool m_supported = false;

    // VkPhysicalDeviceLimits::timestampPeriod: nanoseconds per tick.
    float m_nanosecondsPerTick = 0.0f;

    // Only the low timestampValidBits bits of a result are meaningful.
    uint64_t m_timestampMask = 0;
};

// Scope guard: one GPU timing scope plus a matching debug label, so the same
// name shows up in the overlay, in RenderDoc's event browser and in RGP.
//
// A label opened inside a render pass must be closed inside the same render
// pass (VUID-vkCmdEndDebugUtilsLabelEXT-commandBuffer-01912), so keep a zone's
// lifetime either entirely inside or entirely outside one.
class GpuZone {
public:
    GpuZone(GpuProfiler& profiler, VkCommandBuffer commandBuffer, uint32_t frameIndex, const char* name);
    ~GpuZone();

    GpuZone(const GpuZone&) = delete;
    GpuZone& operator=(const GpuZone&) = delete;

private:
    GpuProfiler& m_profiler;
    VkCommandBuffer m_commandBuffer;
    uint32_t m_frameIndex;
    uint32_t m_scope;
};
