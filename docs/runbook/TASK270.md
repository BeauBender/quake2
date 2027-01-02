# `r_md5 1` draws the re-release's MD5 models in ref_metal (TASK270, slices 1 to 3)

Card: TASK270 (#944), part 3 of 3 of the MD5 models (P3 of
[`docs/plans/high-resolution.md`](../plans/high-resolution.md)). Part 1 is the
parser ([TASK268](TASK268.md)), part 2 the import command
([TASK269](TASK269.md)). Slice 1 is the raster path behind `r_md5`. Slice 2 gives
the ray-traced scene the MD5's shape, so a model casts its own shadow and the Ray
traced presentation draws and lights it from its MD5; it is the section
[Slice 2](#slice-2-the-ray-traced-scene-takes-the-md5) below, and the sections
before it are slice 1's. Slice 3 draws each frame where the MD2 has it and hides the
parts the re-release hides; it is the section
[Slice 3](#slice-3-each-frame-where-its-md2-frame-is). The survey, the sheets' and
the runs' sections after it are slice 1's. [FIX357](FIX357.md) came after the three:
the frame ring's room is asked for before a model is skinned, a pin scenario fails
when its model was not drawn from an MD5, and the card's pins of a monster, an item
and a view weapon, its custom skin and its video.

## Change

- `r_md5` (archived, default `0`, read when a model loads, so a change applies
  after `vid_restart`): registered in `rm_main.c`, documented in
  [`doc/040_cvarlist.md`](../../doc/040_cvarlist.md).
- [`src/client/refresh/metal/rm_md5pure.c`](../../src/client/refresh/metal/rm_md5pure.c)
  and [`header/rm_md5.h`](../../src/client/refresh/metal/header/rm_md5.h): the
  pure part, the C library and `md5.h` alone, linked by the unit suite as it
  ships: the file names, the skin names, the decision to draw the MD5 or the
  MD2 and its reason, the frame map, the index and texture coordinate lists,
  the points a texture seam splits, the two sides of a sheet and their normals,
  the nearest light normal and the lerp.
- [`src/client/refresh/metal/rm_md5.c`](../../src/client/refresh/metal/rm_md5.c)
  and [`header/rm_md5draw.h`](../../src/client/refresh/metal/header/rm_md5draw.h):
  the load, the free, the skins' registration, and the draw's vertices.
- `rm_model.c`: `Mod_ForName` calls `RM_MD5_Load` after an MD2 loaded and its
  skins were found; `Mod_Free` frees the MD5; `RI_RegisterModel` registers
  its skins again. `model_t` (`header/model.h`, internal to ref_metal, not a
  module API) gains `struct rm_md5_s *md5`.
- `rm_mesh.c`: `R_DrawAliasModel` takes its vertices and indices from
  `RM_MD5_Emit` when the model has an MD5 and the entity has no custom skin,
  and `R_MD5Motion` gives the G-buffer the MD5's previous-frame positions and
  normals. With `mod->md5` NULL, which `r_md5 0` always leaves, every line of
  the MD2 path runs as before.
- `Makefile`: `rm_md5.o` and `rm_md5pure.o` in ref_metal's objects (the
  static and iOS builds take the same list), `rm_md5pure.o` in the unit
  suite's.
- Scenarios `models-md5` and `rtprimary-models-md5` (`models` and
  `rtprimary-models` with `r_md5 1`), with their rows in
  [`doc/100_renderpins.md`](../../doc/100_renderpins.md) and the scenarios'
  README.

## The design

**Loading** (`RM_MD5_Load`, under `r_md5 1`): for `<dir>/<base>.md2` it reads
`<dir>/md5/<base>.md5mesh` and `.md5anim` with `ri.FS_LoadFile` (the size is
asked first: an empty file and one over `MD5_MAX_FILE`, 16 MB, are not read, and
each has its own reason, `rm_md5_file_why`), parses them with
`MD5_ParseMesh` and `MD5_ParseAnim`, and pairs them with `MD5_CheckPair`.
`rm_md5_accept` then refuses, in this order, a model with no mesh, an animation
with fewer frames than the MD2, fewer than three vertices (the alias draw,
`rm_alias_region`, takes none under three, so the model would never be drawn),
more vertices than one alias draw holds (`RM_ALIAS_MAX_VERTS`, 16384, and 65535
for the 16-bit index), or more indices (`RM_ALIAS_MAX_INDICES`, 49152).
Each MD2 skin's name gives the MD5
skin `<dir>/md5/<base of the skin name>.png` (then `.tga`), when the md5
directory has it; the base is refused unless it is plain (`A-Z a-z 0-9 _ -
.`, not dot-led), since it comes from the model file. Without an image for the
first skin the model draws its MD2. The tank commander's two skins have names of
their own there ([FIX566](FIX566.md)). The images load through `R_FindImage`,
the normal loader. Every refusal frees what was taken and prints one line,
`r_md5: <model>: drawn as MD2: <why>`, a parser refusal with its file, its
reason (printed with `"%s"`) and its line; an accepted model prints
`r_md5: <model>: MD5 loaded: <vertices>, <triangles>, <meshes>, <frames>
(MD2 <frames>)`, and `r_md5: <model>: drawn from its MD5` after its first draw
([FIX362](FIX362.md)). The MD5 is held by the slot from its allocation on, so a
drop in `R_FindImage` frees it with the slot (`Mod_Free`).

**Frames**: MD5 frame N stands for MD2 frame N (slice 3 changed this for three
models, and moves some poses). The entity's
frames are bounded by the MD2's count first, as for an MD2, and the MD5 has at
least that many.

**Drawing** (`RM_MD5_Emit`): both frames are skinned on the CPU
(`MD5_FrameJoints` and `MD5_SkinMesh`, every mesh one after another), and the
positions are lerped as gl1's `R_LerpVerts` lerps an MD2's:
`rm_alias_lerp_setup` with a scale of 1 and a translate of 0 gives `move`,
`frontv` and `backv`, so the old frame is moved by the origin delta exactly as
the MD2's is; a shell is pushed out 4 units along the current frame's
normals. The colour is gl1's: `rm_alias_color` of `rm_shadedot(row, n)`,
where n is the light normal (of `anorms.h`'s 162) nearest to the skinned
normal, and the same shadelight, shells, minlight, gamma and alpha. The
vertices and the meshes' triangles go to the same `rmb_draw_alias` with the
same cull mode, depth range, blend, weapon projection and pass mode, and the
shadow (`R_DrawAliasShadow`) projects these vertices. The skin is the MD5's
image of the MD2's skin index (`rm_alias_skin`), the first MD5 skin when the
md5 directory lacks that one; an entity with a custom skin (`e->skin`, a
player's) draws the whole MD2. If an image did not load, or a frame cannot be
skinned, that draw is the MD2's.

**Points and texture seams** (`rm_md5_points`, `rm_md5_point_normals`): an
md5mesh vertex has one texture coordinate, so a point on a texture seam is
stored as two vertices or more, and `MD5_SkinMesh` sums a normal over each
one's own triangles. Left so, a shell opens along every seam (the copies of a
90 degree edge are pushed 5.66 units apart) and a lit model creases there.
`RM_MD5_Load` finds once which vertices are one point: those whose weights (the
count, and each one's joint, bias and position, in order) are equal, and which
are therefore at the same place in every frame. Each frame then sums the
triangles' normals over the points, weighted by area as `MD5_SkinMesh` weights
them, and gives every copy the same normal: the shade dots, the shells and the
G-buffer all read it. `MD5_SkinMesh` is unchanged. What the 135 imported
models show (a local probe over all 7858 frames, with the shipped functions):

- 30182 points have copies, 66283 vertices in all, and every model has some.
  Before, 29994 of them opened by more than half a unit under a shell in some
  frame, by 8 units at the most; now none opens but the 81 where the two sides
  of a sheet meet (below), and no vertex without a copy changed by a bit.
- Equal weights, not equal places, name a point. 166 pairs of vertices are
  within 0.01 units of each other in the bind pose with other weights, and 53
  of them part in some frame, by up to 26.6 units (the gunner, the brain, two
  weapons): parts that touch, not one point. They keep their own normals, and
  so does a hard edge between points that are not equal.
- The points are found across the meshes. A weight names a joint of the model,
  not of its mesh, so equal weights in two meshes are one point too. One
  imported model has two meshes (`weapons/g_rail`), and 16 of its points are
  in both: kept apart, its shell would open along that line.
- Where the sum cancels, below a thousandth of the summed lengths (two faces
  folded back to back), all the copies take the first one's own normal. No
  imported model does so in any frame, now that a sheet's sides are apart.

**Sheets drawn from both sides** (`rm_md5_sides`): a fin or a flap with a front
and a back on the same points has two vertices a point with equal weights and
opposite normals. One normal there is wrong for one side, and the side it was
right for was chosen point by point, by the lowest-numbered vertex or the larger
area, so the corners of one triangle could face opposite ways. `RM_MD5_Load`
skins the bind pose once and splits such a point: one point for each side, and
one for the vertices that face neither way (the body the fin stands on). Two
vertices face opposite ways within 2.6 degrees (a dot product below -0.999), and
the two sides must also reach two points or more in common. Two faces that only
meet back to back at an edge or a corner, as five points of the imported models
have them, are no sheet, and their seam stays closed. The two sides may be cut
into triangles along other diagonals. A side that a texture seam crosses along a
fold opens at that seam under a shell, because only the exact opposite is told
apart from "neither way"; no imported model has one.

The look at one point costs the square of its vertices, so a point of more than
64 is left whole. Without that bound a 743 KB file within every other cap, all
its vertices at one point, held the load for 1.0 to 1.9 s (the review's
measurement of the shipped function at -O2 on an M6); with it the worst shape
found, 256 points of 64 vertices, takes about 0.3 s. The imported models have at most 12 vertices at a point.

Measured by a local probe over the same models and frames, with the shipped
functions. A triangle opposes when its corners' `MD5_SkinMesh` normals agree
(each pair's dot product above 0) and two of its final normals do not (a dot
product below 0) in some frame:

| Opposing triangles, of 111,166 | Before | After |
| --- | --- | --- |
| a side of a sheet, at a split point | 68 | 2 |
| another face, at a split point | 8 | 3 |
| elsewhere | 16,436 | 16,436 |
| all | 16,512 | 16,441 |

- The load splits 81 points (two of them twice), 80 of the flipper and one of
  the gekk, and no other model changes. At every other point the copies still
  hold the same normal to the bit, so no seam opens there.
- The two left on a sheet are the gekk's. One corner is at the split point, and
  another is at a point whose sides are 8 and 20 degrees from opposite, which is
  not split. The flipper's three are other faces, whose opposing corner is at a
  point that is not split.
- The 16,436 elsewhere come with closing the seams, at hard edges and on thin
  parts. A point takes the sum of its faces, so a box's corners lean out along
  its diagonals, and two at the ends of one face's diagonal are 109 degrees apart.
  Such a box cannot have both a closed shell and corners that agree on each face.
  The closed shell was kept.
- A split point's two sides part under a shell, each pushed out on its own side,
  and part from the body at the fin's root.

The scratch is one static array of the draw's vertex cap. The load's sort and
its split take one allocation each, freed before they return, and a draw takes
none.

**The G-buffer** (`R_MD5Motion`, `RM_MD5_Extra`): the matched entity's
frames, bounded as `R_AliasMotion` bounds them, skinned and lerped with its
own origin delta and angles, give the previous-frame positions (this frame's
when there is no match); the normals are the two frames' skinned normals
lerped by `backlerp` (`rm_md5_normal_lerp`, as `rm_gb_alias_normal` lerps the
MD2's light normals), not the quantized ones.

**Winding and texture coordinates**, measured by the local survey (below) on
the 123 imported models that have a 1997 MD2: the MD2's triangles as
`rm_alias_emit` emits them and the MD5's triangles in the parser's order have
the same sign of volume at frame 0 in all 123 (both negative), so the MD5's
indices are used as they are. The MD5's texture coordinates are used as they
are: sampling each skin at a vertex and at the nearest MD2 vertex, the mean
colour difference is lowest as is in 7 of 8 models checked (soldier 20.5
against 25.3 with v flipped and 25.1 for a shuffled pairing; gunner 16.7, 31.3,
31.7; infantry 18.1, 29.3, 30.2; v_machn 23.9, 33.3, 32.7; g_shotg 30.6, 32.8,
37.1; armor jacket 13.9, 25.8, 22.4; barrels 12.6, 20.9, 14.9). The eighth, the
large health box (a 12-triangle MD2), pairs too coarsely to say (55.9, 43.5,
56.5). The positions are in the MD2's model space: frame 0's box of each MD5
is within 6 units of its MD2's on every side, but for five models (before slice
3):
`monsters/flyer`, `monsters/mutant`, `weapons/v_etf_rifle`, `weapons/g_shotx`
and `ammo/am_flechette` (the survey below).

**Limits**: the MD5 path never touches `s_lerped` (`RM_MD2_MAX_VERTS`, 2048):
its own arrays are `RM_ALIAS_MAX_VERTS` long, the alias draw's own cap, which
`rm_md5_accept` holds the model to. The largest imported model has 3089
vertices (TASK268); the largest drawn in the runs below has 1413.

Every draw of a frame shares one 8 MB ring (`RMB_RING_BYTES`, one for each frame
in flight). A draw takes 48 bytes a vertex and 2 an index, and a G-buffer view 32
more a vertex. The largest model drawn below (1413 vertices, 2072 triangles)
takes 78 KB, 123 KB in a G-buffer view: about 100 such draws fill the ring, or
66. The largest imported one (3089 vertices, 3258 triangles) fits about 50
times, or 31. The world's moving parts, the effects and the 2D drawing use the
same ring, and a shell is a draw of its own. The MD2s take it too, with fewer
vertices. Until FIX357 a draw that did not fit was left out of that frame, an MD5
like any other. Now an MD5 that has no room is its MD2 for that frame, and the
MD5s leave the last 2 MB to the rest ([FIX357](FIX357.md)); `metal_stats 1`
counts those entities, and the draws that still do not fit.

In slice 1 the skinning was done again for every draw, on the CPU. A model at the
caps (16384 vertices) cost about 2.6 ms for a draw, and 3.6 ms for the G-buffer's
previous positions and normals. The review measured both once, on a busy host,
so they tell the size and no more. Slice 2's cache skins a frame once and bounds
the skinning of a view.

## Slice 2: the ray-traced scene takes the MD5

In slice 1 the ray-traced scene held the MD2 under every MD5, and a model the Ray
traced presentation lights was drawn from its MD2 (`rm_md5_drawn`), since a pixel
of the MD5 inside the MD2's hull is in that hull's shadow. Now the scene holds the
shape the raster draws, and that rule is gone.

**One set of positions.** `RM_MD5_Pick` is the one decision, for the raster and the
scene: the MD5 and its image, or NULL for the MD2. `RM_MD5_Lerp` is the one lerp, over
the same cached frames with the same factors (`RM_MD5_Factors`). `RM_MD5_Scene` puts
the entity's positions in the scene's buffer of the frame and `RM_MD5_Emit` in the
raster's vertices. `tests/metal/rm_md5_test.c` links `rm_md5.c` as it ships and
compares them byte for byte, for two entities of one model in different frames,
turned and moved, at other lerps.

**The cache** (`rm_md5cache.c`, the C library alone). A skinned frame depends on the
model and the frame number, so that pair is the key, not the entity: two entities,
a shell over its model, the raster, the scene and the next view's previous
positions all take the same one, and each does its own lerp. A frame asked for
in a view is held until the next view begins (`RM_MD5_View`), so what the scene
got the raster finds. Frames of older views go first, the oldest view's first. A
refusal drops nothing. `Mod_Free` drops the model's frames, so a renderer restart or
a new map leaves none.

**The scene** (`rm_rtscene.c`, `rmb_rt.m`). The instance made of the MD2 becomes the
MD5's: its own buffers and pool key, and its vertices at an offset in one shared
buffer for each frame in flight, not in the raster's 8 MB ring, so the scene cannot
leave the raster without room. The structure is built over those vertices once and
refit after by the code that does so for an MD2, which keeps its GPU lerp. The box
that tells which dynamic lights a model carries (`rm_rts_carried`) is the MD2's grown
by the MD5's vertices.

**Bounds.** The import reads files the engine did not make, so each cost of a frame
has a limit, and a model past one is the MD2 in the raster and in the scene, never
one of each:

| What | Limit | What it holds |
| --- | --- | --- |
| skinned frames held | 512, and 16 MB | 4 frames for each of 128 entities |
| skinning in a view | 2,097,152 units, one a vertex, a weight or a triangle | 7 frames of a model at every cap |
| the scene's vertices in a frame | 4 MB (a buffer for each of 3 frames in flight) | 16 instances of 16384 vertices, or 128 of 2048, the MD2's cap |
| the scene's MD5 triangles in a frame | 524,288 | what 128 MD2s at their cap hold |
| the MD5 draws' part of the frame ring (FIX357) | 6 MB of its 8 MB | 50 draws of 1413 vertices, 4 at every cap |

The last is the raster's. Until FIX357 the raster had no limit of its own: a
draw's vertices were lerped and lit before the ring was asked for room, and the
review drew 128 entities of one model at every cap, with no ray-traced scene, in 127
to 160 ms of CPU a view (single runs on a shared host). Now the ring is asked first
and 4 of those are lerped and lit, the others drawn from their MD2; that view has
not been timed again. Each limit of the table has a test that fails without it.

One case past the limits is not exact: the previous positions of a model whose
older frames do not fit are this frame's, so it has no motion of its own in that
frame. A shell follows its model since FIX357: refused with it, by the scene or by
the ring.

The pool of structures (256 entries, for MD2s and MD5s) keeps an entry after its
model was last seen, as before. An MD5 at the caps has about four times the
triangles of an MD2 at its cap, so the most the pool can hold grows by as much,
from about 98 MB to 393 MB on the M6 (the review's probe of a structure's size);
it is freed with the map's models.

### What each effect's rays do

The offsets are unchanged. They were chosen for the true surface, which an MD5's
pixel now is.

| Effect | Where the ray starts | The model it starts on | The view weapon |
| --- | --- | --- | --- |
| dynamic-light shadows | 0.5 units and a depth term off the surface, world pixels only | not started on a model; a model that carries the light is passed | met only with `r_rt_gunshadow 1`, and then in the shape drawn |
| AO, sun | the same, world pixels only | not started on a model | passed |
| water reflections | the same, from the water | not started on a model; a model the picture does not show is passed, by the depth at the hit | passed |
| Ray traced presentation, a model's pixels (lights, sky, sun, bounce) | the same, along the MD5's normal in the G-buffer | met, so the model shadows itself; for a dynamic light, not one it carries | passed |

A translucent model is in the scene and stops a ray as a solid one, MD2 or MD5
(`rm_rt_instances` leaves out shells, sprites, beams and the weapon, not these).
That is as it was. The reflections take a model's colour from the picture where the
hit is at the picture's depth, and that depth is now the same shape's.

### Runs

The code of `src/client/refresh` is the same from 192594533 to slice 2's last commit
but for a comment. Recorded on 2026-12-12 by this branch's build at 192594533 (release) and the build
of `origin/main` at 5521c0709, as slice 1's runs: `PINS_SEED=12345`, 640x480, 23 frames
a scenario of `demo1.dm2`, the 605 imported files beside the binary for `r_md5 1`.

**`r_md5 0`.** Every scenario that draws a model, sets an `r_rt_*`, `r_presentation` or
`r_metalfx` cvar, and `world`, `dlights` and `hud2d`: 55 scenarios, 1265 frames, 0 differ in
a byte from `main`'s. `iq-b` is one of them, and shows nothing: it is not repeatable
(slice 1's runs), and here both records happened to agree.

**`r_md5 1`:**

| Scenario | Against | Frames that differ | Pixels that differ, of 7,065,600 |
| --- | --- | --- | --- |
| `models-md5` | slice 1's `models-md5` | 0 of 23 | 0 |
| `rtprimary-models-md5` | `rtprimary-models` | 23 of 23 | 158,723 |
| `rt-shadows-md5` (new) | `rt-shadows-entities` | 22 of 23 | 126,961 |

*The black patches.* The same count as slice 1's, of the 124,716 model pixels of
`rtprimary-models-md5`: those the traced light leaves black (every channel under 4) and
the stock light does not (a channel of 24 or more).

| | Black pixels | Frame 8 | Frame 12 | Frame 19 |
| --- | --- | --- | --- | --- |
| the MD5 drawn in the MD2's hull (before slice 1's rule) | 7,575 | 955 | not kept | 358 |
| the MD2 (`r_md5 0`) | 3,150 | 139 | 91 | 11 |
| the MD5 in its own shape | 3,082 | 183 | 36 | 12 |

Frames 8, 12 and 19 were looked at beside the MD2's and the old patches: the
infantry's legs, forearm and foot are lit, with no hard-edged black. The count is
within the MD2's over the demo, but not in every frame. In frames 1 (749 against 640)
and 14 (245 against 162), where the MD5 has the most more, the black is on the same
parts of both models, the sides away from the light and the parts under the body: the
model's own shadow.

*The shadow follows the MD5.* In `rt-shadows-md5` 2,489 of the pixels that differ from
`rt-shadows-entities` are on no model (the two stock-lit frames agree there), so the shadow
alone changed there: 1,484 in frame 14, by 62 levels at most, 398 in frame 16 and
373 in frame 10. Frames 14 and 16 were looked at: the outline on the floor and the wall
follows the arm and the legs drawn. Under the Ray traced presentation the infantry of
frame 8 holds its gun across the body in its MD5 and not in its MD2, and the floor
shadow is now the first one's. The 40,387 such pixels of `rtprimary-models-md5` hold the
light models bounce and block as well as their shadows.

*Other paths*, each with `r_md5 1` and `metal_stats 1` in a local copy of the scenarios:
`rt-water-entities`, `rt-ao-entities`, `rtprimary-weapon-gunshadow`,
`rtprimary-models-temporal`, and `rt-shadows-md5` with the view weapon and
`r_rt_gunshadow 1`, which puts 646 more MD5 instances in the scene, the weapon's. They ran to the end, clean
in the passes below. Their frames were not looked at one by one.

*The bounds against the game.* 689 frames of the demo skinned 508 frames (587 with the
view weapon) and used a held one 75,422 times, with 0 refused. The busiest view took 26,295
of the 2,097,152 units, and the cache held 11,423,928 of its
16,777,216 bytes. With the weapon the 512
slots filled, and 75 old frames went.

*Sanitizers and the validation layer.* A `make ASAN=1 UBSAN=1` build ran the three `-md5`
scenarios and the five other paths, the last five under `MTL_DEBUG_LAYER=1` too; the
release build ran the three under the layer. No line from either sanitizer, none
from the layer but its banner, 0 live objects at each teardown, and the 138 frames of
the three scenarios are the release build's to the byte.

### What a later timing run should measure

No timing was measured: the screen was locked. A timing run should take, with
`r_md5` 0 and 1 on the same build and scene:

- the CPU time of a frame, first view and later ones apart (a frame not in the cache
  is skinned, and most views reuse), and the worst frame, not only the median;
- the alias lerps' and refits' GPU time (`r_rt_stats 1`): an MD5 has more triangles
  than its MD2, and its lerp is on the CPU;
- the GPU time of the effects' rays, which meet more triangles;
- the first view after a map load, when every structure is built;
- a file at the caps, to see what 2,097,152 units of skinning cost.

`r_rt_stats` could not have given the second one before 192594533: in a frame where
every model is an MD5 there is no lerp to run, the GPU skips the empty encoder, and
the time was taken from a sample it never wrote (a p95 of 561 ms and a largest of
150,533,915 ms on `rtprimary-models-md5`). Such a frame now starts at the refits.

### What the gate holds

`tests/check-ref-metal.sh` runs `rm_md5_test.c`, and holds by text that `rm_main.c`
begins the view before the scene, that the raster and the scene ask
`RM_MD5_Pick` and `RM_MD5_Scene`, that the raster gives its own frame and old frame
in that order, that a freed model gives back its MD5's back-end model and its slot's
ids, and that `rmb_rt.m` takes the open frame's skin buffer and the instance's own
offset in it. The calls of `rm_md5_point_normals` and
`rm_md5_sides`, which slice 1 left unwatched, are in that test too. Nothing in the
gate runs `rmb_rt.m`'s build and refit from the skinned buffer, or its times: only
the recorded scenarios do, and they need the imported files.

47 mutants of the cache, the work count, the one decision, the one lerp, the scene's step, the
view's start, the room and the box were run against the unit tests and the two host
tests: an input ignored (the model, the frame, the old frame, the lerp, the move, the
turn, the weights, the second mesh, the entity's own place), each bound removed, a
refusal not told to the raster, a free not told to the cache. 46 fail a test, one of
them after the test of the G-buffer's normals was added for it. The one left is the same
program: the eviction's test that a frame is not this view's, where the check before the
loop has already left enough older ones to go.

## Readers and writers

Found by grep before the change.

| Symbol | Writers | Readers |
| --- | --- | --- |
| `s_lerped` (`rm_mesh.c`) | `R_DrawAliasModel`'s `rm_alias_lerp` (MD2 path only) | `rm_alias_emit`, `R_AliasMotion`'s copy into `s_prev` (MD2 path only) |
| `s_prev`, `s_map` (`rm_mesh.c`) | `R_AliasMotion` | `rm_gb_alias_extra` |
| `s_verts`, `s_idx` (`rm_mesh.c`) | `rm_alias_emit`, now also `RM_MD5_Emit`; `rm_rtm_tag_verts`; `R_DrawAliasShadow` | `rmb_draw_alias`, `R_DrawAliasShadow` |
| `s_avx` (`rm_mesh.c`) | `rm_gb_alias_extra`, now also `RM_MD5_Extra` | `rmb_gbuf_set_alias_extra` |
| `R_DrawAliasModel` | | `rm_main.c` (`R_DrawEntity`'s `mod_alias` case), the only caller |
| `mod->extradata` of an alias model | `Mod_LoadMD2` | `R_DrawAliasModel`, `R_AliasMotion`, `R_CullAliasModel`, `RM_RT_AliasModel`, `RM_RT_Lerp`, now `RM_MD5_Load` (skin names, frame count) |
| `mod->md5` | `RM_MD5_Load` (set, or NULL on a refusal), `Mod_Free` (freed, zeroed with the slot) | `RI_RegisterModel`, and since slice 2 `RM_MD5_Pick` for the raster and the scene |

Slice 2's, found the same way:

| Symbol | Writers | Readers |
| --- | --- | --- |
| `s_cache` (`rm_md5.c`) | `RM_MD5_View`, `RM_MD5_Frame`, `RM_MD5_Free` | `RM_MD5_Frame`, `RM_MD5_Stats` |
| `s_choice` (`rm_md5.c`), `s_refused` before [FIX357](FIX357.md) | `RM_MD5_View` (cleared), `RM_MD5_Scene` through `RM_MD5_Refuse`, `RM_MD5_Room` | `RM_MD5_Room`, for `RM_MD5_Pick` |
| `rt_amodel_t.skin` (`rm_rtscene.c`) | `RM_RT_SkinModel`, `RM_RT_ModelFree` | `RM_RT_Skin` |
| `skin_buf` (`rmb_rt.m`) | `rmb_rt_skin_buffer` (made), `rmb_rt_close` (cleared) | `rmb_rt_skin_take`, and the structures' builds and refits in `rmb_rt_frame` |
| `skin_room` (`rmb_rt.m`) | `rmb_rt_skin_take` | the structures' builds and refits in `rmb_rt_frame` |
| `rmb_rt_lerp_t.skin` | `RM_RT_Lerp` (-1), `RM_MD5_Scene` | `rmb_rt_frame` |

## Slice 3: each frame where its MD2 frame is

### What the files say

**The frame names are no map.** The card expected frames added in the middle of
the old animations, to be found by name. They are not there. The re-release's
own pak has an MD2 beside 134 of the 135 imported models, with the MD5's frame
count in each, and its names are the 1997 names at the 1997 numbers: the
soldier, the infantry, the parasite, the mutant, the grenade hand, the gunner
and the berserker all have their new frames at the end (475 of the MD5's 575
frames, 207 of 264, 118 of 126, 149 of 154, 49 of 50, 209 of 799 and 244 of 253 are
the MD2's). A map by name is the identity. What moved is the pose behind a name:

- *Whole poses shifted.* The 1997 and the re-release MD2 are the same shape some
  units apart, to the vertex: the soldier's 390 to 440, the mutant's 0 to 7, 18
  to 23 and 29 to 33 (by up to 82 units down), the flyer's 13 to 78 (12.5 up),
  Jorg's 36 to 77 and his rider's (up to 123 forward), the gekk's deaths, the
  shotgun shells on the floor and the flechettes.
- *A pose kept under another number.* The infantry's 1997 attack, frames 184 to
  198, is the re-release's 217 to 231, and a new attack has the old numbers. The
  two launchers in the hand lost a duplicate frame before the shot, so MD2 7 to
  17 is MD5 6 to 16. MD2 6 and 7 are the two copies, and both draw MD5 6: each of
  their boxes is within 0.8 units of it, and MD2 6 is 2.7 from MD5 5.
- *Another animation*, in the MD5 alone: the parasite's (below).

**A `.md5scale`** is a JSON object. Each member names a joint, and holds an
object from the animation's frame numbers, as strings, to a number. Of the nine
files the numbers are 0, but for the flyer's blades, which come back over two
frames (0.75, then 1). A number is the size, about its joint, of what hangs on
that joint: 0 hides it. It is the joint's own and not its children's: the files
list every child of a hidden joint too. The hidden parts are those the MD2 folds
away: heads, arms and legs shot off, the rider's halves, the brain's hatches, the
flyer's blades, the tesla mine and the grenade once thrown.

### What is drawn

- **The import** takes `.md5scale` (614 files in place of 605).
- **The parser**, `MD5_ParseScale` in
  [`md5.c`](../../src/client/refresh/files/md5.c): the same lexer and the same
  kind of limits, one pass, no recursion, and a table of one float a joint and
  frame. It refuses a joint the animation lacks, a joint or a frame named twice, a
  frame past the animation, and a number below 0 or above 4 (`MD5_MAX_SCALE`), with
  the line.
- **One place** reads the joints, `RM_MD5_Joints` in
  [`rm_md5.c`](../../src/client/refresh/metal/rm_md5.c): the frame's joints, then
  the sizes, then the shift. The draw, its shells and shadow and the G-buffer's
  previous frame all skin from it.
- **The map** (`rm_md5_map`) is a table of three ranges, for the infantry and
  the launchers. A range holds only for that model, that count of MD2 frames, that
  count of MD5 frames and those names at its first and last frame. Any other MD2
  gets frame N for frame N.
- **The shift** (`rm_md5_place`) comes from no table. At load the box of each MD2
  frame is compared with the box of its skinned MD5 frame. Where both are the same
  size (each half side within 3 units) and the middles are more than 3 units
  apart, and at least twice as far as the sizes differ, the pose is moved back
  along the axes that are off. A frame between two that are moved takes the mean
  of their shifts: on every axis when its size is another, else on each axis both
  are moved along and it is not, when that brings it nearer to its MD2's place. So
  a pose held while its box breathes about those limits does not jump back for a
  frame, on one axis or on several. Since the MD2 that is loaded decides, a
  mod's MD2 of the same name gets its own shifts or none. The load skins every
  frame once for it.

  What this does not cover:
  - The neighbours are the frames before and after by number. The first or last
    frame of an animation could take the mean of two shifts that have nothing to
    do with each other. In the import four frames are filled (the parasite's 34
    and 59, Jorg's 53 and the flyer's 62), each inside one animation.
  - Only a single frame is filled. The soldier's 396 to 398 stay where they are,
    2.2 to 2.4 units off in a death, between frames moved by 3.3 and 6.2.
  - A single moved frame between two that are not steps by its own shift, over 3
    units. A limit has some such step whatever it is.
  - A model over 2^24 weights and triangles times frames is drawn unshifted, with
    no console line (the most in the import is 2,019,974).
  - A shift over 65,536 units along an axis, what the parser allows a position, is
    not used (the largest in the import is about 124).
- **An MD2 frame with no MD5 pose of its own** (the parasite's, the barrel's)
  draws the MD5 frame of its number. Drawing the MD2 there would swap the model
  for one frame, and the two cannot be lerped into each other.
- **A missing `.md5scale`** (an import from before this slice) draws the model as
  before, and after the first of the nine models that should have one is loaded the
  console says once to run `import_md5` again. A model that is refused does not.
  A broken one refuses the whole MD5, with its line, so nothing is drawn half hidden.
- **A server can send a `.md5scale`** for a model that has none, as it can send any
  missing model file: the download filter treats it as the other MD5 types. It can
  hide or enlarge what is drawn and stays on disk, and it needs `r_md5 1`. The
  server's box still decides a hit.

### The survey, before and after

A local probe, linked to the shipped `md5.c` and `rm_md5pure.c` and built with
both sanitizers (no report), compares the box of each of the 1997 MD2s' frames
with that of what is drawn for it. A frame is off when a side differs by more than
6 units; the largest difference is in brackets. The last column is the re-release's
own MD2 against the 1997 one: where it is as large as the first, the re-release
changed its MD2 the same way.

| Model | MD2 frames | Slice 1 | + sizes | + ranges | + shifts | Re-release MD2 |
| --- | --- | --- | --- | --- | --- | --- |
| `monsters/soldier` | 475 | 42 (34.4) | 42 | 42 | 0 (2.9) | 42 |
| `monsters/infantry` | 207 | 8 (17.4) | 8 | 0 | 0 (4.6) | 9 |
| `monsters/parasite` | 118 | 8 (23.3) | 8 | 8 | 4 (21.2) | 2 |
| `monsters/mutant` | 149 | 19 (81.4) | 19 | 19 | 0 (4.6) | 18 |
| `weapons/v_handgr` | 49 | 2 (29.3) | 36 | 36 | 36 (31.1) | 38 |
| `monsters/flyer` | 151 | 150 (27.9) | 66 | 66 | 1 (6.2) | 66 |
| `monsters/boss3/rider` | 491 | 156 (124.0) | 42 | 42 | 1 (6.0) | 41 |
| `monsters/boss3/jorg` | 188 | 41 (124.7) | 41 | 41 | 1 (38.6) | 41 |
| `monsters/gekk` | 350 | 50 (40.5) | 50 | 50 | 1 (6.4) | 49 |
| `monsters/blackwidow2` | 126 | 29 (13.6) | 2 | 2 | 2 (8.5) | 0 |
| `monsters/tank` | 294 | 3 (8.0) | 0 | 0 | 0 (3.8) | 0 |
| `monsters/brain` | 222 | 4 (6.6) | 4 | 4 | 4 (6.6) | 0 |
| `monsters/flipper` | 160 | 5 (6.9) | 5 | 5 | 5 (6.9) | 0 |
| `objects/barrels` | 4 | 2 (58.4) | 2 | 2 | 2 (58.4) | 0 |
| `weapons/v_etf_rifle` | 42 | 42 (19.8) | 42 | 42 | 42 (19.8) | 0 |
| `weapons/v_launch` | 66 | 1 (10.1) | 1 | 0 | 0 (0.8) | 1 |
| `weapons/v_plaunch` | 66 | 1 (10.1) | 1 | 0 | 0 (0.8) | 1 |
| `weapons/g_shotx` | 1 | 1 (7.6) | 1 | 1 | 0 (0.7) | 1 |
| `ammo/am_flechette` | 1 | 1 (8.9) | 1 | 1 | 0 (0.0) | 1 |
| all | | 565 | 371 | 361 | 99 | |

No imported model has a held pose that twitched: with the rule as first written,
which filled only a frame of another size, no unmoved frame stood alone between two
moved ones, and the filling rule above changes no frame of the import. In the stands,
idles and holds of the models that are moved, two neighbouring frames' shifts differ
by at most 0.01 units.

The other models have no frame off in any column. `gunner` and `v_tesla` have a
`.md5scale` and no frame off before or after.

The 99 left, each with its reason:

- `v_handgr`, 0 and 14 to 48: the hand that the sizes hide. The 1997 MD2 and the
  MD5 without sizes keep the right arm, and in 14 and 15 the grenade, behind the
  eye. Drawn from the eye over 130 degrees, the pictures with and without the sizes
  are the same to the pixel in 48 of the 49 frames. In frame 0 they differ from 45
  degrees below the centre on, where the view weapon's picture (`r_gunfov` 80) ends
  at 32. So nothing the player sees is off.
- `v_etf_rifle`, all 42: the MD5 lacks small parts of the MD2 that lie behind the
  eye and under the gun. The rest fits.
- `parasite`, 22, 23, 34 and 59: the MD5's own pose. The re-release's MD2 still
  has the 1997 pose in all four, and no MD5 frame holds it.
- `jorg` 53: the 1997 MD2 has one stray frame there, the same pose as another of
  his death, which the re-release repaired. The MD5 goes on between its neighbours.
- `barrels`, 2 and 3: the MD5 barrel has no animation and stays whole. The game
  never shows those frames: `grep -n barrels src/game/*.c` gives one line, the
  `self->model` of `SP_misc_explobox`, which sets no frame.
- `flipper` 6, 7, 9, 26 and 27, `brain` 18, 46, 76 and 81, `blackwidow2` 20 and
  21, `gekk` 79, `flyer` 62 and `rider` 355: the same pose, drawn a little
  larger or smaller by the MD5's artist, 6.0 to 8.5 units at one side of the box.

### Runs

`PINS_SEED=12345`, 640x480, 23 frames of `demo1.dm2` a scenario, 7,065,600
pixels, of slice 3 alone at 680ab6a7f, before slice 2 was merged into it and before
the 65,536-unit limit on a shift, which no imported model meets. `main` is the build
the sheets' section used (5521c0709, whose `src/` and `Makefile` are those of
9c4f3f1ac). Slice 1 is a build of `ref_metal` at 2576b1f2c. In these runs the scene
still held the MD2s; the runs of the two slices together are at the end of this
section.

| Run | Against | Frames that differ | Pixels |
| --- | --- | --- | --- |
| `models`, `r_md5 0` | `main` | 0 | 0 |
| `rtprimary-models`, `r_md5 0` | `main` | 0 | 0 |
| `models-md5`, an import without `.md5scale` | slice 1, the same files | 1 (frame 8) | 3,805 |
| `models-md5`, with the nine `.md5scale` | the run above | 1 (frame 17) | 303 |
| `rtprimary-models-md5`, without `.md5scale` | `rtprimary-models` | 0 | 0 |

No frame of the demo shows a shifted pose: the shifts rest on the survey, the stills
below and the unit tests.

Frame 8 is the infantry at MD2 frame 194, the range's: it fires as its MD2 does,
where slice 1 drew the other attack. Frame 17 is an infantry that lost its head:
the sizes hide it, as the MD2 does. Both were looked at beside the MD2's frame.

The import without `.md5scale` printed one line more than slice 1, after the first
of the nine models the demo loads, and no other of them repeats it:

```
r_md5: models/weapons/v_handgr/tris.md2: no models/weapons/v_handgr/md5/tris.md5scale: parts its MD2 hides are drawn; run import_md5 again to get the models' .md5scale files
```

With that model's `skin.png` removed as well, it printed its refusal alone, and the
line came after the gunner, the next of the nine to load.

With the infantry's `.md5scale` cut in half, it alone went back to its MD2:

```
r_md5: models/monsters/infantry/tris.md2: drawn as MD2: refused by the MD5 parser: models/monsters/infantry/md5/tris.md5scale: end of file, expected frame number (line 25)
```

The runs of the table, the sanitizer run below and the one with the missing skin were
made again with the fill and the line's place as they are now: the same numbers, and
`models-md5` byte-identical to the records before that change, with and without the
`.md5scale` files.

Every run ended with 0 live objects at ref_metal's teardown. A `make ASAN=1
UBSAN=1 client game ref_metal` build ran `models-md5` with the nine files: no
sanitizer line, and 23 of 23 frames byte-identical to the release build's.

`import_md5` on the player's re-release pak, into an empty directory, copied 614
files and 43,799,400 bytes, the nine `.md5scale` among them.

Stills of the flyer (frame 30), the soldier (404), the infantry (190), the tank
(250), the rocket launcher (8) and the grenade hand (5) were drawn by a local
client that puts one model at one frame before the player, each as the MD2, as
slice 1 and as now. The first five stand, lie or point as the MD2 does, where slice
1 had the flyer above the floor with its blades out, the soldier 26 units back,
the infantry in the other attack, the tank with the arm it lost and the launcher a
frame behind. The grenade hand looks the same in all three.

**The two slices together**, a release build at dee337ad9 with the 614 files:

| Run | Against | Frames that differ | Pixels |
| --- | --- | --- | --- |
| `models`, `rtprimary-models`, `rt-shadows-entities`, `rtprimary-weapon`, `hud2d`, `r_md5 0` | `main` | 0 of 115 | 0 |
| `models-md5` | slice 3 alone, the same files | 0 | 0 |
| `models-md5` | slice 2 alone, no `.md5scale` | 2 (frames 8, 17) | 4,108 |
| `rt-shadows-md5` | slice 2 alone, no `.md5scale` | 2 (frames 8, 17) | 4,111 |
| `rtprimary-models-md5` | slice 2 alone, no `.md5scale` | 3 (frames 8, 16, 17) | 5,897, 7 of them in frame 16 |

Frame 8 of `rtprimary-models-md5` was looked at beside the MD2's: the infantry stands
in its MD2's pose with its gun up, and its shadow on the floor is the MD2's shape,
where slice 2 alone had the other attack's.

### Tests

- `tests/unit/test_md5.c`: the parser on a whole file; the skin of two meshes with
  a size on the root, on a joint with children and on a child, in one frame and not
  in the next; each refusal with its reason and line, and each limit at the limit
  and one over; the most joints and frames.
- `tests/unit/test_rm_md5.c`: the map over every frame of a made-up animation
  with frames added at the start, in the middle and at the end; an MD2 of the same
  name with another count, other names or another animation, which gets frame N for
  frame N; the shipped ranges inside their animations; the shift over 16 frames
  with each threshold at the limit and over it, a filled frame and a box that is no
  number; a pose held at each limit, a frame that stays because the mean is farther,
  each axis alone; the work limit at the limit and one over; the ranges and the
  nine names as literals.
- `tests/unit/test_rm_md5load.c` includes `rm_md5.c` whole, over stubs of the
  filesystem, the console and the images, and loads a model made under the
  infantry's name with its frame counts, so a range, sizes and shifts meet: every
  vertex of all 207 frames through `RM_MD5_Joints` and `RM_MD5_SkinJoints`, and again
  through slice 2's cache, which the draws and the scene read, skinned and found
  there; two MD2 frames of one animation frame in two places; and the lines of each
  import. It fails without the call to `RM_MD5_Place` or to `MD5_ScaleJoints`.
- `tests/unit/test_md5import.c`: a `.md5scale` under `models/<...>/md5/` is copied,
  and one under `players/` or outside an md5 directory is skipped.
- 71 changes to the parser, the pure part and the load, and the import list without
  `.md5scale`, each made in a copy and run against those tests: all but one fail at
  least one of them. The one left lets a size that is no number fit, and a shift
  that is no number is refused beside it, so it changes nothing. The test files ran
  with both sanitizers, and so did 180,000 random edits of the nine real files
  (4,880 taken, 175,120 refused, no report).

## The survey

A local probe (kept with the card's local artifacts, never committed) reads
each imported MD5 and the 1997 MD2 of the same name from the game's paks
(`baseq2` pak0 to pak2, then the two mission packs): 135 imported, 123 with an
MD2 (12 have none in the 1997 data: four CTF runes, the grapple, the shambler
and six objects or items of the re-release), 0 parse or pairing refusals,
none with fewer MD5 frames than MD2 frames, 116 with equal counts and 7 with
more.

## The runs

Recorded on 2026-12-11 by this branch's build and by a build of `origin/main`
at 951a19829 (`src/` and the `Makefile` are the same at 35c7e2278, merged
since), both made with `make client game ref_metal`. The two `quake2`
executables and shader libraries have the same checksums; only
`ref_metal.dylib` differs. The binaries were copied out and named by `PINS_BIN`,
with `PINS_SEED=12345`, 640x480, every 30th frame of `demo1.dm2` (map `base2`,
23 frames a scenario, 7,065,600 pixels), the game data read-only.

### `r_md5 0` against `main`

After the review's changes `models`, `rtprimary-models`, `particles`,
`rt-shadows-entities` and `rtprimary-weapon` were recorded again by both builds:
23 of 23 frames byte-identical in each. The table below is the run before
those changes. It stands for the rest: with `r_md5 0` no model has an MD5, and
the review changed only functions that run for a model that has one, and the
test of `mod->md5` in `R_DrawAliasModel`, which is as false as before. After the
sheets' sides were told apart, `models` and `rtprimary-models` were recorded once
more by this branch (c645a6950) and by `origin/main` (5521c0709): 23 of 23 frames
byte-identical in each.

Every scenario the scenarios' README tags `alias-models` (but the two
`-md5` ones), and `world`, `dlights` and `hud2d`:

| Scenarios | Frames each | Frames that differ in bytes | Pixels that differ |
| --- | --- | --- | --- |
| `models`, `particles`, `particles-cap`, `dlights`, `world`, `hud2d` | 23 | 0 | 0 |
| `rt-shadows-entities`, `rt-ao-entities`, `rt-water-entities`, `rt-water-entities-half` | 23 | 0 | 0 |
| `rtprimary-models`, `rtprimary-models-off`, `rtprimary-models-vis`, `rtprimary-models-temporal`, `rtprimary-weapon`, `rtprimary-weapon-gunshadow` | 23 | 0 | 0 |
| `iq-ref`, `iq-a`, `iq-a-half`, `iq-c`, `iq-e`, `iq-h`, `iq-mask-mat`, `iq-mask-region`, `iq-mask-depth` | 23 | 0 | 0 |
| `iq-b` | 23 | 22 | 232,489, by at most 6 levels |
| `iq-b`, `main`'s build against itself | 23 | 23 | 234,689, by at most 6 levels |

25 of the 26 scenarios (575 frames) are byte-identical. `iq-b` runs the
denoised MetalFX scaler (`r_metalfx 3`), and it is not repeatable: two records
of `main`'s own build differ as much as the branch does from `main`. It can
show no identity either way. The water scenarios played `demo1.dm2`, not the
water demo.

`models` and `rtprimary-models` at `r_md5 0` with the imported files beside
the binary are byte-identical to `main`'s too, and print no `r_md5` line.

### `r_md5 1` against the imported files

The same binary with the 605 imported files beside it (`baseq2/models/**/md5/`
in the binary's directory, a search path of `-portable`), `models-md5` and
`rtprimary-models-md5`, each against `models` and `rtprimary-models` recorded
by the same binary at `r_md5 0`:

| Scenario | Frames that differ | Pixels that differ | Most in one frame | Largest difference |
| --- | --- | --- | --- | --- |
| `models-md5` against `models` | 23 of 23 | 756,153 of 7,065,600 | 54,493 of 307,200 | 236 levels |
| `rtprimary-models-md5` against `rtprimary-models` | 0 of 23 | 0 | 0 | 0 |

`rtprimary-models-md5` drew its models from their MD2s in slice 1 and no view
weapon (`cl_gun 0`), so it is `rtprimary-models` to the byte; before that rule
22 of its frames differed, by 123,071 pixels. `rtprimary-weapon` with the MD5s,
which no scenario asks for (a local build), differs from the stock one in 22
of 23 frames by the view weapon, which is lit evenly with no black patch.

Each of the two runs printed 45 lines, one per model: 25 drawn as MD5 and 20
as MD2, every one of the 20 because the model has no md5mesh (effects, gibs,
debris and the player model). The lines tell what loaded, so they are the same
under RT-primary. Both ended with 0 live objects at ref_metal's teardown. A
second record of `models-md5` was byte-identical to the first.

One normal a point changed 546,360 pixels of `models-md5` against the record
before it, in all 23 frames, the view weapon's shading most of all.

Telling a sheet's sides apart changed none: `models-md5` recorded again at
c645a6950 is byte-identical to the record before it, with the counts above, and
frame 3 was looked at again. Only the flipper and the gekk have split points, and
the demo's map has neither, so no frame here shows a sheet. The unit tests and
the probe over every model and frame are what hold it.

Frames 3 and 8 were looked at beside their stock frames (the soldier standing
and dying, the infantry, the shotgun). The models stand where the MD2s stand, at
their size, right side out, with their own skins, and the view weapon sits in
the hand as before. In frame 8 the infantry holds another pose than its MD2. The
trace has it at MD2 frame 194, one of the 8 infantry frames the survey counts
off (185 to 188 and 191 to 194): slice 3's range for the infantry is for that.

**Shells**: the trace of `models-md5` holds no entity with a shell in its 23
captured frames, 716 entities, so no scenario shows one. A local build that drew
every world model as a shell, once with `MD5_SkinMesh`'s normals and once with
the points', showed the soldier of frame 3 and the infantry of frame 12: open
along the seams of the head, the arms and the legs before, with the room
visible through the gaps, and closed after.

Broken files, on a copy of the imported set, `models-md5`: the soldier's
md5mesh cut to 20,000 bytes, the infantry's md5anim removed and the gunner's
`skin.png` removed. The run completed, the three drew as MD2, and each printed
one line, still 45 in all:

```
r_md5: models/monsters/gunner/tris.md2: drawn as MD2: no image for the first skin in the md5 directory
r_md5: models/monsters/infantry/tris.md2: drawn as MD2: no md5anim: models/monsters/infantry/md5/tris.md5anim
r_md5: models/monsters/soldier/tris.md2: drawn as MD2: refused by the MD5 parser: models/monsters/soldier/md5/tris.md5mesh: end of file, expected ')' (line 410)
```

In another copy the soldier's md5mesh was empty and the infantry's md5anim one
byte over 16 MB. Both drew as MD2, with 45 lines in all:

```
r_md5: models/monsters/infantry/tris.md2: drawn as MD2: a file over the MD5 parser's 16 MB: models/monsters/infantry/md5/tris.md5anim
r_md5: models/monsters/soldier/tris.md2: drawn as MD2: an empty file: models/monsters/soldier/md5/tris.md5mesh
```

A custom skin keeping the MD2 was checked by a run in [FIX357](FIX357.md): it rests
on `RM_MD5_Pick`, which takes the MD5 only for an entity without `e->skin`.

### Sanitizers

A `make ASAN=1 UBSAN=1 client ref_metal game` build ran `models-md5` and
`rtprimary-models-md5` with the imported files, 689 frames each, after the
review's changes: no AddressSanitizer or UndefinedBehaviorSanitizer line, 25
models drawn as MD5 (under RT-primary loaded, and drawn as MD2), and all 46
frames byte-identical to the release build's. `models-md5` ran again in such a
build at c645a6950, with the same result over its 23 frames, and the probe, built
with both sanitizers, ran `rm_md5_sides` and every frame of the 135 models with no
report.

## Tests and builds

With the three slices:

- `make test`: `yq2test: 728 tests, 0 failed`. This card's are 31 in
  `test_rm_md5.c`, 6 in `test_rm_md5cache.c`, 4 in `test_rm_md5load.c` and 5 more in
  `test_md5.c` (all in `tests/unit/`).
- `tests/check-ref-metal.sh`: ok, `rm_md5_test: 96174 checks, 0 failed` among them.
- The last review's change (the fill decided per axis) moves no frame of the import:
  the survey of the 135 models prints the same rows with the rule before it. Each of
  these fails a test: the scene clamping by the animation's count of frames, the hint
  on a model the re-release has no scale for, a fill of the last frame, a fill that
  takes a frame farther off, one that ignores either neighbour or that skips a frame
  moved along another axis, and a load without its work limit.

Slice 1 alone:

- `make test`: `yq2test: 705 tests, 0 failed`, 23 of them this card's
  (`tests/unit/test_rm_md5.c`): the file names, the skin names, the fallback
  decisions and the files' reasons, the frame map, the index list, the points and their normals (a 90 degree edge split by a
  seam, the area weights, a point with three copies, vertices at one place with
  other weights or another second weight, a seam between two meshes), the two
  sides of a sheet (the sides in turn, interleaved, cut along other diagonals,
  with a texture seam in one side, and standing on a wall) and two faces back to
  back that are no sheet, each at rest and turned, the nearest normal and the
  lerp with other weights on each axis. Each of the 162 light normals is held to
  be its own nearest: a search that stops one entry early, reads only the first
  60, starts at the third, or turns or drops y, fails it.
- `tests/check-ref-metal.sh`, `check-ios.sh` (197 objects for the simulator
  and 197 for a device), `check-tvos.sh`, `check-visionos.sh` (197 objects) and
  `check-static-modules.sh`: ok. `rm_md5.o` and `rm_md5pure.o` are in
  the one object list all of them build.
- `check-metal-struct-copies.sh`, `check-create-path-callers.sh`,
  `check-scenario-parsers.sh`, `check-safe-names.sh`, `check-cvar-docs.sh`,
  `check-doc-links.sh` and the three `check-runbook-*.sh`: ok.
- No timing was measured for this record (the skinning cost under Limits is the
  review's).

## What the scenarios check

The six `-md5` scenarios (`models-md5`, `rtprimary-models-md5`, `rt-shadows-md5`,
`monster-md5`, `item-md5`, `weapon-md5`) each name `r_md5: <model>: drawn from its MD5`
for one model in the picture. The raster prints it after the back end took that model's
first draw, so a run fails when the files are missing or refused, when the frame ring has
no room for the model in any frame, and in the other renderers
([FIX362](FIX362.md); the loader's `MD5 loaded`, named until then, stood in the second
case too).

They do not check that every frame, or every other model, is drawn from its MD5, nor that
the ray-traced scene holds the MD5: that is in the frames of `rt-shadows-md5` and
`rtprimary-models-md5`, compared with a reference, and in `metal_stats 1`.

## Left

- The imported `_glow` images (141 of them, `skin_glow.png` beside `skin.png`)
  were not drawn then; [TASK424](TASK424.md) draws them under `r_md5_glow`.
- Joint-space blending (nlerp of the two frames' joints, then one skinning), if
  the CPU cost shows in a bench.
- Player models (`players/**/md5/`, not imported by part 2).
- The other renderers (their own cards).
