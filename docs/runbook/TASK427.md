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
   the network protocol, so a demo and a network game give marks too. A grenade that bursts in the air leaves the rocket's
   mark, because the server sends the same message for both (`Grenade_Explode`, `src/game/g_weapon.c`).
   `cl_marks_each_temp_entity_its_kind` sends each of these through `CL_ParseTEnt` at a floor, a ceiling and a wall, and
   `cl_marks_no_other_temp_entity` every other one that the client knows, which leave none.
2. The client traces a line through the collision model of the map alone (`CM_BoxTrace` with head node 0). For a shot it goes
   from 4 units in front of the hit to 8 behind it, or from half a unit where another wall is nearer than 4. An explosion carries no direction, so the client traces 44 units along
   each of the six axis directions and makes a mark, smaller with the distance, on each face found: one mark for
   a face, at the place of it nearest to the blast, also where a slanted wall is met by two or three of the lines
   (`cl_marks_blast_marks_a_slanted_wall_once`). A grenade or a barrel at rest is sent from
   in the floor's plane on every floor at 0 or above (the message cuts its place to an eighth of a unit towards 0), where no
   line can start, so its place is moved off by a quarter of a unit first (`cl_marks_a_grenade_at_rest`). A door, a lift and every
   other moving part is a model of its own and is not in that tree, so it takes no mark. The line is traced through the solid
   brush models of the last frame too, and where it meets one first there is no mark: what is behind a closed door or under a
   lift stays clean, for a shot as for a blast; but see "What is left" for the floor in front of it (`cl_marks_a_door_keeps_what_is_behind_it`). A monster is not looked for: a hit
   on one leaves no mark by itself (`TE_BLOOD`), but a blast beside one marks the wall behind it. A face of sky, water or
   glass, and one that is never drawn, is refused by its flags.
3. The client runs the console command `r_mark <kind> <x> <y> <z> <nx> <ny> <nz> <size>` (`Cmd_ExecuteString`), only when a
   command of that name exists and `r_marks` is not 0; else the client traces nothing (`cl_marks_off_is_off`).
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
  place, cut to that convex face with Sutherland and Hodgman's method; the ring of 512 entries; the fade; a frame's vertices;
  the picture and its relief.
- `rm_marksscene.c`: `r_marks`, `r_mark`, the walk through the map's tree to the faces near the hit (as `R_MarkLights` walks
  it, from the world's first node, so a door's faces are never reached), and the draw.
- `rmb_marks.m`, `rm_marks.metal`: one draw on the G-buffer raster's encoder, after the world and the models and before the
  resolve. It writes the red, green and blue of the albedo attachment alone, the mark's colour, shaded by the slope of its
  relief, over the wall's by the mark's alpha. Depth is tested (less or equal) and not written. The normal, the material, the
  motion vector, the light and the surface attachment are not written.

Because only the albedo changes, everything after the raster treats a mark's pixel as the wall's: the lightmap or, in
*Ray traced*, the direct light that replaces it, the traced shadows, the ambient occlusion, the sun, the denoiser's
albedo. Both looks get the marks from this one pass.

**Edges.** A mark's triangles are the wall's own face cut by the mark's square, so no vertex lies outside the face
(`rm_marks_clip_never_over_an_edge` walks every kind over and past all four edges and corners of a face, at eight angles,
and checks every vertex). A face round a corner faces another way and takes nothing. The triangles lie 0.1 units in
front of the face, with a depth bias towards the eye.

**A face that is not convex.** No check of a map file asks for a convex face, and the triangles of one with a dent would cover
what is not of the face. A face with a dent deeper than a quarter of a unit takes no mark
(`rm_marks_clip_refuses_a_dent`, `rm_marks_clip_of_a_zigzag_stays_in_its_buffers`); a corner that the map's compiler put a tenth
of a unit off a straight side is no dent. A star whose sides cross each other has no dent. A cut of one can make more points
than the buffer holds; then the cut stops before its end and the face takes no mark
(`rm_marks_clip_of_a_star_stays_in_its_buffers`). A star with few corners is not told from a face.

**Many small faces.** The ring has 512 entries of at most 16 triangles each. A mark takes as many entries as its triangles need, up
to 16 (256 triangles). `rm_marks_blast_over_small_faces_is_whole` adds up the areas of a rocket's and a grenade's mark over
floors of squares of 16 and 32 units and of bricks of 64 and 80 units with a corner of two neighbours in the middle of each
long side, at 81 places and 18 turns each: always the whole square. The most that needed was eight entries, on the squares of
16 units. On faces so small that 256 triangles are not enough, whole faces are still left out.

**Count and fading.** A mark stays 120 seconds and fades in the last 15. When the ring is nearly full the oldest 96 entries fade by
their rank, and the oldest 16 show nothing: that is the most one hit can replace, so what the next shot takes away already shows
nothing. A full ring thus shows 496 entries. A mark of several entries has the rank of its first: it fades as one, and it
leaves the ring as one (`rm_marks_a_mark_of_several_entries_is_one`). Where every blast takes five entries the ring holds
102 blasts. A new level, a loaded game (it loads the level again), a renderer restart and a demo that starts over empty the
ring: a loaded game starts without marks, and `doc/040_cvarlist.md` says so.

**Off.** With `r_marks 0` the command does nothing, no picture and no pipeline is made, and the draw is not issued. The first
view with it at 0 forgets the marks that were there (`rm_marks_scene_a_new_map_and_the_setting_off_empty_it`). The forward
view of *Stock* and *Retro* never reaches the draw. *Stock* with a ray-traced effect switched on by hand takes the G-buffer
path and draws marks when `r_marks` is 1.

## The look of a mark

The owner's first look (2026-12-31): the marks were black circles with no depth, scarring or irregularity. What a
bullet does to stone or plaster, from descriptions of impacts and of how games draw them (no picture or texture of
another program was read or copied): a small deep middle inside a wider, shallow, broken dish; an outline that is
chipped and angular; fresh, lighter material where it broke; short cracks of unequal length; loose chips farther out;
the deep middle off the dish's middle.

- **The picture.** `rm_mark_texture` draws twelve tiles of 128 by 128 texels: four variants of a bullet's mark, four
  of a pellet's, and one each for the blaster, the railgun, the rocket and the grenade. A crater (`mark_crater`) is a
  polygon of five to ten corners at unequal distances (the broken outline), a dark middle off its centre, cracks that
  wander and thin, and splinters round it. A bullet's dish is of light material, so a mark that lies alone is a light,
  angular chip with a smaller dark hole, not a dot. A rocket's and a grenade's soot is broken into patches, with a
  shallow cracked crater of broken stone in the middle, whose border is ragged and in whose hollows soot lies. A
  blaster leaves a burn whose metal ran: a wavy border with a bright, broken lip, ridges of slag round a small, deep
  middle, brown where the metal was hot, and a scorch that ends in rays.
- **Variants, turn, size.** The tile (`rm_mark_tile`), the turn (`rm_mark_angle`) and, for a bullet and a pellet, a
  size of 0.85 to 1 (0.7 to 1 before [TASK436](TASK436.md)) follow from a hash of the place: neighbours differ, and the same hit in a demo gives the same mark.
- **Depth.** Each tile has a depth, kept in the picture's lower half: its slope along both axes, the depth itself
  and where a burn glows. The fragment shades the colour by the slope (`mtl_mark_shade`) against one fixed light of
  the map, from above and a little aside, since a lightmap has no direction: the side of a crater towards the light is
  dark and the far side bright. The light is given to each mark in the mark's own turned axes (`rm_marks_emit`), so
  the shading does not turn with the mark. The shade multiplies the albedo, which the resolve multiplies by the
  room's light: a dark room's rims stay dark. The picture is also read a little aside by the view and the depth
  (`mtl_mark_parallax`), so the floor of a crater moves against its rim as the eye passes.
- **The wall in the mark.** The owner's second look (2026-12-31): the marks were sharper than the coarse picture of the wall,
  and a slot that the wall's picture paints black was torn like metal. The fragment reads the wall's albedo under it
  (framebuffer fetch, which every Apple graphics chip has; on another the pipeline is not made and no mark is drawn). Where
  that is nearly black (`mtl_mark_solid`) there is no mark, so the hole stays a hole. Elsewhere three fifths of the mark's
  colour are the wall's own, lighter or darker (`mtl_mark_tone`), so its colour and grain go on through the mark. No place of
  a mark is brighter than 1.35 times the wall (`rm_mark_lighter`): before, the torn rim of a bullet hole came out nearly white
  on a dark wall. A mark takes the ones under it for the wall, so a burst in one place grew lighter with each hit, to a
  nearly white patch on a dark floor; now only the first mark of a place lightens the wall, and one over another does not
  (`rm_marks_under`). A small mark's picture is read from a mip level with at most 1.5 texels a map unit (`mtl_mark_soft`); a wall
  has one. A later mark sees an earlier one as wall: in the dark middle of a crater it shows nothing.
- **Glow.** The middle of a blaster's burn is bright orange and cools in 1.2 seconds. It is albedo like the rest, so
  it is as bright as the room's light makes it, and no light source.
- **Not done.** The G-buffer's normal is not bent: the encoded normal cannot be blended by an alpha, and the
  ray-traced passes read it for the wall. Stone and metal walls share the one look.

## The pictures of the marks

`rm_mark_texture` draws them by arithmetic: distances, polygons from an integer hash (the finalizer of MurmurHash3,
which is in the public domain), smooth noise from the same hash, and fixed colours. No art file is read or shipped,
and nothing was taken from another game, so the code's licence (GPL 2 or later) is the pictures' and no other licence
question arises. The tests check that two runs give the same bytes, that every tile's edge is empty and level, that
each tile differs from every other, and that a bullet's dark middle is the smaller part of its mark.

## Memory

The ring is 512 entries of 1032 bytes (528 KB), the mark being cut 16 of them (16 KB), a frame's vertex array 1.3 MB and the
picture's bytes 2 MB, all static in the renderer and untouched while the setting is off. With `r_marks 1` the picture is one
512 by 1024 RGBA8 texture with mipmaps (2.8 MB), and a frame with marks takes 80 bytes a vertex from the frame ring (52 before TASK436). The
picture is drawn while a map loads, or at the first hit when `r_marks` is set to 1 in the level
(`rm_marks_scene_makes_the_picture_with_the_map`). The pipelines are still made at the first draw.

## What is measured

Nothing is timed here; the card moved the cost to #1805.

## Pictures

Two runs in a window of 1280 by 720 in `base1`, *Enhanced* and *Ray traced*: the player stands before a wall of
`e1u1/metal2_1` (starts added to the map's entities, no monsters), each weapon fires, the frame is taken, `r_marks` is set to
0 (which also forgets the marks), and the frame is taken again from the same place. The first run led to the repair of two
marks: the blaster's was still an even black blob, and the middle of the rocket's a pale shape with straight sides. The second
run has the marks as they are here. The pictures are kept outside the repository. Looked at, off beside on at 1:1:

| What | On, where off has the bare wall |
| --- | --- |
| machine gun, head-on | a cluster of dark, torn holes; a light, broken rim where a hole lies alone |
| super shotgun, head-on | a spread of smaller, dark dents, a few with a light rim |
| blaster, head-on | a small dark hole with a ragged border and a brown, partly bright lip below it |
| rocket, head-on | grey, sooted, broken stone in the middle, long thin cracks out of it, splinters, patches of soot |
| machine gun along the wall | the same holes, squeezed by the angle as the wall's picture is; none stands off the wall |
| rocket along the wall | *Enhanced*: soot and two cracks; *Ray traced*: as dark as that end of the wall, hard to make out |
| railgun, head-on | one small, clean, dark hole |
| machine gun, on a dark floor | dark holes; the first of the burst lies in a slightly lighter chip |
| machine gun, on a rock ceiling far above | small dark holes with light specks |
| a rocket's and a grenade's mark on a dark floor | soot and long cracks, darker than the floor round them |

The last four rows are a third run, off beside on as well. The two marks in the last row were placed with `r_mark`: a rocket
throws the player off, and a grenade rolls away. The way from a grenade at rest to its mark is held by a unit test alone.

In both looks the marks are as light or dark as the wall they are on.

## What is left

- #1805: the cost at 5120x2880 and the owner's look.
- Not looked at in a picture: a blast's mark on a ceiling (the unit tests hold that each weapon's mark has its kind, its place
  and its whole area on a floor, a ceiling and a wall), a blast over many small faces, a mark right at an edge (the unit
  tests hold that none hangs over it), and the blaster's glow in its first second.
- A mark is not drawn on doors, lifts or other moving parts (decided in the card).
- No dent with TASK423's surface depth; only the albedo is written.
- A blast marks only faces that an axis line from its centre meets within 44 units; a wall that lies between the axes
  (the blast in a corner cut at 45 degrees) is still met, a face behind a pillar is not.
- A blast's mark on the floor in front of a closed door, or of a wall thinner than the mark is wide, goes on over the floor
  behind it, where that is one plane with it: the square is cut to the faces of the map, and the line looks for a door only
  up to the mark's middle.
- A mark is one square; it does not wrap round an outside corner, where the other face stays clean.
