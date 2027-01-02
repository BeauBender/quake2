# TASK429, second part: the worked walls

With `r_detail 1` 24 more wall and floor textures show what they are made of up
close: grates have room between their bars, holes are deep, floor plates lie
askew with a groove round each, bolts sit on rings, rock is broken into faces. [TASK432](TASK432.md) did the first wall,
`e1u1/metal2_1`, and the [first part](TASK429.md) its rivets; that wall is drawn
as it was. `r_detail 0` is untouched, and no setting was added.

## Which walls, and why these

The owner named two. Those with a share are the textures that fill most of the
picture in `demo1` and `demo2`, counted by rays through a grid of the picture's
pixels from the recorded views. The rest was asked for after that: what stands
beside these, a rock outdoors and a grate that is a floor.

| Texture | Share of the picture | What it got |
|---|---|---|
| `e1u1/ggrat4_2` | named | slats that lean out, slots, rails |
| `e1u1/metal2_4` | named | the plate of `metal2_1` with its own 23 rivets, moss below |
| `e2u3/floor1_6` | 25 % of `demo2` | plates on a point with grooves |
| `e2u3/metal2_2` | 20 % of `demo2` | a flaked plate, eight bolts on rings |
| `e1u1/ggrat4_1` | 16 % of `demo1` | round bars with moss, slots, rails |
| `e2u3/lead1_2` | 16 % of `demo2` | a rust sheet in folds, no seam |
| `e1u1/metal3_5` | 15 % of `demo1` | the plate of `metal2_1` without rivets |
| `e1u1/floor3_1` | 14 % of `demo1` | as `floor1_6` |
| `e1u1/grate2_5` | 11 % of `demo1` | sunk plates between strips with square holes |
| `e2u3/metl5b_1` | 6 % of `demo2` | flakes as the picture has them, bolts on rings |
| `e1u1/grate2_2` | 1 % of `demo1` | the plate under and over both grates: half of each slot is its |
| `e2u3/metl10_2` | 1 % of `demo2` | `metal2_2` with stripes: the two share walls |
| `e2u3/blum12_1` | under 6 % | four plates hung over each other between rails, half slots at either side |
| `e1u1/metal3_2`, `e1u1/metal3_3` | under 6 % | a plate in a low frame; the first has a joint over its middle |
| `e2u3/floor2_7` | under 6 % | `floor1_6` with more moss: the grooves are at the same places |
| `e2u3/green3_3` | under 6 % | four hollows with a rim, deepest at the top |
| `e2u3/blume6_2` | under 6 % | a stained sheet that goes in under a beam, and a sill |
| `e1u1/grate1_4` | under 6 % | ten bars between rails, dark behind them |
| `e1u1/grate1_2` | beside it | the same bars in a wider frame, half slots at either side |
| `e1u1/grate1_1` | beside it | two plates with five upright slots each |
| `e1u1/grate2_7` | floor and wall | two rows of short slots, half ones at either side |
| `e1u1/grnx2_7` | a floor of `base1` | four gratings: six bars across over two along, nothing under them |
| `e1u1/rocks19_1` | the most seen rock of `base1` to `base3` | faces that lean, broken edges |

Left out after a look: `green0_2`, a ceiling of `waste2`. Its nine cut-outs have
slanted sides, which the list of shapes cannot say, and half of them done would
look worse than none. A wall without a row stands beside one with a row as it did
beside `metal2_1`, and `r_material` gives it its shine.

## A wall as a list of shapes

`rm_relief.c` has a list of shapes for each such wall: rectangles in the wall's
own texels, which are units. A shape is flat (a hole, a plate), a round bar, a
slat that leans out, or a net of grooves. From the list the game's code makes
the wall's heights, eight places to a unit, at the first view of a level with
the setting on:

- noise moves every place by up to a fifth of a unit, so no edge is a ruler's;
- each of a repeated shape is up to 0.15 units off its place and its height;
- `painted` adds what no list has: where the picture is light against what is
  some units round it the wall stands out, where it is dark it lies back. So the
  flakes of `metal2_2`, `lead1_2` and `metl5b_1` are the picture's own.

- of a wall of stone (`relief_stone`) the picture says only the large folds. Over
  them lie flat faces: each place belongs to the nearest of some points, 16
  units apart and again 8, and lies in that point's own plane, so where two
  planes meet is a broken edge. Taking steps from the picture's own light and
  dark instead made it look worm-eaten.

Two pictures come from that, as for the first wall: `shapes` holds the lean in
red and green, the rust's field in blue and the height in alpha; `plain` is the
wall's colour without the light and dark that was painted on the shapes. A place
on a shape or a painted bolt takes the colour of what is level round it, and the
whole is made so light that the wall with its shade has the picture's light, but
never lighter than it was: a grate with real gaps is a darker wall.

What stands out takes light from what is beside it (`relief_open`): for each place
the highest thing in eight directions, up to three and a half units away, and what is above
counts twice, since most lamps are over the player's head. It is a darker colour in `plain`,
so it costs no second texture and nothing at the draw, and it is the same
whichever lamp is on.

Moss of a row that is `mossy` stays where the wet does, on the lower half of a bar
and in corners, and there not everywhere. The rest of it takes the colour round
it.

## How it is drawn

`rm_gb_relief_look` (`rm_gbuf.metal`) follows the eye's line into the wall in 24
steps until the shape is there, and halves the last step five times, so a bar hides what is behind it, more of it from
the side. `rm_gb_relief` then shades the place: darker with its depth and black
from 3.4 units on, rubbed to steel on an edge, dirty in a corner. What was there
for the first wall goes on top: rust by the panel's share, scratches, bolts, the
panel's tone. A panel's number also bends the bars by up to half a unit, makes
one bar lighter than the next, and puts more rust here and less there.

`whole` marks the floors, the rust sheet and the rock, which run on without a
seam: there no panel is told from the next. `MTL_RELIEF_STONE` in it says that no steel
shows on an edge and nothing shines, and that a fold is no hole.

A scratch ends at a hole and at a joint.

Moss is known by its colour (`mtl_relief_moss`). It is as dull as rust but keeps
its own colour. Without that the change from rust to steel made the mossy bars
look like camouflage.

## Near and far

All of it fades with the size of a texel on the screen, and where nothing of it
is left the wall is its stock picture, with the panel's rust and tone.

*Ray traced* has four steps of polish for a pixel. The first wall scatters them
over the pixels where they fade; on dark red walls that was a pattern of dots.
Not scattered, each step is an edge. From the second on a place also mirrors the
room, and rust does not: in the dark the metal had pale patches, which
`r_rt_adapt` made glare. So the later rows are traced with the lowest step alone:
they have the faint shine of rust, and send no mirror ray. In *Enhanced* their
metal shines by its polish.

## With the shine of TASK451

`rm_gb_material_px` leaves a draw alone whose wall has detail, so the two never
add up on one wall.

## What is tested

`tests/unit/test_rm_relief.c` walks the table by its index: the raw count of a
row's rivets fits the 32 that a draw can hold (what the draw is told is cut, so
one too many would only be missing), each lies on its plate, the file's size is
the one its width and height give, another sum is refused. Each row's pictures
are made from a wall of chance at its own size and at four times that, and come
out alike. It holds the heights to their range and to the repeat of the picture,
the holes to their places and their black, a slot that two textures share to one
depth on both sides of the seam, half slots to meeting over the picture's edge,
the painted bolts to being gone, the rock to flat faces with edges between them,
the place under a shape to less light than the one over it, the moss to the lower half of its bars, and
no wall of one colour to being paler than it was. `tests/check-ref-metal.sh`
builds it alone with 28 mutants, a 33rd rivet in the first row and in the last
among them, and each must be refused by its own line.

How it looks is judged by eye, and the steps into the wall have no test.

## Left as it is

- `grate1_1`, `grate1_2` and `grate1_4` stand over the slots of `ggrat4_1` in
  `base2` with a plain edge: in the picture of 1997 too the slot is cut off there.
  At the seams with `grate2_2` both halves are there and meet.
- The wall's outline stays flat: a bar does not stand out of a corner.
- No lamp throws a shape's shadow: the gaps and the corners are darker by the same
  amount from whatever side the light comes.
- Close to the mossy bars the moss is under them, and far away the wall is its
  stock picture, which is greener: on the way to it the wall loses some green.
