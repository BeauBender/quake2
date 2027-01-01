# Design: native `ref_metal` (TASK28)

Plan anchor: `docs/plans/metal-renderer.md`, Phase A step 2 (INFORM8, #35).
Card: TASK28 (#38). Per-concept reference: the OpenGL-subset shim of
TASK21 (`src/client/refresh/gl1/metal/`, design in
`docs/plans/metal-shim-design.md`, GL concepts in
`docs/analysis/gl1-state-inventory.md`). Acceptance: the frame pins of
`scripts/pins.sh` (`docs/plans/metal-port-harness.md`). The cards this
design decomposes into are group N of `docs/plans/metal-port-cards.md`.

`ref_metal` is a renderer module of its own: `ref_metal.dylib`, selected
with `vid_renderer metal`, implementing `API_VERSION 8`
(`src/client/vid/header/ref.h`, unchanged) directly on Metal. It is the
renderer the ray-tracing cards (TASK24, TASK25, rows RT1 to RT10) build on.

## 1. Starting point

Three candidates were weighed.

| Candidate | Fidelity to the pinned gl1 look | Size | What ray tracing later needs |
|---|---|---|---|
| Fork gl1's front end, replace its GL calls with a small explicit Metal back end | Same algorithms, same CPU arithmetic, same draw order as the code the `gl1` and `gl1-metal` pins were recorded from; the shim already proved each GL concept on Metal with those algorithms | gl1 is about 10k lines; without the classic two-pass lightmaps, tile rendering, stereo, paletted textures and GL probing the front end is about 6k, plus about 1.5k of Objective-C and 0.4k of shaders | The world can be retained in static buffers at registration (gl1 rebuilds it per frame, but the vertex values are the same); the lightmap build already separates the style term from the dynamic-light term (`R_BuildLightMap`, `R_AddDynamicLights`), which is the split RT3 needs |
| Fork gl3's shader-based structure | A different look: per-pixel dynamic lights in the fragment shader (`gl3_shaders.c`, `dynLights[32]`), four lightmaps per surface weighted by `lmScales` in the shader, a gamma and intensity postprocess. Every pin would become a look change to argue about | About 9.8k lines, structured around OpenGL 3.2 VBOs and UBOs, which is closer to Metal's shape | Shader-side lighting is closer to a G-buffer resolve, but RT2 must reproduce the stock (gl1) product, so it would be rebuilt anyway |
| New, from a blank file | Untestable until most of it exists; the card and INFORM8 reject it | Unknown | Free to choose |

**Decision: fork gl1's front end and replace its GL calls with direct Metal
through a back end of a few explicit calls.** The pins judge gl1's look, and
gl1's own algorithms are the shortest path to matching it pixel for pixel;
gl3's structure is borrowed only where it does not change a pixel (a
per-frame streaming vertex ring, uniform blocks per pass), and the data the
ray-tracing design asks for (section 9) is added as retained buffers beside
gl1's algorithms, not by changing them.

"Fork" means copy and convert, one concept per card: a card copies the gl1
functions its concept needs into `src/client/refresh/metal/`, removes their
GL types and calls, and names the gl1 function each came from in a comment.
gl1's own files are never edited (they and the shim are the two references).
The copied lines count toward a card's size.

## 2. Module layout and language split

```
src/client/refresh/metal/
  header/local.h      front-end types and globals; no GL type, no GL header
  header/model.h      model, surface and poly types, with retained-buffer offsets
  header/rmb.h        the back-end API in C: the only door to Metal
  header/rmb_internal.h  the back-end files' own calls to each other (Objective-C only; FIX119): one prototype each,
                      included by the defining and the calling rmb_*.m, no hand-written copy
  rm_main.c           GetRefAPI, cvars, Init/Shutdown, RenderFrame, view setup, entity list,
                      the screen blend (R_PolyBlend)                                        (from gl1_main.c)
  rm_sdl.c            window seat: PrepareForWindow, InitContext, drawable size, vsync     (from gl1_sdl.c)
  rm_image.c          image registry, LoadPic, uploads, palette, gamma and intensity tables (from gl1_image.c)
  rm_scrap.c          the scrap atlas                                                      (from gl1_scrap.c)
  rm_draw.c           the 2D entry points                                                  (from gl1_draw.c)
  rm_model.c          registration, BSP faces and leafs, retained world buffers           (from gl1_model.c)
  rm_surf.c           world traversal, texture chains, brush entities, alpha surfaces      (from gl1_surf.c)
  rm_lightmap.c       lightmap blocks as slices of one array texture, update staging       (from gl1_lightmap.c)
  rm_light.c          R_BuildLightMap, styles, dynamic lights, R_LightPoint, flash blobs   (from gl1_light.c)
  rm_warp.c           subdivision, sky clipping and box, water warp                        (from gl1_warp.c)
  rm_mesh.c           alias models: lerp, shading, shells, shadows                         (from gl1_mesh.c)
  rm_buffer.c         the draw batch: gl1's buffered world, alias and 2D vertices
                      (R_UpdateGLBuffer, R_Buffer2DQuad, R_SetBufferIndices) written into
                      the frame ring and flushed as rmb_draw calls in gl1's order          (from gl1_buffer.c)
  rm_effects.c        sprites, beams, null models, particles                               (from gl1_main.c)
  rm_misc.c           screenshot, built-in textures, the metal_stats line                  (from gl1_misc.c)
  rm_pure.c           helpers with neither SDL nor Metal (index expansion, readback
                      conversion, pipeline and state keys, the object ledger): host-tested
  rmb_device.m        device, queue, CAMetalLayer, capability report, command-buffer watch, frame slots
  rmb_resource.m      textures, samplers, buffers, staging, pipeline and depth-stencil tables
  rmb_encode.m        passes, draws, upload ordering, readback, present
  rm_shaders.metal    the shader set (section 4)
  common/             shared with the shim, moved there by N2 (section 8)
tests/metal/rm_host_test.c   host test of rm_pure.c and the moved common code
tests/check-ref-metal.sh     the gate check (section 10)
```

Language split, as in the shim: C everywhere except the three `rmb_*.m`
files, which are Objective-C with ARC (`-fobjc-arc`) and expose only the C
functions declared in `header/rmb.h`. No Objective-C type appears in a
header the C files include. The shaders are Metal Shading Language;
`common/mtl_shader_math.h` is written in the common subset of C99 and MSL so
the host test runs the very formulas the shaders run (the shim's
`mgl_texenv.h` pattern). The files whose names end in `_model.c`,
`_image.c` and `_mesh.c` parse untrusted data and fall under
`risk.mediumPaths` (record 0006), so cards touching them get the security
review pass.

### Inputs and bounds

Model, image and BSP data come from paks and downloads and are untrusted.
`ref_metal` keeps the checks of the shared loaders in `files/` unchanged
and adds these rules for what it builds from their output:

- It copies no model, image or BSP bytes into a fixed-size buffer without
  a bound checked against that buffer's size.
- Every count taken from file data that sizes a retained buffer (the world
  vertex, index and surface-record buffers of N4), the lightmap array (its
  slice count, at most `MAX_LIGHTMAPS`, N5; 126 as built, section 20), a staging-ring upload (an
  image's width times height, or a cinematic frame's, N2) or a frame-ring region (an alias model's
  vertex count, N7) is checked before the buffer is sized or written.
  A texture's width and its height are each also checked on their own,
  against `RMB_MAX_TEXTURE_SIDE` (16384, the device's limit on the
  apple5 floor): Metal aborts the process on a texture descriptor with a
  longer side, where GL answers an error, so a bound on the product
  alone (a 20000 by 1 image passes it) is not enough. On
  overflow the draw or the upload is skipped (and counted in
  `metal_stats`) or the renderer stops with `ri.Sys_Error`; it never
  writes past the end of a buffer, a slice or a ring region.
- The size checks are plain functions in `rm_pure.c` or `common/` (the
  ring's own allocation check in `mtl_ring.c`), so the host test reaches
  them; each of N2, N4, N5 and N7 adds a host-test case with an oversized
  count.
- N3 (the scrap), N6 (warp subdivision), N8 (dynamic lights, shadows) and
  N9 (particles) keep gl1's batch and capacity checks, each with a
  host-test case of an oversized count.

The limits `ref_metal` inherits at the renderer entry points (the counts in
`refdef_t` and the entity, particle and light lists the engine hands over)
are gl1's and the other renderers' as well; their bounds are tracked on
FIX40 (#185), not in group N.

## 3. Frame structure and the back end

The shim opened one render pass per frame and split it on every mid-frame
upload, clear or read, because GL calls arrive in any order. `ref_metal`
owns its passes:

1. **Frame slot.** `BeginFrame` takes one of three frame slots (a semaphore
   created at 0 and raised to 3, a 2 s bounded wait, a skipped frame on
   timeout, as in the shim), and a command buffer.
2. **Uploads first.** Every texture write (image registration, lightmap
   style and dynamic-light updates, the scrap, cinematic frames) is copied
   into the staging ring and blitted on an upload command buffer that is
   committed before the frame's command buffer, so the frame reads the new
   contents. Metal's hazard tracking orders it after earlier frames that
   read the same texture. If a texture already referenced by a draw of the
   current command buffer is written again (gl1 semantics: draws before the
   write saw the old contents), the frame's command buffer is ended and
   committed first and a new one is opened with a Load pass. gl1 writes
   lightmaps before the world and the scrap only into unused regions, so
   this is expected to be rare; `metal_stats` counts it.
3. **The 3D pass** renders into an offscreen colour texture (`bgra8Unorm`,
   the drawable's size) with a `depth32Float_stencil8` attachment, in gl1's
   draw order: world (with sky), opaque entities, translucent entities,
   flash blobs, particles, alpha surfaces, the screen blend. Clears are
   load actions: colour per `r_clear` (gl1's `glClearColor(1, 0, 0.5)`),
   depth 1, stencil 1 when stencil shadows are on (gl1's `R_Clear`). The
   back-end API names two sub-stages inside it, *opaque* (world, brush and
   alias models) and *forward* (the rest), so RT2 can split the pass there
   for the G-buffer and the lighting resolve without moving front-end code.
4. **The 2D pass** (after `EndWorldRenderpass`) loads the colour texture,
   has no depth, and draws in call order.
5. **Present.** `EndFrame` acquires the drawable (one second timeout,
   `allowsNextDrawableTimeout`), blits the offscreen texture to it,
   presents and commits. Without a drawable nothing is presented and the
   frame is still complete for readback.
6. **Readback** (the renderer's `screenshot` command, which the pin hook
   runs before present): end the open pass, blit the offscreen texture into
   a shared buffer, commit, wait at most 5 s, convert BGRA to RGB rows top
   down (what gl1's `R_ScreenShot` hands to `ri.Vid_WriteScreenshot` after
   its row swap), and reopen the pass with a Load action if drawing
   continues. Rendering offscreen makes readback independent of the
   drawable and of `framebufferOnly`, and is the target RT2 needs anyway.

Draws are encoded immediately into the open pass; nothing is deferred past
the pass. A draw is `rmb_draw(pipeline id, depth-stencil id, raster state,
vertex range, index range, uniforms)`.

**Matrices.** The shim computes each draw's model-view-projection product
on the CPU in single precision (`mgl_mat_mul`, a `float` sum per element);
the rotate matrix is built in double and stored as float (as are the
frustum and ortho matrices, from their `GLdouble` parameters), and the
translate and scale matrices are built in float. Its vertex function maps
GL clip depth with `mgl_gl_clip_z`. `ref_metal` uses the same arithmetic,
moved verbatim into `common/` (section 8), so its depth and position values
are the shim's bit for bit; it does not split the product into per-pass and
per-draw halves on the GPU, which would change the rounding. Viewports are
set in Metal's top-left convention directly from the `refdef_t` rectangle;
the host test checks them against the shim's `mgl_compute_raster` for the
same rectangles.

## 4. Shaders and pipeline states

One vertex layout per draw class, each read by vertex id from the ring or a
static buffer:

| Class | Vertex | Fragment | Used by |
|---|---|---|---|
| `2d` | float4 position, float2 uv, float4 colour (the shim's 48-byte layout, section 17) | texture modulate or replace, alpha test at 0.666 by function constant; untextured colour | pics, characters, fill, fade, cinematic |
| `world_lm` | float3 position, float2 uv, float2 lightmap uv (static buffer) | diffuse times lightmap slice times the overbright scale, clamped (the shim's `GL_COMBINE` formula; as built by N5, gl1's lightmap unit in full, `GL_MODULATE`, `GL_REPLACE` with `r_lightmap` or `GL_COMBINE` with `gl1_overbrightbits`, the slice a per-draw uniform: see section 20) | lightmapped world and brush surfaces |
| `world_tex` | as `world_lm` | diffuse, optionally modulated by a constant colour | `r_fullbright`, sky, warped water, translucent surfaces |
| `alias` | float3 position, float2 uv, rgba8 colour (CPU-lerped into the ring) | modulate; untextured for shells | alias models, the view weapon |
| `color` | float3 position, rgba8 colour | untextured colour | shadows, beams, flash blobs, null models, the screen blend |
| `particle` | float4 clip position, rgba8 colour, float3 point offset and radius | coverage times alpha (the shim's `mgl_point_coverage`), alpha test | particles drawn as CPU-computed quads, as the shim does |

**Pipeline states are built at load time.** The front end selects a
pipeline by an enum (class, alpha-test constant, blend: off,
`SRC_ALPHA/ONE_MINUS_SRC_ALPHA`, `ONE/ONE`; colour write mask), never by a
hash of loose state. `InitContext` builds the whole table (about 24 entries,
from the inventory's section 2 counts) after loading `ref_metal.metallib`;
`metal_stats` reports pipelines created after init, which must be 0. The six
depth-stencil states (none; `LEQUAL` with and without writes; the stencil
shadow `EQUAL 1, mask 2, INCR`, with and without writes) and the samplers
(nearest, linear, the `gl_texturemode` mip filters, anisotropy from
`r_anisotropic`, clamp and repeat) are built at the same time; a change of
`gl_texturemode` or `r_anisotropic` rebuilds the sampler table between
frames. The metallib is compiled with the same `xcrun metal` flags as the
shim's, since parity with it is the acceptance.

## 5. Textures and lightmaps

- **Images.** `rgba8Unorm`, private storage, uploaded through the staging
  ring; mip chains with the blit encoder's `generateMipmaps`, which is what
  the shim does for gl1's `GL_GENERATE_MIPMAP`, so the sampled texels are
  the shim's. gl1's upload decisions as the reference takes them are
  copied unchanged: the shim advertises `GL_ARB_texture_non_power_of_two`,
  so gl1 uploads through `R_Upload32Native` (no rounding to powers of two,
  no resampling), with `R_LightScaleTexture`, the gamma and intensity
  tables and the skin flood fill. gl1's power-of-two path
  (`R_Upload32Soft`) never runs on the reference and is not copied.
  Paletted (`GL_COLOR_INDEX8_EXT`) uploads are dead on Metal and are not
  copied.
- **The scrap** keeps gl1's four 256 by 256 atlases and allocator.
- **Cinematics** (`DrawStretchRaw`): one texture per size, rewritten each
  call through the upload command buffer. gl1 uploads the frame with the
  solid internal format, which the shim makes opaque (alpha forced to
  255), so `ref_metal` uploads cinematic frames opaque.
- **Lightmaps** are one `texture2d_array` of 128 by 128 slices, one slice
  per gl1 block (`BLOCK_WIDTH`, `BLOCK_HEIGHT`, up to `MAX_LIGHTMAPS`; 126
  as built, the blocks gl1 can fill, section 20), so
  lightmap coordinates, texel layout and linear sampling are gl1's and the
  world binds one lightmap texture per pass instead of one per chain.
  Lightstyle and dynamic-light changes rebuild the surface's rectangle on
  the CPU with gl1's `R_BuildLightMap` and upload the joined dirty
  rectangle per slice (gl1's `R_JoinAreas`) before the 3D pass, which is
  the order gl1's multitexture path already uses. (As built by N5: at
  most 126 slices, the blocks gl1 fills; the updates are staged inside
  the 3D pass, before the chains: see section 20.)

## 6. Dynamic lights

As gl1 with `gl1_multitexture 1` (the default): `R_PushDlights` marks
surfaces, `R_BuildLightMap` adds `R_AddDynamicLights` into the rebuilt
rectangle, and the update is staged as in section 5. `gl1_flashblend 1`
draws gl1's flash blobs instead. `R_AddDynamicLights` stays a separate step
behind one front-end flag, because RT3 replaces exactly that term and must
not count a light twice (`docs/plans/metal-raytracing-design.md`,
section 2). Per-pixel dynamic lights, as gl3 does them, are out of scope:
they change the look.

## 7. Cvars, commands and what is left out

`ref_metal` reads gl1's cvars by gl1's names wherever they change a pixel
(`gl1_overbrightbits`, `gl1_waterwarp`, `gl_polyblend`, `gl1_stencilshadow`,
`r_shadows`, `gl1_pointparameters`, `gl1_particle_*`,
`gl1_flashblend`, `gl1_minlight`, `r_modulate`, `r_fullbright`,
`r_lightmap`, `gl_texturemode`, `r_anisotropic`, `vid_gamma` and the rest
of gl1's list in `R_Register`), so a scenario file
means the same to `gl1-metal` and to `metal`, and its settings hash is the
same. Cvars that exist only for Metal are named `metal_*`; the first is
`metal_stats` (0 or 1: per captured frame and at shutdown, one line with
draw, pipeline, upload, pass-split and skipped-surface counts and the
retained-buffer sizes). Each card that adds one documents it in
`doc/040_cvarlist.md`. The commands are gl1's names where they exist
(`screenshot`, `imagelist`, `modellist`); no new command is planned.

Left out of `ref_metal`, each a gl1 feature no pin scenario exercises:
the classic two-pass lightmap path (`gl1_multitexture 0`; the shim measured
it within rounding of the multitexture path), lightmap copies for tile
renderers (`gl1_tilerendering`), stereo (`gl1_stereo` and its
`gl1_stereo_*` cvars), paletted textures, MSAA (`r_msaa_samples` was not
read; TASK360 added it for the look *Stock*, see its
[runbook](../runbook/TASK360.md)), and the debug lines of `gl_showtris` and
`gl_showbbox`. Any of the others is a parked card if wanted.

The other gl1 cvars that change a pixel but that no scenario sets, checked
against gl1's source:

| Cvar | In `ref_metal` | Why |
|---|---|---|
| `gl1_ztrick` | dropped (depth is cleared every frame, gl1's default 0) | `R_Clear` (`gl1_main.c`) alternates depth ranges to skip the depth clear; on Metal the depth clear is a load action, so the trick saves nothing and the default path is kept |
| `gl_zfix` | copied, since TASK382 (what follows is why N7 did not) | polygon offset around brush models (`R_Clear`, `R_DrawBrushModel` in `gl1_surf.c`), raster state the back end has. Not taken (section 22): its default is 0 and no scenario or demo sets it, so gl1 with the default draws what ref_metal draws; taking it means a depth bias on every brush-entity draw whose factor and units match the shim's conversion of the `glPolygonOffset(0.05, 1)` that `R_Clear` sets for a 32-bit float depth buffer, parity that no pin shows today |
| `gl1_dynamic` | copied | it gates the dynamic-lightmap update in `gl1_surf.c`, code N5 and N8 copy anyway |
| `gl1_saturatelighting` | dropped | read only by `R_BlendLightmaps` (`gl1_surf.c`), the classic two-pass lightmap path that is left out |
| `gl1_picmip`, `gl1_round_down` | dropped | read only by `R_Upload32Soft` (`gl1_image.c`), the power-of-two path gl1 does not take on the shim (section 5) |
| `gl1_texturealphamode`, `gl1_texturesolidmode` | dropped | they pick the GL internal format; `ref_metal` stores every image as `rgba8Unorm`, as the shim does whatever internal format gl1 asks for (`mgl_layer.m`), so the reference ignores them too |
| `r_scale8bittextures` | copied by TASK119 (first dropped) | read only by `R_Upload32` (the smoothing of 8-bit images, `SmoothColorImage`) and `R_LoadPic` (the 8-bit scale-up) in `gl1_image.c`; taken as gl1 takes it in `rm_image.c`, with the factor and the dimension check in `rm_pure.c` (`rm_scale8_factor`, `rm_scale8_dims`); the scenarios `world-scale8` and `hud2d-scale8` set it |
| `r_retexturing` | copied | `R_FindImage` (`gl1_image.c`) passes it to the shared loader in `files/` |

`gl1_buffer.c`, gl1's draw batch, is copied as `rm_buffer.c` (section 2),
without its tile-rendering lightmap copy (`cur_lm_copy`).

## 8. What is shared with the shim

The shim stays in the tree and in the build as the same-machine reference
(`gl1-metal`); this design does not remove it (see "Decisions taken at filing"). Its
code is GL-typed throughout (`GLenum`, `mgl_state_t`), so most of it cannot
be shared without rewriting the reference. What is GL-free is moved, once,
in N2, into `src/client/refresh/metal/common/`:

| Moved | From | Why it must be one copy |
|---|---|---|
| `mtl_matrix.c`, `mtl_matrix.h`: multiply (single precision), rotate, frustum and ortho (built in double, stored as float), translate and scale (float), moved verbatim; the only change is the type names, `GLfloat` becomes `float` and `GLdouble` becomes `double` (the shim's typedefs of the same types, so no value changes) | `mgl_raster.c` (`mgl_mat_mul`) and the matrix arithmetic of `mgl_state.c` | parity of every position and depth value depends on identical rounding |
| `mtl_ring.c`, `mtl_ring.h`: the bump-allocated frame ring | `mgl_raster.c` (`mgl_ring_alloc`) | one tested allocator |
| `mtl_shader_math.h` (C99 and MSL subset): clip-depth mapping, clamp, point coverage | `mgl_texenv.h` (`mgl_gl_clip_z`, `mgl_clamp01`, `mgl_point_coverage`) | the shaders of both renderers run the same source |

The shim's GL entry points then call the moved functions; `mgl_texenv.h`
includes `mtl_shader_math.h`. The move is proved neutral by the shim's host
test (same check count, all pass) and by `gl1-metal` records of `hud2d`,
`cinematic` and `world` from after the move that compare at score 0 and bad
0 against records from before it. The direction is shim to `common/`, so
nothing under `src/client/refresh/metal/` includes a shim header.

Copied rather than moved, because the shim's versions are shaped around GL
state: the device and layer code of `mgl_layer.m` (the capability report,
the command-buffer watch, the bounded waits, the drawable timeout), the
point-quad computation of `mgl_draw.c`, the readback conversion. Each copy
is short and names its source. A later card may fold them into `common/`
once both renderers are pinned; nothing in group N depends on it.

## 9. What ray tracing will need, and where it comes from

From `docs/plans/metal-raytracing-design.md` sections 1 and 3:

| RT need | Provided by group N as |
|---|---|
| One static triangle mesh per map, AS-friendly | N4: a static vertex buffer (float3 position packed at offset 0, then the two uv pairs; one stride; as built by N4, a 32-byte vertex with w stored after the float3: see section 19; 48 bytes from TASK120, the position still at offset 0, a lightmap rectangle at offset 32: RT1 reads the stride from `RM_WVERT_STRIDE`) and a `uint32` index buffer of the fan-expanded world polys, built at registration, private storage, sizes logged per map. RT1 builds the primitive acceleration structure from these buffers without a copy |
| Inline brush models as separate meshes | N4: each submodel is a contiguous index range in the same buffers; RT1 builds one structure per range |
| Per-surface material and normal | N4: a per-surface record buffer: plane normal flipped for `SURF_PLANEBACK`, material class (world, sky, water, translucent, flowing), texinfo flags, image index, lightmap slice and rectangle, styles. RT2 writes material id and normal from it |
| Unwarped water | N6: water stays unwarped in the static buffers; the warp is applied to texture coordinates per frame on the CPU, as gl1 does |
| Lightmap term without dynamic lights | N5 and N8: the style term and the dynamic-light term are separate steps into the same slice; RT2 can write a second, styles-only array from the first step |
| Lerped alias vertices per instance | N7: the CPU lerp (gl1's arithmetic, for parity) writes each visible model's vertices into a per-entity region of the frame ring with a fixed layout; RT1 refits from that region |
| Explicit pass boundary for the G-buffer and the resolve | section 3: the *opaque* and *forward* stages of the 3D pass |
| Capability gating | N1: a capability struct (families apple5 to apple9, `supportsRaytracing`, `supportsRaytracingFromRender`) that RT8 reads |

None of the G-buffer, acceleration structures or `r_rt_*` cvars is built in
group N.

## 10. Build, gate and other platforms

- **Makefile.** A `ref_metal` target inside the Darwin branch: objects in
  `$(BUILDDIR)/ref_metal/`, the `.m` files with `-fobjc-arc`, linked with
  `-framework Metal -framework QuartzCore -framework Foundation` and the
  executable's SDL by `$(SDL_DYNAMIC_LOOKUP)`, as the other renderer dylibs
  are; `ref_metal.metallib` written next to the dylib by a rule that fails
  loudly without `xcrun` or the Metal compiler. No OpenGL framework is
  linked. On every other OS `make ref_metal` fails with one line saying the
  target is for macOS. `ref_metal` was not added to `all` in group N (see
  "Decisions taken at filing"); TASK382 added it on macOS, where `make` needs
  the Metal compiler or `METAL_SHADERS=no`.
- **Gate.** `tests/check-ref-metal.sh`, run by `scripts/test.sh` like every
  `tests/check-*.sh`: (a) on every OS, compile and run
  `tests/metal/rm_host_test.c` against `rm_pure.c` and `common/` with ASAN
  and UBSAN where available; (b) on Darwin with `xcrun -f metal` and the
  vendored SDL 3 headers, `make ref_metal` in a scratch copy (the pattern of
  `tests/check-metal-shim.sh`), with `otool -L` showing Metal and no
  OpenGL; otherwise one `skipped: <reason>` line; (c) on every OS, the
  vocabulary check: no `gl[A-Z]` call, no `GL_` identifier outside string
  literals and comments, no `<OpenGL/` include and no include of `gl1/`
  under `src/client/refresh/metal/`, with a mutant self-test (a `GL_`
  identifier in code fails it; the same text in a string literal does
  not). String literals are exempt because `gl_texturemode` takes gl1's
  value strings (`"GL_NEAREST"` to `"GL_LINEAR_MIPMAP_LINEAR"`,
  `gl1_image.c`), which `rm_image.c` must keep as strings to parse the cvar
  by gl1's names (section 7); comments are exempt because each copied
  function names its gl1 source. No CI workflow change.
- **The engine side.** `vid_renderer metal` needs no engine change:
  `VID_LoadRenderer` loads `ref_<name>` from the binary's directory. The
  fallback order and the video menu entry are N10's, guarded to macOS.
- **The harness side.** `scripts/pins.sh record metal <scenario>` needs no
  change: the renderer name is the module name, the stale-build check asks
  `make -q release/ref_metal.dylib`, and the manifest must say `metal`.

## 11. Acceptance method

On this host (the build VM, T0):

```
make client game ref_metal && make ref_gl1 WITH_METAL_SHIM=yes
MTL_DEBUG_LAYER=1 scripts/pins.sh record gl1-metal <scenario>          # reference, at the card's base commit
MTL_DEBUG_LAYER=1 scripts/pins.sh record metal <scenario>
scripts/pins.sh compare metal <scenario> --ref gl1-metal [thresholds]
```

The shim is the same-machine reference: same GPU, same arithmetic by
design (section 3), so `ref_metal` is held tighter than the shim was held
against `gl1`:

| Scenario | Against `gl1-metal` at | Why |
|---|---|---|
| `hud2d`, `cinematic`, `world`, `world-fullbright` (N4), `skywater` from `demo1.dm2` | `--threshold 0.005 --bad-threshold 0.001` | `gl1-metal` records of the existing four are identical to each other (`gl1` against itself is exact on them too), and N4 shows the same for `world-fullbright`; the shim's own two lightmap paths differ by at most 0.000417 and 0.000029 |
| `models` | the defaults, 0.02 and 0.005, against two `gl1-metal` records | nondeterministic (engine PRNG); the scenario's line |
| `particles` | seeded only (as `dlights`): `--threshold 0.005 --bad-threshold 0.001`, against two records | unseeded, a build that draws no particles passes the first accept value, `--threshold 0.02 --bad-threshold 0.25`, on all 23 frames (N9, section 24), so that value is kept in the scenario file as run-to-run data only (N10); seeded `gl1-metal` records are identical byte for byte |
| `skywater` from `water.dm2` | `--threshold 0.02 --bad-threshold 0.03`, against two records | the scenario's line |
| `dlights` (N8), from `demo1.dm2` and from `demo2.dm2` every 7th | seeded only (`PINS_SEED`, one seed for the reference and the candidate, the reference named with `--ref-id`): `--threshold 0.005 --bad-threshold 0.001` | the engine PRNG gives its lights their radii, so unseeded records differ by more than a missing lightstyle update and no unseeded value judges it; seeded `gl1-metal` records are identical byte for byte (N8, section 23 and the scenario file) |

Every record runs with `MTL_DEBUG_LAYER=1`, and a record with a validation
message or a failed command buffer is not accepted. A threshold is never
widened to make a pin pass (runbook, "Judging a renderer"); a card that
cannot meet its value records the measurement and stops for a decision.
When record and replay are complete (TASK45, TASK46), a replayed trace
makes the nondeterministic scenarios comparable at the tight values; group
N does not wait for it.

On a machine with accelerated OpenGL (TASK83, #187):
`scripts/pins.sh compare metal <scenario> --ref gl1` at the values of the
table "Accept `gl1-metal` against `gl1` at" in
[`docs/runbook/TASK41.md`](../runbook/TASK41.md). This is the parent
card's criterion against `ref_gl1`, and it is pending there for the 3D
scenarios exactly as it is for TASK21; it does not gate any card of group N.

A card's pins pass when every frame of every scenario it names is `ok`.
Before N6 the world has no sky, water, translucent or flowing surfaces
(gl1 scrolls the opaque flowing ones inside its lightmapped path; N4 and
N5 count them as skipped, like sky, warped and translucent surfaces, until
N6 draws them scrolled); N4 and N5
name the frames on which `metal_stats 1` reports such surfaces skipped and
are judged on the others. From N6 on nothing is excluded.

The screen blend (gl1's `R_PolyBlend`: one `color` quad over the view, the
3D pass's last draw) comes with N4, not with the effects of N9. The 3D
scenarios set `cl_blend 0` but leave `gl_polyblend` at 1, and `cl_blend 0`
clears only the blend's colour (`cl_view.c`), so gl1 draws the quad on
every frame whose blend alpha is not 0. [`docs/runbook/TASK49.md`](../runbook/TASK49.md) measured it on the
reference: on frames 3, 5, 8, 11 and 16 of `world` it changes 39 to 98
percent of `gl1-metal`'s pixels (the whole screen), and it darkens the
whole screen on the under-water frames of `skywater` from `water.dm2`.
Without it in N4 every world frame with a blend would be unjudgeable
until N9, and the exclusions above would not cover it.

## 12. The cards

Group N of `docs/plans/metal-port-cards.md`. A stack: each card is cut from
its predecessor's branch (record 0006, `prs.stacking`). Sizes are estimates
of changed lines, copied lines included. Every card also keeps the pins of
the cards before it passing (regression), and ends with `scripts/test.sh`
green.

| Key | Title | Risk | Model | Size | Judged by |
|---|---|---|---|---|---|
| N1 | Skeleton: build target, window seat, clear, present, capture, capability report, gate check | M | opus | 950 | `record metal hud2d` completes with uniform frames |
| N2 | Images, textures, the 2D pipeline and the cinematic; the shared code moved to `common/` | M | opus | 1000 | `cinematic`; `gl1-metal` unchanged by the move |
| N3 | Pics, characters, the scrap and the HUD | L | sonnet | 600 | `hud2d` |
| N4 | World geometry: BSP registration, retained buffers, traversal, fullbright surfaces, the screen blend | M | opus | 1150 | `world-fullbright` (new), flowing surfaces skipped |
| N5 | Lightmaps: the array texture, styles, overbright, updates | M | opus | 850 | `world`, flowing surfaces skipped |
| N6 | Sky, water warp, translucent and flowing surfaces (`water warp` here is the texture-coordinate warp of water surfaces; the cvar `gl1_waterwarp`, the under-water projection wobble, is part of the view setup N4 copies) | M | sonnet | 800 | `world`, `skywater` |
| N7 | Brush entities, alias models, the view weapon, model lighting | M | opus | 1000 | `models` |
| N8 | Sprites, beams, null models, stencil shadows, dynamic lights, flash blobs | M | opus | 900 | `models` complete, `dlights` (new) |
| N9 | Particles, the full parity sweep and frame time | L | sonnet | 550 | `particles`, every scenario |
| N10 | Lifecycle, selection and the docs: `vid_restart`, resize, vsync, gamma, fallback order, menu | M | opus | 800 | restart soak, leaks, all pins |

The deviation from the order the card suggests: frame capture comes with
the skeleton (N1), because every later card is judged by captured frames;
the late card (N10) is the window lifecycle. Risk follows consequence and
record 0006's paths: build, gate script, scenario files, the menu and every
`*_model.c`, `*_image.c` and `*_mesh.c` make a card M; nothing in group N
changes an API, the protocol or a savegame, so none is H (the parent,
TASK28, stays H for the whole).

## 13. What stays out

Ray tracing (TASK24, TASK25, rows RT1 to RT10), the G-buffer, iOS, tvOS and
visionOS (TASK22, TASK23), static linking (TASK20), path tracing, any change
to `ref.h` or another module API, to the protocol or to savegames, any
change to gl1's own files, gl3, soft or `files/`, the vendored SDL, CI
workflows, and new dependencies. The window retention across `vid_restart`
is FIX41 (#193), outside the port queue; N10 measures `ref_metal`'s own
objects against it.

## 14. The Mac with real hardware, and this virtual machine

This virtual machine presents an apple5-class paravirtual GPU with no ray
tracing; Apple's software OpenGL renderer gives `ref_gl1` references with
faults of their own (runbook, TASK49 to TASK52). It can finish every card
of group N: the shim runs here, so the same-machine reference exists, the
Metal validation layer works (`MTL_SHADER_VALIDATION` does not: it hangs
the paravirtual GPU), and ASAN, UBSAN and `leaks` run.

The bare-metal Mac (T1, M1 Max class) is for what this machine cannot
give:

- `gl1` references from an accelerated OpenGL (TASK83), against which
  `metal` and `gl1-metal` are judged with `--ref gl1`, closing the parent
  criteria of TASK21 and TASK28 for the 3D scenarios;
- frame-time numbers worth comparing (real GPU timings, Xcode GPU frame
  capture); the VM's numbers are recorded by N9 and repeated there;
- the ray-tracing implementation in compute (RT1 to RT7: apple6 or later
  and `supportsRaytracing`).

The M3 or later Mac (T2) is for render-stage ray queries and hardware
intersection performance (RT9, RT10) only.

## 15. Decisions taken at filing

1. **Dependencies.** Group N cards depend only on one another in sequence
   (N1 first); they do not wait for TASK27. TASK21 is closed. TASK28 (#38)
   closes when N10 (TASK93) lands. The cards are TASK84 (#195) to TASK93
   (#204), N1 to N10 in order. The group N issues' `Plan anchor:` names
   `ref-metal-native.md` rather than `metal-renderer.md`, because the
   design lives here (departs from filing rule 4); the parent #38 carries
   only `depends:TASK93`, since the children form one chain (departs from
   filing rule 6).
2. **The shim after TASK28.** Departs from the card: TASK28's goal says
   the shim "remains in the tree only as the per-concept reference until
   this card closes, then is removed from the build". The GL-subset shim
   stays in the tree and in the build: it is the same-machine reference
   for `ref_metal` and keeps `gl1` working on macOS (which the card's
   scope also asks for "until the owner decides otherwise"). Both went
   with record 0020.
3. **Build and CI.** `ref_metal` was not part of `make all` until TASK382,
   which made it the default on macOS; since TASK96
   the CodeQL `c-cpp` job builds it on macOS for analysis with
   `METAL_SHADERS=no` (C and Objective-C compiled, shaders not: they are not
   analysed), and since TASK382 the macOS test build
   builds it with its shaders. `tests/check-ref-metal.sh` in the local gate builds
   it where the Metal toolchain exists.
4. **Fallback order (N10).** On macOS `metal` goes ahead of `gl1` only; the
   default `vid_renderer` does not change. (TASK382: `metal` is the default
   on macOS; the order in which others are tried is unchanged, `docs/runbook/TASK382.md`. Three effects
   of the OpenGL 3.2 renderer are on by default there: `r_pixel_dlights`,
   `r_particle_fade` and `r_water_ripple`; with all three at 0 the picture is
   gl1's, as this plan has it, and the pins are recorded so.)
5. **The reference on this host.** Departs from the card: TASK28's goal
   says every frame pin passes "against the `ref_gl1` references". On
   this host the `gl1` references come from Apple's software OpenGL
   renderer, whose faults the card files record (TASK49 to TASK52, `docs/runbook/`), so
   group N is accepted against `gl1-metal`, the shim on the same GPU, at
   the values of section 11. The half against `gl1` (`--ref gl1`) is
   deferred to TASK83 (#187) on a machine with accelerated OpenGL, where
   it is judged as it is for TASK21; it gates no card of group N.
6. **Starting point.** Departs from the card: TASK28's scope says the
   module is "started as a copy of `gl1/` plus the shim". `ref_metal`
   starts as a copy of gl1's front end only, converted one concept per
   card (section 1); the shim is not copied. Its GL-free arithmetic is
   moved to `common/` (decision 10) and a few pieces of its device code
   are copied with their source named (section 8). The card's
   per-concept order is kept, with the deviation of section 12.
7. **Cvar names.** `ref_metal` reads gl1's `gl1_*` and `gl_*` cvar names;
   Metal-only cvars are `metal_*`.
8. **Dropped gl1 features.** Departs from the card: TASK28's scope
   converts all of gl1. Classic two-pass lightmaps (with
   `gl1_saturatelighting`), tile rendering, stereo, paletted textures,
   MSAA, `gl_showtris`/`gl_showbbox`, `gl1_ztrick`, gl1's power-of-two
   upload path (with `gl1_picmip` and `gl1_round_down`) and the internal
   format cvars `gl1_texturealphamode`/`gl1_texturesolidmode` are left
   out of `ref_metal` (section 7): no pin scenario exercises them. Each is
   a possible later card; MSAA came with TASK360.
9. **Thresholds.** The tight thresholds of section 11 (0.005 / 0.001 on
   deterministic scenarios against `gl1-metal`) stand; a card that cannot
   meet one reports the measurement rather than loosening it.
10. **Shared arithmetic.** N2 moves the shim's GL-free arithmetic into
   `src/client/refresh/metal/common/` rather than copying it, proven
   neutral by byte-identical `gl1-metal` frames and an unchanged shim
   host-test count.

## 16. As built

### N1: the skeleton (TASK84)

What exists: `make ref_metal` (Darwin only, in `all` there since TASK382; elsewhere it
fails with one line naming macOS) links `release/ref_metal.dylib`
against Metal, QuartzCore and Foundation, with no OpenGL and the
executable's SDL (`SDL_DYNAMIC_LOOKUP`). The files are those of
section 2 that N1 needs: `header/local.h`, `header/rmb.h`, `rm_main.c`,
`rm_sdl.c`, `rm_misc.c`, `rm_pure.c`, `rmb_device.m`, `rmb_encode.m`;
`files/common.c` and `shared.c` are linked as the other renderers link
them. Every `refexport_t` entry is filled; registration and drawing are
no-ops that return NULL handles (`DrawGetPicSize` answered 0 by 0, as
the comment in `ref.h` says for a missing pic; gl1 answers -1 by -1, and
since N2 `ref_metal` does too, section 17) and count their calls. `BeginFrame`
opens the frame's first pass, colour only, where gl1 calls `R_Clear`:
colour cleared to 1, 0, 0.5 with `r_clear 1`, loaded with `r_clear 0`
(gl1 then clears no colour and the frame starts on what the buffer
holds; here the last frame, or black on a target no pass has written;
as built by N4, black, as on the shim: see section 19).
`RenderFrame` opens the 3D pass with colour loaded, depth cleared to 1
and stencil to 0 (gl1 clears depth in `R_Clear`; no 2D draw writes
depth before the view, so the result is the same; stencil 0 is the no-shadow value:
gl1 clears stencil only in `R_Clear`, to 1 when `r_shadows`, a stencil
buffer and `gl1_stencilshadow` are all on, and to 0 only in its
interleaved stereo modes, so N8 owes the clear to 1 with stencil
shadows; nothing reads stencil before N8), and
`EndWorldRenderpass` the 2D pass (colour loaded, no depth). With
`r_clear 1` a `screenshot` in the main menu before any map is 640x480,
every pixel 255, 0, 128; with `r_clear 0` every pixel 0, 0, 0. A
readback of a colour target no pass has written (a new target in a
skipped frame) is refused. The cvars read are gl1's `r_clear`, `r_mode`, `r_customwidth`,
`r_customheight`, `r_norefresh`, `r_vsync`, `vid_fullscreen`, plus
`metal_stats`; the one command is `screenshot`.

Choices made where the design left room:

- `rm_sdl.c` is the only file that includes SDL: it creates and destroys
  the SDL Metal view and hands its `CAMetalLayer` to `rmb_attach`, and
  passes the window's pixel size to `rmb_frame_begin`. The Objective-C
  files include no SDL header.
- The device and queue are opened in `Init` (before the window), so the
  capability report and the apple5 refusal come before any window is
  made; the decision itself is `rm_caps_floor_ok` in `rm_pure.c`,
  host-tested.
- The colour target follows the window's pixel size, and the screenshot
  hands over the target's size. Outside a frame (a `screenshot` typed at
  the console) it reads the last frame from the target.
- After a readback the frame goes on with a new command buffer; nothing
  reopens the pass, the next pass a later card opens loads the target.
- The teardown line (always printed) counts creates and destroys per
  kind and, through weak references, the colour and depth targets, the
  readback buffer and the queue that are still alive after ref_metal
  dropped them ("unreleased"). The system default device is shared with
  the process and is not weak-checked. A test build that kept one
  target in a static reference printed `1 live objects ... 1 unreleased`.
- The vocabulary check looks for `gl[A-Z]` calls and `GL_` identifiers
  in code only, outside comments and string literals, so N2 can copy
  gl1's `gl_texturemode` value strings (`"GL_NEAREST"` and the rest) as
  literals; `<OpenGL/` and `gl1/` includes are looked for in the raw
  text, and a symbolic link under the directory fails the check. It
  scans `.c`, `.h`, `.m` and `.metal` files; any other file there (a
  `.mm`, `.cpp` or `.inc`) fails the check instead of going unscanned.
- `scripts/pins.sh` needed no change (section 10): `metal` is a plain
  module name.

Measured on the build VM (T0, `Apple Paravirtual device`), commit
`0da03fd3`, load averages between 7.9 and 12.2 (a shared host):

| What | Result |
|---|---|
| `MTL_DEBUG_LAYER=1 scripts/pins.sh record metal hud2d`, release build, 3 runs (`--run 2`, `--run 3`) | each: 23 frames at 640x480, every `manifest.txt` line names `metal`, every pixel of every frame 255, 0, 128; the engine quit by itself with status 0; 689 timedemo frames in 0.2 to 0.3 s (2590 to 2883 fps); no failed command buffer; teardown `0 live objects`, `0 unreleased` |
| the same record with the `ASAN=1` build (`PINS_BIN=debug/quake2`) | the same 23 uniform frames, no sanitizer line, 1837 fps |
| capability lines in `engine.log` | `Metal device: Apple Paravirtual device`; `supportsFamily (apple5 to apple9): apple5`; `supportsRaytracing: no, supportsRaytracingFromRender: no` |
| four `vid_restart` cycles `metal` to `soft` and back, `ASAN=1`, `MTL_DEBUG_LAYER=1`, 2 runs | status 0, no sanitizer line; 5 `ref_metal` sessions per run, each teardown `0 live objects ... 0 unreleased, 0 unmatched`; 0 frames without a drawable, 0 skipped, 0 failed command buffers |
| `vid_renderer metal` with `ref_metal.dylib` absent | `Library ref_metal.dylib cannot be found!`, then the existing order (gl3, gl1, soft); `soft` loaded |
| `tests/check-ref-metal.sh` | host test 36 checks, 0 failed; 12 vocabulary mutants refused and the clean file (GL_ in literals and comments) passed; build, `otool -L` and the other-OS refusal checked |

The apple5 refusal cannot be shown on this hardware (it is apple5); the
host test covers the decision (apple4 refused, apple5 and apple9
accepted). The completion handlers are code in the dylib: one that
arrives after the bounded teardown wait (a GPU hung past 5 s) would run
after the module is unloaded, as in the shim; left for N10.

The implementer did not run the full gate (`scripts/test.sh`); the
host limits of this card keep it to the orchestrator, who runs it
before merge. The change is about 2.5 times the card's estimate of 950
lines because the estimate counted the module's own code only: the
bounded frame slots, readback and object ledger of the Objective-C back
end, the host test and the gate check with its vocabulary mutants, and
the as-built and runbook text add as much again, and every `refexport_t`
entry is spelled out as a counting no-op.

Left for N2: the metallib rule (`xcrun metal`, which the gate already
requires before it builds), textures and the 2D pipeline, and reopening
a pass with a Load action after a readback when drawing continues.

## 17. As built: N2, images, the 2D pipeline and the cinematic (TASK85)

What exists:

- **The move (section 8).** `common/mtl_matrix.{c,h}` (identity,
  product, rotate, translate, scale, ortho, frustum), `common/mtl_ring.{c,h}`
  and `common/mtl_shader_math.h` (clamp, clip depth, point coverage)
  hold the shim's code with `GLfloat` and `GLdouble` spelled `float` and
  `double`. The functions are named `mtl_*`; the shim's headers keep the
  old names as macros (`mgl_mat_mul`, `mgl_ring_alloc`, `mgl_ring_t`,
  `MGL_RING_ALIGN`, `mgl_clamp01`, `mgl_gl_clip_z`,
  `mgl_point_coverage`), so its call sites and its host test are
  unchanged. `glRotatef`, `glTranslatef`, `glScalef`, `glOrtho` and
  `glFrustum` keep their GL error handling and build their matrix
  through the moved functions, which answer 0 where GL refuses the
  arguments.
- **Images (section 5).** `rm_image.c` is gl1's registry with the
  native upload path: `R_FindImage`, `R_LoadPic` (skin flood fill, the
  crosshair normalisation), `R_Upload8` and `R_Upload32` as
  `R_Upload32Native` (light scale, the gamma and intensity tables, the
  alpha scan; an image keeps its size, but for the 3D view's textures
  under Retro since TASK186), `R_FreeUnusedImages` (called at
  every registration here; as built by N4, gl1's rule, only when the
  model or image table runs short: see section 19),
  `R_TextureMode` and `imagelist`. Each image carries a sampler: one of
  three classes (mipmapped, gl_texturemode's filters and
  `r_anisotropic`; without mipmaps, the mode's magnifying filter for
  both; nearest, for `r_nolerp_list` and `r_2D_unfiltered`), each in a
  repeat and a clamp form. As in gl1, an image on the lists is nearest
  from its load, but a mode change gives a mipmapped one the mode's
  filters again (`rm_image_sampler`), and `BeginFrame` re-runs
  `R_TextureMode` when any of gl1's six cvars for it changes. `R_TextureMode` rebuilds the six samplers
  between frames. `DrawFindPic` and `DrawGetPicSize` load and register
  pics (gl1's answer for a missing pic, -1 by -1, replaces N1's 0 by 0);
  drawing them is N3's. Not copied: `r_scale8bittextures` (no scenario
  sets it), the scrap (N3), the paletted and power-of-two paths.
- **The back end (sections 3 and 4).** `rmb_resource.m` loads
  `ref_metal.metallib` from the dylib's directory and builds the 2D
  pipeline table (12 states: replace, modulate and untextured, each with
  and without gl1's alpha test and blending) when the context is made.
  Textures are `rgba8Unorm`, private, with the blit encoder's mip chain.
  Every upload is copied into one 64 MB shared staging ring and blitted
  on an upload command buffer that is committed before any frame command
  buffer (at the end of the frame, before a readback, before a split).
  A texture rewritten after a draw of the open command buffer used it
  splits that command buffer (`metal_stats` counts the splits; none in
  the cinematic). A full ring commits the pending uploads, waits for them
  (bounded) and starts again. 2D draws take their vertices and fan
  indices from a 4 MB frame ring per frame slot (8 MiB since N3,
  section 18).
- **2D and the cinematic.** `rm_draw.c` has `DrawFill`, `DrawFadeScreen`,
  `DrawStretchRaw` and `SetPalette`, with gl1's 2D state: the ortho
  matrix of `R_SetGL2D` times the identity modelview through
  `mtl_mat_mul`, texture environment `GL_REPLACE`, the alpha test, no
  blending but in the fade. The cinematic frame is converted at its own
  size (8-bit through `r_rawpalette`; gl1's 320 by 240 buffer, a larger
  frame allocates) and uploaded opaque into one texture that is made
  again when the size changes; it is sampled with the mode's magnifying
  filter (or nearest with `r_videos_unfiltered`) and repeat, as gl1's
  texture 0. `SetPalette` clears the colour target to 0, 0, 0, 0 as gl1
  does.
- **Bounds.** `rm_upload_bytes` (`rm_pure.c`) decides every upload: w
  and h positive, each at most `RMB_MAX_TEXTURE_SIDE` (16384, Metal's
  limit; the shim's is 8192, but the device's own limit refuses nothing
  a GL driver on this hardware takes), and w times h times 4 within the
  staging ring, checked by division before the product is formed. The front end calls it
  before it converts or scales anything (`R_Upload8` before
  `R_Convert8to32`, `R_Upload32` before the light scale, `DrawStretchRaw`
  before the palette conversion), and the back end again before it
  stages; a refused upload is skipped and counted (`uploads skipped` in
  `metal_stats`), its image slot stays free. With a 64 MB ring the
  largest upload is 4096 by 4096 texels; gl1 has no such limit, and no
  image of the game data comes near it. `mtl_ring_alloc` refuses an
  allocation larger than the rest of the ring without moving its head.
  Every failed `rmb_texture_upload` frees the id it was given, so a
  caller that forgets its id on 0 (the image slot, the cinematic's
  texture) loses none; a forced-failure build of a scratch copy showed
  5,000 failed uploads leaving no id taken. A refused image is not remembered: a later `R_FindImage` of the same
  name reads and decodes the file again (and is refused and counted
  again). gl1 has no such memory either, for a missing image or any
  other: its `R_FindImage` looks only through the loaded images before
  it calls the loader, so `ref_metal` keeps gl1's behaviour.

Choices made where the design left room:

- The 2D vertex is the shim's layout (float4 position, float2 uv, float4
  colour, 48 bytes), not section 4's float2 position and rgba8 colour, so
  the vertex function computes exactly the shim's `mvp * pos` and the
  colours reach the fragment function as the shim's floats.
- The shaders specialise the texture environment and the alpha test by
  function constants. An opaque image's texels have alpha 255, so
  `GL_REPLACE` takes the texel's alpha; the shim keeps the vertex alpha
  there, which differs only for a vertex alpha below 1 with replace,
  which gl1's 2D code does not draw.
- `metal_stats` gains draws, skipped draws, uploads, skipped uploads,
  pass splits, pipelines and pipelines created after init. Every caller's
  buffer is `RM_STATS_LINE` (512 bytes; as built by N4, 768: see section
  19); the host test formats the
  longest line, every counter at its largest, into it.
- `Swap_Init` runs in `RI_Init` as in gl1: the loaders in `files/` call
  `LittleShort`, and the `ASAN=1` build crashed in `PCX_Decode` without
  it.
- The shim's objects have no header dependencies (the Darwin `CFLAGS`
  carry no `-MMD`), so a build from before the move must remove
  `build/release/ref_gl1_metal/` once; otherwise `mgl_draw.o` and
  `mgl_layer.o` still reference `mgl_mat_mul` and `mgl_ring_alloc` and
  the link fails.

Measured on the build VM (T0), base `4175e8cc` (its `src/` is that of
`beb6bb9e`, where the `gl1-metal` references were recorded), head
`11dfcbff` for the pins, load averages 7.7 to 31.9 (a shared host),
every record with `MTL_DEBUG_LAYER=1`:

| What | Result |
|---|---|
| `compare metal cinematic --ref gl1-metal` (`PINS_DEMO=idlog.cin PINS_EVERY=7`, tight values), three release records (`--run 2`, `--run 3`) | each: 12 frames ok, worst score 0, worst bad 0; every frame byte-identical to the reference; no validation message, no failed command buffer; teardown `0 live objects`, `0 unreleased` |
| the same record with the `ASAN=1` build (`PINS_BIN=debug/quake2`) | 12 frames ok, score 0, bad 0, no sanitizer line |
| `metal_stats 1`, the cinematic outside the harness (the harness latches the command line) | 12 captured frames, each line `12 pipelines, 0 created after init`, 0 skipped draws, 0 skipped uploads, 0 pass splits |
| `gl1-metal` `hud2d`, `cinematic`, `world` after the move against before it (`--ref-id`, `--threshold 0 --bad-threshold 0`), at the move's commit (recorded before the branch was rebased onto `4175e8cc`) and again at the head | 23, 12 and 23 frames, score 0, bad 0, every frame byte-identical |
| `tests/check-metal-shim.sh` before and after the move | `501 checks, 0 failed` both times; shim coverage unchanged (54 direct, 5 by pointer, shim defines 60) |
| `record metal hud2d` (N1's acceptance) | 23 frames, each a single colour, 255, 0, 128 (pics are N3's); 54 textures made and released |
| `tests/check-ref-metal.sh` | host test 106 checks, 0 failed; 72 vocabulary mutants refused; build, metallib, `otool -L` and the other-OS refusal checked |

After the review rework (source at `2f9c58b9`, with the per-side bound, the freed
ids, the six texture-mode flags of gl1's `RI_BeginFrame`, gl1's
mode-change filter for a mipmapped image on `r_nolerp_list` as
`rm_image_sampler`, one `RMB_FRAMES_IN_FLIGHT`): `tests/check-ref-metal.sh`
129 checks, 0 failed; `tests/check-metal-shim.sh` 501 checks, 0 failed;
`MTL_DEBUG_LAYER=1 PINS_DEMO=idlog.cin PINS_EVERY=7` records of `gl1-metal`
and `metal` at that source, `compare metal cinematic --ref gl1-metal
--threshold 0.005 --bad-threshold 0.001`: 12 frames, 0 failed, worst 0,
worst bad 0; the `metal` log holds only `Metal API Validation Enabled`
and teardown `0 live objects` (texture 19/19, buffer 5/5).

The implementer did not run the full gate (`scripts/test.sh`): the host
limits of this card keep it to the orchestrator, who runs it before
merge; the checks above are its parts that this change touches. The
change is about 2.6 times the card's estimate of about 1,000 lines
(about 2,900 lines added at the first review; less the roughly 350 of
the move of section 8, about 2,600): the estimate counted the 2D pipeline and the cinematic,
not the registry that `DrawFindPic` needs (`rm_image.c`, gl1's
`R_FindImage`, `R_LoadPic`, the upload paths and `R_TextureMode`), the
Objective-C back end's staging ring, texture table, split and twelve
pipeline states (`rmb_resource.m`), the counters of `metal_stats`, and
the host-test cases and as-built text for each bound.

Left for N3: drawing pics and characters (`DrawPicScaled`,
`DrawPicScaledCol`, `DrawStretchPic`, `DrawCharScaled`, `DrawTileClear`),
the scrap and its uploads, `Draw_InitLocal` (conchars), gl1's buffered
2D quads (`R_Buffer2DQuad`) and with them the texture environment
`GL_MODULATE` for coloured pics; the built-in textures (`r_notexture`,
the particle texture) with N4 and N9 (section 18). After a split the next pass is a
2D pass; reopening a 3D pass there (with its depth kept) is owed by the
first card that rewrites a texture inside the 3D pass (N5). (As built by
N5: a split inside the 3D pass reopens it with colour, depth and stencil
loaded: see section 20.)

## 18. As built: N3, pics, characters, the scrap and the HUD (TASK86)

What exists:

- **The 2D draws.** `rm_draw.c` has `DrawCharScaled`, `DrawStretchPic`,
  `DrawPicScaled`, `DrawPicScaledCol` and `DrawTileClear` with `DrawFindPic`
  and `DrawGetPicSize` moved from `rm_main.c`, and `RM_InitDraw` loads
  `conchars` (gl1's `Draw_InitLocal`). The quad arithmetic is plain C in
  `rm_pure.c` (`rm_char_quad`, `rm_pic_quad`, `rm_tile_quad`,
  `rm_tint_color`), each function the body of gl1's, host-tested against
  hand-worked values.
- **The batch.** gl1 queues characters, stretched pics, tiles and the
  atlas pics of `DrawPicScaled` in `gl_buf` (`R_Buffer2DQuad`) and draws
  it when the texture changes, when it is full and where it calls
  `R_ApplyGLBuffer`. `ref_metal` keeps that order, because it is visible
  in the frames, with one difference since TASK390 (#1680): a fill
  (`RDraw_Fill`) draws the batch first, so it lies over the characters and
  pics queued before it. In gl1 it appeared under them. The cinematic
  still does not flush the batch, as in gl1. The batch
  (`RM_Flush2D`) is flushed at the start of `RenderFrame`, in
  `EndFrame`, before a screenshot's readback, in `DrawFill` and
  `DrawFadeScreen`, and before a non-atlas `DrawPicScaled` and a `DrawPicScaledCol` draw at
  once. It holds `RM_BATCH_QUADS` (1024, gl1's 4096) quads of one
  texture and sampler; `rm_batch_fits` decides every add (a full batch is
  drawn first, never written past) and `rm_quad_indices` makes the
  indices (the 16-bit limit, the index capacity). `rmb_draw_2d_quads` in
  `rmb_encode.m` draws a batch as one indexed draw through the same
  ring path as `rmb_draw_2d` (a shared static function; no new pipeline
  class, the `2d` pipelines of N2 are used: replace with the alpha test,
  and modulate for `DrawPicScaledCol`).
- **The scrap.** `rm_scrap.c` is gl1's four 256 by 256 atlases (the first
  two without filtering) with `Scrap_AllocBlock` and `Scrap_Update`. The
  allocator (`rm_scrap_alloc`, gl1's `CommonAllocBlock`: same spots,
  including that a block never starts in the last w columns) and the copy
  (`rm_scrap_copy`) are in `rm_pure.c` and bounded: a block wider than
  the atlas, an empty or negative one, a copy that leaves the atlas, is
  refused and writes nothing (gl1 computes `alloc_width - w` unsigned).
  Each atlas is a back end texture made when the first block is placed in
  it; a dirty atlas is light-scaled (gamma only, as gl1's `R_Upload32` of
  an image without mipmaps) and rewritten through the upload command
  buffer when a draw finds it dirty (made again when a failed upload
freed it, see Bounds below). An atlas's sampler is nearest for
  the first two and with `r_2D_unfiltered`, flat otherwise, decided at
  draw time (gl1 decides it at upload; the two differ only when
  `r_2D_unfiltered` changes after a pic is queued and nothing rewrites
  the atlas).
- **Changes in N2's `rm_image.c`** (the card said not to touch it; gl1
  puts the scrap in `R_LoadPic`, so the minimum is there): the scrap
  branch of `R_LoadPic` (`R_LoadScrap`, for `it_pic` of at most 128 by
  128, on the same conditions as gl1, including `r_nolerp_list` and
  `r_2D_unfiltered` choosing the unfiltered atlases), the coordinates
  left to the atlas, `R_ShutdownImages` not freeing an atlas's texture
  per image, `Scrap_Init` in `R_InitImages`, and `R_LightScaleTexture`
  no longer `static`. The card is therefore M, not L.
- **Not done here.** The built-in textures (`r_notexture`, the particle
  texture) are not made: nothing draws them before the world (N4) and
  particles (N9), and a texture nothing samples would only be an object
  to account for.

Bounds: the scrap allocation and copy, the batch capacity and the index
count are plain functions with host-test cases of oversized counts (an
atlas block wider than 256 or of 1,000,000, a quad count of 16,385 and
`INT_MAX` of a batch, a copy at `x = INT_MAX`); overflow is a flush or a
skipped draw (`draws skipped` in `metal_stats`), never a write past the
end. A failed atlas upload frees its id and leaves the atlas dirty. A
scrap image keeps its atlas index (`scrapnum`, its `texnum` is
`RM_TEXNUM_SCRAP`), not the atlas's texture id, and every draw looks the
texture and sampler up through the scrap (`Scrap_Texture`,
`Scrap_Sampler`), so an id freed by a failed upload and taken by the next
texture made is never drawn for a pic: the pics on that atlas draw
nothing (a pic whose atlas has no texture is a counted skip, enforced in
the back end by `rm_pipe_2d_textured`: a textured pipeline without a
texture is never encoded, and `Scrap_Update` flushes the pending batch
before it rewrites any atlas) until the next `Scrap_Update`, which makes a
dirty atlas without a texture again (an upload with id 0;
`rm_scrap_needs_upload`) instead of passing over it, so a transient
failure heals at the next draw of a scrap pic. `R_ShutdownImages` keys
on the image's scrap flag, not its id; the atlases are freed once, by
`Scrap_Shutdown`. Proved with a scratch build (not committed) whose first
atlas upload is made to fail and whose next upload, a red 4 by 4
texture, takes the freed id (1): `hud2d` 23 of 23 at score 0 and bad 0
against `gl1-metal`, the log showing the atlas made again; the same
injection into the code before this fix (images holding the id, the
dirty atlas skipped) draws the console characters of atlas 0 in the red
texture in 5 of 23 frames (worst score 0.000841, bad 0.002917) and never
makes the atlas again.

The frame ring (`RMB_RING_BYTES`, now in `header/rmb.h`) was 4 MiB and
is 8 MiB per frame in flight (24 MiB for the three). A batched quad takes
4 vertices of 48 bytes and 6 16-bit indices, 204 bytes; a full batch of
1024 quads takes 196,608 bytes of vertices and 12,288 of indices
(both multiples of the ring's 256-byte alignment), 208,896 bytes, so
4 MiB held 20 full batches (20,480 quads) and 8 MiB holds 40 (40,960);
a draw that does not fit what is left is skipped whole and counted. The
most characters one frame queues is a full console: its text is at most
`CON_TEXTSIZE` (32,768) characters at any resolution and console scale
(`con.totallines` is `CON_TEXTSIZE / con.linewidth`), plus the input
line, the download bar and the backscroll arrows (a line each,
`con.linewidth` at most `MAXCMDLINE - 2`, 1022) and 28 characters of
version and date: at most 35,862 quads. At 4K with `r_consolescale 1`
the line is 478 characters and the text 68 lines, 33,966 quads, which
the 4 MiB ring did not hold (the last 13,486 characters of such a frame
would have been skipped). The 8 MiB ring holds the worst console with
5,098 quads (about five batches) to spare for the status bar, the
centre print and the notify lines, all of them on one sheet or atlas
and batched. `test_ring_console` in the host test holds these numbers
through `mtl_ring_alloc`, the ring's own allocator (a 4 MiB ring fails
it), and that the quads past the ring's end are skipped, not written.

Measured on the build VM (T0), source `308d8073` (the pins; later commits
change tests and documents only), load averages 17.7 to 26.1 (a shared
host), every record with `MTL_DEBUG_LAYER=1`, references recorded at that
commit in a private store:

| What | Result |
|---|---|
| `compare metal hud2d --ref gl1-metal --threshold 0.005 --bad-threshold 0.001`, three release records (`--run 2`, `--run 3`) | each: 23 frames ok, worst score 0, worst bad 0 (the 23 frames differ from each other; the HUD, the crosshair and the status numbers are drawn over the `r_clear` colour) |
| the same record with the `ASAN=1` build (`PINS_BIN=debug/quake2`, `PINS_TRACE=0`) | 23 frames ok, score 0, bad 0, no sanitizer line |
| `compare metal cinematic --ref gl1-metal` (`PINS_DEMO=idlog.cin PINS_EVERY=7`) | 12 frames ok, worst score 0, worst bad 0 |
| validation and teardown, the four `hud2d` records | `engine.log` holds only `Metal API Validation Enabled`; teardown `0 live objects` (texture 6/6, buffer 5/5), `0 unreleased`, `0 unmatched` |
| `metal_stats 1`, `hud2d` outside the harness | every one of the 24 lines `12 pipelines, 0 created after init`, `0 draws skipped`, `0 uploads skipped`; 2,121 draws and 10 uploads over 707 frames, 0 pass splits |
| mutants of the host test | 28 mutants of the pure code (the allocator's loop bound, strictness, height check, raised columns and result; the copy's bounds, pitch and sign; the character mask, space test, top clip, column, scale and row ratio; the pic factor; the tile's clip, ratios and offset bound; the batch's overflow-safe sum, zero add and cap; the indices' capacity, 16-bit bound and second triangle; the tint's alpha and blue) all fail it; two cases (a non-square atlas block, a non-square tile) were added after the first run left one mutant alive |
| mutants of the atlas state (review rework) | 15 mutants of `rm_scrap_needs_upload` (always, never, the old skip of a missing texture), `rm_scrap_texture` (each bound, the count against the table size, the result) and `rm_scrap_sampler` (each bound, the no-filter count, the cvar, both classes) all fail the host test without sanitizers (an unrefused index -1 reads a guard entry) |
| a mutant of the front end, `RM_Flush2D` removed from `EndFrame`, one `hud2d` record | 2 of 23 frames over the threshold (worst score 0.0134, bad 0.0315), so the pin does see the order of the flush |
| `tests/check-ref-metal.sh` | host test 201 checks, 0 failed; 72 vocabulary mutants refused; `ref_metal` built (after the review rework: 227 checks, and the flush points below) |
| the flush points, by source inspection (review rework) | `tests/check-ref-metal.sh` (d) requires `RM_Flush2D();` as a statement, outside comments, in `RI_RenderFrame` before `rmb_pass_3d`, in `RI_EndFrame` before `rmb_frame_end` and in `R_ScreenShot` before `rmb_read`, and fails when a function is not found; its 12 scratch mutants (each flush removed, commented out, moved after the call, the function renamed) are refused, and scratch copies of the tree with each of the three flushes deleted fail the check, naming the function |

Menu and console screens have no pin. The shim's `screenshot` command
(`ref_gl1` built with `WITH_METAL_SHIM=yes`) writes an all-black image on
a frame that draws 2D only (four of four attempts at review: the
console, the main menu, the options menu and the quit screen; card
FIX42), so it gives no reference there. Those screens were judged by
viewing `ref_metal`'s own screenshots of the same four states (the
console background and text, the faded console under the menu, the menu
pics and the cursor), not by a comparison against the shim.

The implementer did not run the full gate (`scripts/test.sh`): the host
limits of this card keep it to the orchestrator; the checks above are
its parts that this change touches. The change is about 1,170 lines
added against the card's estimate of about 600: the estimate counted
`rm_draw.c` and the scrap, not the bounded pure functions with the
host-test cases and mutant rework (about 490 of the lines are the pure
functions, their declarations and `rm_host_test.c`), the batch draw in
`rmb_encode.m`, and the `rm_image.c` hooks.

Left for N4 and later: the built-in textures with the world and the
particles, and the sampler of an atlas after a change of `r_2D_unfiltered`
(here it follows the cvar at once; gl1 sets an atlas's filters when the
atlas is uploaded and in `R_TextureMode`'s loop over the images, and no
scenario changes the cvar).

## 19. As built: N4, world geometry, fullbright surfaces and the screen blend (TASK87)

What exists:

- **Registration** (`rm_model.c`, `header/model.h`, from `gl1_model.c`):
  `Mod_ForName`, `Mod_LoadBrushModel` with `Mod_LoadFaces`,
  `Mod_LoadLeafs`, `Mod_LoadMarksurfaces`, `Mod_LoadSubmodels`,
  `Mod_CalcSurfaceExtents`, the shared loaders of `files/models.c` for the
  rest, `RI_BeginRegistration`, `RI_RegisterModel`, `RI_EndRegistration`
  (gl1's rule: models and images are freed only when either table runs
  short; N2 freed the unused images at every registration) and
  `modellist`. Alias and sprite models load through `files/models.c` and
  are not drawn (N7). The warp subdivision (N6) and the lightmaps (N5) are
  not built; a surface has no `glpoly_t`.
- **The retained buffers** (section 9), built once per map after the faces
  are loaded: a vertex buffer of gl1's `LM_BuildPolygonFromSurface`
  values for every surface, sky and warped ones included (unwarped), a
  `uint32` index buffer of the fans in gl1's `R_SetBufferIndices` order,
  and one 48-byte record per surface (normal flipped for `SURF_PLANEBACK`,
  material class, texinfo flags, image slot, lightmap slice -1 and an empty
  rectangle until N5, styles, index range), all in surface order, so each
  submodel's index range (`firstindex`, `numindices` of its `model_t`) is
  contiguous. The buffers are private, written by a blit on the upload
  command buffer from a shared copy (`rmb_buffer_static`); the CPU copies
  stay (the frame's indices are copied from them, and N6 needs the
  vertices). The lightmap coordinates use `light_s` and `light_t` of 0
  until N5 places the surfaces.
- **The view** (`rm_main.c`): `R_SetupFrame`, `R_SetFrustum` of
  `files/surf.c`, and gl1's `R_SetupGL` and `R_SetPerspective` as pure
  functions of `rm_pure.c` (`rm_view_rect`, `rm_view_matrix`,
  `rm_projection` with `gl1_waterwarp`'s under-water wobble), each matrix
  built through `common/mtl_matrix.c` in the shim's order (each product on
  the right, the projection on the identity), the draw's product
  `projection * modelview` as the shim's `mgl_mat_mul`.
- **The world** (`rm_surf.c`, from `gl1_surf.c`): `R_MarkLeaves` (the
  bounded PVS below), `R_RecursiveWorldNode`, the texture chains of gl1's
  multitexture path (which gl1 takes on the reference, with the lightmap
  unit left off under `r_fullbright`), `R_DrawWorld`. A chain is one
  indexed draw of the vertex buffer, its surfaces' fans copied in chain
  order into the frame ring; the `world_tex` pipeline returns the texel
  (gl1's `GL_REPLACE` at colour 1), depth `LEQUAL` with writes, GL's
  front faces culled with `r_cull` (counter-clockwise front, as the shim
  sets it), the viewport from the refdef. Sky and translucent surfaces
  (at the walk), warped surfaces (the chains' second loop) and flowing
  surfaces (opaque, which gl1 scrolls) are not drawn and are counted.
- **The screen blend** (`R_PolyBlend`): `rm_polyblend` decides as gl1
  (`gl_polyblend`, the alpha) and gives the colour times `sw_gamma`; one
  quad of gl1's four vertices through the blend modelview and the view's
  projection, the blended `color` pipeline, no depth test, the 3D pass's
  last draw.
- **`r_notexture`** (`rm_misc.c`, gl1's `R_InitParticleTexture` without the
  particle texture, N9): made at init, marked in use by
  `R_FreeUnusedImages` as gl1 does, handed to `Mod_LoadTexinfo` as the
  fallback of a texture that does not load, freed with the other images at
  shutdown.
- **`metal_stats`**: the per-frame line ends with the skipped surfaces of
  the last view by class (`skipped surfaces: N sky, N warped, N
  translucent, N flowing`); a per-map line at registration gives the
  vertex, index and record counts and bytes. `RM_STATS_LINE` is 768
  bytes (the longest line is host-tested). 14 pipeline states (12 2D,
  `world_tex`, `color`) and two depth-stencil states are built with the
  context.

Bounds (section 2, "Inputs and bounds"). What the shared loaders already
check is not repeated: a lump's size against its record size, a node's
plane and children, `Mod_LoadNodes`' leaf numbers; gl1's own checks of a
face's plane and texinfo, a leaf's marksurfaces and a marksurface's
surface are kept. Added, before a loader or the buffer builder reads the
data, each through a plain function of `rm_pure.c`:

- every lump inside the file and at an offset that is a multiple of 4
  (the loaders read its records' `int` and `float` fields in place), and
  the header inside the file (`rm_lump_ok`). This is a deliberate
  difference from gl1, gl3, soft and the server's collision loader, which
  load such a map, so a `ref_metal` client would refuse a map they accept;
  the stock compiler pads every lump to 4 bytes, and all 109 maps of the
  stock game and the three mission packs pass the check (measured in
  review); the refusal removes misaligned reads of `int` and `float`
  fields. FIX118 gave the rule to every renderer and FIX496 took it out of
  all of them: the records are read at any address;
- the counts the loaders size arrays by within `files.h`'s limits (nodes,
  planes, vertices, edges, surfedges, leaf faces, leafs, faces, texinfos,
  models; lighting and visibility bytes), so `Mod_LoadNodes`' arrays of
  `MAX_MAP_LEAFS` and the hunk size cannot overflow;
- a texinfo's texture name terminated within its 32 bytes and every
  `nexttexinfo` chain inside the lump and ending or returning to its start
  (`Mod_CheckLumps`; `Mod_LoadTexinfo` follows them unchecked and
  counts each chain in a loop that never ends on a cycle that misses its
  start);
- the visibility header's offsets inside the lump before
  `Mod_LoadVisibility` swaps them in place (`Mod_CheckVis`), and every
  PVS and PHS offset inside it after; the PVS row is decompressed by
  `rm_decompress_vis`, bounded at both ends, instead of `files/pvs.c`'s
  `Mod_DecompressVis`, which reads and writes unbounded; a leaf's
  cluster below the cluster count and its area inside the client's area
  bits (`rm_leaf_ok`), and its contents not `CONTENTS_NODE`
  (`rm_leaf_contents_ok`: `Mod_SetParent`, `Mod_PointInLeaf` and the walk
  would take the leaf for a node and its marksurface fields for children);
- a world with at least one node and a model 0 whose head node is one of
  them (`Mod_CheckNodes`), before `Mod_LoadNodes` (an empty node lump
  left the node array empty and aliased by the next hunk allocation);
- the raw node lump a tree from node 0 before `Mod_LoadNodes` links it
  (`Mod_CheckNodes`): node 0 is no node's child, every other node is a
  child at most once, every node child is below the node count and every
  leaf child below the leaf count. The nodes reachable from node 0 are
  then a tree, visited once each by `Mod_SetParent`, `Mod_NumberLeafs`
  and the walk (a node named twice chained its surfaces twice, which made
  the chain a loop);
- a face's edges (at least 3, inside the surfedges), each surfedge's edge
  and both of its vertices (`Mod_CheckFaceEdges`), before
  `Mod_CalcSurfaceExtents`;
- a node's surfaces inside the map and in no other node (`Mod_CheckNodes`:
  a surface in two nodes would make its texture chain a loop; the second
  loop of `R_DrawTextureChains` is bounded by the surface count as well,
  as the first is by the index capacity, in defence in depth), a
  submodel's faces inside the map (`Mod_CheckNodes`); a negative headnode is
  a leaf and is accepted as gl1 accepts it (base2's `*15`; N8 must not
  mark lights from it);
- the buffers' counts and bytes (`rm_world_add`: surfaces, vertices and
  indices against `MAX_MAP_FACES`, `MAX_MAP_SURFEDGES` and three times
  that; `rm_world_bytes`: each product against `RMB_STATIC_MAX_BYTES`, 32
  MB, by division) before anything is allocated, and each fan against
  the index buffer's capacity (`rm_world_fan`) as it is written;
- a lighting offset outside the lump gives no samples (gl1 points past
  the lump), for N5 to bound.

A failed check frees the model (hunk, file, buffers) and drops with
`ri.Sys_Error(ERR_DROP)`. A shared loader refuses the same way, but its
drop longjmps past `Mod_ForName` with the slot named and half-filled; a
slot therefore carries a `loaded` flag, set last, after every loader and
check has returned (`rm_slot_state` decides empty, unfinished or loaded).
Only a loaded slot is handed out: an unfinished one is freed completely
(world buffers, the hunk after `Hunk_End`, the file) at the next
`Mod_ForName` or `RI_BeginRegistration`, before any hunk is begun, and the
map is loaded afresh, so a refused map leaves nothing drawable behind.
Exactly: after a drop inside a shared loader one hunk, one file buffer and
the world's retained buffers stay allocated until the next registration,
model lookup or shutdown (`Mod_FreeAll`), where they are freed once
(measured in review: constant over 1,000 repeated failing registrations).

Because the node lump is checked to be a tree before `Mod_LoadNodes`, the
recursion of `Mod_SetParent` and `Mod_NumberLeafs` (`files/models.c`) on
a node cycle or a shared child cannot happen in this renderer; its depth
on a valid chain of up to `MAX_MAP_NODES` nodes is gl1's: a legal map at
the node limit recurses 65,536 levels in the world walk, about 7.0 MiB of
the main thread's 8 MiB stack with release flags, as in gl1; a bound
belongs to FIX43 (#216). FIX43 (#216) stays open for the shared loader itself and for the other renderers,
which do not make this check.

Choices made where the design left room:

- **The vertex is 48 bytes, not packed** (32 as N4 built it; TASK120 added
  the face's lightmap rectangle, four floats at offset 32, for the filtered
  lightmaps). The float3 position is at offset
  0 with w = 1 stored after it, then the two coordinate pairs. With the
  packed 28-byte vertex the vertex function widened the position with a w
  of 1 (a constant or a uniform, both tried), and 21 of the 23 frames of
  `world-fullbright` differed from `gl1-metal` (score up to 0.000017, bad
  up to 0.000046): texels moved on 0.1 to 1 percent of the pixels,
  scattered along the bands where the mip level changes, from clip
  coordinates differing in the last bits. Reading one float4 from the
  buffer, as the shim's vertex function does, brought 15 of the 19 judged
  frames to score 0 and bad 0. An acceleration structure reads the float3
  at offset 0 with a vertex stride of 48 bytes (`RM_WVERT_STRIDE`, which RT1
  uses, not a number); the screen blend's
  positions are float4 too.
- **A frame `r_clear` does not clear starts black**, as on the shim (its
  first pass of a frame clears to black, "so a frame is reproducible"),
  not on the last frame as N1 chose (section 16): the world's T-junction
  cracks show what is under them, which made a pixel of frame 16 differ.
  `rm_color_load` takes the frame's first pass.
- The skipped-surface counts end the existing per-frame line rather than
  adding a line per frame; the per-map line is a line of its own.

Measured on the build VM (T0), source `04c99db2` (the pins; later commits
change documents and comments only), load averages 2.7 to 10.9 (a shared host), every
record with `MTL_DEBUG_LAYER=1` and `PINS_TRACE=0`, references recorded at
that commit in a private store:

| What | Result |
|---|---|
| two `gl1-metal` records of `world-fullbright` (`--run 2`), `--threshold 0 --bad-threshold 0` | 23 frames, score 0, bad 0 |
| frames excluded by section 11 (`metal_stats 1`: a sky, warped, translucent or flowing surface skipped) | 19 (9 sky, 3 translucent), 20 (3 translucent), 21 (31 sky, 32 translucent), 22 (9 sky, 3 translucent); frames 0 to 18 skip none |
| `compare metal world-fullbright --ref gl1-metal --threshold 0.005 --bad-threshold 0.001`, three release records | each the same: frames 0 to 20 ok (19 judged, 2 excluded but passing); 15 at score 0 and bad 0, frames 0, 1, 10 and 16 at score 0.000000 and bad 0.000003, 0.000010, 0.000013 and 0.000003; frames 21 (0.055006, bad 0.266624) and 22 (0.000631, bad 0.001859) over, both excluded |
| the same with the `ASAN=1` build (`PINS_BIN=debug/quake2`) | the same numbers, no sanitizer line |
| frames 21 and 22, viewed | 21: the sky (black where `gl1-metal` draws the sky box) and the translucent water at the bottom left (the floor under it shows); 22: the sky in the top left corner. Both N6's |
| the residual pixels of frames 0, 1, 10, 16, viewed | 2, 5, 6 and 3 pixels, 2 by 2 quads and short runs inside surfaces, colour differences of 2 to 16 levels; unchanged by drawing the chains in reverse order (a scratch build), so not the draw order |
| the same four frames, by the correctness review's hand runs of both renderers with `+set gl_texturemode GL_NEAREST` and again with `GL_LINEAR` (no mip chain sampled; each run differs from the mipmapped record on about 280,000 pixels of frame 1, so the mode took effect) | frames 0 to 20 identical (0 pixels) in both modes. That rules out the index order within a surface, the fan's triangle split, coverage and T-junction cracks, depth mapping and precision, the s and t arithmetic at load (`gl1_lightmap.c`'s expression order) and the bilinear weights; the cause is the mip level chosen for single 2 by 2 quads at a level transition under `GL_LINEAR_MIPMAP_NEAREST`. Which last-bit difference feeds that choice (the two vertex or fragment functions compile differently) is not established |
| the screen blend, by a scratch run of `metal` with `+set gl_polyblend 0` against the same references | frames 5, 8, 11 and 16 over (bad 0.84 to 0.98 of the pixels), frame 3 at score 0.004944: the blend changes 5 of the 19 judged frames (3, 5, 8, 11, 16), and with it drawn all of them pass; no frame is excluded for it. The first text of this row also counted frames 2, 6, 9, 12, 14, 15 and 17 as carrying a blend; the correctness review compared the `gl_polyblend 0` frames with a `metal` record of the same build pixel by pixel, and those seven differ on 0 pixels (frames 3, 5, 8, 11 and 16 on 299,952 to 303,768 of 307,200) |
| `compare metal hud2d` and `compare metal cinematic` (`PINS_DEMO=idlog.cin PINS_EVERY=7`) against `gl1-metal` at the same commit | 23 and 12 frames, score 0, bad 0 |
| validation and teardown, every record above | `engine.log` holds only `Metal API Validation Enabled`; teardown `0 live objects` (texture 223/223, buffer 8/8 for `world-fullbright`), `0 unreleased`, `0 unmatched` |
| `metal_stats 1`, `world-fullbright` outside the harness | every one of the 24 lines `14 pipelines, 0 created after init`, `0 draws skipped`, `0 uploads skipped`, `0 pass splits`; 19,235 draws over 707 frames |
| the per-map line, the map of `demo1.dm2` | `maps/base2.bsp`: 44,502 vertices (1,424,064 bytes), 77,568 indices (310,272 bytes), 9,323 surface records (447,504 bytes) |
| a map change (`map base1`, then `map base2`, a scratch config) | base1: 37,577 vertices (1,202,464 bytes), 65,301 indices (261,204 bytes), 7,905 records (379,440 bytes); `imagelist` after each map lists ` W   8   8 RGB: ***r_notexture*** (8x8)`; teardown `0 live objects` |
| timedemo, the release records | `metal` 1092 to 1113 fps, `gl1-metal` 444 to 462 fps (689 frames); `ASAN=1` `metal` 462 fps |
| `tests/check-ref-metal.sh` | host test 359 checks, 0 failed (with N3's rework cases); 386 after the review rework |
| mutants of the world's pure code and of what it takes from `files/surf.c` | 45 mutants (the material order, the normal flip, each limit and division of the size arithmetic, the fan's order, capacity and 32-bit bound, the range, lump, face, surfedge, leaf, area and texinfo-chain checks, the PVS decompression's run cut, input end and output size, the viewport flip, each rotation, the translation, the wobble, `gl_znear`'s floor, `r_farsee`, the blend's alpha test and gamma, the per-map line, the skipped counts, the black first pass; `R_SetFrustum`'s angles and distances, `R_CullBox`'s side and planes, `R_TextureAnimation`'s step and negative frame) fail the host test (five cases were added after the first run left five alive; two mutants are equivalent and were dropped: `ceil` for `floor` in gl1's viewport formula, which is the identity on integer rectangles, and the `gl1_waterwarp` guard, whose wobble is 0 when it is 0). That list did not cover every form it names: the correctness review's 47 mutants of `rm_pure.c` left six alive (`rm_world_bytes`' index and record products without their division, `rm_world_fan`'s exact fit and its 32-bit base bound, the last surface of `rm_mark_once`'s range, `rm_decompress_vis` reading one byte past its input); the review's six cases were added and each of the six now fails (the last under ASAN, a stack-buffer-overflow) |
| mutants of the review rework's checks | 16 mutants of `rm_node_tree_ok` (the root test, the node bound, the seen test and its mark, the leaf bound, the scratch clear, the empty lump), `rm_leaf_contents_ok`, `rm_world_head_ok` (each bound), the lump alignment and `rm_slot_state` (each state): 15 fail the host test; one is equivalent (`numnodes >= 1` dropped from `rm_world_head_ok`, implied by `0 <= headnode < numnodes`) |

After the review rework (source `fe3ad284`, the load-state, leaf, world
head, node tree and lump alignment checks), in a private store with
`PINS_TRACE=0` and `MTL_DEBUG_LAYER=1`: `compare metal world-fullbright
--ref gl1-metal --threshold 0.005 --bad-threshold 0.001` gives the same
numbers as above (frames 0 to 20 ok, the same four frames at bad 0.000003
to 0.000013, 21 and 22 over and excluded); `hud2d` 23 of 23 and
`cinematic` 12 of 12 at score 0 and bad 0; a hand run of `map base1`
then `map base2` with `metal_stats 1` prints the two per-map lines above
and tears down with `0 live objects` (texture 295/295, buffer 10/10), `0
unreleased, 0 unmatched`. A scratch harness linking `rm_model.c`,
`rm_surf.c`, `rm_pure.c` and the shared loaders under ASAN and UBSAN
refuses a map whose shared loader drops on the first and on the second
registration of the same name (no slot handed out, no hunk or file held
past the next registration), a leaf with a node's contents, an empty node
lump, and a node named twice (no hang); 600,000 mutated inputs (two
seeds, node children and leaf contents mutated too, one alarm per input)
gave no sanitizer report and no hang.

The texture used for a surface whose image did not load is `r_notexture`
by `Mod_LoadTexinfo`'s fallback argument; the game data has no such
surface, so no frame shows it.

Files changed outside the card's scope list, each needed by it: the
`Makefile` (`ref_metal`'s object list gains `rm_model`, `rm_surf`,
`files/models`, `files/pvs`, `files/surf` and the hunk of
`backends/unix/shared/hunk.c`, now linked into the renderer),
`tests/check-ref-metal.sh` (the host test's link line, with the two
`YQ2OSTYPE` and `YQ2ARCH` names, the shim's `mgl_raster.c`, `files/surf.c`
and `shared.c`), the new host shim `tests/metal/rm_host_shim.c`, and the
headers `header/rmb.h`, `header/local.h` and `header/model.h`, beside
`rm_pure.c`, `rm_image.c` and `rm_misc.c`.

The implementer did not run the full gate (`scripts/test.sh`): the host
limits of this card keep it to the orchestrator; the checks above are its
parts that this change touches. The change is about 3,700 lines added
against the card's estimate of about 1,150 (earlier cards ran about 2.5
times theirs). About 1,000 of them are gl1's registration, walk and view
code copied into `rm_model.c`, `rm_surf.c` and `rm_main.c`; the bounds
the shared loaders leave open (the lump, count, texinfo, visibility, edge
and node checks with their refusal path) add about 350 to `rm_model.c`
and about 250 to `rm_pure.c`; the back end's static buffers, 3D pipelines,
depth states and two draws about 340; the host test about 550 (one or
more cases per check, the shim's raster and `files/surf.c` linked in);
`rmb.h` about 270 of declarations with their contracts. The card was not
cut into two slices: the measurement that set the vertex layout needed
the drawing, and both halves were done when the size was counted.

Bounds the later cards must add before the first use (security review of
N4): a submodel's negative head node is a leaf, `-1 - headnode`. (As
built: `Mod_CheckNodes` refuses a head that is neither a node nor a leaf
of the map before a lump is loaded, FIX17, and no lights are marked from
a leaf, `rm_bmodel_headnode`, FIX40, #185.) `Mod_CalcSurfaceExtents`
(gl1's code) converts an unbounded float to `int`, so a surface's
`extents` are not bounded; N5 must bound them before they size a
lightmap. (As built by N5: bounded in
`Mod_CalcSurfaceExtents` and again before a lightmap is sized: see
section 20.)

Left for N5 and later: the lightmaps (`light_s`, `light_t`, the slice and
rectangle of the record, the samples' bounds), the warp subdivision and
the sky, warped, translucent and flowing surfaces (N6, which may also
mutate gl1's translucent texinfo images as gl1's walk does), brush
entities and alias models (N7), the clear of the `RDF_NOWORLDMODEL`
rectangle (N7, the player model of the menu), `R_SetLightLevel` (N5), the
particle texture (N9).

## 20. As built: N5, lightmaps, lightstyles, overbright and staged updates (TASK88)

What exists:

- **The slices** (`rm_lightmap.c`, from `gl1_lightmap.c`): at registration
  `Mod_LoadFaces` builds the lightmap of every lit surface (not sky,
  translucent or warped, as gl1) with gl1's block allocator
  (`rm_lm_place` on `rm_lm_alloc`, which is gl1's `LM_AllocBlock`, the
  same loop as the scrap's `CommonAllocBlock`) into a CPU copy of its
  slice, from the base lightstyles gl1 uses there (white 3), and
  `RM_BuildWorld` makes one `texture2d_array` of 128 by 128 `rgba8Unorm`
  slices (`rmb_texture_array`) and writes every slice through the staging
  ring. Slice numbers start at 0 (gl1's block 1); gl1 fills blocks 1 to
  126 at most (its block 0 is the classic path's dynamic block, and its
  last upload drops at 128), so a map may have 1 to 126 slices
  (`RM_LM_MAX_SLICES`). The lightmap coordinates of the retained vertices
  (N4) now use the surface's `light_s` and `light_t`; the surface record
  carries the slice and the rectangle (x, y, width, height). The CPU
  copies belong to the world slot and are freed with it; the array is
  freed with the world's buffers.
- **The build** (`rm_light.c`, `rm_lm_build` in `rm_pure.c`, from
  `gl1_light.c`'s `R_BuildLightMap`): the styles summed in float with
  `r_modulate`, truncated, negative values to 0, scaled down when the
  brightest passes 255, then gl1's minlight table (`gl1_minlight`, made
  at init as gl1 makes it; a change needs `vid_restart`) and gamma table,
  alpha the brightest. gl1's `R_AddDynamicLights` is not copied: it is a
  step of its own between the styles and the store, which N8 adds and RT3
  replaces; until then the CPU copy of every slice is the styles-only
  lightmap the ray-tracing design asks for (section 9), so no second copy
  is kept. `Q_ftol` is replaced by a saturating conversion for values a
  float cannot give an int (a NaN, or a light past 10^9 from a huge
  `r_modulate`); every other value is gl1's.
- **The updates** (`rm_surf.c`, gl1's `R_RegenAllLightmaps`): the walk
  chains every non-warped lit surface into its slice's list; before the
  texture chains draw, a surface whose styles' white changed since its
  build, or that a dynamic light touched this frame or the last
  (`dlightframe`, `dirty_lightmap`), is rebuilt into its slice's CPU
  copy, its cache updated for styles 0 and 32 and up as gl1 does, and the
  joined rectangle of each changed slice (`rm_lm_join`, gl1's
  `R_JoinAreas`) is uploaded (`rmb_texture_region`). gl1's tile-rendering
  copies are left out (section 7). `gl1_dynamic 0` and `r_fullbright`
  stop the updates, as in gl1.
- **The draw** (`world_lm`, `rm_shaders.metal`, `mtl_world_lm` in
  `common/mtl_shader_math.h`): each texture chain is drawn in runs of
  one slice (gl1's `R_UpdateGLBuffer` flushes where the lightmap
  changes), the slice a uniform of the draw, so the vertex keeps N4's 32
  bytes. The fragment is gl1's two units as the shim computes them: the
  diffuse texel replaces the colour, the lightmap texel (linear, repeat,
  no mipmaps: gl1's `LM_UploadBlock` filters, whatever `gl_texturemode`
  says) is applied with `GL_MODULATE`, `GL_REPLACE` under `r_lightmap 1`,
  or `GL_COMBINE` with `GL_RGB_SCALE` under `gl1_overbrightbits` (gl1 sets
  the combine after `R_EnableMultitexture`, so overbright wins over
  `r_lightmap`; `rm_lm_env`). The host test holds `mtl_world_lm` equal to
  the shim's `mgl_texenv_stage` bit for bit on 3,645 texel pairs in the
  five environments. `gl1_overbrightbits` is clamped to 0, 1, 2 or 4 in
  `RI_BeginFrame`, as gl1 does. With `r_fullbright` the chains are drawn
  with N4's `world_tex`, one draw per chain.
- **Dynamic lights** (section 6, N8): `R_PushDlights` and
  `R_MarkSurfaceLights` are gl1's and mark the surfaces each light
  touches; such a surface is drawn with its static lightmap and counted
  (`metal_stats`: `N drawn without their dynamic light` ends the
  per-frame line). A frame with a count above 0 is excluded from
  judgment like one with a skipped surface (section 11). (N8 adds the
  light and removes the count and the rule: section 23.)
- **`R_SetLightLevel`** and `R_LightPoint` (with `R_RecursiveLightPoint`)
  are gl1's. gl1 calls `R_SetLightLevel` without an entity, so
  `r_lightlevel` is 150 (a fault, repaired by FIX538); `R_LightPoint` is
  there for N7's model lighting.
  It is not reached in N5 (`R_LightPoint` returns before the trace
  without an entity). Its bound is in place for N7: the traced point
  lies on a node's plane, not on the face, and the loader bounds the
  texture vectors only through the face's own vertices, so the texture
  coordinates can be anything; `Mod_LightCoords` refuses a coordinate that
  is not finite or whose truncation does not fit an int (where gl1's
  conversion is undefined), then runs gl1's truncation and four checks
  in 64-bit arithmetic, so no difference wraps past them. On every input
  where gl1's arithmetic is defined it accepts the same points with the
  same `ds`, `dt` (a point up to one texture unit outside an edge is
  truncated onto it, as in gl1): there is no deviation from gl1 there,
  and the host test compares the two on 4000 points around the edges.
  A point outside is a miss on that surface and the walk goes on, as
  gl1's.
- **The light counts**: both loops over the refdef's dynamic lights take
  `rm_dlight_count` (clamped to `MAX_DLIGHTS`, which the client already
  caps) and `R_PushDlights` marks with `rm_dlight_bit` (an unsigned
  shift), so a count past 32 neither shifts past the word nor walks past
  the 32 marks.
- **A refused region upload** (`rmb_texture_region` returns 0 when the
  staging ring has no room) leaves its slice's rebuilt surfaces dirty and
  their styles unrecorded (`rm_lm_regen_mark`, decided after the upload),
  so the next frame rebuilds and uploads them again; with every upload
  accepted the result is gl1's.
- **The split** (section 17's debt): `rmb_encode_split` inside the 3D
  pass ends it with depth and stencil stored (the store action is chosen
  when a pass ends: `MTLStoreActionUnknown` at creation, stored only for
  this split, dropped otherwise) and reopens a 3D pass with colour, depth
  and stencil loaded (`rm_split_reopen`); after a 2D pass the next 2D
  draw reopens as before. A lightmap region rewritten after a draw of the
  open command buffer read the array splits it (gl1's semantics); the
  updates come before the chains, so `world` splits nothing.
- **`metal_stats`**: the per-frame line ends with the dynamic-lit count; a
  per-map line gives the slices and their bytes. 15 pipeline states (the
  new `world_lm`), built with the context.

Bounds (section 2, "Inputs and bounds"), each a plain function of
`rm_pure.c` with host-test cases, checked before the data is used:

- **Extents**: `Mod_CalcSurfaceExtents` (gl1's code) converted an
  unbounded float to `int` and the result to `short`. `rm_surface_extents`
  refuses a texture-coordinate range that is not finite or is reversed,
  or whose `floor(mins / 16)` or extents do not fit a short; the map is
  refused, except for a warped surface, whose extents gl1 replaces.
- **Lightmap size** (`rm_lm_size`): smax and tmax from the extents, at most
  127 wide (`LM_AllocBlock` never places a block of 128), 128 high and 867
  luxels (gl1's `s_blocklights` check, `sizeof >> 4`). These are gl1's
  limits, not stricter: soft refuses extents above 272 (18 by 18 luxels;
  256 until FIX480, the original compiler's subdivision), gl1 and gl3 draw larger ones, and
  `ref_metal` draws what the reference draws. A lit surface past them
  refuses the map; `rm_lm_build` checks the size again, and the
  placement checks the rectangle against its slice (`rm_lm_region_ok`).
- **Light samples** (`Mod_LightRun`, `files/surfbounds.h`, the rule of all
  renderers): an offset other than -1 must be inside the lighting lump
  with the surface's whole run of `smax * tmax * 3` bytes per style, each
  extent taken up to 32 units less for a light tool that rounds
  otherwise (`docs/runbook/FIX477.md`), for the lit
  surfaces and, because `R_LightPoint` reads them with their own extents,
  the translucent ones. Outside, the map is refused
  (`ri.Sys_Error(ERR_DROP)`). Three cases have no samples instead: every
  surface of a map without light data, which `ref_metal` and gl1 draw
  full bright whatever the offsets say; a sky surface
  whose run does not fit, since the light tool never writes one; and a
  warped surface, whose samples are never read. N4's "an offset outside
  the lump gives no samples" is replaced by this refusal.
- **Slices**: a surface that would need slice 127 refuses the map
  (`rm_lm_place`, `rm_lm_slices_ok`) before the array is sized; the back
  end refuses an array outside 1 to 126 slices, a region outside the
  texture it writes (`rm_region_ok`, against the texture's own size and
  array length) and a draw whose slice is not one of the array's.
- A refused map frees what it took through N4's refusal path; a failed
  array or slice upload frees the array it made (`LM_UploadSlices`); a
  failed per-frame region write keeps the texture and its id, the region
  holding what it held (counted as an upload skip).

All 109 maps of the stock game, the two mission packs and CTF load with
these checks (a scratch harness reading the paks; the largest has 28
slices).

Choices made where the design left room:

- **The slice is a per-draw uniform**, not a vertex attribute: N4 measured
  that the vertex layout moves texels, and gl1 batches by lightmap
  anyway. A `world` frame takes about twice N4's draws (37,730 over the
  demo against 19,235 with `r_fullbright`).
- **The array texture and the lightmap filter are kept as designed.** The
  residual pixels of the judged frames are the ones N4 traced to the
  diffuse texture's mip level (section 19): runs of both renderers with
  `gl_texturemode GL_NEAREST` and with `GL_LINEAR` are pixel-identical on
  frames 0 to 20, so the array and its linear sampling add no difference
  and no alternative layout needed measuring.
- The texels of a slice outside every rectangle start at 0 (gl1 leaves
  them as `malloc` gives them); no draw samples them.

Measured on the build VM (T0), source `83982904` (the next commit
removes checks other checks imply; a `world` record at `20d47f5c` is
byte-identical on all 23 frames), load averages 3.1 to 11.6 (a shared host), every record with `MTL_DEBUG_LAYER=1` and
`PINS_TRACE=0`, references recorded at that source in a private store:

| What | Result |
|---|---|
| two `gl1-metal` records of `world`, `--threshold 0 --bad-threshold 0` | 23 frames, score 0, bad 0 |
| frames excluded by section 11 (`metal_stats 1`) | 19 (9 sky, 3 translucent), 20 (3 translucent), 21 (31 sky, 32 translucent), 22 (9 sky, 3 translucent); no frame has a surface drawn without its dynamic light (`cl_lights 0`); frames 0 to 18 are judged |
| `compare metal world --ref gl1-metal --threshold 0.005 --bad-threshold 0.001`, three release records | each the same: frames 0 to 20 ok, every one printed at score 0.000000 and bad 0.000000; 0 to 6 differing pixels per frame (8 of the 21 identical), colour differences of 1 to 3 levels; frames 21 (0.049742, bad 0.264007) and 22 (0.000631, bad 0.001852) over, both excluded (the sky box and the translucent water, N6's) |
| the same with the `ASAN=1` build | the same numbers, no sanitizer line |
| both renderers with `gl_texturemode GL_NEAREST`, and again with `GL_LINEAR` (hand runs) | frames 0 to 20 identical (0 pixels) in both modes |
| scratch `world` with `gl1_overbrightbits 2` (not committed), both renderers | frames 0 to 20 ok, the same exclusions; 2 to 5 differing pixels on the frames looked at; the setting took effect (it changes 300,951 of 307,200 pixels of frame 5 against `world`) |
| scratch `world` on `demo2.dm2` at the default cadence (every 30th frame), both renderers | 190 uploads at the first capture, 586 at the last; every frame without a skipped surface (5, 7 to 20) ok; frame 6 (3 warped) over at 0.000120, bad 0.001178, excluded. This run proves nothing about the updates: no captured frame shows an animated style, and `metal` with `gl1_dynamic 0` gives every judged frame score 0 and bad 0 against the same reference (the correctness review's control) |
| scratch `world` on `demo2.dm2` with `PINS_EVERY=7` (89 frames; re-measured at `5642f91e`, the rework's source, private store), both renderers | frames 8 (0.002867, bad 0.027956), 12 (bad 0.001484), 15 (bad 0.015618) and 26 (bad 0.001598) over, each excluded (9, 8, 6 and 3 warped surfaces skipped); the 85 others ok. Frames 51, 61, 63, 67 and 69 show an animated style: against the same `gl1-metal` reference, `metal` with `gl1_dynamic 0` (a scratch copy of `world` plus that line) gives 51 score 0.000001, 61 score 0.000105 bad 0.001130 (over), 63 score 0.000467, 67 score 0.000595 bad 0.006882 (over), 69 score 0.000447 bad 0.004303 (over), and with the updates on they are ok (bad 0.000000, 0.000013 on 61): the same numbers as the correctness review's three hand runs. Between the two `metal` runs frames 48, 57 and 59 also differ, by one level at most (score 0 at the comparator's precision); the other 81 are byte-identical. Counts from separate hand runs with `metal_stats 1` (it prints into the frame, so its frames are not compared): 190 uploads at the first capture, 586 at the last with the updates, 193 without; validation and teardown as below |
| a scratch build forcing a split after every seventh chain (a one-texel region write of slice 0) | 2,206 pass splits over the demo; all 23 frames identical to the normal build. Mutants: the reopened pass clearing depth instead of loading it, 21 frames fail (score up to 0.053); the split not storing depth, 21 frames fail (score up to 0.137) |
| `world-fullbright`, `hud2d`, `cinematic` against `gl1-metal` at that source | `world-fullbright` as in N4 (frames 0 to 20 ok, frames 0, 1, 10 and 16 at bad 0.000003 to 0.000013, 21 and 22 over and excluded); `hud2d` 23 frames and `cinematic` (`PINS_DEMO=idlog.cin PINS_EVERY=7`) 12 frames at score 0 and bad 0 |
| validation and teardown, every record | `engine.log` holds only `Metal API Validation Enabled`; teardown `0 live objects` (texture 224/224, buffer 8/8 for `world`), `0 unreleased`, `0 unmatched` |
| `metal_stats 1`, `world` outside the harness | every line `15 pipelines, 0 created after init`, `0 draws skipped`, `0 uploads skipped`, `0 pass splits`; `maps/base2.bsp`: 16 slices (1,048,576 bytes); 245 uploads at every capture: no surface of `demo1.dm2`'s view has an animated style |
| timedemo of `world` (`demo1.dm2`, 689 frames, no validation layer), the same engine binary, `ref_metal` of `origin/main` (fullbright) and of this card alternated, four runs each | before 1648 to 1794 fps, after 1528 to 1614 fps (about 8 percent slower: the second texture and twice the draws); load averages 4.8 to 10.2 |
| `tests/check-ref-metal.sh` | 576 checks, 0 failed (386 on `origin/main`) |
| mutants of N5's pure code (a script applying each to a scratch copy and running the host test) | 98 mutants of `rm_pure.c` and `mtl_world_lm`, 96 killed. The first run left ten alive: five were checks implied by others and were removed, one changed nothing, and two showed missing cases (`floor(mins / 16)` at -2049, a different scale per channel of two styles), which were added. The two left are equivalent: gl1's clamp of `gl1_minlight` above 255 (the table clamps to 255 anyway) and `d * (l * scale)` for `(d * l) * scale` (a scale of 1, 2 or 4 is exact) |
| a scratch sanitizer harness (the real `rm_model.c`, `rm_surf.c`, `rm_pure.c`, `rm_lightmap.c`, `rm_light.c`, `files/models.c`, `files/surf.c`, `files/pvs.c`, ASAN and UBSAN with the float-cast check on; back-end stubs that abort on a region, slice or array outside the array and read every byte a region upload reads) | N4's 53 cases with the same verdicts, and 23 new ones: huge, infinite and NaN texture vectors, extents past the lightmap limits, light offsets of -2, at, one past and far past the lump's end, four styles at and past the end, an empty lump, sky and translucent surfaces with large extents, warped surfaces with any offset: each refused or drawn as expected. 6,174 surfaces of 17 by 17 luxels fill exactly 126 slices and are drawn; 6,175 are refused. 400,000 mutated inputs (two seeds; faces, texinfo vectors as floats, lighting, nodes and leafs mutated, nothing pinned; 168,913 accepted and drawn with the styles changing every frame and two dynamic lights, 444,718 region uploads) gave no sanitizer report and no hang. With the sample check removed (a mutant) the harness reports a heap-buffer-overflow at once |

Files changed outside the card's scope list, each needed by it: the
`Makefile` (`rm_light` and `rm_lightmap` in `ref_metal`'s objects),
`header/local.h`, `header/model.h`, `header/rmb.h`, `rm_main.c` (gl1's
cvars `r_modulate`, `gl1_minlight`, `gl1_overbrightbits`, `r_lightmap`,
`gl1_dynamic`, `gl1_flashblend`, `r_lightlevel`; `R_PushDlights`,
`R_SetLightLevel`), `rm_pure.c`, `common/mtl_shader_math.h` (shared with
the shim, which includes it: one new inline function and type the shim
does not use; `tests/check-metal-shim.sh` 515 checks, 0 failed),
`tests/metal/rm_host_shim.c` (the shim's two units for the host test) and
`doc/040_cvarlist.md` (the `metal_stats` lines).

The implementer did not run the full gate (`scripts/test.sh`): the host
limits of this card keep it to the orchestrator; the checks above are its
parts that this change touches. The change is about 2,430 lines of code
and tests against the card's estimate of 850 (earlier cards ran about 3
times theirs): about 560 are gl1's lightmap, light and update code copied
into `rm_lightmap.c`, `rm_light.c` and `rm_surf.c` (with `R_LightPoint`,
which the estimate did not count); the bounds and their refusal path about
110 in `rm_model.c` and 450 in `rm_pure.c`, with 200 of declarations and
contracts in `rmb.h`; the back end's array, region upload, split reopen and
draw about 300; the host test and its shim about 510.

Left for N6 and later: sky, warped, translucent and flowing surfaces (N6;
the flowing surfaces' lightmaps are built and updated already), the brush
entities' lightmap chains (`R_GetBrushesLighting`) and `R_LightPoint` with
an entity (N7; the sampler's bound, `Mod_LightCoords`, is in place since N5,
a precondition N7 inherits already satisfied),
`R_AddDynamicLights` between the styles and the store, the flash blobs and
stencil shadows (N8).

## 21. As built: N6, sky, warped water, translucent and flowing surfaces (TASK89)

What exists:

- **`rm_warp.c`** (from `gl1_warp.c` and the batching of `gl1_buffer.c`):
  the sky state and box, the warp subdivision, the water's per-frame
  vertices and the batch of per-frame vertices every class below is drawn
  from. The arithmetic is in `rm_pure.c`, each piece host-tested against a
  copy of gl1's own code: `rm_warp_subdivide` (gl1's `R_SubdividePolygon`),
  `rm_warp_index`, `rm_warp_scroll`, `rm_flow_scroll`, `rm_warp_st` (the
  turbulence), `rm_sky_clip` (`R_ClipSkyPolygon`, `R_DrawSkyPolygon`),
  `rm_sky_prepare`, `rm_sky_face_visible`, `rm_sky_vec` (`R_MakeSkyVec`),
  `rm_sky_matrix`, `rm_trans_alpha`, `rm_trans_color`, `rm_warp_color`,
  `rm_alpha_break`; the shader's modulate is `mtl_world_color`
  (`common/mtl_shader_math.h`), held equal to the shim's `GL_MODULATE`.
- **The subdivision** runs at registration, in `RM_BuildWorld` (it needs
  the world's buffers, which `Mod_LoadFaces` does not have yet), and keeps
  the pieces beside the retained buffers (`rm_world_t.wverts`, `wpolys`,
  freed with the world). The retained vertex buffer still holds the flat
  polygon of a warped surface, so the ray-tracing design's flat water is
  unchanged; the pieces are what the per-frame warp reads.
- **Per-frame vertices**: a batch of at most 4,096 vertices and 12,288
  indices (`RM_DYN_MAX_VERTS`, `RM_DYN_MAX_INDICES`) built on the CPU
  and drawn through `rmb_draw_world_dyn`, which copies them into the frame
  ring: the warped water (turbulence per vertex, as `R_EmitWaterPolys`),
  the flowing surfaces (the retained fan with its s coordinate moved by the
  scroll) and the translucent ones. The batch is drawn when the state
  changes (`rm_alpha_break`: another texture or alpha, as gl1's
  `R_UpdateGLBuffer`; here also another kind, colour or slice), when the
  next fan does not fit and at the end of a run.
- **Order**, as gl1's: a flowing surface is drawn in its place in its
  chain (the run before it, then the surface, then the run after it, so
  overlapping surfaces resolve as in gl1); the warped surfaces after all
  chains, one batch per chain; the sky box after them; the translucent
  surfaces last (`R_DrawAlphaSurfaces`, called by `R_RenderView` after
  `R_DrawWorld`, before the screen blend), blended with depth writes, the
  chain walked from its head, which is the last surface the walk visited.
- **State**: two pipelines beside the three of N4 and N5
  (`world_tex` with a colour, blended and not; `RM_PIPE_WORLD_TEXC`,
  `RM_PIPE_WORLD_TEXC_BLEND`), 17 in all, built in `InitContext`, none
  after (`metal_stats`). An opaque warped surface is gl1's
  `GL_MODULATE` with the inverse intensity (`gl1_intensity`, gamma over
  intensity, taken once at `R_InitImages` as gl1 does) or, with
  `gl1_overbrightbits`, `GL_COMBINE` at scale 1 on white, which is the
  texel (`rm_warp_color`); a translucent one has the inverse intensity in
  the colour and 0.33 or 0.66 in its alpha. The sky and the
  fullbright flowing surfaces are `world_tex` as before; a lit flowing
  surface is `world_lm` with the scrolled coordinates.
- **gl1 behaviours kept that the card did not name**: gl1's `RI_Init`
  halves its turbulence table in place (`r_turbsin[j] *= 0.5`), so the
  water uses half of `constants/warpsin.h`'s values (found by printing both
  renderers' warped coordinates for the same vertices on `world` frame 21:
  same indices, half the table; the first pin run was 0.000660 score, bad
  0.004626 there); `R_RecursiveWorldNode` sets a translucent surface's
  `texinfo->image` to the animated image, which the next frame's
  animation starts from (kept, as the design section 19 said it would be);
  the two scrolls differ (water `-64 * frac(t / 2)`, flowing polygons `-64 *
  frac(t / 40)` or -64 where that is 0); and the sky's texture
  coordinates are clamped to 1/512 and 511/512 with t flipped.

Bounds on untrusted data (every one a pure function or a check before the
data is used, each with a host-test case at its limit and past it):

| Input | Bound | When refused |
|---|---|---|
| a warped surface's vertices | 3 to 60 (gl1's `MAX_SUBDIVIDE_VERTS`, which drops the map), each coordinate finite and within +-2^24, up to which a float holds every whole unit (`RM_WARP_COORD_MAX`; 9999 until FIX477, where gl1's `R_BoundPoly` started its bounds) | the map is refused (`RM_Refuse`) |
| the pieces of one surface | 20,000 pieces, 262,144 vertices; a piece of more than 60 vertices (a non-convex polygon can make one) | the map is refused |
| the pieces of one map | 1,048,576 vertices (20 MB of floats), a third as many pieces | the map is refused |
| the recursion | depth 64 and 100,000 calls (unreachable under the caps above; defence in depth) | the map is refused |
| a sky surface's vertices | at most 62 (gl1's `MAX_CLIP_VERTS - 2`, which drops the map in `R_ClipSkyPolygon`), checked before the copy into the clip's buffers (gl1's `R_AddSkySurface` copies into 64 unchecked) and again on entry to the clip and to each stage | the surface is not added to the box and counts as a skipped sky surface; the map loads |
| the clip's new vertices | never past 64 per side: a polygon that is not convex can cross a plane at every edge | as above |
| the sky name | 1 to 40 characters of letters, digits, `_`, `-`, `.`; no leading `.`, no `..` (`rm_sky_name_ok`): no path reaches `GetSkyImage` | the six faces use `r_notexture`, as when no image loads |
| the sky rotation and axis | finite (`rm_sky_params_ok`) | no rotation |
| the sky and water images | the sizes the image loader already bounds (`rm_upload_bytes`, `RMB_MAX_TEXTURE_SIDE`); a face whose image has no texture is a skipped draw | the draw is skipped and counted |
| the per-frame batch | 4,096 vertices and 12,288 indices per draw, an index below its vertex count, a fan of 3 to 4,096 vertices (`rmb_draw_world_dyn`; a translucent polygon of 4,097 vertices is skipped and counted) | the draw is skipped and counted |
| the truncations of gl1's turbulence and scrolls | a time or coordinate that is not an int is saturated or taken modulo 256 (gl1's cast is undefined there) | nothing refused |

After a refused load nothing of the map survives: `RM_Refuse` frees its
slot, hunk, file and retained buffers (`RM_FreeWorld` now also frees the
pieces), as for every refusal of N4 and N5; no pipeline is created after
start-up; a draw that cannot be made is skipped and counted, never
written past a ring or a buffer.

Measured on the build VM (T0), source `316d2b62` (`6ce9c350` and the next commits add only host tests, comments and docs; the `ASAN=1` records are of `6ce9c350`), load averages 14 to 28
(a shared host), every record with `MTL_DEBUG_LAYER=1` and `PINS_TRACE=0`,
references recorded at that source in a private store:

| What | Result |
|---|---|
| `compare metal world --ref gl1-metal --threshold 0.005 --bad-threshold 0.001` | all 23 frames score 0.000000, bad 0.000000 (frames 0 to 22: no frame excluded, 19 to 22 included; before this card 21 was at 0.049742 and 22 at 0.000631) |
| `skywater` (`demo1.dm2`), same values | all 23 frames 0.000000, bad 0.000000 |
| `world-fullbright`, same values | all 23 frames ok: score 0, bad 0 to 0.000013 on frames 0, 1, 10, 16 and 22 (N4's residue) |
| `hud2d` (23 frames), `cinematic` (`PINS_DEMO=idlog.cin PINS_EVERY=7`, 12 frames) | score 0, bad 0 |
| `skywater` with `PINS_DEMO=water.dm2` (made by `make-demo water`, 99 messages), `--threshold 0.02 --bad-threshold 0.03`, default cadence (4 frames) and `PINS_EVERY=5` (19 frames) | `gl1-metal` run 2 against run 1: 0 on all 4; `metal` against `gl1-metal`: 0 on all 4 and on all 19 |
| `world` on `demo2.dm2`, `PINS_EVERY=7` (89 frames), same tight values | all ok, worst score 0.000001, worst bad 0.000013 (frames 8, 12, 15 and 26, excluded in N5 for warped surfaces, now ok) |
| the flowing path (the demos have no flowing opaque surface: `metal_stats` and a scratch counter saw none) | a scratch patch to both renderers marking every fifth texinfo `SURF_FLOWING` (never committed; 66,451 flowing draws over `demo1.dm2`): `world` and `world-fullbright` 23 of 23 frames at score 0 (fullbright worst bad 0.000007) |
| the `ASAN=1` build | `world` 23 of 23 at score 0 and `skywater` from `water.dm2` 19 of 19 at 0; no sanitizer line |
| validation and teardown, every record | `engine.log` holds only `Metal API Validation Enabled` and `0 live objects` (texture 201/201 or 230/230, buffer 8/8, `0 unreleased`, `0 unmatched`) |
| `metal_stats 1` (hand runs; it prints into the frame) | `world` and `skywater` from `water.dm2`: every line `skipped surfaces: 0 sky, 0 warped, 0 translucent, 0 flowing`, `0 draws skipped`, `17 pipelines, 0 created after init` |
| timedemo of `world` (`demo1.dm2`, 689 frames, 0.6 s, no validation layer), the same engine, `ref_metal` of `07b7ed88` and of this card alternated, three runs each | before 1179.8, 1144.5 and 1241.4 fps, after 1230.4, 1000.0 and 1163.9 fps, load 20 to 28 (too noisy to resolve a few percent: the frames now draw the sky, the water and the translucent surfaces, which the base did not) |
| `tests/check-ref-metal.sh` | host test 872 checks, 0 failed (576 in N5's measurement); 877 after the review rework |
| mutants of N6's pure code (a script applying each to a scratch copy and running the host test) | 199 mutants of `rm_pure.c` and `mtl_world_color`: 193 killed. The first runs left 16 alive; each led to a case (exact values at the saturation of the truncation, structured polygons against gl1's functions for the subdivision and the sky clip (vertices on a plane, 0.15 off it, 7 and 8 units from a grid plane), the sky matrix with a turned world and a non-z axis, each end of the sky-name classes, a polygon whose clip leaves 64 vertices, a face with one empty side, the modulate's alpha). Six are equivalent: the `numverts < 1` guard of an emitted piece (a cut never leaves a side empty), `c->nv > c->out_cap` (an invariant of the check after it), the recursion's depth and call bounds (unreachable under the coordinate and piece caps), the bounds' start of 99999 for 9999 (the coordinate bound makes it irrelevant) and the scan limit of `strnlen` (`+ 2` for `+ 1`: both refuse the same lengths) |
| a scratch sanitizer harness (the real `rm_model.c`, `rm_surf.c`, `rm_warp.c`, `rm_pure.c`, `rm_lightmap.c`, `rm_light.c`, the shared loaders, ASAN, UBSAN and the float-cast check; back-end stubs that abort on a per-frame draw outside its contract) | N5's 76 cases with the same verdicts, and 32 new ones: warped surfaces with NaN, 1e30, 10000 and 9999 coordinates, of 60, 61, 70 vertices, a diamond of 8,192 units (accepted, 297,243 indices per frame) and one of 19,980 (refused for its pieces), 21 and 22 such surfaces (the map cap), sky surfaces of 62, 63, 70, 80 vertices and a star polygon, translucent surfaces of 4,096, 4,097 and 4,098 vertices, flowing and mixed classes: each refused or drawn as expected, the 63-vertex sky skipped and counted. All 39 maps of `pak0.pak` are accepted and drawn. 400,000 mutated inputs (two seeds; faces, texinfo flags and vectors, vertices as floats, lighting, nodes and leafs mutated; three faces of five vertices; nothing pinned; 194,520 accepted and drawn, 7.8 million indices through the per-frame draws in 240,000 draws) gave no sanitizer report and no hang. Of 14 mutants of the bounds, 8 are reported by the harness at once (a heap or stack overflow, a hang or a verdict that changes), 3 by the host test (the clip's new-vertex guard, the piece's vertex bound, the table's index mask), 2 are the same check stated twice (the clip's entry check beside the caller's, the subdivision's entry check beside `RM_SubdivideSurface`'s) and 1 is the recursion's unreachable depth bound |

Files changed outside the card's scope list, each needed by it:
`Makefile` (`rm_warp` in `ref_metal`'s objects), `rmb_encode.m` and
`rmb_resource.m` (the per-frame draw and two pipelines), `header/local.h`
(the view struct `rm_view_t`: `R_DrawWorld` takes the world matrix, the
projection and their product, which the sky needs), `header/model.h`,
`header/rmb.h`, `rm_main.c` (the view, the alpha surfaces and `SetSky`),
`rm_image.c` (the inverse intensity), `rm_pure.c`,
`common/mtl_shader_math.h` (shared with the shim, which does not use the
new function; `tests/check-metal-shim.sh` unchanged), `tests/metal/rm_host_shim.c`
and `doc/040_cvarlist.md`. No cvar was added.

The implementer did not run the full gate (`scripts/test.sh`): the host
limits of this card keep it to the orchestrator; the checks above are its
parts that this change touches. The change is about 3,000 lines of code
and tests against the card's estimate of 800 (earlier cards ran 2.5 to 3
times theirs): about 800 are the pure arithmetic and its bounds in
`rm_pure.c`, 500 `rm_warp.c`, 170 in `rm_surf.c`, 200 of declarations and
contracts in `rmb.h`, 120 the back end, and 1,130 the host test (copies of
gl1's functions as references, structured and random differentials, the
limits).

Left for N7 and later: the brush entities (`R_DrawInlineBModel` adds its
translucent surfaces to `r_alpha_surfaces`, and its flowing ones scroll as
here; N7 reuses `RM_DynPoly`, `RM_EmitWaterPolys` and the chain), alias
models, the entity list between the world and the alpha surfaces,
dynamic lights (N8), particles (N9).

Review fixes: the fan centre of a warped piece is multiplied by a float
scale as gl1's `VectorScale` does (the host reference now calls the real
`VectorScale`); the world's animation frame is `rm_world_frame`, a
saturating truncation. The skipped-surface counts are per batch: when a
surface's fans straddle a flush and the ring is exhausted, a refused batch
adds the surfaces it held, so the count can be off by the straddling
surface (the draw skip itself is exact: `draws skipped` in `metal_stats`).
The `gl1-metal` references were recorded at this card's own commit, which
is equivalent to its base because no gl1 or shim file changed.
The two sky face tables are read through an index checked to be 0..2
(`rm_sky_vec`, `rm_sky_draw_polygon`), after CI's Cppcheck could not prove
the lookups in bounds; the results are bit-identical for every table entry.

## 22. As built: N7, brush entities, alias models, the view weapon, model lighting (TASK90)

What exists:

- **The entity list** (`rm_main.c`, gl1's `R_DrawEntitiesOnList`): drawn
  after the world and before the translucent surfaces, also under
  `RDF_NOWORLDMODEL` (gl1 draws it there too; the view's rectangle is
  then cleared to grey 0.3 first, as gl1's `R_SetupFrame` does, by a
  colour quad over the viewport that tests and writes no depth; the 3D
  pass has cleared the depth to 1 when it opened, which covers gl1's
  scissored depth clear: no scenario shows it, a hand run of the
  player-setup menu does, below). The opaque
  entities first, then the translucent ones with depth writes off (gl1's
  `glDepthMask(GL_FALSE)`, a new depth-stencil state `RMB_DS_LEQUAL`),
  each in list order; the count is bounded by `rm_entity_count` (0 to
  `MAX_ENTITIES`). `r_drawentities` is taken. Beams, null models and
  sprites are counted, not drawn (N8).
- **Alias models** (`rm_mesh.c`, from `gl1_mesh.c` and `gl1_buffer.c`'s
  `buf_alias`): gl1's cull (`R_CullAliasModel`, not for the weapon), its
  two frame bounds, `hand 2` not drawing the weapon, the light (shells,
  `RF_FULLBRIGHT`, `R_LightPoint` at the entity's origin, `RF_MINLIGHT`,
  `RF_GLOW`, `gl1_overbrightbits`, the IR goggles, and the weapon's
  `r_lightlevel`), the shade dots, `R_RotateForEntity` with the pitch
  turned, the skin (a custom skin, the entity's skin number or skin 0,
  `r_notexture`), `r_lerpmodels`, the lerp on the CPU (`R_LerpVerts`,
  shells pushed out by `POWERSUIT_SCALE`) and the command stream walked
  into vertices and triangles as gl1's `R_SetBufferIndices` orders them,
  with each vertex's colour through the shade dot, the minlight table and
  the gamma table and the alpha byte of `RF_TRANSLUCENT`. gl1 writes the
  frame bounds and the turned pitch into the client's entity; here a copy
  is drawn, which draws the same.
- **One draw per entity, one region of the frame ring** (section 9): the
  vertices (48 bytes: the position as float4 with w 1, the texture
  coordinate, 8 bytes of padding, the colour as four floats, gl1's
  bytes divided by 255 as the shim reads them), then the 16-bit indices,
  taken by `rm_alias_region` (`rm_pure.c`, on `mtl_ring.c`'s allocator):
  RT1 can refit from it. The design's rgba8 colour (section 4) was not
  built: the shim's float colour is the one the parity needs, and the
  shader would have to divide by 255 itself.
- **The view weapon** (gl1's `R_ApplyGLBuffer` with `RF_WEAPONMODEL`):
  its projection is the identity, `glScalef(-1, 1, 1)` with `hand 1`,
  then `R_SetPerspective` of `r_gunfov` (of `fov_y` when it is negative),
  P = S F as the shim multiplies them (`rm_weapon_projection`); its depth
  range 0 to 0.3 with `RF_DEPTHHACK` (`rm_alias_depth`, the viewport's
  near and far); GL's back faces culled when mirrored (`RMB_CULL_BACK`;
  the 3D draws' cull argument now takes `RMB_CULL_NONE`, `_FRONT`,
  `_BACK`).
- **The pipelines**: four alias classes (the vertex colour times the
  skin, gl1's `GL_MODULATE` through `mtl_world_color`; the same blended;
  a shell untextured; the same blended), built with the context: 21 in
  all, 0 after start-up.
- **`R_LightPoint` with an entity**, its first real caller: N5's bound
  (`Mod_LightCoords` before any int conversion of the sampled texture
  coordinates, `rm_dlight_count` on the dynamic-light loop) is on the
  path unchanged.
- **Brush entities** (`rm_surf.c`, `R_DrawBrushModel`,
  `R_DrawInlineBModel` on gl1's multitexture path): culled by gl1's box
  (`rm_brush_bounds`), modelorg turned into the entity's axes
  (`rm_brush_modelorg`), each surface's facing tested as gl1
  (`rm_brush_face_visible`), drawn from the submodel's surfaces of the
  retained buffers with the entity's matrix (`R_RotateForEntity` with
  the pitch and the roll turned): lit runs through `world_lm` (or
  `world_tex` under `r_fullbright`), flowing surfaces scrolled and warped
  ones through N6's batch in their place, translucent ones pushed on the
  alpha chain. Their lightmaps are rebuilt and uploaded with the world's:
  `R_GetBrushesLighting` chains the lit surfaces of the brush entities in
  view into the slice chains before `R_RegenAllLightmaps`.
- **`RegisterSkin`** is gl1's (`R_FindImage(name, it_skin)`), no longer a
  no-op.
- **`metal_stats`**: the per-frame line ends with `skipped entities: N
  sprites, N beams, N null models, N translucent brush models, N
  refused`.

gl1 behaviours kept that look like defects:

- `R_GetBrushesLighting` tests the facing with the world's modelorg, not
  the entity's (gl1 never sets it there); kept.
- The translucent surfaces of a brush entity join the alpha chain and are
  drawn by `R_DrawAlphaSurfaces` with the world's matrix, where the
  entity's offset is lost; kept, as gl1 draws them.
- `R_LightPoint` adds the dynamic lights to the model's light (gl1's
  loop); the scenarios run with `cl_lights 0`.

Deviations from gl1, each only on input gl1 cannot handle or content the
game does not have:

- **A translucent brush entity is not drawn** (counted; drawn since
  TASK382). On gl1's
  multitexture path its look depends on the history of the texture units
  (whether the previous draw left multitexturing on decides whether unit
  0 modulates with the 0.25 alpha or replaces it, and the lightmap's
  alpha then enters the blend). The game code of this repository sets
  `RF_TRANSLUCENT` only on alias models (`misc_blackhole`) and beams, and
  the client only from effects the game puts on models; none of the demos
  shows one (`metal_stats`). It is left to a card that needs it.
- **Models refused at load that gl1 would load**: a command stream with a
  count below 3 (a count of 1 makes gl1's `R_SetBufferIndices` loop about
  2^32 times; 2 draws nothing), vertices past the stream or no
  terminating 0, a vertex index not below `num_xyz`, texture coordinates
  or a frame's scale or translate that are not finite, a light normal
  index of 162 or more (gl1 reads past `r_avertexnormals` for shells), a
  skin name without its end, the frame or command offsets or the frame
  size not on 4 bytes or the st or triangle offsets odd (the loader reads
  them in place), more than 16,384 vertices in the stream (gl1's own
  buffer size), a region (skins, st, tris, frames, commands) that starts inside the 68-byte header, including an empty one, or shares a byte with another region (the loader copies each region into its hunk at its own offset: over the header, a `num_skins` past 32 writes past `model_t.skins`; regions over each other load in gl1). All 240 models of the game, the mission packs and CTF
  (`.md2` and `.sp2`) pass and are drawn, every frame.
- A skin whose image has no texture (`texnum` 0 or less) is drawn with
  `r_notexture`, as a missing skin is; gl1 falls back only when the skin
  is NULL and binds the texture number it has. An image without a
  texture cannot be drawn here, so the fallback shows what gl1 would
  show for a missing one (`rm_mesh.c`).
- A negative skin number takes skin 0 (gl1 reads before the array); an
  entity whose origin, old origin, angles, backlerp or alpha is not finite
  is not drawn (counted); an alpha or a light outside what gl1's casts
  define is saturated. Everywhere else the arithmetic is gl1's, bit for
  bit (the host test's differentials).
- Not taken: `gl_showbbox`, `gl1_ztrick` (`doc/040_cvarlist.md`), and until
  TASK382 `gl_zfix`.
  `gl_zfix` was planned as copied (section 7): it is gl1's polygon offset
  around each inline model (`R_DrawBrushModel` turns
  `GL_POLYGON_OFFSET_FILL` on and off around `R_DrawInlineBModel`, with
  the offset `R_Clear` sets). Its default is 0 and no scenario or demo
  sets it, so gl1 with the default draws what ref_metal draws. Taking it
  means a depth bias on every brush-entity draw (the world, lightmapped,
  flowing and warped draws of `R_DrawInlineBModel`) whose factor and
  units match how the shim converts `glPolygonOffset` for a 32-bit float
  depth buffer; no pin would show that parity, so it is left to a card
  that needs it (the reason is the same in section 7's row).

The shared loader (`files/models.c`) and what this module closes
(FIX40, #185, names the alias command stream among the inherited sites):

| Input | The loader | ref_metal (`rm_md2_check`, `rm_sp2_check`, before the loader is called) |
|---|---|---|
| header, counts, offsets | checks the size, version, `ofs_end`, counts, frame size, each range inside `ofs_end` | the same conditions first: the loader fails after `Hunk_Begin` and never frees that hunk, so a model it would refuse never reaches it |
| regions in the hunk | swaps the header into its hunk and clamps `num_skins` there to 32, then copies each region (skins, st, tris, frames, commands) to the region's own offset, so a region over the header puts the file's words back: a `num_skins` past 32 then makes its skin loop write past `model_t.skins` (TASK90's security review) | every region offset at 68 or more, an empty skins region too, and no two regions sharing a byte (`rm_regions_apart`; the skins as many as the loader copies), so the hunk's header is the file's with `num_skins` clamped; host cases at and past each boundary, the review's model (40 skins named, their offset 0) and a fuzz of a 40-skin seed whose mutations move the offsets |
| command stream | byte-swaps it, warns when the last int is not 0 | walked: counts of 3 or more inside the stream, a 0 inside it, indices below `num_xyz`, finite coordinates, at most 16,384 vertices; its vertex and index totals kept for the draw |
| frames | copies them | scale and translate finite, light normal indices below 162 |
| skin names | passes them to `find_image` | each ends inside its 64 bytes |
| alignment | reads frames, commands, st and triangles in place | frames, commands and frame size on 4 bytes, st and triangles on 2 |
| SP2 header and frames | checks the version after `Hunk_Begin`, reads `numframes` records without a size check | the header inside the file, the version, 1 to 32 frames kept (as the loader keeps), every kept record inside the file and past the 12-byte header (the format puts them there, and the loader copies nothing over its header; `rm_regions_apart` states it), its name ending inside it |
| per-frame entity fields | (renderer) | frame and oldframe bounded as gl1 bounds them (`rm_alias_frames`), skin index 0 to 31 (`rm_alias_skin`), the floats finite (`rm_entity_floats_ok`), the shade dot row saturated, the alpha byte and the colour index saturated |
| one draw's vertices and indices | (renderer) | the totals from the check; `rm_alias_emit` rechecks every count and index against the stream and its buffers; the back end checks every index against the vertex count and takes the region with `rm_alias_region`, a refused draw skipped and counted |

What survives a refused model: nothing. The refusal (`ri.Sys_Error`
with `ERR_DROP`, as for N4 to N6's) frees the slot and the file before
the loader runs, so no hunk is taken; the scratch harness counts 0
hunks and 0 files outstanding after every refused case and 400,000
fuzzed models.

What survives a drop while the skins are found (TASK90's security
review, N3): the shared loaders call `find_image` for each skin between
`Hunk_Begin` and their return, and `R_FindImage` can drop (`R_LoadPic`'s
`MAX_GLTEXTURES`, a name too long). The slot gets the hunk only from the
return, so `mod->extradata` was still NULL and `Mod_Free` freed the file
but not the open hunk: the scratch harness, its `R_FindImage` stub
dropping on the first, second or third skin of an MD2 and the first or
second frame of an SP2, counted one hunk more outstanding after each
(`dropskin`). The loaders are now given `RM_SkinLater` (`rm_model.c`),
which loads nothing, and `Mod_ForName` registers the skins with
`Mod_ReLoadSkins` once the hunk is the slot's (the same `R_FindImage`
calls in the same order; `RI_RegisterModel` calls it again, as before
and as gl1). A drop there leaves an unfinished slot holding its hunk,
which `RM_FreeUnfinished` frees whole at the next registration: the same
five cases end with 0 hunks and 0 files outstanding.

Measured on the build VM (T0), sources `41bcf6f2` (the pins; later
commits add host cases, documents, a comment and a skin index bounded a
second time, which changes no draw) and `c3d3257a` (the `ASAN=1`
record), load averages 3 to 11, every record with `MTL_DEBUG_LAYER=1`
and `PINS_TRACE=0`, references recorded at `8224fcb9` (this card's first
commit: gl1 and the shim unchanged) in a private store:

| What | Result |
|---|---|
| two `gl1-metal` records of `models`, `--threshold 0 --bad-threshold 0` | 22 frames identical, frame 7 (the explosion of the engine's PRNG) at 0.000304, bad 0.000410 |
| frames excluded by section 11 (`metal_stats 1`, a hand run) | none: every one of the 24 lines reads `skipped entities: 0 sprites, 0 beams, 0 null models, 0 translucent brush models, 0 refused` (`demo1.dm2`'s explosions are alias models), and the surfaces skip nothing |
| `compare metal models --ref gl1-metal --threshold 0.005 --bad-threshold 0.001`, two `metal` records against each of the two references | all 23 frames ok in each of the four pairs; worst score 0.000658 and worst bad 0.000889 (frame 7); outside frame 7 score 0.000001 to 0.000039, bad 0.000003 to 0.000589 (frame 2) |
| the same against the defaults (0.02, 0.005) | all ok |
| the brush entities | a scratch build that skips them differs from the record on frames 0, 9, 11, 13, 16 and 17 (6,713 to 210,997 pixels: doors and panels); with them drawn those frames are within the values above (frame 13: 19 differing pixels) |
| `hand 1`, `gl1_overbrightbits 2`, `r_gunfov 60` (both renderers by hand) | 23 frames, at most 409 differing pixels and 246 over 8 levels (bad 0.0008); the settings took effect (300,539 pixels of frame 5 differ from the default record) |
| the residue, traced as N6 asked (both renderers' numbers for the same vertices: a scratch `fprintf` in `gl1_mesh.c` and `rm_mesh.c`, reverted) | every one of the 4,400 vertices of frame 361 identical in position, texture coordinate and colour bytes, and the modelview and the world projection identical; runs of both with `gl_texturemode GL_NEAREST` and with `GL_LINEAR` are identical on frames 2, 12 and 19 (0 pixels), with `GL_LINEAR_MIPMAP_LINEAR` 504 to 1,153 pixels differ, nearly all by 1 level: the mip level chosen for a few pixels of the models, the class N4 traced on the world (section 19). The shim's 64-byte vertex layout and a fragment function sampling under a uniform test as the shim's does left the numbers unchanged (scratch builds, reverted); no threshold was changed |
| `world`, `skywater`, `world-fullbright`, `hud2d` (23 frames each), `cinematic` (12) at the tight values | `world`, `skywater`, `hud2d`, `cinematic` score 0 and bad 0 on every frame; `world-fullbright` bad at most 0.000013 (N4's residue) |
| the player-setup menu, an `RDF_NOWORLDMODEL` view (hand runs of both renderers under the validation layer: `menu_playerconfig`, 120 `wait`, `screenshot tga`, 30 `wait`, `screenshot tga`, `quit` from a scratch config beside the binary, deleted after); after the reviews, sources `a3e41084` | the player model and its weapon show over the view's rectangle on both renderers (6,155 and 5,387 pixels of them in the rectangle on `metal`, 6,275 and 5,298 on `gl1-metal`; the model turns with the clock, so the two are not compared pixel by pixel). On `metal` the rest of the rectangle is grey 77 (gl1's `glClearColor(0.3, 0.3, 0.3, 1)`): the grey quad is drawn with `RMB_DS_NONE` (compare always, no depth write), so it hides nothing drawn after it. On `gl1-metal` the rectangle keeps the menu's text-box fill (11, 7, 7): the shim does not implement `glClear` inside a scissor rectangle and prints so once (`docs/plans/metal-shim-design.md`, `glClear` row), so a pin of such a view would differ there because of the shim, not of ref_metal. `metal`'s teardown `0 live objects`; no validation message on either |
| `skywater` with `PINS_DEMO=water.dm2` (N6's pin; made by `make-demo water`, 99 messages), two `gl1-metal` records and one `metal`, `--threshold 0.02 --bad-threshold 0.03`, default cadence (4 frames) and `PINS_EVERY=5` (19 frames); recorded after the reviews, sources `a3e41084`, references at the same commit | `gl1-metal` run 2 against run 1: 0 on all 4 and all 19; `metal` against each reference: 0 on all 4 and all 19, at the tight values as well. The scenario draws no entity (`cl_entities 0`, `cl_gun 0`); what N7 put on its path is the world's: `R_GetBrushesLighting` before `R_RegenAllLightmaps` and the entity list, empty here. Every `engine.log` holds only `Metal API Validation Enabled` and, for `metal`, the teardown with `0 live objects` (texture 202/202) |
| the `ASAN=1` build, `models` | all 23 frames ok (worst 0.000293, bad 0.000589), no sanitizer line |
| validation and teardown | every record's `engine.log` holds only `Metal API Validation Enabled` and the teardown with `0 live objects` (texture 231/231, buffer 8/8 for `models`); a hand run under the validation layer loading `base1`, `vid_restart`, `base2`, `vid_restart`, `base1`, `vid_restart`, quit (release and `ASAN=1` engines): four teardowns, each `0 live objects`, `0 unreleased`, `0 unmatched`, no validation message; every `metal_stats` line `21 pipelines, 0 created after init` |
| timedemo, `demo1.dm2`, the same engine, `ref_metal` of `8224fcb9` and of this card alternated, four runs each, no validation layer | the display paced every run at 120.0 fps (5.7 s; `r_vsync 0` and `vid_maxfps` did not lift it on this host today), so the process's CPU time is the measure: `world` user 0.43 to 0.46 s before, 0.44 to 0.51 s after; `models` 0.44 to 0.50 s before (models not drawn), 0.49 to 0.56 s after; load 3 to 9. The process's CPU time leaves out the GPU's: the four new alias pipelines' cost on the GPU is not measured (N7 has no frame-time criterion; N9 has) |
| `tests/check-ref-metal.sh` | host test 1,071 checks, 0 failed (877 at N6); 1,115 after the review rework (below) |
| mutants of N7's pure code (`rm_pure.c`, a scratch script applying each to a scratch copy, the host test with ASAN and UBSAN; neither is committed) | 127 mutants, 119 killed. The first run left 22 alive; 14 led to cases (the region's counts one past their limits in a ring with room, strips of 2 in a model and in an emitted stream, a stream and a command list cut one int short read from copies of exactly their size, a stream off its alignment, 40 skins or sprite frames with room for 32, 2049 vertices with the frames to hold them, a sprite name without its end before a width of 0, `r_gunfov 0`, a roll alone). Eight are equivalent: the region's `ni < 3` (0 to 2 are refused by the multiple-of-3 test and the allocator), `ofs_end < 0` (implied by the range checks), `num_xyz <= 0` and `num_glcmds <= 0` (implied by the stream check, which needs one vertex with an index below `num_xyz`), the light normal bound in `rm_alias_lerp` (the load check guarantees it), `>=` in the light level's first comparison (equal values give the same result), the shell's colour through the textured formula with a dot of 1 (1 times x is exact), and the frustum multiplied on either side (`R_SetPerspective`'s frustum is symmetric, so S F = F S) |
| a scratch sanitizer harness (N4 to N6's, extended: `rm_mesh.c`, `rm_warp.c`, `mtl_ring.c` and `files/models.c` linked; one-block hunk as the real one; a back-end stub that checks `rmb_draw_alias`'s contract, reads every vertex and takes the region from a ring of `RMB_RING_BYTES`) | N4 to N6's 102 map cases with the same verdicts; 28 model cases (each limit of the table above at it and past it, 16,384 and 16,385 stream vertices, 2048 and 2049 vertices, the SP2 cases), every refusal with 0 hunks and 0 files outstanding; `R_LightPoint` with an entity on N5's security review's map (texturemins -30000, extents 0, the node's plane 10 units above the face): K 0 samples the face, K giving s of 970,000, 2.1e9, 2.2e9, 5e9, 1e31 and -5e9 sample nothing; three runs of 100,000 frames of 32 entities with every field from the server (frames, skins and flags any int, floats NaN, infinite, 1e30 or bit patterns; `hand`, `r_lerpmodels`, `r_gunfov`, the goggles random), two seeds on the plain map and one on that map, with a brush entity and its lightmaps: 684,565 alias draws, 0 bad; 400,000 mutated models (two seeds) through `RI_RegisterModel`, 152,267 accepted and drawn with hostile fields: no sanitizer report, no hang. Of the bounds removed one at a time, the frame bounds of `rm_mesh.c` and the skin's negative bound are reported by the harness at once (a heap overflow, a wild pointer) |
| the game's models | all 240 `.md2` and `.sp2` of `baseq2` (three paks), `rogue`, `xatrix` and `ctf` accepted by the check and the loader and drawn on every frame; the longest stream 2,558 vertices |

After the reviews (the regions refused over the header or each other,
the skins found once the hunk is the slot's), sources `a3e41084` (later
commits change documents only), the same VM, the `gl1-metal` references
of `models` and `world` above (gl1, the shim and `files/` unchanged
since `8224fcb9`), every record with `MTL_DEBUG_LAYER=1` and
`PINS_TRACE=0`:

| What | Result |
|---|---|
| `metal` of `models` recorded again, compared with each of the two `gl1-metal` references at `--threshold 0.005 --bad-threshold 0.001` | 23 of 23 ok against each; worst 0.000039 and 0.000299 (frame 7), bad 0.000589 (frame 2): the values above. Teardown `0 live objects` with texture 231/231, so every skin is still found |
| `metal` of `world` recorded again, the same compare | 23 of 23 at score 0 and bad 0 |
| the `ASAN=1` build (`PINS_BIN=debug/quake2`), `models` | 23 of 23 ok (worst 0.000289, bad 0.000589), no sanitizer line, teardown `0 live objects` |
| `tests/check-ref-metal.sh` | host test 1,115 checks, 0 failed: `rm_regions_apart` at and past each limit, each region at the header's end accepted and 4, 2 or 1 bytes into it and at 0 refused, the review's model refused at offsets 0, 20, 24 and 67 and accepted at 68, five models with two regions over each other that the loader loads (st and tris both ways, the skins over the commands, the frames and the commands both ways) refused, and a fuzz of 40,000 mutants of a 40-skin seed (region offsets moved into the header and onto the other regions, `num_skins` changed) whose accepted models are loaded into a 32-entry skins array under ASAN. At `82f2c6ba` the cases fail and the fuzz ends in a stack-buffer-overflow at `models.c:227` |
| mutants of the new check (scratch copies, the host test and the scratch harness) | the header bound removed from `rm_regions_apart`: 19 host failures and the fuzz's stack-buffer-overflow; the harness reports the review's model at once (accepted; with 40 skins the slot's counts are lost, with 100,000 a global-buffer-overflow at `models.c:227`) and the 40-skin fuzz at iteration 21. Its call removed from `rm_md2_check`: 21 host failures and the overflow; the harness the same, the fuzz at iteration 29. The overlap test removed (the header bound kept): 9 host failures; the harness does not see it, since on a little-endian host the loader's copies of overlapping regions are copies of the same file bytes |
| the scratch harness again (the review's `ovl.c` added; after each registration the slot's counts and the hunk's `num_skins` compared with the check's; an `R_FindImage` stub that can drop; a 40-skin fuzz seed whose mutations move region offsets and `num_skins`) | the review's model refused (40 and 100,000 skins); the 102 map cases and the 28 model cases with the same verdicts, every refusal with 0 hunks and 0 files; `R_LightPoint` on N5's review map as before; 400,000 mutated models of the old seed (70,817 and 70,583 accepted and drawn) and 400,000 of the 40-skin seed (76,278 and 76,552), two runs of 100,000 frames of 32 hostile entities (455,301 alias draws, 0 bad): no sanitizer report, no hang, 0 hunks and 0 files after; the `dropskin` cases as in the paragraph above; all 240 game models accepted and drawn |

Files changed outside the card's scope list, each needed by it:
`Makefile` (`rm_mesh` in `ref_metal`'s objects), `header/local.h` (the
cvars and the entity functions), `header/model.h` (the model's checked
counts), `header/rmb.h`, `rm_light.c` (`R_Minlight`), `rm_misc.c` (the
entity counts in `metal_stats`), `rm_warp.c` (`rm_sky_vec`'s caller,
from TASK89's review), `rmb_resource.m` (the pipelines and the depth
state), `tests/check-ref-metal.sh` (it links `files/models.c` into the
host test, compiled apart without its one `-Wextra` warning),
`doc/040_cvarlist.md` and `tests/baselines/undocumented-cvars.txt`
(`hand`, `r_drawentities`, `r_lerpmodels` described; `gl1_ztrick` and
`gl_showbbox` named as not taken). No cvar was added: the four taken are
gl1's, by its names and defaults.

The implementer did not run the full gate (`scripts/test.sh`) and has no
Cppcheck on the build VM: the host limits of this card keep the gate to
the orchestrator, and CI runs Cppcheck. The change is about 4,000 lines
against the card's estimate of 1,000: about 950 of pure arithmetic and
checks in `rm_pure.c`, 1,950 of host test (gl1's lines copied as
references, the loader linked, the limits), 220 `rm_mesh.c`, 250
`rm_surf.c`, 155 `rm_main.c`, 300 of declarations and contracts in
`rmb.h`, 140 the back end and the shader.

Handed over to N8 (TASK91, #202):

- Sprites, beams and null models are counted in `metal_stats` (`skipped
  entities`) and drawn by N8 in `R_DrawEntity` (`rm_main.c`), in the
  opaque or translucent pass gl1 draws them in. A sprite model passed
  `rm_sp2_check`: 1 to 32 frames kept, each record inside the file; the
  frame index gl1 takes modulo `numframes` is never a division by 0.
- Shadows: gl1's `R_DrawAliasShadow` reads `s_lerped` (here `s_lerped`
  in `rm_mesh.c`, filled before the draw) and `lightspot` from
  `R_LightPoint`; `shadevector` is not computed yet.
- The dynamic lights of brush entities: `R_GetBrushesLighting` does not
  mark them (`R_MarkLights` on the submodel's nodes); a submodel without
  faces has a negative `firstnode` (section 19's note), so N8 must not
  mark from it.
- The per-entity ring region: a frame of many large models can exhaust
  `RMB_RING_BYTES` (8 MiB, shared with the world's indices); such a draw
  is skipped and counted (`draws skipped`). `demo1.dm2` never comes near.
- A translucent brush entity is counted, not drawn (above; until TASK382).

Handed over to N9 (TASK92, #203):

- Particles go between the entities and `R_DrawAlphaSurfaces` in
  `R_RenderView` (`rm_main.c`, the comment marks the place), with depth
  writes off as gl1 draws them; the alias draws leave no state behind
  (every 3D draw sets its own).
- The parity sweep: `models` passes at the tight values on all 23 frames
  with a residue of 1 to 409 pixels per frame, the mip-level class above;
  the frame-time comparison has to lift the display's 120 fps pace this
  host showed today, or measure CPU time as here.

## 23. As built: N8, sprites, beams, null models, shadows, dynamic lights, flash blobs (TASK91)

What exists:

- **Sprites, beams and null models** (new `rm_effects.c`, from
  `gl1_main.c`): drawn by `R_DrawEntity` (`rm_main.c`) in the pass gl1
  draws them in. A sprite is gl1's quad (`rm_sprite_frame`,
  `rm_sprite_alpha`, `rm_sprite_quad`): its frame a negative one taken as
  0, else modulo the frame count, the skin of that frame (`r_notexture`
  when it has none), `GL_MODULATE` of `(1, 1, 1, alpha)`, alpha-tested at
  0.666 when the alpha is 1 and blended otherwise. A beam is gl1's strip
  of 24 vertices round the line from `origin` to `oldorigin`, `frame / 2`
  wide (`rm_beam_points`, with shared.c's `PerpendicularVector` and
  `RotatePointAroundVector`, which gl1 calls), in the palette colour of
  `skinnum` through the gamma table with the alpha byte gl1's
  `glColor4ub` takes (`rm_beam_color`), untextured, blended, without depth
  writes. A null model is gl1's two fans of 6 (`rm_null_model`) in
  `R_LightPoint`'s colour (1 with `RF_FULLBRIGHT`) with the entity's
  matrix. Each is one draw of N7's alias vertices in one region of the
  frame ring (`rmb_draw_alias`), with the shim's index order for
  `glDrawArrays` (`rm_prim_indices`: the fan, and the strip whose odd
  triangles swap their first two vertices, as `mgl_triangle_indices`).
- **Shadows** (`rm_mesh.c`, gl1's `R_DrawAliasShadow`): with `r_shadows`
  and not for `RF_TRANSLUCENT`, `RF_WEAPONMODEL` or `RF_NOSHADOW`
  (`rm_shadow_drawn`), after the model: the model's own vertices (gl1's
  `s_lerped` in the order of the command stream, whose triangles are the
  model's) pushed along `shadevector` (`rm_shadevector`, from the yaw) by
  their height over `lightspot` (the last point `R_LightPoint` met a node
  at, `R_LightSpot`) and put on the plane under the entity
  (`rm_shadow_point`), drawn with `glTranslatef(origin)` and
  `glRotatef(yaw)` (`rm_shadow_matrix`) in `glColor4f(0, 0, 0, 0.5)`,
  blended, with depth writes, culled as the world. With
  `gl1_stencilshadow` the draw takes a new depth-stencil state,
  `RMB_DS_STENCIL_SHADOW` (`LEQUAL` with writes, the stencil compared
  equal under read mask 2 to the reference 1, incremented clamped on
  pass, the masks and the reference named in `rmb.h`), and the 3D pass
  clears the stencil to 1 (`rmb_pass_3d(stencil)`; gl1's `R_Clear`), so
  one pixel darkens once however many shadow triangles cover it.
- **Dynamic lights on the lightmaps** (`rm_light.c`, gl1's
  `R_AddDynamicLights`): N5's build is cut into its two steps,
  `rm_lm_styles` (the styles into the block of floats) and `rm_lm_store`
  (the tables and the bytes), with gl1's dynamic-light step between them
  when the surface has light data and a light marked it this frame:
  `rm_lm_dlight` for each light whose bit the surface carries, gl1's loop
  body float for float. The step is behind one front-end flag,
  `r_dlight_term` (on; RT3 turns it off and adds the term itself);
  `rm_lm_build`, the two steps without it, is N5's function unchanged in
  output. A surface a light touched this frame or the last is rebuilt by
  N5's `R_RegenAllLightmaps`, so the count of surfaces "drawn without
  their dynamic light" and its exclusion rule are gone.
- **The brush entities' lights** (`R_MarkBrushLights`, called by
  `R_GetBrushesLighting` for each brush entity in view, as gl1's marks
  them): gl1's `R_MarkLights` from the submodel's head node with the
  light's world position (gl1 does not move the light into the entity's
  frame; kept). A head node that is not a node of the world is skipped
  (`rm_bmodel_headnode`): maps hold a leaf there for submodels without
  faces (base2's `*15`), and gl1 would read before `nodes` there.
- **What the committed pins judge of the lights on entities** (N7's
  hand-off: "a `dlights` scenario is the first to judge" the lights
  `R_LightPoint` adds to a model): the committed `dlights` sets
  `cl_entities 0`, as `world` does, so it judges the lights on the
  world's lightmaps (and, with `gl1_flashblend 1`, the flash blobs), not
  those on entities. The dynamic-light term of `R_LightPoint` for models
  and `R_MarkBrushLights` on the brush entities are judged only by the
  scratch row "`models` plus `cl_lights 1`" of the table below (with the
  PRNG fixed, 23 of 23 at the tight values, never committed);
  `rm_bmodel_headnode` alone is host-tested. The `particles` scenario
  sets `cl_entities 1` and `cl_lights 1`, so N9 is the first card whose
  committed pins judge them: handed over below and in the N8 comment on
  #203.
- **The flash blobs** (`R_RenderDlights`, `rm_light.c`): with
  `gl1_flashblend`, after the entities and with or without a world (as
  gl1), one fan of 18 vertices per light (`rm_flash_blob`: gl1's
  arithmetic, the centre `0.35 * intensity` towards the viewer in the
  light's colour times 51 through the gamma table, the rim black),
  untextured, blended `GL_ONE, GL_ONE`, without depth writes, all lights
  in one draw (gl1's `buf_flash` batch).
- **The frame's lights are the renderer's copy** (`R_TakeDlights`, first
  thing in `R_RenderView` after the refdef is copied): at most
  `MAX_DLIGHTS` (`rm_dlight_count`), each copied and checked
  (`rm_dlight_ok`: every float finite, the origin and intensity within
  10^9, the colour within 10^6), a refused one left out and counted;
  `r_newrefdef.dlights` then names the copy. The marking (world and brush
  entities, `rm_dlight_bit`), the lightmap step, `R_LightPoint` and the
  flash blobs read only the copy, and nothing copies the client's array
  again during the view (`r_newrefdef` is written once per view), so no
  later copy restores an unchecked value. `files/surf.c`'s `R_MarkLights`
  (the trusted callee) reads the light it is given, which is the copy's.
- **The pipelines**: two new 3D classes built with the context, an
  alpha-tested alias pipeline (`rm_fragment_world_color_at`, the shim's
  `GL_GREATER 0.666` after the texture unit) and an untextured alias
  pipeline blended `GL_ONE, GL_ONE`: 23 in all, 0 after start-up.
- **`metal_stats`**: the per-frame line's `N drawn without their dynamic
  light` is replaced by `N dynamic lights left out`; the `skipped
  entities` counts are now sprites, beams and null models whose draw was
  refused.
- **`r_shadows`, `gl1_stencilshadow`** are taken by gl1's names and
  defaults; `gl1_flashblend` and `gl1_dynamic` (N5) now act as in gl1.

gl1 behaviours kept that look like defects:

- A beam ends with `glDepthMask(GL_TRUE)`, so in gl1's translucent pass
  every entity after a beam writes depth; `R_DrawEntitiesOnList` keeps
  that state (a beam whose direction has no length returns before it and
  changes nothing).
- A brush entity's lights are marked with the light's world position on
  the submodel's untransformed nodes and planes.
- `lightspot` is what the last `R_LightPoint` that reached a node left,
  so a fullbright or shell model's shadow (gl1 does not light those) uses
  the previous model's spot.
- `R_PushDlights` marks nothing without a world (gl1 would follow a NULL
  world model, or mark the world's surfaces under `RDF_NOWORLDMODEL`,
  which then draws none of them).

Deviations from gl1, each only on input gl1 cannot handle:

- A dynamic light with a float that is not finite, an origin coordinate
  or intensity past 10^9 or a colour channel past 10^6 is left out of the
  frame (counted): gl1 converts the intensity (`R_MarkLights`) and the
  blob's colour times 51 to int, undefined past them. No light of the
  client comes near (muzzle flashes, rockets and explosions: intensities
  to about 500, colours -1 to 1, origins inside the map).
- `rm_lm_dlight` leaves a light out of one surface when the light's
  distance to the plane is not finite, or its point on the surface in
  texture space is past 2^30 (a texture vector of a hostile map times a
  far light): gl1's int conversions of `R_AddDynamicLights` are
  undefined there. Everywhere else it is gl1's loop, float for float.
- The flash blob's gamma index is held to 0 to 255: gl1 reads
  `gammatable[clr]` with `clr` the colour times 51, outside the table for
  a dark light (colour -1, which the client makes) or a colour past 5.
  With `gl1_flashblend` a dark light's blob is black here (`gamma[0]`,
  added); gl1 adds whatever bytes lie before its table.
- A sprite frame's `height - origin_y` and the like are taken in 64 bits
  (gl1's int arithmetic overflows only on a hostile file); a sprite or a
  beam whose corner or vertex is not finite is not drawn (counted).
- A beam with a float that is not finite (its origin, `oldorigin`,
  angles, `backlerp` or alpha, `rm_entity_floats_ok`) is refused
  (counted) before it turns depth writes back on (`*drawn` stays 0).
  gl1 goes on (`VectorNormalize` of a NaN direction is not 0) to its
  `glDepthMask(GL_TRUE)`, so a translucent entity after such a beam
  writes depth in gl1 and not here. Only a hostile server sends one.
- The beam's alpha byte saturates where gl1's `alpha * 255` conversion to
  int is undefined; inside an int it keeps gl1's low byte (an alpha of
  1.5 is byte 126, as in gl1).
- The stencil is cleared to 1 at each view's 3D pass, gl1's at the start
  of the frame (`R_Clear` in `RI_BeginFrame`); they differ only for a
  frame of two views with stencil shadows, which the game never draws.

Measured on the build VM (T0), sources `28d1c8f8` to `a48d01a8` (the code
is the same from `28d1c8f8` on: the later commits add host cases, remove
two checks other checks imply and, at `6170a9e3`, copy the null model's
fans row by row, the same floats), load averages 4 to 9, every
record with `MTL_DEBUG_LAYER=1` and `PINS_TRACE=0` in a private store,
references `gl1-metal` records of the same commits (gl1, the shim and
`files/` are unchanged on this branch, so they are records of the card's
base); the rows marked seeded were recorded at `8852cfc9` with
`PINS_SEED=1` and a trace, as `dlights` is now judged:

| What | Result |
|---|---|
| `dlights` unseeded, two `gl1-metal` records of `demo1.dm2` against each other, `--threshold 0 --bad-threshold 0` | not exact: 8 of 23 frames differ (worst 0.008036, bad 0.136595) |
| the cause | the muzzle-flash and explosion lights take a random radius from the engine PRNG (`cl_effects.c`, `randk() & 31`; seeded from OS entropy): over five records (ten pairs) the frames that differ are 5, 8, 10, 14, 16, 18, 19, 20 and 21 of `demo1.dm2` and 22 of the 89 of `demo2.dm2` at `PINS_EVERY=7` (4, 5, 6, 9 to 15, 21, 23, 27, 28, 32, 42, 44, 45, 47, 49, 58, 78); worst score 0.009399 and 0.012701, worst bad 0.176774 and 0.305941, written in the scenario file |
| seeded, the scenario's procedure: `PINS_SEED=1`, two `gl1-metal` records and one `metal` of each demo | the two `gl1-metal` records identical byte for byte (23 of 23 frames of `demo1.dm2`, 89 of 89 of `demo2.dm2` every 7th); `metal` against each at `--threshold 0.005 --bad-threshold 0.001`: `demo1.dm2` 23 of 23 ok at score 0.000000 and bad 0.000000 (14 frames not byte-identical, by 5 levels at most), `demo2.dm2` every 7th 89 of 89 ok, worst score 0.000001, bad 0.000013 (frames 12, 15 and 61, 1 to 4 pixels more than 8 levels off); the scenario file now names these values and no unseeded accept value |
| the PRNG fixed before the trace was allowed: a scratch engine calling `randk_seed_fixed(91)` where `Qcommon_Init` seeds (the function `PINS_SEED` uses beside a trace), a copy of the tree, never committed | two `gl1-metal` records of `dlights` identical (score 0, bad 0, 23 frames); `metal` against them at `--threshold 0.005 --bad-threshold 0.001`: all 23 at score 0.000000 and bad 0.000000 (0 to 6 differing pixels, none by more than 8 levels: N4's mip residue); `demo2.dm2` at `PINS_EVERY=7` 89 of 89 ok (bad 0.000003 to 0.000013 on three frames, 0 on the others); `t91flash` (`dlights` plus `gl1_flashblend 1`) 23 of 23 at 0; `models` plus `cl_lights 1` 23 of 23 ok (worst 0.000039, bad 0.000589: N7's residue), and the same with `r_shadows 1` and `gl1_stencilshadow 1` |
| `metal` against the unseeded references, `--threshold 0.005 --bad-threshold 0.001` | on every frame outside the sets above ok, against each of the five references (14 of 23 of `demo1.dm2`, 67 of 89 of `demo2.dm2`); the frames over are exactly the frames over between two `gl1-metal` records, and their values are in the same range (worst score 0.010235 and 0.012379, bad 0.227233 and 0.404479 against the five); at `--threshold 0.02 --bad-threshold 0.5`, the accept value the scenario first carried, every frame of both demos passes against every reference; that value is removed, as it passes the `gl1_dynamic 0` control on all five lightstyle frames (below) |
| the animated lightstyles (N5's frames 51, 61, 63, 67, 69 of `demo2.dm2` every 7th) | none has a dynamic light (the trace's refdef holds none): identical between the `gl1-metal` records and ok at the tight values for `metal`. The control, `metal` with `gl1_dynamic 0` (a scratch copy of `dlights` plus that line), seeded, against the seeded reference: over at the tight values on 32 of the 89 frames, 29 of the 37 with a dynamic light (score 0.000492 to 0.062769) and 61 (score 0.000105, bad 0.001130: 3,934 pixels, up to 27 levels), 67 (0.000595, 0.006882: 27,473 pixels, up to 24) and 69 (0.000447, 0.004303: 20,850 pixels, up to 32), N5's numbers, as unseeded and with the scratch engine. 51 and 63 are not over: without the update 184 pixels of 51 (score 0.000001) and 80,449 of 63 (score 0.000467) move by exactly one level, none by more (bad 0.000000; `metal` with the update against the control gives the same, 178 and 80,449 pixels), so the styles in view there light their surfaces within a level of the lightmaps' first build (every style 1.0, `LM_BeginBuildingLightmaps`), and neither the bad fraction (pixels more than 8 levels off) nor a score threshold of 0.005 sees a one-level change. At the old accept value the control is over on 13 frames, all with a dynamic light (score 0.020 to 0.063), none of the five |
| the dynamic-light step's presence | `dlights` and `world` of `metal` differ on every frame with a light (up to 224,451 pixels), and match `gl1-metal` there as above |
| `models` (`metal` at `12b255ad`, two `gl1-metal` references) | at the defaults all 23 ok against each; at the tight values 23 of 23 against one and 22 against the other (frame 7, the explosion of N7's note: 0.000813, bad 0.001087; the two references differ there by 0.000327, bad 0.000824); with the PRNG fixed 23 of 23 at the tight values (worst 0.000039, bad 0.000589); seeded, two `gl1-metal` records identical byte for byte and `metal` 23 of 23 ok at the tight values against each (worst 0.000039, bad 0.000589) |
| `models` with `r_shadows 1` and `gl1_stencilshadow 1` (scratch `t91shadow`), and with `gl1_stencilshadow 0` (`t91shadow0`), not committed | all 23 ok at the tight values on both (worst 0.000306, bad 0.000579 and 0.000038, 0.000579); the shadows change up to 6,609 pixels of a frame against `models` (none on four frames without a shadow in view), and the stencil changes the same number of pixels on both renderers (2 to 302 per frame), but for frame 7 (the PRNG's explosion) |
| `world`, `skywater`, `hud2d` (23 frames), `cinematic` (12, `PINS_DEMO=idlog.cin PINS_EVERY=7`), `world-fullbright` | score 0 and bad 0 on every frame; `world-fullbright` bad at most 0.000013 (N4's residue) |
| `metal_stats 1`, at `9a47f6e0`: `metal` run by hand per scenario on `demo1.dm2` with `PINS_DRYRUN=1`'s command line without the trace, plus `+set metal_stats 1`, `MTL_DEBUG_LAYER=1` and a scratch `pins_dir` | `models` and `dlights` 23 captured frames each; on every one of the 23 per-frame lines of each: `0 draws skipped`, `23 pipelines, 0 created after init`, `skipped surfaces: 0 sky, 0 warped, 0 translucent, 0 flowing; 0 dynamic lights left out; skipped entities: 0 sprites, 0 beams, 0 null models, 0 translucent brush models, 0 refused`, so no frame skips a surface, an entity or a light; the line at shutdown the same; no validation message, teardown `0 live objects` |
| the flash-blob copy seeded, at `9a47f6e0`: the engine run by hand with `PINS_DRYRUN=1`'s seeded command line of `dlights` (`PINS_SEED=1`, the trace on, deleted after) plus `+set gl1_flashblend 1`, one record of each renderer of `demo1.dm2`, no scenario file; `scripts/pins/framediff.c` frame by frame | `metal` against `gl1-metal` at `--threshold 0.005 --bad-threshold 0.001`: 23 of 23 ok, score 0.000000 and bad 0.000000 on every frame (5 levels off at most); against a seeded `metal` record without `gl1_flashblend` it differs on the 10 frames with a light (5, 7, 8, 10, 14, 16, 18, 19, 20, 21; score up to 0.045524), so the blobs are judged; no validation message, teardown `0 live objects` |
| frames excluded | none: `metal_stats 1` skips nothing on any frame of `dlights` or `models` (above), and neither draws a particle; only the `particles` scenario waits for N9 |
| validation and teardown | 48 records, and the 10 seeded ones (with the control): every `engine.log` holds only `Metal API Validation Enabled`, and every `metal` teardown `0 live objects`, `0 unreleased`, `0 unmatched`. A hand run under the validation layer (a config beside the binary, deleted after: `r_shadows 1`, `gl1_stencilshadow 1`, `map base1`, `vid_restart`, `gl1_flashblend 1`, `map base2`, `vid_restart`, both off, `map base1`, `vid_restart`, `quit`): four teardowns at `0 live objects`, no validation message, every `metal_stats` line `23 pipelines, 0 created after init`, `0 dynamic lights left out`, `skipped entities: 0 sprites, 0 beams, 0 null models` |
| timedemo, `demo1.dm2`, the same engine binary, `ref_metal` of `92e54a38` (N7) and of this card alternated, four runs each, no validation layer, load 4.4 to 7.4 | the display did not pace the runs today: `world` before 1511 to 1648 fps, after 1552 to 1633; `models` before 1541 to 1555, after 1535 to 1591; `dlights` before 1412 to 1475 (no dynamic light drawn), after 1392 to 1491; process CPU time 0.36 to 0.43 s user either way. The same within the noise |
| `tests/check-ref-metal.sh` | host test 1,258 checks, 0 failed (1,115 at N7); `tests/check-metal-shim.sh` 515 checks, 0 failed |
| mutants of N8's pure code (a scratch script applying each to a copy of `rm_pure.c` and running the host test with ASAN and UBSAN) | 114 mutants; the first run left 14 alive. Five led to cases (a sprite alpha past 1 and NaN, a corner whose z alone overflows, a beam alpha between 2^31 and 2^32 over 255, a shadow height where gl1's `0.1f` and a double `0.1` give two planes, a luxel at exactly the cutoff's distance); two were checks implied by others, removed (`rm_lm_build`'s own size test, `rm_prim_indices`' negative capacity). Of the 112 left 106 are killed; 6 are equivalent: `n < 2` for `n < 3` in `rm_prim_indices` (a strip or fan of 2 makes no triangle), `frad <= fminlight` for `<` at the cutoff (the luxel distance limit is then 0, which no distance is below), `sd >= td` for `sd > td` (equal values give the same sum), `firstnode >= -1` (-1 is returned either way), `fabsf` for gl1's double `fabs` (a float less a float is exact in double when their exponents are within 29) and `VectorMA` in double (one rounding either way but at double-rounding ties, which no case reaches; shared.c's `VectorMA`, the reference, is fused the same way). The null model's copy rewritten row by row after the run (for Cppcheck's bounds): its two mutants (a fan reversed, a row repeated) killed |
| the scratch sanitizer harness (N4 to N7's, `rm_effects.c` linked; the stub of `rmb_draw_alias` checks the contract and reads every vertex) | N4 to N7's 102 map cases with the same verdicts as N7's harness, the model cases, `lp`, `dropskin` and `ovl` as before; four runs of `fx` (600,000 frames with three seeds, and 100,000 with a submodel whose head node is a leaf): each frame 32 entities from the server (alias, brush, sprites of 1 to 40 frames of hostile sizes, beams, null models; any field), up to 64 lights with any count from -2^31 to 2^31 - 1 and any float, `r_shadows`, `gl1_stencilshadow`, `gl1_flashblend` random: 9,357,349 lights taken and 3,514,178 left out, 10,594,133 draws of the stub, 0 bad; 400,000 mutated maps drawn with two dynamic lights (205,616 accepted); `ents` 200,000 frames and `md2fuzz` 100,000 models: no sanitizer report, no hang, 0 hunks and 0 files after. A face of a few thousandths of a unit with texture vectors of 1 and 3 and lights on its plane 10^9 along it (`dlfar`): clean. Mutants: `rm_dlight_ok` removed, UBSAN at once in `rm_flash_blob` and in `files/surf.c`'s `R_MarkLights` (int conversions); `rm_dlight_count` removed, a global-buffer-overflow at once; `rm_lm_dlight`'s texture-space bound removed, UBSAN at once on `dlfar` |

Files changed outside the card's scope list, each needed by it:
`Makefile` (`rm_effects` in `ref_metal`'s objects), `header/local.h`,
`header/rmb.h`, `rm_main.c` (the entity draws, the stencil clear,
`R_TakeDlights`, `R_RenderDlights`, `r_shadows` and `gl1_stencilshadow`),
`rm_misc.c` (the lights left out in `metal_stats`), `rm_pure.c`,
`rmb_encode.m` (the draw's new states, the stencil reference and clear),
`rmb_resource.m` (the pipelines and the depth-stencil state),
`doc/040_cvarlist.md`, `tests/baselines/undocumented-cvars.txt`
(`gl1_dynamic` and `gl1_flashblend` described) and
`scripts/pins/scenarios/README.md` (the scenario's row).

The implementer did not run the full gate (`scripts/test.sh`) and has no
Cppcheck on the build VM: the host limits of this card keep the gate to
the orchestrator, and CI runs Cppcheck. The change is about 2,600 lines
against the card's estimate of 900: about 520 of pure arithmetic and
checks in `rm_pure.c`, 1,130 of host test (gl1's and the shim's lines
copied as references), 235 `rm_effects.c`, 220 `rm_light.c`, 190 of
declarations and contracts in `rmb.h`, 70 `rm_mesh.c`, 80 `rm_main.c`,
100 the back end and the shader.

Handed over to N9 (TASK92, #203):

- Particles go between `R_RenderDlights` and `R_DrawAlphaSurfaces` in
  `R_RenderView` (`rm_main.c`, the comment marks the place); every 3D draw
  sets its own state, and the flash blobs leave none behind.
- The `particles` scenario sets `cl_lights 1` and `cl_entities 1`: its
  dynamic lights, sprites, beams, null models and the lights on models
  are drawn now. It is the first committed scenario to judge the
  dynamic lights on models (`R_LightPoint`) and on brush entities
  (`R_MarkBrushLights`), which the committed `dlights` (`cl_entities 0`)
  does not draw. Its lights take random radii from the engine PRNG as
  `dlights`' do (section 23's table); judging at tight values needs the
  PRNG fixed: `PINS_SEED` with a trace, as `dlights` is recorded.
- The frame time: on this host today the display did not pace the
  timedemo (1,400 to 1,650 fps), so fps can be compared directly; N7's
  note of a 120 fps pace no longer held.

Handed over to N10 (TASK93, #204):

- The 3D pass clears the stencil to 1 with `r_shadows` and
  `gl1_stencilshadow` per view (`rmb_pass_3d(stencil)` in
  `RI_RenderFrame`); gl1 clears it once per frame in `R_Clear`. A frame of
  two views would differ; the window lifecycle should keep the clear with
  the view.
- The new depth-stencil state and the two pipelines are built with the
  context and freed with the resources: map changes and `vid_restart` by
  hand end at `0 live objects`; N10's restart soak should include
  `r_shadows 1`, `gl1_stencilshadow 1` and `gl1_flashblend 1`.
- `r_shadows` and `gl1_stencilshadow` are archived (`CVAR_ARCHIVE`), as
  gl1's; `gl1_flashblend` and `gl1_dynamic` are not.

## 24. As built: N9, particles, the parity sweep and frame time (TASK92)

What exists:

- **The particles** (`rm_effects.c`, from `gl1_main.c`), drawn by `R_RenderView` after the flash
  blobs and before the translucent surfaces, with or without a world, as gl1. Each particle the
  client sends is read once into a copy (`rm_particle_count`: 0 to the ring, `MAX_PARTICLES`, the
  rest counted; `rm_particle_ok`: origin finite and within 10^9, colour 0 to 255, alpha 0 to 1),
  and only the copy is drawn. With `gl1_pointparameters` set at start-up (gl1's
  `gl_config.pointparameters`, the shim having the extension) the points are the shim's: one quad
  per point in clip coordinates (`rm_point_quads`, the shim's `mgl_point_quads`: GL's clip test,
  `mgl_point_size`'s attenuated, clamped size, the square snap of GL 1.4 section 3.3.1 and the
  smooth disc of 3.3.2), in one draw of the new `particle` pipeline (the vertex colour, a smooth
  point's `mtl_point_coverage` on its alpha, blended, depth tested without writes, not culled).
  Otherwise gl1's `R_DrawParticles2`: a triangle per particle (`rm_particle_tri`,
  `rm_particle_tex`) with `r_particletexture`, `GL_MODULATE`, blended, without depth writes, culled
  as the world. The colour is gl1's bytes (`rm_particle_color`).
- **The point state** is gl1's: `R_SetDefaultState`'s minimum, maximum and attenuation from the
  cvars at start-up (`R_InitParticles`), `glPointSize(gl1_particle_size * height / 480)` per view,
  `metal_particle_cap 1` (TASK122) scales the largest size by `height / 480` each view
  (`rm_particle_cap` of the start-up maximum; 0 leaves it), and `gl1_particle_square` between frames (`R_ParticleSquare`: `GL_POINT_SMOOTH`, or without point
  parameters the texture made again). The shim's refusals are kept: a size not above 0 keeps the
  one before, a negative minimum or maximum is not taken.
- **The particle texture** (`rm_misc.c`, gl1's `R_InitParticleTexture`, `rm_particle_texture`): made
  at start-up beside `r_notexture`, kept by `R_FreeUnusedImages`, freed by `R_ShutdownImages`.
- **25 pipelines** (the 24 and the alpha pass, FIX53), 0 created after init. `metal_stats` adds `N particles refused`.
- The cvars `gl1_particle_size`, `_min_size`, `_max_size`, `_att_a`, `_att_b`, `_att_c`,
  `gl1_particle_square` and `gl1_pointparameters`, by gl1's names, defaults and flags.

Deviations from gl1, each only on input gl1 cannot handle:

- A particle with an origin coordinate not finite or past 10^9, a colour outside 0 to 255 (the
  client masks it with `0xFF`) or an alpha outside 0 to 1 (the client clamps it) is not drawn
  (counted): gl1 converts `alpha * 255` to a byte, undefined outside 0 to 255.
- A textured particle whose vertex is not finite is not drawn (counted).
- A count past the ring is cut to it (counted); gl1 would read past the client's array.
- gl1 makes a new particle texture at each `gl1_particle_square` change without point parameters and
  leaves the old one to the next `R_FreeUnusedImages`; here the old one is freed at once.

Measured ([`docs/runbook/TASK92.md`](../runbook/TASK92.md) has the commands): every scenario of section 11 passes at
its value in one sweep (the table there); `particles` seeded passes at the tight values on all 23
frames against two `gl1-metal` records (worst 0.000039, bad 0.000589: N7's mip residue on frame 2),
and so do its scratch copies with `gl1_pointparameters 0` and `gl1_particle_square 1`; a control
without particles is over on 10 to 12 of 23 frames there. The card's unseeded value (0.02, 0.25)
passes the control on every frame, so it does not judge particles: handed over below.

Handed over to N10 (TASK93, #204) and the owner:

- `scripts/pins/scenarios/particles.cfg` still names `--threshold 0.02 --bad-threshold 0.25` as its
  accept value; a build that draws no particles passes it on all 23 frames (worst 0.011398, bad
  0.105537). The unseeded accept value (0.02 / 0.25) does not detect missing particles, so
  `particles` should be judged seeded only, at `--threshold 0.005 --bad-threshold 0.001`, as
  `dlights` is (N8 did that for `dlights`). N10 (TASK93, #204) must change three places for that:
  the header comment of `scripts/pins/scenarios/particles.cfg` (its accept value),
  `doc/100_renderpins.md`, and the `particles` row of section 11's table (line 390 above), which
  still says `--threshold 0.02 --bad-threshold 0.25`. N9 could not change an existing scenario
  file and left all three as they are.
- The frame time on this host depends on the display: while the display was in use the timedemo
  of both renderers was held to 60 fps with the default `r_vsync 1`; the table is with
  `+set r_vsync 0`.

## 25. As built: N10, lifecycle, selection and the docs (TASK93, with FIX45)

What exists:

- **The frame's size is the mode's** (FIX45, #230). `RI_BeginFrame` sizes the colour and depth
  targets to `vid.width` by `vid.height` (`rm_frame_size`: both sides 1 to
  `RMB_MAX_TEXTURE_SIDE`, else no frame), which is gl1's viewport and what its `R_ScreenShot`
  reads, and the client's `Drawable size` line. The layer's drawable stays the window's pixels
  (`RI_GetDrawableSize`). Before, the targets were the window's pixels, so where the window has
  another size than the mode (a fullscreen window, `vid_fullscreen 2`, with any `r_mode` but `-2`;
  a fullscreen display mode the display does not have, TASK98) the 2D projection was stretched over
  a larger target and `screenshot` and the pin capture had the window's size. The present blit
  puts the frame where GL draws a smaller or larger viewport, its bottom-left corner on the
  drawable's (`rm_present_region`), and a drawable larger than the frame is cleared to black
  first, as the shim's first pass clears the whole window; with equal sizes, every windowed mode
  on macOS, it copies the whole frame at 0, 0 as before, with no clear.
- **The resize decision** (`rm_frame_remake`): a change of the frame's size makes both targets
  again and nothing else (the frame rings, the readback buffer, the textures, the pipelines and
  the samplers stay); a change of the window's pixels alone sets the layer's `drawableSize` and
  makes no target; a missing target makes both (N1's retry). Every `r_mode` and `vid_fullscreen`
  change goes through `vid_restart` (`VID_CheckChanges`), which makes all of them again anyway.
- **HighDPI.** `R_SetMode` takes the drawable's size on a HighDPI window as gl1 does; on macOS the
  client never asks for one (`Glimp_DetermineHighDPISupport` sets `SDL_WINDOW_HIGH_PIXEL_DENSITY`
  on Wayland only), so there a window's pixels are the mode's size (measured: the base, which
  read the window's pixels, wrote every windowed screenshot at the mode's size).
- **vsync.** `r_vsync` sets the layer's `displaySyncEnabled` at attach and between frames when it
  changes (any value but 0 is on, as gl1's swap interval); `IsVSyncActive` reads the property back
  from the layer (`rmb_vsync`), and with `developer 1` the change prints the state read back.
- **Gamma and intensity** as gl1: `vid_gamma` and `gl1_intensity` are read by `R_InitImages`
  (the gamma and intensity tables, `rm_sw_gamma`), so a change applies at `vid_restart`;
  `RI_BeginFrame` clears `vid_gamma->modified` as gl1's does.
- **The ledger** counts a sixth kind, `state`: the shader library, the pipeline states, the
  depth-stencil states and the samplers (`RMB_SET_STATE` in `rmb_resource.m`, made again by
  `R_TextureMode`). `rm_ledger_kind_live` and `rm_ledger_clean` read it per kind; the teardown
  line of every run reads `0 live objects`, `state 46/46` (1 library, 25 pipelines (the 24 and
  the alpha pass, FIX53), 4 depth-stencil states, 8 samplers made twice).
- **Completion handlers after unload.** The handlers of ref_metal's command buffers are blocks
  whose code and release helpers are in `ref_metal.dylib`, and the bounded waits of teardown
  (the frame slots, `RMB_GPU_WAIT_MS`) can give up on a hung GPU before Metal has run or released
  them. They never run unmapped code because the image is never unmapped: `RI_Init`, before the
  first command buffer, takes a reference with `dlopen(RTLD_NOLOAD | RTLD_NODELETE)` on its own
  path (`RM_KeepMapped`, `rm_misc.c`), which dlopen(3) documents as never removed by `dlclose`;
  and dyld already keeps an image with Objective-C metadata mapped (measured: after `dlclose` a
  plain C dylib is unmapped and `ref_metal.dylib` and the shim's `ref_gl1.dylib` are not). The
  handlers touch only the semaphores they captured (retained by the block) and an atomic counter
  of the image, so a late one after `rmb_close` is harmless; the normal path's waits stay bounded.
  Since the image was already kept by dyld, the statics surviving a `vid_restart` are what they
  were before N10. The shim's open note (`docs/plans/metal-shim-design.md`, section 7) is met for
  its dylib by dyld's behaviour alone; its code is not changed (not this group's).
- **Selection.** `VID_CheckChanges` tries `gl3`, `metal`, `gl1`, `soft` under `__APPLE__` and
  `gl3`, `gl1`, `soft` elsewhere (the preprocessed source, both). The video menu lists
  `"[Metal     ]"` on macOS when `ref_metal` is present (the list shows only the renderers it finds, as for
  `gl4` and `vk`), with gl1's settings: the intensity, overbright and minimum-light sliders and
  the texture filter, which `ref_metal` reads by gl1's names (decision 7), and gl1's "apply
  required" on the brightness slider. Off macOS the entry is not built. A static assertion holds
  the table to `MAXRENDERERS` (6 entries with Metal, 6 slots).
- **Failure paths.** Every failing step of `RI_Init` and `RI_InitContext` releases what it took:
  `rmb_open` drops the device when the queue fails; a failed attach or resource load destroys the
  view (`RI_ShutdownContext`); a failed pipeline, depth state or staging ring closes the resources
  made so far (`rmb_resources_close`); a frame that cannot get its targets gives its slot back.
  The engine calls `Shutdown` after a failed `Init`, and every shutdown step is safe on a
  partial init (N1 to N9).

Deviations from gl1, each only where gl1 cannot be copied:

- gl1's frame is the default framebuffer; here it is the offscreen target, so a frame larger than
  the window is drawn and read whole (gl1's `glReadPixels` outside the window reads undefined
  pixels), and only its bottom-left part is presented, as gl1's.

Measured ([`docs/runbook/TASK93.md`](../runbook/TASK93.md) has the commands and tables):
every scenario of section 11 at its value, `particles` and `dlights` seeded, against two
`gl1-metal` records at the base commit where there are two; a scratch `world` with `vid_gamma 1.6`
and `gl1_intensity 3` at score 0; eight restart cycles through `metal`, `gl1` and `soft` under
`ASAN=1` and the validation layer clean; `leaks --atExit` 0 leaks in every configuration, `metal`
growing per restart within `gl1`'s and `soft`'s; the screenshot at the mode's size in every mode
tried, where the base wrote the window's size in the two fullscreen-window cases; 51 mutants of
the five new functions, all killed.

Handed over:

- The TASK98 case (`vid_fullscreen 1` falling back to another display mode) does not appear on
  this host, where the display mode switch fails and the client reverts to a window; it is to be
  repeated on the bare-metal host (FIX45's acceptance there). The fullscreen-window case, which
  shows the same defect, is measured here.
- Cppcheck is not installed on this host; CI runs it.

## 26. As built: MetalFX scalers for the 3D view (TASK111)

`r_metalfx` selects `MTLFXSpatialScaler` (1), `MTLFXTemporalScaler` (2) or
`MTLFXTemporalDenoisedScaler` (3, run as 2 until a ray-traced effect exists) for the world
view, at `r_metalfx_scale` (0: 1080 lines from apple9 on, 720 below), with
`r_metalfx_modes` the read-only mask of what the GPU supports
([decision 0011](../decisions/0011-metalfx-framework.md), `doc/040_cvarlist.md`). MetalFX
is weak-linked into `ref_metal` only. The pure part is `rm_metalfx.c`
(`tests/metal/rm_fx_test.c`), the engine side `rm_fxscene.c`, the back end `rmb_metalfx.m`;
the scaler runs at the G-buffer contract's seam, in place of the bilinear stretch of
`rmb_gbuf_view_end`. With the defaults every pin is byte-identical to the base and no
MetalFX object is made. Frame generation (`r_metalfx_interp`) reads 0 everywhere: it is
not built. The runs, the fallbacks on this VM, the reset events, the mutants and the
bare-metal hosts' commands are in the card file
[MetalFX scalers for the 3D view](../runbook/TASK111.md).
