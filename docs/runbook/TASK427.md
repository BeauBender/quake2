# TASK427: shots leave marks on the level

Card: TASK427 (#1801). Timing and the owner's look at the pictures: #1805.

## What

With `r_marks 1` a bullet, a shotgun pellet, a blaster bolt, the railgun, a rocket and a grenade leave a mark where they hit
a wall, a floor or a ceiling of the level. The marks are drawn in the *Enhanced* and *Ray traced* looks and are lit as the wall
under them. `r_marks` is `0` by default. No look and no graphics preset turns it on, and the video menu has no row for it
(the card's change of 2026-12-31).

## How a hit gets to the renderer, and why no API struct changes

1. The server tells the client of every hit with a temp entity, as before. `CL_ParseTEnt` (`src/client/cl_tempentities.c`) calls
   `CL_MarkShot` or `CL_MarkBlast` (`src/client/cl_marks.c`) for `TE_GUNSHOT` (bullet), `TE_SHOTGUN` (pellet), `TE_BLASTER`,
   `TE_BLASTER2` and `TE_FLECHETTE` (bolt), `TE_RAILTRAIL` (at its end), `TE_ROCKET_EXPLOSION`, its water form and the three
   `TE_EXPLOSION1` forms (rocket), `TE_GRENADE_EXPLOSION`, its water form and `TE_EXPLOSION2` (grenade). Nothing is added to
   the network protocol, so a demo and a network game give marks too.
2. The client traces a line through the collision model of the map alone (`CM_BoxTrace` with head node 0). For a shot it goes
   from 4 units in front of the hit to 8 behind it. An explosion carries no direction, so the client traces 44 units along
   each of the six axis directions and makes a mark, smaller with the distance, on each face found. A door, a lift and
   every other moving part is a model of its own and is not in that tree, and neither is a monster: a hit on one finds no
   face and makes no mark. A face of sky, water or glass, and one that is never drawn, is refused by its flags.
3. The client runs the console command `r_mark <kind> <x> <y> <z> <nx> <ny> <nz> <size>` (`Cmd_ExecuteString`), only when a
   command of that name exists.
4. `ref_metal` registers `r_mark` with `ri.Cmd_AddCommand`, a function of `refimport_t` that every renderer has always had and
   that it already uses for `imagelist` and `screenshot`.

So the marks cross the renderer's API as the text of a command. `ref.h` is not touched: `API_VERSION`, `refdef_t`,
`entity_t`, `refexport_t` and `refimport_t` are as before, and so are the game API, the savegame format and the protocol.
A renderer that does not register `r_mark` gets none (`Cmd_Exists`), and the client prints nothing. The floats are written
with nine digits, which gives each back to the bit (`cl_marks_text_is_what_the_renderer_reads`).

A server's text can run `r_mark` (it is an `open` line of `tests/baselines/player-only-commands.txt`). A server can send the
same hit as a temp entity, so the command gives it nothing new. `rm_mark_parse` refuses a number that is not finite, a
place outside any map and an unknown kind, and holds the size to 0.25 to 1; a mark is made only on a face of the map at
that place.

## In the renderer

- `rm_marks.c` (pure C, `tests/unit/test_rm_marks.c`): the command's arguments; which face takes a mark (it faces as the hit
  within about 11 degrees and lies within 1.5 units of it); the mark, a square turned by an angle that follows from the
  place, cut to that convex face with Sutherland and Hodgman's method; the ring of 512 marks; the fade; a frame's vertices;
  the picture.
- `rm_marksscene.c`: `r_marks`, `r_mark`, the walk through the map's tree to the faces near the hit (as `R_MarkLights` walks
  it, from the world's first node, so a door's faces are never reached), and the draw.
- `rmb_marks.m`, `rm_marks.metal`: one draw on the G-buffer raster's encoder, after the world and the models and before
  the resolve. It writes the red, green and blue of the albedo attachment alone, the mark's colour over the wall's by the
  mark's alpha. Depth is tested (less or equal) and not written. The normal, the material, the motion vector, the light
  and the surface attachment are not written.

Because only the albedo changes, everything after the raster treats a mark's pixel as the wall's: the lightmap or, in
*Ray traced*, the direct light that replaces it, the traced shadows, the ambient occlusion, the sun, the denoiser's
albedo. Both looks get the marks from this one pass.

**Edges.** A mark's triangles are the wall's own face cut by the mark's square, so no vertex lies outside the face
(`rm_marks_clip_never_over_an_edge` walks every kind over and past all four edges and corners of a face, at eight angles,
and checks every vertex). A face round a corner faces another way and takes nothing. The triangles lie 0.1 units in
front of the face, with a depth bias towards the eye.

**Count and fading.** The ring holds 512 marks of at most 16 triangles each. A mark stays 120 seconds and fades in the
last 15. When the ring is nearly full the oldest 96 fade by their rank, so the mark the next shot replaces already shows
nothing. A new level, a loaded game (it loads the level again), a renderer restart and a demo that starts over empty the
ring: a loaded game starts without marks, and `doc/040_cvarlist.md` says so.

**Off.** With `r_marks 0` the command does nothing, no picture and no pipeline is made, and the draw is not issued. The
forward view of *Stock* and *Retro* never reaches the draw. *Stock* with a ray-traced effect switched on by hand takes
the G-buffer path and draws marks when `r_marks` is 1.

## The pictures of the marks

`rm_mark_texture` draws them: six tiles of 64 by 64 texels, made of distances, smooth noise from an integer hash (the
finalizer of MurmurHash3, which is in the public domain) and fixed colours. No art file is read or shipped, and nothing
was taken from another game, so the code's licence (GPL 2 or later) is the pictures' and no other licence question
arises. The test checks that two runs give the same bytes, that every tile's edge is empty and that each kind differs.

## Memory

The ring is 512 marks of 972 bytes (498 KB) and a frame's vertex array 786 KB, both static in the renderer whether or not
the setting is on. With `r_marks 1` the picture is one 256 by 128 RGBA8 texture with mipmaps (175 KB), and a frame with
marks takes 32 bytes a vertex from the frame ring.

## What is measured

Nothing is timed here; the card moved the cost to #1805.

## Pictures

PICTURES

## What is left

- #1805: the cost at 5120x2880 and the owner's look.
- A mark is not drawn on doors, lifts or other moving parts (decided in the card).
- No dent with TASK423's surface depth; only the albedo is written.
- A blast marks only faces that an axis line from its centre meets within 44 units; a wall that lies between the axes
  (the blast in a corner cut at 45 degrees) is still met, a face behind a pillar is not.
- A mark is one square; it does not wrap round an outside corner, where the other face stays clean.
