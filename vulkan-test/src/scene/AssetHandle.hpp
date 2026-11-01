#pragma once

#include "scene/Model.hpp"
#include "renderer/Texture.hpp"
#include <cstdint>
#include <memory>
#include <string>
#include <variant>
#include <filesystem>

using AssetId = uint64_t;

enum class AssetState {
    Queued,
    Loading,
    CpuReady,
    Uploading,
    Ready,
    Failed
};

struct ModelRecord {
    AssetState state = AssetState::Queued;
    std::filesystem::path sourcePath;
    std::shared_ptr<Model> model = {};
    std::string error = {};
};

struct ModelLoadSuccess {
    AssetId id;
    CpuModelData model;

    // Measured on the worker, carried to the main thread with the data.
    float queueWaitMs = 0.0f;
    float cpuMs = 0.0f;
};

struct ModelLoadFailure {
    AssetId id;
    std::string error;
};

using ModelLoadResult = std::variant<ModelLoadSuccess, ModelLoadFailure>;

// Texture assets travel the same Queued -> Loading -> CpuReady -> Uploading ->
// Ready pipeline as models, on their own queue and in their own map.
struct TextureRecord {
    AssetState state = AssetState::Queued;
    std::filesystem::path sourcePath;
    std::shared_ptr<Texture> texture = {};
    std::string error = {};
};

struct TextureLoadSuccess {
    AssetId id;
    CpuTextureData texture;
    // TODO(N3b): the colour space requested in loadTextureAsync().

    ColorSpace colorSpace;
    float queueWaitMs = 0.0f;
    float cpuMs = 0.0f;
};

struct TextureLoadFailure {
    AssetId id;
    std::string error;
};

using TextureLoadResult =
    std::variant<TextureLoadSuccess, TextureLoadFailure>;

// One finished load, for the profiler overlay. The three phases happen on two
// threads and are never simultaneous, so they add up to the load's latency
// minus however long the result sat in the completion queue waiting for its
// turn under the per-frame upload budget.
struct AssetLoadTiming {
    std::string name;          // file name only, not the full path
    bool isTexture = false;
    float queueWaitMs = 0.0f;  // submit() -> a worker picks the job up
    float cpuMs = 0.0f;        // OBJ parse or image decode, on the worker
    float uploadMs = 0.0f;     // GPU upload on the main thread; this is the
                               // part that stalls a frame
};

template<typename T>
struct AssetHandle {
    AssetId id = 0;

    explicit operator bool() const noexcept {
        return id != 0;
    }

};

using ModelHandle = AssetHandle<Model>;
using TextureHandle = AssetHandle<Texture>;

