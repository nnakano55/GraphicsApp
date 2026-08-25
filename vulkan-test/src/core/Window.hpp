#pragma once

#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>

#include <functional>
#include <string>

class Window {
public:
    using CursorPosCallback = std::function<void(double, double)>;
    using ScrollCallback = std::function<void(double, double)>;

    Window(int width, int height, const std::string& title);
    ~Window();
    Window(Window &&) = delete;
    Window(const Window &) = delete;

    bool shouldClose() const;
    void pollEvents() const;

    GLFWwindow* getHandle() const;

    bool wasBufferResized() const;
    void resetFrameBufferResizedFlag();

    int getWidth() const;
    int getHeight() const;

    void setCursorPosCallback(CursorPosCallback callback);
    void setScrollCallback(ScrollCallback callback);

private:
    static Window* fromHandle(GLFWwindow* window) {
        return reinterpret_cast<Window*>(glfwGetWindowUserPointer(window));
    }

    static void framebufferResizeCallback(GLFWwindow* window, int width, int height) {
        auto self = fromHandle(window);
        self->m_width = width;
        self->m_height = height;
        self->m_framebufferResized = true;
    }

    static void cursorPosCallback(GLFWwindow* window, double x, double y) {
        auto self = fromHandle(window);
        if (self->m_cursorPosCallback) {
            self->m_cursorPosCallback(x, y);
        }
    }

    static void scrollCallback(GLFWwindow* window, double xOffset, double yOffset) {
        auto self = fromHandle(window);
        if (self->m_scrollCallback) {
            self->m_scrollCallback(xOffset, yOffset);
        }
    }

private:
    GLFWwindow* m_window;
    int m_width = 0;
    int m_height = 0;
    bool m_framebufferResized = false;

    CursorPosCallback m_cursorPosCallback;
    ScrollCallback m_scrollCallback;

};

