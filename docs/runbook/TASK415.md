# TASK415: rounder models, four times the triangles

Card: TASK415 (#1788). The setting: `r_md5_round` in `doc/040_cvarlist.md`. The split: `rm_md5round.c`; the choice of each view:
`RM_MD5_RoundView` in `rm_md5.c`.

## What it does

At 2 every edge of an MD5 model is cut at its middle when the model loads, so a triangle becomes four. The new vertex lies on a
curve through the edge's two ends that stands at right angles to the model's normals there. At 1, the default, nothing is made
and the models are as their files have them. Splits of 9 and 16 were tried and left out: they added hardly anything to see and
needed several times the memory.

## A crowded view

All models of a view are rounder or none. A view whose models do not fit in the frame ring, or need more skinning than one view
may have, is drawn as the files have it. The next views stay so until 30 in a row needed at most seven eighths of both rooms, so
a fight at the limit changes the shapes once and not at every view. A skipped frame counts for nothing, and another map starts
afresh. The unit test plays works round the limit through the rule; the host test does so with the ring and the skinning.

The room was made for demo1: its busiest view has 63,622 triangles at 2 (counted on 2026-12-30). demo2's busiest view is not
counted yet, and no large fight is. The delay does not depend on either count.

## Gaps

A program outside the repository played every frame of the 135 models of the detailed set (7,993 frames with the bind poses)
through the split. A side that two triangles share, by the bytes of its places, was still shared in both of its halves in every
frame. With the new vertices moved by up to 0.004 units on purpose the program reported gaps, so it sees them.

Where two parts of a model touch without a point in common, it found sides that bent in one part and not in the other: 0.058
units apart in the gunner, 0.027 in one weapon. Such a side now stays straight in both. What is left is one side of the super
shotgun in the hand, whose parts are 0.018 units apart in the file and whose middles are 0.018 further apart.

## Memory

| | 1 | 2 |
| --- | --- | --- |
| Shapes of the 25 models that demo1 loads | none | 3.2 MiB more |
| Shapes of the 36 models that demo2 loads | none | 4.8 MiB more |
| Frame rings, three frames | 6 MiB more than before | the same |

The shapes are added up from the sizes of their arrays. The rings went from 8 to 10 MiB a frame for every player, also at 1 and
with `r_md5 0`. The skinned frames are held to 64 MiB at either value.

## Speed

Not measured on this code yet. The records of 2026-12-30 are from an earlier build of this branch, which could also split into 9
and 16, and are not repeated here. The card's 60.05 and 60.25 frames a second come from another build again.

## Who can set it

A server can set `r_md5_round`, as it can `r_md5`. A change makes the shape of every loaded model again, within the limits of a
load. That was left as it is.
