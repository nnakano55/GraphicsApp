#version 450

layout(location = 0) in vec2 inPosition;
layout(location = 1) in vec3 inColor;
// layout(location = 0) in dvec3 inPosition; // dvec3 takes 2 locations rather than just 1
// layout(location = 2) in vec3 inColor; // therefore the location of inColor must be two

layout(location = 0) out vec3 fragColor;

void main() {
    gl_Position = vec4(inPosition, 0.0, 1.0);
    fragColor = inColor;
}
