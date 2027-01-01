# Pin scenarios (TASK27)

One file per rendering feature, so a failing pin names the feature. A
scenario is a list of `set <cvar> <value>` lines. `scripts/pins.sh record`
passes each line to the engine as a `+set` argument and then starts the demo
with `+demomap` (`PINS_DEMO`, default `demo1.dm2`), so all scenarios follow
the same camera path and differ only in what is drawn. The exception is
`cinematic`: `PINS_DEMO` names a cinematic under `video/` instead (for
example `PINS_DEMO=idlog.cin PINS_EVERY=7`), which `+demomap` plays the same
way, and the engine then captures every Nth cinematic frame rather than
every Nth rendered frame. The Metal renderer is started with `r_pixel_dlights`,
`r_particle_fade` and `r_water_ripple` at 0, though they are on by default,
since the references are without them (TASK382); a scenario that sets one wins.
`record` holds you to the pairing: `cinematic`
needs a `.cin` and any other scenario refuses one. Nothing here is
derived from game data, so the files are committed (INFORM9).

The format has one reader, `scenario_sets` in `scripts/pins.sh` (FIX122):
it holds every refusal (any line that is not `set <cvar> <value>`, the
cvars the driver sets itself, the ones that choose a directory or the game
module, `..` in a value, a value starting with `-` that is not a number).
`scripts/pins.sh scenario-args <file>` prints what it accepts, and the bench
harness's quake2 adapter and the MetalFX report generator read every
scenario through it. The cases each of them is held to are in
`scripts/pins/scenario-cases.txt` (`tests/check-scenario-parsers.sh`).

| Scenario | Drawn |
|---|---|
| `world` | world surfaces, lightmaps, sky, water |
| `world-fullbright` | `world` with `r_fullbright 1`: world surfaces without lightmaps, sky, water (TASK87, `ref_metal` N4) |
| `dlights` | `world` with `cl_lights 1`: the dynamic lights on the world's lightmaps; not deterministic unseeded (the engine PRNG gives the lights their radii), so recorded with `PINS_SEED`, also with `PINS_DEMO=demo2.dm2 PINS_EVERY=7` for the animated lightstyles (TASK91, `ref_metal` N8) |
| `world-lmcubic` | `world` with `metal_lightmap_filter 1`: the cubic lightmap filter of `ref_metal`; other renderers ignore the cvar (TASK120) |
| `rt-shadows` | `dlights` with `r_rt_shadows 1`: the dynamic lights added in `ref_metal`'s resolve, each with a ray-traced shadow; other renderers ignore the cvar; temporal accumulation is off (`r_rt_temporal 0`, the design's pins run without it, TASK59) and the pass draws no noise, so the frames are stateless; recorded with `PINS_SEED`, as `dlights`, and judged against `ref_metal` itself (TASK55) |
| `rt-shadows-stage1` | `rt-shadows` with `r_rt_stage 1`: the shadow rays cast in the lighting resolve's fragments; recorded with `PINS_SEED` and compared with `rt-shadows` at `--threshold 0.005`; its log must hold the render-stage line, so `record` fails where the compute dispatch ran (FIX362) |
| `rt-shadows-entities` | `rt-shadows` with `cl_entities 1`: the brush entities, which gl1 lights in their model's space with the light's world origin, and the alias models, which the pass never lights, in the double-count check; recorded with `PINS_SEED`, as `dlights` (TASK55) |
| `rt-shadows-half` | `rt-shadows` with `r_rt_shadows_scale 0.5`: the shadow rays traced at one pixel of each 2 x 2 block and upsampled to every drawn pixel by the joint bilateral rule, each pixel's lights and their adds its own and only a light's visibility taken from the traced pixels whose light set holds it (TASK126, option E); stateless as `rt-shadows`, recorded with `PINS_SEED`, its frames differ from `rt-shadows`'s; no band of its own, so its companion is nominal, `particles` |
| `rt-ao` | `world` with `r_rt_ao 1`: the world's lightmap term darkened by `ref_metal`'s ray-traced ambient occlusion, two hemisphere rays a pixel; other renderers ignore the cvars; temporal accumulation is off (`r_rt_temporal 0`, the design's pins run without it, TASK59) and the noise is fixed (`r_rt_ao_seed 1`), so the frames are stateless; judged against `ref_metal` itself (TASK57) |
| `rt-ao-stage1` | `rt-ao` with `r_rt_stage 1`: the ambient-occlusion rays cast in a fragment pass at half the view's size; compared with `rt-ao` at `--threshold 0.005`; its log must hold the render-stage line, so `record` fails where the compute dispatch ran (FIX362) |
| `rt-ao-entities` | `rt-ao` with `cl_entities 1`: the brush entities and the alias models, which the rays meet and the pass never darkens; recorded with `PINS_SEED`, as `models` (TASK57) |
| `bloom` | `rt-ao-entities` with `r_bloom 1`: `ref_metal`'s bloom, a halo round what gives light in the view (the map's light surfaces, the sky, explosions, shots), before the 2D layer; its frames without the pass are `rt-ao-entities`' own at the same seed, and no pixel of a frame is darker than there (`scripts/pins/bloom-limit.sh` records both and holds that); its log must hold the pass's line; recorded with `PINS_SEED`, as `models`; other renderers ignore the cvar (TASK425) |
| `bloom-dark` | `bloom` for a view with no light source in it, which the bloom leaves as it is: needs `PINS_DEMO=dark.dm2` from `make-demo dark`, a camera that does not move; `scripts/pins/bloom-limit.sh` compares it with `rt-ao-entities` of the same demo (no pixel by more than 1/255, the mean not at all); a lamp behind a wall keeps the bloom's passes running, which its log line holds; recorded with `PINS_SEED` (TASK425) |
| `rt-sun` | `world` with `r_rt_sun 1`: dim world surfaces lit by `ref_metal`'s ray-traced sun where a ray toward it reaches the sky (`r_rt_sunscale 0.35`, below `r_rt_sunfloor 0.5`, the direction from `scripts/rt/sun-angles.txt` or `r_rt_sun_angles`); a map under 2 % sky draws `world`'s frames; other renderers ignore the cvars; temporal accumulation is off (`r_rt_temporal 0`, the design's pins run without it, TASK59) and the pass draws no noise, so the frames are stateless; no footprint band yet, so its companion is `models`; judged against `ref_metal` itself (TASK56) |
| `rt-sun-stage1` | `rt-sun` with `r_rt_stage 1`: the sun rays cast in a fragment pass; its frames are `rt-sun`'s byte for byte; its log must hold the render-stage line, so `record` fails where the compute dispatch ran (FIX362) |
| `rt-sun-half` | `rt-sun` with `r_rt_sun_scale 0.5`: the sun traced at one pixel of each 2 x 2 block and upsampled to every drawn pixel by the joint bilateral rule, each pixel's light composed with its own angle to the sun (TASK126, option E); stateless as `rt-sun`, its frames differ from `rt-sun`'s; its companion is `models` |
| `rt-water` | `skywater` with `r_rt_water 1`: `ref_metal`'s ray-traced water reflections, one bounce, blended over the water (`r_rt_water_reflect 0.5`, the warp's tilt at `r_rt_water_normal 0.08`); other renderers ignore the cvars; recorded on `skywater`'s camera path (`PINS_DEMO=water.dm2`); temporal accumulation is off (`r_rt_temporal 0`, the design's pins run without it, TASK59) and the pass draws no noise; judged against `ref_metal` itself (TASK58) |
| `rt-water-stage1` | `rt-water` with `r_rt_stage 1`: the reflected rays cast in a fragment pass; recorded on `PINS_DEMO=water.dm2`, its frames are `rt-water`'s byte for byte; its log must hold the render-stage line, so `record` fails where the compute dispatch ran (FIX362) |
| `rt-water-entities` | `rt-water` with `cl_entities 1`: the brush entities and the alias models, which the reflection rays meet and the pass never reflects on; recorded with `PINS_SEED` on `skywater`'s camera path (`PINS_DEMO=water.dm2`), as `models` (TASK58) |
| `rt-water-half` | `rt-water` with `r_rt_water_scale 0.5`: the reflection rays traced at one pixel of each 2 x 2 block and upsampled to every drawn pixel by the joint bilateral rule on the water's class, each water pixel taking the reflection of the traced pixels next to it that found water of its own kind with a reflection, on its own surface (TASK126, option E); stateless as `rt-water`, on `skywater`'s camera path (`PINS_DEMO=water.dm2`), its frames differ from `rt-water`'s; no band of its own, so its companion is nominal, `models` |
| `rt-water-entities-half` | `rt-water-entities` with `r_rt_water_scale 0.5`, as `rt-water-half`: the models and brush entities the reflection rays meet, at the traced size (TASK126); recorded with `PINS_SEED` on `skywater`'s camera path (`PINS_DEMO=water.dm2`); no band of its own |
| `rt-water-ss-third` | `rt-water` with `r_rt_water_hits 0`, `r_rt_water_scale 0.33` and `r_rt_temporal 0.9`: the screen-space path traced at one pixel of each 3 x 3 block, the water's 3 x 3 blur at the traced size, and the upsample to every drawn pixel, as `rt-water-half` (TASK126, option E); the water keeps no history and no other ray-traced effect is on, so its frames are stateless; on `skywater`'s camera path (`PINS_DEMO=water.dm2`), its frames differ from `rt-water`'s; no band of its own, so its companion is nominal, `models` |
| `dlights-lmcubic` | `dlights` with `metal_lightmap_filter 1`; not deterministic unseeded, recorded with `PINS_SEED` (TASK120) |
| `hud2d-sharp` | `hud2d` with `metal_2d_sharp 1`: the sharp-bilinear sample of the 2D pictures of `ref_metal`; other renderers ignore the cvar (TASK119). At the harness's default 640x480 the 2D scale is 1, so it draws exactly `hud2d`; it tests the switch only at another size: `PINS_WIDTH=2560 PINS_HEIGHT=1440 scripts/pins.sh record metal hud2d-sharp`, judged against `hud2d` at that size, from which it must differ |
| `hud2d-scale8` | `hud2d` with `r_scale8bittextures 1`; the HUD pictures are in the scrap, which is smoothed but not scaled (TASK119) |
| `world-scale8` | `world` with `r_scale8bittextures 1`: the 8-bit world textures scaled by `scale2x` or `scale3x` and smoothed (TASK119) |
| `particles-cap` | `particles` with `metal_particle_cap 1`: the largest particle size of `ref_metal` scaled by `height / 480`; other renderers ignore the cvar; recorded with `PINS_SEED` (TASK122). At the harness's default height of 480 the factor is 1 and it draws exactly `particles`, so it tests the switch only at another height: `PINS_WIDTH=2560 PINS_HEIGHT=1440 PINS_SEED=1 scripts/pins.sh record metal particles-cap`, judged against a reference from a build with the switch, or against `particles` at 1440, from which it must differ |
| `world-metalfx1`, `world-metalfx2`, `world-metalfx3` | `world` with `r_metalfx` 1 (`MTLFXSpatialScaler`), 2 (`MTLFXTemporalScaler`) or 3 (`MTLFXTemporalDenoisedScaler`, run as 2 until a ray-traced effect exists) at `r_metalfx_scale 0.5`; other renderers ignore the cvars. A mode the GPU lacks falls back to the best one below with a line in `engine.log`: on the VM (spatial only) all three draw the frames of `world-metalfx1`, pixel for pixel (TASK111), and `record` refuses that (FIX365). `world-metalfx3` names the line of 3 running as 2 |
| `world-metalfx-interp` | `world` with `r_metalfx_interp 1`: frame generation is not built yet, so the cvar reads 0 with a line and the frames are `world`'s, pixel for pixel (TASK111); it names that line, which a GPU without the frame interpolator words differently, so `record` refuses it there |
| `retro` | `world` with `r_presentation 2`: `ref_metal`'s Retro post-process, the 3D view quantized to RGB565 with the 4 x 4 ordered dither, no filter and no curve (`r_retro_filter 0`, `r_retro_gamma 0`); since TASK185 also the 16-bit texels, with sides that are powers of two of at most 256 (TASK186), the nearest-mip filter and, above 480 lines, the 480-line view (at the harness default of 480 lines the view is unscaled); other renderers ignore the cvars and draw `world`; judged against `ref_metal` itself once the owner accepts the look (TASK184, PM4); its log must hold the one pass's line, so `record` fails in the other renderers and where the framebuffer-fetch pipeline did not build (FIX362) |
| `retro-filter` | `retro` with `r_retro_filter 1`: the Voodoo3's 2 x 2 output filter with its threshold over the dithered pixels (TASK184, TASK186); its log must hold the two passes' line (FIX362) |
| `rtprimary-world` | `world` with `r_presentation 3`: `ref_metal`'s Ray traced presentation (RT-primary), the lightmap off at the visible world surface and the direct light of the map's light entities in its place, one shadow ray a light, the 16 visible lights a pixel, the exposure fitted once at the map's load from a sample of its luxels (`r_rt_direct_exposure 0`), and the sky light and the sun (TASK189), one ray each a pixel; no temporal accumulation (`r_rt_temporal 0`, which every scenario of the mode sets, so that its records stay byte-identical now that `r_rt_temporal` also accumulates the mode's light, TASK190), each light traced and none sampled, the sky ray's noise fixed by `r_rt_direct_seed 1` (every scenario of the mode sets it), and the fit depends on the map alone, not on any frame, so the frames are the same run to run: a pin of `ref_metal` itself, judged byte for byte against the run before (the frames' hashes); the owner accepted the look on 2026-12-19 (PM11, TASK193); compared at the plan's 0.02 (a scenario cannot carry a threshold: it is `pins.sh compare`'s `--threshold`, default 0.02), also recorded with `PINS_DEMO=demo2.dm2 PINS_EVERY=7` (89 frames, `waste2`, whose captures 61 and 67 show an animated lightstyle; its text in `scripts/pins/text/demo2.dm2-every7.txt`); other renderers ignore the cvars and draw it as `world` (TASK188, PM6) |
| `rtprimary-direct` | `rtprimary-world` with `r_rt_direct_show 1`: the direct term alone, without the sky light and the sun (only the picture adds them), on white albedo; a pin as `rtprimary-world` (TASK188) |
| `rtprimary-vis` | `rtprimary-world` with `r_rt_direct_show 2`: the shadow visibility, grey by the share of the lights in range that their ray reached, dark blue where none is in range; a pin as `rtprimary-world` (TASK188) |
| `rtprimary-noshadow` | `rtprimary-world` with `r_rt_direct_show 3`: the direct term alone with no shadow ray traced, and no sky or sun ray, to compare with `rtprimary-direct` (the two differ by the shadows only); a pin as `rtprimary-world` (TASK188) |
| `rtprimary-sky` | `rtprimary-world` with `r_rt_direct_show 5`: the sky light's term alone, one cosine-weighted ray a pixel that returns the sky's colour where it reaches a sky face, on white albedo; a pin as `rtprimary-world` (TASK189) |
| `rtprimary-sun` | `rtprimary-world` with `r_rt_direct_show 6`: the sun's term alone, one ray a pixel toward TASK56's direction times N.L, on white albedo; a pin as `rtprimary-world` (TASK189) |
| `rtprimary-bounce` | `rtprimary-world` with `r_rt_direct_show 7`: the bounce alone, one cosine-weighted closest-hit ray a pixel that reads the stock lightmap at its hit times the hit face's albedo, on white albedo; a pin as `rtprimary-world` (TASK189 slice 2) |
| `rtprimary-denoise` | `rtprimary-world` with `r_rt_temporal 0.9`: RT-primary's light accumulated over the views (TASK190 slice 1) and then filtered by the 5 x 5 edge-aware filter, the summed light and not each term, full at one sample and none from 16 (slice 2), and the water reflections' 3 x 3 blur where water is in view; the sky ray's noise fixed by `r_rt_direct_seed 1`, so the frames are the same run to run; also recorded with `PINS_DEMO=water.dm2`, the pool of `base1`, where the blur runs (the warp follows the client clock, as in `skywater`); a pin as `rtprimary-world` (TASK190) |
| `rtprimary-dlights` | `rtprimary-world` with `cl_lights 1`: the dynamic lights as a term of RT-primary's light, each in range with one shadow ray, by gl1's radius rule; recorded with `PINS_SEED` (the engine PRNG sets a muzzle flash's radius, as in `dlights`), at the default demo and with `PINS_DEMO=demo2.dm2 PINS_EVERY=7`; seeded, a pin as `rtprimary-world` (TASK188 slice 3b) |
| `rtprimary-models` | `rtprimary-world` with `cl_entities 1` (no view weapon, `cl_gun 0`): the rastered alias models lit by RT-primary's traced light at their own point and normal, the world's terms (direct light with its shadow rays, dynamic lights, sky, sun and bounce) in gl1's model colour under the world's exposure, `r_rt_direct_models 1` (the default); glowing and minlight models are traced too, their glow pulse and minlight floor carried by their tag (slice 3); fullbright and depth-hacked models stay stock-lit; recorded with `PINS_SEED` (entities, as `models`); seeded, a pin as `rtprimary-world` (TASK191 slice 2, PM9) |
| `rtprimary-models-off` | `rtprimary-models` with `r_rt_direct_models 0`: every model stock-lit, the self-check that 0 is the stock split and light (its frames equal a build without the model pass running the same scene); seeded (TASK191 slice 2) |
| `rtprimary-models-vis` | `rtprimary-models` with `r_rt_direct_show 1`: the direct term alone on white albedo, the traced models' pixels in it in gl1's model colour (overbright, the minlight and gamma tables) while the world pixels show the linear term, so the two are not directly comparable; seeded (TASK191 slice 2) |
| `rtprimary-weapon` | `rtprimary-models` with the view weapon (`cl_gun 1`): the weapon rastered under RT-primary with its depth hack and lit per pixel by traced light at its own point and normal, in the traced shadows and the light along the demo's walk, and at the pull-back point (`MTL_RTM_PULLBACK` before the wall) in a frame where it pokes into a wall, which the walk may not show, so the host test holds that rule; the weapon casts no shadow; recorded with `PINS_SEED`; seeded, a pin as `rtprimary-models`; with `r_rt_direct_models 0` the weapon is stock-lit (TASK191 slice 3) |
| `rtprimary-models-temporal` | `rtprimary-weapon` with `r_rt_temporal 0.95`: the traced models and the view weapon accumulated over the frames with the world's light, each model pixel's traced light blended with its history where the G-buffer's motion vector says it was (the weapon's by its own projection), under a key of its own so that model and world history never mix, then put through the stock model colour, so the glow pulse and the minlight floor are each frame's; the model pixels are not filtered; recorded with `PINS_SEED`; seeded, a pin as `rtprimary-models` (TASK191 slice 4) |
| `rtprimary-weapon-gunshadow` | `rtprimary-weapon` with `r_rt_gunshadow 1`: the view weapon still left out of the ray-traced scene while `r_rt_direct_models` traces the models (`rm_rtm_gunshadow`), so it casts no shadow and no ray from its own pixels meets it; its frames equal `rtprimary-weapon`'s byte for byte, which the hold checks; recorded with `PINS_SEED`; seeded (TASK191 slice 3, its review) |
| `hdr` | `world` with `r_hdr 1`: `ref_metal`'s float16 frame target, read back as its SDR fallback (each channel clamped to white, in 8 bits); its own reference, not compared with `world`, since float16 blends round once where 8-bit ones round at each layer; other renderers ignore the cvar and draw it as `world` (TASK196, HD2); `r_hdr_peak 1` holds HD3's tone map to that clamp on any display, so the frames do not follow a display's headroom |
| `hdr-metalfx2` | `hdr` with `r_metalfx 2` at `r_metalfx_scale 0.5`: `MTLFXTemporalScaler` on `ref_metal`'s float16 view and frame, before the tone map; its own reference, not compared with `hdr` or `world-metalfx2`; where the device lacks the scaler `r_metalfx` reads the best supported mode below; other renderers ignore the cvars and draw it as `world` (TASK196, HD4) |
| `rt-sun-hdr` | `rt-sun` with `r_hdr 1` and `r_rt_sunscale 2`: the ray-traced sun over a float16 light, its sum with the lightmap kept above 1 (at `rt-sun`'s `0.35` it never passes 0.85, so a light cut to 1 would draw the same frames), read back as `hdr` is (each channel clamped to white, in 8 bits); its own reference, not compared with `rt-sun` or `hdr`; `r_hdr_peak 1`, as `hdr`; other renderers ignore the cvars and draw it as `world`; not recorded yet (TASK196, HD6) |
| `rtprimary-hdr` | `rtprimary-world` with `r_hdr 1`: RT-primary's light in float16, the sum of the direct light, the sky, the sun and the bounce kept above 1, read back as `hdr` is; its own reference, not compared with `rtprimary-world` or `hdr`; `r_hdr_peak 1`, as `hdr`; a pin as `rtprimary-world`; other renderers ignore the cvars and draw it as `world`; not recorded yet (TASK196, HD6) |
| `rt-all-metalfx2` | `dlights` with every ray-traced effect of `ref_metal` on, each at its `rt-*` scenario's values (`r_rt_shadows`, `r_rt_ao`, `r_rt_sun`, `r_rt_water`), `r_rt_temporal 0` (explicit, so a later default cannot move this pin; the `rt-*` pins rely on the default of 0), and `r_metalfx 2` at the default `r_metalfx_scale 0`: the effects traced at the scaler's internal size and upscaled by `MTLFXTemporalScaler`; at the harness's 480 lines the default scale is the view's own size (the GPU family's default rows are 720 or 1080), so `r_metalfx_scale 0.5` is recorded from a scratch copy; recorded with `PINS_SEED`, as `dlights`; `demo1.dm2` shows no warped water, so `r_rt_water` is exercised by recording it a second time on `skywater`'s camera path (`PINS_DEMO=water.dm2`), as `rt-water`; where the device lacks the temporal scaler `r_metalfx` reads the best supported mode below; other renderers ignore the cvars and draw it as `dlights` (TASK109) |
| `rt-all-e` | `rt-all-metalfx2` in section 2's configuration E: `r_metalfx 0` and every effect scale at 1/2 (`r_rt_shadows_scale`, `r_rt_sun_scale`, `r_rt_water_scale` and `r_rt_ao_scale` 0.5, AO's own default set explicitly), each effect traced at one pixel of each 2 x 2 block of the drawn view and upsampled to every drawn pixel; `r_rt_temporal 0`; recorded with `PINS_SEED`, as `dlights`; on `skywater`'s camera path a second time for the water (`PINS_DEMO=water.dm2`); without ray tracing the scales do nothing; other renderers ignore the cvars and draw it as `dlights` (TASK126) |
| `rt-all-h` | `rt-all-metalfx2` in section 2's configuration H: `r_metalfx 2`, `r_metalfx_scale 0.5` and every effect scale at 1/2 of that internal size, so each effect traces a sixteenth of the view's pixels, is upsampled to the internal size and the scaler upscales the frame (the hybrid, which needs no code of its own); `r_rt_temporal 0`, `r_metalfx_interp 0`; recorded with `PINS_SEED` and on `skywater`'s camera path as `rt-all-e`; where the device lacks the temporal scaler `r_metalfx` reads the best supported mode below; other renderers ignore the cvars and draw it as `dlights`. Its seeded record with the trace on is 132 of the engine's 144 argument words (`MAX_NUM_ARGVS`; each `set` line adds 3, as `tests/check-scenario-parsers.sh`'s `t_argcount` counts them), so four `set` lines can be added to it, and `rt-all-e` (126) has room for six (TASK126, TASK382) |
| `iq-ref` | the image-quality program's converged reference: every effect of `ref_metal` on at the output (`r_metalfx 0`, every effect scale at 1) with the player's scene (view weapon, entities, particles, dynamic lights), the 2D layer set apart (`r_hudscale 0`, `scr_centertime 0`, `con_notifytime -1`, `crosshair 0`), and `r_rt_temporal_reference 1`: RT7's history a plain running mean and no denoiser; recorded by `scripts/iqdrive.sh` with `PINS_SEED`; the other renderers ignore the cvars (TASK110 slice 3b) |
| `iq-a` | option A of the image-quality program on `iq-ref`'s scene: `r_metalfx 2`, `r_metalfx_scale 0`, every effect scale at 1, `r_rt_temporal 0.9`; recorded by `scripts/iqdrive.sh` with `PINS_SEED` (TASK110 slice 3b) |
| `iq-a-half` | `iq-a` at the other scale, `r_metalfx_scale 0.5`: H's internal size, so it and `iq-h` differ only in the effect scales (TASK110 slice 3b) |
| `iq-c` | configuration C of the image-quality program on `iq-ref`'s scene: native, `r_metalfx 0`, every effect scale at 1, `r_rt_temporal 0.9`; the frames the quality floor is defined from (TASK110 slice 4) |
| `iq-e` | option E on `iq-ref`'s scene: `r_metalfx 0`, every effect scale at 1/2 (TASK110 slice 3b) |
| `iq-h` | the hybrid H on `iq-ref`'s scene: `r_metalfx 2` at `r_metalfx_scale 0.5` and every effect scale at 1/2 (TASK110 slice 3b) |
| `iq-b` | option B on `iq-ref`'s scene: `r_metalfx 3`, the denoised scaler, at `r_metalfx_scale 0`, every effect scale at 1; recorded only where `r_metalfx_modes` holds 8; what ran is read from the `metal_stats` line (TASK110 slice 3b) |
| `iq-mask-mat` | the material mask of `iq-ref`'s scene: `r_rt_gbuffer_show 3` at the output size (`r_metalfx 0`, `r_rt_gbuffer_scale 1`, `r_hdr 0`), every effect off (TASK110 slice 3b) |
| `iq-mask-region` | the region mask of `iq-ref`'s scene: `r_rt_gbuffer_show 7`, as `iq-mask-mat` (TASK110 slice 3b) |
| `iq-mask-depth` | the linear depth view of `iq-ref`'s scene: `r_rt_gbuffer_show 8`, as `iq-mask-mat` (TASK110 slice 3b) |
| `rtprimary-metalfx2` | `rtprimary-world` with `r_metalfx 2` at the default `r_metalfx_scale 0`: RT-primary traced at the scaler's internal size and upscaled by `MTLFXTemporalScaler`, `r_rt_temporal 0`; the default scale as `rt-all-metalfx2`; a pin as `rtprimary-world`; other renderers ignore the cvars and draw it as `world` (TASK109) |
| `rtprimary-overlayfx` | `rtprimary-world` at `r_metalfx_scale 0.5` with the player's `r_metalfx 0`: the mode's overlay reads `r_metalfx` as 2, so RT-primary is traced at half the view's size and upscaled by `MTLFXTemporalScaler` with no scaler setting of the player's; at the default scale the harness's 480 lines are the view's own size and the mode runs no scaler of its own, so every other `rtprimary-*` pin is unchanged; where the device lacks the temporal scaler the overlay reads off; a pin as `rtprimary-world`; other renderers ignore the cvars and draw it as `world` (TASK190 slice 3) |
| `models` | world plus entities: alias models, sprites, beams, view weapon |
| `models-md5` | `models` with `r_md5 1`: `ref_metal` draws each alias model whose re-release MD5 files `import_md5` copied into the write directory from those files, the others from their MD2, with one console line per model; without the files, and in the other renderers, it draws `models`' frames and `record` fails: its log must hold the soldier's line `drawn from its MD5` (FIX357); recorded with `PINS_SEED` (TASK270) |
| `rtprimary-models-md5` | `rtprimary-models` with `r_md5 1`: the models RT-primary lights are drawn, lit and shadowed from their MD5, the shape the ray-traced scene holds for them (TASK270 slice 2); without the MD5 files, and in the other renderers, it draws `rtprimary-models`' frames and `record` fails as for `models-md5`; recorded with `PINS_SEED` |
| `rt-shadows-md5` | `rt-shadows-entities` with `r_md5 1`: the dynamic lights' shadows cast by the MD5's shape (TASK270 slice 2); without the MD5 files it draws `rt-shadows-entities`' frames and `record` fails as for `models-md5`; recorded with `PINS_SEED` |
| `monster-md5` | one monster drawn from its MD5 (`r_md5 1`): an infantry in its stand before a camera that does not move, no view weapon; needs `PINS_DEMO=monster.dm2` from `make-demo monster`; recorded with `PINS_SEED`; its log must hold the infantry's line `drawn from its MD5` (FIX357) |
| `item-md5` | one item drawn from its MD5 (`r_md5 1`): a jacket armor turning on the floor, the camera as in `monster-md5`; needs `PINS_DEMO=item.dm2` from `make-demo item`; recorded with `PINS_SEED`; its log must hold the armor's line `drawn from its MD5` (FIX357) |
| `weapon-md5` | one view weapon drawn from its MD5 (`r_md5 1`): the blaster in its idle while the player turns in place; needs `PINS_DEMO=lowsky.dm2` from `make-demo lowsky`; recorded with `PINS_SEED`; its log must hold the blaster's line `drawn from its MD5` (FIX357) |
| `particles` | everything, including particles, dynamic lights, screen blend |
| `hud2d` | 2D only: status bar, crosshair, console text; the GL renderers' screen blend off (`gl_polyblend 0`, TASK82) |
| `skywater` | world surfaces, sky and warped water, with the sky and water-warp settings fixed; no entities, particles, dynamic lights or blend; water needs `PINS_DEMO=water.dm2` from `make-demo water` |
| `cinematic` | a cinematic (`.cin`) stretched over the screen, no world; needs `PINS_DEMO` naming a cinematic |

Rules:

- `set timedemo 1` in every file: playback is locked to the demo stream.
- A scenario never names a demo and sets only cvars that exist in `src/`.
  `scripts/pins.sh selftest` (run by the gate) checks both.
- A scenario name matches `[a-z0-9_][a-z0-9_-]*` (for example `rt-ao`), and a
  value holds only `A-Z a-z 0-9 _ . -`: the engine re-joins its command line
  unquoted. The selftest checks the values and `record` refuses others.
- Every file sets every toggle, so no state leaks from one run to the next.
- This tree has no cvar that hides the status bar, so the status bar is in
  every scenario. Isolation is by the client-side toggles `cl_entities`,
  `cl_particles`, `cl_lights`, `cl_blend` and by `r_drawworld`. `cl_blend 0`
  clears the colour of the screen blend but not its alpha, so a pickup still
  darkens the screen; `gl_polyblend 0` (in `hud2d` only) keeps the blend out
  of `metal`. A pin run neither reads nor writes
  `config.cfg` (TASK39), so leaving it out of the other files leaks nothing
  into their runs.
- A scenario that cannot be deterministic says so in a `// nondeterministic:`
  line and is accepted at a looser threshold, recorded with the pin, or,
  like `dlights`, is recorded with `PINS_SEED` and judged only seeded.
- A scenario's header comment ends with `// frames <demo> <count>` for each
  demo it is recorded with whose count is fixed: the frames the engine
  renders playing it (`timedemo.txt`), 689 for `demo1.dm2` in every
  scenario. `record` and `replay` fail when a run rendered another number
  (FIX48, `doc/100_renderpins.md`, *Input and the rendered-frame count*).
  `dlights` also has one for `demo2.dm2`. A made demo such as `water.dm2`
  and the cinematic have no line and are not checked. The line is in
  lower case and in the header; one in another case or below it is
  refused. A new scenario copies the line of the one it is derived from.
- A scenario that shows something only when the engine took a path it may
  silently not take names a text of that path in its header, `// log-line
  <text>`, one a file: `record`, `replay` and `compare` fail when the run's
  log does not hold it (FIX357, `doc/100_renderpins.md`, *The log line*).
  The text is a line the drawing code prints at the first frame it draws,
  never a loader's or that of the rule that chose the path. Every scenario
  that turns on `r_md5`, `r_rt_stage` or `r_presentation 2`, by any value the
  engine reads so, names one, of an effect it turns on and of the Retro route
  its filter takes, which
  the selftest checks from one table (`feature_lines` in `scripts/pins.sh`,
  FIX362); a card that adds a feature with a fallback adds its row.
- A run whose log says that something was not drawn, or was drawn by a fallback,
  is refused, whatever line the scenario names (`fallback_lines` in
  `scripts/pins.sh`, FIX365, `doc/100_renderpins.md`, *What the log says was not
  drawn*). A scenario that is for a fallback names the whole line of it. A
  scenario that sets a renderer's cvar no other sets adds it to one of the tables
  there: with its line, or to `no_fallback` with the reason it needs none.

## Content

What each scenario draws, as tags, and the full-content companion of every
scenario that draws no entities (TASK133). A scenario that sets
`cl_entities 0` isolates its effect from the alias models, sprites and beams
on the screen, and the effect is then judged on a picture that is not the
one a player sees: TASK55's ray-traced shadows passed on `cl_entities 0`
frames while a muzzle flash's light, inside its own model, shadowed 37 to 48 %
of the traced pixels with entities on. So a scenario with `cl_entities 0`
names a companion, a scenario that sets `cl_entities 1`, to be recorded and
judged beside it. Tags, from the cvars the scenario sets:

| Tag | The scenario draws it when |
|---|---|
| `world` | `r_drawworld 1` (not the cinematic) |
| `entities` | `cl_entities 1` |
| `alias-models` | `cl_entities 1` (the alias models, sprites and beams are one switch) |
| `particles` | `cl_particles 1` |
| `dynamic-lights` | `cl_lights 1` |
| `2d` | `r_drawworld 0`: the 2D elements are the subject |
| `cinematic` | the `cinematic` scenario only |

The status bar is in every scenario and is not a tag. The scenario, its
tags (comma separated) and its companion (`-` when it sets `cl_entities 1`)
form one row each; `scripts/pins.sh check-content`, which the selftest runs
(case `content_tags`) and so the gate, fails on a scenario without a row, a
row without a scenario, a tag that does not follow the cvars, and a
`cl_entities 0` scenario whose companion is missing, is not a scenario, or does
not set `cl_entities 1`. The last `set` of a cvar in a file is the one that
counts, as it is in the engine's argument list.

A companion carries the effect only for a scenario that declares a footprint
band (see "Footprint band"). For such a scenario that sets `cl_entities 0`,
`check-content` also requires that the companion:

- declares the same bands, in its cfg's leading comment block;
- sets every one of the scenario's cvars, other than the ones below, to the
  same value (a cvar the companion sets and the scenario does not is free).

The cvars that may differ are the content cvars, which decide what is in the
scene, `cl_entities`, `cl_particles`, `cl_lights`, `cl_gun`, `cl_blend` and
`gl_polyblend` (the tags follow them, so a companion with particles is tagged
`particles`), and the demo and frame settings `timedemo`, `scr_conspeed`,
`cl_showfps`, `viewsize` and `crosshair`. Anything else, `r_metalfx`, a
ray-tracing cvar, `r_drawworld`, is an effect or a mode and must match, so the
companion is the same scene with entities on and the effect on.

For a scenario with no band the companion stays nominal: it only has to be a
scenario that sets `cl_entities 1`. That is every scenario in the tree today, so
`models` and `particles` are companions of effect-free neighbours by name, not
because they carry the effect (`world-metalfx1` sets `r_metalfx 1` and `models`
does not). An effect that declares a band names a companion that carries it; the
scenarios in the table whose effect is judged this way get a band and a real
companion when a card judges them. For `hud2d*` and `cinematic`, which draw no
3D view, the companion is nominal. A card that adds a scenario adds its row.

| Scenario | Tags | Companion |
|---|---|---|
| `world` | world | `models` |
| `world-fullbright` | world | `models` |
| `world-lmcubic` | world | `models` |
| `world-scale8` | world | `models` |
| `world-metalfx1` | world | `models` |
| `world-metalfx2` | world | `models` |
| `world-metalfx3` | world | `models` |
| `world-metalfx-interp` | world | `models` |
| `retro` | world | `models` |
| `retro-filter` | world | `models` |
| `rtprimary-world` | world | `models` |
| `rtprimary-direct` | world | `models` |
| `rtprimary-vis` | world | `models` |
| `rtprimary-noshadow` | world | `models` |
| `rtprimary-sky` | world | `models` |
| `rtprimary-sun` | world | `models` |
| `rtprimary-bounce` | world | `models` |
| `rtprimary-denoise` | world | `models` |
| `rtprimary-dlights` | world,dynamic-lights | `particles` |
| `rtprimary-models` | world,entities,alias-models | `-` |
| `rtprimary-models-off` | world,entities,alias-models | `-` |
| `rtprimary-models-vis` | world,entities,alias-models | `-` |
| `rtprimary-weapon` | world,entities,alias-models | `-` |
| `rtprimary-weapon-gunshadow` | world,entities,alias-models | `-` |
| `rtprimary-models-temporal` | world,entities,alias-models | `-` |
| `rtprimary-models-md5` | world,entities,alias-models | `-` |
| `hdr` | world | `models` |
| `hdr-metalfx2` | world | `models` |
| `rt-sun-hdr` | world | `models` |
| `rtprimary-hdr` | world | `models` |
| `dlights` | world,dynamic-lights | `particles` |
| `dlights-lmcubic` | world,dynamic-lights | `particles` |
| `models` | world,entities,alias-models | `-` |
| `models-md5` | world,entities,alias-models | `-` |
| `monster-md5` | world,entities,alias-models | `-` |
| `item-md5` | world,entities,alias-models | `-` |
| `weapon-md5` | world,entities,alias-models | `-` |
| `particles` | world,entities,alias-models,particles,dynamic-lights | `-` |
| `particles-cap` | world,entities,alias-models,particles,dynamic-lights | `-` |
| `hud2d` | 2d | `models` |
| `hud2d-sharp` | 2d | `models` |
| `hud2d-scale8` | 2d | `models` |
| `skywater` | world | `models` |
| `cinematic` | cinematic | `models` |
| `rt-shadows` | world,dynamic-lights | `rt-shadows-entities` |
| `rt-shadows-stage1` | world,dynamic-lights | `particles` |
| `rt-shadows-entities` | world,entities,alias-models,dynamic-lights | `-` |
| `rt-shadows-md5` | world,entities,alias-models,dynamic-lights | `-` |
| `rt-shadows-half` | world,dynamic-lights | `particles` |
| `rt-ao` | world | `rt-ao-entities` |
| `rt-ao-stage1` | world | `models` |
| `rt-ao-entities` | world,entities,alias-models | `-` |
| `bloom` | world,entities,alias-models | `-` |
| `bloom-dark` | world,entities,alias-models | `-` |
| `rt-water` | world | `rt-water-entities` |
| `rt-water-stage1` | world | `models` |
| `rt-water-entities` | world,entities,alias-models | `-` |
| `rt-water-half` | world | `models` |
| `rt-water-entities-half` | world,entities,alias-models | `-` |
| `rt-water-ss-third` | world | `models` |
| `rt-sun` | world | `models` |
| `rt-sun-stage1` | world | `models` |
| `rt-sun-half` | world | `models` |
| `rt-all-metalfx2` | world,dynamic-lights | `particles` |
| `rt-all-e` | world,dynamic-lights | `particles` |
| `rt-all-h` | world,dynamic-lights | `particles` |
| `iq-ref` | world,entities,alias-models,particles,dynamic-lights | `-` |
| `iq-a` | world,entities,alias-models,particles,dynamic-lights | `-` |
| `iq-a-half` | world,entities,alias-models,particles,dynamic-lights | `-` |
| `iq-c` | world,entities,alias-models,particles,dynamic-lights | `-` |
| `iq-e` | world,entities,alias-models,particles,dynamic-lights | `-` |
| `iq-h` | world,entities,alias-models,particles,dynamic-lights | `-` |
| `iq-b` | world,entities,alias-models,particles,dynamic-lights | `-` |
| `iq-mask-mat` | world,entities,alias-models,particles,dynamic-lights | `-` |
| `iq-mask-region` | world,entities,alias-models,particles,dynamic-lights | `-` |
| `iq-mask-depth` | world,entities,alias-models,particles,dynamic-lights | `-` |
| `rtprimary-metalfx2` | world | `models` |
| `rtprimary-overlayfx` | world | `models` |

TASK55 adds `rt-shadows` (tags `world`, `dynamic-lights`; companion
`rt-shadows-entities`) and `rt-shadows-entities` (tags `world`, `entities`,
`alias-models`, `dynamic-lights`; companion `-`) here, and the cfg of each
carries `// footprint darker 0..0.12` in its leading comment block (0.05 holds without
entities, whose worst frame is 1.44 % darker, but not with them: see `docs/runbook/TASK55.md`). `rt-shadows`
then has to pass the rule above: `rt-shadows-entities` declares the same band and
sets every cvar of `rt-shadows` (the ray-tracing ones too) to the same value,
and sets `cl_entities 1`.

## Footprint band

What an effect changes in the picture, and how much it may. Record the
scenario with the effect off and on (the cvar that switches it, or a replay of
one trace, which keeps the camera and the entities identical), then
`scripts/pins.sh footprint <scenario> --off <record> --on <record>` prints, per
frame, the share of pixels changed by more than 8 levels (`changed`), split
into `darker` and `brighter`, the largest change in levels (`max`) and the mean
change in levels (`mean`). A scenario declares the band its effect must stay
in with header lines in its cfg:

    // footprint darker 0..0.05
    // footprint max 0..90

A line is `// footprint <metric> <lo>..<hi>`, the metric one of `changed`,
`darker`, `brighter` (shares of the pixels, 0 to 1), `max` or `mean` (levels,
0 to 255), both bounds inclusive; any number of lines, in the cfg's leading
comment block (the lines before its first `set`). A line that starts `//` and
`footprint` and is not of that form, `//footprint ...` for one, is an error, not
a comment. The scenario has to exist: a misspelled name is refused. `max` and
`mean` average the three channels, so the table also has `chmax`, the largest
change of any one channel, which shows a shift of colour alone. The command
names every frame outside a band and exits non-zero. A scenario without such a line has its
footprint reported and never fails. To set a band: record the effect on the
`cl_entities 0` scenario, read the worst frame, and set the upper bound at a
small multiple of it (TASK55: about 1 % darker without entities, band
`darker 0..0.05` held without entities); the entity-bearing companion carries the same band, which is
where a defect that only shows with entities is caught. `--band` replaces the
cfg lines for one run. `scripts/pins.sh where` draws where the effect changed
the picture, for the owner.

First run on game data (TASK39, on `soft`, a renderer that was removed since,
TASK382): `world` and `hud2d` are
identical run to run; `models` and `particles` are not and carry their
measured thresholds in their `// nondeterministic:` lines. The owner's data
holds `demo1.dm2` and `demo2.dm2`. Behind the 2D elements of `hud2d`,
`soft` showed a uniform dark grey; `metal` was not measured
(see `docs/runbook/TASK39.md`).

Added by TASK40 (`soft`, two runs each and a third): `skywater` and
`cinematic` are identical run to run (score 0 on every frame). On
`demo1.dm2` the sky is in frame 21 at the default `PINS_EVERY` 30; neither
demo showed warped water on any frame looked at, so `skywater` exercises
the sky and the water-warp settings but not a water surface on this data.
`cinematic` was recorded with `idlog.cin`. See `docs/runbook/TASK40.md` for the frame
lists.

Added by TASK70: a demo that shows water, made from the game data by a
committed console script and never committed itself.
`scripts/pins.sh make-demo water` runs `scripts/pins/demos/water.cfg` and
leaves `water.dm2` beside the binary (`release/baseq2/demos/`); record
`skywater` from it with `PINS_DEMO=water.dm2`. A console `wait` is a
lower bound on time, so the demo is longer on a busy host; the script
states the message range it must give and `make-demo` fails a demo
outside it. From a demo in range (`soft`, the default `PINS_EVERY` 30)
the first 2 frames show the pool of `base1` from just above its surface
and the rest (2 or 3) from under it: a demo of 96 to 147 messages gives 4
or 5 frames, and the id of a record includes the demo's checksum. Records of one demo file compared at score 0
in 27 pairs, but differ slightly when the engine stalls, so `skywater`
from `water.dm2` is accepted at `--bad-threshold 0.03` (its
`// nondeterministic:` line and the runbook). A script under
`scripts/pins/demos/` may use only commands that exist in `src/`; the
driver checks that before it runs one, and the selftest checks every
committed script.

Added by TASK56 (review round 1): `scripts/pins.sh make-demo lowsky` runs
`scripts/pins/demos/lowsky.cfg` and leaves `lowsky.dm2`, a demo on
`fact2`, whose sky `ref_metal` measures at 0.72 % of the world's face
area, under `r_rt_sun`'s 2 % threshold; the player stands at the level
start and turns in place. `rt-sun` recorded from it with
`PINS_DEMO=lowsky.dm2` draws `world`'s frames: on `ref_metal`, 7 of 7
frames byte-identical with `PINS_SEED=1` (`docs/runbook/TASK56.md`).

Added by TASK382: `scripts/pins.sh make-demo arsenal` runs
`scripts/pins/demos/arsenal.cfg` and leaves `arsenal.dm2`, a demo on
`waste1` with slime, the BFG's sprite, the hyperblaster's bolts, the
railgun and the blend of two power-ups over each other. `particles` is
recorded from it with `PINS_DEMO=arsenal.dm2 PINS_EVERY=15`.

Added by FIX357: `scripts/pins.sh make-demo monster` and `make-demo item`
run `scripts/pins/demos/monster.cfg` and `item.cfg` and leave
`monster.dm2` and `item.dm2`: at `base1`'s start an infantry, and a jacket
armor, spawned in front of the player, who does not move. The client cannot
draw one entity alone (`cl_entities` is all or none), so the demos hold one
in view. `monster-md5` and `item-md5` are recorded from them, and
`weapon-md5` from `lowsky.dm2`, which shows the blaster and turns.

Added by TASK425: `scripts/pins.sh make-demo dark` runs
`scripts/pins/demos/dark.cfg` and leaves `dark.dm2`: the player stands at
the start of `waste1`, where no light source is seen (the start of
`base1` has lamps) and one behind a wall keeps the bloom's passes running. `bloom-dark` is recorded from it.

Added by TASK91 (`ref_metal` N8): `dlights`. Unseeded, two `gl1-metal`
records differ wherever a muzzle-flash or explosion light reaches (worst
score 0.009399 on `demo1.dm2`, 0.012701 on `demo2.dm2` at `PINS_EVERY=7`,
over five records each), by more than a missing lightstyle update moves a
frame, so no unseeded threshold guards the update. It is recorded with
`PINS_SEED` (any value, the same for the reference and the candidate,
compared with `--ref-id`): two `gl1-metal` records at `PINS_SEED=1` were
identical byte for byte on all 23 frames of `demo1.dm2` and all 89 of
`demo2.dm2` every 7th, and `metal` compared at `--threshold 0.005
--bad-threshold 0.001` on every frame of both (worst score 0.000001, bad
0.000013). On `demo2.dm2` every 7th frames 51, 61, 63, 67 and 69 show an
animated lightstyle; a seeded control with `gl1_dynamic 0` goes over those
values on 61, 67 and 69 (and on 29 frames whose dynamic light it drops),
while on 51 and 63 it moves pixels by one level only. See
`docs/runbook/TASK91.md`.
