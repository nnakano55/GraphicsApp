
//#include "ParticleEffect/ComputeShaderApplication.hpp"
//#include "HelloTriangle/HelloTriangleApplication.hpp"
#include "core/Application.hpp"
#include <cstdlib>
#include <exception>
#include <iostream>
#include <ostream>

int main() {
    Application app;

    try {
        app.run();
    } catch (const std::exception& e) {
        std::cerr << e.what() << std::endl;
        return EXIT_FAILURE;
    }
    
    return EXIT_SUCCESS;
}
