#include "Texture.hpp"
#include "Buffer.hpp"
#include "renderer/Image.hpp"

#include <algorithm>
#include <cmath>
#include <memory>
#include <stdexcept>
#include <sys/types.h>
#include <vulkan/vulkan_core.h>

// TODO(N3a): the format is fixed to SRGB. Normal maps (and any data texture)
// must be R8G8B8A8_UNORM, or the hardware "linearises" 0.5 into ~0.21 and
// every normal tips sideways. Take a colour-space enum in the constructor
// and pick the format from it. Doc: A4, N3a.
namespace {
constexpr VkFormat TEXTURE_FORMAT = VK_FORMAT_R8G8B8A8_SRGB;
constexpr VkFormat TEXTURE_FORMAT_LINEAR = VK_FORMAT_R8G8B8A8_UNORM;
}

Texture::Texture(VulkanContext& context, const CpuTextureData& data, ColorSpace colorSpace) {
if (data.width <= 0 || data.height <= 0 ||
      data.pixels.size() < static_cast<size_t>(data.width) * data.height * 4) {
        throw std::runtime_error("width or height is 0 or area time 4 is less than the pixels size");
    }

    uint32_t mipLevels = static_cast<uint32_t>(std::floor(log2(std::max(data.width, data.height)))) + 1;

    VkDeviceSize imageSize = data.width * data.height * 4;
    Buffer staging(
        context,
        imageSize,
        VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
            VK_MEMORY_PROPERTY_HOST_COHERENT_BIT
    );
    staging.uploadData(data.pixels.data(), imageSize);

    VkFormat format;
    switch (colorSpace) {
        case ColorSpace::Srgb: format = TEXTURE_FORMAT; break;
        case ColorSpace::Linear: format = TEXTURE_FORMAT_LINEAR; break;
        default: format = TEXTURE_FORMAT;
    }
    
    m_image = std::make_unique<Image>(
        context,
        data.width,
        data.height,
        format,
        VK_IMAGE_TILING_OPTIMAL,
        VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
        VK_IMAGE_ASPECT_COLOR_BIT,
        // TODO(N0a): a sampled texture is never multisampled, and an image
        // with samples > 1 may not have mip levels. Works today only at 1x
        // MSAA. Pass VK_SAMPLE_COUNT_1_BIT. Doc: N0.
        mipLevels,
        VK_SAMPLE_COUNT_1_BIT //context.getMsaaSamples()
    );

    context.transitionImageLayout(
        m_image->getImage(),
        format,
        VK_IMAGE_LAYOUT_UNDEFINED,
        VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
        mipLevels
    );

    context.copyBufferToImage(staging.getHandle(), m_image->getImage(), data.width, data.height);
    context.generateMipmaps(m_image->getImage(), format, data.width, data.height, mipLevels);

}
