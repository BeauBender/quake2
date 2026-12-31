# Renderer Frame Pins

The renderer frame pins compare what the renderer draws with what an
earlier build of it, or a renderer library of your own, drew from the same demo.
A pin is a set of screenshots taken while a demo plays, one every Nth
frame, kept in a local store outside the source tree. `scripts/pins.sh`
records pins and compares them frame by frame. This is a tool for
renderer work: players never need it.

The frames come from the retail game data, so a pin can only be made on
a machine that has that data. Neither the data nor the store (frames,
manifests, logs, traces) is ever committed or uploaded; the store stays
on the machine that made it. The one exception is evidence for a pull
request: a scaled still and a short clip rendered from two pins, which
`scripts/pins.sh evidence-publish` may upload (see *Evidence for a pull
request* below and decision record
[0007](../docs/decisions/0007-pr-evidence-frames.md)). These pins are not the unit-test pins of
[Unit Tests, Pins And Coverage](085_unittests.md), which are committed
text files and need no game data.

## What you need

* The client and the renderer to test, built from this tree (`make
  client ref_metal game`, or `make`). `record` refuses a
  build that `make -q` reports out of date.
* The game data: a directory that holds `baseq2/` with the `.pak` files
  of the full game.
* A directory for the store, outside this repository and outside any
  other git work tree.

## Environment variables

* `PINS_BASEDIR`: the directory holding `baseq2/` (the game data). It is
  only read; nothing is written into it.
* `PINS_STORE`: the pin store. Default: `~/.quake2-pins`. `record` and
  `compare` refuse a store inside this repository or any git work tree.
* `PINS_DEMO`: what the scenario plays, a file name without a path: a
  demo under `demos/` ending in `.dm2`, or a cinematic under `video/`
  ending in `.cin`. Default: `demo1.dm2`.
* `PINS_TIMEOUT`: seconds after which a run that has not ended is
  killed and marked incomplete. Default: 600.
* `PINS_EVERY`: capture every Nth frame. Default: 30.
* `PINS_WIDTH`, `PINS_HEIGHT`: the window size. Default: 640 x 480.
* `PINS_BIN`: an engine binary other than `release/quake2` of this tree;
  its checksum becomes part of the pin's name, so `compare` needs the
  same value.
* `PINS_TRACE`: `0` records no renderer trace beside the frames (see
  *Recording*). Default: a trace is recorded. It does not change the
  frames and is not part of the pin's name.
* `PINS_SEED`: 1 to 9 digits without a leading zero (`0` itself is
  accepted, `01` is refused: it would be seed 1 under a second pin
  name), a fixed seed for the engine's random
  numbers (the engine's `pins_seed`), applied whenever a map is
  registered, so `models` and `particles` draw the same explosions and
  particles, and `dlights` the same lights, on every record. It needs the trace (`PINS_TRACE=0` is
  refused) and is part of the pin's name. Default: unset, the seed comes
  from the operating system as in a normal game.
* `PINS_HIDPI`: `1` runs the engine with `vid_highdpiaware 1`, so on a
  display of pixel density 2 (a Retina display) the `PINS_WIDTH` x
  `PINS_HEIGHT` window draws and captures twice that size in pixels;
  `PINS_HIDPI=1` is part of the pin's name. Default: unset (or `0`), the
  engine runs with `vid_highdpiaware 0` and captures `PINS_WIDTH` x
  `PINS_HEIGHT` pixels on any display, and a pin keeps the name it had
  before this setting existed. Any other value is refused. `record`
  writes the value as `hidpi 0` or `hidpi 1` into `settings.txt` beside
  the frames, `replay` into its `replay.txt`. `replay` refuses
  `PINS_HIDPI=1`: a trace is replayed at `PINS_WIDTH` x `PINS_HEIGHT`.
  A scenario may not set `vid_highdpiaware`. Without `--ref-id`, `compare`
  takes the newest complete pin of the reference renderer whatever its
  `PINS_HIDPI`, as it does whatever its `PINS_WIDTH`; pass `--ref-id` to
  compare a pin with one of the other value.

The store path, `PINS_BASEDIR`, `PINS_DEMO` and scenario values may hold
only `A-Z a-z 0-9 _ . / -`, except that `PINS_DEMO` is a bare file name
and holds no `/`. The engine joins its command line back together
without quoting.

## Scenarios

A scenario is a file in `scripts/pins/scenarios/` that lists `set <cvar>
<value>` lines. It switches drawing features on and off, so that a
failing pin names the feature. A scenario never names a demo; every
scenario plays `PINS_DEMO`, so all of them follow the same camera path.

| Scenario | What is drawn |
|---|---|
| `world` | world surfaces, lightmaps, sky, water |
| `world-fullbright` | `world` with `r_fullbright 1`: world surfaces without lightmaps, sky, water |
| `dlights` | `world` with `cl_lights 1`: the dynamic lights on the world's lightmaps (with `gl1_flashblend 1`, the flash blobs instead) |
| `world-lmcubic` | `world` with `metal_lightmap_filter 1`: the cubic lightmap filter of the Metal renderer |
| `dlights-lmcubic` | `dlights` with `metal_lightmap_filter 1`; recorded with `PINS_SEED` like `dlights` |
| `hud2d-sharp` | `hud2d` with `metal_2d_sharp 1`: the sharp-bilinear sample of the 2D pictures of the Metal renderer. At the harness's default 640x480 the 2D scale is 1, so it draws exactly `hud2d`; it tests the switch only at another size: `PINS_WIDTH=2560 PINS_HEIGHT=1440 scripts/pins.sh record metal hud2d-sharp`, judged against `hud2d` at that size, from which it must differ |
| `hud2d-scale8` | `hud2d` with `r_scale8bittextures 1` |
| `world-scale8` | `world` with `r_scale8bittextures 1`: the 8-bit world textures scaled up and smoothed |
| `world-metalfx1`, `world-metalfx2`, `world-metalfx3` | `world` with `r_metalfx` 1, 2 or 3 at `r_metalfx_scale 0.5`: the 3D view drawn at half size and upscaled by a MetalFX scaler. Where the GPU lacks a mode it falls back to the best one below, so on a GPU with only the spatial scaler all three draw `world-metalfx1`'s frames, and `record` refuses the fallback (*What the log says was not drawn* below). `world-metalfx3` names its own line: it is for mode 3 running as 2 without a ray-traced effect |
| `world-metalfx-interp` | `world` with `r_metalfx_interp 1`; frame generation is not built yet, so it draws `world`'s frames, and names the line that says so. A GPU without the frame interpolator logs another line ("is not supported on this device"), so `record` refuses the scenario there |
| `rt-sun` | `world` with `r_rt_sun 1`: the Metal renderer's ray-traced sun and sky shadow, new light on the world's dim surfaces where a ray toward the sun reaches the sky (a map whose sky is under 2 % of its face area, and a GPU without ray tracing, draw it as `world`); judged against the Metal renderer itself (TASK56) |
| `rt-shadows-stage1`, `rt-ao-stage1`, `rt-sun-stage1`, `rt-water-stage1` | `rt-shadows`, `rt-ao`, `rt-sun` and `rt-water` with `r_rt_stage 1`: the effect's rays cast in a fragment pass, not in a compute dispatch. The picture is the same on either, so each names the render-stage line, and `record` fails where the dispatch ran (*The log line* below). Compare each with its twin: the shadows, both recorded with the same `PINS_SEED`, at `--threshold 0.005`; the AO at `--threshold 0.005`; the sun at 0; the water, both recorded with `PINS_DEMO=water.dm2`, at 0 (FIX362) |
| `rt-sun-half` | `rt-sun` with `r_rt_sun_scale 0.5`: the Metal renderer's sun traced at a quarter of the pixels (one of each 2 x 2 block) and upsampled to every drawn pixel, each pixel lit with its own angle to the sun; its frames differ from `rt-sun`'s and are the same on every run (TASK126) |
| `rt-shadows-half` | `dlights` with `r_rt_shadows 1` and `r_rt_shadows_scale 0.5`: the Metal renderer's dynamic-light shadows traced at a quarter of the pixels (one of each 2 x 2 block) and upsampled to every drawn pixel, each pixel adding its own lights and taking only their shadow from the traced pixels next to it; recorded with `PINS_SEED` like `dlights`, its frames differ from those at `r_rt_shadows_scale 1` and are the same on every seeded run (TASK126) |
| `rt-water-half` | `rt-water` with `r_rt_water_scale 0.5`: the Metal renderer's water reflections traced at a quarter of the pixels (one of each 2 x 2 block) and upsampled to every drawn pixel, each water pixel taking the reflection of the traced pixels next to it that found water of its own kind on its own surface; on `skywater`'s camera path (`PINS_DEMO=water.dm2`), its frames differ from `rt-water`'s and are the same on every run (TASK126) |
| `rt-water-entities-half` | `rt-water-entities` with `r_rt_water_scale 0.5`, as `rt-water-half`, with the models and brush entities the reflections meet; recorded with `PINS_SEED` (TASK126) |
| `rt-water-ss-third` | `rt-water` with `r_rt_water_hits 0`, `r_rt_water_scale 0.33` and `r_rt_temporal 0.9`: the Metal renderer's water reflections on the screen-space path, traced at a ninth of the pixels (one of each 3 x 3 block), blurred at that size and upsampled to every drawn pixel, as `rt-water-half`; on `skywater`'s camera path (`PINS_DEMO=water.dm2`), its frames differ from `rt-water`'s and are the same on every run (TASK126) |
| `particles-cap` | `particles` with `metal_particle_cap 1`: the particle size limit of the Metal renderer scaled by `height / 480`; recorded with `PINS_SEED` like `particles` |
| `retro` | `world` with `r_presentation 2`: the Metal renderer's Retro post-process, the 3D view in RGB565 with the 4 x 4 ordered dither, no filter and no curve, and since TASK185 the 16-bit textures, with sides that are powers of two of at most 256 (TASK186), and, above 480 lines, the 480-line view; judged against the Metal renderer itself; the owner accepted the look on 2026-12-30 (TASK184, TASK186); its log must hold the one pass's line, so `record` fails where the framebuffer-fetch pipeline did not build (FIX362) |
| `retro-filter` | `retro` with `r_retro_filter 1`: the Voodoo3's 2 x 2 output filter with its threshold over the dithered pixels (TASK184, TASK186); its log must hold the two passes' line (FIX362) |
| `retro-gamma` | `retro` with what a player gets (`r_retro_filter 1`, `r_retro_gamma 2`) and `vid_gamma 1.4`: the curve of the frame's last pass, with the brightness slider in it (TASK186). Record it at 640 x 480 and in a window of more than 480 lines (`PINS_WIDTH`, `PINS_HEIGHT`), where the view is drawn at 480 lines and stretched; its log must hold the two passes' line |
| `retro-voodoo2` | `retro` with `r_retro_filter 2` and `r_retro_gamma 1`: the Voodoo2's output filter and the other curve (TASK186); its log must hold the two passes' line |
| `retro-hud2d` | `hud2d` with `r_presentation 2`, `r_retro_filter 1` and `r_retro_gamma 2`: status bar, crosshair and console text through the dither, the filter and the curve of the frame's last pass, in their own texels (TASK186); its log must hold the two passes' line |
| `rtprimary-world` | `world` with `r_presentation 3`: the Metal renderer's Ray traced presentation, the lightmap off at the visible world surface and the direct light of the map's light entities in its place, the 16 visible lights a pixel, the exposure fitted once at the map's load from a sample of its luxels, with no temporal accumulation (`r_rt_temporal 0`, set by every RT-primary scenario, TASK190); deterministic, so a pin of the Metal renderer itself, judged byte for byte against the run before; the owner accepted the look on 2026-12-19 (PM11, TASK193); compared at 0.02 (`pins.sh compare`'s default `--threshold`; a scenario file cannot carry one), also with `PINS_DEMO=demo2.dm2 PINS_EVERY=7` for the lightstyles (TASK188) |
| `rtprimary-direct`, `rtprimary-vis`, `rtprimary-noshadow` | `rtprimary-world` with `r_rt_direct_show` 1, 2 or 3: the direct term alone, the shadow visibility, and the direct term with no shadow ray; none of the three traces or adds the sky light or the sun, which only the picture adds (TASK188, TASK189) |
| `rtprimary-sky`, `rtprimary-sun`, `rtprimary-bounce` | `rtprimary-world` with `r_rt_direct_show` 5, 6 or 7: the sky light's term alone, the sun's term alone and the bounce alone (the stock lightmap read at its hit, TASK189 slice 2), one ray a pixel each; every RT-primary scenario sets `r_rt_direct_seed 1`, so the sky's and the bounce's noise is the same run to run (TASK189) |
| `rtprimary-dlights` | `rtprimary-world` with `cl_lights 1`: the dynamic lights as a term of the Ray traced presentation, one shadow ray each; recorded with `PINS_SEED` like `dlights`, and with `PINS_DEMO=demo2.dm2 PINS_EVERY=7`; a pin as `rtprimary-world` (TASK188) |
| `rtprimary-models`, `rtprimary-models-off`, `rtprimary-models-vis` | `rtprimary-world` with `cl_entities 1` and no view weapon: the rastered alias models lit by the Ray traced presentation's traced light at their own point and normal, in the stock model colour (`r_rt_direct_models 1`); `-off` the same with `r_rt_direct_models 0`, every model stock-lit; `-vis` with `r_rt_direct_show 1`, the direct term alone on white albedo, where the model pixels are still shown in the stock model colour (overbright, the minlight and gamma tables) while the world pixels show the linear term, so the two are not directly comparable; recorded with `PINS_SEED` like `models`; a pin as `rtprimary-world` (TASK191) |
| `rtprimary-weapon` | `rtprimary-models` with the view weapon (`cl_gun 1`): the weapon drawn with its depth hack and lit per pixel by the Ray traced presentation's traced light at its own point and normal, in shadow and in light along the demo's walk, and just in front of a wall where it pokes into one (the pull-back point, held by the host test, since the walk may not frame it); the weapon casts no shadow; glowing and minlight models traced too; recorded with `PINS_SEED`; a pin as `rtprimary-world` (TASK191 slice 3) |
| `rtprimary-models-temporal` | `rtprimary-weapon` with `r_rt_temporal 0.95`: the traced models and the view weapon accumulated over the frames with the world's light, each model pixel's traced light blended with its history where the G-buffer's motion vector says it was (the weapon's by its own projection), under a key that keeps model and world history apart, then put through the stock model colour, so the glow pulse and the minlight floor are each frame's; the model pixels are not filtered; recorded with `PINS_SEED`; a pin as `rtprimary-world` (TASK191 slice 4) |
| `rtprimary-weapon-gunshadow` | `rtprimary-weapon` with `r_rt_gunshadow 1`: the view weapon is still left out of the ray-traced scene while the models are traced, so it casts no shadow and its own rays never meet it; its frames equal `rtprimary-weapon`'s byte for byte; recorded with `PINS_SEED` (TASK191 slice 3) |
| `hdr` | `world` with `r_hdr 1`: the Metal renderer's float16 frame, read back as its SDR fallback (clamped to white, in 8 bits); its own reference, not compared with `world` (TASK196) |
| `hdr-metalfx2` | `hdr` with `r_metalfx 2` at `r_metalfx_scale 0.5`: the Metal renderer's float16 view upscaled by `MTLFXTemporalScaler`, before the tone map; its own reference, not compared with `hdr` or `world-metalfx2` (TASK196, HD4) |
| `rt-sun-hdr` | `rt-sun` with `r_hdr 1` and `r_rt_sunscale 2`: the Metal renderer's ray-traced sun over a 16-bit floating-point light, whose sum with the lightmap passes 1; read back as `hdr` is; its own reference, not compared with `rt-sun` or `hdr`; not recorded yet (TASK196, HD6) |
| `rtprimary-hdr` | `rtprimary-world` with `r_hdr 1`: the Ray traced presentation's light in 16-bit floating point, kept where it passes 1; read back as `hdr` is; its own reference, not compared with `rtprimary-world` or `hdr`; a pin as `rtprimary-world`; not recorded yet (TASK196, HD6) |
| `rt-all-metalfx2` | `dlights` with every ray-traced effect of the Metal renderer on (`r_rt_shadows`, `r_rt_ao`, `r_rt_sun`, `r_rt_water`, at their `rt-*` values, `r_rt_temporal 0`, explicit so a later default cannot move this pin; the `rt-*` pins rely on the default of 0) and `r_metalfx 2` at the default `r_metalfx_scale 0`: the effects traced at the scaler's internal size and upscaled by `MTLFXTemporalScaler`; at the harness's 480 lines the default scale is the view's own size; recorded with `PINS_SEED` like `dlights`; `demo1.dm2` shows no warped water, so `r_rt_water` is exercised by recording it a second time on `skywater`'s camera path (`PINS_DEMO=water.dm2`), as `rt-water` (TASK109) |
| `rt-all-e` | `rt-all-metalfx2` in configuration E: no scaler (`r_metalfx 0`) and every effect scale of the Metal renderer at 1/2 (`r_rt_shadows_scale`, `r_rt_sun_scale`, `r_rt_water_scale`, `r_rt_ao_scale`), each effect traced at a quarter of the pixels and upsampled to every drawn pixel; recorded with `PINS_SEED`, and a second time on `skywater`'s camera path (`PINS_DEMO=water.dm2`) (TASK126) |
| `rt-all-h` | `rt-all-metalfx2` in configuration H: `r_metalfx 2` at `r_metalfx_scale 0.5` and every effect scale at 1/2 of that internal size, each effect tracing a sixteenth of the view's pixels before `MTLFXTemporalScaler` upscales the frame; recorded as `rt-all-e` (TASK126) |
| `iq-ref` | the image-quality program's converged reference: every effect of `ref_metal` on at the output (`r_metalfx 0`, every effect scale at 1) with the player's scene (view weapon, entities, particles, dynamic lights), `r_metalfx_scale 1` (native), the 2D layer set apart (`r_hudscale 0`, `scr_centertime 0`, `con_notifytime -1`), and `r_rt_temporal_reference 1`: RT7's history a plain running mean and no denoiser; recorded by `scripts/iqdrive.sh` with `PINS_SEED` (TASK110 slice 3b) |
| `iq-a` | option A of the image-quality program on `iq-ref`'s scene: `r_metalfx 2`, `r_metalfx_scale 0`, every effect scale at 1, `r_rt_temporal 0.9`; recorded by `scripts/iqdrive.sh` with `PINS_SEED` (TASK110 slice 3b) |
| `iq-a-half` | `iq-a` at the other scale, `r_metalfx_scale 0.5`: H's internal size, so it and `iq-h` differ only in the effect scales (TASK110 slice 3b) |
| `iq-e` | option E on `iq-ref`'s scene: `r_metalfx 0` at `r_metalfx_scale 1` (no scaler), every effect scale at 1/2 (TASK110 slice 3b) |
| `iq-h` | the hybrid H on `iq-ref`'s scene: `r_metalfx 2` at `r_metalfx_scale 0.5` and every effect scale at 1/2 (TASK110 slice 3b) |
| `iq-b` | option B on `iq-ref`'s scene: `r_metalfx 3`, the denoised scaler, at `r_metalfx_scale 0`, every effect scale at 1; recorded only where `r_metalfx_modes` holds 8; what ran is read from the `metal_stats` line (TASK110 slice 3b) |
| `iq-mask-mat` | the material mask of `iq-ref`'s scene: `r_rt_gbuffer_show 3` at the output size (`r_metalfx 0`, `r_metalfx_scale 1`, `r_rt_gbuffer_scale 1`, `r_hdr 0`), every effect off (TASK110 slice 3b) |
| `iq-mask-region` | the region mask of `iq-ref`'s scene: `r_rt_gbuffer_show 7`, as `iq-mask-mat` (TASK110 slice 3b) |
| `iq-mask-depth` | the linear depth view of `iq-ref`'s scene: `r_rt_gbuffer_show 8`, as `iq-mask-mat` (TASK110 slice 3b) |
| `rtprimary-metalfx2` | `rtprimary-world` with `r_metalfx 2` at the default `r_metalfx_scale 0`: the Ray traced presentation traced at the scaler's internal size and upscaled by `MTLFXTemporalScaler`; a pin as `rtprimary-world` (TASK109) |
| `rtprimary-overlayfx` | `rtprimary-world` at `r_metalfx_scale 0.5` with `r_metalfx 0`: the Ray traced presentation's own scaler, the overlay reading `r_metalfx` as 2, traced at half the view's size and upscaled by `MTLFXTemporalScaler`; a pin as `rtprimary-world` (TASK190) |
| `models` | the world plus entities: models, sprites, beams, the view weapon |
| `models-md5` | `models` with `r_md5 1`: the Metal renderer draws each alias model whose re-release MD5 files `import_md5` copied into the write directory from those files (the others from their MD2, one console line per model); without the files it draws `models`' frames, its log lacks the line `drawn from its MD5` the scenario names and `record` fails (*The log line* below); recorded with `PINS_SEED` (TASK270) |
| `rtprimary-models-md5` | `rtprimary-models` with `r_md5 1`: the models the Ray traced presentation lights are drawn, lit and shadowed from their MD5, the shape the ray-traced scene holds for them (TASK270 slice 2); without the files it draws `rtprimary-models`' frames and `record` fails, as for `models-md5`; recorded with `PINS_SEED` |
| `rt-shadows-md5` | `rt-shadows-entities` with `r_md5 1`: the Metal renderer's shadows from dynamic lights cast by the MD5's shape (TASK270 slice 2); without the files it draws `rt-shadows-entities`' frames and `record` fails, as for `models-md5`; recorded with `PINS_SEED` |
| `monster-md5` | one monster drawn from its MD5 (`r_md5 1`): an infantry in its stand before a camera that does not move, no view weapon; needs `PINS_DEMO=monster.dm2` from `make-demo monster`; recorded with `PINS_SEED`; its log must hold the infantry's line `drawn from its MD5` (FIX357) |
| `item-md5` | one item drawn from its MD5 (`r_md5 1`): a jacket armor turning on the floor, the camera as in `monster-md5`; needs `PINS_DEMO=item.dm2` from `make-demo item`; recorded with `PINS_SEED`; its log must hold the armor's line `drawn from its MD5` (FIX357) |
| `weapon-md5` | one view weapon drawn from its MD5 (`r_md5 1`): the blaster in its idle while the player turns in place; needs `PINS_DEMO=lowsky.dm2` from `make-demo lowsky`; recorded with `PINS_SEED`; its log must hold the blaster's line `drawn from its MD5` (FIX357) |
| `particles` | everything, including particles, dynamic lights and the screen blend |
| `hud2d` | 2D only: status bar, crosshair, console text; no screen blend is drawn there (`gl_polyblend 0`) |
| `skywater` | world surfaces and sky, with the sky and water-warp settings fixed |
| `cinematic` | a cinematic stretched over the screen; `record` needs `PINS_DEMO` naming a `.cin`, and refuses a `.cin` for any other scenario |

`models` and `particles` are not identical from run to run, because
explosions and particles draw on random numbers; their files say so in a
`// nondeterministic:` line, with the thresholds they were measured at.
Recorded with `PINS_SEED` set they are identical from run to run (see
*Determinism* below), and compare at `--threshold 0 --bad-threshold 0`.
`dlights` is not identical from run to run either unless seeded: the
muzzle-flash and explosion lights take their radii from the same random
numbers, and two unseeded records differ by more than a missing
lightstyle update changes a frame, so no unseeded threshold can judge
it. It is recorded with `PINS_SEED`, the same seed for the reference and
the candidate, the reference named with `--ref-id`, and judged only
seeded; its file gives the values it is judged at and, for information,
the unseeded run-to-run values, at which no record is judged. Record it
also with `PINS_DEMO=demo2.dm2 PINS_EVERY=7`, whose frames show animated
lightstyles. `particles` is judged the same way, seeded only, at
`--threshold 0.005 --bad-threshold 0.001`: at its unseeded run-to-run
values (`--threshold 0.02 --bad-threshold 0.25`, kept in its file as
data) a build that draws no particles at all passes every frame. The others were identical from run to run, observed on one
host with an earlier renderer (`world-fullbright` with a
renderer that was removed, `gl1-metal`). `skywater` played from `water.dm2` (below) is also
marked nondeterministic: the water warp follows the client's clock, and
in a timedemo that clock follows the host whenever a frame takes longer
than 100 ms, so a record made while the host stalls differs a little on
frames that show the water surface.

With the stock demos `skywater` shows the sky but no water surface. The
water-warp settings act on the full-view warp while the camera is under
water, not on a water surface seen from above, so pinning water needs a
demo whose camera passes water. `make-demo water` (see *Making a demo*)
makes one; record `skywater` from it with `PINS_DEMO=water.dm2`.

For `cinematic`, set `PINS_DEMO` to a cinematic, for example
`PINS_DEMO=idlog.cin`. A cinematic changes its picture 14 times a
second, whatever the frame rate, so while one plays every Nth cinematic
frame is captured instead of every Nth rendered frame;
`PINS_EVERY=7` gives two frames per second of the cinematic.

## Recording

```sh
scripts/pins.sh record <renderer> <scenario> [--run N] [--replace]
```

`record` starts the engine with the scenario's settings, the renderer
(`metal`, or a library of your own), a fixed window size and sound off, plays
`PINS_DEMO` and quits by itself when it ends. The frames land in
`<store>/<scenario>/<renderer>/<id>/`, where `<id>` names the engine
commit and a hash of the scenario and the `PINS_*` settings. With
`--run N` (2 or more) the record is kept next to the first one instead
of replacing it. A complete record is never overwritten unless
`--replace` is given. A record that did not finish (a crash, a timeout,
a demo or cinematic that could not be opened, frames from another
renderer than the one asked for) is marked incomplete and `record`
exits non-zero.

Every `record` also writes `trace.q2r` beside the frames, a trace of
the drawing calls the engine made into the renderer (about 4.4 MB for the
default demo); it holds data derived from the game data, stays in the
store and is never committed or uploaded. `PINS_TRACE=0` records none.

The engine can replay such a trace into a renderer without running the
game: `pins_replay <trace.q2r>` with `pins_dir` (and no `pins_record`)
feeds the recorded calls to the renderer named by `vid_renderer` at the
recorded size, writes a frame wherever the live run captured one, with
the same names, and quits after the last frame. No server, demo, sound
or input runs, so the game module may be absent. A replay is a pin run
even without `pins_capture`: no configuration file is read or written,
and an error stops the engine. The replay first restores the renderer
cvars the live run had (`r_*`, `gl_*`, `gl1_*`, `gl3_colorlight`,
`vid_*`, from the trace), so it needs none of the scenario's settings on
its command line; the cvars that choose the renderer, the window or the
display mode are never changed, and nothing is saved. The trace stores
only those renderer cvars, never the player's name, the server address
book or any other client or server setting. `scripts/pins.sh replay`
drives it (see *Replaying a trace* below).

### Input and the rendered-frame count

A record is made in a normal window, often on a desktop in use. Before
FIX48 a key pressed in it opened the menu, which pauses the local server
playing the demo while the client keeps rendering: the engine still
exited 0 and logged nothing unusual, and the record held other frames
(TASK83 saw 9560, 794 and 1064 rendered frames where `demo1.dm2` renders
689). Two things now keep such a record out of the store:

- **Input is ignored in a pin run.** While the command line holds a pin
  run (`pins_capture` or `pins_replay`, the latch of *The pin arguments*,
  never a cvar), no key, mouse button, wheel step, gamepad button or
  typed character reaches the console, the menu or a key binding, so
  `Esc`, the console key and a key bound to `quit` do nothing, and the
  mouse, the sticks and the gyro do not move the view. A focus change
  does not pause the game either, and a gamepad pulled out or plugged
  in, a low gamepad battery, or on iOS a rotation does nothing: no pause,
  no message on the screen, no `vid_restart` (a message printed during a
  record is drawn into its frames). `tests/check-input-gate.sh` keeps
  these cases gated. The window's close button still quits
  the engine, so a run can be stopped. Without the pin arguments input
  reaches the game exactly as before. A replay runs no input at all.
- **The rendered-frame count is checked.** A scenario's header comment
  holds `// frames <demo> <count>`: the number of frames the engine
  renders when it plays that demo, as printed by the timedemo
  (`timedemo.txt`, the line `689 frames, ... fps`). It does not depend on
  the renderer or the scenario's other settings, so every scenario that
  plays `demo1.dm2` has `// frames demo1.dm2 689`. `record` fails, with
  one line naming both counts, when the engine printed another count, no
  count or more than one; the pin is left incomplete. A count is 1 to 9
  digits without a leading zero, as the engine prints it; any other
  number is no count. `record` writes
  `demo <PINS_DEMO>` into `settings.txt`, and `replay` checks the record
  it replays the same way before it starts an engine. A demo without a
  `// frames` line (a demo made with `make-demo`, whose count changes
  each time it is made), and the cinematic, which prints
  no count, are not checked: `record` says so in one line on stderr and
  records. A record made before FIX48 has no `demo` line and is replayed
  unchecked, with one line on stderr that gives the record's own count.
  The `frames-check` line of `replay.txt` says which it was: `frames-check
  demo1.dm2 against world.cfg (689)` when the count was checked, or
  `frames-check unchecked: ...` with the reason. A frames line is
  written in lower case, in the header comment; one in another case
  (`// Frames`, `DEMO1.dm2`) or below the first line that is not a
  comment is refused before an engine runs, never skipped.

A new scenario gets its count from the scenario it is derived from: all
of them play the same demo, so it copies the `// frames demo1.dm2 689`
line. A new demo gets its line from a clean record of it: record any
scenario with it, read the count from `timedemo.txt` in the pin, and add
`// frames <demo> <count>` to each scenario that plays it.

### The log line

Some scenarios show something only when the engine took a path that it may
leave without an error. With `r_md5 1` a model whose MD5 files are not there
is drawn from its MD2, and a record of `models-md5` without the files held
`models`' frames and passed (FIX357). Such a scenario names a text the run
must log, in its header comment:

```
// log-line r_md5: models/monsters/soldier/tris.md2: drawn from its MD5
```

- `record` fails when no line of the engine's log holds that text, with one
  line that names the text and the scenario, and leaves the pin incomplete.
  `replay` fails the same way on the replayed run's log. `compare` reads the
  log beside the reference's frames and then the one beside the candidate's,
  and refuses the pair when either lacks it.
- A host without the imported files
  cannot record a scenario that names one: the failure says which line is missing. Each
  `record` is a command of its own, so the other scenarios of a round are not
  affected. To run these, import the files first (`import_md5`,
  `doc/040_cvarlist.md`, `r_md5`).
- The text is matched as it stands, anywhere in a line, case included. It is
  printable ASCII, one space after `log-line`. A file holds at most one such line, in
  lower case and in the header; a second one, one in another case, an empty
  one or one below the first line that is not a comment is refused before an
  engine runs.
- The text belongs to what the demo loads. The soldier's model is loaded by
  `demo1.dm2` and `demo2.dm2` alike; a demo on a level without one cannot
  record these three.
- The text is a line of the code that drew, printed at the first frame it
  draws (FIX362). A line of a loader, or of the rule that chose a path, also
  stands when the fallback drew, and the fallback draws the same picture or one
  close to it. `feature_lines` in `scripts/pins.sh` lists the cvars this holds
  for, with the line each wants, and the selftest refuses a scenario that sets
  one and names no such line. The value is read as the engine reads it, so
  `2`, `1.0` and `01` are no way around, and `0` is free:

  | Scenario sets | Line | Printed by |
  |---|---|---|
  | `r_md5`, not 0 | `r_md5: <model>: drawn from its MD5` | the raster, after the model's first draw from its MD5 |
  | `r_rt_stage`, 1 or more | `ref_metal: rt <effect>: render stage (r_rt_stage 1): the queries in ...`, of an effect the scenario turns on | the effect, once the view is resolved and its render-stage pass was encoded |
  | `r_presentation 2`, `r_retro_filter 0` | `ref_metal: retro: drawn in one pass, ...` | the Retro pass, after its first draw |
  | `r_presentation 2`, `r_retro_filter` not 0 | `ref_metal: retro: drawn in two passes, ...` | the same |

- A file holds one line, so a scenario with several effects on the render stage
  names one of them, and the others are not checked.
- It says that the path drew once, not that it drew every frame. For the MD5s,
  `metal_stats 1` prints the frames skinned and reused, the ray-traced scene's
  entities from an MD5, and the entities drawn from their MD2 for want of room
  (`doc/040_cvarlist.md`). It has no count of the raster's MD5 draws.
- A pin recorded before a scenario's line changed has a log without the new
  text, and `compare` refuses it: record the reference again.

### What the log says was not drawn

The Metal renderer says so when something a scenario asked for is not drawn, or is
drawn another way: a MetalFX scaler that could not be made ("the view is
stretched"), a device without ray tracing, an effect whose pipelines are missing.
Such a run is refused by `record`, `replay` and `compare` (both sides), whatever line the scenario
names and whether it names one (FIX365):

```
pins: the engine logged 'the view is stretched' (r_metalfx r_metalfx_scale): something world-metalfx2.cfg asks for was not drawn, or was drawn another way; ...
```

- `fallback_lines` in `scripts/pins.sh` is the table: the cvars, and a text as it
  stands in the renderer's source. `docs/runbook/FIX365.md` lists lines that look
  like one and that a run may hold, and why. A card that adds such a line adds its
  row, and to `fallback_said` one logged line and how often the source prints the
  text, which the selftest wants for each row.
- A scenario that is for a fallback names the whole line of it (`// log-line`):
  that line is then wanted, and any other text of the table still refuses the run.
  `world-metalfx3` and `world-metalfx-interp` do.
- A cvar that a scenario sets and the renderer's source names is in `fallback_lines`, in
  `feature_lines`, or in `no_fallback` with the reason why it needs no line. The
  selftest reads the cvars from the scenarios and refuses one that is in none.
- A pin without its `engine.log` is refused: what it drew is not known.
- The rule sees what the renderer says. A path that falls back and logs nothing is
  not seen, nor is an effect that had nothing to draw on that map.
- The log also holds what the level and the server print. A text printed there can
  refuse a good run. It cannot hide a line of the renderer, but it can stand in for
  a `log-line`: record with demos you know.

### Determinism

`record` starts the engine with `+set con_notifytime -1`, so no console
notify line is drawn over a frame whatever the engine prints while the
demo plays (FIX157; a line printed to the console is drawn for
`con_notifytime` seconds of wall time, so a pin's frames would depend on
the clock). The setting is not archived and a pin run writes no
`config.cfg`, so it never reaches a player's configuration. After each
record that writes a trace (not `PINS_TRACE=0`, which has no trace to read, so
no text check), the trace is read to its end (`tests/refrecord/charscan.c`);
a trace that cannot be read, or a scanner that cannot be built, makes the
record incomplete, never a pass. A frame the run
captured that holds a character draw must be listed in
`scripts/pins/text/<demo>-every<PINS_EVERY>.txt`, as `pin <capture
number> <characters>`, the text the demo itself draws; no such file
declares none. Any other text makes the record incomplete and writes the
difference to `text.txt` beside the frames. `pins.sh check-text <trace>
[demo [every]]` runs the same check over one trace.

A renderer replaying its own trace draws exactly the frames it drew
live: everything it is handed is in the trace, `refdef_t.time` included
(bit-exact, `tests/check-refrecord.sh`), and the renderer cvars are
restored from it. The renderer draws no random numbers
itself; the randomness of explosions and particles is the client's,
and the trace records its result. So the replay is identical to the
live run with or without `PINS_SEED`; `PINS_SEED` makes two live runs
identical too.

One caveat: a latched renderer cvar (in this tree only `r_farsee`) is
neither stored in the trace nor restored, so a replay uses the value of
the replaying process. Record and replay with the same `r_farsee`.

The names `gl1`, `gl1-metal` and `soft` in the measurements of this page
are of renderers that were removed (TASK382,
[record 0020](../docs/decisions/0020-metal-only.md)); the last commit that
builds them has the tag `last-four-renderers`.

Measured (TASK45) on Apple silicon, load average 1.8 to 6.0 while the
runs went, 640x480, every 30th frame of `demo1.dm2` (23 frames;
`cinematic` 3 frames of `idlog.cin`), `framediff` with both thresholds
0. Each live record was replayed twice with no scenario setting on the
replay's command line:

| Comparison | `soft` | `gl1-metal` |
|---|---|---|
| live against replay, `world` `models` `particles` `hud2d` `skywater` `cinematic` | 0.000000 on every frame, every scenario, both replays | 0.000000 on every frame, every scenario, both replays |
| live against replay, `particles` and `models` with `PINS_SEED=1`, 3 records each (gl1-metal: `particles`, 2 records) | 0.000000 on every frame | 0.000000 on every frame |
| live against live, `particles`, no seed | 16 of 23 frames differ, worst score 0.011087, bad fraction 0.110687 | not measured |
| live against live, `models`, no seed | 1 of 23 frames differs, worst score 0.000114 | not measured |
| live against live, `particles` and `models`, `PINS_SEED=1`, every pair of 3 records (soft) or 2 (gl1-metal, `particles`) | 0.000000 on every frame | 0.000000 on every frame |
| live against live, `particles`, `PINS_SEED=1` against `PINS_SEED=2` | 16 of 23 frames differ, worst score 0.010905 | not measured |

Replaying the `hud2d` trace with the cvar restore switched off (a
measurement build only) differed on all 23 frames (worst score
0.126499): the replay drew the world `hud2d` switches off. Plain `gl1`
(`GL_RENDERER` Apple Software Renderer) was measured in the TASK45
review on the same host: `world`, `hud2d`, and `particles` with
`PINS_SEED=1`, each recorded and replayed, 23 of 23 frames identical
each. An earlier run
in which `gl1` could not start was an environment
condition of that host at the time, not a property of the engine.
A live record taken while the host stalls for more than 100 ms a frame
could differ from another live record (see `skywater` above) before
FIX102, which keeps such a stall out of a pin record's clock (below,
except for the frames with no new server frame, which it leaves);
its replay matches it all the same.

A temporal MetalFX scaler (`r_metalfx 2`) makes that caveat reach every
frame. Measured (FIX96) on `ref_metal`, `water.dm2`, `PINS_EVERY=30`, at
5120x2880 (`PINS_HIDPI=1` at 2560x1440): `refdef_t.time` differs by 1 to
5 ms between two live records on the frames after a capture, and
rounding it to 0.1 s in a scratch build makes every record repeat. That
this is the capture's stall pushing the next frame past 100 ms, after
which the timedemo clock follows the host, is read from the capture
cadence and from the records at smaller sizes repeating; it is not
measured (the stall was not timed). Also unexplained: in some runs the
frames two before a capture differ too. The frame after a capture is not
itself captured, so without the scaler, or with the spatial one, the
records repeat; the temporal scaler's history carries it into every
later frame. Five records a case for the four 5K cases (`r_rt_water_hits`
1 and 0 with `r_metalfx 2`, 1 with `r_metalfx` 0 and 1), three for the
others. With `r_metalfx 2`, `compare` of records 2 to 5 against record 1
differs on 4 of 5 frames (up to 3.9 % of the pixels and 11 levels; worst
score 4.6e-05, bad fraction 0), at `r_rt_water_hits` 0 and 1, with
`r_rt_water 0`, and in `world-metalfx2`. At 1920x1080 and 640x480 the
records of the hits-0 case repeat (hits 1 at those sizes is covered by
TASK162's comparisons).

FIX102 measured the stall (the frame after a 5K capture takes 67 to
103 ms, the first capture 170 to 221 ms; at 1920x1080 the frames after
the first capture take under 40 ms, the first capture itself 83.5 to
89 ms) and
keeps it out of the clock: in a pin record's timedemo the client clock's
step is cut below a server frame (`CL_ClockStep`), so every frame that
plays a demo frame gets its time from the demo alone. With it, five 5K
records with `r_metalfx 2` repeat byte for byte at `r_rt_water_hits` 1
and 0, and are compared byte for byte like any other record. Only the
frames before the first capture and after the demo's end, which bring no
new server frame, still follow the host; a scenario that captures the
last frame (`PINS_EVERY=1`) can still differ there. Records made before
FIX102 at 5K with a temporal scaler spread up to a worst score of
4.6e-05 with bad fraction 0 live against live.

A seeded record (`PINS_SEED`, the engine's `pins_seed`) is for making
pins, not for hosting a server: a listen server started in that process
draws its spawn count from the fixed stream. `pins_record` without
`pins_capture` is not a pin run, so it reads the user's `config.cfg` and
`autoexec.cfg` like a normal game.

A trace is a local development artifact: your own engine records it,
you name it on the command line, and like the rest of the store it is
derived from the game data and never leaves your machine. Replaying a
trace obtained from someone else is not supported. The checks the
replay makes on every call are defence in depth, not a sandbox; the
renderer's own missing bounds checks are tracked on FIX40 (issue #185).

### The native Metal renderer

`ref_metal` is a renderer module of its own that draws with Metal
directly (design: `docs/plans/ref-metal-native.md`). It is built on
macOS, by `make` or alone, and needs Apple's Metal compiler, a separate
Xcode component (`xcodebuild -downloadComponent MetalToolchain`; with
`METAL_SHADERS=no` it is built without its shaders and does not start):

```sh
make client game ref_metal
scripts/pins.sh record metal hud2d
```

The engine loads it as `vid_renderer metal` and the pin harness records
it as `metal`. It is judged against a record of its
own from before the change, with `MTL_DEBUG_LAYER=1` (Metal's validation layer) at
`--threshold 0.005 --bad-threshold 0.001`; `models` unseeded and
`skywater` from `water.dm2` at the values in their files, `dlights` and
`particles` seeded only. The values and the last sweep of every scenario
are in `docs/plans/ref-metal-native.md` (section 11) and
the card files in `docs/runbook/`, listed in `docs/plans/metal-port-harness.md`. At start it prints the Metal device,
the Apple GPU families it supports and whether it supports ray tracing,
then the ray-tracing path it takes (`ref_metal: ray tracing: ...`, TASK60).
On a GPU without ray tracing, such as the build VM, the effect cvars the
`rt-*` scenarios set (`r_rt_ao`, `r_rt_shadows`, `r_rt_water`) read 0 with
a line each, so each `rt-*` scenario draws the frames of the same scenario
with its effects off, byte for byte on the VM
([`docs/runbook/TASK60.md`](../docs/runbook/TASK60.md)); its pin there
says nothing about the effect. It refuses a device older than the apple5 family. At each shutdown it
prints its Metal objects created and destroyed, by kind, which must read
`0 live objects`. Its frames have the size the mode asks for, also in fullscreen when the window has another size.

### Recording references

A reference is a `metal` record of each scenario, made once per engine
commit, before the change that is judged:

```sh
for s in world hud2d models particles; do scripts/pins.sh record metal $s; done
PINS_DEMO=water.dm2 scripts/pins.sh record metal skywater   # after make-demo water
PINS_DEMO=idlog.cin PINS_EVERY=7 scripts/pins.sh record metal cinematic
```

To know how much two records differ by themselves, record a scenario
a few times (`--run 2`, `--run 3`) and compare them with each other as
shown under *Comparing*. A renderer library of your own does not draw the picture of Metal
(colours, filtering, lighting), so a candidate is
judged against a record of its own renderer.

## Comparing

```sh
scripts/pins.sh compare <renderer> <scenario> [--ref <renderer>] [--ref-id <dir>] [--run N | --cand-id <dir>] [--threshold T] [--bad-threshold B]
```

The candidate is the record of this build and these `PINS_*` settings
(run N with `--run`). The reference is the directory `--ref-id` names,
or else the most recently modified complete record of the `--ref`
renderer (default `metal`) other than the candidate. `compare` prints one line per frame with its mean difference,
the fraction of pixels that differ by more than 8/255, and `ok` or
`OVER`, then a summary with both thresholds (defaults 0.02 and 0.005),
and exits non-zero when any frame is over, missing, or the frame counts
differ.

When a scenario has been recorded with more than one `PINS_DEMO` or
`PINS_EVERY`, name the reference with `--ref-id`: the most recent record
may have been made with other settings and then holds other frames.

To check that a renderer draws the same thing twice:

```sh
scripts/pins.sh record metal world
scripts/pins.sh record metal world --run 2
scripts/pins.sh compare metal world --run 2 --ref metal
```

`compare` prints `ref-kind=` and `candidate-kind=` after the two paths:
`replay` for a pin `replay` wrote, `live` for a record. A replay is the
reference only when `--ref-id` names it; without it `compare` takes the
newest live record.

### Comparing with a stored set

```sh
scripts/pins.sh references <set> [--ref <renderer>] [--scenario <s>] [--record]
```

`references` compares `metal` with frames that were recorded before a
renderer left the tree. A set is a directory of files alone; no
renderer it names has to exist. It holds the frames as
`<scenario>/<renderer>/<dir>/`, `SHA256SUMS` with the checksum of every
file, `demos/` with the demos that `make-demo` made for it, and
`sets.txt` with one line for each recording:

```
<scenario> <renderer> <dir> <demo> <every> <width>x<height> <seed or -> <frames> <score> <bad>
```

For each line (`--ref` and `--scenario` choose some) the command checks
the checksums, takes this checkout's `metal` record for the line's
settings from `PINS_STORE`, prints the difference of every frame as
`compare` does, and holds it to the line's last two numbers, `--threshold`
and `--bad-threshold`. `--record` first makes the `metal` records that
are not in `PINS_STORE` yet. The last lines sum up each recording with
its worst score, its worst share of differing pixels and its worst frame.
The exit status is not 0 when a frame is over its limit, a record is
missing, or a stored file is damaged, missing or not listed, or was not
verified: a line of `SHA256SUMS` that cannot be read or a checksum tool that
does not run is no proof.

Copy the set's `demos/*.dm2` to `baseq2/demos/` beside the binary first;
the command says so when one is missing there or is another demo. The
frames show the game: a set stays outside every repository that others
can read.

## Footprint of an effect

```sh
scripts/pins.sh footprint <scenario> --off <dir|id> --on <dir|id> [--renderer r] [--mask-dir d] [--delta n] [--band 'metric lo..hi']... [--out dir]
scripts/pins.sh where <scenario> --off <dir|id> --on <dir|id> --out <dir> [--renderer r] [--mask-dir d] [--top N] [--delta n]
scripts/pins.sh check-content
```

`footprint` measures what an effect changes. `--off` and `--on` are two
records of one scenario, the effect off and on (a directory path, or an id under
`<store>/<scenario>/<renderer>/`, `--renderer` default `metal`); their frames
are matched by name. For each frame it prints the share of pixels whose change
(the mean over the three channels of on minus off) is more than `--delta` levels
(default 8): `changed`, split into `darker` and `brighter`, then `max`, the
largest change in levels, `chmax`, the largest change of any one channel (`max`
and `mean` average the three, so a shift of colour alone shows only there), and
`mean`, the mean change in levels over all counted pixels. `--mask-dir` counts only the pixels the same-named frame there marks (any
channel above 0). A summary follows, and `--out` also writes it to
`footprint-<scenario>.txt`. The per-frame numbers come from
`framediff --footprint` (`scripts/pins/framediff.c`, whose header documents its
options), which does not change what a plain `framediff A B` prints.

A band bounds a metric: `changed`, `darker` and `brighter` as shares from 0
to 1, `max` and `mean` in levels. A scenario declares its band in its cfg
header, `// footprint darker 0..0.05` (inclusive, any number of lines), and
`--band 'darker 0..0.05'` replaces it for one run. The scenario has to exist (a
misspelled name is refused, not read as one without a band), and a cfg line that
looks like a band and does not parse is an error; bands are read from the
leading comment block only. The command names every frame outside the band and
exits non-zero; a frame missing from the on record, one only it has, an off
record with no frames and a frame of no pixels also fail, and the summary never
says otherwise. With no band it reports and, those apart, never fails.
How to set one: `scripts/pins/scenarios/README.md`, "Footprint band".

`where` writes, for the `--top` frames (default 8) that changed most, a
highlight, `<frame>-highlight.tga` (the off frame in grey, darker pixels red,
brighter pixels green, the more saturated the larger the change: 32 levels is
full colour), and a zoom, `<frame>-zoom.tga` (the 160x120 window, a quarter of
a 640x480 frame each way, with the most change, the off frame on the left and
the on frame on the right, each 3 times larger). The images are TGA, which
Preview opens. `--out` must lie outside this repository and any git work tree:
frames are game data and never enter the repository. Neither command writes
through a symbolic link: an existing link, or anything but a regular file, at the
table or an image refuses the run before the first file is written, and
`framediff` refuses it too. The pin store is checked as for `compare`, so
`framediff` is never compiled into a store inside a repository, and an id is a
directory name that does not start with `.`.

`check-content` (the selftest case `content_tags` runs it, so the gate does)
checks the "Content" table of `scripts/pins/scenarios/README.md`: every scenario
has a row, its tags follow the cvars it sets, and a scenario that sets
`cl_entities 0` names a companion that sets it to 1. When that scenario declares
a footprint band, the companion declares the same band and sets every other cvar
of the scenario to the same value, except the content cvars (`cl_entities`,
`cl_particles`, `cl_lights`, `cl_gun`, `cl_blend`, `gl_polyblend`) and the demo
and frame settings (`timedemo`, `scr_conspeed`, `cl_showfps`, `viewsize`,
`crosshair`); without a band the companion is nominal. The README says why.

## Replaying a trace

```sh
scripts/pins.sh replay <renderer> <scenario> [--trace-of <renderer>] [--ref-id <dir>] [--run N] [--replace]
```

`replay` feeds the trace of a complete record to `<renderer>` (the
engine's `pins_replay`): the frames come from the recorded drawing
calls, with no demo, no server and no game module. The record is the
one of the `--trace-of` renderer (default: `<renderer>` itself) that
`--ref-id` names, or else its most recently modified complete record
holding a `trace.q2r`. Before the engine starts, `replay` refuses:

* a record that is not complete, or that is itself a replay;
* a trace that is not a regular file inside the store by its physical
  path (a symbolic link anywhere on the way is refused), or whose path,
  or the frame paths the replay would write, do not fit the engine's
  smallest path buffer (255 bytes);
* a trace whose header is not finished (the engine died while
  recording), is marked cut short by a recorder limit, is of another
  format version or renderer API than this tree, holds no frame, or was
  recorded at another size or capture cadence than `PINS_WIDTH` x
  `PINS_HEIGHT` and `PINS_EVERY`.

Only numbers are read from the header; nothing from a trace or a
manifest is run. `PINS_SEED`, `PINS_TIMEOUT`, `PINS_BIN` and
`PINS_BASEDIR` mean what they mean for `record`. The frames land in
`<store>/<scenario>/<renderer>/<engine>-replay-<trace-of>-<record>/`
(with `-s<seed>` when `PINS_SEED` is set and `-r<N>` for `--run N`,
so replays with two seeds are two pins and `--replace` of one never
overwrites the other), beside the renderer's records but never under a
record's name. `replay.txt` there, the replay manifest, is
written before the engine starts: the trace it replayed, its size and
checksum, the seed, and `game-module absent` or `present`, whether a
game module lay where the engine would look for one (beside the binary
or in `PINS_BASEDIR`, under `baseq2/`). The replay is complete on the
same terms as a record, and only when it wrote as many frames as the
record holds; otherwise it is left with `incomplete` and the reason.
A complete replay is replaced only with `--replace`, and a directory
without `replay.txt` (a regular file, not a link) never. `list` shows,
per scenario and renderer, how many complete records hold a trace and
how many replays there are.

One trace, recorded and replayed:

```sh
scripts/pins.sh record metal world
scripts/pins.sh replay metal world --trace-of metal
scripts/pins.sh compare metal world --cand-id <the id replay printed> --ref metal
```

Measured (TASK46) on Apple silicon, load average 8.1 to 13.0 while the
runs went, 640x480, every 30th frame of `demo1.dm2`, `world`, both
thresholds 0. One live record each of `soft` and `gl1-metal`; each
replay was run three times, with an engine binary copied into a
directory without a game module (`PINS_BIN`), `PINS_BASEDIR` holding
none for macOS either; every replay manifest says `game-module absent`.
The same binary refuses a live record (`failed to load game DLL`), so
the game module was needed by the record and not by the replay.
With a default build the binary is `release/quake2` beside
`release/baseq2/game.dylib`, so the manifest says `game-module present`
although the replay does not load it; the copied binary above is how
the absent case was shown. The cross-renderer rows are two renderers on
one host replaying each other's trace, not a trace carried from another
machine. Plain `gl1` and the native `ref_metal` were not measured in
these runs (plain `gl1` replaying its own trace is under *Determinism*
above).

| Replay | Against | Result, each of 3 runs |
|---|---|---|
| `soft` from its own trace | live `soft` | 23 frames, 0 differ, worst 0 |
| `gl1-metal` from its own trace | live `gl1-metal` | 23 frames, 0 differ, worst 0 |
| `soft` from the `gl1-metal` trace | live `soft` | 23 frames, 0 differ, worst 0 |
| `gl1-metal` from the `soft` trace | live `gl1-metal` | 23 frames, 0 differ, worst 0 |
| `soft` from the `gl1-metal` trace | live `gl1-metal` | 23 of 23 frames differ, worst score 0.077802, worst bad fraction 0.922135 (the same in all 3) |

The client hands the renderer the same calls whichever renderer is
loaded, so a replay from another renderer's trace draws what that
renderer drew live; the two traces differ in size (4,382,172 and
4,383,028 bytes) by their renderer cvar snapshot. The last row is the
difference between the two rasterizers themselves, not a replay error.
A replay took 1.28 to 1.34 s on `gl1-metal` and 2.31 to 2.34 s on
`soft` (6 runs each).

## Making a demo

```sh
scripts/pins.sh make-demo <name> [--replace]
```

`make-demo` plays the console script `scripts/pins/demos/<name>.cfg` in
a local single-player game, with no network game joined and no frames
captured, and leaves the demo it records as `demos/<name>.dm2` in the
engine's portable write directory, `baseq2/` beside the binary
(`release/baseq2/` for this tree's build). That is where `PINS_DEMO`
finds it: record from it with `PINS_DEMO=<name>.dm2`. The demo is made
from the game data, so like the frames it is never committed; `release/`
is ignored by git. `make-demo` refuses a binary whose write directory,
or the `demos/` in it, is by its physical path inside `PINS_BASEDIR` or a
part of this repository git does not ignore, and refuses when the demo,
the script copy or the log is a symbolic link.

There are four scripts. `monster` and `item` (FIX357) spawn an infantry and a
jacket armor in front of the player at `base1`'s start and record them from
there, for `monster-md5` and `item-md5`; `lowsky` (TASK56) turns the player in
place at `fact2`'s start, for `rt-sun` and `weapon-md5`.

The first, `water`, loads `base1`, puts the camera over its
large pool and then under the surface, and records `water.dm2`. A run
took 17 to 47 seconds on a shared host (load average 6 to 232). Run it
once:

```sh
scripts/pins.sh make-demo water
PINS_DEMO=water.dm2 scripts/pins.sh record metal skywater
```

A script holds each camera place for a number of console `wait`s, and a
wait lasts at least 16 ms but longer when the host is busy, so the length
of the demo is not fixed; nothing in the engine holds a script for a
number of server frames. Each script therefore states the number of demo
messages it must give, in a `// pins: messages <low> <high>` line, and
`make-demo` fails a demo outside that range and keeps it as
`<name>.dm2.failed`. A script may also state where its camera move must
fall, in a `// pins: move <low> <high>` line: `make-demo` then reads the
demo, finds the last frame message that carries the player's origin (the
move) and fails the demo, the same way, when that is not on rendered
frames `<low>` to `<high>` (the message's index less 5; a demo of N
messages renders N-5 frames). That is a property of the demo and not of
the clock. `water` holds 220 waits before the move and 370 after, so the
move falls at 0.38 to 0.40 of the frames (measured, from 36 of 95 to
61 of 154), and states frames 33 to 57 and 96 to 147 messages. A `skywater`
capture falls on every 30th rendered frame from frame 0, so a move on those
frames lies between the second capture (frame 30) and the third (frame 60),
3 frames from each: the first 2 captures look from just above the pool's
surface and the rest (2 or 3) from under it, in a demo of 4 captures (96 to
125 messages) or of 5 (126 to 147). The count differs between demos, which
is safe because the id of a record includes the demo's checksum. At the top
of the range the move is at 142 * 0.40 = 56.8, and a demo of 148 messages
may put it on frame 57.2, so it is refused. A pace that gives a demo outside
96 to 147 messages (the range spans a factor of 1.5) still fails; make the demo again when the host is quieter, or lower
`PINS_WIDTH` and `PINS_HEIGHT`.
How it was checked is in [FIX47](../docs/runbook/FIX47.md).

A script may use only console commands that exist in this tree, must
record its own name once, must hold its message range, and must end with
`stop` and `quit`; `make-demo` checks the script before it starts the
engine. The run is bounded by `PINS_TIMEOUT`. It fails at once when the
script's map is not in the game data, and fails when the engine exits
non-zero or the demo is missing, cut short, nearly empty or outside its
range. An existing demo is replaced only with
`--replace`. Because a demo made again is not the same file, a demo
beside the binary adds its checksum to the id of every record made from
it, so records of the old and the new demo never share an id. The run
also reads and rewrites `config.cfg` in the write directory, as any
portable start without the pin arguments does.

## Timings with bench.sh

Frame rates and GPU times are not judged from pins. They are measured
with the bench harness, `scripts/bench/bench.sh` (its commands, the
host lock and the store are in
[Unit Tests, Pins And Coverage](085_unittests.md#benchmarks-and-the-host-lock),
its design in `docs/plans/bench-harness.md`), through the quake2
adapter, `scripts/bench/adapters/quake2.sh`, and the cases in
`scripts/bench/cases/`. A case exports a commit, builds it, plays a demo
with every setting fixed and reads the numbers the engine prints; a
baseline is measured once per build and reused. It needs the same game
data as a pin, and every quake2 case needs a bare-metal Mac. This page
holds the quake2 part because it shares the pins' game data, scenarios
and rules for what is never committed.

```sh
export BENCH_Q2_BASEDIR=/path/to/quake2     # holds baseq2/, as PINS_BASEDIR
scripts/bench/bench.sh case rt-ao-gpu-1920x1080
scripts/bench/bench.sh baseline put rt-ao-gpu-1920x1080 HEAD
scripts/bench/bench.sh drift rt-ao-gpu-1920x1080 HEAD
scripts/bench/bench.sh compare rt-ao-gpu-1920x1080 --before HEAD~1 --after HEAD
```

### The timing protocol

A frame rate, a frame time or a GPU time is taken "by the timing protocol"
when `scripts/bench/bench.sh` measured it, from a case, and stored or
compared it:

```sh
scripts/bench/bench.sh cases                         # every case, and what it is
scripts/bench/bench.sh baseline put <case> HEAD      # measure it and store it
scripts/bench/bench.sh baseline runs <case> HEAD     # the files of its runs
scripts/bench/bench.sh drift <case> HEAD             # one more run against it
scripts/bench/bench.sh compare <case> --before HEAD~1 --after HEAD
scripts/bench/presets.sh --take-screen HEAD          # the graphics presets
```

A job that no case fits gets a new file in `scripts/bench/cases/`, not a
script of its own. The rest of this section says what these commands do:

- **Pre-warm.** The case's own run warms the Mac up first, in the same hold
  of the lock, unless the case has `prewarm=0`.
- **Quiet.** Each counted run waits, for a bounded time, until the GPU and the
  CPU are quiet, and `baseline put` stores no set with a run that was not.
- **Screen.** A run is refused while the screen is locked, and a full-screen
  run is refused when the size drawn is smaller than the case's.
- **Game Mode.** A run of a case with `game_mode=1` is refused unless Game
  Mode was on. A full-screen case without it says why in its file, in a line
  that starts `# no game_mode=1:` (`tests/check-bench-quake2.sh` asks for it).
- **Frequencies.** Each run's file has those of the CPU clusters and the GPU,
  with the load and the thermal state before and after.

A full-screen case takes the screen, so nobody uses the Mac meanwhile. The
times that `scripts/metalfx-report.sh` and `scripts/upscale-report.sh` print
compare options within one run and are not taken by this protocol.

### Settings, cases and what a run records

| Variable | Meaning |
|---|---|
| `BENCH_Q2_BASEDIR` | the directory that holds `baseq2/`; default `PINS_BASEDIR` |
| `BENCH_Q2_BUILDS` | the build cache, one export and build per inputs id, outside any repository, owned by you and writable by no one else; default `<cache home>/<repository>-bench-builds` (below) |
| `BENCH_Q2_JOBS` | `make -j` of a build; default the number of CPUs |
| `BENCH_Q2_LOGS` | a directory, outside any repository, that keeps each run's engine log (text only); default unset |
| `BENCH_Q2_DEMOS` | a directory of demos the game data lacks (`water.dm2`): a case's `demo=` other than `demo1.dm2` to `demo3.dm2` is copied from it into `baseq2/demos/` beside the engine the run starts (`release/`, or `Quake2.app/Contents/MacOS/` for `bundle=1`) and its sha256 is a `pre.demo_sha256` line; a demo that is not there refuses the case; local files, never committed; default unset |
| `BENCH_Q2_CAPS` | a file of capability lines (`physical-gpu=yes`, `raytracing=no`, `metalfx=yes`, `metalfx-temporal=yes`, `display-hz=60`) read in place of the system probe; `physical-gpu` is still checked against `kern.hv_vmm_present`, and a `display-hz` requirement is refused with a file |

Before a measurement the adapter checks the case's settings and its
`requires`: `physical-gpu`, `raytracing`, `metalfx` and `display-hz>=N`,
read from the system by a small probe built with the host's `cc`
(`scripts/bench/adapters/quake2-caps.m`, which asks Metal and the
display what `ref_metal` asks). A case that runs the temporal scaler
(`r_metalfx 2`) needs the temporal scaler's support as well as
`metalfx`, since the engine would quietly fall back to the spatial one.
A capability the host lacks refuses the case with its reason (`bench.sh`
exits 3), so the build VM refuses every quake2 case rather than measure
something else. It also refuses a run while `MTL_DEBUG_LAYER` is set,
while the screen is locked or while another `quake2` runs, and when
`ioreg` or `pgrep` fails, so it cannot tell; it never stops a process it
did not start. Each run starts without a saved `config.cfg`, plays with
sound off, is sent TERM `seconds=` after launch (a timedemo that has not
ended by then, or that played fewer frames than the case's `frames=`, is
refused, TASK354) and must show the case's
renderer and, for a ray-traced or MetalFX case, the engine's own support
line (for a temporal case, the temporal scaler's). Its log is judged as a
pin's is: `scripts/pins.sh judge-log` refuses a run that says that an
effect or the scaler was not drawn, or was drawn another way, unless the
case names that line in `fallback=` (FIX372, `docs/runbook/FIX372.md`). A
pre-warm piece is not judged; the runs after it are.

A full-screen case that should run with Game Mode takes `fullscreen=1
bundle=1` in its settings and `macos-app` in its targets (TASK247): the
build then keeps the app as `Quake2.app` beside `release/`, and the run
starts the engine from its `Contents/MacOS/quake2` (directly, so the run
stays bounded and its log kept). After the run the adapter reads what
`gamepolicyd` logged between the launch and the exit and records
`pre.game_mode=on`, `off` or `unknown` (no status line, or no readable log).
It says the system had Game Mode on in that time, not that this process
caused it. See `docs/runbook/TASK247.md`. With `game_mode=1` beside
`bundle=1`, a run whose `pre.game_mode` is not `on` is refused (TASK354):
macOS gives Game Mode only to a game that is full screen and in front, so
the run had the whole screen at some moment, though not surely all through it.

Each run also records `pre.metallib_target`, the system version the
renderer's shader library was compiled for, read from the library beside
the engine that ran (`unknown` when it cannot be read): `14.0` for the
bundle's, the build host's version for `release/`'s. The Metal compiler
picks the shader language by it, so `bench.sh compare` prints a `note=`
line when the two sides differ in it, as for every other `pre.` line.
See `docs/runbook/FIX363.md`.

The build cache is `$XDG_CACHE_HOME/<repository>-bench-builds`, else
`~/.cache/<repository>-bench-builds`, where `<repository>` is the name
of the repository's directory (`quake2` for a clone of that name), or
`BENCH_Q2_BUILDS`. It holds one directory per inputs id (`bench.sh
inputs <commit> <case>` prints it): `tree/`, an export of the commit,
about 40 MB before the build (three quarters of it `third_party/`),
then its objects and `release/`; `exported`, the marker of a finished
export; and `build.log`. Builds run with the caller's build variables
cleared (`CC`, `CFLAGS`, `LDFLAGS`, `DEBUG`, `ASAN`, every `WITH_*` and
the rest of `Q2_BUILD_ENV` in the adapter), so an entry does not depend
on who ran it; a case's `build_flags` are part of its inputs id. Nothing
prunes it. Remove an entry, or the whole directory, with `rm -rf` while
no bench run is in progress (`bench.sh lock status`); the next run of
that inputs id exports and builds it again.

| Cases | From | Metric | Settings |
|---|---|---|---|
| `present-metal-<size>-vsync0`: 3, 640x480 and 1920x1080 windowed, 5120x2880 `vid_fullscreen 1` | FIX51, FIX107 | `presented_rate`, the frames presented a second from 1 s after the first frame; also `presented` and `no_drawable` over the run | stock settings, `demo1.dm2` at the engine's own pace, `vid_maxfps 999`, `metal_stats 1` |
| `present-metal-<size>-vsync1`: 3, the same sizes | FIX51 | `fps`, the timedemo's rendered rate, which the display paces; also `presented` and `no_drawable` over the run | stock settings, a timedemo of `demo1.dm2`, `metal_stats 1` |
| `rt-shadows-gpu-<size>[-entities]`: 4 | TASK131 | `rts_ms`, the shadow pass's GPU time, median of the frames numbered past 100 | scenario `rt-shadows` or `rt-shadows-entities`, `pins_seed 1`, timedemo, `r_rt_stats 2` |
| `rt-ao-gpu-<size>[-entities]`: 4 | TASK57 | `rtao_ms`, the AO pass's GPU time, past the first 100 lines | scenario `rt-ao` or `rt-ao-entities`, `pins_seed 1`, timedemo, `r_rt_stats 2` |
| `metalfx-scaler-<size>-<spatial or temporal>-<scale>`: 12, 1920x1080 windowed and 5120x2880 fullscreen, scales 0.75, 0.5 and 0.34 | TASK111 | `scaler_ms`, the scaler pass's GPU time per view, past the first 60 lines | scenario `world`, the engine's own pace, display sync off, `vid_maxfps 300`, `metal_stats 2` |

The `rtcost-5k-*` cases (30, TASK243, `docs/runbook/TASK243.md`) measure
`gpu_frame_ms`, the GPU time of a whole frame, at 5120x2880 for the
ray-traced configurations and the Retro pass. A case asks for it with
`env.MTL_GPU_TIME=1`, the one environment variable a case may set (so it
is in the case's hash); the renderer then prints each command buffer's
GPU time, and a frame is the sum of those lines up to the one that ends
`frame`, for the frames past `skip=` and before the timedemo line.
`MTL_GPU_TIME` set by the caller is refused, and so is a case that sets it
and whose metric is a frame rate, `fps` or `presented_rate`, or the demo's
time, `td_seconds`: under the aid
every frame ends in a wait for the GPU (TASK354). The metric has a p95 beside
the median and p90. A log with `rt shadows` lines also gives the same
frames split in `gpu_frame_ms_lit` (frames the shadow pass ran on) and
`gpu_frame_ms_unlit`, each with `_p90`, `_p95` and `_n` (TASK265,
`docs/runbook/TASK265.md`). `rtdt_ms`, `rtmodels_ms` and `rtwater_ms` are the RT7
temporal, RT-primary model and water passes' times (`r_rt_stats 2`), and
`stage_shadows` and `stage_ao` are 1 when the effect ran on the render
stage (`r_rt_stage 1`) and 0 on the compute dispatch. The aid idles the
GPU between frames, so these figures compare only inside one window.
The cases run full screen (`fullscreen=1`, `vid_fullscreen 1`: an exclusive
mode of 2560x1440 points, 5120x2880 pixels with `hidpi=1`); `fullscreen`,
`drawable_w` and `drawable_h` are the window the engine made, read from its
own `Setting mode` and `Drawable size` lines. A run that asked for full
screen fails when the mode line does not say so, and when the drawable is
smaller than the case's size: `ref_metal` prints the mode line before it
asks for the window, and a fall back to a window of 640x480 prints no second
one (TASK354). A window as large as the case's size passes both; only
`game_mode=1` refuses that.

The `preset-5k-*` cases (9, TASK354 and TASK374, `docs/runbook/TASK374.md`)
time the looks that the three graphics presets have on an M6 (`performance`,
`balanced` and, for Quality, `enhanced-1`), the stock look with nothing on,
Enhanced at 3/4 (`quality`, which was Quality until FIX536) and Ray traced at
1/2, 2/3, 3/4 and full size, at 5120x2880 with Game Mode on. One command runs
them all and prints a table of the frame rates, the frames presented a second,
the size drawn and the GPU's clock:

```sh
scripts/bench/presets.sh --take-screen HEAD              # every case
scripts/bench/presets.sh --take-screen HEAD stock balanced
```

It takes the whole screen for about 50 minutes, so it runs nothing without
`--take-screen`; run it without arguments for its usage. A case that has a
baseline at the commit is not run again.

The ray-traced cases' 5120x2880 is a 2560x1440 window with
`vid_highdpiaware 1`, as in TASK131. A case is one measurement, so each
cell has its own file. The scaler cases run with display sync off: at
60 frames a second on a quiet host the GPU clocks down between frames
and the pass reads about twice its time, varying between runs. With
display sync off nothing paces a timedemo, and after the demo the engine
draws the console as fast as it can until the run ends. So a case with
`vsync=0` has `pace=own`, or `cvar.nextdemo=quit`, which ends the run with
the demo and does not go with `metric=presented_rate`;
`tests/check-bench-quake2.sh` refuses any other. A run at `pace=own` is
refused when its demo ended before `seconds=`, and a run of either pace when
the engine met an error (`docs/runbook/FIX107.md`). The reproductions of each
family against its card are in `docs/runbook/TASK154.md`.

Every measurement first warms the host up: the case's own run with
display sync off, again and again, for the case's `prewarm` seconds
(240 unless the case says otherwise; `prewarm=0` skips it), in the same
hold of the lock as the measured runs. A run started from idle measures
a GPU that has clocked down: the unchanged binary of
`rt-shadows-gpu-1920x1080` read 2.79 ms cold and 1.67 ms after a
4-minute pre-warm (`docs/runbook/TASK166.md`). A thermal or performance
warning stops the pre-warm early, and the set says so. Before each
counted run `bench.sh` waits, at most `gate_wait` seconds (120), until
the GPU is at most `gate_gpu` percent busy (10) and the CPU at most
`gate_cpu` percent (25) for `gate_hold` seconds (3). Each run file
records the host just before and after the run (load, CPU and memory
use, swap, the GPU's use and memory, thermal warnings, low-power mode,
the five busiest processes by the name the kernel gave each at exec,
never what a process wrote into its own arguments) and the CPU
clusters' and the GPU's frequencies over the run, read without root,
with which reader made each (`snap.source` and `freq.source`: `system`,
or `stub` when a stand-in of the self-test did). A run that started when
the wait ran out, or with another program using the GPU, is
`quiet=no`; `baseline put` stores no set with such a run, and `drift`
and `compare` print the flag and the readers. `BENCH_GATE_POLL` (the
seconds between the gate's readings, 1, at least 0.01) and
`BENCH_QUIET_TTL` (the seconds the quiet marker below lasts, 3600) are
checked before the lock is taken. While it measures, `bench.sh` keeps a
quiet marker beside its lock (`bench.sh lock run --quiet`), which the
agent tooling reads to hold other sessions' work. A run inside another
`lock run --quiet` leaves the marker of that one and does not renew it. The
fields are listed in `docs/plans/bench-harness.md` ("Determinism").

### On a Mac without a coding agent

`scripts/mac-run.sh` checks the app and times it on a real Mac. It
builds the disk image and the game, checks the image
(`scripts/check-mac-download.sh`), and times up to 26 looks in full screen, at the
size that the game draws on that display. It is not the gate: the checks of
the GPU that a release needs from a real Mac are step 2 of
*Making a release* in *doc/070_packaging.md*.

```sh
git pull && scripts/mac-run.sh /path/to/quake2     # the folder that holds baseq2/
scripts/mac-run-push.sh                            # shows the results, asks, and sends them to a private repository
```

It needs nobody: the Mac is left alone, plugged in and unlocked. The script
says at the start what comes and before each speed test but the first how much time
is left. 60 minutes after the first one (`--minutes N`) no new one starts, and
the most important looks come first. With `--questions` a person also plays twice and
says how picture, sound and input were, about five minutes before the speed
tests. A second run beside it is refused.

A test that fails is written down, and the next one starts. A look is `PASS` only with
the result files of its three runs, each with a frame rate. The power is asked for
before and after each look: on the battery it is no result, and the next look waits for
the plug. Looks are left out, and `summary.txt` says so and why:

* all of them, when the game does not build, or does not say in full screen which size
  it draws;
* the others, when one cannot run, twice, or is too slow for its time limit, and none
  before it gave a result. A Mac that was only busy, or on its battery, is no such case;
* those that are left when the minutes are over, also while it waits for the plug.

On a display without extra pixels the looks that would be the same twice are not in the
list. `summary.txt` also says whether Low Power
Mode was on, and marks the looks that had it. The checksum of the image is printed, not
compared: a sum made on the same Mac would prove nothing.

The results are text files in `build/mac-run/`, without the names of the Mac and the
account. Three things may stay, as in the check of the download: a part of your name
with one or two letters; one of up to three letters that touches another letter or digit;
and one with an accented letter that is a capital in one place and small in another. So
look at the files before you send them. The second
script puts them on a branch of their own, `quake2-results/mac-<date>`, in a
private repository of yours on GitHub: the one that you typed the last time, or else
the one that `~/.config/agents/memory_repo` names; without either it asks. It refuses
a repository that can be read without signing in. The self-test is
`tests/check-mac-run.sh`.

The script also makes the finer models and textures (`import_md5` and
`upscale_textures`) in a scratch folder, and times four of the looks a second time
with them (`fine-*`), so that their cost can be read off. When not all of them could be
made, those looks are left out. The models come from the
re-release of 2023: `rerelease/baseq2/pak0.pak` in the folder of the game, or the
file after `--rerelease`; without it those looks have the finer textures alone, or
are left out.

## Other commands

* `scripts/pins.sh list`: how many frames each record in the store holds,
  and the trace coverage (records with a trace, and replays, per
  scenario and renderer).
* `scripts/pins.sh footprint`, `where` and `check-content`: "Footprint of an
  effect" above.
* `scripts/pins.sh selftest [case...]`: tests the driver and the comparator with
  generated frames and a stand-in engine. It needs no game data and runs
  as part of `scripts/test.sh`.

## Per-card stores and pruning them

A lane that records pins for one card sets `PINS_STORE` to a folder of
that card, `<root>/<CARD-ID>/pins`, under a root of per-card folders
outside every git work tree (say `/path/to/artifacts`). Each run writes
uncompressed frames there, so these stores grow fast. `scripts/pins.sh`
itself is unchanged; the store is still whatever `PINS_STORE` names.

`scripts/pins-prune.sh [--apply] [ROOT]` deletes the
stores of closed cards. `ROOT` is the root of the per-card folders;
without it the script reads `PINS_CARD_ROOT`, and with neither it stops
with status 2, as it does for an empty `ROOT` argument. There is no other
default. It deletes `<ROOT>/<ID>/pins` only when `<ID>` is a
card id (capital letters then digits, `TASK319`) and the one GitHub issue
labelled `id:<ID>` was closed as completed more than 30 minutes ago,
which `gh issue list` tells it. Everything
else in `<ROOT>/<ID>` (frames sent for review, logs, tools) stays, and so
does every folder whose name is no card id. Without `--apply` it is a dry
run. It prints one line a store with its size (`would delete`, `deleted`,
or `kept` and why) and a summary.

The 30 minutes are there because a close can be undone: the job of
`.github/workflows/card-acceptance.yml`, which may run 5 minutes, reopens
a card closed without verdicts. Only an account with triage or write
access to the repository can set the `id:` label, so nobody else's issue
counts. The other 25 minutes are a margin for its wait
for a runner and for this host's clock. A card closed as not planned or
as a duplicate keeps its store, as does a card with no issue or with more
than one.

A store that a pins run may be writing is kept too. `pins.sh record` and
`replay` hold the host lock while they run, so each deletion takes that
lock, for every resource and without waiting: while any job holds it, the
store waits for a later prune. A run with `BENCH_LOCK=0` holds no lock;
for that one, a store with anything written in it in the last 30 minutes
is kept. A dry run checks neither, so it can name a store that `--apply`
keeps.

It deletes nothing when the root is `/`, `$HOME`, a folder that holds
`$HOME`, inside a git work tree, not owned by the user running it, or
group- or other-writable. It keeps a store that is a symbolic link, holds
one anywhere, is inside a git work tree or resolves outside
`<ROOT>/<ID>/pins`; whose card folder or `pins` folder is not owned by
the user or is group- or other-writable; or whose issue, or its closing
time, `gh` cannot read.
Status: 0 done, 1 a store refused or a `gh` error, 2 a refused root or a
usage error.

The `gh` call is a network round trip, so the deletion does not trust a
path it checked before it. Once `gh` says the card is closed, the script
changes into `<ROOT>/<ID>` physically, checks there that the folder is
where it was and has the owner and mode above, that `pins` is a real
directory with that owner and mode and holds no link, and only then
deletes `pins` relative to that folder. So another user who can write
into no folder from the root down cannot turn the deletion onto
something else, by a link or by a swap during the `gh` call. Two writers
are out of scope: a process running as the same user, which can delete
the files itself, and a writer in a folder above the root, which can move
the whole root; keep the root under folders only you can write.

The repository whose issues it reads is the `origin` remote of its
checkout; `PINS_PRUNE_REPO=owner/name` names another, and `gh`'s own
variables (`GH_HOST`, `GH_TOKEN`) pick the host and account that answer.
So whoever sets these in the environment decides which issues count as
closed; that is the same user who could delete the stores by hand.

On a host whose environment sets `PINS_CARD_ROOT`, the PostToolUse hook
`.claude/hooks/pins-prune-after-merge.sh` runs `scripts/pins-prune.sh
--apply` after a successful Bash call in a Claude Code
session whose command merges a pull request: `gh pr merge`, with `gh`
bare or by a path and with flags allowed between `pr` and `merge` (`gh pr
-R owner/name merge 12`), or the dev-loop merge queue's `merge-queue.sh
... process-one`, which runs its merge inside the script. The hook
matches the command's text and does not parse the shell, so `gh pr merge
--help`, or those words in an `echo` or a commit message, run the prune
too. That is harmless: what the prune deletes depends only on which
cards are closed, never on what ran it. A merge by a command of another
name runs no prune, and nothing says so. The merged card closed seconds
ago, so its store goes at a later merge; every run takes the stores of all
cards closed long enough.

The hook runs the prune only from a main checkout (not a linked worktree)
in which the hook, `scripts/pins-prune.sh`, `scripts/lib` and
`scripts/bench` hold what `origin/main` holds, compared before any of them
runs and again after a fetch, whatever the branch; otherwise it prints one line. So a checkout behind a `main` that
changed one of them does not prune until it is updated. The prune has
75 s (the hook's own timeout is 120 s) under the process supervisor,
which then stops it and every `gh` or `rm` it started; a failure prints
one line and never changes the merge. With `PINS_CARD_ROOT` unset the
hook does nothing.
`tests/check-pins-prune.sh` tests the script and the hook.

## Evidence for a pull request

A pull request for a renderer change can show what it does: a
side-by-side still and a short clip per scenario, with the score table.
Both commands need `python3` (standard library only); nothing else is
installed.

```sh
scripts/pins.sh evidence <renderer> <scenario> [--ref <renderer>] [--ref-id <dir>] [--run N | --cand-id <dir>] [--card <ID>]
scripts/pins.sh evidence-publish evidence/<folder>/<folder>-evidence.txt
```

`evidence` runs `compare` with the same options, then writes into
`evidence/<card>-<commit>-<renderer>-<scenario>/` of the checkout (git
ignores it; `PINS_EVIDENCE_DIR` names another place, never inside the
store), where `<commit>` is the engine commit of the candidate pin:

* `...-still.png`: the frame with the worst score, as reference,
  candidate and the absolute difference times 8, side by side, with
  captions.
* `...-clip.png`: an animated PNG of the same three panels over every
  captured frame (at most 48, taken evenly), at half size, each frame
  shown for half a second. The frames are the ones the pin captured,
  every `PINS_EVERY`th rendered frame (30 by default), so the clip is a
  slide show of the demo, not smooth motion.
* `...-clip.gif`: the same clip as a GIF with a fixed palette of 256
  colours, for viewers that do not animate PNG.
* `...-evidence.txt`: the manifest: the command, the commit, the pin ids
  (relative to the store), every frame's score and the size and SHA-256
  of each file. No host name, user name or local path.

Each file must fit `PINS_EVIDENCE_BUDGET` bytes (default 4000000);
a file that does not is scaled down by 2, 3 and so on until it does.
Setting `PINS_EVIDENCE_BUDGET` higher raises that size cap: `evidence`
writes the value into the manifest's `budget` line, and
`evidence-publish` accepts files up to it.
`evidence` writes nothing into the store.

`evidence-publish` uploads the files the manifest lists, and the
manifest, as assets of the pre-release `pr-evidence` of the repository
(`PINS_EVIDENCE_REPO=owner/name`, default the GitHub repository of the
`origin` remote), then prints a Markdown section to paste into the pull
request. It uses `gh`, uploads only into an existing pre-release and
never replaces an asset. All of that holds only while
`PINS_EVIDENCE_UPLOADER` is unset: when it names a program,
`evidence-publish` runs that program as
`<program> <repo> <tag> -- <file>...` in place of the built-in `gh`
upload, including its check that the release exists and is a
pre-release, so nothing is checked on the release. The variable exists
for the self-test's stand-in uploader; leave it unset to publish.
Before uploading it says on stderr where to,
how many files and bytes, and that an uploaded asset is public at once
and cannot be recalled: deleting it later stops further downloads, not
copies already fetched.

It never uploads a file as it found it. It reads each image once, without
following a link, checks those bytes and uploads those same bytes; it
uploads a manifest it writes again from the validated fields, and the
asset names come from the card, commit, renderer and scenario, not from
the manifest. It refuses the whole set, and uploads nothing, when:

* the manifest is not named `<folder>-evidence.txt` inside its set
  folder `<card>-<commit>-<renderer>-<scenario>` (or the synthetic
  equivalent) directly in the evidence folder, is a symbolic link, or
  lies in the store;
* any line of the manifest is not one `evidence` writes, any value does
  not match the pattern `evidence` can write (names, pin ids, numbers;
  no Markdown, no free text), or the values disagree with each other or
  with the names;
* an image's size is over the budget (`PINS_EVIDENCE_BUDGET` or the
  manifest's `budget`, whichever is smaller) or its size or SHA-256
  differs from the manifest;
* an image is not exactly what the encoder writes: for PNG the
  signature, every chunk's CRC, only the chunks the encoder writes
  (`IHDR`, `acTL`, `fcTL`, `IDAT`, `fdAT`, `IEND`), nothing after
  `IEND`, every frame decompressing to the stated size; for GIF the
  header, the fixed palette and loop block, only the frame blocks the
  encoder writes, nothing after the trailer;
* the regenerated manifest or an image holds the host name, the user
  name or a home path;
* a file named after the manifest is not one of the set's files in its
  folder, or any argument starts with `-`.

Game and store data (`.pak`, `.pk3`, `.dm2`, `.cin`, a trace `.q2r`, a
`.tga` frame, the store's `manifest.txt` and other store files) are
refused because no set has such a name and no such file parses as an
image the encoder writes. Name single files after the manifest to
publish only those.

The section it prints looks like this:

```markdown
### Evidence: `world` on `metal`

Reference `world/metal/<id>`, candidate `world/metal/<id>-r2`; `frames=23 failed=0 worst=0 ...`.

![world: reference, candidate, difference x8, frame world-000000.tga (the worst score)](https://github.com/<owner>/<repo>/releases/download/pr-evidence/<card>-<commit>-metal-world-still.png)

![world: clip, 23 frames at 500 ms each](https://github.com/<owner>/<repo>/releases/download/pr-evidence/<card>-<commit>-metal-world-clip.png)

GIF of the same clip (256 fixed colours): [<card>-<commit>-metal-world-clip.gif](https://github.com/<owner>/<repo>/releases/download/pr-evidence/<card>-<commit>-metal-world-clip.gif)

<details><summary>Scores per frame</summary> ... one row per frame ... </details>

Manifest with the command, the commit, the pin ids and the SHA-256 of every file: [<card>-<commit>-metal-world-evidence.txt](https://github.com/<owner>/<repo>/releases/download/pr-evidence/<card>-<commit>-metal-world-evidence.txt)
```

`scripts/pins.sh evidence --synthetic [--card <ID>]` writes the same
kind of set from a generated test pattern (colour bars, a moving square,
frame numbers) with no game content, to try the publishing path.
`scripts/pins.sh evidence-selftest` checks the encoders and every
refusal with a stand-in uploader; it runs in `scripts/test.sh` as
`tests/check-evidence.sh` and is skipped when `python3` is missing.

## Ray-tracing variations for a look review

The ray-traced effects of `ref_metal` layer conservatively on the stock lightmap, so their
default frames barely differ from ray tracing off. `scripts/rt-variations.sh` (TASK173) records
the same views under a set of named presets and lays them side by side, so the effects can be
judged by eye:

```sh
PINS_BASEDIR=/path/to/quake2 scripts/rt-variations.sh run --out /path/outside/every/repo
scripts/rt-variations.sh plan --views water     # the records a run would make
scripts/rt-variations.sh selftest               # offline, no engine, no game data
```

The presets and views are in `scripts/pins/rt-variations.txt`, one line each. A preset is a list
of `r_rt_*` cvars set on top of a view's base scenario: `off`; each effect alone (dynamic-light
shadows, sun, ambient occlusion, water reflections) at its defaults and exaggerated; `all` and
`all-x`; each `r_rt_*_show` debug view; the sun at `r_rt_sunfloor` 0.25, 0.5, 0.75 and 1.0; and
`preview`, every effect on over a flat light in place of the lightmap (`r_rt_flatlight`, see
`doc/040_cvarlist.md`), with `flat`, the flat light alone, beside it. The preview has no traced
bounce light and looks harsh: it shows what the traced terms add without the baked light that
masks them, and is not a presentation (the lightmap-free mode is TASK174's). A view is a base
scenario, a demo and a capture cadence, and the capture it shows: a number, or `auto:<preset>`,
the capture in which that preset differs most from `off`. Views of one base, demo and cadence
share their records.

`run` records each view's base under each preset with `scripts/pins.sh record metal`, from a
scratch scenario `scripts/pins/scenarios/rtvar-<view>-<preset>.cfg` (the base's lines, then the
preset's; git-ignored and removed after its record), with `PINS_SEED` (`--seed`, default `1`)
and the Metal validation layer on; a record whose log holds a validation message fails the run.
The records go to the pin store `<out>/store`, and a complete record already there is used again
unless `--replace` is given, so a run can be split with `--views`. It then writes per view, in
`<out>/<view>/`:

- `sheet.png`, the contact sheet: every preset's frame of the view's capture, four to a row,
  each under its name and caption;
- `clip.png`, the difference clip, an animated PNG: `off`, then each preset, a second each
  (`--clip-ms`);
- `full/<NN>-<preset>.png`, the full-size frames;

and `<out>/index-<views>.txt`, the capture each view shows, and per preset its cvars, its mean
difference from `off` and its record. The `off` preset sets no cvar, so the tool changes no frame:
its frames are the base scenario's own. The output holds frames made from game data, so `--out`
is refused inside any git work tree (with `scripts/metalfx-report/mfx.py check-out`) before
anything is built or run; keep it in a local artifacts folder, never committed or uploaded. The
selftest runs the real `pins.sh record` with the harness's stub engine in a copy of the scripts;
it runs in `scripts/test.sh` as `tests/check-rt-variations.sh`. The procedure and the first run
are in [`docs/runbook/TASK173.md`](../docs/runbook/TASK173.md).

## The pin arguments

`record` passes four arguments to the engine, `pins_dir`,
`pins_scenario`, `pins_capture` and `pins_record` (the last one left out
with `PINS_TRACE=0`), and a fifth, `pins_seed`, when `PINS_SEED` is
set. They look like cvars but are read only from the command line; see the *Pin harness* section of the
[List Of All New Console Variables](040_cvarlist.md). Without them the
engine behaves exactly as it does otherwise.
