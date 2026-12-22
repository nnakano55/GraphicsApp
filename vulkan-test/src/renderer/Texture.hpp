#pragma once

#include "Image.hpp"
#include "VulkanContext.hpp"

#include <cstdint>
#include <memory>
#include <vector>
#include <vulkan/vulkan_core.h>

// Decoded pixels waiting for their GPU upload.
//
// Produced by AssetManager::decodeTextureCpu() on a worker thread, so it must
// stay free of any Vulkan state: workers never touch the device.
struct CpuTextureData {
    int width = 0;
    int height = 0;

    // Tightly packed RGBA8, i.e. width * height * 4 bytes. stb is asked for
    // STBI_rgb_alpha so the channel count is always 4 regardless of the file.
    std::vector<uint8_t> pixels;
};

enum ColorSpace {
    Srgb,
    Linear,
};

// A sampled image plus its mip chain, left in SHADER_READ_ONLY_OPTIMAL and
// ready to be written into a descriptor set. Does NOT own a sampler: one
// sampler is shared by every texture and lives in Renderer.
class Texture {
public:
    // Runs on the main thread (AssetManager::processGpuUploads), records
    // single-time command buffers, and blocks until they complete.
    // `colorSpace` selects the image format: sRGB for color textures and
    // linear UNORM for normal maps and other data textures.
    Texture(VulkanContext& context, const CpuTextureData& data, ColorSpace colorSpace);

    Texture(const Texture&) = delete;
    Texture& operator=(const Texture&) = delete;

    VkImageView getImageView() const { return m_image->getImageView(); }

private:
    std::unique_ptr<Image> m_image;
};
