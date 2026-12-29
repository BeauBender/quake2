# What a 3dfx picture of Quake II looks like, and where Retro differs (TASK186, step 1)

Card: TASK186 (#533), row PM4 of [the plan](../plans/presentation-modes.md), sections 5 and 6. This step
changes no engine code: it holds the references, the trait table and the proposed changes. The Retro menu
item stays greyed until the owner accepts the look.

## The answer in short

- Retro at its defaults is too dark. The boards showed Quake II through a gamma table of 1.3 that lies
  behind the frame buffer. `r_retro_gamma 2` is that curve, and with it a wall of `base1` has the colour of
  the Voodoo3 capture to within 2 of 255. The default is `r_retro_gamma 0`.
- Retro's output filter blurs edges and the boards' filter does not: theirs leaves a neighbour out of the
  average when it differs from the pixel by more than a threshold.
- The boards kept opaque textures as 8-bit indices into one palette of 24-bit colours, with sides that are
  powers of two. Retro dithers them to RGB565 and halves the large ones.

## The references

No picture or video is in this repository (decision 0007). Local copies are in the artifacts folder of the
card, for comparison only.

| Source | Board | Driver | Resolution | How it was captured | Used for |
| --- | --- | --- | --- | --- | --- |
| [Beyond3D, Voodoo3 image quality, page 4](https://www.beyond3d.com/content/articles/62/4) (May 1999), `v3_q2.bmp` in its `q2.zip` | Voodoo3 | not named | 640 x 480 | the article names HyperSnap 3.30 with a DLL made for the Voodoo3 filter: the board's frame buffer, then 3dfx's filter and gamma redone in software | the main reference |
| the same archive, `v2_q2.bmp` | Voodoo2, by its file name; the article does not mention it | not named | 640 x 480 | as above, by its values; the archive's checksum of this file is wrong, so single pixels may be damaged | the second reference |
| the same archive, `tnt_q2_16.bmp`, `tnt_q2_32.bmp` | Riva TNT, for contrast | not named | 640 x 480 | frame buffer grabs | the same place with no gamma table and no filter |
| [Beyond3D, 22-bit follow-up](https://www.beyond3d.com/content/articles/61/) (April 1999) | Voodoo2, Voodoo3 | | | text: the filter is behind the frame buffer; the Voodoo3 has the Voodoo2's filter and a newer one | the output filter |
| [Linux Quake HOWTO, Quake II](https://legacy.redhat.com/pub/redhat/linux/6.2/it/doc/HOWTOS/other-formats/html/Quake-HOWTO-html/Quake-HOWTO-3.html) | Voodoo2 | 3dfx's miniport for Linux | | the text of Quake II's console | the MiniGL's extensions |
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

Retro at commit `13d7c2a62`, on the build VM's GPU, 640 x 480 with one pixel to one pixel and 1280 x 960,
`vid_gamma 1`. The place of the references is the courtyard of `base1` with the two banners: view position
-279 900 -81, angles -22 92, from one savegame, so the frames of the settings show one view. The references look a few
degrees further up, so the numbers compare patches of the same wall and not pixels.

| Mean red/green/blue | Voodoo3 | Voodoo2 | TNT 16-bit | Stock | Retro | Retro, filter 1, gamma 2 |
| --- | --- | --- | --- | --- | --- | --- |
| upper wall | 75/47/11 | 84/49/12 | 55/30/8 | 52/29/5 | 52/28/5 | 75/47/11 |
| lower wall | 57/39/22 | 57/39/22 | 39/25/15 | 37/24/11 | 37/24/11 | 58/41/22 |
| left banner | 115/47/19 | 103/45/18 | 87/31/11 | 95/33/10 | 95/33/10 | 116/50/18 |

| Measure | Voodoo3 | Voodoo2 | Stock | Retro | Retro, filter 1 |
| --- | --- | --- | --- | --- | --- |
| the largest step between two pixels at the banner's top edge, over the step across four | 1.10 | 1.10 | 1.11 | 1.12 | 0.52 |

A filter with the Voodoo3's threshold and gamma 1.3, applied outside the engine to the Retro frame without a
filter, gives 1.09 for that edge, the same step between neighbours in the sky as our box (0.83 across, 0.71
down) and 58/41/22 for the lower wall. So the threshold keeps the edge and still removes the dither.

## The traits

Files under `src/client/refresh/metal/` unless a path is given. Glide paths are in the copy named above.

| Trait | The hardware (source) | Retro | Verdict |
| --- | --- | --- | --- |
| Colour depth | 24 bits in the pixel pipeline, 16 bits (565) in the frame buffer (SST-1, "Color Dithering Operations") | `rm_shaders.metal:540`, RGB565 at the view's end | matches for the 3D view |
| Dither pattern | 4 x 4 ordered on Voodoo Graphics and Voodoo2 (fbzMode bit 11; Glide sets `GR_DITHER_4x4` when it opens). For the Voodoo3, Glide 2 sets 4 x 4 and Glide 3 sets 2 x 2 for the same request (`glide2x/h3/glide/src/gglide.c:1606`, `glide3x/h3/glide3/src/gglide.c:1990`). 3dfx's texture tool holds the 4 x 4 matrix 0 8 2 10, 12 4 14 6, 3 11 1 9, 15 7 13 5 (`swlibs/texus/lib/quantize.c:29`) | `common/mtl_retro_math.h:45`, the same matrix | matches in mode; unclear for the frame buffer's own matrix and rounding, which the specifications do not print |
| Banding | with filter and gamma, no dither pattern is seen in the walls and the sky of the Voodoo3 file, and a little in the sky of the Voodoo2 file | filter 0 shows the pattern | differs at the defaults |
| Where 565 applies | each write to the frame buffer, so blends, the HUD and the console too; blending takes the dither off the stored colour first (fbzMode bit 19, on by default in Glide 2) | once, at the end of the 3D view (`rmb_gbuf.m:1097`, `rm_main.c:1810`); blends run at 8 bits; the 2D layer is stock (plan call P6) | differs |
| Opaque textures | 8-bit indices into one shared palette of 24-bit colours: `gl_ext_palettedtexture` is 1 by default (`gl_rmain.c:1023`), the MiniGL lists the extension (the HOWTO above), and `gl_image.c:933` maps each texel, after the intensity scale and for each mip level, through `pics/16to8.dat` | `rm_image.c:278`, RGB565 with a dither | differs by the sources; the captures do not show it apart from the filter's own speckle |
| Textures with alpha | asked for as 4 components (`gl_image.c:42`); the format is the MiniGL's choice | ARGB4444 with a dither | unclear |
| Dither at upload | id's renderer has none | 4 x 4 | differs for opaque textures; unclear with alpha |
| Texture size | at most 256, each side a power of two, rounded down (`gl_round_down 1`, `gl_image.c:970`): the banner's 260 x 195 becomes 256 x 128 | `common/mtl_retro_tex.h`, `mtl_retro_cap_apply`: 260 x 195 becomes 130 x 98, a side of 176 stays 176 | differs |
| Filter and mip level | `GL_LINEAR_MIPMAP_NEAREST` by default (`gl_rmain.c:1015`); Glide opens with an LOD bias of 0 | `common/mtl_retro_tex.h`, the same name, no anisotropy | matches; unclear for the LOD bias and LOD dither the MiniGL sets |
| Mip levels | 2 x 2 averages, then each level to the palette | made by the GPU from the quantized level 0 (`rmb_resource.m:917`), not quantized | differs |
| Lightmap | 3 components, bilinear (`gl_rsurf.c:1631`, `:1638`) | 8 bits a channel, bilinear (`rmb_resource.m:761`) | filter matches; format unclear |
| Lightmap pass | Voodoo2: one pass through `GL_SGIS_multitexture` (the HOWTO above, `gl_rsurf.c:1219`); one texture unit: a second pass that multiplies (`gl_rsurf.c:348`), so 565 and dither twice | one pass | matches for Voodoo2 and Voodoo3; differs for Voodoo Graphics |
| Intensity and overbright | `intensity` 2, clamped at upload, lightmap modulates | `gl1_intensity` 2, the same | matches: stock is within 4 of the TNT's 16-bit wall colours |
| Gamma | a table behind the frame buffer, exponent 1/g: Glide's default is 1.7 on Voodoo Graphics (`glide2x/sst1/glide/src/gsst.c:912`), 1.3 on Voodoo2 and Voodoo3 (`glide2x/cvg/init/gamma.c:46`, `glide2x/h3/glide/src/gsst.c`). `ref_gl` asks for 1.6 at `vid_gamma 1` through an environment variable (`gl_rmain.c:1412`); both captures have 1.3 | `r_retro_gamma` 0 none (default), 1 1/1.15, 2 1/1.3 (`common/mtl_retro_math.h`, `rm_main.c:460`) | differs at the default, 2 matches Voodoo2 and Voodoo3; 1 has no source; unclear for Voodoo Graphics |
| `vid_gamma` | not applied to textures on these boards (`gl_image.c:1519`) | applied to textures before they are quantized (`rm_image.c:711`) | differs where it is not 1 |
| Output filter | Glide's 24-bit video set-up turns it on with a threshold for each channel: 8/4/8 on Voodoo Graphics and Voodoo2 (`glide2x/sst1/init/initvg/video.c:605`, `glide2x/cvg/init/video.c:489`), 16/8/16 on Voodoo3. A channel of a neighbour that differs by more is replaced by the pixel's own (Banshee, `vidMaxRgbDelta`). Banshee and Voodoo3: 2 x 2 box or 4 x 1; Glide 3 takes 2 x 2 below 1024 pixels of width (`glide3x/h3/minihwc/minihwc.c:3445`), Glide 2 takes 4 x 1 | `r_retro_filter` 0 by default; 1 is a 2 x 2 box with no threshold (`rm_shaders.metal:581`) | differs; unclear for the kernel of Voodoo Graphics and Voodoo2 |
| Resolution and scaling | 640 x 480 and up, straight to a monitor | 480 lines, then a bilinear stretch (`rmb_gbuf.m:1102`, `rm_shaders.metal:616`) | the stretch has no counterpart; unclear how a monitor looked |
| HUD and console | behind the same filter and gamma, so brighter | stock | differs, by plan call P6 |
| Particles | the MiniGL lists no `GL_EXT_point_parameters`, so triangles with an 8 x 8 texture | round points of ref_metal | differs by the sources; not seen in a reference |
| Water and sky | in the references the sky is filtered as the walls are; water is in none | the warp of gl1; `r_water_ripple` read as 0 | sky matches; water unclear |
| Polygon edges | hard steps in both captures | hard steps with the filter off, blurred with it on | differs with the filter on |
| Frame pacing | not studied | the display's | unclear |

## The changes proposed, most visible first

None is made here. Each applies under `r_presentation 2` alone, so `r_presentation 0` stays as it is, and none
touches the renderer API, the protocol, savegames or the game module, or adds an asset (section 6 of the plan).
Costs are estimates of work a pixel, not measurements.

1. **Gamma 1.3 by default.** `rm_main.c:460`: `r_retro_gamma`'s default from 0 to 2. No cost: the curve is in
   the pass. A player's choice already; a value for Voodoo Graphics' 1.7 could replace the 1/1.15.
2. **The filter with its threshold, on by default.** `rm_fragment_retro_box` (`rm_shaders.metal:581`) and one
   function in `common/mtl_retro_math.h` with its host test: a neighbour's channel counts as the pixel's own
   above the threshold. Three comparisons a channel. A choice of board: 2 x 2 with 16/8/16 (Voodoo3), 4 x 1
   with 8/4/8 (Voodoo2, its kernel being unclear).
3. **The HUD and the console through the same gamma and filter.** The pass moves behind the 2D layer, which
   needs the 2D layer at 480 lines too, or the gamma alone on it. This reverses plan call P6, so it is the owner's.
4. **The stretch to a large window.** `rm_shaders.metal:616`: a choice of sharp pixels beside the bilinear
   one. No reference says which is right.
5. **Texture sides as powers of two.** `rm_image.c:260`: id's rounding and resampling in place of the halving.
   Load time only. Skins and the banner get more texels across, and textures with a side such as 176 fewer.
6. **Opaque textures through the palette.** `rm_image.c:278`: each texel through `pics/16to8.dat`, which is in
   the player's own data, in place of RGB565 with a dither, and the mip levels made on the CPU and mapped too
   (`rmb_resource.m:917`). Load time only.
7. **`vid_gamma` left out of the textures under Retro** (`rm_image.c:711`). Only seen where it is not 1; it
   would then have to act on the pass's curve, or the slider does nothing.
8. **Blends and Voodoo Graphics' second pass at 16 bits, particles as triangles.** The largest change for the
   least that is seen; not proposed without a reference that shows it.

## What only the owner can settle

- Which board Retro is: Voodoo2 and Voodoo3 are documented here by pictures, Voodoo Graphics by its source only.
- Whether the HUD and the console belong to the look (item 3), and how the 480 lines are enlarged (item 4).
- Captures, if a board is at hand. Each settles one unclear trait: Quake II on a Voodoo Graphics from its VGA output
  at 640 x 480, `base1` at the courtyard (gamma, filter kernel, two passes); any board's VGA output beside a
  frame buffer grab of the same moment (filter kernel, what a monitor showed); a plain grey ramp in Glide
  read back from the frame buffer (the dither matrix and rounding); an explosion and water on a Voodoo2.
- The verdict on the look, in the tuning harness, after the changes.

## Left for the next step

The changes the owner picks, the `retro` pins and the `r_retro_gamma` 1 and 2 scenario, and the menu item.
