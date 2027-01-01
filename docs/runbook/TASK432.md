# TASK432: a wall's detail up close, tried on one texture

`r_detail 1` gives the wall texture `e1u1/metal2_1` bare metal with fine
scratches, crusted rust, round rivets and clean seams near the eye, with bumps
that take the light. This is the trial: the strengths are settings
(`doc/040_cvarlist.md`), to be tuned before other walls follow. It is off by
default.

## How it is made

- `rm_detail.c` makes two pictures, rust and the plate under it, 512x512, that
  tile: the colour's change, two slopes and the height. The bytes of the first
  three have a mean of exactly 128, so the smaller mips go to "no change". They
  take about 25 ms, once, at the first view with `r_detail 1`.
- A third picture, 512x1024, is the wall's own and made when the texture loads,
  whatever `r_detail` is (about 55 ms and 2.7 MB for this one wall). It says
  where the wall is rust, by the colour of its own picture with a frayed border,
  and has the slopes of that border, of the rivets and of the seam, and what the
  colour is multiplied by there.
- The rivets are a table in `rm_detail.c`, beside the texture's row: their
  middles in the wall's texels. The first version read all shapes from the light
  and dark of the wall's picture (Sobel). They were so low that the pits and the
  crust on top of them hid the painted rivets; the paint is two texels, and no
  slope read from it is a round head. So a wall that is added needs its row: its
  size, and its rivets if it has any.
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
  and of the light, which nothing else reads there. The trace's
  second version, `rm_rtdir_trace_detail` (`rm_rtdir_detail.metal`), takes each
  light and the sun times the same ratio. The sky's light and the bounce stay as
  on a flat wall. The stock trace is compiled apart and is the code it was.

## The shine (TASK430, first trial)

`r_detail_shine` makes the bare metal of the same wall shine. How polished a
place is comes from the third picture (rust or metal) and the plate's stains.

- *Enhanced*: a highlight for the lightmap's light, from the side it is taken to
  come from, and one for each moving light. The view moves them.
- *Ray traced*: a highlight for each light the trace lets through and for the
  sun, and one mirror ray from the bump, spread by the roughness. At its end it
  takes the lightmap times the face's mean colour, a lamp's own light, or the
  sky's colour. Models are not in the mirror. The polish goes with the tilt, one
  bit in each of the two alphas, so the tilt has 7 bits.

As its texels get smaller than the pixels, metal and rust first get one dull
shine, and that then fades to the stock picture: bright metal beside dark rust
was a pattern of spots. What is mirrored is held to 0.4 of full light, and the
shine is made to fit under the limit as a whole. Cut channel by channel, the red
sky of base1 had turned yellow, which is green on blue-grey steel.

The highlight multiplies the wall's own colour, as metal does, so it needs no
attachment of its own. Without HDR the light stops at 1, and so does it.

## The face's own direction

The normal attachment is not touched. Ray starts, the denoisers' edge tests, the
accumulation, the reduced sizes and MetalFX's denoiser all read the flat face
from it, so none of them can take a bump for an edge. No attachment was added.

In *Ray traced* the bumps are in the traced light, so its accumulation and its
filter see them: the filter softens them in the first frames of a new place.

## Not measured yet

The pictures, the speed and the flicker over demo1: the ticket has them open.
