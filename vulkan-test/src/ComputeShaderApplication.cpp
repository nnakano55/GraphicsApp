#include "ComputeShaderApplication.h"

void ComputeShaderApplication::run() {
    initWindow();
    initVulkan();
    mainLoop();
    cleanup();
}

