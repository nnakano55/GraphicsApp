cmake_minimum_required(VERSION 3.25)

project(Phase2VulkanRenderer LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Vulkan REQUIRED)
find_package(glfw3 REQUIRED)

add_executable(Phase2VulkanRenderer
    src/main.cpp
    src/Application.cpp
    src/Renderer.cpp
)

target_include_directories(Phase2VulkanRenderer PRIVATE
    src
)

target_link_libraries(Phase2VulkanRenderer PRIVATE
    Vulkan::Vulkan
    glfw
)

target_compile_options(Phase2VulkanRenderer PRIVATE
    -Wall
    -Wextra
    -Wpedantic
)
