#version 450

layout(std140, set = 1, binding = 0) uniform MaterialUniform {
    vec4 baseColor;
    vec4 specularColor;
    vec4 parameters;
} material;

layout(set = 1, binding = 1) uniform sampler2D texSampler;
// TODO(N4a/N5): layout(set = 1, binding = 2) uniform sampler2D normalMap;
// TODO(S7): layout(set = 0, binding = 1) uniform sampler2DShadow shadowMap;

layout(location = 0) in vec3 fragWorldPosition;
layout(location = 1) in vec3 fragWorldNormal;
layout(location = 2) in vec3 fragColor;
layout(location = 3) in vec2 fragTexCoord;
layout(location = 4) in vec3 fragAmbientColor;
layout(location = 5) in float fragAmbientIntensity;
layout(location = 6) in vec3 fragLightPosition;
layout(location = 7) in vec3 fragLightColor;
layout(location = 8) in vec3 fragCameraPosition;
layout(location = 9) flat in int fragSpecularModel;
layout(location = 10) flat in int fragDebugView;
layout(location = 11) in vec4 fragWorldTangent;

layout(location = 0) out vec4 outColor;

float calculateSpecular(
    vec3 N,
    vec3 L,
    vec3 V,
    int specularModel,
    float shininess
) {
    if (dot(N, L) <= 0.0) {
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
    vec3 N = normalize(fragWorldNormal);

    // TODO(S1): directional: L = normalize(ubo.lightDirection).
    // direction from the surface toward the light
    vec3 L = normalize(fragLightPosition - fragWorldPosition);

    // points from fragment to camera, use for specular lighting
    vec3 V = normalize(fragCameraPosition - fragWorldPosition);

    float diffuseAmount = max(dot(N, L), 0.0);

    float specularStrength = material.parameters.x;
    float shininess = material.parameters.y;

    float specularAmount = calculateSpecular(
        N,
        L,
        V,
        fragSpecularModel,
        shininess
    );

    vec3 ambient = fragAmbientIntensity * albedo * fragAmbientColor;
    vec3 diffuse = diffuseAmount * albedo * fragLightColor;
    vec3 specular = fragLightColor * material.specularColor.xyz * specularStrength * specularAmount;

    vec3 T = normalize(fragWorldTangent.xyz);

    // TODO(S8): light-space position from fragWorldPosition (+ normal offset
    // along Ngeom), uv = ndc.xy * 0.5 + 0.5, depth = ndc.z - NOT * 0.5 + 0.5
    // in Vulkan. Shadow scales direct light only:
    //   ambient + shadow * (diffuse + specular). Doc: B4-B7, S8.
    // TODO(N2): debug view branch before the final write.
    switch(fragDebugView) {
        case 0: outColor = vec4(ambient + diffuse + specular, 1.0); break;
        case 1:  outColor = vec4(N * 0.5 + 0.5, 1.0); break;
        case 2:  outColor = vec4(T * 0.5 + 0.5, 1.0); break;
        case 3:  outColor = fragWorldTangent.w > 0.0 ? vec4(0,1,0,1) : vec4(1,0,0,1); break;
        default: outColor = vec4(ambient + diffuse + specular, 1.0); break;
    }
}

