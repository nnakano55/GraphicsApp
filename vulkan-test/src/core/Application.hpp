#pragma once

#include "Window.hpp"
#include "../renderer/Renderer.hpp"

class Application {
public:
    Application();
    ~Application();

    Application(const Application &) = delete;
    Application &operator=(const Application &) = delete;

    void run();

private:
    void mainLoop() {
        while (!m_window.shouldClose()) {
            m_window.pollEvents();
            //m_renderer.drawFrame();
        }

        //m_renderer.waitIdle();
    }

private:
    Window m_window;
    Renderer m_renderer;
    
};

