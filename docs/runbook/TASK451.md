# TASK451: every wall has its own shine in Ray traced, a trial

`r_material 1` lets each wall of the world take the lamps' light by what it is
made of, in the *Ray traced* look alone. It is a trial: off by default, in no
preset, and `doc/040_cvarlist.md` has the setting. Off, every look draws what it
drew before, to the byte (below).

## How it is made

- **A class for each texture, by its name.** `rm_material.c` has a table of name
  families: a texture belongs to the longest family that its name begins with,
  where the name goes on with no letter (`metal1_1` is of `metal`, `metallic` is
  not). A leading `+0` of an animation is skipped, and the case does not count.
  Ten classes: unknown, bare metal, painted metal, pipe, grate, worn floor,
  concrete, rock, flesh, wood. A name in no family is unknown, and stays dull.

  | class | middle polish | spread | share a stain takes | highlight | its own colour |
  | --- | --- | --- | --- | --- | --- |
  | bare metal | 0.58 | 0.30 | 0.85 | middle | 0.65 |
  | painted metal | 0.32 | 0.22 | 0 | middle | 0 |
  | pipe | 0.60 | 0.28 | 0.60 | narrow | 0.65 |
  | grate | 0.47 | 0.36 | 0.90 | middle | 0.4 |
  | worn floor | 0.45 | 0.40 | 0.70 | wide | 0 |
  | concrete | 0.14 | 0.10 | 0 | wide | 0 |
  | rock, flesh, wood, unknown | 0 | 0 | 0 | none | 0 |

- **A polish for each texel, from the wall's own picture.** The raster
  (`rm_gb_material_px` in `rm_gbuf.metal`) holds the texel, read a little
  blurred, against the same picture blurred over 8 of the wall's units (a
  smaller mip): a lighter texel is worn, an edge or a scratch, and has more
  polish; a darker one is grime and has less. The way from dull to polished has
  a slope at both ends, so a worn place has no outline. The blurred read is only
  for a texel that covers more than a pixel (all of it from two pixels up): a
  smaller one is filtered for its distance already, and a read at a fixed level
  of the picture would flicker there. A coloured texel (rust, moss: the share of
  its strongest channel that its weakest lacks, from 0.2 to 0.45) is a stain and
  loses the class's share of its polish. Paint is coloured itself, so its share is 0. The arithmetic is
  `common/mtl_material_math.h`, for C and the shaders alike.
- **How it reaches the trace.** The wall is level, so nothing of TASK432's tilt
  is needed: the albedo's alpha carries the polish in all 8 bits, and the light's
  alpha one of three codes, 1, 2 or 3 of 255, for the width of the class's
  highlight. TASK432's tilts are the codes 4 to 253, and 0 and 255 mean nothing,
  as before. With 8 bits there is no dither, and so none of the dot pattern that
  the 2 dithered bits of TASK432's polish show at middle distance; that wall's
  own detail keeps its 2 bits.
- **What the trace does with it** (`rm_rtdir.metal`, the detail's unit). For
  each lamp, moving light and the sun it adds a highlight of the light's colour
  on the level wall: its width from the class (roughness 0.75, 0.62 or 0.48,
  less 0.22 times the polish), its strength 6 times the polish squared, times
  `r_detail_shine`, and up to twice that where the eye looks along the face. The
  lamps' plain light on such a texel is darkened by up to 17.5 % (0.35 times the
  polish, which counts to 0.5), so that a room is not lighter for it. A
  highlight ends at 0.8 of what the picture shows, with HDR too.
- **The highlight's colour.** The light's highlight is multiplied by the wall's
  picture like all its light, so a light texel shone by that much more, towards
  white: light grey flecks with hard edges, like chalk on the plate. On bare
  metal, pipes and grates a texel lighter than its surroundings now loses most
  of that (the last column of the table, `mtl_material_even`): its highlight
  has its own colour, about as bright as the plate round it. Paint and floors
  keep theirs. A white highlight on paint is not to be had this way: the trace
  does not read the picture's colour, and what it adds is multiplied by it.
- **No ray.** A wall by its class sends no mirror ray, whatever its polish
  (`mtl_material_mirrors`); the blurred mirror of TASK432 stays the listed
  wall's. With `r_rt_gloss` above 0 ([TASK430](TASK430.md)) a wall of a
  polished class sends rays of its own, by a rule of its own
  (`mtl_gloss_sends`), behind one test of that setting.
- **The distance.** The polish is whole to 600 units from the eye and gone at
  1200. Beyond that nothing is packed and the pixel is the stock one.
- **A wall with a row of its own** in `rm_detail.c` (`e1u1/metal2_1`, and 24 more
  since TASK429) keeps its detail where `r_detail 1` gives it; where it has none
  it is a wall of its class. `r_material` switches no part of `r_detail` on.
- `r_fullbright`, a look without the trace, and a view without the attachments
  have none of it. Nothing is made until the setting is on in a level.

The code reads no `.wal` or `.pcx` file: the class is by the name, and the polish
from the texture as it is drawn.

## The list of classes, read by hand

With `developer 1` and `r_material 1` the log has one line for each wall texture
of a level, `r_material: textures/e1u1/metal1_1.wal: bare metal`, at the first
view. The eight maps base1, base2, base3, train, bunk1, ware1, ware2 (the first
two units; demo1 plays in base2) and waste2 (demo2's) load 633 wall textures:
179 painted metal, 142 bare metal, 71 grate, 25 concrete, 23 worn floor, 22
pipe, 10 rock, 5 wood, no flesh, and 156 unknown.

The names of all of them were read, and the pictures of those in doubt looked
at. What the reading changed: `grey`, `grey_p`, `grndoor`, `doorbot`, `sym` and
`angle` are bare metal; `train`, `keydr`, `keydran`, `blumt` and `mvr` (a hazard
stripe) are painted metal. `c_met`, the mottled plates of floors and ceilings,
was tried as worn floor and went back to concrete: as a floor its large slabs
turned blotchy and grey at a flat angle. The unknown ones are the lamps
(`baselt`, `ceil1`, `plite`, `light`), buttons and switches, signs and arrows,
the computer's map, water, lava, sky, windows, the tools of the map
(`clip`, `hint`, `origin`, `trigger`), and a few walls that no family takes
(`timpod`, `fuse1`, `window1`).

A class is by the name alone. A mod's texture with a name of a family gets that
class too, whatever its picture shows.

## The places, one of each class

The pictures are made from the game's own and are not in the repository. Each
place is a map and where the player stands (x y z, yaw), at 1280x720 in
*Ray traced*, `r_material 0` beside `1`.

| class | map | place | what is seen |
| --- | --- | --- | --- |
| bare metal | base2 | 600 1316 25, 229 | a column of riveted plates beside a lamp: a soft sheen, the worn places and the plates' edges a little lighter and greyer, the rust as it was |
| bare metal | base2 | 27 1359 -167, 90 | plates under a blue lamp: a faint sheen on the upper plate, a soft glint on the floor's seams under the lamp |
| painted metal | base2 | 588 2414 -231, 139 | steel crates: next to no change; the bare wall beside them gets a soft sheen |
| painted metal | waste2 | -161 -238 -95, 180 | blue panels in orange light: a little darker, no highlight at this angle |
| pipe | base1 | -600 412 -23, 112 | a machine's pipes and plate: a faint lighter patch where the plate is worn, the rest a little darker |
| grate | base1 | -963 332 -23, 311 | a slatted door: hardly changed |
| grate | base2 | 600 1316 25, 229 | the mossy grate beside the column: faint light streaks on the slats, the moss as it was |
| worn floor | base1 | -12 552 -103, 120 | blue-grey tiles in the foreground: a little darker and less blue; the far wall as it was |
| concrete | base2 | 396 476 21, 90 | dark mottled walls: a little darker in the lit part |
| rock | base2 | -236 373 25, 121 | the rock is as it was; a plate of the far wall gets a faint sheen |

Wood and flesh have no picture: they take nothing, by the same rule as rock.

## What was measured

The mean colour of the whole picture, off and on, in the last pictures
(0 to 255, red green blue), and its change:

| place | off | on | change |
| --- | --- | --- | --- |
| base1, bare metal | 31.1 15.7 10.3 | 31.3 15.7 10.2 | +0.5 % -0.2 % -0.7 % |
| base1, bare metal, second | 51.0 31.9 19.7 | 50.4 31.6 19.6 | -1.2 % -1.0 % -0.4 % |
| base1, worn floor | 32.6 16.7 10.9 | 32.3 16.2 10.4 | -1.0 % -2.9 % -4.6 % |
| base1, grate | 43.7 27.0 16.5 | 43.1 26.8 16.6 | -1.2 % -0.8 % +0.2 % |
| base1, painted panels | 27.9 16.6 9.1 | 28.7 17.3 9.7 | +2.9 % +4.1 % +6.7 % |
| base1, pipe | 40.1 27.5 19.1 | 39.3 27.0 18.7 | -1.8 % -1.9 % -1.9 % |
| base2, bare metal, corridor | 40.5 32.6 24.4 | 38.5 30.9 22.9 | -4.9 % -5.4 % -6.3 % |
| base2, bare metal, blue lamp | 16.8 13.9 10.2 | 16.8 13.9 10.2 | +0.2 % +0.4 % +0.5 % |
| base2, column and grate | 35.1 28.8 18.8 | 35.7 29.3 19.2 | +1.5 % +1.8 % +2.1 % |
| base2, rock | 26.3 16.2 10.9 | 26.9 16.8 11.5 | +2.5 % +3.5 % +5.0 % |
| base2, concrete | 39.9 28.1 21.2 | 39.2 27.4 20.5 | -1.8 % -2.6 % -3.3 % |
| base2, crates | 44.0 36.5 26.5 | 43.6 36.4 26.4 | -0.7 % -0.5 % -0.5 % |
| waste2, bare metal | 57.6 27.3 3.0 | 56.3 26.7 2.9 | -2.3 % -2.4 % -2.7 % |
| waste2, worn floor | 21.2 12.5 2.2 | 21.1 12.4 2.1 | -0.5 % -0.5 % -0.9 % |
| waste2, painted panels | 60.0 30.2 4.0 | 57.9 29.1 3.9 | -3.5 % -3.6 % -3.2 % |

Two pictures of the same place with the setting off have means within 0.01 of
each other; their pixels differ by the trace's noise. The table is of the
commit before the blurred read was kept to near texels; five of its places
taken again after it are within 0.2 of a percent of these numbers.

**Far walls.** No view from these places is longer than 1250 units. The middle
of the three longest, a wall 1000, 1100 and 1250 units away, changes by +0.2 %
to -0.7 %, -2.0 % to -3.2 % and -3.1 % to -3.9 % a channel: a little darker,
but for the red of the first. Beyond 1200 units the pixel is the stock one by
the rule, which the host test holds.

**The walk.** Four pictures 40 units apart past the lamp-lit column of base2:
the lighter patch moves over the plates as the eye does, and the whole picture
is 5.2 % lighter at the first place and 1.6 % lighter at the last.

**MetalFX.** With the menu's temporal scaler at half size (`r_metalfx 2`,
`r_metalfx_scale 0.5`) three places of base2 change by the same amounts as at
full size, within 0.2 of a percent.

## What was proven

- `tests/metal/rm_rtdir_test.c` has a line for each rule of the arithmetic
  (`test_material`) and pins the shaders' lines (`test_material_unit`, with 20
  mutants of its own); `tests/check-ref-metal.sh` refuses 14 mutants of
  `common/mtl_material_math.h`, each by the line that is its own.
  `tests/unit/test_rm_material.c` has the families and the numbers of a wall,
  `tests/unit/test_rm_detailscene.c` what a draw is told.
- **Off is the picture as it was.** Each 15th frame of demo1, 46 of 689 at
  640x480, drawn by the engine of the commit before this work and by this one's:
  in *Stock*, *Retro*, *Enhanced* and *Ray traced* no frame differs with
  `r_material 0`; in the first three none differs with `r_material 1` either. In
  *Ray traced* with `r_material 1` all 46 differ, which shows that the
  comparison sees the effect, and two runs of the older engine give the same 46
  frames. The comparison was made before the highlight took the metal's
  colour and was not made again after it: with the setting off the raster
  returns before the lines of that change.
- **No ray more.** In the same runs `r_rt_stats 2` prints the rays of each
  frame: for the 686 frames of demo1 that it names, the shadow rays, those that
  were lit, the sky, sun and bounce rays and the models' rays are the same
  numbers with `r_material 1` as in the older engine. The mirror ray is not
  among those counters; a wall by its class sends none by the rule, which a test
  holds for each of the 256 values of the polish.

## What is left

- The first look had light grey, hard-edged flecks on bare plates under a near
  lamp, like chalk. The highlight's own colour, the slope of the wear and the
  lower top took them away at the places looked at (base2's plates under the
  blue lamp, base1's machine); with them the grates' streaks and the plates'
  sheen are fainter than they were, and the whole effect is a modest one.
- Polished metal away from its highlight is a little darker than before, and a
  floor of blue-grey tiles loses some of its blue (-5 % in one place).
- A place near lamps can be lighter on the whole (+3 % to +7 % in one room of
  base1, +5 % at the start of the walk).
- The class is by the name: the screens of the computers shine as painted
  metal, 156 textures of the eight maps have no class, and the other units'
  textures were not read.
- A wall by its class has no bump and no mirror of the room.
- Not looked at: a place in the sun, a shot's moving light on a wall, HDR,
  pictures that `upscale_textures` made, and anything between the four places
  of the walk. No speed was measured: the effect costs one more read of the
  wall's texture a pixel and sends no ray.

## Measured again with the other tickets

Made on the branch that holds all of these tickets, *Ray traced*. A step is the mean change of a picture to the next, in
levels of 255. Where a run with the setting off was made twice, the two were the same to the byte.

- **A far wall** (base2, about 1100 units away, a walk with a turn, 1280x720, 1/60 s a picture), `r_material` from 0 to 1, in
  the part of the picture that holds it: the mean step goes from 2.039 to 2.020, and with MetalFX's denoiser from 0.628 to
  0.622. Pixels that blink: 14 and 9 in a million, none with MetalFX. It does not sparkle.
- **demo1 and demo2** (640x360, each picture): the mean step goes from 9.806 to 9.729 and from 8.976 to 8.926; with MetalFX's
  denoiser from 9.118 to 8.989 and from 8.466 to 8.394. The largest gain of one step is 0.85.
