#version 450

layout(push_constant) uniform ObjectPushConstants {
    mat4 model;
    mat4 normal;
} object;

layout(set = 0, binding = 0) uniform UniformBufferObject {
    mat4 view;
    mat4 projection;
    vec3 cameraPosition;
    vec3 lightDirection;   // unit vector from the surface TOWARD the light (S1)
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
layout(location = 4) out vec3 fragWorldTangent;
layout(location = 5) out vec3 fragWorldBitangent;

void main() {
    vec4 worldPosition = object.model * vec4(inPosition, 1.0);
    fragWorldPosition = worldPosition.xyz;

    // T lies along the surface, so it uses the model matrix.
    // N is a normal, so it uses the inverse-transpose.
    vec3 N = normalize(mat3(object.normal) * inNormal);
    vec3 T = normalize(mat3(object.model)  * inTangent.xyz);
    // The two matrices disagree under non-uniform scale; push T back
    // into the plane perpendicular to N.
    T = normalize(T - N * dot(N, T));
    // w = +1 or -1 picks which way B points (mirrored UVs).
    vec3 B = cross(N, T) * inTangent.w;

    fragWorldNormal = N;
    fragWorldTangent = T;
    fragWorldBitangent = B;

    fragColor = inColor;
    fragTexCoord = inTexCoord;

    gl_Position = ubo.projection * ubo.view * worldPosition;
}

