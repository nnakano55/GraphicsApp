#include "GlmTypes.hpp"
#include <glm/ext/matrix_float4x4.hpp>

glm::mat4 Transform::matrix() const {
    glm::mat4 result{1.0f};

    result = glm::translate(result, position);
    result = glm::rotate(result, glm::radians(rotation.z), {0, 0, 1});
    result = glm::rotate(result, glm::radians(rotation.y), {0, 1, 0});
    result = glm::rotate(result, glm::radians(rotation.x), {1, 0, 0});
    result = glm::scale(result, scale);

    return result;
}

MaterialUniform Material::toUniform() const {
    MaterialUniform uniform{};

    uniform.baseColor = glm::vec4(baseColor, 1.0f);
    uniform.specularColor =
        glm::vec4(specularColor, 1.0f);

    uniform.parameters = glm::vec4(
        specularStrength,
        shininess,
        0.0f,
        0.0f
    );

    return uniform;
}
