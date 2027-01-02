# TASK430: floors and metal answer the room's lamps in Ray traced, a trial

`r_rt_gloss` makes the metal of a level answer its lamps in the *Ray traced*
look alone: a lamp draws a long, soft streak on a floor toward the player,
worn metal shows a dim, blurred picture of the room, and a floor near water
may be damp. It is a trial: off by default, in no preset, and
`doc/040_cvarlist.md` has the setting. Its value is the strength, `0` to `2`;
`1` is what it was tuned at. Off, every look draws what it drew before, to the
byte (below).

This is the second make of it. The first sent one sharp mirror ray from each
pixel behind a mask that changed from texel to texel, and gave blots on a
floor and stripes on a ledge; nothing of it is left but the setting's name.

## How it is made

The kernel of the direct light (`rm_rtdir_trace_detail` in `rm_rtdir.metal`)
has one test of the strength, right before it writes its light:
`if ((gl.strength > 0.0f) && (v.show == 0u))`. Behind it is
`rm_rtgloss_light` in `rm_rtgloss.h`; the text before it is what it was. The
arithmetic is in `common/mtl_gloss_math.h`, shared by the shader and by C.
The kernel with `r_rt_gloss` runs whether or not a wall's detail is packed, so
the setting needs neither `r_material` nor `r_detail`.

**What a place is.** At the first view of a level that has the setting on,
`RM_Gloss_View` (`rm_gloss.c`) makes a table with one word for each triangle
of the map: the polish of the class of its texture, the width of its blur, and
whether it is a floor. The class is TASK451's (`rm_material_class`, by the
texture's name), so one face is one thing: a plate, not its texels. A pixel
finds its triangle with one short ray back onto its own face
(`rm_rtgloss_tri`); a model and a door have no word and stay as they were.

**The step.** A class answers from a polish of 0.25 (`MTL_GLOSS_STEP`) on,
and in full from 0.6 (`mtl_gloss_smooth`). With TASK451's table that is:

| class | polish | its share |
| --- | --- | --- |
| pipe | 0.60 | 1.00 |
| bare metal | 0.58 | 0.99 |
| grate | 0.47 | 0.69 |
| worn floor | 0.45 | 0.61 |
| painted metal | 0.32 | 0.10 |
| concrete | 0.14 | none, but a damp floor of it sends one |
| rock, flesh, wood, no class | 0 | none |

**The texture's part** is a gentle change and no switch (`mtl_gloss_worn`): a
place that is lighter than its face's mean answers a little more, a stained
one (TASK451's `mtl_material_stained`) a little less, between 0.45 and 1.2 of
the class's share. The face's mean colour is the one the bounce light has
(`brec`). A wall or a ceiling has 0.55 of what a floor has
(`mtl_gloss_stands`), so a ledge beside a floor has no more than the floor.
Looked at straight a place has 0.04 of its share, looked along all of it
(`mtl_gloss_slant`).

**A lamp's streak** (`rm_rtgloss_lamps`, `mtl_gloss_streak`). For each lamp in
the light grid's cell of the place, the light that a rough mirror returns from
a small light: largest where the face stands half-way between the lamp and the
eye, falling off by the blur of the class (0.15 for a polish at the step to
0.04 for a polish of 1), and stronger as the lamp and the eye are low over the
face, eight times at most. On a floor that is looked along that makes a streak
that is long toward the eye and narrow across, with no edge in it; the host
test measures it at more than four times as long as wide for an eye 46 units
over a worn floor and a lamp 600 units away. A lamp whose streak the picture
cannot show (less than 1/255) gets no ray; the others one shadow ray each, four
lamps a place at most. A streak ends softly where the lamp's light does
(`mtl_gloss_fade`).

**The room** (`rm_rtgloss_room`). Four rays a place, each about the mirror
direction of a facet that leans by the blur, turned by the pixel's noise, and
their mean. A ray is walked by `rm_rtdir_mirror_walk`, the walk that TASK432's
mirror (`rm_rtdir_mirror`) uses too; at its end it takes the lightmap there,
and no lamp's own face, since the lamps have their streaks. One ray brings
back 0.75 of the top at most (`mtl_gloss_hold`), so a single bright hit is no
spark.

**Joining the light.** A place that mirrors loses as much of its dull light
(`mtl_gloss_keep`: 0.6 of its share). What is added is divided by the face's
mean colour (`mtl_gloss_lift`), since the picture multiplies the light by the
texture and a mirror's light is not the plate's colour; one number for a
plate. It comes to 0.7 of the top of TASK451's classes (`mtl_gloss_room`)
softly and as a whole (`mtl_gloss_fit`), so a streak keeps its colour, has no
flat cut and is no white patch.

**The view's own scale.** With `r_rt_adapt` or `r_rt_live` on, the light is
traced at a sixteenth of its size (TASK433's head room). The kernel is told
the part of the top that a traced value may reach (`rm_gloss_t.top`: 1/16
then, 1 without), and the top, the most that one ray brings back and the
least of a streak that still gets a shadow ray are in that scale. Before
that was so, a streak lost its soft end at a fixed number and was a blot
with a hard, speckled edge as soon as one of the two settings was on: the
"splashed paint" of the first make's pictures with every effect on.

**Damp places.** `rm_gloss_map` also lists up to 128 places where a floor may
be damp, by a rule from the map alone: within 200 units of the surface of a
liquid that is not lava, within 120 units under the middle of a face of the
pipe class, and within 110 units under a grate in a floor. Near such a place a
slow pattern in the world's floor plan (`mtl_gloss_damp`: cells of 150 units
with smaller ones of 47 in them) makes patches of a few metres with soft
edges, fewer the farther from the place: about half of the floor right at it,
a fifth half-way, none from three quarters of its reach on. A damp patch is
darker (0.7 of its dull light), has a film of water's polish and a finer blur,
and is only on a floor of a class that has a polish: rock and earth stay dry.
With `developer 1` the console lists the places when the table is made.

## What the mirror shows, and what it cannot

- A monster or a thing is a dark shape in the blurred room, as in TASK432's
  mirror. With `r_rt_mirror_models 1` (TASK442) it has its own colour and
  light there, blurred as the room is.
- The sun and a shot's flash draw no streak: the streaks are of the lamps in
  the light grid.
- Water and glass are not its part (`r_rt_water`, `r_refract`).
- A window's glass does not mirror by its angle: that is not
  built, and the line for it stays open in the ticket (#1804).

## The places

The pairs are private, since they are drawn from game data. Each is the
*Ray traced* look as the menu writes it (`r_presentation 3`) with
`r_material 1`, at 1280x720, `r_rt_gloss 0` beside `1`. What is different in
each, and the share of the pixels that change by more than 8 levels of 255:

- **base2, the column beside the lamp.** The floor between the lamp and the
  eye has a broad soft sheen of the lamp's colour (2.2 %).
- **base2, a floor under a lamp.** A soft streak of the blue ceiling lamp runs
  over the floor toward the eye, and the floor's rust shows in it; a far wall
  panel takes a yellow lamp's sheen (7.1 %).
- **base1, a small lamp over a plate floor.** A long soft streak from the lamp
  toward the eye, with the plates' seams in it (5.1 %). The clearest of them.
- **base1, the first corridor**, a hall lit by the sky and by red light from
  far: the floor is a little darker, and that is all. Nobody who was told
  nothing would see it.
- **waste2, beside the slime.** Parts of the tiled floor are damp: they take
  the lamps' light along the view and end softly (13.7 % and 9.0 % in two
  views).
- **waste2, a floor under a lamp.** More of the lamp's colour on the floor,
  and the walls over the slime take its green.
- **demo1 at frame 540.** The platform under the lamp is darker; little else.
- **base1, a window.** The floor before it has a soft sheen. The glass is as
  it was.
- **base1, a soldier on the corridor's floor.** The soldier is as he was; the
  floor is a little darker.
- **base2, rock beside a metal wall.** The rock does not change (with
  `r_material 1`; without it, it does, see the last section): in a pair
  with the noise seeds fixed, of each second pixel of the rock's part of the
  picture none differs by more than 2 levels. The metal wall beside it does.
- **base2, a room of rusty metal plates.** A little darker all over, since
  bare metal loses as much dull light as it mirrors and little is there for it
  to mirror.
- **With the other effects and the mood on** (`r_detail`, `r_rt_air`,
  `r_rt_dust`, `r_rt_adapt`, `r_rt_live`, `r_marks`, `r_screens`,
  `r_rt_sun_low`, `r_refract`, `r_particle_soft`, `r_rt_mood`): the column and
  the lamp's floor show the same soft streaks (5.9 % and 6.7 %), the corridor
  next to nothing (1.7 %).

## What was measured in motion

TASK425's measure over demo1 and demo2, each frame at 640x360, *Ray traced*
with `r_material 1`, `r_rt_gloss 0` against `1`. A step is how much a frame
differs from the next, in levels of 255, the mean over the picture.

| variant | demo | steps | the setting changes a frame by | step with it less step without: mean | largest | smallest |
| --- | --- | --- | --- | --- | --- | --- |
| no scaler | demo1 | 688 | 1.66 | -0.143 | +1.53 | -2.15 |
| no scaler | demo2 | 617 | 1.15 | -0.010 | +1.36 | -1.24 |
| `r_rt_denoiser 2`, `r_metalfx 3` at half size | demo1 | 688 | 1.65 | -0.178 | +1.78 | -2.60 |
| `r_rt_denoiser 2`, `r_metalfx 3` at half size | demo2 | 617 | 1.11 | -0.032 | +2.69 | -2.26 |
| `r_metalfx 2` at half size | demo1 | 688 | 1.67 | -0.151 | +1.43 | -2.12 |
| `r_metalfx 2` at half size | demo2 | 617 | 1.15 | -0.023 | +1.35 | -1.24 |

In the six runs a frame differs from the next a little less with the setting
than without, on the mean; the largest rise of one step is 2.7 levels. Of a
sheet with eight frames in a row of demo1 (531 to 538) four were looked at, at
reduced size and in three of its four rows, and nothing swims in them. The
other frames were measured and not looked at.
Before the view's own scale was used (above) the mean was a rise, of 0.24
levels without a scaler.

## What was proven

Off is the picture of before, to the byte. Each 15th frame of demo1 (46 of
689) at 640x480, drawn by the commit this was made on (look-c at `cd47bfe68`;
its later commits change no source file) and by this one, compared by the
frames' sums:

| look | settings | compared | result |
| --- | --- | --- | --- |
| Ray traced | `r_rt_gloss 0` | before against after | the same, 46 frames |
| Stock | `r_rt_gloss 0` | before against after | the same, 46 frames |
| Retro | `r_rt_gloss 0` | before against after | the same, 46 frames |
| Enhanced | `r_rt_gloss 0` | before against after | the same, 46 frames |
| Ray traced | `r_material 1`, `r_detail 1`, `r_rt_gloss 0` | before against after | the same, 46 frames |
| Ray traced | `r_rt_gloss 0` against `1` | after | differ, 46 of 46 |
| Ray traced | `r_material 1`, `r_detail 1`, `r_rt_gloss 0` against `1` | after | differ, 46 of 46 |
| Stock | `r_rt_gloss 0` against `1` | after | the same, 46 frames |
| Retro | `r_rt_gloss 0` against `1` | after | the same, 46 frames |
| Enhanced | `r_rt_gloss 0` against `1` | after | the same, 46 frames |

The host test `tests/metal/rm_gloss_test.c` holds the arithmetic and the
shader's lines: which class sends rays, the streak's shape on a floor, that
the texture's part moves by less than a hundredth from one of a picture's 256
steps to the next, that a damp patch has no hard edge, and that the kernel has
one test of the strength before its write. The test makes 28 mutants of the
shader's text, and `tests/check-ref-metal.sh` is red when it refuses fewer; the
check adds 55 mutants of the header, each refused.
`tests/unit/test_rm_detailscene.c` tests the map's table: a face outside the
index buffer or with an index past the vertices is left out, a table too small
is refused, and 200 ponds give the table's 128 places and no more.

## What is left

- The streaks are seen at strength 1 where a lamp stands low and near a metal
  floor. In a large hall that is lit by the sky or by red light from far away
  there is little to see.
- The blurred room is dim. It is there, and darkens and tints a floor, but
  nobody would call it a mirror.
- A lamp's sheen on a wall of bare metal ends at the wall's face, where the
  next face is of another class. On a wall of many small faces that can be an
  edge.
- Streaks of the sun and of moving lights, and glass that mirrors by its
  angle, are not made.
- Nothing was measured for speed. A place that answers costs one short ray,
  up to four shadow rays and four rays of the room.

## Measured again with the other tickets

Made on the branch that holds all of these tickets, *Ray traced*. A step is the mean change of a picture to the next, in
levels of 255. Where a run with the setting off was made twice, the two were the same to the byte.

- **Found wrong and mended: with `r_rt_gloss 1` alone, rock changed.** With `r_material 0`, two views of rock in mine1
  were darker by 15 % and 19 %, and one in base2 by about 17 %, another amount on each face, so a straight edge stood in
  the rock where two faces meet. The gloss uses the kernel of the walls' detail also where no wall of the view has any,
  and that kernel took the lightmap's own alpha for a packed tilt: the wall was lit as if it leaned. It is now told that
  nothing was packed (`MTL_DETAIL_UNTOLD`, `mtl_detail_told`). `tests/metal/rmb_light_probe.m` traces a lit wall with
  three alphas: 96 of its 256 stored values differed with the gloss on before, none do now.
- **With `r_material 1`**, which all pairs above have, one view of mine1 does not change at all and 1 % of the other does;
  in base2 18 % of the pixels differ by more than 2 levels, 17 at the most, in a view that is not of rock alone.
- **demo1 and demo2 with MetalFX's denoiser** (640x360, each picture, `r_material 1`): from 0 to 1 the mean step goes from
  8.989 to 8.813 and from 8.394 to 8.362. The sheen on the floor moves with the view, and nothing swims.
