
#include "Image.hpp"

Image::Image(
    VulkanContext& context,
    uint32_t width,
    uint32_t height,
    VkFormat format,
    VkImageTiling tiling,
    VkImageUsageFlags usage,
    VkMemoryPropertyFlags properties,
    VkImageAspectFlags aspectFlags,
    uint32_t mipLevels,
    VkSampleCountFlagBits samples
) : m_context(&context),
    m_width(width),
    m_height(height),
    m_mipLevels(mipLevels),
    m_samples(samples),
    m_format(format) {
    try {
        createImage(tiling, usage, properties);
        createImageView(aspectFlags);
    } catch (...) {
        cleanup();
        throw;
    }
}

Image::~Image() {
    cleanup();
}

Image::Image(Image&& other) noexcept
    : m_context(other.m_context),
    m_width(other.m_width),
    m_height(other.m_height),
    m_mipLevels(other.m_mipLevels),
    m_samples(other.m_samples),
    m_image(other.m_image),
    m_memory(other.m_memory),
    m_imageView(other.m_imageView),
    m_format(other.m_format) {
    other.m_context = nullptr;
    other.m_image = VK_NULL_HANDLE;
    other.m_memory = VK_NULL_HANDLE;
    other.m_imageView = VK_NULL_HANDLE;
    other.m_width = 0;
    other.m_height = 0;
    other.m_mipLevels = 1;
    other.m_format = VK_FORMAT_UNDEFINED;
    other.m_samples = VK_SAMPLE_COUNT_1_BIT;
}

Image& Image::operator=(Image&& other) noexcept {
    if (this != &other) {
        cleanup();

        m_context = other.m_context;

        m_image = other.m_image;
        m_memory = other.m_memory;
        m_imageView = other.m_imageView;

        m_width = other.m_width;
        m_height = other.m_height;
        m_mipLevels = other.m_mipLevels;

        m_format = other.m_format;
        m_samples = other.m_samples;

        other.m_context = nullptr;
        other.m_image = VK_NULL_HANDLE;
        other.m_memory = VK_NULL_HANDLE;
        other.m_imageView = VK_NULL_HANDLE;

        other.m_width = 0;
        other.m_height = 0;
        other.m_mipLevels = 1;
        other.m_format = VK_FORMAT_UNDEFINED;
        other.m_samples = VK_SAMPLE_COUNT_1_BIT;
    }

    return *this;
}

VkImage Image::getImage() const {
    return m_image;
}

VkImageView Image::getImageView() const {
    return m_imageView;
}

VkFormat Image::getFormat() const {
    return m_format;
}
