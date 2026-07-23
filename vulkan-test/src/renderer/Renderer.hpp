#pragma once
#include "../core/Window.hpp"

class Renderer {
public:
    Renderer(Window& window);
    Renderer(Renderer &&) = default;
    Renderer(const Renderer &) = default;
    Renderer &operator=(Renderer &&) = default;
    Renderer &operator=(const Renderer &) = default;
    ~Renderer();

private:
    
};

