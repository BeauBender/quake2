# TASK447: a low sun, and shadows that grow soft

Card #1846. Two settings of the Metal renderer, both off by default, in no preset and not saved:
`r_rt_sun_low` and `r_rt_sun_soft` ([the list of settings](../../doc/040_cvarlist.md)). The values proposed for
*Ray traced* are `r_rt_sun_low 1` and `r_rt_sun_soft 3`. The owner has not judged the look yet.

## The low sun

- A row of `scripts/rt/sun-angles.txt` may end in `low`. With `r_rt_sun_low 1` it counts in place of the map's other row
  or of `r_rt_sun_angles`; with `0` it is not read. So the table could get its rows without changing a picture.
- Five maps have one: `base1`, `base2`, `base3`, `ware1` and `ware2`. In `bunk1` 0.6 % of the faces are sky and in `train`
  none, so they have no sun and no row.
- All five are `22 250`. The sky box of the first two units shows a white, bright sun, and that is where it stands:
  measured in the pictures of the sky at a pitch of 22 to 23 and a yaw of 250. The sun of before (`55 45`, `60 135` in
  `base1`) came from nearly the opposite side, so the shadows ran toward the sun that the player sees.
- The rows count for the sun of *Ray traced*, for the sun of *Enhanced* (`r_rt_sun`) and for the shafts of `r_rt_air`.

## The soft edge

- `r_rt_sun_soft` is the width of the sun in degrees across. Three degrees make an edge of half a unit 10 units behind the thing
  that throws the shadow, and of 26 units after 500.
- `rm_rtdir_sun_seen` in `rm_rtdir.metal` traces four rays to points of the sun's disc where there was one to its middle. The disc is cut
  into four rings of one area with a ray in each, turned by the noise tile of the sky ray, half a tile away from it, and by the frame.
- One ray a pixel was tried first and left grain in the edge at 1:1: the accumulation keeps about ten frames. Four do not.
- So a pixel that faces the sun traces three rays more. What that costs is not measured here; that is #1805.
- With a width of 0 the one ray has the bits that it had.
- Three was chosen from 2, 3 and 5: at 5 the long shadows of `base1`'s yard lose their shape.

## Where the sunlight falls

The share of the view that the sun reaches, from rays through the map, before and with the low row:

| Place | `setviewpos`, yaw | before | low | on the same faces |
|---|---|---|---|---|
| `base1`, the pit from above | -260 1424 -103, 315 | 28 % | 29 % | 4 % |
| `base1`, the west platform | -1248 154 17, 0 | 60 % | 58 % | 58 % |
| `base1`, the yard with the crates | -360 696 -47, 45 | 41 % | 24 % | 6 % |
| `base2`, over the sea | -48 632 345, 315 | 25 % | 25 % | 0 % |
| `base2`, the roof | 856 580 217, 180 | 26 % | 21 % | 0 % |

These five views still get sunlight. **Only in the second does it fall on the same faces**: the sun has changed sides, so elsewhere
the lit wall is now the one that faces the sun in the sky.

Lost: the two yards of `base3` (1818 184 -279, 180 and 1432 270 -455, 270) had sun on 26 and 34 % of the view and have none now.
Their walls shut out everything from that side at any low angle. A row `20 30` would keep a fifth of the first, and was looked at; it puts the sun where the sky
shows none and takes the flat light from `base3`'s halls.

## What differs in the pictures

Made in a window, *Ray traced*, with the other new effects on (`r_rt_air`, `r_rt_live`, `r_rt_adapt`, `r_detail`, `r_bloom 0.6`) and once
without them, and looked at. They stay outside the repository.

- **`base1`, the yard**: the wall with the gratings was evenly dim. It now has a large slanting shadow and a lit part, and the
  floor is in shade.
- **`base2`, over the sea**: small. The sides of the tower that face the bright sky are lit, and no longer those that turn from it.
- **`base3`, the hall** (-358 -856 -279, 90): a patch of sun high on the far wall. The rest is as it was.
- **`ware1`, the rock wall** (-2504 -8 25, 90): a red band of light with a soft edge over the rock, which was evenly grey-brown.
- **`ware2`, the gallery** (1312 -736 153, 90): the largest change. It had no sun; a flat beam now crosses the floor and the wall, with long shadows.
- **The edge**, `base1` (-24 954 -103, 90): the shadow of a ledge is sharp, the shadow of the far roof on the same wall is soft.
- With the other effects off the same is there, and the sun is a little weaker. Its colour and strength are TASK446's.
- ***Enhanced***: the change is small. In `base1`'s yard one wall turns a little redder, in `base2` nothing is seen, in `ware2` the beam is there and very dark. The
  sunlight of this look is a share of the lightmap's light.

## In motion

Ten frames in a row standing, turning at 60 degrees a second and walking sideways, in `base1`, `base2` and `ware2`, with `r_rt_denoiser 1` and `2` (the latter at
half of the width), each with the hard and the soft edge. The table has how much a pixel blinks (steps there and back, mean of the view, in levels of 255):

| Place, denoiser | still, hard / soft | turn, hard / soft | walk, hard / soft |
|---|---|---|---|
| `base2` roof, 1 | 0.028 / 0.022 | 3.77 / 4.02 | 0.44 / 0.08 |
| `base2` roof, 2 | 0.021 / 0.021 | 3.90 / 3.92 | 0.14 / 0.47 |
| `ware2` gallery, 1 | 0.021 / 0.023 | 2.69 / 2.61 | 0.12 / 0.13 |
| `ware2` gallery, 2 | 0.023 / 0.021 | 2.49 / 2.70 | 1.04 / 0.62 |
| `base1` pit, 1 | 0.024 / 0.024 | 2.88 / 2.85 | 2.08 / 2.04 |
| `base1` pit, 2 | 0.022 / 0.022 | 2.80 / 2.68 | 2.00 / 2.15 |

Standing, the soft edge blinks no more than the hard one. The figures of the turn and the walk are mostly the texture that moves, and the two runs do not stand at the same spot to the pixel, so
there the pictures count: no trail was seen behind an edge. With `r_rt_denoiser 2` at half of the width a few dark dots show in the tip of the beam in `ware2` in the first
frames of a turn and are gone six frames later.

## Off is off

Every frame of `demo1` (`base2`), 640x360, by its sum, against a build of the commit before:

- *Stock*, *Enhanced*, *Retro* and *Ray traced* with both settings at `0`: the first 688 of 689 frames are the same bytes in each.
- *Stock* and *Retro* with `r_rt_sun_low 1` and `r_rt_sun_soft 3`: the same.
- A map without a row: every frame of `demo2` (`waste2`, 618 frames) in *Enhanced* and in *Ray traced* with `r_rt_sun_low 1` and with `0`: the same, but the
  last one.
- The last frame, drawn as the demo ends, is not the same from one run to the next: the build of before gives two different ones by itself. They differ in about 35 pixels.

## The tests

- `test_sun_width` in `tests/metal/rm_rtdir_test.c`: the rays lie evenly over the disc and never outside, each in its own ring; the bits at a width of 0; the edge's
  width over the distance; the setting's limits. The kernel's text is held too.
- `test_low` in `tests/metal/rm_rtsun_test.c` and `tests/metal/rm_rtsunscene_test.c`: the table's word, which row counts, and that a map without one stays.
- Their mutants are in `tests/check-ref-metal.sh`.

## Left as it is

- The shafts of `r_rt_air` and the returned light of `r_rt_live` still ask for the middle of the sun, so a shaft's side is as sharp as before.
- Units 3 to 9 have no low row. Their skies show a sun at nearly the same place.
- Nobody has judged a turn on a display at full speed; the frames were looked at one by one.
