
#include <array>
#include "Descriptor.hpp"
#include <cstdint>
#include <vulkan/vulkan_core.h>

DescriptorManager::DescriptorManager(
    VulkanContext& context,
    uint32_t framesInFlight,
    uint32_t maxMaterials
) : m_context(context) {
    createDescriptorSetLayouts();
    createDescriptorPool(framesInFlight, maxMaterials);
    allocateFrameSets(framesInFlight);
    allocateMaterialSets(framesInFlight);
}

VkDescriptorSetLayout DescriptorManager::getFrameLayout() const {
    return m_frameLayout;
}

VkDescriptorSetLayout DescriptorManager::getMaterialLayout() const {
    return m_materialLayout;
}

VkDescriptorSet DescriptorManager::getFrameSet(uint32_t frameIndex) const {
    return m_frameSets.at(frameIndex);
}

DescriptorManager::~DescriptorManager() {
    cleanup();
}

void DescriptorManager::updateFrameSet(
    uint32_t frameIndex,
    const Buffer& frameBuffer,
    VkDeviceSize range
) {
    VkDescriptorBufferInfo bufferInfo{};
    bufferInfo.buffer = frameBuffer.getHandle();
    bufferInfo.offset = 0;
    bufferInfo.range = range;

    VkWriteDescriptorSet write{};
    write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    write.dstSet = m_frameSets.at(frameIndex);
    write.dstBinding = 0;
    write.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    write.descriptorCount = 1;
    write.pBufferInfo = &bufferInfo;

    vkUpdateDescriptorSets(
        m_context.getDevice(),
        1,
        &write,
        0,
        nullptr
    );
}

std::vector<VkDescriptorSet> DescriptorManager::allocateMaterialSets(uint32_t framesInFlight) {
    std::vector<VkDescriptorSetLayout> layouts(
        framesInFlight,
        m_materialLayout
    );

    std::vector<VkDescriptorSet> sets(framesInFlight);

    VkDescriptorSetAllocateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    info.descriptorPool = m_pool;
    info.descriptorSetCount = framesInFlight;
    info.pSetLayouts = layouts.data();

    if (vkAllocateDescriptorSets(m_context.getDevice(), &info, sets.data()) != VK_SUCCESS) {
        throw std::runtime_error("failed to allocate material descriptor sets");
    }

    m_allocatedSetCount += framesInFlight;

    return sets;
}

void DescriptorManager::updateMaterialSet(
    VkDescriptorSet set,
    const Buffer& materialBuffer,
    VkDeviceSize range,
    VkImageView textureImageView,
    VkImageView normalMapImageView,
    VkSampler textureSampler
) {
    VkDescriptorBufferInfo bufferInfo{};
    bufferInfo.buffer = materialBuffer.getHandle();
    bufferInfo.offset = 0;
    bufferInfo.range = range;

    VkDescriptorImageInfo imageInfo{};
    imageInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    imageInfo.imageView = textureImageView;
    imageInfo.sampler = textureSampler;

    VkDescriptorImageInfo normalMapImageInfo{};
    normalMapImageInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    normalMapImageInfo.imageView = normalMapImageView;
    normalMapImageInfo.sampler = textureSampler;

    std::array<VkWriteDescriptorSet, 3> writes{};

    writes[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[0].dstSet = set;
    writes[0].dstBinding = 0;
    writes[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    writes[0].descriptorCount = 1;
    writes[0].pBufferInfo = &bufferInfo;

    writes[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[1].dstSet = set;
    writes[1].dstBinding = 1;
    writes[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    writes[1].descriptorCount = 1;
    writes[1].pImageInfo = &imageInfo;

    writes[2].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[2].dstSet = set;
    writes[2].dstBinding = 2;
    writes[2].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    writes[2].descriptorCount = 1;
    writes[2].pImageInfo = &normalMapImageInfo;

    vkUpdateDescriptorSets(
        m_context.getDevice(),
        static_cast<uint32_t>(writes.size()),
        writes.data(),
        0,
        nullptr
    );
}

void DescriptorManager::cleanup()
{
    const VkDevice device = m_context.getDevice();

    if (m_pool != VK_NULL_HANDLE) {
        vkDestroyDescriptorPool(device, m_pool, nullptr);
        m_pool = VK_NULL_HANDLE;
    }

    if (m_materialLayout != VK_NULL_HANDLE) {
        vkDestroyDescriptorSetLayout(device, m_materialLayout, nullptr);
        m_materialLayout = VK_NULL_HANDLE;
    }

    if (m_frameLayout != VK_NULL_HANDLE) {
        vkDestroyDescriptorSetLayout(device, m_frameLayout, nullptr);
        m_frameLayout = VK_NULL_HANDLE;
    }

    m_frameSets.clear();
}

void DescriptorManager::updateDescriptorSet(
    uint32_t frameIndex,
    const Buffer& uniformBuffer,
    VkDeviceSize uniformBufferRange,
    VkImageView textureImageView,
    VkSampler textureSampler
) {
    if (frameIndex >= m_sets.size()) {
        throw std::runtime_error(
            "DescriptorManager::updateDescriptorSet frame index out of range"
        );
    }

    VkDescriptorBufferInfo bufferInfo{};
    bufferInfo.buffer = uniformBuffer.getHandle();
    bufferInfo.offset = 0;
    bufferInfo.range = uniformBufferRange;

    VkDescriptorImageInfo imageInfo{};
    imageInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    imageInfo.imageView = textureImageView;
    imageInfo.sampler = textureSampler;

    std::array<VkWriteDescriptorSet, 2> descriptorWrites{};

    descriptorWrites[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    descriptorWrites[0].dstSet = m_sets[frameIndex];
    descriptorWrites[0].dstBinding = 0;
    descriptorWrites[0].dstArrayElement = 0;
    descriptorWrites[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    descriptorWrites[0].descriptorCount = 1;
    descriptorWrites[0].pBufferInfo = &bufferInfo;

    descriptorWrites[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    descriptorWrites[1].dstSet = m_sets[frameIndex];
    descriptorWrites[1].dstBinding = 1;
    descriptorWrites[1].dstArrayElement = 0;
    descriptorWrites[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    descriptorWrites[1].descriptorCount = 1;
    descriptorWrites[1].pImageInfo = &imageInfo;

    vkUpdateDescriptorSets(
        m_context.getDevice(),
        static_cast<uint32_t>(descriptorWrites.size()),
        descriptorWrites.data(),
        0,
        nullptr
    );
}

void DescriptorManager::updateUniformBuffer(
    uint32_t frameIndex,
    const Buffer& uniformBuffer,
    VkDeviceSize range
) {
    if (frameIndex >= m_sets.size()) {
        throw std::runtime_error(
            "DescriptorManager::updateUniformBuffer frame index out of range"
        );
    }

    VkDescriptorBufferInfo bufferInfo{};
    bufferInfo.buffer = uniformBuffer.getHandle();
    bufferInfo.offset = 0;
    bufferInfo.range = range;

    VkWriteDescriptorSet descriptorWrite{};
    descriptorWrite.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    descriptorWrite.dstSet = m_sets[frameIndex];
    descriptorWrite.dstBinding = 0;
    descriptorWrite.dstArrayElement = 0;
    descriptorWrite.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    descriptorWrite.descriptorCount = 1;
    descriptorWrite.pBufferInfo = &bufferInfo;

    vkUpdateDescriptorSets(
        m_context.getDevice(),
        1,
        &descriptorWrite,
        0,
        nullptr
    );
}

void DescriptorManager::updateTextureSampler(
    uint32_t frameIndex,
    VkImageView textureImageView,
    VkSampler textureSampler
) {
    if (frameIndex >= m_sets.size()) {
        throw std::runtime_error(
            "DescriptorManager::updateTextureSampler frame index out of range"
        );
    }

    VkDescriptorImageInfo imageInfo{};
    imageInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    imageInfo.imageView = textureImageView;
    imageInfo.sampler = textureSampler;

    VkWriteDescriptorSet descriptorWrite{};
    descriptorWrite.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    descriptorWrite.dstSet = m_sets[frameIndex];
    descriptorWrite.dstBinding = 1;
    descriptorWrite.dstArrayElement = 0;
    descriptorWrite.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    descriptorWrite.descriptorCount = 1;
    descriptorWrite.pImageInfo = &imageInfo;

    vkUpdateDescriptorSets(
        m_context.getDevice(),
        1,
        &descriptorWrite,
        0,
        nullptr
    );
}

void DescriptorManager::createDescriptorSetLayouts() {
    VkDescriptorSetLayoutBinding frameBinding{};
    frameBinding.binding = 0;
    frameBinding.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    frameBinding.descriptorCount = 1;
    frameBinding.stageFlags =
        VK_SHADER_STAGE_VERTEX_BIT |
        VK_SHADER_STAGE_FRAGMENT_BIT;

    // TODO(S7): binding 1 = shadow map, COMBINED_IMAGE_SAMPLER, fragment
    // stage. The frame set is the right home: it changes per frame and is
    // the same for every draw. Doc: C7.
    VkDescriptorSetLayoutCreateInfo frameInfo{};
    frameInfo.sType =
        VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    frameInfo.bindingCount = 1;
    frameInfo.pBindings = &frameBinding;

    if (vkCreateDescriptorSetLayout(m_context.getDevice(), &frameInfo, nullptr, &m_frameLayout) != VK_SUCCESS) {
        throw std::runtime_error("failed to create descriptor set layout");
    }

    VkDescriptorSetLayoutBinding materialBufferBinding{};
    materialBufferBinding.binding = 0;
    materialBufferBinding.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    materialBufferBinding.descriptorCount = 1;
    materialBufferBinding.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;

    VkDescriptorSetLayoutBinding textureBinding{};
    textureBinding.binding = 1;
    textureBinding.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    textureBinding.descriptorCount = 1;
    textureBinding.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;

    VkDescriptorSetLayoutBinding normalMapBinding{};
    normalMapBinding.binding = 2;
    normalMapBinding.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    normalMapBinding.descriptorCount = 1;
    normalMapBinding.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    
    // TODO(N4a): binding 2 = normal map, COMBINED_IMAGE_SAMPLER, fragment
    // stage. Doc: C7, N4.
    std::array<VkDescriptorSetLayoutBinding, 3> bindings{
        materialBufferBinding,
        textureBinding,
        normalMapBinding
    };

    VkDescriptorSetLayoutCreateInfo materialInfo{};
    materialInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    materialInfo.bindingCount = static_cast<uint32_t>(bindings.size());
    materialInfo.pBindings = bindings.data();

    if (vkCreateDescriptorSetLayout(m_context.getDevice(), &materialInfo, nullptr, &m_materialLayout) != VK_SUCCESS) {
        vkDestroyDescriptorSetLayout(
            m_context.getDevice(),
            m_frameLayout,
            nullptr
        );
        m_frameLayout = VK_NULL_HANDLE;

        throw std::runtime_error(
            "failed to create material descriptor set layout"
        );
    }
}

void DescriptorManager::createDescriptorPool(uint32_t framesInFlight, uint32_t maxMaterials) {
    const uint32_t materialSetCount = framesInFlight * maxMaterials;

    std::array<VkDescriptorPoolSize, 2> poolSizes{};

    poolSizes[0].type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    poolSizes[0].descriptorCount = framesInFlight + materialSetCount;

    // TODO(N4a/S7): image samplers = materialSetCount * 2 (albedo + normal)
    // + framesInFlight (shadow map). An undersized pool only fails at
    // allocation time.
    poolSizes[1].type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    poolSizes[1].descriptorCount = materialSetCount * 2;

    VkDescriptorPoolCreateInfo poolInfo{};
    poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    poolInfo.poolSizeCount = static_cast<uint32_t>(poolSizes.size());
    poolInfo.pPoolSizes = poolSizes.data();
    poolInfo.maxSets = framesInFlight + materialSetCount;

    if (vkCreateDescriptorPool(m_context.getDevice(), &poolInfo, nullptr, &m_pool) != VK_SUCCESS) {
        throw std::runtime_error("failed to create descriptor pool");
    }

    m_setCapacity = poolInfo.maxSets;
}

void DescriptorManager::allocateFrameSets(uint32_t framesInFlight) {
    std::vector<VkDescriptorSetLayout> layouts(framesInFlight, m_frameLayout);

    VkDescriptorSetAllocateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    info.descriptorPool = m_pool;
    info.descriptorSetCount = framesInFlight;
    info.pSetLayouts = layouts.data();

    m_frameSets.resize(framesInFlight);

    if (vkAllocateDescriptorSets(m_context.getDevice(), &info, m_frameSets.data()) != VK_SUCCESS) {
        throw std::runtime_error("failed to allocate frame descriptor sets");
    }

    m_allocatedSetCount += framesInFlight;
}

uint32_t DescriptorManager::getAllocatedSetCount() const {
    return m_allocatedSetCount;
}

uint32_t DescriptorManager::getSetCapacity() const {
    return m_setCapacity;
}

