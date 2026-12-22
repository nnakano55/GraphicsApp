# Frustum culling — implementation checklist

Skips objects whose bounds lie entirely outside the camera frustum, before they
reach the command buffer. Today `Application::buildRenderList()` pushes every
loaded model every frame and `Renderer::recordCommandBuffer()` issues a draw for
each of their meshes, regardless of where the camera is pointing.

Target flow:

```
AssetManager::loadObjCpu()     worker thread, AABB from vertex positions
  -> CpuModelData::bounds      rides along with the vertex data
  -> Model::getBounds()        model space
  -> transformAabb()           model space -> world space, per object per frame
  -> Frustum::intersects()     six-plane positive-vertex test
  -> buildRenderList()         survivors only
```

Two rules the design hangs on:

1. **Conservative, never aggressive.** A box straddling a plane counts as
   visible. An invalid AABB counts as visible. Culling something that is
   actually on screen is a visible bug; keeping something that is off screen
   costs one wasted draw.
2. **One frustum, one aspect ratio.** The culling frustum must come from the
   same `projection * view` the vertex shader receives, or objects pop at the
   screen edge. Both now route through `Renderer::getAspectRatio()`.

## Status

Skeleton is in place and the project builds clean. It runs and looks exactly as
it did before: `Frustum::intersects()` returns `true` unconditionally, so
nothing is culled yet.

## Checklist

| # | Where | What |
|---|-------|------|
| 1a–1f | `src/scene/Aabb.hpp` | `isValid`, `expand` x2, `center`, `extent`, `transformAabb` |
| 2 | `src/scene/Frustum.cpp` | `fromViewProjection()` — Gribb-Hartmann plane extraction |
| 3 | `src/scene/Frustum.cpp` | `intersects()` — positive-vertex test |
| 4a | `src/scene/Model.cpp` | `CpuModelData` ctor carries `data.bounds` across |
| 4b | `src/scene/Model.cpp` | `loadModel()` expands bounds as it builds vertices |
| 5a | `src/scene/AssetManager.cpp` | `loadObjCpu()` expands per-vertex mesh bounds |
| 5b | `src/scene/AssetManager.cpp` | `loadObjCpu()` folds mesh bounds into model bounds |
| 6a | `src/core/Application.cpp` | build the frustum once per frame |
| 6b | `src/core/Application.cpp` | the cull test in the object loop |
| 7 | `src/core/Application.hpp` | `drawSceneUi()` toggle, freeze, and stats |

The implementation sites above are kept as the checklist; the source no
longer needs to repeat that roadmap in inline comments.

Order: 1 then 3 then 2. Doing `intersects()` before `fromViewProjection()`
sounds backwards but means that when planes first appear you are testing one new
piece of math, not two. 4–5 next (bounds are inert until something reads them),
then 6, then 7.

After 1, 4 and 5 the app still renders identically — that is the checkpoint
worth stopping at, because it proves the bounds plumbing changed nothing
observable.

## Already done

- `CMakeLists.txt` — `GLM_FORCE_RADIANS` and `GLM_FORCE_DEPTH_ZERO_TO_ONE` are
  now `target_compile_definitions` for the whole target, and
  `src/scene/Frustum.cpp` is in the source list.
- `src/renderer/GlmTypes.hpp` — its own copies of those `#define`s removed; they
  now only duplicate the command line and warn.
- `src/renderer/Renderer.{hpp,cpp}` — `getAspectRatio()`, with
  `updateUniformBuffer()` routed through it.
- `src/scene/Model.hpp` — `bounds` on `CpuMeshData` and `CpuModelData`,
  `m_bounds` + `getBounds()` on `Model`.
- `src/core/Application.hpp` — `m_cullingEnabled`, `m_freezeFrustum`,
  `m_hasFrozenFrustum`, `m_frozenFrustum`, the two counters;
  `buildRenderList()` is no longer `const`.
- `src/scene/Aabb.hpp`, `src/scene/Frustum.{hpp,cpp}` — new, stubbed.

### Why the CMake change was needed

`src/scene/Camera.cpp` includes `<glm/ext/matrix_clip_space.hpp>` directly and
never included `GlmTypes.hpp`, so it never saw `GLM_FORCE_DEPTH_ZERO_TO_ONE`.
`Camera::getProjectionMatrix()` was therefore compiling the **OpenGL [-1,1]**
variant of `glm::perspective` while the rest of the project assumed Vulkan's
[0,1]. Vulkan clips `z < 0`, so everything nearer than `2nf/(n+f)` ≈ 0.2 world
units was being dropped — close enough to the near plane that nobody noticed.

It matters here because the near plane extracts differently: `row2` under
Vulkan, `row3 + row2` under OpenGL. The skeleton assumes the Vulkan form.

## Verifying

- Build and run before implementing anything. The image must be identical to
  before. That isolates the depth-convention change from the culling work.
- Depth check: move the camera to ~0.15 units from a surface. It used to vanish;
  it should not any more.
- Load the same OBJ several times at spread-out positions, then spin the camera.
  The culled count must climb as objects leave the view and hit 0 when
  everything is framed.
- Untick "Frustum culling". Drawn count returns to the full object count and the
  image must not change.
- Freeze the frustum, then fly sideways. Objects must wink out exactly as they
  cross the frozen boundary — not early, not late. This is the one test that
  actually exercises the plane math rather than just the plumbing.
- Resize the window, especially to extreme aspect ratios. Culling must stay
  correct at the left and right edges; if it does not, suspect the aspect ratio
  feeding `getProjectionMatrix()`.
- Nothing may ever disappear while inside the view. When it does, check in this
  order: near-plane row, aspect ratio, stale or invalid AABB.

## Known limits, not in scope

- **Per-model granularity.** A multi-shape OBJ is one box. Per-mesh bounds are
  already stored on `CpuMeshData`, so a two-level test (model box first, then
  each mesh) is a small follow-up when a model is large enough to need it.
- **Linear scan.** Every object is still visited every frame; only the *draw* is
  skipped. A BVH or octree pays off once iterating is itself the cost, which is
  far from true at the current object counts.
- **No occlusion culling.** An object fully hidden behind another is still
  drawn.
- **No sphere pre-test.** A bounding sphere check is cheaper than six plane
  tests and rejects most far-off objects in one step; worth adding only if the
  cull loop ever shows up in a profile.
- **Rotation inflates bounds.** `transformAabb()` returns the AABB of the
  rotated box, not a tight fit. Deliberate — see rule 1.
