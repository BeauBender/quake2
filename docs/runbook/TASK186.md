# What a 3dfx picture of Quake II looks like, and what Retro took from it (TASK186)

Card: TASK186 (#533), row PM4 of [the plan](../plans/presentation-modes.md), sections 5 and 6. Step 1 gathered
the references and compared trait by trait; step 2 changed the Retro pass and its textures. The Retro menu item
stays greyed until the owner accepts the look.

## The answer in short

- The boards showed Quake II through a gamma table of 1.3 behind the frame buffer. `r_retro_gamma` now has that
  curve by default, and a wall of `base1` has the colour of the Voodoo3 capture to within 2 of 255.
- The boards' output filter leaves a neighbour out where it differs by more than a threshold. Retro's does so now,
  with the values of the Voodoo3 (the default) or of the Voodoo2. The first removes the dither and keeps the edges.
  The second leaves horizontal lines, which an article reports of that board and the one capture named Voodoo2 does
  not show.
- Texture sides are powers of two, rounded down and at most 256, as id's renderer uploaded them, and `vid_gamma`
  is in the pass's curve in place of the textures.
- Not changed: the HUD and the console, the stretch to a large window, the 8-bit palette, and 16-bit blends.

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
- In the player set-up menu the pass runs over the box of the model too, so its grey is lighter than in stock
  (more so at a high `vid_gamma`). It did so before with a curve set.

## The traits

Files under `src/client/refresh/metal/` unless a path is given. Glide paths are in the copy named above. "Item"
is a number of the next two sections.

| Trait | The hardware (source) | Retro | Verdict |
| --- | --- | --- | --- |
| Colour depth | 24 bits in the pixel pipeline, 16 bits (565) in the frame buffer (SST-1, "Color Dithering Operations") | `rm_retro_quant` (`rm_shaders.metal`), RGB565 at the view's end | matches for the 3D view |
| Dither pattern | 4 x 4 ordered on Voodoo Graphics and Voodoo2 (fbzMode bit 11; Glide sets `GR_DITHER_4x4` when it opens). For the Voodoo3, Glide 2 sets 4 x 4 and Glide 3 sets 2 x 2 for the same request (`glide2x/h3/glide/src/gglide.c:1606`, `glide3x/h3/glide3/src/gglide.c:1990`). 3dfx's texture tool holds the 4 x 4 matrix 0 8 2 10, 12 4 14 6, 3 11 1 9, 15 7 13 5 (`swlibs/texus/lib/quantize.c:29`) | `mtl_retro_bayer` (`common/mtl_retro_math.h`), the same matrix | matches in mode; unclear for the frame buffer's own matrix and rounding, which the specifications do not print |
| Banding | with filter and gamma, no dither pattern is seen in the walls and the sky of the Voodoo3 file, and none in those of the Voodoo2 file; the 22-bit article reports horizontal lines of the Voodoo2's filter | the filter is on; `r_retro_filter 0` shows the pattern, 2 leaves horizontal lines | matches for the Voodoo3 since item 2; for the Voodoo2 differs from the capture, agrees with the article's text |
| Where 565 applies | each write to the frame buffer, so blends, the HUD and the console too; blending takes the dither off the stored colour first (fbzMode bit 19, on by default in Glide 2) | once, at the end of the 3D view; blends run at 8 bits; the 2D layer is stock (plan call P6) | differs, not changed (items 3 and 8) |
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
| `vid_gamma` | not applied to textures on these boards (`gl_image.c:1519`) | in the pass's curve (`mtl_retro_expo`), not in textures, lightmaps and colours of the 3D view | matches since item 7 in the textures; the slider's own scale is this game's, not that of 3dfx's variable |
| Output filter | Glide's 24-bit video set-up turns it on with a threshold for each channel: 8/4/8 on Voodoo Graphics and Voodoo2 (`glide2x/sst1/init/initvg/video.c:605`, `glide2x/cvg/init/video.c:489`), 16/8/16 on Voodoo3. A channel of a neighbour that differs by more is replaced by the pixel's own (Banshee, `vidMaxRgbDelta`). Banshee and Voodoo3: 2 x 2 box or 4 x 1; Glide 3 takes 2 x 2 below 1024 pixels of width (`glide3x/h3/minihwc/minihwc.c:3445`), Glide 2 takes 4 x 1 | `mtl_retro_filter` (`common/mtl_retro_math.h`): `r_retro_filter` 1 (default) 2 x 2 with 16/8/16, 2 4 x 1 with 8/4/8 | matches for the Voodoo3 since item 2; for the Voodoo2 differs from the capture, agrees with the article's text, and its kernel is unclear; unclear for Voodoo Graphics |
| Resolution and scaling | 640 x 480 and up, straight to a monitor | 480 lines, then a bilinear stretch | the stretch has no counterpart, not changed (item 4); unclear how a monitor looked |
| HUD and console | behind the same filter and gamma, so brighter | stock | differs, by plan call P6, not changed (item 3) |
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
5. **Texture sides and resampling as id's.** `mtl_retro_side`, `mtl_retro_resample`. This replaces the halving.
7. **`vid_gamma` in the curve.** The renderer has a gamma table for the 2D layer and one for the 3D view, which is
   straight under Retro. In the other presentations the two are the same table.

An archived cvar is saved with its default too, so a configuration of an earlier build has `r_retro_filter 0` and
`r_retro_gamma 0` in it, and keeps the old look until `reset r_retro_filter` and `reset r_retro_gamma`. The two
cases, a value left alone and a 0 that was chosen, cannot be told apart in the file, so nothing converts them.

## What was not changed

3. **The HUD and the console** stay outside the pass: plan call P6 keeps them stock, and reversing it is the owner's.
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
- `tests/check-ref-metal.sh`: the shader's lines that place the taps and pass each channel its threshold, and the
  renderer's lines that give the pass and the 2D layer `vid_gamma` and the two cvars their defaults, with a mutant
  for each row of the table there. No test reads the shader's pixels back; the tables above do that for one view.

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
- The other 55 are refused by both builds: this Mac lacks ray tracing or the temporal scaler, and the data here has
  no MD5 models. The 1021 frames that those runs left, with the missing feature read as off, are the same bytes as
  well. **Not shown here: `r_presentation` 1 and 3 on a device that traces rays.** By reading, their code reads the
  same gamma table as before.

## Frames

In the card's artifacts folder, `step2/`, made from the owner's data and with no third-party picture: the courtyard,
an explosion under the sky (frame 618 of `demo1.dm2`) and water (frame 18 of the generated `water.dm2`), as stock,
Retro before, and Retro with both boards, at 640 x 480 and 1280 x 960, and four sheets.

## What only the owner can settle

- Which board Retro is: Voodoo2 and Voodoo3 are documented here by pictures, Voodoo Graphics by its source only.
- What `r_retro_filter 2` should be, since the two sources on the Voodoo2 disagree. The article says its filter leaves
  horizontal lines in many screenshots; the only picture named Voodoo2 shows none where it was measured. Ours leaves
  them, so it agrees with the article and not with the picture. The picture may hold another filter: the article names
  one program for its captures, which redoes the filter in software with a DLL made for the Voodoo3's. That is not
  shown.
- Whether the HUD and the console belong to the look (item 3), and how the 480 lines are enlarged (item 4).
- Captures, if a board is at hand. Each settles one unclear trait: Quake II on a Voodoo Graphics from its VGA output
  at 640 x 480, `base1` at the courtyard (gamma, filter kernel, two passes); any board's VGA output beside a
  frame buffer grab of the same moment (filter kernel, what a monitor showed); a plain grey ramp in Glide
  read back from the frame buffer (the dither matrix and rounding); an explosion and water on a Voodoo2.
- The verdict on the look, in the tuning harness, after the changes.

## What is left

The owner's verdict in the tuning harness; then the `retro` pins and the menu item. The pin scenarios to come: the
defaults with a `vid_gamma` other than 1, curve 1 of `r_retro_gamma`, and the Voodoo2's filter. No scenario has any
of the three now. The cost of the filter being on by default is that of two passes in place of one
([TASK201](TASK201.md) has both measured on the plain box); the three comparisons a channel are not timed.
