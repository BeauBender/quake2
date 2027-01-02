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

**What a place is.** When a level loads, `RM_Gloss_Map` (`rm_gloss.c`) makes a
table with one word for each triangle of the map: the polish of the class of
its texture, the width of its blur, and whether it is a floor. The class is
TASK451's (`rm_material_class`, by the texture's name), so one face is one
thing: a plate, not its texels. A pixel finds its triangle with one short ray
back onto its own face (`rm_rtgloss_tri`); a model and a door have no word
and stay as they were.

**The step.** A class answers from a polish of 0.25 (`MTL_GLOSS_STEP`) on,
and in full from 0.6 (`mtl_gloss_smooth`). With TASK451's table that is:

| class | polish | its share |
| --- | --- | --- |
| pipe | 0.60 | 1.00 |
| bare metal | 0.58 | 0.99 |
| grate | 0.47 | 0.69 |
| worn floor | 0.45 | 0.61 |
| painted metal | 0.32 | 0.10 |
| concrete | 0.14 | none |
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
plate. It comes to the top of TASK451's classes softly and as a whole
(`mtl_gloss_fit`), so a streak keeps its colour and has no flat cut.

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
With `developer 1` the console lists the places when a level loads.

## What the mirror shows, and what it cannot

- A monster or a thing is a dark shape in the blurred room, as in TASK432's
  mirror. The walk has one place where a model is hit
  (`inst[2 * hit.instance_id] == 0xffffffffu`); TASK442's colour at a hit
  goes there.
- The sun and a shot's flash draw no streak: the streaks are of the lamps in
  the light grid.
- Water and glass are not its part (`r_rt_water`, `r_refract`).
- A window's glass does not mirror by its angle: that is moved to another
  card.

## The places

@PLACES@

## What was measured in motion

@FLICKER@

## What was proven

@PROOF@

The host test `tests/metal/rm_gloss_test.c` holds the arithmetic and the
shader's lines: which class sends rays, the streak's shape on a floor, that
the texture's part moves by less than a hundredth from one of a picture's 256
steps to the next, that a damp patch has no hard edge, and that the kernel has
one test of the strength before its write. `tests/check-ref-metal.sh` runs it
with 25 mutants of the shader text and 52 of the header, each refused.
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
