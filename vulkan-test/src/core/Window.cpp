#include "Window.hpp"
#include <stdexcept>

Window::Window(int width, int height, const std::string& title) {

    //glfwInitHint(GLFW_PLATFORM, GLFW_PLATFORM_X11); // force X11/XWayland; blank window won't map on Wayland until a buffer is presented
    if (!glfwInit()) {
        throw std::runtime_error("Failed to initialize GLFW");
    }

    glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API); // tell to not open OpenGL
    glfwWindowHint(GLFW_RESIZABLE, GLFW_FALSE); // disable resizable window for now

    m_window = glfwCreateWindow(
        width,
        height,
        "Vulkan", // name of window
        nullptr, // monitor specification
        nullptr); // only relavant to OpenGL
    
    if (!m_window) {
        glfwTerminate();
        throw std::runtime_error("Failed to create GLFW window");
    }

    glfwSetWindowUserPointer(m_window, this);
    glfwSetFramebufferSizeCallback(m_window, framebufferResizeCallback);
}

Window::~Window() {
    if (m_window != nullptr) {
        glfwDestroyWindow(m_window);
        m_window = nullptr;
    }

    glfwTerminate();
}

bool Window::shouldClose() const {
    return glfwWindowShouldClose(m_window);
}

void Window::pollEvents() const {
    glfwPollEvents();
}

GLFWwindow* Window::getHandle() const {
    return m_window;
}

bool Window::wasBufferResized() const {
    return m_framebufferResized;
}

void Window::resetFrameBufferResizedFlag() {
    m_framebufferResized = true;
}

int Window::getWidth() const {
    return m_width;
}

int Window::getHeight() const {
    return m_height;
}
