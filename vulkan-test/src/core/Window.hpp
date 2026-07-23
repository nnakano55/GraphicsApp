#pragma once

#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>

#include <string>

class Window {
public:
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

private:
    static void framebufferResizeCallback(GLFWwindow* window, int width, int height) {
        auto app = reinterpret_cast<class Window*>(glfwGetWindowUserPointer(window));
        app->resetFrameBufferResizedFlag();
    }
    
private:
    GLFWwindow* m_window;
    int m_width = 0;
    int m_height = 0;
    bool m_framebufferResized = false;

};

