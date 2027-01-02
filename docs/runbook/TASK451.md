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

  | class | middle polish | spread | share a stain takes | highlight |
  | --- | --- | --- | --- | --- |
  | bare metal | 0.50 | 0.35 | 0.85 | middle |
  | painted metal | 0.32 | 0.22 | 0 | middle |
  | pipe | 0.55 | 0.30 | 0.60 | narrow |
  | grate | 0.42 | 0.38 | 0.90 | middle |
  | worn floor | 0.40 | 0.40 | 0.70 | wide |
  | concrete | 0.14 | 0.10 | 0 | wide |
  | rock, flesh, wood, unknown | 0 | 0 | 0 | none |

- **A polish for each texel, from the wall's own picture.** The raster
  (`rm_gb_material_px` in `rm_gbuf.metal`) holds the texel against the same
  picture blurred over 8 of the wall's units (a smaller mip): a lighter texel is
  worn, an edge or a scratch, and has more polish; a darker one is grime and has
  less. A coloured texel (rust, moss: the share of its strongest channel that its
  weakest lacks, from 0.2 to 0.45) is a stain and loses the class's share of its
  polish. Paint is coloured itself, so its share is 0. The arithmetic is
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
  highlight ends at 0.85 of what the picture shows, with HDR too.
- **No ray.** A wall by its class sends no mirror ray, whatever its polish
  (`mtl_material_mirrors`); the blurred mirror of TASK430 stays the listed
  wall's.
- **The distance.** The polish is whole to 600 units from the eye and gone at
  1200. Beyond that nothing is packed and the pixel is the stock one.
- **The wall with a row of its own** in `rm_detail.c` (`e1u1/metal2_1`) keeps its
  detail where `r_detail 1` gives it; where it has none it is a wall of its
  class. `r_material` switches no part of `r_detail` on.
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
| bare metal | base2 | 600 1316 25, 229 | a column of riveted plates beside a lamp: the worn places and the plates' edges are lighter and greyer, the rust is as it was |
| bare metal | base2 | 27 1359 -167, 90 | plates under a blue lamp: light flecks on the upper plate, a glint on the floor's seams under the lamp |
| painted metal | base2 | 588 2414 -231, 139 | steel crates: next to no change; the bare wall beside them gets lighter specks |
| painted metal | waste2 | -161 -238 -95, 180 | blue panels in orange light: a little darker, no highlight at this angle |
| pipe | base1 | -600 412 -23, 112 | a machine's pipes and plate: light flecks where the plate is worn, the rest a little darker |
| grate | base1 | -963 332 -23, 311 | a slatted door: hardly changed |
| grate | base2 | 600 1316 25, 229 | the mossy grate beside the column: thin light streaks on the slats, the moss as it was |
| worn floor | base1 | -12 552 -103, 120 | blue-grey tiles in the foreground: a little darker and less blue; the far wall as it was |
| concrete | base2 | 396 476 21, 90 | dark mottled walls: a little darker in the lit part |
| rock | base2 | -236 373 25, 121 | the rock is as it was; a plate of the far wall gets specks |

Wood and flesh have no picture: they take nothing, by the same rule as rock.

## What was measured

The mean colour of the whole picture, off and on, in the last pictures
(0 to 255, red green blue), and its change:

| place | off | on | change |
| --- | --- | --- | --- |
| base1, bare metal | 31.3 16.1 10.6 | 31.5 16.1 10.5 | +0.7 % -0.4 % -0.9 % |
| base1, bare metal, second | 51.2 32.9 20.7 | 50.8 32.8 20.7 | -0.7 % -0.4 % +0.4 % |
| base1, worn floor | 32.7 18.0 11.9 | 32.6 17.4 11.2 | -0.6 % -3.7 % -6.0 % |
| base1, grate | 43.8 27.8 17.2 | 43.5 27.7 17.4 | -0.7 % -0.3 % +0.7 % |
| base1, painted panels | 27.9 16.7 9.1 | 28.8 17.4 9.8 | +3.2 % +4.4 % +7.0 % |
| base1, pipe | 40.1 27.6 19.1 | 39.4 27.1 18.8 | -1.7 % -1.7 % -1.7 % |
| base2, bare metal, corridor | 40.6 33.2 25.4 | 39.0 31.6 23.7 | -4.0 % -4.9 % -6.5 % |
| base2, bare metal, blue lamp | 16.9 14.0 10.2 | 16.9 14.0 10.3 | +0.1 % +0.2 % +0.3 % |
| base2, column and grate | 35.2 29.0 19.0 | 35.9 29.7 19.6 | +1.9 % +2.2 % +2.7 % |
| base2, rock | 26.3 16.3 11.0 | 26.9 16.7 11.4 | +2.4 % +3.0 % +3.7 % |
| base2, concrete | 40.0 28.8 21.8 | 39.6 28.1 21.1 | -1.1 % -2.6 % -3.2 % |
| base2, crates | 44.0 36.8 26.8 | 44.2 37.0 27.1 | +0.3 % +0.6 % +1.0 % |
| waste2, bare metal | 57.6 32.1 5.3 | 56.4 31.0 5.2 | -2.1 % -3.6 % -2.6 % |
| waste2, worn floor | 21.3 12.7 2.5 | 21.2 12.7 2.4 | -0.5 % -0.5 % -0.7 % |
| waste2, painted panels | 60.0 34.9 4.9 | 58.0 32.6 4.6 | -3.4 % -6.7 % -6.8 % |

Two pictures of the same place with the setting off have means within 0.01 of
each other; their pixels differ by the trace's noise.

**Far walls.** No view from these places is longer than 1250 units. The middle
of the three longest, a wall 1000, 1100 and 1250 units away, changes by -0.5 %
to -0.9 %, -0.8 % to -1.6 % and -1.7 % to -2.5 % a channel: a little darker,
never lighter. Beyond 1200 units the pixel is the stock one by the rule, which
the host test holds.

**The walk.** Four pictures 40 units apart past the lamp-lit column of base2:
the lighter patch moves over the plates as the eye does, and the whole picture
is 5.3 % lighter at the first place and 1.9 % at the last.

**MetalFX.** With the menu's temporal scaler at half size (`r_metalfx 2`,
`r_metalfx_scale 0.5`) three places of base2 change by the same amounts as at
full size.

## What was proven

- `tests/metal/rm_rtdir_test.c` has a line for each rule of the arithmetic
  (`test_material`) and pins the shaders' lines (`test_material_unit`, with 14
  mutants of its own); `tests/check-ref-metal.sh` refuses 11 mutants of
  `common/mtl_material_math.h`, each by the line that is its own.
  `tests/unit/test_rm_material.c` has the families and the numbers of a wall,
  `tests/unit/test_rm_detailscene.c` what a draw is told.
- **Off is the picture as it was.** Each 15th frame of demo1, 46 of 689 at
  640x480, drawn by the engine of the commit before this work and by this one's:
  in *Stock*, *Retro*, *Enhanced* and *Ray traced* no frame differs with
  `r_material 0`; in the first three none differs with `r_material 1` either. In
  *Ray traced* with `r_material 1` all 46 differ, which shows that the
  comparison sees the effect, and two runs of the older engine give the same 46
  frames.
- **No ray more.** In the same runs `r_rt_stats 2` prints the rays of each
  frame: for the 686 frames of demo1 that it names, the shadow rays, those that
  were lit, the sky, sun and bounce rays and the models' rays are the same
  numbers with `r_material 1` as in the older engine. The mirror ray is not
  among those counters; a wall by its class sends none by the rule, which a test
  holds for each of the 256 values of the polish.

## What is left

- Under a near lamp the worn spots of a bare plate turn to light grey flecks.
  They follow the picture's own light specks, and at some places they read as
  chalk or salt on the plate.
- Polished metal away from its highlight is a little darker than before, and a
  floor of blue-grey tiles loses some of its blue (-6 % in one place).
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
