cmake_minimum_required(VERSION 3.25)
project(VulkanPlayground LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Match the flags the old Makefile used; CMake's own defaults are "-g" and
# "-O3 -DNDEBUG". MSVC keeps its own defaults (/Zi /Od, /O2 /DNDEBUG): it
# does not understand -g/-O0 and would drop debug info.
if(NOT MSVC)
    set(CMAKE_CXX_FLAGS_DEBUG   "-g -O0")
    set(CMAKE_CXX_FLAGS_RELEASE "-O2 -DNDEBUG")
endif()

# `make` with no target built the debug configuration.
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Debug CACHE STRING "Build configuration" FORCE)
    set_property(CACHE CMAKE_BUILD_TYPE PROPERTY STRINGS
                 Debug Release RelWithDebInfo MinSizeRel)
endif()

# The binary sits next to the symlinked assets/ tree so the CWD-relative paths
# in Pipeline.hpp, Renderer.hpp and Renderer.cpp keep resolving.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})

find_package(Vulkan REQUIRED)
find_package(glfw3 3.3 REQUIRED)
find_package(glm REQUIRED)
find_package(Threads REQUIRED)

include(FetchContent)

# stb has no build system at all. tinyobjloader does ship a CMakeLists.txt that
# builds a static library, but this project consumes it header-only
# (TINYOBJLOADER_IMPLEMENTATION lives in src/utils/stb_tinyobj_impl.cpp), so
# add_subdirectory() would only contribute an unused target plus its install
# and export rules. Pointing SOURCE_SUBDIR at a directory that does not exist
# is the documented way to make FetchContent_MakeAvailable download-only.
#
# Both are pinned to the exact commits previously checked out under
# ~/libraries/, i.e. the code this project is known to build against.
# tinyobjloader is on the v2 line but src/scene/Model.cpp still calls the
# legacy tinyobj::LoadObj(&attrib, ...) overload, so do not move this pin
# without checking that call site.
FetchContent_Declare(stb
    GIT_REPOSITORY https://github.com/nothings/stb.git
    GIT_TAG        31c1ad37456438565541f4919958214b6e762fb4
    SOURCE_SUBDIR  no-cmake-here
)

FetchContent_Declare(tinyobjloader
    GIT_REPOSITORY https://github.com/tinyobjloader/tinyobjloader.git
    GIT_TAG        45636bdcef1a4fec140346b90c0b50bf0bc3e23b
    SOURCE_SUBDIR  no-cmake-here
)

# Dear ImGui ships no CMakeLists.txt either; FetchContent_MakeAvailable
# populates the source and skips add_subdirectory() when none is present.
FetchContent_Declare(imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG        v1.92.1
    GIT_SHALLOW    TRUE  # safe for a tag; not used for the SHA-pinned deps above
)

FetchContent_Declare(imgui-filedialog
    GIT_REPOSITORY https://github.com/aiekick/ImGuiFileDialog.git
    GIT_TAG        v0.6.8
    SOURCE_SUBDIR  no-cmake-here
)

FetchContent_MakeAvailable(stb tinyobjloader imgui imgui-filedialog)

# Tracy CPU profiler client. Off by default so the normal build neither fetches
# nor links it; src/utils/Profile.hpp turns every PROFILE_* macro into nothing
# without it. Turn on in a separate build dir so the two configurations do not
# keep invalidating each other:
#   cmake -S . -B build-tracy -DCMAKE_BUILD_TYPE=RelWithDebInfo -DVKT_ENABLE_TRACY=ON
# The viewer (tracy-profiler) must be the same release as this client - the
# network protocol is versioned and a mismatch refuses to connect.
option(VKT_ENABLE_TRACY "Build with the Tracy profiler client" OFF)

if(VKT_ENABLE_TRACY)
    # TRACY_ON_DEMAND: collect nothing until a viewer connects, so a Tracy
    # build can still be run on its own without buffering zones forever.
    set(TRACY_ON_DEMAND ON CACHE BOOL "" FORCE)

    FetchContent_Declare(tracy
        GIT_REPOSITORY https://github.com/wolfpld/tracy.git
        GIT_TAG        v0.11.1
        GIT_SHALLOW    TRUE
    )
    FetchContent_MakeAvailable(tracy)
endif()

add_library(stb_headers INTERFACE)
target_include_directories(stb_headers SYSTEM INTERFACE ${stb_SOURCE_DIR})

add_library(tinyobjloader_headers INTERFACE)
target_include_directories(tinyobjloader_headers SYSTEM INTERFACE ${tinyobjloader_SOURCE_DIR})

add_library(imgui_lib STATIC
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/imgui_demo.cpp  # not called; kept available for smoke tests
    ${imgui_SOURCE_DIR}/backends/imgui_impl_glfw.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_vulkan.cpp
    ${imgui-filedialog_SOURCE_DIR}/ImGuiFileDialog.cpp
)

# SYSTEM so -Wall -Wextra never fires inside ImGui's own headers.
target_include_directories(imgui_lib SYSTEM PUBLIC
    ${imgui_SOURCE_DIR}
    ${imgui_SOURCE_DIR}/backends
    ${imgui-filedialog_SOURCE_DIR}
)
target_compile_features(imgui_lib PUBLIC cxx_std_20)
target_link_libraries(imgui_lib PUBLIC Vulkan::Vulkan glfw)

# An explicit list rather than a glob: src/HelloTriangle and src/ParticleEffect
# are dead tutorial code (commented out of src/main.cpp) and are deliberately
# left out of the build.
add_executable(VulkanTest
    src/main.cpp
    src/core/Application.cpp
    src/core/Window.cpp
    src/renderer/Buffer.cpp
    src/renderer/Descriptor.cpp
    src/renderer/GlmTypes.cpp
    src/renderer/GpuProfiler.cpp
    src/renderer/Image.cpp
    src/renderer/Pipeline.cpp
    src/renderer/Renderer.cpp
    src/renderer/ShadowMap.cpp
    src/renderer/Swapchain.cpp
    src/renderer/Texture.cpp
    src/renderer/VulkanContext.cpp
    src/scene/Camera.cpp
    src/scene/Frustum.cpp
    src/scene/InputController.cpp
    src/scene/Mesh.cpp
    src/scene/Model.cpp
    src/scene/Scene.cpp
    src/scene/ShadowCamera.cpp
    src/scene/LightingSettings.cpp
    src/ui/ImGuiLayer.cpp
    src/utils/File.cpp
    src/utils/VulkanDebugUtils.cpp
    src/utils/stb_tinyobj_impl.cpp
    src/scene/AssetManager.cpp
    src/utils/JobSystem.cpp
)

target_include_directories(VulkanTest PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)

target_compile_options(VulkanTest PRIVATE
    $<$<COMPILE_LANG_AND_ID:CXX,GNU,Clang,AppleClang>:-Wall;-Wextra>
)

# src/scene/Camera.cpp includes <glm/ext/matrix_clip_space.hpp> directly and
# never sees the #defines in src/renderer/GlmTypes.hpp, so glm::perspective was
# compiling to the OpenGL [-1,1] depth variant there while the rest of the
# project assumed Vulkan's [0,1]. Vulkan clips z < 0, which silently dropped
# everything nearer than 2nf/(n+f). Define them for the whole target so every
# translation unit agrees; the frustum plane extraction depends on it.
target_compile_definitions(VulkanTest PRIVATE
    GLM_FORCE_RADIANS
    GLM_FORCE_DEPTH_ZERO_TO_ONE
)

target_link_libraries(VulkanTest PRIVATE
    Vulkan::Vulkan
    glfw              # dlopens X11/Wayland itself; the Makefile's -lX11 etc. were vestigial
    glm::glm
    Threads::Threads  # -lpthread
    ${CMAKE_DL_LIBS}  # -ldl
    stb_headers
    tinyobjloader_headers
    imgui_lib
)

# Tracy::TracyClient carries TRACY_ENABLE as a PUBLIC definition, which is what
# flips the macros in src/utils/Profile.hpp on.
if(VKT_ENABLE_TRACY)
    target_link_libraries(VulkanTest PRIVATE Tracy::TracyClient)
endif()

# Symlink the whole assets/ tree into the build directory. Every asset path in
# the code is CWD-relative, so the binary must run with CWD = build dir; the
# `run` target below encodes that.
#
# On Windows a symlink needs Developer Mode (or admin). If it cannot be made,
# fall back to copying assets/ into the build dir after every build, so
# freshly compiled .spv files still reach the binary.
if(NOT EXISTS ${CMAKE_CURRENT_BINARY_DIR}/assets)
    file(CREATE_LINK
        ${CMAKE_CURRENT_SOURCE_DIR}/assets
        ${CMAKE_CURRENT_BINARY_DIR}/assets
        SYMBOLIC RESULT _assets_link_result)
    if(NOT _assets_link_result EQUAL 0)
        set(VKT_COPY_ASSETS ON CACHE INTERNAL "assets/ is copied, not symlinked")
        message(STATUS "Could not symlink assets/ (${_assets_link_result}); copying it after each build instead")
    endif()
endif()

if(VKT_COPY_ASSETS)
    add_custom_command(TARGET VulkanTest POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory
                ${CMAKE_CURRENT_SOURCE_DIR}/assets
                ${CMAKE_CURRENT_BINARY_DIR}/assets
        COMMENT "Copying assets/ into the build directory"
        VERBATIM
    )
endif()

# --- Shaders -----------------------------------------------------------------
#
# Replaces assets/shaders/compile.sh. The .spv files are written back into the
# source tree rather than the build tree: they are checked into git, and the
# build directory reaches them through the assets/ symlink above, so a
# build-tree copy would be shadowed by the symlink anyway.
#
# glslc ships with the Vulkan SDK; fall back to PATH when the imported target
# is unavailable (distro Vulkan packages do not always define it).
if(TARGET Vulkan::glslc)
    set(GLSLC $<TARGET_FILE:Vulkan::glslc>)
else()
    find_program(GLSLC_EXECUTABLE NAMES glslc)
    set(GLSLC ${GLSLC_EXECUTABLE})
endif()

# source .vert/.frag/.comp -> output .spv name expected by the C++ side.
set(SHADERS
    shader.vert          vert.spv
    shader.frag          frag.spv
    shadow.vert          shadow_vert.spv
    shader_compute.vert  compute_vert.spv
    shader_compute.frag  compute_frag.spv
    shader.comp          compute.spv
)

set(SHADER_DIR ${CMAKE_CURRENT_SOURCE_DIR}/assets/shaders)
set(SPV_FILES "")

if(GLSLC)
    list(LENGTH SHADERS _shader_list_len)
    math(EXPR _shader_last "${_shader_list_len} - 1")
    foreach(_i RANGE 0 ${_shader_last} 2)
        math(EXPR _j "${_i} + 1")
        list(GET SHADERS ${_i} _src)
        list(GET SHADERS ${_j} _out)

        # -MD writes a depfile so #include'd .glsl fragments also trigger a
        # rebuild; DEPFILE needs CMake 3.20+ with the Makefile/Ninja generators.
        add_custom_command(
            OUTPUT  ${SHADER_DIR}/${_out}
            COMMAND ${GLSLC} ${SHADER_DIR}/${_src} -o ${SHADER_DIR}/${_out}
                    -MD -MF ${CMAKE_CURRENT_BINARY_DIR}/shader-deps/${_out}.d
            DEPFILE ${CMAKE_CURRENT_BINARY_DIR}/shader-deps/${_out}.d
            DEPENDS ${SHADER_DIR}/${_src}
            COMMENT "Compiling shader ${_src} -> ${_out}"
            VERBATIM
        )
        list(APPEND SPV_FILES ${SHADER_DIR}/${_out})
    endforeach()

    file(MAKE_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/shader-deps)

    # `cmake --build build --target shaders` compiles only the shaders; the
    # dependency below means a plain build recompiles stale ones too.
    add_custom_target(shaders ALL DEPENDS ${SPV_FILES})
    add_dependencies(VulkanTest shaders)
else()
    message(WARNING
        "glslc not found: shaders will not be recompiled. "
        "The checked-in .spv files under assets/shaders/ are used as-is.")
endif()

# Replaces the Makefile's `test` target.
add_custom_target(run
    COMMAND $<TARGET_FILE:VulkanTest>
    WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
    DEPENDS VulkanTest
    USES_TERMINAL
)

# Let .clangd pick up the compile database from the project root.
file(CREATE_LINK
    ${CMAKE_BINARY_DIR}/compile_commands.json
    ${CMAKE_CURRENT_SOURCE_DIR}/compile_commands.json
    SYMBOLIC RESULT _cc_link_result)
