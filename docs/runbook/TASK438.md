# TASK438: a round head and round forearms, tried on the infantry soldier

Card: TASK438 (#1834). The setting: `r_md5_round` in `doc/040_cvarlist.md`, off by default. The rule: `rm_md5round.c`; where a
model gets it: `RM_MD5_Load` in `rm_md5.c`. This is a trial on one soldier, and its look was approved before any other monster
follows: on 2027-01-01 the owner gave the approval of looks to the session on a Mac that traces rays, and that session approved
this one from a description in words and numbers and from frames that it drew itself ("The looks", below).

## What it does

With `r_md5_round 1` the infantry soldier's MD5 is loaded with a round head and a round left forearm. A triangle of a round
part is cut into four, twice, so most give sixteen; one with a side that is kept gives fewer. The vertices are placed by Loop's
rule. The rule runs on each skinned frame's own places: a new
vertex has no weights of its own, so nothing is made up about how it hangs on the joints, and every frame is right, not only the
stand. The texture coordinates are fixed at the load: the file's vertices keep theirs, a new vertex has the middle of its side's
two ends, and the place of a vertex depends on the frame's places alone, so the skin does not swim.

Which triangles are round is read from the loaded file: a vertex belongs to the joint that holds most of its weight, and a
triangle is round when its three vertices belong to a round joint. The source holds four words and no list of vertices, triangles
or places: a joint with `head` in its name is round, and a joint with `lowerarm` or `forearm` in its name is round when a joint
whose name ends in `hand` hangs on it. The soldier's right forearm is its gun and carries the gun's handle, so it stays. The
source also holds the model's name, `models/monsters/infantry/tris.md2`: no other model is made round, and the infantry only when
its MD2, its skins and its MD5 are the game's own by size and checksum (the lists of FIX575 and FIX577).

## Edges

A side of a triangle is cut only when it lies between two round triangles that meet at less than 60 degrees in the bind pose. Every
other side is kept: it is not cut, and its two ends stay where the file has them, to the byte, in every frame. That holds the
edges of plates and blades, the side of one triangle alone or of more than two (a sheet drawn from both sides), and everything
that is not of a round part. A triangle with one or two cut sides becomes two or three triangles, so no vertex lies in the middle
of a neighbour's side. Vertices that share a place by their weights (a seam of the texture) are moved as one point and get new
vertices at one place.

Not done: two parts that touch without a point in common, where a side bends in one part and stays straight in the other. The
infantry has no such place (no two points of different weights within 1/32 of a unit in its bind pose); TASK415 found some in
the gunner and in one weapon, so the next monsters need that rule.

## Volume

Loop's rule alone pulls every point towards its neighbours, and a head gets smaller. So before the first cut the points of a round
part are moved out, by four passes of what the cut would take from them, and the cut brings them back to where the file has them.
The points where a round part ends (the neck, the elbow, the cuff) are moved out with them for the cut and then put back exactly,
so the part is round up to its end and meets there what it met. The second cut moves the file's points in again, by 0.15 units at
most in the infantry's bind pose. The whole model's volume grows by 0.11 percent there (8 cubic units, all of it in the head and
the forearm); the unit test holds "no smaller" on a ball and a tube.

## The picture stays where it was

The first try moved each vertex to Loop's place and left the texture coordinates as they were. Loop's rule moves a vertex out of
the surface, which is the rounding, and along it, and the part along it slid the surface under the painted face: the lower edge
of the brow got notches, and the mouth and the folds of the cheeks got waves. Now a vertex keeps, of its move, only the part along
the round shape's normal at its place (`round_along`). Its texture coordinate belongs to a place on the file's triangles, its own
or the middle of a side, and it now stands straight above that place. This is done for each frame, in room that the load
allocated; vertices at one place move as one, and a vertex that the cut did not move keeps its bytes.

Measured on the real model in its bind pose, by a program outside the repository: each round triangle of the head is sampled at
seven places; a sample's texture coordinate is compared with that of the nearest place on the file's own triangles, in texels
of the 256x512 skin. A line of the picture that runs across, as the brow and the mouth do, strays by the part along `v`.

| | first try: mean, worst | now: mean, worst |
|---|---|---|
| the face (the triangles that look forward), 8,848 samples | 0.21, 0.87 | 0.02, 0.18 |
| a band at the brow, along `v` | 0.16, 0.59 | 0.01, 0.05 |
| a band at the mouth, along `v` | 0.08, 0.39 | 0.01, 0.13 |
| the crown | 0.28, 0.97 | 0.03, 0.18 |

The bands are heights of the head (50 to 68 percent up, 15 to 32), not lines found in the picture. The unit test
`rm_md5round_picture_stays` does the same on the doll's head in five poses: 0.66 texels at most, and 3.8 with the whole move.
What is left is the difference between "above" along the round normal and "nearest" on a flat triangle.

Two things the change did not touch, which are the file's shape and stay. The crown is flat: the file has a shallow cap there,
0.6 units high over about 4, and the rule keeps the file's points. And at ear height each side of the head has a small point,
seen from the front: it is the file's own corner (28 degrees at 37 percent of the head's height, the same in both outlines, and
the cut moves that point by 0.000), and it is also a place where the round part ends, so the rule holds it there as well.

## A head that is folded away

In 45 of the 264 frames (the two deaths with the head shot off) the file's `md5scale` gives the head's joint no size. What is
left of the head lies within 0.77 units, most of it at one place, and the normals of what the cut makes there are rounding
errors. Nothing of that is seen, but for a shell: a shell stands four units along each normal, and around such a head it was a
ball of splinters. A player can meet it: a medic killed while it revives an infantry leaves its red shell on the body.

So a frame is asked which vertices it folds away (`rm_md5_round_fold`): a vertex of the file when the joint that holds most of
it has a scale of at most 1/256 in that frame (`RM_MD5_ROUND_FOLD`; the game's file has 0 there, and a scale next to 0 gives
the same splinters), and a new vertex when an end of its side is folded. Those get the file's place and the file's
normal, a new one the middle of its side's two ends' places and normals (`rm_md5_round_folded`). The shell around a triangle
that is all folded is then a piece of the shell around the file's triangle. A frame that folds nothing is made as before.

The walk over the real model, with the shell on: the area of the shell around the triangles that have a folded corner is, in the
frame where it is largest, 235.9 square units for the file's shape, 11,858.0 for the round shape before this, and 235.9 now; in
no folded frame is the round shape's more than the file's, to four decimal places of their ratio. The other 219 frames fold
nothing, and what the cut gives is what it gave before the fix: one hash over the places of all 264 frames, the triangles, the
texture coordinates and the points is the same from the sources of both commits. No picture of a shell around a dead
infantry was taken: no console command puts a shell on a corpse. The unit test `rm_md5round_folded_part_has_the_files_shell` holds the round shell to the file's and one part in a
hundred on a doll whose head hangs on two joints; the hundredth is for the triangles at the neck, which have corners that are
not folded and stand where the round shape has them.

## Whose infantry is made round

The game's own alone: the MD2 is the game's, the MD5's mesh and animation are in the list of the re-release's files by size
and checksum (its `.md5scale` is not in the list, so a mod's own does not keep the infantry from being made round, and its
folds are followed), and no image under a name of the MD2's skins or of the MD5's is somebody's own. A repainted skin was painted for the file's shape and
is seen on it. The list tells the game's file from another and is no protection against a file made to match, so the cut is
written for any model that the parser accepts; `rm_md5round_broken_shapes` gives it shapes that no model should have.

## A crowded view

A frame of the round infantry counts 20,778 units of work, against 4,446 for the file's shape. The frame cache starts at
most `RM_MD5C_WORK` (2,097,152) units of new frames in one view, so one view starts at most 100 new frames of the round
infantry, where the cache's bytes would allow 274 (61,152 bytes each of 16 MiB). Those beyond that are drawn from the MD2 in
that view, as every model beyond the cap is. No view with so many was drawn.

## What was measured

- The infantry: 1,152 vertices and 1,610 triangles in the file, 2,548 and 4,330 round.
- A program outside the repository skinned every one of the 264 frames of the soldier's animation, made it round and looked for
  sides that lost their other triangle. By the points, the round shape has the 12 open sides the file has and no other. In no
  frame was a vertex apart from the point it belongs to. In 219 frames the sides were also compared by the bytes of their places:
  the file's own 12 and no other. In the other 45 the file folds the head away (the `md5scale` of the head shot off): what is
  left of it lies within 0.77 units, and places tell little apart there; the round head is folded with it. With one vertex moved
  by 0.004 units the program reported open sides, so it sees them.
- The unit tests do the same on dolls made in the test, in 24 poses with every joint turned on its own
  (`tests/unit/test_rm_md5round.c`), and `tests/unit/test_rm_md5load.c` holds the setting: off is the file's frames to the byte,
  and so is every model but the game's infantry.

## The looks

- *Stock*: nine pairs, off beside on, from one place in `base1`: front, side and behind from 100 and from 250 units, the head
  and the forearm close, and five frames of the attack. The head's outline is round from each side, and the face is where it
  was. The crown is softer and stays flat; the small point at ear height is as it was. The forearm is a little smoother.
- *Enhanced* and *Ray traced*: on 2027-01-01 a Mac that traces rays drew every frame of `demo1` and `demo2` at `0` and at `1`,
  at the commit before the shell's fix, and in each look the four places that differ most were looked at: the outline of the
  head smooth, the light on it without a hard edge, no gap at neck or arm, brow and mouth where they were, the forearm hardly
  different. The unit test holds besides that the ray-traced scene gets the triangles and places that the raster draws.

The pictures are made from the game's files and are in no commit.

## Tried and dropped

- TASK415's split (new vertices on a curve through the file's points, which stayed): the owner could hardly see it.
- Both forearms by the name `lowerarm` alone: the gun's muzzle bulged and its texture was stretched. Hence the hand.
- One cut alone: most of the gain, at 284 more vertices a soldier in place of 1,396, but in the close picture of the head the
  corners at the temples and the crown can still be made out. Two were kept for the trial; the owner may prefer one.
- The points where a part ends left out of the move before the cut: the forearm, which has only a few points between its elbow and
  its cuff, hardly changed.
- For the sliding picture, the texture coordinates smoothed with the weights of the places and held at the picture's seams: not
  built. The head's picture is made of small pieces, and with the move before the cut a point's place depends on points four
  sides away, so a seam reaches all but a handful of the head's triangles (14 of 16,268 samples were free of one; those strayed
  by 0.05 texels). It would need tables for each piece of the picture, and the rule above was enough.
- For the same, the file's own points held in place (no move before the cut, none in it): the face strayed as before (0.20
  mean, 0.73 worst), and the model lost 0.12 percent of its volume, since the new vertices of a bulge then lie inside it.

## Not measured, and open

- The cost. The setting adds 1,396 vertices to each infantry's draw and to its skinned frames, and each skinned frame of one
  now also takes a pass over its 4,330 triangles for the normals; no frame time was taken (moved to #1805 with the other
  effects). The frame cache's count of work for a view (`RM_MD5C_WORK`) takes the round shape in: its vertices, its triangles
  twice, and the neighbours that each pass reads (`rm_md5_round_work`).
- The program that walks the 264 frames of the real model is not in the repository: with its shell areas it is about 160
  lines of C and a script, more than its use for the next monster was judged worth here. It reads the model from the game data
  when it runs and holds nothing of it.
- The sliding of the picture was measured in the bind pose and on the doll's poses, not in each of the 264 frames.
- The head's shadow on a wall in *Enhanced* and *Ray traced* was not looked at, on purpose.
- The upper arms, the fist and the legs are as angular as before, by the card's scope.
- A crowded view: a round infantry needs more of the frame ring; one without room is drawn from its MD2, as any MD5 is (FIX357).
