#include <array>
#include "Frustum.hpp"

#include <cstdlib>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_float4.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/matrix_access.hpp>

Frustum::Frustum() {

}

Frustum::Frustum(Plane left, Plane right, Plane bottom, Plane top, Plane near, Plane far) {
    m_planes = std::array<Plane, 6>{left, right, bottom, top, near, far};
}

Frustum Frustum::fromViewProjection(const glm::mat4& viewProjection) {
    // extract the six planes.
    //
    // GLM is column-major, so viewProjection[col][row]. "row i" means
    //   glm::vec4 rowI{ m[0][i], m[1][i], m[2][i], m[3][i] };
    // or glm::row(m, i) from <glm/gtc/matrix_access.hpp>. Pull all four rows
    // out once up front; every plane is a combination of them.
    //
    //   left   = row3 + row0
    //   right  = row3 - row0
    //   bottom = row3 + row1
    //   top    = row3 - row1
    //   near   = row2
    //   far    = row3 - row2
    //
    // For each: .xyz is the normal, .w is the distance. Normalize by
    // 1/length(normal) - not required for a pure inside/outside test, but it
    // makes the stored values readable in a debugger and lets you reuse the
    // planes for real distance queries later.
    //
    // Two things that will otherwise cost an afternoon:
    //  - near is `row2`, NOT `row3 + row2`. That holds only because the build
    //    now defines GLM_FORCE_DEPTH_ZERO_TO_ONE for every TU (CMakeLists.txt).
    //    Under OpenGL's [-1,1] depth it would be row3 + row2.
    //  - Camera::getProjectionMatrix() flips Y (`ret[1][1] *= -1`). Harmless
    //    here: the flip lives inside the matrix, so the six planes still bound
    //    the true frustum. It only swaps which one you would call "top".
    glm::vec4 leftNormal = glm::normalize(glm::row(viewProjection, 3) + glm::row(viewProjection, 0));
    Plane left = {
        .normal = glm::vec3(leftNormal),
        .distance = leftNormal.w
    };

    glm::vec4 rightNormal = glm::normalize(glm::row(viewProjection, 3) - glm::row(viewProjection, 0));
    Plane right = {
        .normal = glm::vec3(rightNormal),
        .distance = rightNormal.w
    };

    glm::vec4 bottomNormal = glm::normalize(glm::row(viewProjection, 3) + glm::row(viewProjection, 1));
    Plane bottom = {
        .normal = glm::vec3(bottomNormal),
        .distance = bottomNormal.w
    };

    glm::vec4 topNormal = glm::normalize(glm::row(viewProjection, 3) - glm::row(viewProjection, 1));
    Plane top = {
        .normal = glm::vec3(topNormal),
        .distance = topNormal.w
    };

    glm::vec4 nearNormal = glm::normalize(glm::row(viewProjection, 2));
    Plane near = {
        .normal = glm::vec3(nearNormal),
        .distance = nearNormal.w
    };

    glm::vec4 farNormal = glm::normalize(glm::row(viewProjection, 3) - glm::row(viewProjection, 2));
    Plane far = {
        .normal = glm::vec3(farNormal),
        .distance = farNormal.w
    };

    return Frustum(left, right, bottom, top, near, far);
}

bool Frustum::intersects(const Aabb& worldBounds) const {
    // positive-vertex test.
    //
    // Bail out early: an invalid box means the model never reported bounds, so
    // return true (always visible) rather than culling something by accident.
    //
    // For each plane, find the box corner furthest along the plane normal -
    // the "positive vertex". No need to build it explicitly:
    //
    //   const float signedDistance =
    //       glm::dot(plane.normal, center) + plane.distance;
    //   const float projectedRadius =
    //       glm::dot(glm::abs(plane.normal), extent);
    //
    //   if (signedDistance + projectedRadius < 0.0f) return false;
    //
    // If even the furthest corner is behind the plane, the whole box is
    // outside and no other plane can save it. Six planes, no corner loop.
    //
    // Surviving all six means visible (or straddling, which counts as visible).
    if (!worldBounds.isValid()) {
        return true;
    }

    const glm::vec3 center = worldBounds.center();
    const glm::vec3 extent = worldBounds.extent();

    for (size_t i = 0; i < m_planes.size(); i++) {
        const float signedDistance = glm::dot(m_planes[i].normal, center) 
            + m_planes[i].distance;
        const float projectedRadius = glm::dot(abs(m_planes[i].normal), extent);
        if (signedDistance + projectedRadius < 0.0f) {
            return false;
        }
    }

    // Safe default while unimplemented: cull nothing, so a half-finished
    // skeleton renders exactly as the project does today.
    return true;
}
