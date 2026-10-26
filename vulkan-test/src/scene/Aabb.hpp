#pragma once

#include <glm/common.hpp>
#include <glm/ext/matrix_float3x3.hpp>
#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_float4.hpp>
#include <glm/glm.hpp>

#include <limits>

// Axis-aligned bounding box in whatever space its producer used. Model bounds
// are in model space; Frustum::intersects() expects world space, so run them
// through transformAabb() first.
//
// The default is deliberately inverted (min above max) so expand() works from
// an empty box and isValid() stays false until something has been added.
struct Aabb {
    glm::vec3 min{ std::numeric_limits<float>::max() };
    glm::vec3 max{ std::numeric_limits<float>::lowest() };

    bool isValid() const {
        // true only when min <= max on all three axes.
        // Callers treat an invalid box as "always visible" rather than culling
        // it, so a wrong answer here makes geometry vanish, not appear.
        if (min.x <= max.x && min.y <= max.y && min.z <= max.z) {
            return true;
        }

        return false;
    }

    void expand(const glm::vec3& point) {
        // component-wise glm::min into min and glm::max into max.
        // Called once per vertex during load, so keep it branch-free.
        min = glm::min(min, point);
        max = glm::max(max, point);
    }

    void expand(const Aabb& other) {
        // fold another box in. Must ignore an invalid `other`,
        // otherwise its sentinel min/max poison this box.
        if (!other.isValid()) {
            return;
        }
        min = glm::min(min, other.min);
        max = glm::max(max, other.max);
    }

    glm::vec3 center() const {
        // (min + max) * 0.5f
        return (min + max) * 0.5f;
    }

    glm::vec3 extent() const {
        // half-size, i.e. (max - min) * 0.5f. Never negative for a
        // valid box, which the positive-vertex test in Frustum relies on.
        return (max - min) * 0.5f;
    }
};

// World-space AABB of `local` transformed by `matrix`. Not a tight fit once
// rotation is involved - the result is the AABB of the rotated box, which is
// larger. That is the safe direction: conservative bounds never cull something
// that is actually visible.
inline Aabb transformAabb(const Aabb& local, const glm::mat4& matrix) {
    //   - return `local` untouched when !local.isValid()
    //   - newCenter = vec3(matrix * vec4(local.center(), 1.0f))
    //   - newExtent = abs(mat3(matrix)) * local.extent(), where abs() is
    //     component-wise over the 9 elements. Three dot products, no loop over
    //     the 8 corners: for an axis-aligned result the two are identical, and
    //     this one is ~8x cheaper.
    //   - rebuild as {newCenter - newExtent, newCenter + newExtent}
    //
    // glm has no component-wise matrix abs(); write the 3x3 out by hand or
    // build it column by column with glm::abs() on each glm::vec3 column.
    if (!local.isValid()) {
        return local;
    }

    glm::vec3 newCenter = glm::vec3(matrix * glm::vec4(local.center(), 1.0f));
    
    glm::mat3 absoluteMatrix = glm::mat3(
        glm::abs(matrix[0]),
        glm::abs(matrix[1]),
        glm::abs(matrix[2])
    );

    glm::vec3 newExtent = absoluteMatrix * local.extent();

    return Aabb {
        .min = newCenter - newExtent,
        .max = newCenter + newExtent
    };
}
