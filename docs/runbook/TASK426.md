# TASK426: light is seen in the air

`r_rt_air 1`, a trial, off by default: lamps glow in the air about them and
shafts of light fall through openings, in *Ray traced* and *Enhanced*. Its
settings are in `doc/040_cvarlist.md`.

## How the picture is made

- `rm_rta_trace` (`rm_rtair.metal`) runs at half the size on each axis. Along
  the ray from the eye to what the G-buffer shows it asks 24 places, closer
  together near the eye, each moved within its share of the ray from frame to frame. At a place it takes
  one of the lights in reach by chance, a strong one more often, in the
  measure that keeps the mean right, and one ray asks whether that light is
  seen; a second ray asks for the sun, and where the sun is seen two rays upward
  ask whether there is a roof.
- `rm_rta_gather` smooths that within a like depth and blends it with the last
  view's. It looks that up where the middle of the light was then, not where
  the wall behind was, and holds it to what this frame shows around the pixel.
- `rm_fragment_rta` puts the light over the lit picture, after the water's
  reflections and before the translucent faces, particles and sprites, which
  therefore have no haze before them.

## What to know before a change

- It has no lights of its own. It reads the direct light's buffer, grid, styles
  and sun (`rmb_rtdir_frame`). *Enhanced* does not trace that pass, so there it
  lends them (`RM_RTDir_Lend`): the map's lights are uploaded and nothing of the
  direct light is traced. The lights are read from the map's file at its load
  (`rm_rtdata.c`), in Enhanced whether or not `r_rt_air` is on, so that it can be
  turned on in the middle of a map.
- A glowing face and a light entity are not the same in the air
  (`MTL_RTA_FACE`, `MTL_RTA_POINT`). A player sees the lamp of the first. The
  second is often a helper of the map's author with no lamp there, so a glow
  close about it would hang in the empty air.
- Shafts have a shape because the even part is held down: what a light gives a
  place less than `MTL_RTA_BASE` is left out, a long way through sunlit air
  counts for little more than a short one (`MTL_RTA_OPEN`), the sun's part has a
  most (`MTL_RTA_VEIL`), and under the open sky only `MTL_RTA_YARD` of it stays.
  Without the last two a yard is an even fog and its black turns brown.
- The sun's colour in the air goes from the sky's toward a warm white
  (`MTL_RTA_PALE`); a red sky otherwise tints the whole picture.
- The light is added. What is behind loses at most `MTL_RTA_HIDE` of itself,
  which is what keeps a monster in a dark room visible.
- The lights of shots and explosions are left out: the picture is kept over the
  frames, so a flash would leave a trail.
- The history starts anew after a view that was left out, a new size, and a jump
  of the eye of 128 units or more.

## Open

The cost, the place in the presets, the pairs over demo1 and demo2, and whether
the strengths are the owner's: this is the first look.
