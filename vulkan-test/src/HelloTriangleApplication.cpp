#define TINYOBJLOADER_IMPLEMENTATION
#include "HelloTriangleApplication.h"

#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

void HelloTriangleApplication::run() {
    initWindow();
    initVulkan();
    mainLoop();
    cleanup();
}

