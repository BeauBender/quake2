# TASK426: light is seen in the air

Card #1800. `r_rt_air 1`, off by default and in no preset: lamps glow in the air about them and
shafts of light fall through openings, in *Ray traced* and *Enhanced*. Its
settings are in `doc/040_cvarlist.md`.

*Enhanced* is `r_presentation 1`, and also what the menu and the presets write
for it: `0` with one or more of the ray-traced layers on. It is the bloom's rule
(`mtl_bloom_look`). A first version asked for `1` by name, so a player who chose
*Enhanced* in the menu got no haze at all. `RM_RTAir_Wanted` asks
`rm_rtfx_wanted_but` whether another effect is wanted, and not `R_BloomLook`: the
air stands in the same table, and would ask itself without end.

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
  (`rm_rtdata.c`), in every look but *Retro* and whether or not `r_rt_air` is on, so
  that it, or *Enhanced* in the menu, can be turned on in the middle of a map. That
  reads the map's texture files once more at each load. No picture changes by it: no
  pass asks for the lights while neither the air nor the direct light is on.
- A glowing face and a light entity are not the same in the air
  (`MTL_RTA_FACE`, `MTL_RTA_POINT`). A player sees the lamp of the first. The
  second is often a helper of the map's author with no lamp there, so a glow
  close about it would hang in the empty air.
- Shafts have a shape because the even part is held down: what a light gives a
  place less than `MTL_RTA_BASE` is left out, a long way through sunlit air
  counts for little more than a short one (`MTL_RTA_OPEN`), the sun's part has a
  most (`MTL_RTA_VEIL`), and under the open sky only `MTL_RTA_YARD` of it stays.
  Without the last two a yard is an even fog and its black turns brown.
- Who stands in a shaft looks through it every way, and that was one flat veil over
  near and far walls alike, in both looks and at each brightness. So the sun's light
  in the air counts next to nothing right before the eye, half at 300 units and
  nearly whole beyond (`MTL_RTA_BEFORE`, `mtl_rta_before`). A shaft across the room
  stays, and the one that the player stands in shows its edge on the far side. Only
  the sun's light has this rule; a lamp's glow is as it was.
- The sun's colour in the air goes from the sky's toward a warm white
  (`MTL_RTA_PALE`); a red sky otherwise tints the whole picture.
- The light is added. What is behind loses at most `MTL_RTA_HIDE` of itself,
  which is what keeps a monster in a dark room visible.
- The lights of shots and explosions are left out: the picture is kept over the
  frames, so a flash would leave a trail.
- It takes the same exposure and the same sun in both looks (`rmb_rtdir_set_plain`), whatever
  `r_rt_adapt` and `r_rt_live` (TASK433) do to the walls, so one number looks the same in
  both. A dark room that is lifted keeps its haze as it is; a bright view that is taken
  down takes the haze down too. What both on do to each other is in `TASK433.md`.
- A lamp that fills the eye's own place would give a light without end: what one
  ray brings is held to `MTL_RTA_STORE`, and a value that is no number is stored as 0.
- The history starts anew after a view that was left out, a new size, and a jump
  of the eye of 128 units or more.

## What holds it

- `tests/metal/rm_rtair_test.c`, on the host: the places along the ray, the choice
  of a light and its odds, what a face and a point give, the sun's part, the two
  ends of the strength, what is behind the haze, the history's rule. Fifteen
  mutants of `common/mtl_rtair_math.h` are refused.
- `tests/metal/rm_rtairscene_test.c`, on the host: in which looks the air is wanted,
  with each layer alone, that the walk over the table ends, and after a load in which
  look the lights are there. Five mutants are refused.
- `air()` in `tests/metal/rmb_light_probe.m`, on the GPU: a lamp over a half that a
  roof covers, the sun through an opening, a light switched off, a jump of the eye,
  and the two switches that must show nothing, and the sunlit air right before the eye, which adds nearly nothing.
  Seven mutants are refused.

## How strong

The owner saw it on an iPad on 2027-01-01 with a slider on the density: 2 was
"almost invisible", and it may go higher. Thicker air takes nearly as much of a far
lamp's light as it shows, so the strength is what makes it seen. The defaults are
`r_rt_air_density 1.5` and `r_rt_air_strength 2` (both were 1), set in
`RM_RTAir_Init` alone; the strength goes to 8. The final number is the owner's to
name. It stays off by default.

## To tint it

`rm_fragment_rta` (`rm_rtair.metal`) is the one place where all of the air's light, the
sun's and the lamps', goes into the picture: a colour multiplied into `sum` before the
tone keeps its look there. The sun's alone is the line `sun` in `rm_rta_trace`, where
`MTL_RTA_PALE` and its warm white stand. The measure of `r_rt_adapt` (TASK433) reads the
air before that place, so a strong tint belongs into it too.

## Pictures

@@PICS426@@

## Not looked at, and open

@@OPEN426@@
- The cost at 5120x2880 in demo1 and demo2 and the frame rate it leaves are not
  measured here; that is #1805.
