# TASK429, first part: the rivets of the metal wall

With `r_detail 1` the rivets of `e1u1/metal2_1` are forged heads that have the
plate's wear. [TASK432](TASK432.md) drew them as smooth parts of a ball in one
colour with one round glint, and the owner called them cartoonish and too
perfect. This part is the rivets of that one wall; the other walls come after
it. `r_detail 0` is untouched, and no setting was added.

## A head by its number

Each rivet has a number of its own, from its panel's number and its place in the
row (`mtl_detail_rivet_own`), so it is the same rivet from every side and on a
door that turns. From the number come, in `common/mtl_detail_math.h`:

- **its state**: 4 in 100 are gone and left a rusty hole, 5 are worn flat to a
  low stub, 21 are rusted over, 20 are rubbed bright, 50 are as they were
  forged. Of those that are not worn flat, 13 in 100 have a piece broken off,
  along a ragged line;
- **its size**, 0.86 to 1.16 of 1.6 units, and its place, up to 0.3 units off,
  as TASK432 had it;
- **its outline**, which is no circle: it leaves the circle twice and three
  times round, by up to a tenth of the radius together;
- **its height**: a crown that is nearly level over a quarter to a half of the
  radius, then a shoulder that gets steeper down to the foot. The middle stands
  two fifths of the radius over the plate at most, where the highest of
  TASK432's parts of a ball stood over a half, and the head leans a little, as
  one that was driven askew;
- **the hammer's marks**: three shallow flats, each leaning its own way, longer
  across its lean than along it, and with no edge.

The holes and the streaks of rust below a third of the rivets are where TASK432
had them: the number and their shares are the same.

## Its wear

The raster paints it (`rm_gb_rivets` in `rm_gbuf.metal`):

- Its steel is between the plate's colour at that place and the bare metal's
  mean, each head in its own tone.
- It has grit of its own: a piece of the rust's picture, read much finer than on
  the plate and at a place of its own, gives it lumps, pits that are darker, and
  a colour that changes. Up close that piece is sharp where the plate's own
  detail is already blurred.
- The plate's rust goes on over it, in the plate's own tone, and the plate's
  fine lines and scratches cross it at half their strength. Rust gathers at its
  foot, on the plate and on its side, on most heads and more below than above,
  in a ragged band. On a head that is as forged rust has crept up from one side
  and sits in the pits first. A break is rusty.
- It is rubbed in a patch over the crown, which lies off the middle and has a
  shape of its own: there the rust is gone from the high places first, and the
  steel is lighter. Rust on a head ends in an edge, as the plate's does.
- Dirt lies in the gap round it, ragged, for each head of its own width and
  darkness, and more below than above, in place of the even dark ring. Its
  shadow on the plate is as short as the head is low.

## Its light

The light that is painted on it, from above and the left as on the wall's own
picture, is dull now: no painted glint. The crown is lighter than the sides. A
glint is the lights' own (TASK430's shine, on the bump). A head is no polished
plate: bare, it has a satin shine that the marks, the lumps and the plate's lines
break up, and a rusty one has none.

The whole head has one dullness, and its shine changes only where its rust ends.
*Ray traced* has four steps of polish for a pixel, and up close it does not
scatter them, so every slow change of the polish over a head came out as a line:
a ring round the crown, then a patch like a sticker.

## Near and far

Nothing of this is drawn where TASK432 drew no rivet: the heads fade with the
size of a texel on the screen, and far away the wall's own painted rivets are
back. The head's edge is as soft as a pixel is wide, and its grit is read from
the mip that fits the pixel, so nothing on it is finer than a pixel.

## What is tested

`test_detail_rivets` (`tests/metal/rm_rtdir_test.c`) walks 400 panels of 29
rivets as the raster numbers them: each has its own number; the states come in
their shares; two in a row differ in size by a third of the range in the mean; every outline keeps within a tenth
of the radius and none is a circle; the head ends at its outline, and before it
where a piece is broken off; the crown has a quarter of the foot's lean at most
and the head is no higher than two fifths of its radius; and no place gives what
is no number: the very middle, a place far off, a place or a blur that is itself
no number. `tests/check-ref-metal.sh` leaves each rule out once (ten mutants of
the header) and the test must refuse each by the line that is its own.

How it looks is judged by eye. The painting has no test of its own. The check
does hold the shader to what TASK432's note in the header asks: no instruction
of the built library may assume that a value is a number, so a product with two
constants is written out.

## What was looked at

On an M6, 2027-01-01, in `base1`, TASK432's engine against this one's, in
*Enhanced* and in *Ray traced* (`r_presentation 1` and `3` alone, with the
settings as the engine starts), in a window of 1280x720: two seams from 26
units, where a rivet is as large as on the owner's iPad picture, each also from
a step to the side; a seam from 96 units, plain and enlarged; six panels from
300 units. Eleven rounds of pictures. What the first ones showed, and what was
changed for it:

- The heads were darker than the plate and flat as coins. The painted light was
  made stronger and the shoulder broader.
- The rubbed crown was a ring, and a hammer's mark a second one. The patch got a
  shape and a place of its own, and the marks lost their edge.
- In *Ray traced* the heads had stickers of shine (see above).
- The dirt round a head was a drawn line. It is ragged now, and thin above.

The pictures, before beside after, are the owner's and stay outside the
repository.

## What was measured

Nothing was timed: the frame rate is left for later, as the ticket says. A head
costs one more read of the rust's picture for a pixel on it or close by.

**Off is the picture of TASK432.** 689 frames of `demo1` at 640x480 with
`r_detail 0`, in *Enhanced* and in *Ray traced*, TASK432's engine against this
one's, five runs each: 688 frames are the same to the byte in every run. The
last frame comes out in several ways with one engine alone
([TASK420](TASK420.md)): in four of those runs TASK432's engine drew it in two
ways in *Enhanced* and in three in *Ray traced*, this one in three and in four,
and each look has a way that both engines drew.

**On, the demo's frames change as little from one to the next as before.** The
demo sees the wall up close in its last 75 frames, and no others differ between
the two engines. The mean difference of a frame from the next over those
([TASK419](TASK419.md)'s measure, 0 to 1): 0.027972 before and 0.027921 now in
*Enhanced*, 0.027855 and 0.027812 in *Ray traced*; the middle and the stillest
tenth are the same to five places.

**The wall's brightness.** The mean of each whole picture, of 255, before and
now: at the two seams from 26 units 11.7 and 11.7, 21.1 and 21.4 in *Enhanced*,
9.0 and 8.7, 22.9 and 22.8 in *Ray traced*; from 96 units 16.2 and 16.2, 10.2
and 10.2; from 300 units 26.8 and 26.9, 30.1 and 30.1. Two runs of one engine
give these means within 0.02 of each other. So the darker seam is 3 in 100
darker in *Ray traced*, the lighter one 1.4 in 100 lighter in *Enhanced*, and
the others are within 1 in 100.

## What is left

- The other walls, and the seam and the plate of this one, are as TASK432 left
  them.
- From 96 units the heads are less plain than TASK432's balls were, and than the
  painted rivets are from 300: most of all in a dim part of a wall, where a
  rusty head on rusty plate is found by its shadow and the rust at its foot.
- In *Ray traced* a bare patch on a head glints hard under a lamp: the four
  steps of polish are TASK430's, and are the same for the plate.
- Of what moves, only the walks and demos of the last section were looked at by eye.
- The frame rate.

## Measured again with the other tickets

Made on the branch that holds all of these tickets, *Ray traced*. A step is the mean change of a picture to the next, in
levels of 255. Where a run with the setting off was made twice, the two were the same to the byte, but for the pool of
waste2.

- **A walk past the mossy grate and one past a rock** (base2, 1280x720, 1/60 s a picture, 240 pictures, `r_material 1`).
  `r_detail` from 0 to 1: the mean step goes from 0.580 to 0.609 at the grate and from 1.089 to 1.227 at the rock. With
  MetalFX's denoiser from half size: 0.352 to 0.334 and 0.333 to 0.410. At most 5 pixels in a million leave their colour
  and are back in the next picture. Five pictures in a row were looked at for each: nothing crawls.
- **demo1 and demo2 with MetalFX** (640x360, each picture). With its denoiser the mean step goes from 9.118 to 9.202 and
  from 8.466 to 8.522. The largest gain of one step is 5.5, in demo1 at picture 390: the player backs away fast from a
  green slatted wall close by, whose slots are dark now.
- **Sky** (base1): the same to the byte. **Water** (waste2, one picture): in the middle of the pool no pixel differs by
  more than 2 levels; the walls round it do. A second run with 0 differed from the first in 17 of 77 pictures, so this
  pair says less than the others.
