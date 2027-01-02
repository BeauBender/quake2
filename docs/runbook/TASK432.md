# TASK432: a wall's detail up close, tried on one texture

`r_detail 1` gives the wall texture `e1u1/metal2_1` bare metal with fine
scratches, crusted rust, worn rivets and clean seams near the eye, with bumps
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

With `developer 1` the console names a picture of that name that was refused. Run
in the game: a mirrored picture under the name, as a `.wal` and as a `.tga`, was
refused and drawn without detail; the game's own at four times the size, as a
`.png`, got it.

A device without ray tracing draws *Enhanced* and *Ray traced* as *Stock*, and so
without detail (run with the device's answer forced to no).

## Each panel its own

A panel is one repeat of the wall's picture, and its edges are its seams. Its
number is a hash of which repeat it is, the face's direction and, on a wall along
an axis, where that stands. Direction and place are those in the model's own
space, so a door that turns keeps its panels. From the number come:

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
  come from, and one for each moving light. The view moves them. A moving light's
  highlight, like its share of the bumps, does not ask whether something stands
  between the light and the wall: the raster draws it before the rays of
  `r_rt_shadows` are traced, which this look has on. So a rocket behind a pillar
  adds no light to the wall, but its highlight still shows on the bare metal, in
  the light that the wall has anyway (found by reading; no picture shows it).
- *Ray traced*: a highlight for each light the trace lets through and for the
  sun, and one mirror ray from the bump, spread by the roughness. At its end it
  takes the lightmap times the face's mean colour, a lamp's own light, or the
  sky's colour. Models are not in the mirror. The polish goes with the tilt, one
  bit in each of the two alphas, so the tilt has 7 bits.

As its texels get smaller than the pixels, metal and rust first get one dull
shine, and that then fades to none: bright metal beside dark rust was a pattern
of spots. Rust has a faint shine close up as well. It is whole until about 4
detail texels share a pixel (330 units from a wall, looked at straight, in a
picture 1280 wide), and gone at 6.7 (540 units). In *Ray traced* a pixel that has
lost it packs no tilt, by chance for more and more of them on the way: a polish
of 0 alone could not be told from near rust. What is mirrored is held to 0.4 of full light, and the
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

## What was measured

On an M6, 2027-01-01. Nothing was timed; the frame rate is left to #1805.

**Off is the picture of main.** 689 frames of `demo1` at 640x480 in *Stock*,
*Retro*, *Enhanced* and *Ray traced*, with guns, models, lights and particles,
main's engine against this one's, both in the math mode that ships: the same to
the byte in 688 of them. The last frame comes out in one of two ways, about 30
pixels apart ([TASK420](TASK420.md)): main's engine alone gave both in seven runs
of *Stock* and of *Retro* and in two of *Enhanced*. This one gave the same two in
*Stock* and in *Retro*, and one of the same two in *Enhanced*, which it drew once.
The stock trace compiles to the same code as main's.

**The mean colour from 300 units,** ten places before walls of `base1`, 339
panels, by a ray for every 4th pixel each way. The picture's own mean is 34.1,
29.5, 25.5 of 255; the change is given on that, as the walls are darker:

| | red | green | blue |
| --- | --- | --- | --- |
| *Enhanced*, `r_detail_shine 0` | -0.4 | -0.7 | -0.9 |
| *Ray traced*, `r_detail_shine 0` | -0.4 | -0.7 | -1.0 |
| *Enhanced*, as it is by default | +2.1 | +1.7 | +1.3 |
| *Ray traced*, as it is by default | +1.6 | +0.8 | +0.2 |

So the wall itself keeps its colour within 1, and the highlights add to it: in
the picture the wall is 5 to 6 % lighter in *Enhanced* and 1 to 5 % in *Ray traced*.
Without them single panels are between 0.77 and 1.21 times as light as
before, half of them between 0.95 and 1.03; with them up to 1.35 in *Enhanced*
and 1.63 in *Ray traced*. That is the panels' difference that breaks the repeat.

**The mean colour far away,** six places 800 units and more before walls of
`base1`, the wall's pixels from 700 to 1150 units, on less off in 255ths of the
picture, at the defaults. No map has a view of this wall from 3200 units, so the
second pair is the same places in a window of 320x180, where a pixel covers what
it covers from 3200 units at 1280x720:

| | red | green | blue |
| --- | --- | --- | --- |
| *Enhanced*, 1280x720 | +0.35 | +0.16 | +0.05 |
| *Ray traced*, 1280x720 | +0.20 | +0.07 | +0.05 |
| *Enhanced*, 320x180 | +0.14 | -0.02 | +0.02 |
| *Ray traced*, 320x180 | +0.05 | -0.00 | +0.04 |

Before the faint shine faded, the red of *Enhanced* was 2.7 and 2.5 too high there, 7 % of the
wall's light.

**From frame to frame,** the same 689 frames, the mean change between two
neighbours (the score of `framediff`, as in [TASK419](TASK419.md)), and that of
the wall's own pixels in the 74 or 75 pairs where the wall is at least 1 % of
the picture, in 255ths. It was measured before the faint shine faded with the
distance:

| | picture, off | on | wall, off | on |
| --- | --- | --- | --- | --- |
| *Enhanced* | 0.037464 | 0.037493 | 4.37 | 4.53 |
| *Enhanced*, MetalFX from half size | 0.034922 | 0.034938 | 4.21 | 4.29 |
| *Ray traced* | 0.038870 | 0.038863 | 4.88 | 4.84 |
| *Ray traced*, MetalFX from half size | 0.035948 | 0.035947 | 4.57 | 4.56 |

In *Ray traced* it is not larger. In *Enhanced* the wall changes by 2 to 4 % more
as the player walks, since there is more to see on it. In the seven pairs in
which it moves least the difference is 0.01 of 255 or less.

**Memory.** Off: a copy of the one picture, 32 KB (16 times that for a picture of
four times the size). On: four textures with their mips, 5.8 MB. **Load time.**
Off: 0.03 ms to see whose picture it is. On: about 80 ms, once a level, at its
first view (the material's two pictures 21 ms, once a session; the wall's two 48
ms; a run of the same code by itself).

## The pictures

Pairs at 1280x720, off beside on, at 1:1, in `base1`, kept outside the
repository. They are the trial's, which the owner liked: two runs differ as much
with `r_detail 0` as with 1.

| Place | *Enhanced* | *Ray traced* |
| --- | --- | --- |
| close, 40 units | the blur is bare metal with fine upright lines, rust with a clear border, rivets, a seam; a streaky highlight where the lightmap is brightest | the same, lighter and without that one highlight; the plates mirror the room, as soft pale patches |
| at an angle | rust's edges and the rivets catch the light on one side; two rivets are gone and left a hole; the detail ends softly at the third panel | the same under the red sky: metal and rivets take its colour |
| 300 units | the wall everybody knows; panels differ in lightness and rust, one is bluer | the same, a little more |
| from the side, three steps along the wall at 40 units | the streaky highlight goes with the eye, from panel to panel; each panel has its own rust, and a dark one beside a light one meets it at the seam | no such highlight; the panel in shadow is the warmer one, its fine lines and a deep scratch show, and the metal is lighter than the blur was |
| a rocket bursting beside it | rivets and seams turn a bright side to the blast | the same |

**Shot marks** ([TASK427](TASK427.md)) on it, a burst of the machine gun and a
rocket's blast from 40 units: they hold together in both looks. The marks take
the wall's colour under them, so rust, lines and seam go on through them. Three
things for the ticket on the marks: the rivets in a blast stay whole and round;
in *Enhanced* the highlight of the bare metal goes on through the soot; and the
bullets are small dark dents that show less than the wall's own rivets.

## What is left

- #1805: the frame rate.
- The rivets were still a little too even; [TASK429](TASK429.md) gives each its own shape and wear.
- The other walls. `e3u3/metal2_1` and `e2u3/bmetl2_1` are the same picture, and
  `e1u1/metal2_4` nearly.
