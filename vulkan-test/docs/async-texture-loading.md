# Async texture loading — implementation checklist

Moves texture loading off the main thread and onto the existing
`AssetManager` + `JobSystem` pipeline, the same way models already work.

Target flow:

```
UI picks file
  -> AssetManager::loadTextureAsync()      main thread, returns a handle now
  -> AssetManager::decodeTextureCpu()      worker thread, stb decode
  -> ConcurrentQueue<TextureLoadResult>    worker -> main handoff
  -> AssetManager::processGpuUploads()     main thread, builds a Texture
  -> Application::publishTexture()         main thread, polls for Ready
  -> Renderer::setTexture()                records the request, no GPU work
  -> Renderer::refreshMaterialTexture()    rebinds one frame behind its fence
```

Two rules the whole design hangs on:

1. **Worker threads never touch the device.** They produce `CpuTextureData`
   and nothing else. Every Vulkan call happens on the main thread.
2. **A descriptor set may only be rewritten while the GPU is not reading it.**
   `vkWaitForFences` for frame N proves exactly that for frame N's sets, so the
   rebind happens there — one frame slot at a time, no `waitIdle`.

## Status

Skeleton is in place and the project builds. It does **not** run yet: the
`Texture` constructor throws unconditionally, so `Renderer`'s default texture
blows up during startup. Step 1 clears that.

## Checklist

| # | Where | What |
|---|-------|------|
| 1 | `src/renderer/Texture.cpp` | `Texture::Texture` — the GPU upload (1a–1e) |
| 2 | `src/scene/AssetManager.cpp` | `loadTextureAsync()` — queue the job |
| 3 | `src/scene/AssetManager.cpp` | `decodeTextureCpu()` — stb decode on a worker |
| 4 | `src/scene/AssetManager.cpp` | `processGpuUploads()` — drain the texture queue |
| 5 | `src/scene/AssetManager.cpp` | `tryGetTexture()`, `getState()`, `getError()` |
| 6 | `src/renderer/Renderer.cpp` | `setTexture()` — record the pending texture |
| 7 | `src/renderer/Renderer.cpp` | `refreshMaterialTexture()` — lazy per-frame rebind |
| 8 | `src/core/Application.hpp` | file dialog calls `loadTextureAsync()` |
| 9 | `src/core/Application.hpp` | `publishTexture()` — poll and hand over |

Each row has a matching `TODO(n)` comment at the call site with the concrete
steps. `grep -rn "TODO(" src/` lists them.

Order matters: 1 first (nothing runs without it), then 2–5 (the asset lane),
then 6–7 (the renderer side), then 8–9 (wiring). After 1, 6 and 7 the app runs
again on the grey placeholder even if 2–5 are still stubs.

## Already done

- `src/renderer/Texture.hpp` — `CpuTextureData` + `Texture`, new.
- `src/scene/AssetHandle.hpp` — `TextureRecord`, `TextureLoadSuccess`,
  `TextureLoadFailure`, `TextureLoadResult`, `TextureHandle`.
- `src/scene/AssetManager.hpp` — second queue, `m_textures`, `m_texturePaths`,
  the new declarations.
- `src/renderer/Renderer.hpp` — `m_pendingTexture` + `m_frameTextures` replace
  `m_textureImage`; `configureDescriptorSets()` and the destructor updated;
  `uploadTexture()` removed (its body is preserved as a reference comment at
  the bottom of `Texture.cpp`).
- `src/core/Application.hpp` — `m_pendingTextureHandle`,
  `m_activeTextureHandle`, the `publishTexture()` call site in `mainLoop()`.
- `CMakeLists.txt` — `src/renderer/Texture.cpp` added to the target.

## Verifying

- Run with the validation layers on. A rebind done at the wrong moment shows up
  as a descriptor-set-in-use error, not as a visible glitch, so the layers are
  the only reliable check here.
- Pick a large PNG (4K+). The window must keep responding while it decodes —
  that is the entire point of the change. The texture appears a frame or two
  later.
- Pick the same file twice. The second pick must not decode again: the path
  cache in `loadTextureAsync()` returns the existing handle.
- Pick a non-image file renamed to `.png`. Expect `AssetState::Failed` and a
  stored error, no crash, no device work.
- Pick two textures in quick succession. The second must win; neither upload
  may leave a dangling image view behind.

## Known limits, not in scope here

- **One texture for the whole scene.** `Renderer` holds a single
  `m_pendingTexture` and the material set is per frame-in-flight, not per
  material. Per-object textures mean `m_frameTextures` becomes a per-material
  table and `updateMaterialSet` moves behind an "allocate a set for this
  material" call.
- **Upload is still synchronous.** `Texture`'s constructor records single-time
  command buffers on the graphics queue and blocks. Only the *decode* is
  threaded. A dedicated transfer queue plus a timeline semaphore would fix it;
  not worth it until upload hitches actually show.
- **`processGpuUploads(context, 1)` now means one model and one texture per
  frame.** A 4K upload plus its mip chain in a single frame can still hitch.
  Split the budget per asset kind if it does.
- **A failed texture handle retries every frame.** Harmless but pointless; see
  the note in `publishTexture()`.
