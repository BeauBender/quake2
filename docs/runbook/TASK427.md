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
  the picture and its relief.
- `rm_marksscene.c`: `r_marks`, `r_mark`, the walk through the map's tree to the faces near the hit (as `R_MarkLights` walks
  it, from the world's first node, so a door's faces are never reached), and the draw.
- `rmb_marks.m`, `rm_marks.metal`: one draw on the G-buffer raster's encoder, after the world and the models and before
  the resolve. It writes the red, green and blue of the albedo attachment alone, the mark's colour, shaded by the
  slope of its relief, over the wall's by the mark's alpha. Depth is tested (less or equal) and not written. The normal, the material, the motion vector, the light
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

## The look of a mark

The owner's first look (2026-12-31): the marks were black circles with no depth, scarring or irregularity. What a
bullet does to stone or plaster, from descriptions of impacts and of how games draw them (no picture or texture of
another program was read or copied): a small deep middle inside a wider, shallow, broken dish; an outline that is
chipped and angular; fresh, lighter material where it broke; short cracks of unequal length; loose chips farther out;
the deep middle off the dish's middle.

- **The picture.** `rm_mark_texture` draws twelve tiles of 128 by 128 texels: four variants of a bullet's mark, four
  of a pellet's, and one each for the blaster, the railgun, the rocket and the grenade. A crater (`mark_crater`) is a
  polygon of five to ten corners at unequal distances (the broken outline), a dark middle off its centre, cracks that
  wander and thin, and splinters round it. A bullet's dish is of light material, so at a distance the mark is a light,
  angular chip with a smaller dark hole, not a dot. A rocket's and a grenade's soot is broken into patches, with a
  shallow cracked crater in the middle. A blaster leaves an uneven burn with a ring of ash.
- **Variants, turn, size.** The tile (`rm_mark_tile`), the turn (`rm_mark_angle`) and, for a bullet and a pellet, a
  size of 0.7 to 1 follow from a hash of the place: neighbours differ, and the same hit in a demo gives the same mark.
- **Depth.** Each tile has a depth, kept in the picture's lower half: its slope along both axes, the depth itself
  and where a burn glows. The fragment shades the colour by the slope (`mtl_mark_shade`) against one fixed light of
  the map, from above and a little aside, since a lightmap has no direction: the side of a crater towards the light is
  dark and the far side bright. The light is given to each mark in the mark's own turned axes (`rm_marks_emit`), so
  the shading does not turn with the mark. The shade multiplies the albedo, which the resolve multiplies by the
  room's light: a dark room's rims stay dark. The picture is also read a little aside by the view and the depth
  (`mtl_mark_parallax`), so the floor of a crater moves against its rim as the eye passes.
- **The wall in the mark.** The owner's second look (2026-12-31): the marks were sharper than the coarse picture of
  the wall, and a slot that the wall's picture paints black was torn like metal. The fragment reads the wall's albedo
  under it (framebuffer fetch, which every Apple graphics chip has; on another the pipeline is not made and no mark is
  drawn). Where that is nearly black (`mtl_mark_solid`) there is no mark, so the hole stays a hole. Elsewhere three
  fifths of the mark's colour are the wall's own, lighter or darker (`mtl_mark_tone`), so its colour and grain go on
  through the mark. No place of a mark is brighter than 1.5 times the wall (`MTL_MARK_LIGHTER`): before, the torn rim of
  a bullet hole came out nearly white on a dark wall. A small mark's picture is read from a mip level with at most 1.5 texels a map unit
  (`mtl_mark_soft`); a wall has one. A later mark sees an earlier one as wall: in the dark middle of a crater it shows
  nothing. No picture of the game was made with this yet.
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

The ring is 512 marks of 1008 bytes (516 KB), a frame's vertex array 1.2 MB and the picture's bytes 2 MB, all static
in the renderer and untouched while the setting is off. With `r_marks 1` the picture is one 512 by 1024 RGBA8 texture
with mipmaps (2.8 MB), and a frame with marks takes 48 bytes a vertex from the frame ring.

## What is measured

Nothing is timed here; the card moved the cost to #1805.

## Pictures

One run in a window of 1280 by 720 on `q2dm1`, *Enhanced* and *Ray traced*, `r_marks 1`: at each of five stops the
weapon fires, the frame is taken, `r_marks` is set to 0 (the marks are kept and not drawn), and the frame is taken
again from the same place. The pictures are kept outside the repository.

| Stop | Off (left) and on (right) |
| --- | --- |
| machinegun burst on a wall, about 200 units away | *Enhanced*: three light, angular chips, each with a smaller dark middle, of unequal size and turn; without them the wall is bare. *Ray traced*: the same marks, much darker with the wall, one of them still to be made out |
| the same burst on the floor, seen at a low angle | *Enhanced* and *Ray traced*: a small cluster of chips on the floor where there was none, squeezed by the angle as the floor's texture is, none of it standing above the floor |
| shotgun, blaster, rocket | the wall hit was too far and too dark to judge the mark: these three pairs show nothing that can be told |

What the pictures do not show, and stays open: the marks at 100 to 150 units on a bright wall, the relief's lit and
dark sides close up, the picture's shift as the eye passes, the blaster's glow, the rocket's and the grenade's mark,
and a mark next to an edge. Every frame of a pair differs in more than the marks (the weapon's idle movement, the
ray-traced passes' noise), so a count of differing pixels says nothing here; the off frames were not compared
byte for byte with a build without the change.

## What is left

- A pictures run in a bright place at 100 to 150 units with all four kinds, a 1:1 crop and a look along a wall; the
  run above was the only one after the new look was written, and no correction was made after it.
- The checks of the whole change on the final commit (`scripts/lane-checks.sh`, `tests/check-ref-metal.sh`); the unit
  suite ran green on it.
- #1805: the cost at 5120x2880 and the owner's look.
- A mark is not drawn on doors, lifts or other moving parts (decided in the card).
- No dent with TASK423's surface depth; only the albedo is written.
- A blast marks only faces that an axis line from its centre meets within 44 units; a wall that lies between the axes
  (the blast in a corner cut at 45 degrees) is still met, a face behind a pillar is not.
- A mark is one square; it does not wrap round an outside corner, where the other face stays clean.
