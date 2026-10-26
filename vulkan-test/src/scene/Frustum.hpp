#pragma once

#include "Aabb.hpp"

#include <array>
#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/vector_float3.hpp>

// A plane in Hessian normal form: dot(normal, p) + distance == 0.
// `normal` points toward the inside of the frustum, so a point is on the
// visible side when dot(normal, p) + distance >= 0.
struct Plane {
    glm::vec3 normal{0.0f};
    float distance = 0.0f;
};

class Frustum {
public:
    Frustum();
    Frustum(Plane left, Plane right, Plane bottom, Plane top, Plane near, Plane far);
    // Gribb-Hartmann extraction from a combined projection * view matrix.
    // Pass exactly the matrix the vertex shader uses, or objects pop at the
    // screen edge.
    static Frustum fromViewProjection(const glm::mat4& viewProjection);

    // False only when `worldBounds` lies entirely outside at least one plane.
    // A box straddling a plane counts as visible: this test is conservative by
    // design and may keep objects that are just off screen.
    bool intersects(const Aabb& worldBounds) const;

private:
    // left, right, bottom, top, near, far
    std::array<Plane, 6> m_planes{};
};
