# TASK375: the video menu shows the size the 3D view is drawn at

Card: #1613.

## What the player sees

A line to read under "MetalFX scale", on the video menu's renderer options
page: "drawn at 1280x720, shown at 2560x1440", "drawn and shown at
2560x1440" where nothing is enlarged, "no 3D view is drawn now" without one.
It is there with every renderer. It is not on the video page itself: at the
smallest virtual height, 240, the 19 rows of that page on iOS leave no room.

## The renderer says it, the menu computes nothing

- The menu could compute the size from the cvars with `rm_fx_scale`, but it
  would need every rule that decides whether a scaler runs: the fallbacks,
  the presentation, the A/B side, the denoiser, whether an effect is traced,
  a scaler that could not be made, the insets of an iPhone. So the renderer
  writes what it drew.
- Nothing did yet. The `metal_stats` line has the numbers, in the log and
  only for a scaler. `optsearch.c` holds scales, no sizes.
- `R_ViewSize` (`rm_main.c`) writes `metal_view_size` at the end of each
  world view, when the text differs: the viewport that the view was drawn
  with, and the rectangle `R_SetupGL` gave it. That covers every scaler,
  Retro's 480 lines and `r_rt_gbuffer_scale` alike.

## Which frame the numbers are of

`SCR_UpdateScreen` draws the view (`V_RenderView`), then the menu
(`M_Draw`). So:

- the line has the size of the picture it is drawn over, also in the first
  frame after a change;
- a value that a server or the console wrote is replaced before the menu
  reads it;
- a setting that waits for a restart (`r_presentation`) changes nothing
  until the new renderer has drawn a view. A preset is written as this page
  is opened, so its size is there in the page's first frame.

In a frame without a view the cvar keeps the last one. The menu then does not
read it: it asks what `V_RenderView` asks (connected, the map's data loaded),
and that the client has drawn a view since the connection began (`cl.refdef`,
which a new map or a cinematic clears). The debug cvar `r_norefresh 1` is not
covered: the line keeps the last view's size.

"Shown at" is the view's rectangle in the game's frame. On a Mac with an
`r_mode` below the window's pixels the frame itself is enlarged on its way to
the screen, by every renderer, and the line does not say so. On iPhone and
iPad the frame is the screen's own pixels.

## Tests

- `tests/metal/rm_fxmap_test.c` (in `tests/check-ref-metal.sh`): the real
  `RM_FX_Begin` and `R_ViewSize`, against `rm_fx_run`, `rm_fx_scale` and
  `rm_fx_sizes`, for both presentations that run a scaler, each `r_metalfx`,
  each set of scalers, six scales, two largest ratios, two GPU families and
  four screens; a scaler that cannot be made; an iPhone's insets.
- `tests/menu/videomenu_test.c` (in `tests/check-video-menu.sh`): the real
  page, over sizes from the same rules; the scaler, the scale and each preset
  by key; a presentation and a renderer that wait; the other renderers; no
  view.
- `tests/check-call-sites.sh` holds the two lines that apply it, the second one
  in its place after the view is drawn.

The line's width, from the menu test, in pixels from the left edge:

| Window | Menu scale | Line |
| --- | --- | --- |
| 640x480 | 1 | 184 to 456 |
| 640x480 | 2 (the largest) | 48 to 592 |
| iPhone 17, 1098x2334 | 1 | 397 to 701 |
| iPhone 17, 1098x2334 | 3.43 (the largest) | 27 to 1070 |
| iPhone 17, 2250x1146 | 3 | 669 to 1581 |
| iPad Pro 11-inch, 1632x2362 | 2 | 512 to 1120 |
| iPad Pro 11-inch, 1632x2362 | 5.1 (the largest) | 40 to 1590 |
| 5120x2880 | 8 | 1344 to 3776 |
| 2880x5120 | 9 (the largest) | 72 to 2808 |
