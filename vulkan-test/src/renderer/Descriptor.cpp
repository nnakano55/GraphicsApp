
#include "Descriptor.hpp"
#include "GlmTypes.hpp"

DescriptorManager::DescriptorManager(
    VulkanContext& context,
    uint32_t framesInFlight
) : m_context(context) {
    createDescriptorSetLayout();
    createDescriptorPool(framesInFlight);
    allocateDescriptorSets(framesInFlight);
}

DescriptorManager::~DescriptorManager() {
    cleanup();
}

VkDescriptorSetLayout DescriptorManager::getLayout() const {
    return m_layout;
}

VkDescriptorSet DescriptorManager::getSet(uint32_t frameIndex) const {
    if (frameIndex >= m_sets.size()) {
        throw std::runtime_error(
            "DescriptorManager::getSet frame index out of range"
        );
    }
    return m_sets[frameIndex];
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
