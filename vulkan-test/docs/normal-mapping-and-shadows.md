# Normal mapping and shadow mapping: guide and checklist

This step adds two features to the forward renderer:

- **Normal mapping.** A texture perturbs the surface normal per pixel, so flat
  geometry shades as if it had bumps, grooves and mortar lines.
- **Shadow mapping.** A depth-only pass renders the scene from the light. The
  main pass then asks, for every pixel, "can the light see this point?"

Neither one is much code. What makes them worth doing is what they force you
to understand: a second vertex attribute that has to be *derived* rather than
loaded, a second render pass whose output becomes the input of the next, an
image that changes layout twice per frame, a sampler that compares instead of
filtering, and a descriptor layout that now has to say which data changes per
frame and which per material.

Read the theory sections (Parts A, B and C) before writing any code. The
checklist at the end is short because the reasoning lives here, not in the
TODO comments.

Contents:

- [Where the renderer is today](#where-the-renderer-is-today)
- [Target flow](#target-flow)
- [Design rules](#design-rules)
- [Part A: normal mapping theory](#part-a-normal-mapping-theory)
- [Part B: shadow mapping theory](#part-b-shadow-mapping-theory)
- [Part C: what each Vulkan step tells the GPU](#part-c-what-each-vulkan-step-tells-the-gpu)
- [Checklist](#checklist) (with status)
- [Step details](#step-details)
- [Suggested order and checkpoints](#suggested-order-and-checkpoints)
- [Debugging and verifying](#debugging-and-verifying)
- [Known limits and where to go next](#known-limits-and-where-to-go-next)

---

## Where the renderer is today

Facts from the code that the rest of this guide depends on. Check them again
if anything has moved since.

| Thing | Today | Why it matters here |
|---|---|---|
| World axes | Z-up (`Camera::UP = {0,0,1}`) | The light's `lookAt` needs an up vector that is not parallel to the light direction. |
| Projection | `glm::perspective` with `GLM_FORCE_DEPTH_ZERO_TO_ONE`, then `proj[1][1] *= -1` | Depth is already 0..1 in NDC. The Y flip reverses triangle winding, which is why `frontFace = COUNTER_CLOCKWISE` works. The light projection has to do the same thing or culling inverts. |
| Vertex | `pos, color, normal, texCoord` at locations 0–3 (`GlmTypes.hpp`) | Tangents become location 4. `operator==` and `std::hash<Vertex>` drive the dedup in the loader. |
| Live load path | `AssetManager::loadObjCpu()` on a worker | Tangents are generated here. `Model::loadModel()` is a dead path; nothing calls it. |
| Normals | `loadObjCpu()` takes normals from the OBJ only. `generateSmoothNormals()` is only called in the dead path. | An OBJ with no `vn` lines arrives with zero normals. Tangent generation needs real normals, so step N0 fixes this. |
| Light | Point light: `L = normalize(lightPosition - worldPos)` in `shader.frag` | A point light casts shadows in all directions, which needs a cube map (six shadow maps). This step switches the shadowing light to a **directional** light. See [B2](#b2-light-types-and-their-projections). |
| Descriptor set 0 | Per frame: `binding 0` = `FrameUniforms` UBO (vertex + fragment) | The shadow map and light matrix go here: they change per frame and are the same for every object. |
| Descriptor set 1 | Per frame "material": `binding 0` = `MaterialUniform`, `binding 1` = base colour texture | The normal map goes here as `binding 2`. |
| Push constants | `model`, `normal` matrices, vertex stage only | The shadow pass needs `model` too, so its pipeline layout declares the same range. |
| Render passes | One. MSAA colour + depth (+ resolve), recreated on MSAA change by `resetRenderer()` | The shadow pass is a second render pass that is *not* tied to the swapchain or MSAA, so it must not live in `Swapchain` or `Pipeline`. |
| Textures | `Texture` always uses `VK_FORMAT_R8G8B8A8_SRGB` and `samples = context.getMsaaSamples()` | sRGB is wrong for a normal map (see [A4](#a4-storing-normals-in-a-texture)). The MSAA sample count on a sampled, mipmapped image is a real bug (step N0). |
| Culling | `buildRenderList()` drops objects outside the *camera* frustum | An object behind the camera can still cast a shadow into view. The shadow pass needs its own caster list. |
| Profiler | `GpuZone`s "Frame", "Scene", "ImGui" | Add a "Shadow" zone. It's the before/after number for every shadow setting. |
| Scene | Every loaded model is placed at `Transform{}` (the origin) | You need something to receive shadows and something to move. See [S0](#s0-test-scene). |

---

## Target flow

```
Load time (worker)
  AssetManager::loadObjCpu()
    OBJ -> vertices (pos, normal, uv)
    generateSmoothNormals() if the OBJ had none            N0
    generateTangents()      -> Vertex::tangent (xyz, w)    N1
  AssetManager::loadTextureAsync(path, ColorSpace::Linear) N3
    -> Texture in R8G8B8A8_UNORM, 1 sample, mipmapped

Per frame (main thread, CPU)
  Application::buildRenderList()      camera-culled list -> main pass
  Application::buildShadowCasters()   light-culled list  -> shadow pass   S5
  computeLightViewProjection(dir, sceneBounds)                            S4
    -> FrameUniforms::lightViewProjection
  Renderer::drawFrame()

Per frame (one command buffer, GPU)
  beginFrame (reset timestamp queries)
  GpuZone "Frame"
    GpuZone "Shadow"                                                       S6
      vkCmdBeginRenderPass(shadowPass)    shadow map: UNDEFINED -> DEPTH_ATTACHMENT
        bind shadow pipeline (vertex shader only, depth bias)
        set viewport/scissor = shadow map size
        for each caster: push model, draw
      vkCmdEndRenderPass                  shadow map: -> SHADER_READ_ONLY
                                          (+ dependency: depth writes visible
                                           to fragment shader reads)
    vkCmdBeginRenderPass(mainPass)
      GpuZone "Scene"
        bind main pipeline, set 0 (UBO + shadow map), set 1 (material, albedo, normal map)
        for each visible object: push model/normal, draw
          shader.vert: world pos, TBN, light-space pos                     N4, S7
          shader.frag: N from normal map, shadow factor via PCF            N5, S8
      GpuZone "ImGui"
    vkCmdEndRenderPass
  vkEndCommandBuffer
```

---

## Design rules

1. **Defaults must be invisible.** With no normal map loaded, the renderer
   binds a 1×1 "flat" normal map `(128, 128, 255)`, which decodes to
   `(0, 0, 1)` in tangent space, i.e. the unchanged vertex normal. With
   shadows disabled, the shadow factor is 1. After every step, a scene with
   neither feature in use must look exactly like it does today. That is how
   you know a step changed only what it meant to.
2. **One matrix, written once, read twice.** `lightViewProjection` is
   computed once per frame on the CPU and goes into the frame UBO. The shadow
   vertex shader uses it to *write* depth, and the main fragment shader uses
   the same value to *read* it back. If the two ever disagree, the shadows
   slide off their casters.
3. **Every pass gets a debug view.** Add a "debug view" mode to the frame UBO
   before anything else (step N2). Normals, tangents, shadow factor and
   light-space depth should all be one combo box away. Nearly every bug in
   this feature looks like "it's a bit dark" in the lit image, and is obvious
   in the right debug view.

---

## Part A: normal mapping theory

### A1. What the lighting equation actually needs

`shader.frag` computes diffuse as `max(dot(N, L), 0)` and specular from `N`,
`L` and `V`. All of the surface's shape that lighting can see goes through
`N`. Today `N` is the interpolated vertex normal, so a quad has exactly one
normal and shades flat, however detailed its texture is.

A normal map replaces `N` per pixel with a direction read from a texture. The
geometry does not change at all: silhouettes, depth and shadows stay exactly
as flat as before. Only the shading changes. That's why normal mapping is
cheap, and also why it falls apart at grazing angles.

### A2. Why tangent space

You could store world-space normals in the texture directly ("object-space"
or "world-space" normal maps). It works, but the texture is then tied to one
mesh in one orientation. Rotate the object, or reuse the texture on another
mesh, and every normal points the wrong way.

Tangent space describes a direction **relative to the surface**:

- **T** (tangent): the direction in which the texture's `u` increases,
  lying in the surface.
- **B** (bitangent): the direction in which `v` increases, also in the
  surface.
- **N** (normal): out of the surface.

A tangent-space normal `(0, 0, 1)` means "straight out of the surface,
whatever way the surface faces". `(0.3, 0, 0.95)` means "tilted a bit towards
+u". The same brick texture now works on a floor, a wall and a curved pillar,
because each surface supplies its own T, B, N.

The 3×3 matrix with columns T, B, N is the **TBN matrix**. It turns a
tangent-space direction into whatever space T, B, N are expressed in. Here
that's world space:

```
N_world = normalize( TBN * n_tangent ) = normalize( T*n.x + B*n.y + N*n.z )
```

### A3. Where T and B come from: the derivation

The normal comes with the mesh. T and B have to be **derived** from how the
UVs are laid out over the triangle. That is the only real maths in normal
mapping, so here it is in full.

Take a triangle with positions `p0, p1, p2` and UVs `uv0, uv1, uv2`. Define
the edges in both spaces:

```
E1 = p1 - p0          dUV1 = uv1 - uv0 = (du1, dv1)
E2 = p2 - p0          dUV2 = uv2 - uv0 = (du2, dv2)
```

T is the direction you move in 3D when `u` increases by 1. B is the direction
when `v` increases by 1. Any edge is some amount of u-movement plus some amount
of v-movement:

```
E1 = du1 * T + dv1 * B
E2 = du2 * T + dv2 * B
```

That's two vector equations in two unknown vectors. In matrix form:

```
[ E1 ]   [ du1  dv1 ] [ T ]
[ E2 ] = [ du2  dv2 ] [ B ]
```

Invert the 2×2:

```
r = 1 / (du1 * dv2 - du2 * dv1)

T = r * ( dv2 * E1 - dv1 * E2 )
B = r * ( du1 * E2 - du2 * E1 )
```

If the determinant `du1*dv2 - du2*dv1` is (nearly) zero, the triangle's UVs
are degenerate (collapsed to a line or a point) and there is no defined
tangent. Skip that triangle. Do **not** divide by zero and smear `inf`/`NaN`
across every vertex it touches.

#### Per vertex, not per triangle

Like `generateSmoothNormals()`, accumulate each triangle's (unnormalised) T
and B into its three vertices, then fix them up per vertex:

1. **Gram–Schmidt.** Make T exactly perpendicular to the vertex normal:
   `T = normalize(T - N * dot(N, T))`. The accumulated T is only roughly in
   the surface plane, and the TBN must be orthonormal for the inverse to be
   its transpose. It also has to be orthonormal for a unit tangent-space
   normal to stay unit length.
2. **Handedness.** Store B not as a vector but as a sign:
   `w = (dot(cross(N, T), B) < 0) ? -1 : +1`. In the shader,
   `B = cross(N, T) * w`. That saves three floats per vertex. It also handles
   **mirrored UVs** (artists often reuse one half of a texture for both sides
   of a symmetric model). There, B points the "wrong" way relative to N × T,
   and `w = -1` encodes that.

That's why the attribute is a `vec4`: `xyz` = T, `w` = handedness.

#### The V-flip in this loader

`loadObjCpu()` stores `v' = 1 - v`, because OBJ puts the UV origin at the
bottom left and stb loads images top row first. That flip is correct for
sampling, but it mirrors the UV space, which flips B. If you derive B from the
flipped `v'`, every normal map will look lit from the wrong side vertically:
grooves look like ridges.

Derive the tangent frame from the **file's** UVs. In the tangent generator,
use `dv = -(v'_1 - v'_0)`, i.e. negate the v-deltas. Or equivalently, flip
the sign of `w`. Then check it with the debug views (step N2). The step
detail for N1 repeats this.

#### Seams and dedup

The loader dedups vertices by `operator==` over all attributes. Tangents are
computed *after* dedup, so they don't take part in the key. That's fine in
practice: vertices on either side of a UV seam already have different UVs, so
they are already separate vertices with separate tangents. The one case it
gets wrong is a mirror seam where two triangles share position, UV *and*
normal but need opposite `w`. That's rare in OBJ test assets. The real fix
is MikkTSpace (see [Known limits](#known-limits-and-where-to-go-next)).

### A4. Storing normals in a texture

A unit vector has components in [-1, 1]. A UNORM texel holds [0, 1], so normal
maps store `n * 0.5 + 0.5`, and the shader decodes with
`n = texel * 2.0 - 1.0`. A flat normal `(0, 0, 1)` becomes `(0.5, 0.5, 1.0)`,
i.e. `(128, 128, 255)`. That's why every normal map is mostly light blue.

Three things to get right:

1. **UNORM, never sRGB.** `Texture` uses `VK_FORMAT_R8G8B8A8_SRGB` for
   colour textures. With that format the hardware converts every sample from
   sRGB to linear *before* the shader sees it, which is right for colours and
   wrong for anything that is data. A stored 0.5 comes back as ~0.21, so every
   normal tips sideways. Normal maps (and roughness, metalness, height, any
   data texture) must be `VK_FORMAT_R8G8B8A8_UNORM`.
2. **Green channel convention.** "OpenGL-style" maps (`+Y` = up in the
   image) and "DirectX-style" maps (`+Y` = down) differ only in the sign of
   green. ambientCG ships both as `*_NormalGL` and `*_NormalDX`, which makes
   a perfect test: the two should look identical once you flip green on one.
   Add a "flip green" checkbox so you can test both.
3. **Mipmaps shorten normals.** Averaging four unit vectors that point in
   different directions gives a vector shorter than 1. Always `normalize()`
   after decoding. (A short averaged normal also means "this pixel covers a
   bumpy area". Advanced renderers feed that into specular roughness, which is
   called Toksvig or specular anti-aliasing. Not needed here.)

### A5. Transforming T, B and N to world space

`shader.vert` transforms the normal with `object.normal` (the
inverse-transpose of the model matrix), which is right for normals. **T is
not a normal.** It's a direction along the surface, so it transforms with the
ordinary model matrix:

```glsl
vec3 T = normalize(mat3(object.model)  * inTangent.xyz);
vec3 N = normalize(mat3(object.normal) * inNormal);
T = normalize(T - N * dot(N, T));          // re-orthogonalise: model and normal matrix can disagree
vec3 B = cross(N, T) * inTangent.w;
```

Under uniform scale and rotation the two matrices agree up to scale, and you
couldn't tell the difference. Under non-uniform scale (stretch a cube along X)
they differ. Using the normal matrix for T then tips it out of the surface.
The re-orthogonalisation hides small errors, so test with a visibly stretched
object.

Pass T, B and N to the fragment shader as three `vec3`s. Interpolation
shortens them and bends them away from perpendicular, so normalise all three
again in the fragment shader before building the matrix.

### A6. World-space vs tangent-space lighting

There are two places to do the lighting:

- **World space (recommended here).** Bring the mapped normal into world
  space with the TBN, and keep `L`, `V` and the shadow lookup in world space
  as they are now. One extra `mat3 * vec3` per pixel.
- **Tangent space.** Transform `L` and `V` *into* tangent space in the vertex
  shader (multiply by the TBN's transpose), and use the texel normal
  directly. That saves the per-pixel matrix multiply and is the classic
  approach in older tutorials. But everything else in the shader (shadows,
  future point lights, reflections) is world space, so you would end up with
  two spaces in one shader.

Use world space. The cost is negligible on any desktop GPU, and debugging is
much easier when every vector in the shader is in the same space.

---

## Part B: shadow mapping theory

### B1. The idea in one paragraph

A point is in shadow if something sits between it and the light. Testing that
directly means a ray cast per pixel. Shadow mapping instead renders the scene
**from the light's point of view** into a depth buffer: for every direction
the light shines in, the depth of the first surface hit. Then, when shading a
pixel in the main pass, transform its world position into the light's view
and compare its depth there with the depth stored in the map. If the stored
depth is smaller, something closer to the light was hit first, so the pixel
is in shadow.

That is two passes per frame, and the second pass reads the first pass's
output. Most of the Vulkan work (Part C) follows from that dependency.

### B2. Light types and their projections

The shadow pass is just "render with a different camera". Which camera
depends on the light:

| Light | Rays are… | Shadow camera | Shadow maps |
|---|---|---|---|
| Directional (sun) | parallel | orthographic | 1 (more with cascades) |
| Spot | from a point, inside a cone | perspective, FOV = cone angle | 1 |
| Point | from a point, in every direction | 6 perspective views, 90° each | 6 (a cube map) |

Today's light is a point light. Point-light shadows need a cube map, six
renders per frame and a different sampler type. That's a good *second* shadow
project, not a first.

So this step adds a **directional light** and makes it the shadow caster:

- `LightingSettings` gets a `lightDirection`. Store the direction **toward
  the light** (from the surface to the sun), so the shader's `L` is just
  `normalize(ubo.lightDirection)` with no sign flip.
- The diffuse and specular code uses that `L`. Shading from a point light
  with shadows from a directional light would look obviously wrong, because
  the shadows would not line up with the lit sides.
- In the UI, two sliders (azimuth around Z, elevation above the XY plane)
  are easier to control than a raw vector, and they can't produce a zero
  vector.

You can keep the point light code behind the `specularModel`-style switch if
you like. The shadow factor then only applies in directional mode.

### B3. Building the light's view and projection

**View.** A directional light has no position, so invent one: stand back from
the scene's centre along the light direction and look at the centre.

```
center = sceneBounds.center()
radius = length(sceneBounds.extent())          // half-diagonal (Aabb::extent is a half-extent)
eye    = center + dirToLight * (radius + margin)
up     = (abs(dot(dirToLight, Z)) > 0.99) ? Y : Z
view   = glm::lookAt(eye, center, up)
```

The `up` swap matters in this Z-up world. When the sun is straight overhead,
`dirToLight` is parallel to Z, and `lookAt` with a parallel up vector
produces NaNs. The symptom is that the shadow map is all one value exactly at
noon.

**Projection.** For a directional light the frustum is a box. The box has to
contain every **caster**, not just everything visible. A tree just outside
the view still throws its shadow into it. The simplest correct fit is:

1. Take the world AABB of all shadow casters. `transformAabb()` already gives
   per-object world bounds.
2. Transform its 8 corners by `view`, and take the min/max in light view
   space.
3. `glm::ortho(minX, maxX, minY, maxY, -maxZ, -minZ)`. The light looks down
   its −Z, so near/far are the *negated* Z range. Get this wrong and
   everything is clipped away: the shadow map is cleared to 1.0 and nothing
   is in shadow. Pad near and far a little.
4. `proj[1][1] *= -1`, same as the camera (see B4).

This is **scene-fitted**: one shadow map covers the whole scene. It's simple
and stable, and wastes resolution when the scene is big and the camera is
looking at a small part of it. The serious fix for that is cascades (see
[Known limits](#known-limits-and-where-to-go-next)).

**Texel density** is the number to keep in mind: the world-space size of one
shadow-map texel is roughly `(maxX - minX) / shadowMapSize`. A 20 m scene at
2048² gives ~1 cm texels. A 200 m scene gives 10 cm texels and blocky shadows.
Every shadow quality trade-off is about that ratio.

### B4. From world position to a shadow-map lookup

In the main pass, for each fragment:

```glsl
vec4 lightClip = ubo.lightViewProjection * vec4(worldPos, 1.0);
vec3 lightNdc  = lightClip.xyz / lightClip.w;   // w == 1 for ortho, keep the divide for spot lights later
vec2 uv        = lightNdc.xy * 0.5 + 0.5;
float depth    = lightNdc.z;                     // already 0..1
```

Three Vulkan-specific facts are hiding in those lines:

- **Depth is not remapped.** With `GLM_FORCE_DEPTH_ZERO_TO_ONE`, NDC z is
  already in [0, 1]. Every OpenGL tutorial writes `z * 0.5 + 0.5`. Copy that
  and all your depths are compressed into [0.5, 1], and the comparisons
  quietly go wrong.
- **XY needs no flip.** NDC y = −1 is the *top* row of a Vulkan framebuffer,
  and texture v = 0 is the top row of an image. The shadow pass *wrote* using
  this exact matrix, and the lookup *reads* with it, so `* 0.5 + 0.5` maps
  each fragment to the texel it was written to, whatever the Y flip does.
- **The Y flip still matters, for winding.** Flipping Y mirrors the image, which
  turns counter-clockwise triangles clockwise. The camera does
  `proj[1][1] *= -1` and the pipeline uses `frontFace =
  COUNTER_CLOCKWISE`, and the two cancel out. Do the same in the light
  projection and the shadow pipeline can use the same cull settings.
  Leave it out and the shadow pass culls front faces instead of back faces,
  which "almost works" (see B5) and then confuses you later.

Anything with `uv` outside [0, 1] or `depth > 1` is outside the light's box:
treat it as lit. The sampler's border colour can do that for you (see C6).

### B5. Shadow acne, bias and peter-panning

The first time it runs, the lit side of every surface is covered in stripes
or moiré. This is **shadow acne**. It is caused by two things:

1. **Discrete texels.** Each shadow-map texel stores one depth, sampled at
   its centre, but it covers a patch of the surface. On a surface sloped
   relative to the light, half the fragments in that patch are a little
   farther than the stored depth, so they shadow themselves.
2. **Precision.** Depth quantisation does the same thing at a smaller scale.

The surface is shadowing itself. The fixes all push the comparison a little
in the "lit" direction:

- **Constant depth bias.** Subtract a small constant from the fragment's
  depth before comparing. One number, too small for steep surfaces, too
  large for flat ones.
- **Slope-scaled depth bias.** Let the rasteriser add a bias proportional to
  the surface's depth slope *while writing the shadow map*. In Vulkan that's
  `depthBiasEnable`, `depthBiasConstantFactor` and `depthBiasSlopeFactor` in
  the shadow pipeline's rasterisation state. Make it dynamic
  (`VK_DYNAMIC_STATE_DEPTH_BIAS` + `vkCmdSetDepthBias`) so ImGui sliders can
  tune it live. Typical starting values: constant 1.25, slope 1.75.
- **Normal offset.** In the main pass, before transforming into light space,
  move the world position a little along the *geometric* normal:
  `worldPos + N_geom * texelWorldSize * k`, with `k` around 1–2. This scales
  with texel size, which is exactly what causes acne. It needs the
  geometric normal: use the vertex normal, not the normal-mapped one.

Too much bias causes the opposite artefact, **peter-panning**: the shadow
detaches from the base of its caster, and objects seem to float. Each knob
trades acne for peter-panning. With all three on sliders, you can find the
point where both are gone, and the profiler shows you that none of them cost
anything.

An old trick is to render **back faces** into the shadow map
(`cullMode = FRONT`), so the stored depth is the far side of the object and the
lit front side can't self-shadow. It works only for closed, solid meshes.
`viking_room.obj` is a room with open walls, so it doesn't apply cleanly. Try
it once to see why.

### B6. Filtering: PCF

A single comparison per pixel gives a hard, aliased edge with visible texel
stair-steps. The natural fix seems to be bilinear filtering of the shadow map,
but **averaging depths is meaningless**: the average of a near occluder's
depth and the far floor's depth is a depth where nothing exists, and comparing
against it is just as binary.

**Percentage-closer filtering** (PCF) swaps the order: compare first, then
average. Take N comparisons around the lookup point and average the 0/1
results. The output is the fraction of nearby samples that are lit, which
gives a soft edge.

```glsl
float shadow = 0.0;
vec2 texel = 1.0 / vec2(textureSize(shadowMap, 0));
for (int y = -1; y <= 1; ++y)
    for (int x = -1; x <= 1; ++x)
        shadow += texture(shadowMap, vec3(uv + vec2(x, y) * texel, depth - bias));
shadow /= 9.0;
```

Vulkan gives you part of this for free. With a **comparison sampler**
(`compareEnable = VK_TRUE`) and `sampler2DShadow` in GLSL, `texture()`
returns the comparison result instead of the depth. With
`magFilter/minFilter = LINEAR`, the hardware does four comparisons and
bilinearly blends the four 0/1 results: a 2×2 PCF in one instruction. A 3×3
loop of those taps covers a 4×4 texel footprint with smooth weights. Start
with one hardware tap, then 3×3, and compare them in the GPU "Scene" scope.
(Linear filtering on a depth format with compare needs
`VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT`. `D32_SFLOAT` has it on
every desktop GPU, but check.)

Kernel size is the softness knob, and it's a fixed-width blur. Real
penumbrae get wider with distance from the occluder. PCSS does that
(see Known limits).

### B7. What the shadow factor multiplies

Shadow blocks *direct* light only:

```glsl
color = ambient + shadow * (diffuse + specular);
```

Multiplying the ambient term too makes shadowed areas pitch black. Ambient
light is light that has bounced around, and an occluder doesn't block it.

---

## Part C: what each Vulkan step tells the GPU

Each heading below is a Vulkan object or command you'll add. For each one:
what it means to the driver, and why this feature needs it.

### C1. A depth image you can sample

```
VkImageCreateInfo
  format  = VK_FORMAT_D32_SFLOAT
  usage   = DEPTH_STENCIL_ATTACHMENT_BIT | SAMPLED_BIT
  samples = 1, mipLevels = 1, extent = 2048 x 2048
VkImageViewCreateInfo
  aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT
```

- **`usage` is a promise.** The driver picks memory layout and compression
  from it. Depth attachments are often stored compressed (in "tiles" with
  per-tile metadata). Adding `SAMPLED_BIT` tells the driver a shader will
  read this image as a texture, so it must use a layout the texture units
  understand, or decompress at the right time. Forget the flag and binding it
  to a descriptor is a validation error.
- **Pick the format yourself.** `findDepthFormat()` may return
  `D32_SFLOAT_S8_UINT`. A combined depth/stencil image can only be sampled
  through a view of *one* aspect, and stencil is wasted memory here. Search
  for a format with `DEPTH_STENCIL_ATTACHMENT_BIT | SAMPLED_IMAGE_BIT` (and
  ideally `SAMPLED_IMAGE_FILTER_LINEAR_BIT`), preferring `D32_SFLOAT`, then
  `D16_UNORM`.
- **Samples = 1, always.** The shadow pass has nothing to do with MSAA.
  That's also why this image lives outside `Swapchain`: changing the MSAA
  combo box must not touch it.
- **`Image` is not counted** in `ResourceStats`. At 2048² × 4 bytes =
  16 MiB it will be the biggest single allocation in the app. A good reason
  to finally give `Image` the same counters as `Buffer`.

### C2. Image layouts

An image layout is how the texels are arranged in memory *right now*, for a
particular use. `DEPTH_STENCIL_ATTACHMENT_OPTIMAL` may be compressed tiles
that only the depth unit understands. `SHADER_READ_ONLY_OPTIMAL` must be
something the texture sampler can read. A **layout transition** is the GPU
converting between them, which may mean real work, such as decompressing.

The shadow map goes through this cycle every frame:

```
UNDEFINED  --(shadow pass begins)-->  DEPTH_STENCIL_ATTACHMENT_OPTIMAL
           --(shadow pass ends)---->  SHADER_READ_ONLY_OPTIMAL
           --(main pass samples it)
           --(next frame: UNDEFINED again)
```

`UNDEFINED` as the starting layout means "I don't care what's in it". That's
true, because the pass clears it, and it lets the driver skip preserving old
contents. You don't need a manual `vkCmdPipelineBarrier` for this. The
render pass does both transitions via its `initialLayout`/`finalLayout`, which
is cleaner and lets the driver merge them with the clear and the store.

`SHADER_READ_ONLY_OPTIMAL` is valid for a depth image in Vulkan 1.0. The
alternative `DEPTH_STENCIL_READ_ONLY_OPTIMAL` also works, and lets you use the
image as a read-only depth attachment at the same time. Pick one, and use the
**same** value as the descriptor's `imageLayout`. A mismatch is a validation
error, and on some drivers it reads garbage.

### C3. The shadow render pass, and its two dependencies

```
attachment 0: the shadow depth image
  loadOp  = CLEAR          start from 1.0 (far)
  storeOp = STORE          we need the result after the pass. This is the whole point.
  initialLayout = UNDEFINED
  finalLayout   = SHADER_READ_ONLY_OPTIMAL
subpass 0: depth attachment only, colorAttachmentCount = 0
```

Compare that with the main pass, whose depth `storeOp` is `DONT_CARE`. Its
depth is thrown away after the pass. The shadow pass's depth *is* the output.
`DONT_CARE` here would hand the main pass an undefined image, and on tiled
GPUs that really is garbage.

The **subpass dependencies** are the synchronisation, and they are the most
important lines in this feature. The GPU runs commands in pipelined,
overlapping fashion. Without a dependency, nothing stops the main pass's
fragment shader from reading the shadow map before the shadow pass has
finished writing it. That's a read-after-write (RAW) hazard.

```
dependency A: VK_SUBPASS_EXTERNAL -> 0    "before I write, everyone earlier is done reading"
  srcStageMask  = FRAGMENT_SHADER_BIT           last frame's main pass sampled this image here
  srcAccessMask = 0                             (reads have nothing to flush)
  dstStageMask  = EARLY_FRAGMENT_TESTS_BIT | LATE_FRAGMENT_TESTS_BIT   where depth is written
  dstAccessMask = DEPTH_STENCIL_ATTACHMENT_WRITE_BIT

dependency B: 0 -> VK_SUBPASS_EXTERNAL    "after I write, make it visible to shader reads"
  srcStageMask  = LATE_FRAGMENT_TESTS_BIT       depth writes are final here
  srcAccessMask = DEPTH_STENCIL_ATTACHMENT_WRITE_BIT
  dstStageMask  = FRAGMENT_SHADER_BIT           the main pass samples here
  dstAccessMask = SHADER_READ_BIT
```

The fields mean:

- **Stages** (`srcStageMask` → `dstStageMask`) are an *execution* dependency:
  work in the destination stages, after this point, cannot start until work in
  the source stages, before this point, is done.
- **Access masks** are a *memory* dependency. `srcAccessMask` says which
  writes must be flushed out of caches. `dstAccessMask` says which caches
  must be invalidated before reading. A write that wasn't made available, or
  a read through a stale cache, both show up as torn or one-frame-late
  shadows.
- **Dependency A** protects against write-after-read (WAR) across frames.
  There is only one shadow map, but `MAX_FRAMES_IN_FLIGHT = 2`, and frame
  N+1's shadow pass must not overwrite the map while frame N's main pass is
  still sampling it. External dependencies cover *every* command submitted
  earlier on the same queue, which includes the previous frame's commands.
- **Dependency B** is the RAW dependency within the frame: write, then make
  visible, then read.

**One map, or one per frame in flight?** With one map, dependency A
serialises frames slightly: frame N+1's shadow pass waits for frame N's main
pass. With one map per frame slot (put it in the per-frame set 0, where it
fits naturally), the two frames can overlap, at 2× the memory. Start with one.
The dependencies are the lesson. If the GPU "Shadow" scope shows a stall
later, splitting it is a contained change.

### C4. Framebuffer

A framebuffer binds actual image views to the render pass's attachment
slots. The shadow framebuffer holds the one depth view, at the shadow map's
size, so it is created once. It is not one per swapchain image, and it is not
recreated on resize. That independence from the swapchain is why it belongs
in its own `ShadowMap` class.

### C5. The depth-only pipeline

```
stages:        vertex only. No fragment shader.
vertex input:  binding 0 stride sizeof(Vertex), only location 0 (position)
rasterizer:    cullMode BACK, frontFace COUNTER_CLOCKWISE, depthBiasEnable TRUE
dynamic:       VIEWPORT, SCISSOR, DEPTH_BIAS
multisample:   1 sample
depth/stencil: test ON, write ON, compareOp LESS (or LESS_OR_EQUAL)
color blend:   attachmentCount 0
layout:        set 0 = frame layout, push constant range = ObjectPushConstants
```

- **No fragment shader** is legal when there are no colour attachments. The
  rasteriser still writes depth. That makes the shadow pass about as cheap as
  a draw can be: the depth units run, and no per-pixel shader code does.
- **Only the position attribute.** The vertex buffer is the same one the
  main pass uses, with the same stride. You just describe less of it. Unused
  attributes cost nothing.
- **Own pipeline layout, compatible set 0.** Descriptor sets bound with one
  pipeline layout stay valid under another layout as long as the set layouts
  match up to that set index ("pipeline layout compatibility"). The shadow
  layout uses the same frame set layout at set 0, so the frame set can be
  bound once per pass with no surprises. It doesn't use set 1 at all.
- **Viewport and scissor.** The main pass sets a letterboxed viewport for the
  swapchain. The shadow pass must set its own, full 2048² viewport, because
  dynamic state is per command buffer and does not reset between passes. A
  shadow map with only the middle 1280×720 rendered is this bug.
- The pipeline does not depend on the swapchain or on MSAA, so it is
  created once, not in `resetRenderer()`.

`shadow.vert` is a few lines:

```glsl
layout(push_constant) uniform ObjectPushConstants { mat4 model; mat4 normal; } object;
layout(set = 0, binding = 0) uniform FrameUniforms { ... mat4 lightViewProjection; ... } ubo;
layout(location = 0) in vec3 inPosition;
void main() { gl_Position = ubo.lightViewProjection * object.model * vec4(inPosition, 1.0); }
```

The UBO block must match `FrameUniforms`' layout **exactly**, field for
field, because it's the same buffer. Put the shared block in one
`#include`able file (glslc supports `#include` with
`#extension GL_GOOGLE_include_directive : require`). Otherwise
`shader.vert`, `shader.frag` and `shadow.vert` will drift apart.

### C6. The comparison sampler

```
magFilter/minFilter = LINEAR             hardware 2x2 PCF
mipmapMode          = NEAREST, maxLod = 0
addressModeU/V      = CLAMP_TO_BORDER
borderColor         = FLOAT_OPAQUE_WHITE   depth 1.0 = "far" = lit outside the map
compareEnable       = VK_TRUE
compareOp           = LESS_OR_EQUAL
anisotropyEnable    = VK_FALSE
```

With `compareEnable`, a `sampler2DShadow` lookup
`texture(shadowMap, vec3(uv, ref))` returns `(ref compareOp stored) ? 1 : 0`
for each tap. Here that's "is my depth ≤ the closest depth the light saw?",
which is 1 for lit, so the result is the shadow factor directly. Swap to
`GREATER` and you have inverted shadows, a quick way to prove the sampler is
the one in use.

`CLAMP_TO_BORDER` with white handles "outside the light's box" with no shader
branch for `uv`. You still need the `depth > 1.0` check for points beyond the
far plane.

This sampler is separate from the shared texture sampler. That one has
anisotropy and `REPEAT`, both wrong here.

### C7. Descriptor layout: what changes how often

Vulkan's descriptor sets are organised by **update frequency**, and that's
the rule for deciding where new bindings go:

| Set | Changes | Today | Adds |
|---|---|---|---|
| 0, frame | once per frame | UBO | `binding 1`: shadow map (`COMBINED_IMAGE_SAMPLER`, fragment stage). UBO gains `lightViewProjection`, `lightDirection`, shadow params, debug view. |
| 1, material | per material (today: once, globally) | material UBO, albedo | `binding 2`: normal map (`COMBINED_IMAGE_SAMPLER`, fragment stage). Material UBO's reserved `z/w` become `normalStrength` and flags (enable, flip green). |
| push constants | per draw | model, normal | nothing |

Concretely, `DescriptorManager` has to change in three places. The **set
layouts** get the new bindings. The **pool sizes** must grow:
`COMBINED_IMAGE_SAMPLER` count = `framesInFlight` (shadow) +
`materialSetCount * 2` (albedo + normal). Under-sizing the pool fails
allocation only at runtime, and on some drivers only when the pool is nearly
full. The **writes** get the new descriptors. The shadow map's write happens
once, after the `ShadowMap` exists, because the image and sampler never
change.

The normal map follows the existing texture's rules:
`refreshMaterialTexture()` rebinds one frame slot at a time behind that slot's
fence. Generalise it to rebind both textures, rather than copying the
function.

### C8. The frame's command buffer, annotated

```
vkBeginCommandBuffer
  GpuProfiler::beginFrame            reset timestamp queries (must be outside any render pass)
  GpuZone "Frame" {
    GpuZone "Shadow" {
      vkCmdBeginRenderPass(shadow)   layout UNDEFINED -> DEPTH_ATTACHMENT, clear to 1.0
      vkCmdBindPipeline(shadow)
      vkCmdSetViewport/Scissor       2048 x 2048
      vkCmdSetDepthBias              from the UI sliders
      vkCmdBindDescriptorSets        set 0 only (for lightViewProjection)
      per caster: vkCmdPushConstants(model), bind VB/IB, vkCmdDrawIndexed
      vkCmdEndRenderPass             STORE, layout -> SHADER_READ_ONLY, dependency B
    }
    vkCmdBeginRenderPass(main)       as today
      GpuZone "Scene" { bind main pipeline, sets 0+1, draw visible objects }
      GpuZone "ImGui" { ... }
    vkCmdEndRenderPass
  }
vkEndCommandBuffer
```

`GpuZone` labels must open and close on the same side of a render-pass
boundary. "Shadow" wraps a whole render pass, from outside, so it's legal.
The "Frame" zone moves from wrapping only the main pass to wrapping both.

---

## Checklist

**Status:** the skeleton is in place and the project builds and runs exactly
as before. `src/renderer/ShadowMap.{hpp,cpp}` exists with every `create*`
stubbed, and nothing constructs it yet (that's S6).
`assets/shaders/shadow.vert` compiles to `shadow_vert.spv` but nothing loads
it. Every other site is a `TODO(N…)`/`TODO(S…)` comment pointing back to the
section of this doc that explains it.

`grep -rn "TODO(N\|TODO(S" src/ assets/shaders CMakeLists.txt` lists every site.
`N` = normal mapping, `S` = shadows.

| # | Where | What |
|---|-------|------|
| N0a | `src/renderer/Texture.cpp` | sampled textures use 1 sample, never the MSAA count (bug fix) |
| N0b | `src/scene/AssetManager.cpp` `loadObjCpu()` | generate smooth normals when the OBJ has none |
| N1a | `src/renderer/GlmTypes.hpp` `Vertex` | `glm::vec4 tangent`, attribute at location 4, `==` and hash |
| N1b | `src/scene/AssetManager.cpp` | `generateTangents()`: accumulate, Gram–Schmidt, handedness |
| N2 | `GlmTypes.hpp`, `shader.frag`, `Application.hpp` | debug view mode in the frame UBO + combo box |
| N3a | `src/renderer/Texture.{hpp,cpp}` | colour space parameter: `SRGB` vs `UNORM` |
| N3b | `src/scene/AssetManager.{hpp,cpp}` | `loadTextureAsync(path, colorSpace)`, dedup key includes it |
| N3c | `src/renderer/Renderer.{hpp,cpp}` | flat 1×1 default normal map, `setNormalMap()`, generalised rebind |
| N3d | `src/core/Application.hpp` | "Load Normal Map" button, `publishNormalMap()` |
| N4a | `src/renderer/Descriptor.cpp` | material layout `binding 2`, pool sizes, `updateMaterialSet()` |
| N4b | `assets/shaders/shader.vert` | `inTangent`, build T/B/N in world space |
| N5 | `assets/shaders/shader.frag` | sample, decode, TBN, strength, flip green |
| N6 | `GlmTypes.hpp` `Material`, `Application.hpp` | `normalStrength`, enable, flip-green controls |
| S0 | `assets/models/`, `Application.hpp` | ground plane asset; per-object transform UI |
| S1 | `src/scene/LightingSettings.hpp`, `shader.frag` | directional light (`lightDirection`), azimuth/elevation UI |
| S2 | `src/renderer/ShadowMap.{hpp,cpp}` | depth image + view, format choice, comparison sampler |
| S3a | `ShadowMap.cpp` | shadow render pass with both dependencies, framebuffer |
| S3b | `ShadowMap.cpp`, `assets/shaders/shadow.vert`, `CMakeLists.txt` | depth-only pipeline and shader |
| S4 | `src/scene/` new helper | `computeLightViewProjection(dirToLight, casterBounds)` |
| S5 | `src/core/Application.cpp` | `buildShadowCasters()`: all ready objects, culled against the light frustum |
| S6 | `src/renderer/Renderer.{hpp,cpp}` | own a `ShadowMap`, record the shadow pass, "Shadow" zone, shadow draw counters |
| S7 | `src/renderer/Descriptor.cpp`, `GlmTypes.hpp`, `shader.vert` | frame set `binding 1`, UBO fields, light-space position |
| S8a | `assets/shaders/shader.frag` | single hard-shadow compare, shadow factor on direct light only |
| S8b | `shader.frag`, UBO | bias: rasteriser depth bias + normal offset, UI sliders |
| S8c | `shader.frag`, UBO | PCF kernel size 1 / 3×3 / 5×5 selectable |
| S9 | `src/core/Application.hpp` | shadow UI: enable, map size, bias sliders, PCF, debug views |

---

## Step details

### N0. Fix what normal mapping would otherwise trip over

**N0a, texture sample count.** `Texture` creates its image with
`context.getMsaaSamples()`. A sampled texture is never multisampled, and a
multisampled image may not have more than one mip level. It works today only while MSAA is
at 1×. Switch MSAA to 4× and load a texture, and validation reports it. Pass
`VK_SAMPLE_COUNT_1_BIT`. Fix this first, because the normal map will be the
second texture through this code.

**N0b, normals for OBJs without them.** `loadObjCpu()` leaves the normal
zeroed when an index has no `normal_index`. Tangent generation projects T
onto the plane perpendicular to N, and with `N = 0` that does nothing useful.
Track whether any face had normals, and if not, run the same area-weighted
accumulation as `Model::generateSmoothNormals()`. Move it to a free function
both paths can call, since the dead path in `Model.cpp` has the only copy.

*Done when:* an OBJ exported without normals shades smoothly, and 4× MSAA plus
a texture load gives no validation message.

### N1. Tangents

**N1a.** Add `glm::vec4 tangent{0.0f}` to `Vertex`, attribute location 4,
format `VK_FORMAT_R32G32B32A32_SFLOAT`. `getAttributeDescriptions()` returns
a `std::array` whose size is in its type, so the 4 becomes 5, in
`Pipeline.hpp` too. Add `tangent` to `operator==` and the hash for
consistency, even though it's still zero when dedup runs.

**N1b.** `generateTangents(vertices, indices)` in `AssetManager.cpp`, called
per mesh after dedup (and after N0b). Use [A3](#a3-where-t-and-b-come-from-the-derivation):

1. Two scratch arrays `tan` and `bitan`, one `glm::vec3` per vertex, zeroed.
2. Per triangle: edges, UV deltas (**negate the v-deltas**, see the V-flip
   section), determinant. Skip if `abs(det) < 1e-8`. Accumulate unnormalised
   T into `tan[i0..i2]` and B into `bitan[i0..i2]`.
3. Per vertex: Gram–Schmidt against `normal`. If the result is zero length
   (no UVs, or every adjacent triangle was degenerate), pick *any* vector
   perpendicular to N, e.g. `normalize(cross(N, abs(N.z) < 0.9 ? Z : X))`. A
   zero tangent turns into `NaN` in the shader's `normalize`, and NaN pixels
   are black or flicker.
4. `w = dot(cross(N, T), bitan[i]) < 0 ? -1 : 1`.

The shader doesn't read the attribute yet, so the image must not change.

*Done when:* the app renders identically, and the tangent debug view (N2)
shows smooth colour across each surface, changing only at UV seams.

### N2. Debug views

Add `int debugView` to `FrameUniforms` (and every GLSL copy of the block),
with a combo box in the Renderer Settings window. In `shader.frag`, right
before the final `outColor`, branch on it:

| Mode | Output | What it shows |
|---|---|---|
| 0 | lit (normal) | |
| 1 | `N * 0.5 + 0.5` (vertex normal) | mesh normals; a floor facing +Z is blue |
| 2 | `T * 0.5 + 0.5` | tangents; should follow the texture's u direction |
| 3 | `w > 0 ? green : red` | handedness; mostly one colour, mirrored halves the other |
| 4 | mapped normal `* 0.5 + 0.5` | normal map after the TBN |
| 5 | shadow factor as grey | the shadow mask alone, without lighting |
| 6 | light-space depth, and `uv` as red/green | whether the projection covers the scene |

Add each mode when its data exists. Keep the branch in. A uniform branch on a
UBO value is effectively free, and you will want these again for every
future feature.

### N3. Loading a normal map

**N3a.** Give `Texture` a colour-space parameter (an enum, so call sites read
as `ColorSpace::Linear`, not `false`), mapping to `R8G8B8A8_SRGB` or
`R8G8B8A8_UNORM`. `generateMipmaps()` blits with linear filtering, so check
that the UNORM format supports
`VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT` too. It does everywhere
in practice, but the check is one line.

**N3b.** Thread it through `loadTextureAsync()` → `decodeTextureCpu()` stays
the same (stb doesn't care) → `TextureLoadSuccess` carries it →
`processGpuUploads()` passes it to `Texture`. The dedup key in
`m_texturePaths` is the path today. Make it path + colour space: the same file
loaded once as albedo and once as a normal map are two different GPU images.

**N3c.** In `Renderer`, mirror the albedo texture exactly:
`createDefaultNormalMap()` (1×1, `{128, 128, 255, 255}`, UNORM),
`m_pendingNormalMap`, a per-frame `m_frameNormalMaps` array, and
`setNormalMap()`. Change `refreshMaterialTexture()` to compare *both*
textures against what the frame's set references, and rewrite the set if
either differs.

**N3d.** A "Load Normal Map" button next to "Load Texture", and a
`publishNormalMap()` alongside `publishTexture()`. Same polling shape.

*Done when:* loading a normal map changes nothing yet (the shader ignores it),
and the "Assets" table in the profiler shows it loaded.

### N4. Bind it and build the TBN

**N4a.** Material set layout: `binding 2`, `COMBINED_IMAGE_SAMPLER`,
fragment stage. Pool: double the image-sampler count for materials.
`updateMaterialSet()`: a third write. The shared texture sampler is fine for
normal maps, since `REPEAT` and anisotropy are both wanted here.

**N4b.** In `shader.vert`, `layout(location = 4) in vec4 inTangent;`. Compute
world T, N and B as in [A5](#a5-transforming-t-b-and-n-to-world-space).
Output them at free locations. Locations 0–9 are taken, and each `vec3` uses
one. That's a lot of varyings for values that are constant per frame:
`fragLightPosition`, `fragLightColor`, `fragCameraPosition`, etc. are UBO
values copied through the vertex shader. The fragment shader can read the
UBO directly (the frame layout already has `FRAGMENT_BIT`). Remove those
pass-throughs here. It frees locations, and it's less interpolation work.

### N5. Use the normal map

```glsl
vec3 Ngeom = normalize(fragWorldNormal);
vec3 T = normalize(fragWorldTangent);
vec3 B = normalize(fragWorldBitangent);
vec3 nTs = texture(normalMap, fragTexCoord).xyz * 2.0 - 1.0;
if (flipGreen) nTs.y = -nTs.y;
nTs.xy *= normalStrength;                 // 0 = flat, 1 = as authored
vec3 N = normalize(mat3(T, B, Ngeom) * nTs);
```

Use `N` for diffuse and specular. Keep `Ngeom` for the shadow normal offset
(S8b) and for the `dot(Ngeom, L) <= 0` back-face check. A mapped normal can
point towards the light on a surface that faces away from it, and the
geometric check stops back faces from catching highlights.

`normalStrength` scaling xy before normalising is a cheap, well-behaved
"bumpiness" slider. At 0 it reduces exactly to today's shading, which is the
check for design rule 1.

*Done when:* the flat default map gives a pixel-identical image, a brick map
on the ground plane shows mortar grooves that respond to the light direction,
and the GL and DX variants of the same map look the same when "flip green"
is set on one.

### N6. Material controls

`MaterialUniform::parameters.z` = `normalStrength`, `.w` = flags packed as
bits (1 = normal mapping on, 2 = flip green). Or add a fourth `vec4`, which
is clearer. The struct is already `alignas(16)` per member, which is
`std140`-safe. Sliders and checkboxes in "Material Settings".

---

### S0. Test scene

Shadows need a receiver and a caster that you can move apart.

- **Ground plane.** Add `assets/models/plane.obj`: a 4-vertex, 2-triangle
  quad in the XY plane (Z-up), about 10×10 units, normals `+Z`, UVs from 0 to
  4 so a tiling texture repeats. Write it by hand. It's 12 lines. It's also
  the ideal normal-map test surface, because flat geometry hides nothing.
- **Per-object transforms.** Every load is placed at `Transform{}`. Add a
  list of scene objects with position/rotation/scale drag widgets. Without
  it, everything sits at the origin inside everything else, and you can't
  tell a correct shadow from an incorrect one.

### S1. Directional light

Per [B2](#b2-light-types-and-their-projections). `LightingSettings`:
`float azimuthDeg`, `float elevationDeg`, and a helper that turns them into
`dirToLight`:

```
dir = (cos(el) * cos(az), cos(el) * sin(az), sin(el))   // Z-up
```

Clamp elevation to (0°, 90°]. A sun below the horizon lights the underside of
the ground plane and casts a shadow map of nothing. `FrameUniforms` gets
`alignas(16) glm::vec3 lightDirection`. `shader.frag` uses it as `L`.

*Done when:* the scene shades from a direction and moving the sliders swings
the lit side around. No shadows yet.

### S2. The shadow map image and sampler

New class `ShadowMap` (`src/renderer/ShadowMap.{hpp,cpp}`, skeleton in
place). It owns everything the shadow pass needs: image, view, sampler,
render pass, framebuffer, pipeline and layout. That keeps it out of
`Swapchain` and `Pipeline`, which are rebuilt on resize and MSAA changes.

Image and view per [C1](#c1-a-depth-image-you-can-sample), sampler per
[C6](#c6-the-comparison-sampler). Resolution as a constructor parameter,
default 2048. Changing it in the UI means `waitIdle`, destroy, recreate and
rewrite the frame descriptors, which is the same shape as `resetRenderer()`.

### S3. The shadow render pass and pipeline

**S3a.** Render pass and framebuffer per [C3](#c3-the-shadow-render-pass-and-its-two-dependencies)
and [C4](#c4-framebuffer). Write the two dependencies out with a comment on
every field saying what it protects. That comment is the most valuable thing
in the file when you come back to it in six months.

**S3b.** Pipeline per [C5](#c5-the-depth-only-pipeline). `shadow.vert`
compiles to `shadow_vert.spv`. Add the pair to the `SHADERS` list in
`CMakeLists.txt`.

`Pipeline::createGraphicsPipeline()` builds its state inline. You'll be
tempted to copy 150 lines of it. Copy only what differs: the shadow pipeline
has no blend attachments, no fragment stage, one vertex attribute, depth
bias, and 1 sample. If you find yourself copying the same struct a third time,
that's the signal to pull a small helper out, not before.

*Done when:* in RenderDoc, the shadow pass's depth attachment shows the
scene's silhouettes seen from the light. The pass isn't recorded until S6,
so this check comes after S6.

### S4. Light view-projection

Free function, e.g. `src/scene/ShadowCamera.{hpp,cpp}`:

```cpp
glm::mat4 computeLightViewProjection(const glm::vec3& dirToLight, const Aabb& casterBounds);
```

Per [B3](#b3-building-the-lights-view-and-projection). Return identity (or a
flag) for an invalid AABB: no casters, no shadows. Keep it pure, with no
Vulkan and no globals, so you can test it like `RollingStat`: one unit box
at the origin, light from straight above, and the box's corners must map to
NDC xy ±1 (minus padding) and z in [0, 1].

### S5. Shadow casters

`Application::buildShadowCasters()` beside `buildRenderList()`. Every object
whose model is `Ready`, with its world AABB merged into `casterBounds`. Then,
optionally, cull against the **light's** frustum:
`Frustum::fromViewProjection(lightViewProjection)` works unchanged, because
the plane extraction doesn't care whether the projection is perspective or
orthographic. With a scene-fitted box nothing is outside it, so this only
starts paying off with cascades. Write it anyway. It's two lines, and it
proves the Frustum code generalises.

`drawFrame()` gains a `const std::vector<ResolvedRenderObject>& shadowCasters`
parameter. Pass it by `const&`. The existing `renderList` copy is the
profiling doc's planned investigation, so leave that one alone until you've
measured it.

### S6. Record the shadow pass

`Renderer` owns `std::unique_ptr<ShadowMap>`, created in the constructor after
`DescriptorManager` and destroyed before it. In `recordCommandBuffer()`,
before the main render pass and inside the "Frame" zone (move that zone out
to wrap both passes), add the block from [C8](#c8-the-frames-command-buffer-annotated).

Count shadow draws separately: add `shadowDrawCalls` and `shadowTriangles` to
`RenderStats`, and a row to the overlay's Workload section. `drawModel()`
increments the scene counters, so give it a parameter or a second small
function. Don't let shadow draws inflate the scene numbers the profiling doc's
checks rely on.

*Done when:* the GPU "Shadow" scope has a non-zero time that grows with the
number of loaded models and with shadow map resolution, and RenderDoc shows
`Frame › Shadow` and `Frame › Scene / ImGui`.

### S7. Hand the shadow map to the main pass

- Frame set layout `binding 1`, pool `+framesInFlight` image samplers, and a
  one-time write per frame set with the shadow view, the comparison sampler
  and `SHADER_READ_ONLY_OPTIMAL`.
- `FrameUniforms` + `lightViewProjection` (mat4), shadow params (`vec4`: x
  normal-offset scale, y PCF mode, z enabled, w texel world size).
  `Renderer::updateUniformBuffer()` fills them. The matrix comes from
  `Application`, so pass it in with `LightingSettings` or a small
  `ShadowSettings` struct.
- `shader.frag`: `layout(set = 0, binding = 1) uniform sampler2DShadow shadowMap;`.
  Compute the light-space position in the fragment shader from
  `fragWorldPosition`. It's one `mat4 * vec4` per pixel. Doing it in the
  vertex shader saves that, but then S8b's normal offset has to happen there
  too. Start in the fragment shader, and move it once it works.

### S8. The shadow test

**S8a.** One hardware tap, no bias, `color = ambient + shadow * (diffuse +
specular)`. You will see acne. That's expected, and it proves the comparison
works. Check the "shadow factor" and "light-space depth" debug views now.

**S8b.** Bias per [B5](#b5-shadow-acne-bias-and-peter-panning). Rasteriser
depth bias as dynamic state (`VK_DYNAMIC_STATE_DEPTH_BIAS`, set per frame with
`vkCmdSetDepthBias`). The `depthBiasClamp` parameter needs the
`depthBiasClamp` device feature unless it's 0, so pass 0. Normal offset in
`shader.frag`, using the geometric normal. Three sliders. Tune until acne and
peter-panning are both gone on the ground plane and on a sloped surface.

**S8c.** PCF per [B6](#b6-filtering-pcf), mode from the UBO: 1 tap, 3×3,
5×5. Record the GPU "Scene" time for each, at 1080p, with the same scene.
That's a ready-made before/after for the portfolio write-up.

### S9. UI

A "Shadows" section in Renderer Settings: enable, map size (1024 / 2048 /
4096), constant bias, slope bias, normal offset, PCF mode, and the debug
views from N2. Show the shadow map's texel world size as a read-only number
next to the size combo. It's the number that explains why 4096 looks better.

---

## Suggested order and checkpoints

1. **N0, N1, N2 first.** Bug fixes, an invisible attribute, and the debug
   views. Nothing should change on screen except the debug modes. **Stop and
   check:** the lit image is identical, and the normal and tangent debug
   views look smooth.
2. **N3–N5.** First with the flat default, which must stay pixel-identical,
   then with a real map on the plane. **Checkpoint:** grooves react to the
   light, and GL and DX variants match with flip-green.
3. **S0, S1.** Test scene and directional light, no shadows. This is worth
   committing on its own: it's a visible feature, and it changes the lighting
   model every later step builds on.
4. **S2, S3, S6.** The pass exists and runs, and nobody reads its output yet.
   **Checkpoint:** RenderDoc shows the depth map from the light, the GPU
   "Shadow" scope is non-zero, and there are no validation errors.
5. **S4, S5, S7, S8a.** Wire the output into the main pass. Expect acne.
6. **S8b, S8c, S9.** Tuning and polish.

The single most useful checkpoint is after step 4: you have a second render
pass whose output you can *see* in RenderDoc, before any shader reads it. If
the shadows later look wrong, you'll know whether the map or the lookup is at
fault.

---

## Debugging and verifying

**Validation layers first.** Run with them on after every S-step. The classes
of error this feature produces are:

- layout mismatch between the render pass `finalLayout` and the descriptor
  `imageLayout`
- missing `SAMPLED_BIT` on the depth image
- a sampled depth view with both depth and stencil aspects
- descriptor pool too small
- a label opened in one render pass and closed in another (`GpuZone`
  placement)

All of them are errors, not visual glitches, so read stderr before you read
the image.

**Synchronisation validation.** Enable it in `vkconfig` (or with
`VK_LAYER_ENABLES=VK_VALIDATION_FEATURE_ENABLE_SYNCHRONIZATION_VALIDATION_EXT`)
at least once after S6. Remove dependency A or B on purpose, and confirm it
reports the hazard. Then you know your dependencies are doing the work, not
luck.

**RenderDoc checks:**

- shadow pass: depth attachment looks like a top-down silhouette; clear value
  1.0 (white) where nothing is.
- main pass, a draw call: *Pipeline State › Fragment Shader* lists the shadow
  map at set 0 binding 1 with the comparison sampler; the normal map at
  set 1 binding 2 in `R8G8B8A8_UNORM` (not `_SRGB`).
- *Mesh Viewer* on a draw: the `inTangent` column is non-zero and `w` is ±1.

**Visual tests:**

| Test | Expect |
|---|---|
| Normal strength 0 | identical to before N5 |
| Light at azimuth 0°, then 180°, on a brick map | grooves' shading swaps sides |
| Elevation 90° (noon) | shadows directly under objects, no NaN-black map (the `up` swap) |
| Raise an object off the ground | shadow separates from it (proves no peter-panning masquerades as contact) |
| Light grazing a flat floor (elevation ~10°) | acne-free with slope bias on; acne returns with it at 0 |
| Shadow map 1024 → 4096 | edges sharpen, GPU "Shadow" scope grows (up to 16× once fill-bound; vertex work stays the same) |
| PCF 1 → 3×3 → 5×5 | edges soften, GPU "Scene" scope grows |
| Object partly outside the light box | no shadow artefact at the box edge (border colour) |

**Numbers to record** (overlay averages, same scene, same window size):
GPU Shadow ms at each map size; GPU Scene ms at each PCF mode; shadow draw
calls vs scene draw calls with an object behind the camera. That last one
proves the caster list is not the camera-culled list.

**Test assets:** ambientCG (CC0) has tiling materials with
`_Color`, `_NormalGL` and `_NormalDX` maps at several resolutions. A brick or
tile set on the S0 plane is the canonical test. `viking_room.obj` has no
normal map, which makes it the "default must be invisible" test.

---

## Known limits and where to go next

- **Scene-fitted single shadow map.** Resolution is spread over the whole
  scene. **Cascaded shadow maps** split the camera frustum by distance, each
  slice with its own tight ortho box and its own map (a 2D array image). It's
  the standard for directional lights. Add **texel snapping** when you do,
  so the shadows don't shimmer as the camera moves.
- **One directional shadow caster.** Spot light: swap the ortho for a
  perspective, keep everything else (the `/ w` in B4 was kept for this).
  Point light: a cube map, six passes or a multiview render, and
  distance-based depth.
- **Fixed-width penumbra.** PCF blurs everything equally. **PCSS** first
  searches the map for the average blocker depth and scales the kernel
  with it. **VSM/EVSM** store depth moments and can be pre-blurred.
- **Tangents are hand-rolled.** **MikkTSpace** is the standard algorithm
  that baking tools use. Normal maps baked from high-poly meshes only look
  exactly right with tangents generated the same way. It also handles the
  mirror-seam case from A3.
- **One global material.** Albedo and normal map apply to every object.
  Per-object materials mean one material set per material and a bind per
  draw. That's the next descriptor design step, and the reason set 1 is
  separate from set 0.
- **Normal mapping doesn't change the silhouette.** Parallax occlusion
  mapping (ray-march a height map) or tessellation/displacement are the next
  rungs.
- **Shadow map not in `ResourceStats`.** Same `Image` limitation as
  textures; see C1.
