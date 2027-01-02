# TASK360: multisampling in the Metal renderer, first slice

Card: TASK360 (#1471), the design of [high-resolution.md](../plans/high-resolution.md), section P8.

`r_msaa_samples` `2` or `4` smooths the edges of polygons in the 3D view, in the look *Stock*, without a MetalFX scaler and without ray
tracing. At `0`, the default, every frame is the one before this change, to the byte: no target and no pipeline is made. The value is read as
the renderer starts, so a change needs `vid_restart`. It is in no menu yet.

## How it is drawn

`src/client/refresh/metal/rmb_msaa.m` holds the back end's part. The view's pass draws into a multisampled colour and depth-stencil target, and
the end of the pass resolves the colour into the frame's own. So all that comes after it, the 2D layer, a screenshot, the pins, reads one
picture with one sample, as before. The 2D layer is drawn in passes of its own, without samples.

- **The targets are memoryless** where the GPU is one of Apple's, and private in the simulator or when a memoryless one cannot be made. Their
  content is gone when the pass ends. So nothing may end the view's pass in the middle: a texture that is written while the pass is open (a
  lightmap with a moving light) split the pass before. With samples it gets a new texture instead, a copy of the old one where only a part is
  written, and the draws before it keep the old one.
- **What lies under the view.** The resolve writes the whole frame. When something was drawn before the view (the tiles around a small view),
  the frame is copied, and the pass begins by drawing the copy into every sample. Else it begins with the frame's clear colour.
- **Pipelines.** Each of the 3D pass, and the one that draws the copy, is built once more for the count, as the renderer starts.
- **Edges only.** The fragment shader runs once a pixel and triangle. The inside of a texture, its holes too, is not smoothed.

## When a view is drawn without

`rm_msaa_samples` in `src/client/refresh/metal/rm_msaa.c` is the whole rule: the count asked for, the counts of the GPU and what the view has
give the samples and one reason. The console says each reason once in a start of the renderer.

| what the view has | why |
| --- | --- |
| *Ray traced*, *Retro*, a ray-traced layer (the menu writes *Enhanced* as `r_presentation 0` with its layers on) | drawn from the G-buffer, or at another size |
| the G-buffer for anything else, `r_rt_gbuffer` | its targets have one sample |
| a MetalFX scaler, `r_rt_motion` | the motion is a second target beside the colour, with one sample, and the scaler reads both |
| `r_bloom` where it draws | it keeps the view's depth after the opaque draws, in the middle of the view; left for later |
| `r_hdr` | the view goes to a float16 target and through the tone map; left for later |
| targets or pipelines that could not be made | the view is the one at `0` |
| the player model of a menu | part of the menu, which stays as it is; nothing is said |

*Shot marks* are drawn only in a view with the G-buffer. *Stock* without a layer draws none today, so none is lost; a view that has them is in
the table. `r_bloom 1` in *Stock* draws nothing by its own rule, so the samples stay.

*The glow of the detailed models* (`r_md5_glow`, [TASK424](TASK424.md)) is one more draw in the model's own pass, in the looks *Enhanced* and
*Ray traced*. Both are in the table by their ray-traced layers, so a view with the glow is drawn as at `0`. Only `r_presentation 1` with no
layer wanted would draw it with samples, and then it lies on exactly the samples of its model.

A GPU without the count takes its next lower one, and the console says so once (`8` gives `4` here). `0`, `1`, a negative number and `nan` are
off. A server can set the value; the same rule reads it, at the next start of the renderer.

## The tests

In `tests/check-ref-metal.sh`, 36 mutants, each refused:

- `tests/metal/rm_msaa_test.c`, on the host: every count against every set of counts, all 511 sets of things in the way, and the renderer's own
  `rm_msaa.c` for each look, layer and setting: the reason, one line, the targets given back, and the samples again afterwards.
- `tests/metal/rmb_msaa_probe.m`, on the GPU, with Metal's validation and geometry of its own: each pipeline's edge has the values between that
  the frame at `0` has not, and the flat areas are the same; 2D before and after the view is the same to the byte; a texture written in the
  middle of the pass gives the picture of the pass that was not cut; depth order, the weapon's depth range and the stencil shadow; the glow on
  its model's samples; both kinds of targets; each size of the frame; no target at all.
- The two calls in `rm_main.c` are held by their text.

In the game, on a virtual Mac without ray tracing and without the temporal scaler (1, 2 and 4 samples), in a window, no object of Metal's left at the
end of a run. The runs of `demo1`, of the menus and of the settings changed in the game were made with Metal's validation too, which said nothing:

| run | result |
| --- | --- |
| `0` against `main`, scenarios `world`, `models`, `particles`, `hud2d` and 69 frames of `demo1` at 1280x720 | no byte differs |
| `8` against `4`, `3` against `2`, `1e9` against `4`; `1`, `-1`, `nan` against `0` | no byte differs; one line for `8`, `3` and `1e9` |
| `4` against `0` with `r_metalfx 1`, `r_hdr 1`, `r_presentation 2`, `r_rt_gbuffer 1`, `r_rt_motion 1` | no byte differs; one line |
| `hud2d` at `4` against `0`, with the samples on | no byte differs |
| menus at `4` against `0` | the same but for the clock, the cursor's turn and the turning player, for which no target is made |
| `viewsize 70` | all differences lie in the view |
| the value changed in the game, `vid_restart`, another map, 800x600 and back | smooth from the `vid_restart` on, and the same after each |
| `r_metalfx` and `r_hdr` switched on and off in the game | as at `0` while on, smooth again after; each reason once |

At `4`, 1 in 80 pixels of a frame differs from `0` (11,531 of 921,600 on average, at most 19,535).

## What is not known, and what is left

- **The cost.** Nothing was timed here: a virtual Mac says nothing about it. It is measured on real hardware.
- **The ray-traced reasons** are shown by the host test and not in the game, which has no ray tracing here.
- **Model skins at a grazing edge.** A pixel whose middle lies outside a triangle that still covers a sample reads the skin just past the
  triangle's edge. At most 33 pixels of a frame had a value outside their surroundings at `0`, by 56 of 255 levels at worst. Centroid
  interpolation in `rm_shaders.metal` would end it.
- **A value from an older version.** The setting is saved (`CVAR_ARCHIVE`), and Metal did not read it before this card. Nothing resets it as the
  settings load, and the older name `gl_msaa_samples` still sets it. So a player whose `config.cfg` holds `2` or more, set for an OpenGL
  renderer, gets the samples at the next start without asking. `r_msaa_samples 0` and `vid_restart` turn them off.
- **The second slice**: whether the video menu gets a row again (TASK382 took it out), with the reasons above as its greyed text and a
  `vid_restart` when the page is left; a pin scenario at `4`.
