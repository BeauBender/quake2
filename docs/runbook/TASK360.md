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
  content is gone when the pass ends. So nothing may end the view's pass in the middle. A texture that the frame has drawn with and that is
  written again split the pass before. With samples it gets a new texture instead, a copy of the old one where only a part is written, and the
  draws before it keep the old one. A frame with one view of the world does not come to that: it writes its lightmaps before the first draw
  that reads them. A second view in the frame does, with a dynamic light or a flickering one in the level: `timerefresh 1` draws 128 in a frame.
- **What lies under the view.** The resolve writes the whole frame. When something was drawn before the view (the tiles around a small view),
  the frame is copied, and the pass begins by drawing the copy into every sample. Else it begins with the frame's clear colour.
- **Pipelines.** Each of the 3D pass, and the one that draws the copy, is built once more for the count, as the renderer starts.
- **Edges only.** The fragment shader runs once a pixel and triangle. The inside of a texture, its holes too, is not smoothed.

## When a view is drawn without

`rm_msaa_samples` in `src/client/refresh/metal/rm_msaa.c` is the whole rule: the count asked for, the counts of the GPU and what the view has
give the samples and one reason. The console says each reason once in a start of the renderer.

| what the view has | why |
| --- | --- |
| *Ray traced*, *Retro*, a ray-traced layer that runs (the menu writes *Enhanced* as `r_presentation 0` with its layers on) | drawn from the G-buffer, or at another size |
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
off. A server can set the value; the same rule reads it, at the next start of the renderer, which a server can ask for too (`vid_restart`).
Such a value is not saved: `Cvar_WriteVariables` leaves out what a server wrote
(`cvar_fix168_file_omits_marked_until_player_writes` in `tests/unit/test_cvar_source.c`). It holds until the game is quit or the player sets
their own, and until the second slice no menu row shows it.

## The tests

In `tests/check-ref-metal.sh`, 36 mutants, each refused:

- `tests/metal/rm_msaa_test.c`, on the host: the counts 2 to 40 asked of a GPU with each of the 32 sets of 1, 2, 4, 8 and 16 samples, all 511
  sets of things in the way, and the renderer's own `rm_msaa.c` for each look, layer and setting: the reason, one line, the targets given
  back, and the samples again afterwards.
- `tests/metal/rmb_msaa_probe.m`, on the GPU, with Metal's validation and geometry of its own: each pipeline's edge has the values between that
  the frame at `0` has not, and the flat areas are the same; 2D before and after the view is the same to the byte; a texture written in the
  middle of the pass gives the picture of the pass that was not cut; depth order, the weapon's depth range and the stencil shadow; the glow on
  its model's samples; both kinds of targets; each size of the frame; no target at all.
- The two calls in `rm_main.c` are held by their text.

In the game, on a virtual Mac without ray tracing and without the temporal scaler (1, 2 and 4 samples), in a window, no object of Metal's left at the
end of a run. The runs of `demo1`, of the menus and of the settings changed in the game were made with Metal's validation too, which said nothing:

| run | result |
| --- | --- |
| `0` against `main`, scenarios `world`, `models`, `particles`, `hud2d`, and at 1280x720 every 10th frame of `demo1` (69) and, in the review, of `demo2` (62) | no byte differs |
| `8` against `4`, `3` against `2`, `1e9` against `4`; `1`, `-1`, `nan` against `0` | no byte differs; one line for `8`, `3` and `1e9` |
| `4` against `0` with `r_metalfx 1`, `r_hdr 1`, `r_presentation 2`, `r_rt_gbuffer 1`, `r_rt_motion 1` | no byte differs; one line |
| `hud2d` at `4` against `0`, with the samples on | no byte differs |
| menus at `4` against `0` | the same but for the clock, the cursor's turn and the turning player, for which no target is made |
| the console open over `base1` at `4` against `0` (run in the review) | its 360 rows are the same but for the clock's digits |
| the video menu without a map at `4` against `0` (run in the review) | no byte differs |
| `particles` of `scripts/pins.sh` at `4` against `0`, 69 frames at 1280x720 | particles on an edge are as they should be, see below |
| `viewsize 70` | all differences lie in the view |
| the value changed in the game, `vid_restart`, another map, 800x600 and back | smooth from the `vid_restart` on, and the same after each |
| `r_metalfx` and `r_hdr` switched on and off in the game | as at `0` while on, smooth again after; each reason once |

At `4`, 1 in 80 pixels of a frame differs from `0` (11,531 of 921,600 on average, at most 19,535).

*Particles on an edge.* The same two runs with `cl_particles 0` show which pixels are a particle's: 303,812 in 45 of the 69 frames, 11,306 of
them on an edge of the scene. Four places were looked at, enlarged: blood over a fallen monster, blood and smoke over a monster before a
wall's edge, a large see-through particle over a monster's arm, and sparks around the outline of an explosion. At `4` the edge is smooth
beside the particle and through a see-through one. The particle keeps its place, size and round outline, which its shader smooths at `0` too.
No rim, gap or wrong colour was seen. In numbers: at most 24 particle pixels of a frame lie more than 2 levels outside the 3x3 pixels around
them at `0`, by at most 29 of 255 levels.

## What is not known, and what is left

- **The cost.** Nothing was timed here: a virtual Mac says nothing about it. It is measured on real hardware.
- **The ray-traced reasons** are shown by the host test and not in the game, which has no ray tracing here.
- **Edges at a grazing angle, on models and walls.** A pixel whose middle lies outside a triangle that still covers a sample takes its texture
  and its light (on a wall the lightmap) from just past the triangle's edge. The review counted, at 1280x720 on `demo1` and `demo2`, every 5th
  frame, the pixels more than 2 levels outside the 5x5 pixels around them at `0`: at `4` at most 113 in a frame, by at most 44 of 255 levels;
  at `2` at most 136, by at most 73. That is with the default settings: with those of `scripts/pins.sh` one frame of `demo2` has 149 at `4`
  and 170 at `2`. Thin shapes that `0` misses are counted too. Centroid on all the interpolated values was tried there and made more pixels
  wrong, not fewer; which values need it, if any, is open. To be settled before the second slice offers the setting in the menu.
- **Many views in one frame.** Each view that writes to the lightmaps again costs one more copy of the level's lightmaps until the GPU has done
  the frame, and the frames in flight add up. `timerefresh 1` draws such frames, and a server can send that command. The review measured the
  back end alone, not the game, with 128 views a frame at `4` samples:

  | lightmap slices | one frame | twelve frames |
  | --- | --- | --- |
  | 32, about the largest level of the original game | 255 MB | 912 MB |
  | 64 | 509 MB | 1,914 MB |
  | 126, as many as the renderer takes (calculated from the row above) | about 1.0 GB | about 3.8 GB |

  Three frames with 126 slices were run: 2.9 GB, and 0.1 GB at `0`. The memory came back after the runs of the table, and no command buffer
  failed.
- **Tile memory.** Targets that cannot be made are made in private storage, or the view is drawn as at `0`. A pass that the GPU gives up later
  for lack of tile memory has no such way back. Metal's `MTLCommandBuffer.h`, line 98, on `MTLCommandBufferErrorMemoryless`: "One or more
  internal resources limits reached that prevent using memoryless render pass attachments." No log of a run here has it. When the speed is
  measured on real hardware, the log is to be read for `ref_metal: a command buffer failed:`.
- **A value from an older version.** The setting is saved (`CVAR_ARCHIVE`), and Metal did not read it before this card. Nothing resets it as the
  settings load, and the older name `gl_msaa_samples` still sets it. So a player whose `config.cfg` holds `2` or more, set for an OpenGL
  renderer, gets the samples at the next start without asking. `r_msaa_samples 0` and `vid_restart` turn them off.
- **The second slice**: whether the video menu gets a row again (TASK382 took it out), with the reasons above as its greyed text and a
  `vid_restart` when the page is left; a pin scenario at `4`.
