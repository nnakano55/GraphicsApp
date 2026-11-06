#version 450

layout(std140, set = 1, binding = 0) uniform MaterialUniform {
    vec4 baseColor;
    vec4 specularColor;
    vec4 parameters;
} material;

layout(set = 0, binding = 0) uniform UniformBufferObject {
    mat4 view;
    mat4 projection;
    vec3 cameraPosition;
    vec3 lightPosition;
    vec3 lightColor;
    vec3 ambientColor;
    float ambientIntensity;
    int specularModel;
    int debugView;
} ubo;

layout(set = 1, binding = 1) uniform sampler2D texSampler;
layout(set = 1, binding = 2) uniform sampler2D normalMap;
// TODO(N4a/N5): layout(set = 1, binding = 2) uniform sampler2D normalMap;
// TODO(S7): layout(set = 0, binding = 1) uniform sampler2DShadow shadowMap;

layout(location = 0) in vec3 fragWorldPosition;
layout(location = 1) in vec3 fragWorldNormal;
layout(location = 2) in vec3 fragColor;
layout(location = 3) in vec2 fragTexCoord;
layout(location = 4) in vec3 fragWorldTangent;
layout(location = 5) in vec3 fragWorldBitangent;

layout(location = 0) out vec4 outColor;

float calculateSpecular(
    vec3 N,
    vec3 Ngeom,
    vec3 L,
    vec3 V,
    int specularModel,
    float shininess
) {
    if (dot(Ngeom, L) <= 0.0) {
        return 0.0;
    }

    // phong
    if (specularModel == 0) {
        vec3 R = reflect(-L, N);
        return pow(max(dot(V, R), 0.0), shininess);
    }

    //blinn phong
    vec3 H = normalize(L + V);
    return pow(max(dot(N, H), 0.0), shininess);
}

void main() {
    vec3 albedo = texture(texSampler, fragTexCoord).rgb *
        material.baseColor.rgb *
        fragColor;

    // TODO(N5): keep this as Ngeom; N = normalize(TBN * (texel * 2 - 1)),
    // xy scaled by normalStrength, green optionally flipped. Doc: A4, N5.
    vec3 Ngeom = normalize(fragWorldNormal);
    vec3 T = normalize(fragWorldTangent.xyz);
    vec3 B = normalize(fragWorldBitangent);
    vec3 nTs = texture(normalMap, fragTexCoord).xyz * 2.0 - 1.0;

    float normalStrength = material.parameters.z;
    uint flags = uint(material.parameters.w + 0.5); // +0.5 guards rounding
    bool normalMapOn = (flags & 1u) != 0u;
    bool flipGreen = (flags & 2u) != 0u;

    if (flipGreen)
        nTs.y = -nTs.y;

    nTs.xy *= normalStrength; // 0 = flat, 1 = as authored
    vec3 N = normalMapOn ? normalize(mat3(T, B, Ngeom) * nTs) : Ngeom;

    // TODO(S1): directional: L = normalize(ubo.lightDirection).
    // direction from the surface toward the light
    vec3 L = normalize(ubo.lightPosition - fragWorldPosition);

    // points from fragment to camera, use for specular lighting
    vec3 V = normalize(ubo.cameraPosition - fragWorldPosition);

    float diffuseAmount = max(dot(N, L), 0.0);

    float specularStrength = material.parameters.x;
    float shininess = material.parameters.y;

    float specularAmount = calculateSpecular(
        N,
        Ngeom,
        L,
        V,
        ubo.specularModel,
        shininess
    );

    vec3 ambient = ubo.ambientIntensity * albedo * ubo.ambientColor;
    vec3 diffuse = diffuseAmount * albedo * ubo.lightColor;
    vec3 specular = ubo.lightColor * material.specularColor.xyz * specularStrength * specularAmount;

    // TODO(S8): light-space position from fragWorldPosition (+ normal offset
    // along Ngeom), uv = ndc.xy * 0.5 + 0.5, depth = ndc.z - NOT * 0.5 + 0.5
    // in Vulkan. Shadow scales direct light only:
    //   ambient + shadow * (diffuse + specular). Doc: B4-B7, S8.
    // TODO(N2): debug view branch before the final write.
    switch(ubo.debugView) {
        case 1: outColor = vec4(Ngeom * 0.5 + 0.5, 1.0); break;
        case 2: outColor = vec4(T * 0.5 + 0.5, 1.0); break;
        case 3: outColor = dot(cross(Ngeom, T), B) > 0.0 ? vec4(0,1,0,1) : vec4(1,0,0,1); break;
        case 4: outColor = vec4(N * 0.5 + 0.5, 1.0); break;
        default: outColor = vec4(ambient + diffuse + specular, 1.0); break;
    }
}

