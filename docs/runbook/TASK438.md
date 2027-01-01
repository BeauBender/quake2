# TASK438: a round head and round forearms, tried on the infantry soldier

Card: TASK438 (#1834). The setting: `r_md5_round` in `doc/040_cvarlist.md`, off by default. The rule: `rm_md5round.c`; where a
model gets it: `RM_MD5_Load` in `rm_md5.c`. This is a trial on one soldier. The owner looks at the pictures before any other
monster follows, and the looks with ray tracing are checked on a Mac that traces rays.

## What it does

With `r_md5_round 1` the infantry soldier's MD5 is loaded with a round head and a round left forearm. Each triangle of a round
part is cut into four, twice, and the vertices are placed by Loop's rule. The rule runs on each skinned frame's own places: a new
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
so the part is round up to its end and meets there what it met. The second cut moves the file's points in again, by 0.16 units at
most in the infantry's bind pose. The whole model's volume grows by 0.11 percent there (8 cubic units, all of it in the head and
the forearm); the unit test holds "no smaller" on a ball and a tube.

## What was measured

- The infantry: 1,152 vertices and 1,610 triangles in the file, 2,548 and 4,330 round.
- A program outside the repository skinned every one of the 264 frames of the soldier's animation, made it round and looked for
  sides that lost their other triangle. By the points, the round shape has the 12 open sides the file has and no other. In no
  frame was a vertex apart from the point it belongs to. In 219 frames the sides were also compared by the bytes of their places:
  the file's own 12 and no other. In the other 45 the file folds the head into one point (the `md5scale` of the head shot off),
  where places tell nothing apart; the round head is folded into that point with it. With one vertex moved by 0.004 units the
  program reported open sides, so it sees them.
- The unit tests do the same on dolls made in the test, in 24 poses with every joint turned on its own
  (`tests/unit/test_rm_md5round.c`), and `tests/unit/test_rm_md5load.c` holds the setting: off is the file's frames to the byte,
  and so is every model but the game's infantry.

## Tried and dropped

- TASK415's split (new vertices on a curve through the file's points, which stayed): the owner could hardly see it.
- Both forearms by the name `lowerarm` alone: the gun's muzzle bulged and its texture was stretched. Hence the hand.
- One cut alone: most of the gain, at 284 more vertices a soldier in place of 1,396, but in the close picture of the head the
  corners at the temples and the crown can still be made out. Two were kept for the trial; the owner may prefer one.
- The points where a part ends left out of the move before the cut: the forearm, which has only a few points between its elbow and
  its cuff, hardly changed.

## Not measured, and open

- The cost. The setting adds 1,396 vertices to each infantry's draw and to its skinned frames; no frame time was taken (moved to
  #1805 with the other effects).
- *Enhanced* and *Ray traced*: the host test holds that the ray-traced scene gets the triangles and places the raster draws. No
  picture was taken in these looks.
- The upper arms, the fist and the legs are as angular as before, by the card's scope.
- A crowded view: a round infantry needs more of the frame ring; one without room is drawn from its MD2, as any MD5 is (FIX357).
