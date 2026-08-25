
#pragma once

#include "VulkanContext.hpp"
#include "Buffer.hpp"
#include <array>
#include <vulkan/vulkan_core.h>

class DescriptorManager {
public:
    DescriptorManager(VulkanContext& context, uint32_t framesInFlight);
    ~DescriptorManager();

    DescriptorManager(const DescriptorManager&) = delete;
    DescriptorManager& operator=(const DescriptorManager&) = delete;

    VkDescriptorSetLayout getLayout() const;
    VkDescriptorSet getSet(uint32_t frameIndex) const;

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
    void createDescriptorSetLayout() {
        VkDescriptorSetLayoutBinding uboLayoutBinding;
        uboLayoutBinding.binding = 0;
        uboLayoutBinding.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        uboLayoutBinding.descriptorCount = 1;
        uboLayoutBinding.stageFlags = VK_SHADER_STAGE_VERTEX_BIT;
        uboLayoutBinding.pImmutableSamplers = nullptr;

        VkDescriptorSetLayoutBinding samplerLayoutBinding;
        samplerLayoutBinding.binding = 1;
        samplerLayoutBinding.descriptorCount = 1;
        samplerLayoutBinding.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        samplerLayoutBinding.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
        samplerLayoutBinding.pImmutableSamplers = nullptr;

        std::array<VkDescriptorSetLayoutBinding, 2> bindings = {uboLayoutBinding, samplerLayoutBinding};
        VkDescriptorSetLayoutCreateInfo layoutInfo{};
        layoutInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
        layoutInfo.bindingCount = static_cast<uint32_t>(bindings.size());
        layoutInfo.pBindings = bindings.data();

        if (vkCreateDescriptorSetLayout(m_context.getDevice(), &layoutInfo, nullptr, &m_layout) != VK_SUCCESS) {
            throw std::runtime_error("failed to create descriptor set layout");
        }
    }

    void createDescriptorPool(uint32_t framesInFlight) {
        std::array<VkDescriptorPoolSize, 2> poolSizes{};
        poolSizes[0].type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        poolSizes[0].descriptorCount = static_cast<uint32_t>(framesInFlight);
        poolSizes[1].type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        poolSizes[1].descriptorCount = static_cast<uint32_t>(framesInFlight);

        VkDescriptorPoolCreateInfo poolInfo{};
        poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
        poolInfo.poolSizeCount = static_cast<uint32_t>(poolSizes.size());
        poolInfo.pPoolSizes = poolSizes.data();
        poolInfo.maxSets = static_cast<uint32_t>(framesInFlight);

        if (vkCreateDescriptorPool(m_context.getDevice(), &poolInfo, nullptr, &m_pool) != VK_SUCCESS) {
            throw std::runtime_error("failed to create descriptor pool");
        }
    }

    void allocateDescriptorSets(uint32_t framesInFlight) {
        std::vector<VkDescriptorSetLayout> layouts(framesInFlight, m_layout);
        VkDescriptorSetAllocateInfo allocInfo{};
        allocInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        allocInfo.descriptorPool = m_pool;
        allocInfo.descriptorSetCount = static_cast<uint32_t>(framesInFlight);
        allocInfo.pSetLayouts = layouts.data();

        m_sets.resize(framesInFlight);
        if (vkAllocateDescriptorSets(m_context.getDevice(), &allocInfo, m_sets.data()) != VK_SUCCESS) {
            throw std::runtime_error("failed to allocate descriptor sets");
        }
    }
    
    void cleanup() {
        VkDevice device = m_context.getDevice();

        if (m_pool != VK_NULL_HANDLE) {
            vkDestroyDescriptorPool(device, m_pool, nullptr);
            m_pool = VK_NULL_HANDLE;
        }

        if (m_layout != VK_NULL_HANDLE) {
            vkDestroyDescriptorSetLayout(device, m_layout, nullptr);
            m_layout = VK_NULL_HANDLE;
        }

        m_sets.clear();
    }

private:
    VulkanContext& m_context;

    VkDescriptorSetLayout m_layout = VK_NULL_HANDLE;
    VkDescriptorPool m_pool = VK_NULL_HANDLE;
    std::vector<VkDescriptorSet> m_sets;
    
};



