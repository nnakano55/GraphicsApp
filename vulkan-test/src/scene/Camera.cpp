
#include "Camera.hpp"
#include <glm/ext/matrix_clip_space.hpp>
#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/matrix_transform.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>

void Camera::setPosition(const glm::vec3& position) {
    m_position = position;
}

const glm::vec3& Camera::getPosition() const noexcept {
    return m_position;
}

void Camera::setRotation(float yaw, float pitch) {
    m_yaw = yaw;
    m_pitch = glm::clamp(pitch, -89.0f, 89.0f);
}

void Camera::rotate(float yawDelta, float pitchDelta) {
    m_yaw += yawDelta;
    m_pitch = glm::clamp(m_pitch + pitchDelta, -89.0f, 89.0f);
}

void Camera::setFov(float degrees) {
    m_fov = glm::clamp(degrees, 20.0f, 100.0f);
}

float Camera::getFov() const noexcept {
    return m_fov;
}

void Camera::moveForward(float amount) {
    m_position += getForward() * amount;
}

void Camera::moveRight(float amount) {
    m_position += getRight() * amount;
}

void Camera::moveWorldUp(float distance) {
    m_position += UP * distance;
}

glm::mat4 Camera::getViewMatrix() const {
    return glm::lookAt(
        m_position,
        m_position + getForward(),
        UP
    );
}

glm::mat4 Camera::getProjectionMatrix(float aspectRatio) const {
    auto ret = glm::perspective(
        glm::radians(m_fov),
        aspectRatio,
        m_nearPlane,
        m_farPlane
    );
    ret[1][1] *= -1;
    return ret;
}

