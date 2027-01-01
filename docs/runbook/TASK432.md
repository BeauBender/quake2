# TASK432: a wall's detail up close, tried on one texture

`r_detail 1` gives the wall texture `e1u1/metal2_1` grain, pits and scratches
near the eye, with bumps that take the light. This is the trial: the strengths
are settings (`doc/040_cvarlist.md`), to be tuned before other walls follow.
It is off by default.

## How it is made

- `rm_detail.c` makes one picture of rusted metal, 512x512, that tiles: the
  colour's change, two slopes and the height. The bytes of the first three have
  a mean of exactly 128, so the smaller mips go to "no change". It takes about
  25 ms, once, at the first view with `r_detail 1`.
- The large shapes come from the wall's own picture, softened, then Sobel. They
  are made when the texture loads, whatever `r_detail` is. A finer picture of
  the same wall (`r_retexturing`) has gentler slopes, as its texels are smaller.
- The list of textures is `detail_textures` in `rm_detail.c`.
- The same picture, read about five times larger, makes the detail stronger and
  weaker from place to place, so that its repeat each 64 units shows less.
- A detail texel smaller than a pixel fades, and is gone at a quarter of a pixel.

## Where the light comes from

The raster of the G-buffer does the work, in pipelines of its own
(`rm_gb_detail` in `rm_gbuf.metal`), made when `r_detail` is first on.

- *Enhanced*: the lightmap has no direction. The side to which it gets brighter,
  over one luxel each way, is taken as the light's side, with a slant of at most
  0.8. The moving lights have their own direction. The texel is multiplied by the
  light of the bump over that of the flat wall, between 0.35 and 1.9. Where the
  lightmap is even, the light counts as coming from straight ahead, and a bump
  hardly shows.
- *Ray traced*: the raster packs the bump's tilt into the alpha of the albedo
  and of the light, 8 bits each, which nothing else reads there. The trace's
  second version, `rm_rtdir_trace_detail` (`rm_rtdir_detail.metal`), takes each
  light and the sun times the same ratio. The sky's light and the bounce stay as
  on a flat wall. The stock trace is compiled apart and is the code it was.

## The face's own direction

The normal attachment is not touched. Ray starts, the denoisers' edge tests, the
accumulation, the reduced sizes and MetalFX's denoiser all read the flat face
from it, so none of them can take a bump for an edge. No attachment was added.

In *Ray traced* the bumps are in the traced light, so its accumulation and its
filter see them: the filter softens them in the first frames of a new place.

## Not measured yet

The pictures, the speed and the flicker over demo1: the ticket has them open.
