# What a 3dfx picture of Quake II looks like, and what Retro took from it (TASK186)

Card: TASK186 (#533), row PM4 of [the plan](../plans/presentation-modes.md), sections 5 and 6. Step 1 gathered
the references and compared trait by trait; step 2 changed the Retro pass and its textures; step 3 put the status
bar, the console and the menus through it and made Retro a choice of the menu.

**The owner's decision, 2026-12-30.** The look is accepted as in the pictures, the Voodoo3 stays the default, and the
status bar and the console get the same brightness and the same smoothing, since on the boards both went through frame
buffer, filter and gamma table. It was given in the conversation, on the pictures of `step2/` (see "Frames"), and not
in the tuning harness that the plan names. It reverses the plan's call P6 and ends "awaiting review" of its call P9.

## The answer in short

- The boards showed Quake II through a gamma table of 1.3 behind the frame buffer. `r_retro_gamma` now has that
  curve by default, and a wall of `base1` has the colour of the Voodoo3 capture to within 2 of 255.
- The boards' output filter leaves a neighbour out where it differs by more than a threshold. Retro's does so now,
  with the values of the Voodoo3 (the default) or of the Voodoo2. The first removes the dither and keeps the edges.
  The second leaves horizontal lines, which an article reports of that board and the one capture named Voodoo2 does
  not show.
- Texture sides are powers of two, rounded down and at most 256, as id's renderer uploaded them, and `vid_gamma`
  is in the curve in place of the textures.
- The status bar, the console, the menus and videos go through the 16-bit colours, the filter and the curve too, in
  one more pass at the end of the frame. The red cross of the status bar is 127 of 255, as in the captures of both
  boards; it was 103.
- Retro is a choice of "ray tracing..." in the video menu, also on a device that traces no rays.
- Not changed: the stretch to a large window, the 8-bit palette, and 16-bit blends.

## The references

No picture or video is in this repository (decision 0007). Local copies are in the artifacts folder of the
card, for comparison only.

| Source | Board | Driver | Resolution | How it was captured | Used for |
| --- | --- | --- | --- | --- | --- |
| [Beyond3D, Voodoo3 image quality, page 4](https://www.beyond3d.com/content/articles/62/4) (May 1999), `v3_q2.bmp` in its `q2.zip` | Voodoo3 | not named | 640 x 480 | the article names HyperSnap 3.30 with a DLL made for the Voodoo3 filter: the board's frame buffer, then 3dfx's filter and gamma redone in software | the main reference |
| the same archive, `v2_q2.bmp` | Voodoo2, by its file name; the article does not mention it | not named | 640 x 480 | as above, by its values; the archive's checksum of this file is wrong, so single pixels may be damaged | the second reference |
| the same archive, `tnt_q2_16.bmp`, `tnt_q2_32.bmp` | Riva TNT, for contrast | not named | 640 x 480 | frame buffer grabs | the same place with no gamma table and no filter |
| [Beyond3D, 22-bit follow-up](https://www.beyond3d.com/content/articles/61/) (April 1999) | Voodoo2, Voodoo3 | text only, none | text only, none | text: the filter is behind the frame buffer; the Voodoo3 has the Voodoo2's filter and a newer one; of the Voodoo2's: "One typical artifact from this filter is the horizontal lines seen in many on-line screenshots" | the output filter |
| [Linux Quake HOWTO, Quake II](https://legacy.redhat.com/pub/redhat/linux/6.2/it/doc/HOWTOS/other-formats/html/Quake-HOWTO-html/Quake-HOWTO-3.html) | Voodoo2 | 3dfx's miniport for Linux | text only, none | the text of Quake II's console | the MiniGL's extensions |
| [Quake II on a Pentium 200 MMX](https://www.youtube.com/watch?v=32GNFltAlY8) | Voodoo2 12 MB, by its title | not named | not named | not named, not viewed | nothing |

How the Beyond3D files are known to hold a board's filter and gamma: each colour value of both files (921,600
a file) is a value of the table `(x / 255)^(1 / 1.3) * 255`, which is Glide's formula at its default gamma
for these boards; tables from 1.05 to 2.15 in steps of 0.05, other than 1.3, miss at least 26,000. The files
have 134 to 218 levels a channel, where a 16-bit frame buffer has at most 32 and 64. No emulator or wrapper
for these boards is named by the article, which compares cards on sale in 1999.

Not found: a capture of the analogue output of any of the boards, and a picture from a Voodoo Graphics or a
Banshee. The forum with the largest collections (VOGONS) refuses automated reading and was not read.

Technical sources:

- 3dfx's specifications: [SST-1 r1.61](https://bitsavers.mirrorservice.org/components/3dfx/Voodoo1_SST-1_Spec_r1.61_199912.pdf),
  [Voodoo2 r1.16](https://bitsavers.mirrorservice.org/components/3dfx/Voodoo2_Spec_r1.16_199912.pdf),
  [Banshee r1.1](https://bitsavers.mirrorservice.org/components/3dfx/Voodoo2_Banshee_Spec_r1.1_199811.pdf),
  [Voodoo3 r1.0](https://bitsavers.mirrorservice.org/components/3dfx/Voodoo3_Spec_r1.0_199911.pdf).
- 3dfx's released Glide, in the copy [sezero/glide](https://github.com/sezero/glide) at `2f226f0`.
- id's released renderer, [`ref_gl`](https://github.com/id-Software/Quake-2/tree/master/ref_gl).

The source of the MiniGL was not found, so what it does between id's calls and Glide is marked unclear.

## Our frames

640 x 480 with one pixel to one pixel and 1280 x 960, `vid_gamma 1`, on the build VM's GPU. "Before" is commit
`13d7c2a62`, the two columns after it commit `c220c481d` with its defaults and with `r_retro_filter 2`. The place
of the references is the courtyard of `base1` with the two banners: view position -279 900 -81, angles -22 92,
from one savegame, so the frames show one view. The references look a few degrees further up, so the numbers
compare patches of the same wall and not pixels. The captures are of one view too, but not at one place in the
picture: that of the Voodoo2 is 4 pixels further right and 9 down than that of the Voodoo3, that of the TNT 3 right
and 10 up, by the smallest mean difference over the left half, so each has rectangles of its own. The Voodoo2 file
has two lines of console text over the sky at its top, which a rectangle of the sky has to leave out.

| Mean red/green/blue | Voodoo3 | Voodoo2 | TNT 16-bit | Stock | Retro before | Retro, Voodoo3 | Retro, Voodoo2 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| upper wall | 75/47/11 | 76/47/12 | 55/30/8 | 52/29/5 | 52/28/5 | 75/47/11 | 75/47/11 |
| lower wall | 57/39/22 | 57/39/22 | 40/25/15 | 37/24/11 | 37/24/11 | 58/41/22 | 58/41/22 |
| left banner | 115/47/19 | 115/47/19 | 97/32/11 | 95/33/10 | 95/33/10 | 114/50/18 | 114/50/18 |

| Measure | Voodoo3 | Voodoo2 | Stock | Retro before | Before, filter 1 | Retro, Voodoo3 | Retro, Voodoo2 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| the largest step between two pixels at the banner's top edge, over the step across four | 1.10 | 1.11 | 1.11 | 1.12 | 0.52 | 1.11 | 1.13 |
| mean step of green between neighbours in the sky, across/down | 0.69/0.83 | 0.66/0.76 | 0.91/0.74 | 1.69/1.70 | 0.80/0.68 | 0.83/0.71 | 0.72/1.30 |
| even rows less odd rows in the sky, red/green | 0.10/0.00 | 0.03/0.01 | 0.08/0.03 | -1.98/-0.77 | 0.04/0.00 | 0.00/0.01 | -1.56/-0.81 |
| the same in the left half, mostly wall | 0.12/0.05 | -0.07/0.03 | -0.02/0.02 | -2.01/-0.95 | 0.00/0.00 | -0.34/-0.16 | -2.51/-1.42 |

The rectangles, as left, top, right, bottom, the last two outside, in pixels from the picture's upper left corner. "Even
rows less odd rows" takes each pixel against the mean of the one above and the one below it, in levels of 255.

| Rectangle | Voodoo3 | Voodoo2 | TNT | Ours |
| --- | --- | --- | --- | --- |
| upper wall | 240 70 300 120 | 244 79 304 129 | 243 60 303 110 | 250 50 310 95 |
| lower wall | 130 320 205 400 | 134 329 209 409 | 133 310 208 390 | 125 290 205 385 |
| left banner | 232 145 284 262 | 236 154 288 271 | 235 135 287 252 | 243 112 308 232 |
| the banner's top edge (red, the columns with more than 40 across four) | 236 138 290 160 | 240 144 294 168 | not measured | 250 100 306 118 |
| sky | 160 12 300 28 | 164 21 304 37 | not measured | 210 1 330 12 |
| left half | 5 60 315 440 | 5 60 315 440 | not measured | 5 60 315 440 |

- `r_retro_filter 2` averages along a row and not down, so horizontal lines of the dither stay, in the sky and on the
  walls. The capture named Voodoo2 shows none in the two rectangles measured: down the picture ours has more left than
  it in the sky (1.30 against 0.76), and its even and odd rows are as near to each other as the Voodoo3's. The
  default, the Voodoo3's filter, agrees with the Voodoo3 capture in the sky and leaves a little on the walls (-0.34
  against 0.12).
- `vid_gamma 1.6`: the lower wall is 101/81/56 before (with `r_retro_gamma 2`) and 101/80/55 now, so the slider has
  the effect it had. As before it is read as the renderer starts, which leaving the video page causes.
- In this map one of 129 wall textures and all 58 skins have a side that is no power of two. The
  banner's 260 x 195 is 256 x 128 (130 x 98 before), the rocket launcher's 252 x 194 is 128 x 128 (252 x 194
  before), so that weapon looks softer, as id's sizes make it.

## The traits

Files under `src/client/refresh/metal/` unless a path is given. Glide paths are in the copy named above. "Item"
is a number of the next two sections.

| Trait | The hardware (source) | Retro | Verdict |
| --- | --- | --- | --- |
| Colour depth | 24 bits in the pixel pipeline, 16 bits (565) in the frame buffer (SST-1, "Color Dithering Operations") | `rm_retro_quant` (`rm_shaders.metal`), RGB565 at the view's end | matches for the 3D view |
| Dither pattern | 4 x 4 ordered on Voodoo Graphics and Voodoo2 (fbzMode bit 11; Glide sets `GR_DITHER_4x4` when it opens). For the Voodoo3, Glide 2 sets 4 x 4 and Glide 3 sets 2 x 2 for the same request (`glide2x/h3/glide/src/gglide.c:1606`, `glide3x/h3/glide3/src/gglide.c:1990`). 3dfx's texture tool holds the 4 x 4 matrix 0 8 2 10, 12 4 14 6, 3 11 1 9, 15 7 13 5 (`swlibs/texus/lib/quantize.c:29`) | `mtl_retro_bayer` (`common/mtl_retro_math.h`), the same matrix | matches in mode; unclear for the frame buffer's own matrix and rounding, which the specifications do not print |
| Banding | with filter and gamma, no dither pattern is seen in the walls and the sky of the Voodoo3 file, and none in those of the Voodoo2 file; the 22-bit article reports horizontal lines of the Voodoo2's filter | the filter is on; `r_retro_filter 0` shows the pattern, 2 leaves horizontal lines | matches for the Voodoo3 since item 2; for the Voodoo2 differs from the capture, agrees with the article's text |
| Where 565 applies | each write to the frame buffer, so blends, the HUD and the console too; blending takes the dither off the stored colour first (fbzMode bit 19, on by default in Glide 2) | once for each pixel, at the end of the 3D view or, where the 2D layer drew, at the end of the frame; blends run at 8 bits | differs, not changed (item 8) |
| Opaque textures | 8-bit indices into one shared palette of 24-bit colours: `gl_ext_palettedtexture` is 1 by default (`gl_rmain.c:1023`), the MiniGL lists the extension (the HOWTO above), and `gl_image.c:933` maps each texel, after the intensity scale and for each mip level, through `pics/16to8.dat` | `R_Upload32` (`rm_image.c`), RGB565 with a dither | differs by the sources, not changed (item 6); the captures do not show it apart from the filter's own speckle |
| Textures with alpha | asked for as 4 components (`gl_image.c:42`); the format is the MiniGL's choice | ARGB4444 with a dither | unclear |
| Dither at upload | id's renderer has none | 4 x 4 | differs for opaque textures, not changed (item 6); unclear with alpha |
| Texture size | at most 256, each side a power of two, rounded down (`gl_round_down 1`, `gl_image.c:970`): the banner's 260 x 195 becomes 256 x 128 | `mtl_retro_side` and `mtl_retro_resample` (`common/mtl_retro_tex.h`), id's rounding and its four texels, before the intensity as there | matches since item 5; a side over 512 is of a replacement, which the boards never had |
| Filter and mip level | `GL_LINEAR_MIPMAP_NEAREST` by default (`gl_rmain.c:1015`); Glide opens with an LOD bias of 0 | `common/mtl_retro_tex.h`, the same name, no anisotropy | matches; unclear for the LOD bias and LOD dither the MiniGL sets |
| Mip levels | 2 x 2 averages, then each level to the palette | made by the GPU from the quantized level 0, not quantized | differs, not changed (item 6) |
| Lightmap | 3 components, bilinear (`gl_rsurf.c:1631`, `:1638`) | 8 bits a channel, bilinear | filter matches; format unclear |
| Lightmap pass | Voodoo2: one pass through `GL_SGIS_multitexture` (the HOWTO above, `gl_rsurf.c:1219`); one texture unit: a second pass that multiplies (`gl_rsurf.c:348`), so 565 and dither twice | one pass | matches for Voodoo2 and Voodoo3; differs for Voodoo Graphics, not changed (item 8) |
| Intensity and overbright | `intensity` 2, clamped at upload, lightmap modulates | `gl1_intensity` 2, the same | matches: stock is within 4 of the TNT's 16-bit wall colours |
| Gamma | a table behind the frame buffer, exponent 1/g: Glide's default is 1.7 on Voodoo Graphics (`glide2x/sst1/glide/src/gsst.c:912`), 1.3 on Voodoo2 and Voodoo3 (`glide2x/cvg/init/gamma.c:46`, `glide2x/h3/glide/src/gsst.c`). `ref_gl` asks for 1.6 at `vid_gamma 1` through an environment variable (`gl_rmain.c:1412`); both captures have 1.3 | `r_retro_gamma` 0 none, 1 1/1.15, 2 1/1.3 (default) | matches Voodoo2 and Voodoo3 since item 1; 1 has no source; unclear for Voodoo Graphics |
| `vid_gamma` | not applied to textures on these boards (`gl_image.c:1519`) | in the curve (`mtl_retro_expo`), not in textures, lightmaps and colours | matches since item 7 in the textures; the slider's own scale is this game's, not that of 3dfx's variable |
| Output filter | Glide's 24-bit video set-up turns it on with a threshold for each channel: 8/4/8 on Voodoo Graphics and Voodoo2 (`glide2x/sst1/init/initvg/video.c:605`, `glide2x/cvg/init/video.c:489`), 16/8/16 on Voodoo3. A channel of a neighbour that differs by more is replaced by the pixel's own (Banshee, `vidMaxRgbDelta`). Banshee and Voodoo3: 2 x 2 box or 4 x 1; Glide 3 takes 2 x 2 below 1024 pixels of width (`glide3x/h3/minihwc/minihwc.c:3445`), Glide 2 takes 4 x 1 | `mtl_retro_filter` (`common/mtl_retro_math.h`): `r_retro_filter` 1 (default) 2 x 2 with 16/8/16, 2 4 x 1 with 8/4/8 | matches for the Voodoo3 since item 2; for the Voodoo2 differs from the capture, agrees with the article's text, and its kernel is unclear; unclear for Voodoo Graphics |
| Resolution and scaling | 640 x 480 and up, straight to a monitor | 480 lines, then a bilinear stretch | the stretch has no counterpart, not changed (item 4); unclear how a monitor looked |
| HUD and console | behind the same filter and gamma, so brighter: the red of the health cross is 127/31/4 in both captures and 109/18/0 in the TNT's, which has no table | through the dither, the filter and the curve, at the window's own pixels; the pictures keep their own texels | matches since item 3; the pictures are not stored in 16 bits as a board's were, so that small text stays readable |
| Particles | the MiniGL lists no `GL_EXT_point_parameters`, so triangles with an 8 x 8 texture | round points of ref_metal | differs by the sources, not changed (item 8); not seen in a reference |
| Water and sky | in the references the sky is filtered as the walls are; water is in none | the warp of gl1; `r_water_ripple` read as 0 | sky matches; water unclear |
| Polygon edges | hard steps in both captures | hard steps, with the filter too | matches since item 2 |
| Frame pacing | not studied | the display's | unclear |

## What was changed

In force under `r_presentation 2` alone. The renderer API, the protocol, savegames and the game module are as
they were, and there is no new cvar and no asset.

1. **Gamma 1.3 by default.** `r_retro_gamma`'s default is 2; its three values mean what they meant.
2. **The filter has a board's threshold and is on by default.** `r_retro_filter` 1 is the Voodoo3 and 2 the
   Voodoo2. The plain box, 1 until now, is gone: no board of the sources averages without a threshold, and who
   had set 1 wanted a board's filter and has it. The threshold is compared in the frame buffer's own levels, zeros
   below them (`mtl_retro_tap`): widened to 8 bits two neighbouring levels are 8 or 9 apart, and a threshold of 8
   would leave the dither in at some colours and take it out at others. No source says how a board widens them.
   The Voodoo2's four pixels are the pixel and the three to its right. That is a guess, and the manual says so: the
   Voodoo2's specification has a bit for the filter and its thresholds and no kernel, and the choice follows the
   Banshee's text on its 4 x 1, which stops at the right edge. A filter that averages along a row alone leaves the
   lines the article reports; the capture named Voodoo2 speaks against it.
3. **The 2D layer goes through the pass.** See the next section.
5. **Texture sides and resampling as id's.** `mtl_retro_side`, `mtl_retro_resample`. This replaces the halving.
7. **`vid_gamma` in the curve.** Under Retro the renderer's one gamma table is straight, and the exponent of the
   frame's last pass has the slider.

An archived cvar is saved with its default too, so a configuration of an earlier build has `r_retro_filter 0` and
`r_retro_gamma 0` in it, and keeps the old look until `reset r_retro_filter` and `reset r_retro_gamma`. The two
cases, a value left alone and a 0 that was chosen, cannot be told apart in the file, so nothing converts them.

## The 2D layer

**What is drawn, and where.** All of it goes through the renderer API's 2D calls into the same target as the view, in
the order of the client: the view, the screen's flash, then the cross-hair, the status bar, centre prints, the net
graph, then the console, the menu with its dimming, and the loading picture. Between frames, a video is one 2D picture
over the whole window. The player model of the set-up menu is a small 3D view drawn over the menu.

**How it is done.** A Retro frame is drawn into a target of its own (`retro_frame`, `rmb_encode.m`).

- A view is finished at its end as before, at its own size: quantized with the dither, through the filter. It has no
  curve any more, and its pixels are marked with an alpha of 0. Whatever the 2D layer draws over a pixel leaves an
  alpha above 0.
- The frame's last pass (`rm_fragment_retro_end`) reads that target and writes the one that is shown. A marked pixel
  keeps its bytes. Any other is quantized with the dither of its place in the window and goes through the filter. Then
  the curve, with `vid_gamma` in it, is over all of them.
- That is one render pass more in a frame, whatever the 2D layer draws, and one target of the window's size.

**What follows from it.**

- The brightness does not jump: view, console and menu have one curve, and the view beside an open console or video
  menu is the same bytes as with both closed (measured below). A dimmed view is a mix of the finished view and black,
  dithered again.
- `vid_gamma` acts once. The 2D pictures are uploaded with the straight table too.
- Menus and videos are treated as the status bar, because a board had one frame buffer. To leave the menus out would
  give two brightnesses side by side on one screen.
- `r_2d_brightness` acts on the 2D layer before the dither, with the value it had.
- In a window of more than 480 lines the view is stretched before the curve and no longer after it. That changes
  the accepted picture by a level or two (measured below).
- The stretch reads nothing from outside the view (`rm_gb_view_limits`, the clamp in `rm_fragment_blit`). With
  `viewsize` below 100 it used to mix the clear colour into the outermost one or two pixels of the view, before this card
  too: a dark edge, with `r_clear 1` a magenta one. Under Retro those pixels had no mark either, so the last pass took
  them for the 2D layer's and put them through the dither and the filter again. An edge of the view that is the window's
  own has no limit, so a view as large as the window is stretched as before. The limit asks for no look: it is there
  too where `r_rt_gbuffer_scale` is below 1 or a MetalFX scaler fails, and no ordinary stock picture goes through it.
- A screen shot has the finished picture.
- If the last pass cannot be made, for want of its pipeline or of its target, there is still a picture, but not
  Retro's: the view has its 16-bit colours and its filter, the 2D layer has neither, and nothing has the curve or
  `vid_gamma`. So the picture is darker and the brightness slider does nothing. The pipeline that fails and the first
  target that fails each have a line in the log, and a pin run whose log has one of the two is refused.

**Measured** on a virtual Mac, a new game on `base1`, paused, `vid_gamma 1`, the build of `894b918e2` against that of
`2f2dca813`: pixels that differ, with the largest and the mean difference of a channel. The console's clock, its cursor
and a few sparks in the view differ from run to run and are in the numbers.

| What is on the screen | 640 x 480 | 1280 x 960 | 2560 x 1440 |
| --- | --- | --- | --- |
| the view and the status bar | 4,530 (88, 0.33) | 890,285 (79, 1.15) | 2,158,605 (56, 1.04) |
| the console, half open | 157,822 (182, 8.90) | 1,047,612 (185, 9.23) | 2,882,896 (169, 9.18) |
| the main menu | 301,508 (42, 5.38) | 1,207,183 (106, 5.39) | 3,598,707 (93, 5.91) |
| the video menu | 17,860 (164, 1.32) | 500,048 (164, 1.71) | 1,311,834 (189, 2.04) |
| the player set-up menu | 278,692 (206, 3.96) | 1,123,989 (201, 4.71) | 3,256,214 (229, 4.86) |

- **The view alone**, the right 40 % of the frame above the status bar: at 640 x 480 the same bytes as before. Above 480
  lines it differs by the place of the stretch: at 1280 x 960 63.4 % of its values are the same, 32.3 % one level and
  4.3 % two levels away, 9 at the most; at 2560 x 1440 71.7 %, 26.0 % and 2.2 %, 5 at the most.
- **No jump.** With the new build, in the right 40 % of the frame: the view under an open console and the view beside
  the open video menu, each against the same part with both closed. 0 pixels differ at each of the three sizes. The same
  with the build of `666bf8af0`, above the status bar: 0 of 43,008, 172,032 and 516,096 pixels below the console, 0 of
  104,448, 417,792 and 1,253,376 beside the menu.
- **The edge of a small view**, `viewsize` 80, by the mean red of its outermost column over the middle half of its height,
  then that of the next column, in the builds of `56e2a7443`, `ccceaf63b` and `666bf8af0`:

  | | 1280 x 960, `r_clear 0` | `r_clear 1` | 2560 x 1440, `r_clear 0` | `r_clear 1` |
  | --- | --- | --- | --- | --- |
  | `56e2a7443` | 20 / 29 | 84 / 29 | 23 / 34 | 107 / 34 |
  | `ccceaf63b` | 26 / 29 | 98 / 29 | 30 / 34 | 122 / 34 |
  | `666bf8af0` | 27 / 29 | 27 / 29 | 34 / 34 | 34 / 34 |

  With `666bf8af0` `r_clear` 0 and 1 give the same bytes in the whole view at both sizes. Looked at too: the magenta line
  is gone, and the border round the view is as it was. Two such shots, which are taken with no fixed seed, can differ by the
  blinking "F1" help icon: at 2560 x 1440 those of the last two builds differ by its square of 94 x 94, 8,836 pixels, at
  `viewsize` 100, and at 80 by the 4,794 of them that lie in the view.
- **The red of the health cross** at 1280 x 960 is 127/39/16, before 103/23/7; both captures have 127/31/4. With
  `vid_gamma 1.6` it is 165/79/44, before 145/57/28. With `r_retro_filter` 0 and 2 it is 127/39/14 and 128/39/15.
- **A video** (`idlog.cin`, one frame at 640 x 480) and **the main menu with no map loaded** (1280 x 960) had no curve
  and have it now: 304,692 pixels differ with a mean of 19.8, and 1,208,310 with a mean of 9.4.

**Text.** Looked at on screen shots with the game's own scales: at 1280 x 960 the console, the status bar, the main
menu, the video menu and the set-up menu, at 2560 x 1440 the console, the status bar and the video menu. Their text
can be read, and the letters keep their edges. The console at 1280 x 960 can be read with `r_retro_filter` 0 and 2 too.

## The menu

"ray tracing..." has Retro before "off". It writes `r_presentation 2`, says that the renderer restarts as the page is
left, and leaves the player's switches. Its line is "the game as a 3dfx card of 1999 drew it". It asks for no ray
tracing and no scaler, and the menu's rule lists it on each platform (`VidRules_LightListed`). On a device that traces
no rays the whole row was grey; now Retro and "off" can be chosen there, and "effects", "some effects" and "all light"
are "(n/a)" with "this device traces no rays". There the row writes `r_presentation` and none of the five switches, but
for one that a server's line holds: that one gets the player's own on or off back. The
renderer holds four of them at 0 on such a device, as before this card, and `config.cfg` has 0 then. The fifth,
`r_rt_gunshadow`, stays as the player has it. A finger or the mouse goes only one way round, from "effects (n/a)" through
Retro to "off": if "off" wrote the switches, a look at the list would turn that one off. A graphics preset does write its
switches there. With an `r_presentation` of 1 or 3 in `config.cfg`, which such a device runs as stock, Retro and back to
"off" writes 0 and restarts the renderer once for nothing that is seen.

What Retro takes over is grey, "Retro does this itself": the switches of the page "Ray tracing", the scaler and its
scale, the texture filter and the anisotropy. "debug view" and "flat light" are grey with it too: they act on effects
that Retro does not run. HDR says "Retro is a 16-bit SDR look". `r_pixel_dlights`, `r_particle_fade` and
`r_water_ripple`, which Retro reads as 0, have no row. By reading, these act under Retro and stay live: the color space,
vertical sync, brightness, field of view, interface size, fine textures, fine models, color intensity, overbrights,
minimum light and color light. "showing A" and "B is the default" stay live too, but change nothing that is seen under
Retro: by reading, what B holds is of ray tracing, MetalFX and HDR, and none of the three runs there.

Looked at in the game: a test build of `84e474d6d` with `-DYQ2_INPUT_PROBE`, a window of 1280 x 960, `base1`, keys by
`in_probe`, on a virtual Mac without ray tracing. Retro was chosen with one step from "off", and after `quit` `config.cfg`
had `r_presentation` 2. "HDR..." was grey with "Retro is a 16-bit SDR look"; the scaler, the texture filter
and the anisotropy with "Retro does this itself"; "debug view" and "flat light" with "this device traces no rays", the
nearer reason there.

A server's `r_presentation` that comes after the player chose Retro, while the page is open, is undone as the page is
left: the player's choice is in force again, and it is what is saved. One that comes after that, in the same frame too,
stands as at any other time, with the player's choice under it ([FIX572](FIX572.md)). Over "all light" a server's value
stands.

- **Presets.** None has Retro, so the page reads Custom with it. A preset ends Retro with one restart and keeps it as
  the player's own; "go back to" brings it back. Retro chosen over a preset reads Custom, and "go back to" is the preset.
- **Saved sets and the comparison of A and B** have no line for the look: they leave Retro on, and a set saved under
  Retro loads under another look.
- **"measure speed"** draws its own look, with a restart before and after it, as it does under "all light".

## What was not changed

4. **The stretch to a large window** stays bilinear: no reference says what is right.
6. **Opaque textures** stay RGB565 with a dither and not indices into the palette: the captures do not show the
   difference, and it needs the mip levels made on the CPU.
8. **Blends and Voodoo Graphics' second pass at 16 bits, particles as triangles**: the largest change for the least
   that is seen, and no reference shows it.

## Tests

- `tests/metal/rm_rtgate_test.c`: for both boards and each channel, the threshold at the pairs of 5- or 6-bit
  levels, so one level below it, at it and one above; the three neighbours' places; an edge that stays; the
  Voodoo2's row without its dither; the exponent with `vid_gamma`.
- `tests/metal/rm_retro_tex_test.c`: the sides from 1 to 4096 against id's loop, and the resampling at ten sizes, with
  and without the rounding down, against the four texels that id's code reads.
- `tests/unit/test_rm_image.c`: what reaches the upload of a skin, a wall and a 2D picture at `vid_gamma 1.6`, in stock
  and under Retro; the resampling before the intensity; ARGB4444 for an image with one texel that has alpha.
- `tests/check-ref-metal.sh`: the shader's lines that place the taps and pass each channel its threshold, those of
  the frame's last pass, and the renderer's lines that give each pass its board, the last one its exponent and the two
  cvars their defaults, with a mutant for each row of the table there: `rmb_gbuf_set_retro`, `rmb_retro_pass` and
  `rmb_retro_pass_view` are among them (AR-1 of the architecture review), and so are the size that the frame's own target
  is made anew for and what a frame that never reached its last pass leaves.
- `tests/metal/rmb_retro_probe.m`, run there on the GPU with no window: a 2D layer alone, a view alone, both, a stock
  frame after a Retro one, and a read inside a frame, for no filter and both boards, with display sync on and off, at
  three sizes of the frame one after the other, byte for byte against `common/mtl_retro_math.h` on the CPU. A dimmed view
  is compared without the last pass's filter and curve, to within one level. With the Voodoo3's filter alone: a view kept
  for a menu and shown twice, a frame split by a texture that is uploaded again, and a renderer that ends in a Retro frame
  and starts again.
- The same program, for the edge of a stretched view: `viewsize` 80, 70 and 80 at stretches of 2, 3.7 and 4.5, over black
  and over the magenta of `r_clear 1`, stock and Retro with no filter and both boards. A view of one colour has that
  colour in each pixel, under Retro each has the mark, and the border stays as the 2D layer drew it.
- Five mutants of the program's subjects: no exponent, a read without the last pass, a view quantized twice, a view
  filtered twice, and a stretch without the clamp.
- `tests/metal/rm_gbuf_test.c`: the limits of the stretch for each `viewsize` from 40 to 100 at three window sizes, at 480
  lines and at three fractions of the window: no pixel's sample takes a 256th of a texel from outside the view.
- `tests/unit/test_vidrules.c`, `tests/unit/test_rtpreset.c`, `tests/menu/videomenu_test.c`: the menu's rules and the
  row by key, the rows that are grey under it, the presets, "go back to" and the saved sets with Retro, with and without
  ray tracing. `rtpreset_sets_leave_retro_as_it_is` is a guard: no code of this card made it green. On each of the four
  platforms, with ray tracing and without, the row is stepped to Retro and `r_presentation` is 2.
- `tests/unit/test_gfx_saved.c`: what `config.cfg` has after Retro was chosen, over a preset that waits and under a
  server's line; the player's switches after a renderer that did not start with Retro; "reset ray tracing" under it; and
  that a server's switches or its `r_presentation` 1, 2 or 3 are never saved by a look at the page or a step of the row,
  with ray tracing and without.

## Pins

The pin scenarios were recorded seeded at 640 x 480 by a build of `13d7c2a62` and by one of `c220c481d`
on this Mac, which traces no rays and has no temporal MetalFX scaler, and compared byte for byte and with
`framediff` at a threshold of 0.

- 19 of the 76 scenarios record on this Mac and ask for no Retro: `cinematic`, `dlights`, `dlights-lmcubic`, `hdr`,
  `hud2d`, `hud2d-scale8`, `hud2d-sharp`, `iq-mask-depth`, `iq-mask-mat`, `iq-mask-region`, `models`, `particles`,
  `particles-cap`, `skywater`, `world`, `world-fullbright`, `world-lmcubic`, `world-metalfx1` and `world-scale8`.
  The frames are the same bytes: `score=0 max=0 bad=0`.
- `retro` is the same bytes too: it has the filter and the curve off, `vid_gamma` at 1 and no models, and no
  wall in its frames changed its size. `retro-filter` differs in 23 of 23 frames, as it should (`max=142`).
- Step 3, the build of `894b918e2` against that of `8cd57bb80`, by the same method: the 19 scenarios are the same bytes
  again, 23 frames each and 3 of `cinematic`. `retro` and `retro-filter`, at 640 x 480, and `retro-filter`, at
  1280 x 960, differ in each frame, and only in the status bar at the bottom (largest difference 8, 18 and 23): with no
  curve the view is the same bytes as before at both sizes.
- New are `retro-gamma` (the default look with `vid_gamma 1.4`, to be recorded at 640 x 480 and in a taller window),
  `retro-voodoo2` (the other filter and the other curve) and `retro-hud2d` (status bar, cross-hair and console text).
  Each records on this Mac at 640 x 480 and 1280 x 960. What `retro-voodoo2` shows is told in the scenarios' README and
  no longer in the comment of the `.cfg`, of which the id of a pin is made: the pins of it recorded for this page have
  another id than new ones, and are reached with `--ref-id`.
- `retro-gamma` goes red when the last pass loses the exponent, and when it loses `vid_gamma` alone: two builds with one
  such line changed differ from the right one in 23 of 23 frames, at 640 x 480 and at 1280 x 960.
- With the removal of the search for settings merged in ([TASK410](TASK410.md), build of `2f2dca813`), the 19 scenarios
  are the same bytes as those of `894b918e2`, and the five Retro scenarios the same as those of `8cd57bb80`.
- The build of `84e474d6d`, after the repairs of the reviews, records `world`, `hud2d`, `models`, `skywater` and the five
  Retro scenarios as the same bytes as that of `2f2dca813`, 23 frames each at 640 x 480.
- **The whole card against the code before it**: the 19 scenarios were recorded again with the build of `56e2a7443`, the
  commit that this branch last took in, and with that of `666bf8af0`: the same bytes, 23 frames each and 3 of `cinematic`.
- The limit of the stretch changes nothing at `viewsize` 100: the five Retro scenarios are the same bytes with the build of
  `666bf8af0` as with that of `ccceaf63b`, 23 frames each at 640 x 480, at 1280 x 960 and at 2560 x 1440.
- The other 55 are refused by both builds: this Mac lacks ray tracing or the temporal scaler, and the data here has
  no MD5 models. The 1021 frames that those runs left, with the missing feature read as off, are the same bytes as
  well. **Not shown here: `r_presentation` 1 and 3 on a device that traces rays.** By reading, their code reads the
  same gamma table as before.

## Frames

In the card's artifacts folder, `step2/`, made from the owner's data and with no third-party picture: the courtyard,
an explosion under the sky (frame 618 of `demo1.dm2`) and water (frame 18 of the generated `water.dm2`), as stock,
Retro before, and Retro with both boards, at 640 x 480 and 1280 x 960, and four sheets.

`step3/` has six pictures for the owner, before above and after below, at 1280 x 960 and 2560 x 1440: the status bar, the
open console, and the video menu with Retro chosen. They are the frames of the table above. `step4/` has one, the lower
left corner of a view of `viewsize` 80 with `r_clear` 0 and 1, before and after the limit of the stretch.

## What only the owner can settle

- Which board Retro is: Voodoo2 and Voodoo3 are documented here by pictures, Voodoo Graphics by its source only.
- What `r_retro_filter 2` should be, since the two sources on the Voodoo2 disagree. The article says its filter leaves
  horizontal lines in many screenshots; the only picture named Voodoo2 shows none where it was measured. Ours leaves
  them, so it agrees with the article and not with the picture. The picture may hold another filter: the article names
  one program for its captures, which redoes the filter in software with a DLL made for the Voodoo3's. That is not
  shown.
- How the 480 lines are enlarged (item 4).
- Five smaller traits that "The traits" marks unclear, each with what Retro does now: the format of textures with alpha
  (ARGB4444), the dither at their upload (4 x 4), the LOD bias and LOD dither that the MiniGL sets (none), the format of
  the lightmap (8 bits a channel), and frame pacing (the display's). The owner was not asked about them one by one: the
  look was accepted as a whole, with these in it.
- Captures, if a board is at hand. Each settles one unclear trait: Quake II on a Voodoo Graphics from its VGA output
  at 640 x 480, `base1` at the courtyard (gamma, filter kernel, two passes); any board's VGA output beside a
  frame buffer grab of the same moment (filter kernel, what a monitor showed); a plain grey ramp in Glide
  read back from the frame buffer (the dither matrix and rounding); an explosion and water on a Voodoo2.

## What is left

The cost of the filter being on by default is that of two passes in place of one ([TASK201](TASK201.md) has both
measured on the plain box); the three comparisons a channel are not timed, nor is the pass at the end of the frame.
`MTL_RETRO_TIME` prints both. No device has shown Retro with the 2D layer in it: the runs here are of a virtual Mac.
