# TASK429, second part: the worked walls

With `r_detail 1` 24 more wall and floor textures, 25 in all, one of them
another's picture with painted stripes, show what they are made of up close:
grates have room between their bars, holes are deep, floor plates lie askew with
a groove round each, bolts sit on rings, rock is broken into faces.
[TASK432](TASK432.md) did the first wall,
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
whole is made so light that the wall with its shade is as light as the game's
picture, each colour by itself (`RM_RELIEF_LIFT`): as the gaps of a grate are
darker than they were painted, its bars are lighter. First each place is made no
lighter for what is beside it, or a hole would have a pale ring.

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
one bar lighter than the next. Where there is more rust and where less runs on
over the seams: with a place of its own for each panel the seam was an edge in the
colour.

The panels of the first wall differ: one is up to a fifth lighter, warmer or more
rusty than the next. On a floor that is a chessboard, and it was one in an
earlier state of this. So the later rows' panels (`mtl_relief_own`) are alike
within 2.5 % and differ in where their rust and their scratches are. On the
floor of `base2` under a lamp, blocks of 40 by 20 pixels were up to 39 levels
off the game's own red, and 11 in the mean; now the mean is 4 off in *Ray
traced*, 2 in the dark, and 1 in *Enhanced*.

`whole` marks the floors, the rust sheet and the rock, which run on without a
seam: there no panel is told from the next. `MTL_RELIEF_STONE` in it says that no steel
shows on an edge and nothing shines, and that a fold is no hole. Its faces turn
from the light by a part of their lean (`MTL_RELIEF_TURN`): turned by all of it,
those on the far side from a lamp were black, and the rock a third darker than
its picture.

A scratch ends at a hole and at a joint.

Moss is known by its colour (`mtl_relief_moss`). It is as dull as rust but keeps
its own colour. Without that the change from rust to steel made the mossy bars
look like camouflage.

## Near and far

All of it fades with the size of a texel on the screen, and where nothing of it
is left the wall is its stock picture, with the panel's rust and tone. The two are as light as each other.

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

## What the walls hold in memory

These numbers are computed from the sizes in the code. Nothing here was
measured.

- **Off (`r_detail 0`).** Each image of the table keeps a copy of its picture, 4
  bytes for each texel as it was uploaded: 16 to 128 KiB for the game's own
  pictures, 912 KiB for all of them. After a fourfold `upscale_textures` a copy
  is 16 times that, 14.25 MiB for all of them. No texture is made.
- **On.** When the level is loaded, two textures are made for each such image
  of the level and its copy is freed (`RM_Detail_MapLoaded`,
  `RM_Detail_MakeWalls`); with `r_detail` switched on in the level, the next
  view makes them. The shapes have 8
  texels a unit and the plain picture 2, whatever size the picture was
  uploaded in; both have 4 bytes a texel and all their mips, a third more.

| the wall, in units | rows | shapes | plain | both, with mips | the copy |
| --- | --- | --- | --- | --- | --- |
| 64 x 64 | 13 | 512 x 512, 1 MiB | 128 x 128, 64 KiB | 1.42 MiB | 16 KiB |
| 64 x 128 | 4 | 512 x 1024, 2 MiB | 128 x 256, 128 KiB | 2.83 MiB | 32 KiB |
| 128 x 128 | 7 | 1024 x 1024, 4 MiB | 256 x 256, 256 KiB | 5.67 MiB | 64 KiB |
| 256 x 128 | 1 | 2048 x 1024, 8 MiB | 512 x 256, 512 KiB | 11.33 MiB | 128 KiB |
| all twenty-five | 25 | 57 MiB | 3.56 MiB | 80.7 MiB | 912 KiB |

A level makes the textures of the rows it loads, and the table has pictures of
two units, so no level of the game has all of them. The rust and the plate
under it, which all walls share, are two more textures of 512 x 512, 2.67 MiB
together. While a wall is baked, about five times its shapes are held for a
moment beside them, some 43 MiB for the largest, the rock; the walls of a level
are baked side by side, so `base2` holds up to about 170 MiB for a fifth of a
second.

## What the baking costs

The walls are baked when the level is loaded, behind the loading picture
(`RI_EndRegistration`), and no longer in the first view. A wall of an earlier
level that is still in the list is baked when a level has it again.

Measured in the game on the Mac this was built on (Apple M6, 12 cores), in a
window of 1280 x 720, *Ray traced*, `r_detail 1`, with other work running on the
machine: so the time of the process's cores was read beside the clock's
(`clock_gettime`, `CLOCK_PROCESS_CPUTIME_ID` and `CLOCK_MONOTONIC`, round
`RM_Detail_MakeWalls`, by lines that are not in the code). With `developer 1`
the log has the clock's time for each level: `r_detail: 16 walls made in 171 ms`.

| level | walls | before: one core, in the first view | now: the clock | now: all cores |
| --- | --- | --- | --- | --- |
| `base1` | 13 | 1.40 s | 0.15 s | 1.15 s |
| `base2` (the most) | 16 | 1.56 s | 0.17 s | 1.36 s |
| `base3` | 14 | 1.27 s | 0.14 s | 1.11 s |
| `waste1` | 9 | 1.20 s | 0.12 s | 1.10 s |
| `cool1` | 9 | 1.21 s | 0.12 s | 1.09 s |
| `power2` | 7 | 0.83 s | 0.09 s | 0.75 s |

`base2` with `r_detail` switched on in the level: 0.17 s in that view, and 0.02 s
more for the two pictures all walls share when it is the first time. Of the
0.17 s, 0.03 s is the textures with their mips. The 47 maps of the game were
read for the rows they name: `base2` has the most, and the four levels of
`waste1`, `waste2`, `waste3` and `cool1` the most of the second set, nine each.

The rock took 0.8 s of the 1.56 s. It asked a sum of two products for each of
four noises at each of its 2 million texels, and for nine cells of each of two
nets of faces, and found every neighbour by two divisions. Now the numbers of
a noise and of a net are made once for a wall, a blur lays its line out once,
and the noise of the rust's field is made once for the square it repeats with:
on one core the rock takes 0.32 s and all 25 rows 1.4 s, where they took 3.4 s.
Then the rows of each loop are shared over the cores (`rm_relief_rows`, the
system's `dispatch_apply_f`), and the walls of a level are baked side by side.
With all cores busy the sum of their times is higher than on one core; the
clock's time is what a player waits.

No byte of any wall changed. `tests/unit/test_rm_bake.c` pins the sum of each
row's two pictures and its tone, recorded before the change, and bakes each row
on one thread, with one row of texels at a time and with 37: the same bytes.
In the game, the sum of every wall of the six levels above, from the game's own
pictures, was the same before and after. The sums are those of a build for
Apple's own processors; an Intel Mac's differ in last bits, and the pin is not
compared there.

`base3` loads three pictures twice, under names that differ in the case of
their letters, and bakes each twice. Left as it is.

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
every row, walls and floors, to the mean colour of its picture within four levels,
and but for the first each single panel of it too. `tests/check-ref-metal.sh`
builds it alone with 32 mutants, a 33rd rivet in the first row and in the last
among them, and each must be refused by its own line.

The mean is computed by the test from the two pictures and the shared
arithmetic, without scratches, bolts and seams; that the shader does the same
was measured on drawn frames and has no test. How it looks is judged by eye, and the steps into the wall have no test.

## Left as it is

- `grate1_1`, `grate1_2` and `grate1_4` stand over the slots of `ggrat4_1` in
  `base2` with a plain edge: in the picture of 1997 too the slot is cut off there.
  At the seams with `grate2_2` both halves are there and meet.
- The wall's outline stays flat: a bar does not stand out of a corner.
- No lamp throws a shape's shadow: the gaps and the corners are darker by the same
  amount from whatever side the light comes.
- Close to the mossy bars the moss is under them, and far away the wall is its
  stock picture, which is greener: on the way to it the wall loses some green.
