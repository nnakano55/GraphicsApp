#pragma once

#include "Camera.hpp"
#include "../core/Window.hpp"

class InputController {
public:
    // mouseAvailable/keyboardAvailable are false when the UI is consuming that
    // device, i.e. !io.WantCaptureMouse / !io.WantCaptureKeyboard.
    void update(
        Window& window,
        Camera& camera,
        float deltaTime,
        bool mouseAvailable = true,
        bool keyboardAvailable = true
    );
    void onMouseMove(double x, double y);
    void onScroll(double xOffset, double yOffset);

private:
    bool m_firstMouse = true;
    bool m_cameraActive = false;

    double m_lastMouseX = 0.0;
    double m_lastMouseY = 0.0;

    double m_mouseDeltaX = 0.0;
    double m_mouseDeltaY = 0.0;
    double m_scrollDelta = 0.0;

    float m_moveSpeed = 4.0f;
    float m_mouseSensitivity = 0.1f;
    float m_zoomSensitivity = 2.0f;
    
};

