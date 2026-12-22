#pragma once

#include <cstdint>

// What the renderer did in the most recently recorded frame. Reset at the top
// of Renderer::drawFrame() and filled while recording, so it always describes
// one whole frame - never a mix of two.
struct RenderStats {
    // Workload. Counted in Renderer::drawModel() / recordCommandBuffer().
    uint32_t objects = 0;       // render-queue size actually submitted
    uint32_t drawCalls = 0;     // vkCmdDraw* issued for the scene (ImGui excluded)
    uint64_t triangles = 0;     // sum of indexCount / 3 over those draws
    uint32_t vertexBufferBinds = 0;
    uint32_t indexBufferBinds = 0;
    // TODO(S6): shadowDrawCalls, shadowTriangles.

    // Renderer-side CPU phases, in milliseconds. The interesting one is
    // fenceWaitMs: when it dominates, the CPU is waiting on the GPU and the
    // frame is GPU-bound; when it is ~0, the CPU is the bottleneck.
    float fenceWaitMs = 0.0f;
    float acquireMs = 0.0f;     // vkAcquireNextImageKHR; blocks under FIFO
    float recordMs = 0.0f;      // recordCommandBuffer()
    float submitPresentMs = 0.0f;
};

// Live GPU-side objects. These are process-wide counts, not per frame, so a
// number that climbs while nothing is being loaded is a leak.
struct ResourceStats {
    uint32_t liveBuffers = 0;
    uint64_t liveBufferBytes = 0;

    // Every Buffer owns one vkAllocateMemory. Drivers only guarantee
    // maxMemoryAllocationCount (often 4096) of those, which is the real
    // reason engines sub-allocate - watch this one.
    uint32_t liveDeviceAllocations = 0;
    uint32_t maxDeviceAllocations = 0;

    uint32_t descriptorSetsAllocated = 0;
    uint32_t descriptorSetCapacity = 0;
};
