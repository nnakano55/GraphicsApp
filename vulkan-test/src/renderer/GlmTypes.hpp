#pragma once
#include <memory>
#include <array>
#include <glm/ext/matrix_float3x3.hpp>
#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_float4.hpp>
#include <glm/fwd.hpp>
#include <vulkan/vulkan.h>
#include <vulkan/vulkan_core.h>

// GLM_FORCE_RADIANS and GLM_FORCE_DEPTH_ZERO_TO_ONE are set for the whole
// target in CMakeLists.txt. Defining them here as well only half-worked: TUs
// that reach glm through another header first (src/scene/Camera.cpp) never saw
// them, and glm::perspective there silently compiled the OpenGL [-1,1] depth
// variant.
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#define GLM_ENABLE_EXPERIMENTAL
#include <glm/gtx/hash.hpp>

// TODO(N2): int debugView (doc: N2 table).
// TODO(S1): alignas(16) glm::vec3 lightDirection - direction TOWARD the light.
// TODO(S7): glm::mat4 lightViewProjection, glm::vec4 shadowParams.
// Every GLSL copy of this block (shader.vert, shader.frag, shadow.vert) must
// change with it, field for field - consider one shared #include. Doc: C5.
struct FrameUniforms {
    glm::mat4 view;
    glm::mat4 projection;

    alignas(16) glm::vec3 cameraPosition;
    alignas(16) glm::vec3 lightPosition;
    alignas(16) glm::vec3 lightColor;
    alignas(16) glm::vec3 ambientColor;
    float ambientIntensity;
    int specularModel;
    int debugView;
};

struct Transform {
    glm::vec3 position{0.0f};
    glm::vec3 rotation{0.0f};
    glm::vec3 scale{1.0f};

    glm::mat4 matrix() const;
};

struct ObjectPushConstants {
    glm::mat4 model{1.0f};
    glm::mat4 normal{1.0f};
};

struct alignas(16) MaterialUniform {
    alignas(16) glm::vec4 baseColor{1.0f};
    alignas(16) glm::vec4 specularColor{1.0f};

    // x = specularStrength
    // y = shininess
    // z/w reserved
    // TODO(N6): z = normalStrength, w = flags (1 = normal map on,
    // 2 = flip green), or a fourth vec4 if that reads better.
    alignas(16) glm::vec4 parameters{0.5f, 32.0f, 0.0f, 0.0f};
};

struct Material {
    glm::vec3 baseColor{1.0f};
    glm::vec3 specularColor{1.0f};

    float specularStrength = 0.5f;
    float shininess = 32.0f;

    float normalStrength = 1.0f;
    bool normalMapEnabled = true;
    bool flipGreen = false;

    // Later:
    // std::shared_ptr<Texture> baseColorTexture;
    MaterialUniform toUniform() const;
};

// TODO(N1a): glm::vec4 tangent{0.0f} - xyz = tangent, w = handedness (+-1).
// Attribute location 4, VK_FORMAT_R32G32B32A32_SFLOAT; the array below grows
// to 5 (and Pipeline.hpp with it). Add it to operator== and the hash too.
// Doc: A3, N1.
struct Vertex {
    glm::vec3 pos;
    glm::vec3 color;
    glm::vec3 normal;
    glm::vec2 texCoord;
    glm::vec4 tangent{0.0f};

    static VkVertexInputBindingDescription getBindingDescription() {
        VkVertexInputBindingDescription bindingDescription{};
        bindingDescription.binding = 0;
        bindingDescription.stride = sizeof(Vertex);
        bindingDescription.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;

        return bindingDescription;
    }

    static std::array<VkVertexInputAttributeDescription, 5> getAttributeDescriptions() {

        std::array<VkVertexInputAttributeDescription, 5> attributeDescriptions{};

        attributeDescriptions[0].binding = 0;
        attributeDescriptions[0].location = 0;
        attributeDescriptions[0].format = VK_FORMAT_R32G32B32_SFLOAT;
        attributeDescriptions[0].offset = offsetof(Vertex, pos);

        attributeDescriptions[1].binding = 0;
        attributeDescriptions[1].location = 1;
        attributeDescriptions[1].format = VK_FORMAT_R32G32B32_SFLOAT;
        attributeDescriptions[1].offset = offsetof(Vertex, color);
        
        attributeDescriptions[2].binding = 0;
        attributeDescriptions[2].location = 2;
        attributeDescriptions[2].format = VK_FORMAT_R32G32B32_SFLOAT;
        attributeDescriptions[2].offset = offsetof(Vertex, normal);

        attributeDescriptions[3].binding = 0;
        attributeDescriptions[3].location = 3;
        attributeDescriptions[3].format = VK_FORMAT_R32G32_SFLOAT;
        attributeDescriptions[3].offset = offsetof(Vertex, texCoord);

        attributeDescriptions[4].binding = 0;
        attributeDescriptions[4].location = 4;
        attributeDescriptions[4].format = VK_FORMAT_R32G32B32A32_SFLOAT;
        attributeDescriptions[4].offset = offsetof(Vertex, texCoord);

        return attributeDescriptions;
    }

    bool operator==(const Vertex& other) const {
        return pos == other.pos &&
        color == other.color &&
        normal == other.normal &&
        texCoord == other.texCoord &&
        tangent == other.tangent;
    }
};

namespace std {
template<>
struct hash<Vertex> {
    size_t operator()(const Vertex& vertex) const noexcept {
        const size_t posHash =
            hash<glm::vec3>{}(vertex.pos);
        const size_t colorHash =
            hash<glm::vec3>{}(vertex.color);
        const size_t normalHash =
            hash<glm::vec3>{}(vertex.normal);
        const size_t texCoordHash =
            hash<glm::vec2>{}(vertex.texCoord);
        const size_t tagentHash =
            hash<glm::vec4>{}(vertex.tangent);

        return posHash ^
        (colorHash << 1) ^
        (normalHash << 2) ^
        (texCoordHash << 3) ^
        (tagentHash << 4);
    }
};
}

