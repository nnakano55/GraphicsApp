#pragma once
#include <cstddef>
#include <deque>
#include <filesystem>
#include <memory>
#include <string>
#include <unordered_map>
#include "AssetHandle.hpp"
#include "../utils/JobSystem.hpp"
#include "../utils/ConcurrentQueue.hpp"
#include "renderer/Texture.hpp"

class AssetManager {
public:
    explicit AssetManager(size_t workerCount);

    AssetManager(const AssetManager&) = delete;
    AssetManager& operator=(const AssetManager&) = delete;

    ModelHandle loadModelAsync(
        const std::filesystem::path& path
    );

    // Queues a decode on the job system and returns immediately. Re-requesting
    // a path already known returns the existing handle instead of decoding it
    // twice.
    TextureHandle loadTextureAsync(
        const std::filesystem::path& path,
        ColorSpace colorSpace
    );

    // Drains both completion queues and performs the GPU-side work on the
    // calling (main) thread. The budget applies per asset kind.
    void processGpuUploads(
        VulkanContext& context,
        std::size_t maximumUploadsPerFrame = 1
    );

    AssetState getState(ModelHandle handle) const;
    AssetState getState(TextureHandle handle) const;

    std::shared_ptr<const Model> tryGetModel(ModelHandle handle) const;

    // Null until the record reaches AssetState::Ready.
    std::shared_ptr<const Texture> tryGetTexture(TextureHandle handle) const;

    std::string getError(ModelHandle handle) const;
    std::string getError(TextureHandle handle) const;

    CpuModelData loadObjCpu(const std::filesystem::path& path);

    // Runs on a worker thread. Must touch no Vulkan state and no AssetManager
    // member other than through the completion queue.
    CpuTextureData decodeTextureCpu(const std::filesystem::path& path);

    // Newest first, at most MAX_RECENT_LOADS entries. Main thread only.
    const std::deque<AssetLoadTiming>& getRecentLoads() const;

    // Jobs submitted but not yet picked up by a worker, and workers currently
    // running one. Both are instantaneous snapshots.
    std::size_t getPendingJobCount() const;
    std::size_t getBusyWorkerCount() const;

private:
    AssetId nextId();

    void recordLoadTiming(AssetLoadTiming timing);

    static constexpr std::size_t MAX_RECENT_LOADS = 8;

private:
    ConcurrentQueue<ModelLoadResult> m_completedLoads;
    ConcurrentQueue<TextureLoadResult> m_completedTextureLoads;

    // Main/render-thread access only.
    std::unordered_map<AssetId, ModelRecord> m_models;
    std::unordered_map<std::string, AssetId> m_modelPaths;

    // Same, for textures. Ids come from the shared nextId(), so a model id and
    // a texture id are never equal even though the maps are separate.
    std::unordered_map<AssetId, TextureRecord> m_textures;
    std::unordered_map<std::string, AssetId> m_texturePaths;

    // Only ever touched on the main thread, in processGpuUploads().
    std::deque<AssetLoadTiming> m_recentLoads;

    AssetId m_nextId = 1;

    // Last member: its destructor joins the workers, and they reference the
    // queues above, so it has to be destroyed first.
    JobSystem m_jobs;
};
