#version 450

// Depth-only shadow pass. No fragment shader: the rasteriser writes depth
// without one when there are no colour attachments.
// See docs/normal-mapping-and-shadows.md, C5.

layout(push_constant) uniform ObjectPushConstants {
    mat4 model;
    mat4 normal;
} object;

// TODO(S3b): declare the frame UBO at set 0, binding 0 - field for field the
// same block as shader.vert (consider a shared #include, see C5), with
// lightViewProjection added in S7.

layout(location = 0) in vec3 inPosition;

void main() {
    // TODO(S3b): gl_Position = ubo.lightViewProjection * object.model * vec4(inPosition, 1.0);
    gl_Position = object.model * vec4(inPosition, 1.0);
}
