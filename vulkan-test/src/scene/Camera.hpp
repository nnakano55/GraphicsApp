
#pragma once

#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/glm.hpp>

class Camera {
public:
    void setPosition(const glm::vec3& position);
    const glm::vec3& getPosition() const noexcept;

    void setRotation(float yaw, float pitch);
    void rotate(float yawDelta, float pitchDelta);

    void setFov(float degrees);
    float getFov() const noexcept;

    void moveForward(float amount);
    void moveRight(float amount);
    void moveWorldUp(float distance);

    glm::mat4 getViewMatrix() const;
    glm::mat4 getProjectionMatrix(float aspectRatio) const;

private:
    // Z-up world (matches the OBJ assets): yaw sweeps the XY plane, pitch
    // tilts toward +Z. Must stay consistent with UP or lookAt() degenerates.
    glm::vec3 getForward() const {
        const float yaw = glm::radians(m_yaw);
        const float pitch = glm::radians(m_pitch);

        return glm::normalize(glm::vec3{
            std::cos(yaw) * std::cos(pitch),
            std::sin(yaw) * std::cos(pitch),
            std::sin(pitch)
        });
    }

    glm::vec3 getRight() const {
        return glm::normalize(glm::cross(getForward(), UP));
    }

private:
    static constexpr glm::vec3 UP{0.0f, 0.0f, 1.0f};
    // Positioned back from the origin and aimed at it, so a model centred on
    // the origin is in frame without any explicit camera setup.
    glm::vec3 m_position{2.0f, 2.0f, 2.0f};
    float m_yaw = -135.0f;
    float m_pitch = -35.264f;

    float m_fov = 45.0f;
    float m_nearPlane = 0.1f;
    float m_farPlane = 100.0f;

};

