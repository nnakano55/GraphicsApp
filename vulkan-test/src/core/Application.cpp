
#include "Application.hpp"

Application::Application() : m_window(1280, 720, "Vulkan"), m_renderer(m_window) {
}

Application::~Application() {
}

void Application::run() {
    mainLoop();
}

