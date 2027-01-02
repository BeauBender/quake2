# TASK429, second part: the worked walls

With `r_detail 1` twelve more wall and floor textures, thirteen in all, one of
them another's picture with painted stripes, show what they are made of up close: grates have room
between their bars, holes are deep, floor plates lie askew with a groove round
each, bolts sit on rings. [TASK432](TASK432.md) did the first wall,
`e1u1/metal2_1`, and the [first part](TASK429.md) its rivets; that wall is drawn
as it was. `r_detail 0` is untouched, and no setting was added.

## Which walls, and why these

The owner named two. The others are the eight textures that fill most of the
picture in `demo1` and `demo2`, counted by rays through a grid of the picture's
pixels from the recorded views:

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

Not reached: `blum12_1`, `metal3_2`, `floor2_7`, `green3_3`, `blume6_2`,
`green0_2`, `grate1_4` and `metal3_3`. They fill under 6 % each. A wall without a row
stands beside one with a row as it did beside `metal2_1`, and `r_material`
gives it its shine.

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

Two pictures come from that, as for the first wall: `shapes` holds the lean in
red and green, the rust's field in blue and the height in alpha; `plain` is the
wall's colour without the light and dark that was painted on the shapes. A place
on a shape or a painted bolt takes the colour of what is level round it, and the
whole is made so light that the wall with its shade has the picture's light, but
never lighter than it was: a grate with real gaps is a darker wall.

Making one of 128x128 takes about a quarter of a second of processor time.

## How it is drawn

`rm_gb_relief_look` (`rm_gbuf.metal`) follows the eye's line into the wall in 24
steps until the shape is there, and halves the last step five times, so a bar hides what is behind it, more of it from
the side. `rm_gb_relief` then shades the place: darker with its depth and black
from 3.4 units on, rubbed to steel on an edge, dirty in a corner. What was there
for the first wall goes on top: rust by the panel's share, scratches, bolts, the
panel's tone. A panel's number also bends the bars by up to half a unit, makes
one bar lighter than the next, and puts more rust here and less there.

`whole` marks the floors and the rust sheet, which run on without a seam: there
no panel is told from the next.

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

## What the walls hold in memory

These numbers are computed from the sizes in the code. Nothing here was
measured.

- **Off (`r_detail 0`).** Each image of the table keeps a copy of its picture, 4
  bytes for each texel as it was uploaded: 16, 32 or 64 KiB for the game's own
  pictures, 496 KiB for all thirteen. After a fourfold `upscale_textures` a copy
  is 16 times that, 7.75 MiB for all thirteen. No texture is made.
- **On.** The first view with detail makes two textures for each such image of
  the level and frees its copy (`RM_Detail_MakeWalls`). The shapes have 8
  texels a unit and the plain picture 2, whatever size the picture was
  uploaded in; both have 4 bytes a texel and all their mips, a third more.

| the wall, in units | rows | shapes | plain | both, with mips | the copy |
| --- | --- | --- | --- | --- | --- |
| 64 x 64 | 5 | 512 x 512, 1 MiB | 128 x 128, 64 KiB | 1.42 MiB | 16 KiB |
| 64 x 128 | 3 | 512 x 1024, 2 MiB | 128 x 256, 128 KiB | 2.83 MiB | 32 KiB |
| 128 x 128 | 5 | 1024 x 1024, 4 MiB | 256 x 256, 256 KiB | 5.67 MiB | 64 KiB |
| all thirteen | 13 | 31 MiB | 1.94 MiB | 43.9 MiB | 496 KiB |

A level makes the textures of the rows it loads, and the table has pictures of
two units, so no level of the game has all thirteen. The rust and the plate
under it, which all walls share, are two more textures of 512 x 512, 2.67 MiB
together. While a wall is baked, about three times its shapes are held for a
moment beside them, 12 MiB for the largest wall, one wall at a time.

## What is tested

`tests/unit/test_rm_relief.c` walks the table by its index: the raw count of a
row's rivets fits the 32 that a draw can hold (what the draw is told is cut, so
one too many would only be missing), each lies on its plate, the file's size is
the one its width and height give, another sum is refused. Each row's pictures
are made from a wall of chance at its own size and at four times that, and come
out alike. It holds the heights to their range and to the repeat of the picture,
the holes to their places and their black, a slot that two textures share to one
depth on both sides of the seam, the painted bolts to being gone, and
no wall of one colour to being paler than it was. `tests/check-ref-metal.sh`
builds it alone with 20 mutants, a 33rd rivet in the first row and in the last
among them, and each must be refused by its own line.

How it looks is judged by eye, and the steps into the wall have no test.

## Left as it is

- `grate1_1`, `grate1_2` and `grate1_4` meet `ggrat4_1` in `base2` at a strip of
  slots too and have no row: theirs is flat, so from the side the halves of a
  slot do not meet there. Under and over `grate2_2` they do.
- The wall's outline stays flat: a bar does not stand out of a corner.
- No shape throws a shadow on another. The depth and the corners are darker, from
  whatever side the light comes.
