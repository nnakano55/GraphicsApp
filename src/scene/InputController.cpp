
#include "InputController.hpp"

void InputController::update(
    Window& window,
    Camera& camera,
    float deltaTime,
    bool mouseAvailable,
    bool keyboardAvailable
) {
    GLFWwindow* handle = window.getHandle();

    // Only *start* a grab while the UI is not using the mouse. Once the cursor
    // is disabled the UI stops hovering anything and reports the mouse as
    // available again, so an in-progress grab is never interrupted.
    const bool cameraActive =
        glfwGetMouseButton(handle, GLFW_MOUSE_BUTTON_RIGHT) == GLFW_PRESS &&
        (m_cameraActive || mouseAvailable);

    if (cameraActive != m_cameraActive) {
        m_cameraActive = cameraActive;

        // Only on a transition. ImGui's GLFW backend also drives GLFW_CURSOR to
        // implement cursor shapes; writing it unconditionally every frame races
        // with that.
        glfwSetInputMode(
            handle,
            GLFW_CURSOR,
            m_cameraActive
                ? GLFW_CURSOR_DISABLED
                : GLFW_CURSOR_NORMAL
        );
    }

    // The scroll callback is chained through ImGui and still fires while the UI
    // is hovered, so discard what the UI consumed rather than applying it.
    if (!mouseAvailable) {
        m_scrollDelta = 0.0;
    } else if (m_scrollDelta != 0.0) {
        camera.setFov(
            camera.getFov() -
            static_cast<float>(m_scrollDelta) * m_zoomSensitivity
        );
        m_scrollDelta = 0.0;
    }

    if (!m_cameraActive) {
        // The cursor is free to move while the camera is idle, so the next
        // captured position must reset the delta instead of jumping the view.
        m_firstMouse = true;
        m_mouseDeltaX = 0.0;
        m_mouseDeltaY = 0.0;
        return;
    }

    camera.rotate(
        static_cast<float>(m_mouseDeltaX) * m_mouseSensitivity,
        static_cast<float>(-m_mouseDeltaY) * m_mouseSensitivity
    );

    m_mouseDeltaX = 0.0;
    m_mouseDeltaY = 0.0;

    if (!keyboardAvailable) {
        return;
    }

    float speed = m_moveSpeed;

    if (glfwGetKey(handle, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS) {
        speed *= 4.0f;
    }

    const float distance = speed * deltaTime;

    if (glfwGetKey(handle, GLFW_KEY_W) == GLFW_PRESS) {
        camera.moveForward(distance);
    }
    if (glfwGetKey(handle, GLFW_KEY_S) == GLFW_PRESS) {
        camera.moveForward(-distance);
    }
    if (glfwGetKey(handle, GLFW_KEY_D) == GLFW_PRESS) {
        camera.moveRight(distance);
    }
    if (glfwGetKey(handle, GLFW_KEY_A) == GLFW_PRESS) {
        camera.moveRight(-distance);
    }
    if (glfwGetKey(handle, GLFW_KEY_E) == GLFW_PRESS) {
        camera.moveWorldUp(distance);
    }
    if (glfwGetKey(handle, GLFW_KEY_Q) == GLFW_PRESS) {
        camera.moveWorldUp(-distance);
    }
}

void InputController::onMouseMove(double x, double y) {
    if (m_firstMouse) {
        m_lastMouseX = x;
        m_lastMouseY = y;
        m_firstMouse = false;
        return;
    }

    m_mouseDeltaX += x - m_lastMouseX;
    m_mouseDeltaY += y - m_lastMouseY;

    m_lastMouseX = x;
    m_lastMouseY = y;
}

void InputController::onScroll(double xOffset, double yOffset) {
    (void)xOffset;
    m_scrollDelta += yOffset;
}

