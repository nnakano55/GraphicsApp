# VulkanTest

A small C++20 Vulkan forward-rendering playground. It is intended for
experimenting with renderer architecture, GPU profiling, frustum culling,
asynchronous asset loading, and normal mapping.

![Brick plane under a circling light, normal map off on the left and on on the right](docs/media/normal-mapping.webp)

*The same two-triangle plane with normal mapping off (left) and on (right).
[Watch the full demo](docs/media/normal-mapping-demo.mp4) for the normal-strength
control, debug views, and a camera orbit.*

## Current features

- Vulkan swapchain rendering with configurable MSAA.
- GLFW window/input handling and an ImGui settings, asset-loading, and
  profiling UI.
- Worker-thread model and texture loading with main-thread GPU uploads.
- Camera-frustum culling, frozen-frustum debugging, and resource statistics.
- Tangent-space normal mapping with generated tangents, sRGB/linear texture
  formats, OpenGL/DirectX normal-map selection, and green-channel flipping.
- CPU/GPU profiling, with optional Tracy integration.
- Shadow-mapping groundwork: fitted directional-light camera bounds and a
  depth-only render-pass skeleton. The shadow pass is not active yet.

## Requirements

- CMake 3.25 or newer
- A C++20 compiler
- Vulkan SDK, including `glslc`
- GLFW 3.3, GLM, and a working Vulkan driver

The first CMake configure fetches pinned copies of stb, tinyobjloader, Dear
ImGui, ImGuiFileDialog, and optionally Tracy, so network access is required
when those dependencies are not already populated.

## Build and run

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j
(cd build && ./VulkanTest)
```

Run from the build directory: CMake places the `assets/` tree there so the
application's relative asset paths resolve correctly. The build also compiles
the GLSL shaders when `glslc` is available.

For a release build:

```sh
cmake -S . -B build-release -DCMAKE_BUILD_TYPE=Release
cmake --build build-release -j
```

## Controls

Hold the right mouse button to control the camera. Use `W/A/S/D` to move
horizontally, `E/Q` to move along world up/down, `Shift` to move faster, and
the mouse wheel to zoom. Renderer settings, normal-map controls, asset loading,
frustum culling, and profiling are available in the ImGui panels.

The **Load normal-map test scene** button loads the included Bricks105 plane
and lets you switch between OpenGL and DirectX normal-map conventions. The
texture source and CC0 license are documented in
[`assets/textures/bricks105/SOURCE.md`](assets/textures/bricks105/SOURCE.md).

## Tracy profiling

Build a separate Tracy-enabled configuration so it does not invalidate the
normal build:

```sh
cmake -S . -B build-tracy \
  -DCMAKE_BUILD_TYPE=RelWithDebInfo \
  -DVKT_ENABLE_TRACY=ON
cmake --build build-tracy -j
(cd build-tracy && ./VulkanTest)
```

Connect the running application with a Tracy profiler built from the same
Tracy release as the client.

## Project layout

- `src/core` — application loop and window setup
- `src/renderer` — Vulkan resources, descriptors, pipelines, textures, and
  render statistics
- `src/scene` — camera, models, asset management, culling, and lighting
- `src/ui` — ImGui integration
- `assets/shaders` — GLSL sources and generated SPIR-V binaries
- `docs` — focused design notes and implementation checklists

There is no separate automated test suite currently; a clean CMake build is
the primary compile and shader validation check.
