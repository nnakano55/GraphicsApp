#version 450

layout(push_constant) uniform ObjectPushConstants {
    mat4 model;
    mat4 normal;
} object;

layout(binding = 0) uniform UniformBufferObject {
    mat4 view;
    mat4 projection;
    vec3 cameraPosition; // use for specular lighting to be implemented later
    vec3 lightPosition; // also not used yet, replace albedo?
    vec3 lightColor;
    vec3 ambientColor;
    float ambientIntensity;
    int specularModel;
    int debugView;
} ubo;

// TODO(N4b): layout(location = 4) in vec4 inTangent; build world-space T
// (model matrix), N (normal matrix), re-orthogonalise, B = cross(N, T) * w,
// and pass all three on. Free locations by reading the UBO in the fragment
// shader instead of copying it through varyings. Doc: A5, N4.
layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec3 inColor;
layout(location = 2) in vec3 inNormal;
layout(location = 3) in vec2 inTexCoord;
layout(location = 4) in vec4 inTangent;
// layout(location = 0) in dvec3 inPosition; // dvec3 takes 2 locations rather than just 1
// layout(location = 2) in vec3 inColor; // therefore the location of inColor must be two

layout(location = 0) out vec3 fragWorldPosition;
layout(location = 1) out vec3 fragWorldNormal;
layout(location = 2) out vec3 fragColor;
layout(location = 3) out vec2 fragTexCoord;
layout(location = 4) out vec3 fragAmbientColor;
layout(location = 5) out float fragAmbientIntensity;
layout(location = 6) out vec3 fragLightPosition;
layout(location = 7) out vec3 fragLightColor;
layout(location = 8) out vec3 fragCameraPosition;
layout(location = 9) flat out int fragSpecularModel;
layout(location = 10) flat out int fragDebugView;
layout(location = 11) out vec4 fragWorldTangent;

void main() {
    vec4 worldPosition = object.model * vec4(inPosition, 1.0);
    fragWorldPosition = worldPosition.xyz;

    fragWorldNormal = normalize(mat3(object.normal) * inNormal);

    fragColor = inColor;
    fragTexCoord = inTexCoord;
    fragAmbientColor = ubo.ambientColor;
    fragAmbientIntensity = ubo.ambientIntensity;
    fragLightPosition = ubo.lightPosition;
    fragLightColor = ubo.lightColor;
    fragCameraPosition = ubo.cameraPosition;
    fragSpecularModel = ubo.specularModel;
    fragDebugView = ubo.debugView;
    fragWorldTangent = inTangent;

    gl_Position = ubo.projection * ubo.view * worldPosition;
}

