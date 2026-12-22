#include "ComputeShaderApplication.hpp"

void ComputeShaderApplication::run() {
    initWindow();
    initVulkan();
    mainLoop();
    cleanup();
}

