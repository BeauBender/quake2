# TASK432: a wall's detail up close, tried on one texture

`r_detail 1` gives the wall texture `e1u1/metal2_1` bare metal with fine
scratches, crusted rust, round rivets and clean seams near the eye, with bumps
that take the light. This is the trial: the strengths are settings
(`doc/040_cvarlist.md`), to be tuned before other walls follow. It is off by
default.

## How it is made

- `rm_detail.c` makes two pictures, rust and the plate under it, 512x512, that
  tile: the colour's change, two slopes and the height. The bytes of the first
  three have a mean of exactly 128, so the smaller mips go to "no change".
- Two more pictures are the wall's own: its picture without rivets and seams
  (128x256), and how rusty each place is, by that picture's colour with a frayed
  border (512x1024).
- All four are made at the first view of a level that has the wall, with
  `r_detail 1`. Before that the image keeps a copy of its picture to make them
  from. So the setting can be switched in the level.
- The rivets are a table in `rm_detail.c`, beside the texture's row: their
  middles in the wall's texels. The shader draws them, and the seams, near the
  eye; far away the wall's own painted ones come back. A wall that is added needs
  its row: its size, its rivets, and a place without any.
- The same picture, read about five times larger, makes the detail stronger and
  weaker from place to place, so that its repeat each 64 units shows less.
- A detail texel smaller than a pixel fades, and is gone at a quarter of a pixel.

## Which picture gets it

The rivets, the seams and the place for the plain picture are in a table, for one
picture. Over another picture of that name they would be wrong, so a wall has
detail only when

- the `.wal` that the game finds under that name is the original game's, by its
  size and checksum (the rule of [FIX577](FIX577.md)), and
- what is drawn is that picture or was made from it: averaged to 64x128 it
  differs from the `.wal` by no more than 5 of 255 in the mean.

The second line is for `r_retexturing`, which takes a `.tga`, `.png` or `.jpg` of
the same name in its place. What `upscale_textures` writes passes, a mod's own
picture does not. Of the game's 667 other textures that are large enough, the one
with the nearest different colours is 7.5 of 255 away; three hold the same
picture under another name, or nearly. The original game, the mission pack
*Ground Zero* and the re-release have the same file. The free demo's was not at
hand; if it is another one, the wall is drawn as ever there.

With `developer 1` the console names a picture of that name that was refused.

## Each panel its own

A panel is one repeat of the wall's picture, and its edges are its seams. Its
number is a hash of which repeat it is, the face's direction and, on a wall along
an axis, where that stands. From it come:

- which part of the plain picture it shows, and whether mirrored;
- its share of rust, from nearly clean to mostly rust;
- how light and how warm it is, and slow changes over it;
- streaks down from the upper seam and from some rivets, a dent, a deep scratch;
- for each rivet its height, size, lean and place, and whether it is rusted over,
  worn bright or gone.

The part of the picture, the share of rust, the lightness and the streaks do not
fade with distance: they break the repeat of a long wall. The rest fades with the
size of a texel on the screen.

## Where the light comes from

The raster of the G-buffer does the work, in pipelines of its own
(`rm_gb_detail` in `rm_gbuf.metal`), made when `r_detail` is first on. The looks
that have it are those of the bloom (`R_BloomLook`): *Enhanced*, *Ray traced*, and
`r_presentation 0` with a ray-traced layer, which is how the graphics presets
write *Enhanced*. A level without the wall is drawn by the stock pipelines and
the stock trace.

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
place is comes from its rust and the plate's stains.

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
