# CPU/GPU profiling: implementation checklist

Makes performance measurable before any advanced rendering goes in. Today the
only number the app knows is `deltaTime`. After this there is an in-app
overlay with per-phase CPU times, per-pass GPU times, workload and resource
counts. There are also hooks for the external tools (RenderDoc, RGP, RGA,
Tracy) that answer the questions the overlay can't.

Target flow:

```
Application::mainLoop()            CpuTimer per phase     -> FrameTimings
  AssetManager / JobSystem         worker + upload times  -> AssetLoadTiming
  Renderer::drawFrame()            fence/acquire/record   -> RenderStats
    recordCommandBuffer()          draw/triangle counters -> RenderStats
      GpuZone "Frame"/"Scene"/"ImGui"   timestamps + debug labels
    (MAX_FRAMES_IN_FLIGHT later)
    GpuProfiler::collect()         after the fence        -> GpuScopeTiming[]
  Buffer / DescriptorManager       live counters          -> ResourceStats
  drawProfilerUi()                 RollingStat averages + graphs
                                   PROFILE_* macros       -> Tracy (optional)
```

The design follows three rules:

1. **Measuring must not change what is measured.** GPU results are read back
   one frame-slot late, behind the fence that already exists, never with
   `VK_QUERY_RESULT_WAIT_BIT`. Tracy is compiled out by default. The
   in-app counters are plain increments.
2. **Quote averages, not instants.** Every number in the overlay goes through
   `RollingStat`. A single frame is noise.
3. **One name per thing, everywhere.** A `GpuZone` writes the timestamp *and*
   the debug label, so "Scene" means the same range in the overlay, in
   RenderDoc's event browser and in RGP. Use the same names for the Tracy
   zones.

## Status

All of P1–P10 is done. Both configurations build clean (default, and
`-DVKT_ENABLE_TRACY=ON`), and a run with validation on prints no errors.
`grep -rn "TODO(P" src/ CMakeLists.txt` now returns nothing. The leftover
frustum `TODO(6a)`/`TODO(7)` comments are gone too. The frozen frustum was
never actually captured, so the freeze capture is now implemented in
`buildRenderList()`.

Still to do by hand: the overlay and RenderDoc checks under
[Verifying](#verifying). Those need eyes on the running app.

## Checklist

| # | Where | What | Done |
|---|-------|------|------|
| P1a–d | `src/utils/RollingStat.hpp` | ring buffer: `push`, `average`, `min`/`max`, `last` | [x] |
| P2 | `src/core/Application.hpp` `mainLoop()` | CPU phase timings into `m_frameTimings`, push histories | [x] |
| P3a | `src/renderer/Renderer.hpp` | draw call / triangle / bind / object counters | [x] |
| P3b | `src/renderer/Renderer.cpp` `drawFrame()` | reset stats, time fence / acquire / record / submit | [x] |
| P4a | `src/renderer/Buffer.{hpp,cpp}` | live buffer count and bytes | [x] |
| P4b | `src/renderer/Descriptor.cpp` | descriptor sets allocated / capacity | [x] |
| P4c | `src/renderer/Renderer.cpp` | `getResourceStats()` assembles the above | [x] |
| P5a | `src/scene/AssetManager.cpp` | queue-wait and parse/decode time on the worker | [x] |
| P5b | `src/scene/AssetManager.cpp` | upload time on the main thread, `recordLoadTiming()` | [x] |
| P5c | `src/utils/JobSystem.cpp` | busy-worker counter | [x] |
| P6a | `src/renderer/GpuProfiler.cpp` ctor | support check, tick period, mask, query pools | [x] |
| P6b | `GpuProfiler::beginFrame()` | reset the slot's queries | [x] |
| P6c | `GpuProfiler::beginScope()/endScope()` | `vkCmdWriteTimestamp` pairs | [x] |
| P6d | `GpuProfiler::collect()` | read back, convert ticks to ms | [x] |
| P7a–d | `src/renderer/Renderer.{hpp,cpp}` | call the profiler: beginFrame, zones, collect | [x] |
| P8a | `src/renderer/VulkanContext.hpp` | enable `VK_EXT_debug_utils` without validation too | [x] |
| P8b–d | `src/utils/VulkanDebugUtils.cpp` | load and call label/name functions | [x] |
| P8e | `src/renderer/Renderer.cpp` ctor | name long-lived objects (`nameDebugObjects()`) | [x] |
| P9 | `src/core/Application.hpp` `drawProfilerUi()` | the overlay | [x] |
| P10 | `AssetManager.cpp`, `JobSystem.cpp`, `Renderer.cpp`, `Application.hpp` | Tracy zones, thread names, `FrameMark` | [x] |

Fixes made while checking the parts that were already written:

- **P1:** `average()` cast `m_count` explicitly. The logic was already right,
  and the 1..10 / +300 test passes.
- **P2:** the frame history was fed `deltaTime` in seconds, not milliseconds.
  The GPU history took `front()` of the timings, so it now looks scopes up by
  name. Every phase now has its own `RollingStat`, so the table shows averages.
- **P4c / P4b:** the frame-set allocation and `m_setCapacity` were never
  counted.
- **P5b:** `recordLoadTiming()` ran *before* the upload, without `uploadMs`,
  and also for uploads that then failed. It now runs after `Ready`.
- **P5c:** a throwing job skipped the decrement. The decrement is now after
  the `try`.
- **P6a:** the second `vkGetPhysicalDeviceQueueFamilyProperties` call passed
  `nullptr` for the count, and the mask was missing its `- 1`.
- **P6c:** `endScope()` wrote to query `2 * scope`, overwriting the begin
  timestamp. It now writes to `2 * scope + 1`.
- **P6d:** ticks were read into a `std::vector<float>`, never masked, and the
  `VkResult` was ignored. They are now `uint64_t`, masked, subtracted as
  integers and only then converted.
- **P7b:** the "Frame" zone was opened *after* `vkCmdEndRenderPass`, so it
  timed nothing. It now wraps the render pass and closes before
  `vkEndCommandBuffer`. Scene and ImGui zones were added inside the pass.
- **P8a:** every extension the instance offered was enabled (and the second
  enumerate passed `nullptr` for the count). Now only `VK_EXT_debug_utils` is
  added, when supported. `loadDebugLabelFunctions()` is only called when it
  is enabled.
- **P8c/d:** `beginDebugLabel()` passed an uninitialised struct and set the
  name after the call. `setDebugObjectName()` called the unloaded
  `vkSetDebugUtilsObjectNameEXT` directly, which is the link error. Both now
  go through the loaded pointers and no-op when those are null.

Suggested order:

- **P1 first.** Nothing is readable without averaging, and it is
  self-contained enough to get right in isolation.
- **Then P2 and a first cut of P9** (just the frame graph and the CPU table).
  From here on every step lands on screen as soon as it's done, which is the
  best test there is.
- **P3, P4, P5** in any order. These are all counters.
- **P6 then P7.** P6 on its own changes nothing visible because nothing calls
  it yet. Do P7a and P7d first with a single "Frame" zone. Once that number
  looks sane, add Scene and ImGui.
- **P8, then P10** last. Both are about external tools, so they are only
  worth doing once you know what you want to look at.

Checkpoint worth stopping at: after P1, P2, P6 and P7 you have CPU frame time
next to GPU frame time. That pair alone tells you which side is the
bottleneck. It is the first thing to establish before any optimisation.

## External tools

The overlay tells you *that* something is slow. These tools tell you *why*.

Your machine is an RX 7800 XT (Navi 32, `gfx1101`) on RADV, which shapes the
AMD instructions below.

### RenderDoc: what the GPU was asked to do

Use it for frame inspection: every command, its state, bound resources, the
contents of every buffer and attachment. It is not a timing tool; its
per-event timings are rough.

- `qrenderdoc` → Launch Application → executable `build/VulkanTest`, working
  directory `build/`. The working directory is required because every asset
  path is CWD-relative.
- Capture with F12 (or Print Screen), then open the capture.
- P7 and P8 are what make it readable. Without labels the event browser is a
  flat list of `vkCmdDrawIndexed`. With them it shows a Frame › Scene / ImGui
  tree. With object names, the resource inspector shows "Frame UBO 0"
  instead of a raw handle.
- Things to check the first time: *Pipeline State* for a draw (is depth test
  on? is culling on?), *Mesh Viewer* (does the VS output match the AABB you
  cull with?), *Texture Viewer* on the depth attachment.
- Run it against a Release or RelWithDebInfo build. Validation layers slow
  things down and inject their own calls.

### Radeon GPU Profiler (RGP): where the GPU time went

Use it for hardware-level timing: wavefront occupancy, barriers, cache flushes,
per-draw GPU duration, and whether the GPU sat idle waiting for the CPU.

AMD's own capture path (Radeon Developer Panel) targets AMD's drivers. On
RADV, Mesa writes RGP captures itself:

```sh
cd build
MESA_VK_TRACE=rgp MESA_VK_TRACE_TRIGGER=/tmp/rgp-trigger ./VulkanTest
# in another terminal, when the scene is in the state you want:
touch /tmp/rgp-trigger
```

The `.rgp` file lands in `/tmp` (the path is printed to stderr). Open it in
RGP from GPUOpen. RADV's SQTT support moves between Mesa releases. If no
capture appears, check stderr first. The debug labels from P8 show up as
RGP's user markers.

### Radeon GPU Analyzer (RGA): what the shader compiles to

Use it for offline shader analysis: ISA, VGPR/SGPR usage, and the occupancy
those registers allow. It has no runtime involvement.

Heads-up: the `rga` on your PATH (`/usr/bin/rga`) is **ripgrep-all**, not
Radeon GPU Analyzer. Install RGA from GPUOpen's releases and call it by
full path. Roughly:

```sh
/opt/rga/rga -s vk-spv-offline -c gfx1101 \
    --vert assets/shaders/vert.spv --frag assets/shaders/frag.spv \
    --isa out/isa.txt --livereg out/livereg.txt -a out/stats.txt
```

Run `rga -s vk-spv-offline -h` on your install to confirm the flag spelling.
Worth doing before and after any shader change: VGPR count is what limits
how many waves fit on a SIMD, and it can jump from one innocent-looking line.

### Tracy: what the CPU threads were doing

Use it for CPU timelines across threads, including the job workers.

```sh
cmake -S . -B build-tracy -DCMAKE_BUILD_TYPE=RelWithDebInfo -DVKT_ENABLE_TRACY=ON
cmake --build build-tracy
cd build-tracy && ./VulkanTest     # then connect with tracy-profiler
```

- The viewer must be the same release as the client (v0.11.1). Build it from
  the same fetched source (`build-tracy/_deps/tracy-src/profiler`) if your
  package manager's version differs.
- Configuring any build dir repoints the root `compile_commands.json` symlink
  (existing CMake behaviour), so clangd follows whichever dir you configured
  last. Re-run `cmake -S . -B build` to point it back.
- P10 is what makes it useful. Without zones you get an empty timeline.
  Without `PROFILE_THREAD` the workers show up as bare thread ids.
- Tracy also has GPU zones (`TracyVulkan.hpp`). They are deliberately skipped
  here: writing your own timestamp queries is the part worth showing.

## Verifying

- [x] **No regressions:** a run with validation on prints no new
  validation messages. Still to check by eye: the image is unchanged.
- [x] **RollingStat:** push a known sequence (1..10) in a scratch test and
  check average 5.5, min 1, max 10. Push 300 more and check the old values
  have left the window.
- [ ] **Timestamps, sanity:** GPU "Frame" must be ≤ CPU frame time when
  GPU-bound, and must not be a round multiple of 1000 (that means
  `timestampPeriod` was missed). Scene + ImGui ≤ Frame.
- [ ] **Timestamps, cause and effect:** load the same OBJ 50 times, then set MSAA
  to 8x. The Scene scope should grow and ImGui should not. Collapse the
  profiler window and the ImGui scope should shrink.
- [ ] **Validation:** run with the layers on after P6/P7. Missing resets and
  unbalanced labels are validation errors, not visible glitches.
- [ ] **Counters:** with one model of N shapes loaded, draw calls = N and
  triangles = total indices / 3. Cull it off screen and both should go to 0.
- [ ] **Leak check:** load, then wait. Buffer count and bytes must be flat. Watch
  them over a swapchain resize (drag the window edge) too. They should
  return to where they were.
- [ ] **Asset timings:** pick 8 large OBJs at once. `queueWaitMs` must climb for
  the later ones (more jobs than workers), and `cpuMs` should not.
- [ ] **RenderDoc:** capture a frame and confirm the Frame › Scene / ImGui tree
  and named objects.

## Using it: the portfolio part

A profiler with no before/after story behind it demonstrates tooling. It does
not demonstrate performance work. For each investigation, write down:

```
Symptom      what the overlay showed (averaged, with the scene described)
Hypothesis   what you thought was causing it, and why
Evidence     which tool confirmed or refuted it (screenshot / capture)
Change       the fix, one change at a time
Result       same scene, same measurement, before -> after
```

Things I noticed while wiring this up. These are good first investigations.
They are **not** fixed here, deliberately, so there is something to measure:

- **The render list is copied twice per frame.** `Renderer::drawFrame()` takes
  `std::vector<ResolvedRenderObject>` by value, and `recordCommandBuffer()`
  takes it by `const` value, which is also a copy. Each copy does one atomic
  `shared_ptr` increment per object. It's invisible at 5 objects. Load 5,000
  and compare `recordMs` before and after passing it by `const&`.
- **Every upload stalls the main thread.** `copyBuffer()`,
  `transitionImageLayout()` and friends each submit a one-shot command buffer
  and then `vkQueueWaitIdle`. A mesh pays that twice (VB + IB), and a texture
  pays it for the transition, the copy and the mips. `uploadMs` from P5b
  shows it directly. Batching all of one asset's copies into a single submit
  is the fix, and after that, a transfer queue.
- **Uniform buffers are mapped and unmapped every frame.**
  `Buffer::uploadData()` calls `vkMapMemory`/`vkUnmapMemory` per call.
  Persistent mapping is the standard fix. It's small, but it makes a clean
  Tracy before/after.
- **One `vkAllocateMemory` per buffer.** Watch "allocations n / max" as models
  load. The fix is sub-allocation (or VMA). Measure it through allocation
  count, not frame time.
- **Per-mesh vertex/index buffer binds.** Every mesh has its own buffers, so
  binds = draws. Packing meshes into one buffer and using
  `firstIndex`/`vertexOffset` is the step before indirect drawing.

## Known limits, not in scope

- **Three GPU scopes.** There is one render pass, so Frame / Scene / ImGui is
  all there is to split. Add scopes as passes appear (shadow, post, …).
  `MAX_SCOPES = 16` per frame.
- **Graphics queue only.** The pools and scopes assume the one graphics queue.
  A future transfer or compute queue needs its own pool, and on some
  hardware its timestamps are not comparable with the graphics queue's.
- **No calibrated timestamps.** GPU and CPU times are separate clocks, so
  the overlay cannot line them up on one timeline.
  `VK_EXT_calibrated_timestamps` (or Tracy's GPU zones, which use it) solves
  that if you ever need it.
- **No GPU memory budget.** `VK_EXT_memory_budget` would give actual VRAM use
  per heap, not just what this app allocated.
- **Images are not counted.** `Image` allocates its own memory and is not in
  `ResourceStats`. Give it the same counters as `Buffer` if textures start
  to matter.
