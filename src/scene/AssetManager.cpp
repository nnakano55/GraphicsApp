
#include <filesystem>
#include <memory>
#include <deque>
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>
#include "AssetManager.hpp"
#include "renderer/GlmTypes.hpp"
#include "renderer/Texture.hpp"
#include "scene/AssetHandle.hpp"
#include "scene/Model.hpp"
#include "utils/CpuTimer.hpp"
#include "utils/Profile.hpp"
#include <tiny_obj_loader.h>
#include <stb_image.h>

AssetManager::AssetManager(size_t workerCount)
    : m_jobs(static_cast<int>(workerCount)) {
}

AssetId AssetManager::nextId() {
    return m_nextId++;
}

ModelHandle AssetManager::loadModelAsync(
    const std::filesystem::path& requestedPath
) {
    const std::filesystem::path path =
        std::filesystem::weakly_canonical(requestedPath);

    const std::string key = path.string();

    if (const auto existing = m_modelPaths.find(key);
        existing != m_modelPaths.end()) {
        return ModelHandle{existing->second};
    }

    const AssetId id = nextId();

    m_models.emplace(
        id,
        ModelRecord {
            .state = AssetState::Queued,
            .sourcePath = path,
        }
    );

    m_modelPaths.emplace(key, id);

    // Timed on both sides of the thread hop: queueWaitMs is how long the job
    // sat in the queue because every worker was busy, cpuMs the parse itself.
    // Only the numbers cross threads, inside the message; the worker must not
    // touch m_recentLoads.
    const auto submittedAt = CpuTimer::Clock::now();
    m_jobs.submit([this, id, path, submittedAt] {
        const float queueWaitMs = CpuTimer::msSince(submittedAt);
        try {
            const auto loadObjStartedAt = CpuTimer::Clock::now();
            CpuModelData data = loadObjCpu(path);
            const float cpuMs = CpuTimer::msSince(loadObjStartedAt);

            m_completedLoads.push(
                ModelLoadSuccess{
                    .id = id,
                    .model = std::move(data),
                    .queueWaitMs = queueWaitMs,
                    .cpuMs = cpuMs
                }
            );
        } catch (const std::exception& exception) {
            m_completedLoads.push(
                ModelLoadFailure{
                    .id = id,
                    .error = exception.what()
                }
            );
        }
    });

    m_models.at(id).state = AssetState::Loading;
    return ModelHandle{id};
}

void AssetManager::processGpuUploads(
    VulkanContext& context,
    std::size_t maximumUploadsPerFrame
) {
    for (std::size_t i = 0; i < maximumUploadsPerFrame; i++) {
        auto result = m_completedLoads.tryPop();

        if (!result) {
            break;
        }

        std::visit([&](auto&& message) {
            using Message = std::decay_t<decltype(message)>;

            auto recordIt = m_models.find(message.id);
            if (recordIt == m_models.end()) {
                return;
            }

            ModelRecord& record = recordIt->second;

            if constexpr (std::is_same_v<Message, ModelLoadSuccess>) {
                record.state = AssetState::CpuReady;

                try {
                    record.state = AssetState::Uploading;

                    // The constructor is the whole GPU upload, and it blocks
                    // the main thread: every Mesh buffer goes through
                    // copyBuffer(), which ends in vkQueueWaitIdle.
                    CpuTimer uploadTimer;
                    {
                        PROFILE_ZONE("Model upload");
                        record.model = std::make_shared<Model>(context, std::move(message.model));
                    }
                    const float uploadMs = uploadTimer.elapsedMs();

                    record.state = AssetState::Ready;

                    recordLoadTiming({
                        .name = record.sourcePath.filename().string(),
                        .isTexture = false,
                        .queueWaitMs = message.queueWaitMs,
                        .cpuMs = message.cpuMs,
                        .uploadMs = uploadMs
                    });
                } catch (const std::exception& exception) {
                    record.model.reset();
                    record.error = exception.what();
                    record.state = AssetState::Failed;
                }
            } else {
                record.error = std::move(message.error);
                record.state = AssetState::Failed;
            }
        }, std::move(*result));
    }

    for (std::size_t i = 0; i < maximumUploadsPerFrame; i++) {
        auto result = m_completedTextureLoads.tryPop();

        if (!result) {
            break;
        }

        std::visit([&](auto&& message) {
            using Message = std::decay_t<decltype(message)>;

            auto recordIt = m_textures.find(message.id);
            if (recordIt == m_textures.end()) {
                return;
            }

            TextureRecord& record = recordIt->second;

            if constexpr (std::is_same_v<Message, TextureLoadSuccess>) {
                record.state = AssetState::CpuReady;

                try {
                    record.state = AssetState::Uploading;

                    // Transition, copy and mip generation, each its own
                    // one-shot submit + vkQueueWaitIdle.
                    CpuTimer uploadTimer;
                    {
                        PROFILE_ZONE("Texture upload");
                        record.texture = std::make_shared<Texture>(context, std::move(message.texture), message.colorSpace);
                    }
                    const float uploadMs = uploadTimer.elapsedMs();

                    record.state = AssetState::Ready;

                    recordLoadTiming({
                        .name = record.sourcePath.filename().string(),
                        .isTexture = true,
                        .queueWaitMs = message.queueWaitMs,
                        .cpuMs = message.cpuMs,
                        .uploadMs = uploadMs
                    });
                } catch (const std::exception& exception) {
                    record.texture.reset();
                    record.error = exception.what();
                    record.state = AssetState::Failed;
                }
            } else {
                record.error = std::move(message.error);
                record.state = AssetState::Failed;
            }
        }, std::move(*result));
    }
}


void AssetManager::recordLoadTiming(AssetLoadTiming timing) {
    m_recentLoads.push_front(std::move(timing));

    if (m_recentLoads.size() > MAX_RECENT_LOADS) {
        m_recentLoads.pop_back();
    }
}

const std::deque<AssetLoadTiming>& AssetManager::getRecentLoads() const {
    return m_recentLoads;
}

std::size_t AssetManager::getPendingJobCount() const {
    return m_jobs.pendingCount();
}

std::size_t AssetManager::getBusyWorkerCount() const {
    return m_jobs.busyWorkerCount();
}

AssetState AssetManager::getState(ModelHandle handle) const {
    const auto it = m_models.find(handle.id);

    if (it == m_models.end()) {
        throw std::out_of_range("Unknown model handle");
    }

    return it->second.state;
}

std::shared_ptr<const Model> AssetManager::tryGetModel(ModelHandle handle) const {
    const auto it = m_models.find(handle.id);

    if (it == m_models.end() || it->second.state != AssetState::Ready) {
        return nullptr;
    }

    return it->second.model;
}

std::string AssetManager::getError(ModelHandle handle) const {
    const auto it = m_models.find(handle.id);

    if (it == m_models.end()) {
        throw std::out_of_range("Unknown model handle");
    }

    return it->second.error;
}

CpuModelData AssetManager::loadObjCpu(const std::filesystem::path& path) {
    // The nested zone shows how the parse splits between tinyobj and the
    // dedup loop below.
    PROFILE_ZONE("loadObjCpu");

    tinyobj::attrib_t attrib;
    std::vector<tinyobj::shape_t> shapes;
    std::vector<tinyobj::material_t> materials;
    std::string warning;
    std::string error;

    bool loaded = false;
    {
        PROFILE_ZONE("tinyobj::LoadObj");
        loaded = tinyobj::LoadObj(&attrib, &shapes, &materials, &warning, &error, path.string().c_str());
    }

    if (!loaded) {
        throw std::runtime_error("Failed to load model " + path.string() + ": " + warning + error);
    }
    CpuModelData result;
    result.meshes.reserve(shapes.size());

    for (const auto& shape : shapes) {
        CpuMeshData mesh;
        std::unordered_map<Vertex, uint32_t> uniqueVertices;

        bool anyNormal = false;
        for (const auto& index : shape.mesh.indices) {
            if (index.vertex_index < 0) {
                throw std::runtime_error("OBJ has an invalid position index");
            }

            Vertex vertex{};

            const size_t positionOffset = 3 * static_cast<size_t>(index.vertex_index);

            vertex.pos = {
                attrib.vertices[positionOffset],
                attrib.vertices[positionOffset + 1],
                attrib.vertices[positionOffset + 2],
            };

            vertex.color = { 1.0f, 1.0f, 1.0f };

            // Free here: the loop already has the position in hand, and this
            // runs on a worker thread, so the main thread pays nothing.
            mesh.bounds.expand(vertex.pos);

            if (index.texcoord_index >= 0) {
                const size_t uvOffset = 2 * static_cast<size_t>(index.texcoord_index);

                vertex.texCoord = {
                    attrib.texcoords[uvOffset],
                    1.0f - attrib.texcoords[uvOffset + 1]
                };
            }

            if (index.normal_index >= 0) {
                anyNormal = true;
                const size_t normalOffset = 3 * static_cast<size_t>(index.normal_index);

                vertex.normal = {
                    attrib.normals[normalOffset],
                    attrib.normals[normalOffset + 1],
                    attrib.normals[normalOffset + 2],
                };
            }

            const auto [it, inserted] = uniqueVertices.try_emplace(
                vertex,
                static_cast<uint32_t>(mesh.vertices.size())
            );

            if (inserted) {
                mesh.vertices.push_back(vertex);
            }
            mesh.indices.push_back(it->second);
        }

        // If no index in this shape had a normal_index, every
        // normal is still zero. Generate smooth normals here (share
        // Model::generateSmoothNormals() as a free function). Doc: N0.
        //
        // Then generateTangents(mesh.vertices, mesh.indices) -
        // after dedup and after normals exist. Accumulate per-triangle T/B,
        // Gram-Schmidt against N, w = handedness sign. Negate the v-deltas:
        // the loader stores 1 - v, which mirrors B. Doc: A3, N1.

        if (!anyNormal) {
            Model::generateSmoothNormals(mesh.vertices, mesh.indices);
        }

        Model::generateTangents(mesh.vertices, mesh.indices);

        if (!mesh.vertices.empty() && !mesh.indices.empty()) {
            // Fold before the move - `mesh` is hollowed out afterwards.
            result.bounds.expand(mesh.bounds);
            result.meshes.push_back(std::move(mesh));
        }
    }

    if (result.meshes.empty()) {
        throw std::runtime_error("Model contains no drawable geometry: " + path.string());
    }

    return result;
}

// Take a colour space, carry it in TextureLoadSuccess to the
// Texture constructor, and make the dedup key path + colour space - the same
// file as albedo and as a normal map are two different GPU images. Doc: N3.
TextureHandle AssetManager::loadTextureAsync(
    const std::filesystem::path& requestedPath,
    ColorSpace colorSpace
) {
    const std::filesystem::path path =
        std::filesystem::weakly_canonical(requestedPath);

    const std::string key = path.string() + (colorSpace == ColorSpace::Linear ? "|linear" : "|srgb");

    if (const auto existing = m_texturePaths.find(key);
        existing != m_texturePaths.end()) {
        return TextureHandle{existing->second};
    }

    const AssetId id = nextId();

    m_textures.emplace(
        id,
        TextureRecord {
            .state = AssetState::Queued,
            .sourcePath = path,
        }
    );

    m_texturePaths.emplace(key, id);

    const auto submittedAt = CpuTimer::Clock::now();
    m_jobs.submit([this, id, path, submittedAt, colorSpace] {
        const float queueWaitMs = CpuTimer::msSince(submittedAt);
        try {
            const auto decodeTextureStartedAt = CpuTimer::Clock::now();
            CpuTextureData data = decodeTextureCpu(path);
            const float cpuMs = CpuTimer::msSince(decodeTextureStartedAt);

            m_completedTextureLoads.push(
                TextureLoadSuccess{
                    .id = id,
                    .texture = std::move(data),
                    .colorSpace = colorSpace,
                    .queueWaitMs = queueWaitMs,
                    .cpuMs = cpuMs
                }
            );
        } catch (const std::exception& exception) {
            m_completedTextureLoads.push(
                TextureLoadFailure{
                    .id = id,
                    .error = exception.what()
                }
            );
        }
    });

    m_textures.at(id).state = AssetState::Loading;
    return TextureHandle{id};
}

CpuTextureData AssetManager::decodeTextureCpu(
    const std::filesystem::path& path
) {
    PROFILE_ZONE("decodeTextureCpu");

    int width, height, channels;
    stbi_uc* pixels = stbi_load(path.string().c_str(), &width, &height, &channels, STBI_rgb_alpha);

    if (!pixels) {
        stbi_image_free(pixels);
        throw std::runtime_error(std::string("Failed to load texture: ") + stbi_failure_reason());
    }

    CpuTextureData result {
        .width = width,
        .height = height,
        .pixels = {},
    };

    result.pixels.assign(pixels, pixels + width * height * 4);

    stbi_image_free(pixels);

    return result;
}

std::shared_ptr<const Texture> AssetManager::tryGetTexture(
    TextureHandle handle
) const {
    const auto it = m_textures.find(handle.id);

    if (it == m_textures.end() || it->second.state != AssetState::Ready) {
        return nullptr;
    }

    return it->second.texture;
}

AssetState AssetManager::getState(TextureHandle handle) const {
    const auto it = m_textures.find(handle.id);

    if (it == m_textures.end()) {
        throw std::out_of_range("Unknown texture handle");
    }

    return it->second.state;
    return AssetState::Failed;
}

std::string AssetManager::getError(TextureHandle handle) const {
    const auto it = m_textures.find(handle.id);

    if (it == m_textures.end()) {
        throw std::out_of_range("Unknown model handle");
    }

    return it->second.error;
    return {};
}

