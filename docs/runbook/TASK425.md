# TASK425: bright things bleed light, the bloom of the Metal renderer

Card: TASK425 (#1799). What was built, where it sits in the frame, what was measured and what is left.

## What it is

`r_bloom 1` lets what is much brighter than its surroundings spread a soft halo: the core of an explosion, a lamp
texture, the sun of a sky. It is **off by default**; no look and no graphics preset turns it on, and the video menu has
no row for it (the plan's change of 2026-12-31). The cvar is the only switch.

With the cvar on, the pass runs only in the looks that are to have it:

| Look | Runs |
|---|---|
| *Enhanced* (`r_presentation 1`) | yes |
| *Enhanced* as the graphics presets write it: `r_presentation 0` with a ray-traced layer wanted (`r_rt_shadows`, `r_rt_sun`, `r_rt_ao`, `r_rt_water`) | yes |
| *Ray traced* (`r_presentation 3`) | yes |
| *Stock* with no ray-traced layer | no |
| *Retro* (`r_presentation 2`) | no |

Never for the menu's player model (`RDF_NOWORLDMODEL`) and never under an effect's development view
(`r_rt_*_show`). The rule is `mtl_bloom_look` and `mtl_bloom_runs` in `common/mtl_bloom_math.h`; `R_Bloom` in
`rm_main.c` reads it.

`r_bloom` is also the strength: `2` is twice the halo, up to `4`.

## How it works

All of the arithmetic is in `src/client/refresh/metal/common/mtl_bloom_math.h`, which the shaders
(`rm_fragment_bloom_*` in `rm_shaders.metal`), the backend (`rmb_bloom_pass` in `rmb_encode.m`) and the host test
include.

1. **The bright share.** The frame target holds sRGB-encoded values. A pixel is decoded to linear light, and the
   share of it that spreads is what its largest component has above the threshold 0.70, with a knee of 0.15 on each
   side: nothing at all up to 0.55 (the byte 195 of 255 and below), a parabola to 0.85, `m - 0.70` above
   (`mtl_bloom_keep`). A component counts as 16 at most (`mtl_bloom_cap`), so a pixel that is huge or not a number
   floods nothing. The share is taken of each frame pixel by itself and only then averaged (*Small things*, below).
2. **The pyramid.** The first picture is a quarter of the view each way, each next one half of the one before, as
   many as have 8 pixels on their shorter side, six at most (`mtl_bloom_levels`, `mtl_bloom_side`). At 5120x2880:
   1280x720, 640x360, 320x180, 160x90, 80x45, 40x23. The first pass reads each pixel of the frame once: a pixel of the
   first picture is the average of the bright shares of its 4 x 4 frame pixels. A pixel with no component above 0.75
   is under the foot for certain and is left out before it is decoded. That picture is then smoothed once over its
   neighbours (1/4, 1/2, 1/4 on each axis) into the pyramid's own first picture, the same size; each pass down is four
   taps of the picture above. The pictures are `RG11B10Float`, 4 bytes a pixel.
3. **Back up.** From the smallest, each picture is added into the one above it (four taps, a one-to-one blend), each
   with the same weight, together 1 (`mtl_bloom_weight`, `mtl_bloom_step`).
4. **The mix.** The first picture, sampled bilinearly, is added to the frame's pixel in linear light and encoded
   again (`mtl_bloom_mix`). A channel that gets no light keeps its very value, not a decoded and encoded copy of it.
   Where the device reads its framebuffer (every Apple GPU) this is one pass in place; elsewhere (the simulator) the
   view's rectangle is copied first and the same shader code reads the copy.

Nothing of an earlier frame is read, so nothing can trail.

Passes a frame at 5120x2880: 1 + 1 + 5 + 5 over small pictures, and one over the view. Memory: 8,600,480 bytes for the
seven pictures at 5120x2880 (`mtl_bloom_bytes`, held by the host test), and nothing while the pass does not run: the
pictures and the five pipelines are made at the first frame that runs it. The log says the pass's line once for each
way to the frame (in place, through a copy) and device, not once for each size: a server can change the view's size
every frame. On a device without framebuffer fetch the
copy is the scratch target the tone map and the ripple already use.

### Small things: a halo that stays as they move

The first version took the threshold of averages of 2 x 2 frame pixels, on a fixed grid. A white dot of 2 x 2 pixels
then had a halo of 39 levels where it filled one of them and none a pixel further, a line of 2 one of 68 and none, and
a line of 1 never had one: a far bolt or a spark had a halo that came and went from frame to frame. The review of the
branch found it (the correctness and the spec pass). Now:

- each frame pixel's bright share counts for one pixel of the first picture, whole, wherever the pixel stands, so the
  light that a thing gives to its halo is the same at every place;
- the first picture is smoothed once before it is used. Without that a dot of 2 x 2 still had a halo of 39 levels at one
  place and 21 at another, because the 4 x 4 blocks themselves are a grid; with it, 20 and 15. The price is one more
  picture of the first one's size (3.7 MB at 5120x2880) and one more pass over it.

`test_moves` in `tests/metal/rm_bloom_test.c` moves white dots of 1 to 16 pixels and lines of 1 and 2 through the four
places in a block and on to the next one, right, down and both. The bound that holds, seen from the thing, at
`r_bloom 1`: no pixel of the halo changes by more than **12 levels of 255** from one place to the next (a line of 1
pixel; 5 for a dot of 2, 8 for a line of 2), the light as a whole stays within 1 %, and there is a halo at each place.
In linear light the change is at most 0.56 of the halo's own brightest pixel for a single pixel, 0.35 for a line of 1
and 0.32 and less for the others; that holds for every `r_bloom` and every brightness, since all that follows the
threshold multiplies and adds. It cannot be 0 with a first picture of a quarter of the view: the middle of the
narrowest part of a small halo moves by 4 pixels every fourth frame. A pass that thresholds at the full size would do
it, at sixteen times the pixels. With the old first pass 74 of the test's checks were red. `bloom_moves` in the GPU
probe holds the same for the shader, with dots of 1 and 2 pixels (22 checks red with the old shader).

## Where it sits in the frame, and why

`RI_RenderFrame` (`rm_main.c`), after the view is drawn:

1. the view, at its internal size; a MetalFX scaler writes it into the frame at the output size (`RM_GB_End`);
2. the ripple under water (`r_water_ripple`);
3. **the bloom**, over the view's rectangle at the output size;
4. the tone map under `r_hdr 1` (or Retro's pass, with which the bloom never runs);
5. the kept picture of an open menu is taken (`R_HoldEnd`);
6. the 2D layer: status bar, console, menu, text.

- After the scaler: what blooms is the picture the player sees, at its size; the scaler never has to resolve a halo,
  and the halo's width does not change with `r_metalfx_scale`.
- After the ripple: the halo ripples with what casts it.
- Before the tone map: the sum goes through the shoulder, so a halo on an HDR display rolls off to the peak as
  everything else does. On the 8-bit target the store clamps at white.
- Before the 2D layer: the menu, the status bar, the console and text are drawn after it and are not touched. A
  halo can show *behind* a status bar picture's transparent parts; the picture's own pixels are as they were.

### Frame generation (TASK416, not on `main` yet)

Read from the branch `task416-frame-generation` at 444e6e735, not merged here. There, `rmb_fg_view` copies the
world's picture at the view's end, in `rmb_gbuf.m` (inside `RM_GB_End`, step 1 above), so **before** the bloom; at
the frame's end `rmb_fg_join` takes every pixel that differs from that copy as 2D and shows the frame's own pixel
there in the generated picture. With both branches merged as they are, a pixel with a halo would be taken for 2D:
the generated picture would show this frame's halo, half a frame early, over the interpolated world. It would not
smear or trail, but a halo around something that moves fast would step at the frame rate and not at the doubled
rate. The remedy is small and belongs to whichever of the two lands second: take the world's copy after `R_Bloom`
(or run the bloom before `rmb_fg_view`), so the halo is part of the world's picture and is interpolated with it.
**Nothing was run with frame generation**: `r_metalfx_interp` reads 0 on every device on this head. This is from the
code alone.

What holds the order: a row of `tests/check-call-sites.sh` for `RI_RenderFrame`, `R_Bloom` right after the ripple and
right before Retro's pass, the tone map and the kept picture of a menu. The 2D layer is drawn by calls of the client
that come after `RI_RenderFrame` has returned, so a bloom in that function is before it.

## What was measured

No timing: the cost at 5120x2880 and the owner's look at the pictures are #1805.

### Tests without a window

- `tests/metal/rm_bloom_test.c` (run by `tests/check-ref-metal.sh`, segment 10.55). The threshold and
  its knee, the sizes for every view up to 16384 pixels, the weights, the memory, the mix, the looks, and a model of
  the whole chain in C: small things that move (above); a picture of random bytes up to 195, and a wall of 195 everywhere, come out byte for byte at
  the largest strength. The ticket's limit for a room without a bright thing is "no pixel by more than 1/255 and
  the mean not at all"; the pass only adds light, so the mean stays only when no pixel changes, and the limit is held
  as no change at all.
- `tests/metal/rmb_look_probe.m` (the same check, segment 21.6) draws the real pass on the GPU, 64 x 64, no window:
  a square of the byte 195 on black is byte for byte the frame without the pass at strength 1 and 4; a white square
  has a halo that fades with the distance and is the same on all four sides; twice the strength is more; a pass over
  the left half changes nothing in the right half; a view too small for one picture has no pass; a 2D fill drawn
  after the pass has no halo; dots that move keep theirs. All of it runs twice: in place, and with the
  framebuffer-fetch pipeline refused (`rmb_bloom_fetch_refuse`, a test seam), so the frame goes through the copy, the
  only way on the iOS simulator. The second run is to give the same bytes in every frame, and does; the check wants the
  line `through a copy` in the log, so a probe that never took that way is red.

### Pairs, `r_bloom 0` against `1`

Small windows of 1280x720, `demo1` and `demo2`, every 40th frame, the player's scene (weapon, models, particles,
dynamic lights, status bar), `pins_seed 1`, `r_rt_temporal 0`. "Unchanged" is byte for byte. No pixel of any frame
of any row is darker with the bloom than without.

| Look | Scaler | HDR | demo1: frames, unchanged, largest mean change, largest change of a channel | demo2 |
|---|---|---|---|---|
| Enhanced (`r_presentation 1`) | off | off | 18, 8, 0.57, 64 | 16, 11, 0.21, 28 |
| Enhanced as the presets write it | off | off | 18, 8, 0.57, 64 | 16, 11, 0.21, 28 |
| Enhanced | off | on | 18, 8, 0.72, 64 | 16, 11, 0.24, 42 |
| Enhanced | temporal, 1/2 | off | 18, 9, 0.55, 53 | 16, 12, 0.18, 23 |
| Enhanced | spatial, 3/4 | off | 18, 5, 0.57, 62 | 16, 11, 0.21, 32 |
| Enhanced | temporal, 2/3 | on | 18, 8, 0.70, 56 | 16, 12, 0.22, 36 |
| Ray traced (`r_presentation 3`) | off | off | 18, 4, 0.97, 69 | 16, 1, 0.74, 50 |
| Ray traced | temporal, 1/2 | off | 18, 4, 0.94, 50 | 16, 1, 0.67, 45 |
| Stock | off | off | 18, 18, 0, 0 | 16, 16, 0, 0 |
| Stock | off | on | 18, 18, 0, 0 | 16, 16, 0, 0 |
| Retro | | off | 18, 18, 0, 0 | 16, 16, 0, 0 |

Changes are in levels of 255, the mean over all channels of the frame. With `r_hdr 1` the frames are the SDR
readback of the float16 target (clamped at white), on a display without headroom for the window; what the halo does
above white on an HDR display was not looked at. The two *Enhanced* spellings draw the same frame (frame 6 of demo1
compared byte for byte).

What was looked at, at 1:1 (crops, off beside on):

- **Explosion** (demo1, the 7th of the 18 captured frames, Enhanced; the same with the temporal scaler at 1/2 and with HDR): the white core
  has a soft bright rim of about 20 pixels that fades into the room; the red sparks beside it, which are under the
  threshold, have none.
- **Lamp** (the same frame, the yellow light panel at the right): the light spreads over its dark frame and a little
  over the wall beside it; the dark dither dots inside the panel are lighter. The grille wall beside it, in ordinary
  light, is unchanged.
- **Lamps in the dark** (demo2, the 14th of the 16 captured frames, Ray traced): each of the three wall lights and the floor light has a round
  halo; the walls, the crates and the weapon have none. The status bar's digits stand in the floor light's halo and
  are themselves unchanged.
- **Sky** (demo1, the 17th captured frame, Enhanced): the yellow streak of the sky has a faint glow, the red of the sky none.
- **Muzzle flash**: Quake II draws no flash sprite; the shot is a dynamic light. In that 17th frame of demo1 the lit hand and
  weapon glow faintly while firing. That is all a muzzle flash gets.
- **Blaster bolt**: not in any frame that was looked at. Not verified.

### Flicker and trail

Every frame of both demos at 640x360, Enhanced, with the bloom and without (`flicker.sh`). For each frame, how
much it differs from the next one, with the bloom less without, in levels:

| | demo1, scaler off | demo2, scaler off | demo1, temporal 1/2 | demo2, temporal 1/2 |
|---|---|---|---|---|
| Frames with a halo | 379 of 688 | 243 of 617 | 362 of 688 | 200 of 617 |
| Bloom's amount, mean | 0.10 | 0.09 | 0.09 | 0.08 |
| Bloom's amount, largest | 3.10 | 5.14 | 2.79 | 4.98 |
| Step with less step without, mean | 0.004 | 0.039 | 0.010 | 0.039 |
| The same, largest | 1.05 | 3.90 | 1.05 | 3.89 |

The largest step in demo2 is at frames 575 and 576, where the picture itself changes by 70 and 61 levels from one
frame to the next (without the bloom): the bloom follows a jump of the scene and decays with it over the next frames
(2.3, 1.3, 1.3, 1.1). On average a frame differs from the next by 0.004 to 0.04 levels more with the bloom. This is a
number for the whole frame; nobody watched the demos play at full speed with the bloom on, which is #1805's look.

### The pin scenario and the room without a bright thing

`scripts/pins/scenarios/bloom.cfg` is `rt-ao-entities` with `r_bloom 1`; its log must hold the pass's line
(`// log-line ref_metal: bloom:`), so a record where the pass did not run fails. Its frames without the pass are
`rt-ao-entities`' own at the same seed. A pipeline of the bloom that does not build prints
`r_bloom is off: its pipeline ...`, which has its row in `scripts/pins.sh` (`fallback_lines`): a record of any other
scenario that holds it fails.

The limit of the plan, "no pixel changes by more than 1/255 and the mean not at all", is held in three places:

- the host test's model and the GPU probe (above): no byte changes;
- every frame of the pairs above whose picture without the bloom has no pixel over the byte 195, counted by a
  script: such a frame is byte for byte the same with the bloom. There are few of them (5 of the 170 frames of
  the five rows that were counted), because the status bar's own pictures are brighter than that; the other frames
  that did not change (the "unchanged" column) had a bright pixel that was too small or too lone to pass the
  threshold after the first 2 x 2 average;
- no pixel of any frame is darker with the bloom. The first count found three frames of demo1 under `r_hdr 1` with
  pixels one byte darker: the decode and encode of a float16 value with next to no light added came out a hair
  lower and was read back as the byte below. `mtl_bloom_mix` now keeps the larger of the old value and the sum, and
  the host test walks 200,001 values with three faint lights.

**Not done:** the records of `bloom` and `rt-ao-entities` with `scripts/pins.sh record` and their comparison, and
the `r_hdr 1` pairs again after the fix of the darker pixels. Both waited behind the host lock for longer than the
lane had; the scripts for them are written, and the hand-back of the lane names them.

### "optimize speed"

`optimize speed` holds every cvar that costs frame time at one value while it measures, and a unit test reads every
`Cvar_Get` of the renderer to see that none is forgotten (`optimize_speed_holds_all_that_the_frame_costs`). It was
red with the new cvar; `r_bloom` is now held at `0` there (`Optimize_SpeedCvar`, `src/client/menu/optimize.c`), as
the presets leave it.

## What is left

- #1805: the cost at 5120x2880 (the limit is 1 ms a frame), stored with `bench.sh baseline put`, and the owner's
  look. Cases and a script for it were written and **not run**.
- Frame generation: the order of the world's copy and the bloom, above, when TASK416 lands.
- The path through a copy (a device without framebuffer fetch, the simulator) was built and never run: every GPU
  here reads its framebuffer.
- A blaster bolt was not seen.
- Nothing holds the order of `R_Bloom`, the tone map and the 2D layer in `rm_main.c` against a later edit, as
  `tests/check-ref-metal.sh` holds the tone map's rectangle; the pairs above are what shows it today.
- The threshold, the knee and the look's strength are constants (`MTL_BLOOM_THRESHOLD`, `MTL_BLOOM_KNEE`,
  `MTL_BLOOM_STRENGTH`), chosen from these pictures. `r_bloom` scales the strength alone.
