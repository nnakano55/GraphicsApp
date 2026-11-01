
#pragma once

#include "VulkanContext.hpp"
#include "Buffer.hpp"
#include <cstdint>
#include <vector>
#include <vulkan/vulkan_core.h>

class DescriptorManager {
public:
    DescriptorManager(
        VulkanContext& context,
        uint32_t framesInFlight,
        uint32_t maxMaterials
    );
    ~DescriptorManager();

    DescriptorManager(const DescriptorManager&) = delete;
    DescriptorManager& operator=(const DescriptorManager&) = delete;

    VkDescriptorSetLayout getFrameLayout() const;
    VkDescriptorSetLayout getMaterialLayout() const;
    VkDescriptorSet getFrameSet(uint32_t frameIndex) const;

    std::vector<VkDescriptorSet> allocateMaterialSets(uint32_t framesInFlight);

    // Sets handed out from m_pool so far, and the pool's maxSets. The pool is
    // never reset or freed from, so allocated only ever grows; when it reaches
    // capacity the next allocation fails. ImGui's pool is separate and not
    // counted here.
    uint32_t getAllocatedSetCount() const;
    uint32_t getSetCapacity() const;

    // TODO(S7): a one-time write of the shadow map (view, comparison
    // sampler, ShadowMap::SAMPLED_LAYOUT) to binding 1 of every frame set.
    void updateFrameSet(
        uint32_t frameIndex,
        const Buffer& frameBuffer,
        VkDeviceSize range
    );

    // TODO(N4a): a normal-map image view, written to binding 2.
    void updateMaterialSet(
        VkDescriptorSet set,
        const Buffer& materialBuffer,
        VkDeviceSize range,
        VkImageView textureImageView,
        VkImageView normalMapImageView,
        VkSampler textureSampler
    );

    void updateDescriptorSet(
        uint32_t frameIndex,
        const Buffer& uniformBuffer,
        VkDeviceSize uniformBufferRange,
        VkImageView textureImageView,
        VkSampler textureSampler
    );

    void updateUniformBuffer(
        uint32_t frameIndex,
        const Buffer& uniformBuffer,
        VkDeviceSize range
    );

    void updateTextureSampler(
        uint32_t frameIndex,
        VkImageView textureImageView,
        VkSampler textureSampler
    );

private:
    void createDescriptorSetLayouts();

    void createDescriptorPool(uint32_t framesInFlight, uint32_t maxMaterials);

    void allocateFrameSets(uint32_t framesInFlight);
    
    void cleanup();

private:
    VulkanContext& m_context;

    std::vector<VkDescriptorSet> m_sets;

    VkDescriptorSetLayout m_frameLayout = VK_NULL_HANDLE;
    VkDescriptorSetLayout m_materialLayout = VK_NULL_HANDLE;
    VkDescriptorPool m_pool = VK_NULL_HANDLE;
    std::vector<VkDescriptorSet> m_frameSets;

    // For the profiler overlay. Counted after each successful allocation;
    // nothing is ever freed back to the pool, so the count only grows.
    uint32_t m_allocatedSetCount = 0;
    uint32_t m_setCapacity = 0;

};



