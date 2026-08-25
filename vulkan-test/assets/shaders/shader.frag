#version 450
layout(binding = 1) uniform sampler2D texSampler;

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
    vec3 albedo = texture(texSampler, fragTexCoord).rgb * fragColor;

    vec3 N = normalize(fragWorldNormal);

    // direction from the surface toward the light
    vec3 L = normalize(fragLightPosition - fragWorldPosition);

    // points from fragment to camera, use for specular lighting
    vec3 V = normalize(fragCameraPosition - fragWorldPosition);

    float diffuseAmount = max(dot(N, L), 0.0);

    // todo: make these param
    float shininess = 20.0;
    float specularStrength = 0.1;
    vec3 specularColor = vec3(1.0);

    float specularAmount = calculateSpecular(
        N,
        L,
        V,
        fragSpecularModel,
        shininess
    );

    vec3 ambient = fragAmbientIntensity * albedo * fragAmbientColor;
    vec3 diffuse = diffuseAmount * albedo * fragLightColor;
    vec3 specular = fragLightColor * specularColor * specularStrength * specularAmount;

    outColor = vec4(ambient + diffuse + specular, 1.0);
}

