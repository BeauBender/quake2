# TASK352: on iPhone and iPad the 3D view fills the screen

The 3D view goes on under the sensor housing, the rounded corners and the home
indicator. The HUD, the console, the menus, the centre prints and the touch
controls stay in the safe rectangle, where they were. This is option B of
INFORM28 (#1179).

## What is placed where

| part | on iPhone and iPad | on tvOS and visionOS | on macOS |
| --- | --- | --- | --- |
| viddef (the client's screen) | the safe rectangle | the safe rectangle | the mode's size |
| the frame (colour and depth targets) | the whole window | viddef | viddef |
| the present | the frame at 0, 0 | the frame into the safe rectangle | as before |
| a world view of the whole of viddef | the whole frame | viddef | viddef |
| any other view | its own rectangle of viddef | the same | the same |
| the 2D layer | viddef's rectangle of the frame, viewport and scissor | viddef | viddef |

`rm_frame_layout` (`rm_pure.c`) decides it once a frame, in `RI_BeginFrame`. When
viddef is not the window less its insets, it falls back to the frame of before:
viddef, presented into the safe rectangle.

## How the view goes on

The camera's view is extended and not resized. `rm_proj_extend` maps the clip
square of today's projection onto its part of the larger viewport. For the view
this is `glFrustum` with each side moved out in proportion to its inset, which the
host test compares. It is done on the clip coordinates, and not on the arguments
of `glFrustum`, because the weapon of a left-handed player is drawn with a
mirrored projection: with the sides moved in the frustum, its left and right
insets would have to be exchanged. Here one function serves both.

The culling planes of an extended view come from its own projection
(`rm_extend_planes`), so they hold under water too, where the projection wobbles
and the planes of `R_SetFrustum` do not. With no inset every one of these
functions returns before it computes anything, so the projection and the planes
are the ones of before, bit for bit.

## 2D draws that cover the screen

The frame starts black, so what nothing draws in the strips is black, and nothing
in them is left from the frame before. With the debugging cvar `r_clear 1` the
strips have its clear colour instead.

| draw | in the strips |
| --- | --- |
| the fade behind a menu (`RDraw_FadeScreen`) | faded: it is the one 2D draw over the whole frame |
| a menu that keeps the view (the ray-tracing page) | the world, not faded |
| a cinematic and its bars (`RDraw_StretchRaw`, `RDraw_Fill`) | black |
| a menu over a cinematic (`RDraw_Fill`) | black |
| the palette's clear (`RI_SetPalette`), the loading plaque on black | black: the clear covers the whole frame |
| the loading plaque over the last view | the world |
| the full console | black: the client draws no view behind it |
| the half console | the world, beside the console too |
| the tiles around a small view (`RDraw_TileClear`, `viewsize` below 100) | black: the scissor cuts them at viddef's edges |
| the damage, pickup and underwater tint (`R_PolyBlend`) | tinted: it is drawn with the view |

The scissor is needed because the client draws past viddef's edges: the bottom
tile is as tall as the screen, and the console's 4:3 background is wider than it.

## Effects and the off-centre projection

None had to be left out of the strips. Read in the code; none was run on a device.

- The shadow, ambient occlusion, sun, direct light and reflection rays all find
  their points with `rm_rts_view`, the general inverse of `view->proj` times
  `view->world` over `view->vp`.
- The reflections' mip factor (`rm_rtw_shading`) is `2 / (height * proj[5])`. The
  height and `proj[5]` change by inverse factors, so it stays.
- The view weapon's rays (`rm_rtm_weapon_view`) build their own projection; it is
  now extended as the raster's is, before the jitter.
- Motion vectors and the histories keep `view->proj` of each frame (`RM_GB_Begin`),
  and MetalFX's denoised scaler is given the same matrix (`rmb_fx_set_camera`).
- The particle size comes from `r_newrefdef.height`, which did not change.
- MetalFX and the tone map take the view's rectangle. MetalFX's default input
  rows are now shared by a taller view, so each covers slightly more of it.
- Retro draws 480 lines for viddef's height, and the strips on top of them, so its
  pixels keep their size.

## Screenshots

On iPhone and iPad the `screenshot` command writes the whole window, strips
included. `scripts/ios-sim.sh smoke` now expects a frame of the window's size
there and compares all of it with the simulator's screenshot; on tvOS and visionOS
it expects the safe rectangle as before.

## Tests

- `tests/metal/rm_full_view_test.c`: the frame, the 2D rectangle and the view's
  rectangle of the Duo's two displays, an iPhone, a window with four different
  insets and one with none; pixels of the safe rectangle that stay where they were
  within 0.01 pixel, for the view and the weapon with each hand, dry and under
  water, at three depths; the culling planes; and no inset, bit for bit.
  `tests/check-ref-metal.sh` (segment 10.266) runs it and six mutants: the sign of
  each inset in the projection, and of the place in x and in y.
- `tests/metal/rm_safe_area_parity_test.c`: viddef is drawn in the new frame where
  the touch overlay's rule puts it.
- `tests/metal/rm_rtmodel_test.c`: the weapon's rays with an extended view.

## The simulator run

`scripts/ios-sim.sh smoke` on an iPhone 17 (iOS 27.3) with the synthetic data, on
2026-12-19 at commit c3bb36d98, ended with `smoke ok`:

```
drawable 2250x1146, screen 2622x1206, frame 2622x1206 354509,
safe area 2622 1206 186 0 186 60, app.png (turn none) outside 0 inside 2567872/2578500,
against the frame 0 of 3162132 differ (largest 0), vid_restarts 0
```

So viddef is the safe rectangle, the frame is the window, and the simulator's screen is
that frame pixel for pixel. The synthetic data has no map: the run shows the console and
the touch controls inside the safe rectangle and black strips, and not a world in
them.

The world was drawn in the simulator with the retail data, on the same day and at the
same commit. The pictures are not in the repository.

On the iPhone Duo, two pictures of each display were compared, one from a build without
this change (d93b31f2e) and one from a build with it, with the weapon hidden
(`cl_gun 0`):

| display | pixels inside the safe rectangle that differ | pixels outside it that are lit (not pure black) |
| --- | --- | --- |
| inner, 2853x2007, iOS 27.2 | 245 of 5434965, by at most 1 of 255 | all 291006; before, none |
| outer, 2034x1398, iOS 27.3 | 292 of 2309472, by at most 8 of 255; 6 of them, scattered, by more than 1 | 533339 of 534060; before, none |

On the iPhone 17 the world reaches the side and bottom edges, and the HUD and the
touch controls lie inside the safe rectangle.

The iPhone Duo on iOS 27.3 was also unfolded and then folded with the game running.
The log has `Drawable size: 2853x1905 (live)` and then
`Drawable size: 1782x1296 (live)`, and the world filled the display after each. After
the fold the device was the other way up, so the inset of 252 pixels was on the right.

On the inner display the bottom strip is black at `viewsize 80` and behind a
cinematic. Behind the main menu it holds the faded world.

On the outer display (iOS 27.3), under water in the pool of `base1`, the tint and the
warped view reach every edge, the insets included. The loading plaque over the last
view was shown with the `loading` console command while `base1` ran, and the world
reaches every edge behind it.

These were not run: a real iPhone, and the ray-traced effects with an inset on a
device. The comparison of pixels on macOS is in the pull request.
