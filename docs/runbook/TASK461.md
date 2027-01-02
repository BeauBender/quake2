# TASK461: a bolt's hit is hot light, not a ball of polygons

`r_burst 1` ([TASK457](TASK457.md)) drew fire for the large explosions and left the small ones as the game's models.
This card takes the ball of a bolt's hit, and on the way three things that the evidence run of the batch found: the
fire's image in water was paler than the flame ([TASK459](TASK459.md)), an explosion ended without dark smoke
(TASK457), and the game's flash at a shot's hit is a white ball with flat faces. All of it is behind `r_burst`, which
stays off by default; with `r_burst 0` every picture is as it was.

## What the game draws

- **The ball.** `TE_BLASTER` (a blaster's and a hyperblaster's bolt), `TE_BLASTER2` (green) and `TE_FLECHETTE` (blue,
  both of the addons) make an explosion of the model `models/objects/explode/tris.md2`: 5 frames `explod01` ..
  `explod05`, a radius of about 7 units at first, then 2.5 to 4, moving out along the face's normal. It lives three
  tenths of a second and its alpha falls from 1. The blaster's is lit by the room (and so mostly yellow), the other two
  are bright and translucent and take skin 1 and 2.
- **The direction.** The event carries the normal of the face. The client turns the ball by it
  (`ent.angles[0] = acos(dir[2])`, `angles[1] = atan2(dir[1], dir[0])`), and that is all the renderer gets.
- **No plane.** When the bolt meets something with no plane the game writes no direction, which the protocol sends as
  the first of its 162 directions.
- **A monster.** The base game sends the event only for what takes no damage (`blaster_touch`): on a monster there is
  blood or sparks and no ball. The pictures show the same on both sides.

## What r_burst 1 draws in its place

In *Enhanced* (as the menu writes it) and *Ray traced*, for the game's own file of the ball alone (its size and sum,
`rm_burst_files`; a mod's model under that name is drawn as it is):

- **A flat room of light on the face.** 12 units each way along the face and 4 out of it (`rm_burst_hit`), marched by
  the fragment function with 12 samples (`rm_hit_walk` in `rm_burst.metal`; the arithmetic is `mtl_hit_at` in
  `common/mtl_burst_math.h`, which the host test runs as the shader does). In it:
  a middle that is white for the first 0.06 s; a pool with a ragged rim that shrinks and is gone at 0.18 s; tongues
  that run out along the face and fade. The circle is cut into 8 to 12 sectors by the hit's seed; each has one
  tongue somewhere in it, of its own width, length (0.35 to 1 of the reach, most short) and strength, and three in
  ten have none. So the outline is a few uneven tongues, and neither a ball nor a star with even rays.
- **The bolt's colour.** Orange for the blaster (skin 0), green and blue for skins 1 and 2 (`mtl_hit_colour`), each
  going white with the heat. The base game cannot fire the green and the blue bolt, so they were not seen in the
  game; the host test holds their colours.
- **The game's time.** All of it falls with `(1 - age / 0.3)^2` and is nothing at three tenths of a second; the age
  is the frame's place in the run, as for the fire. Measured on the near wall, the box of the hit is back at the
  room's picture in the same frame as with the ball (frame 44 of 60 a second after a shot at frame 25).
- **Which face.** The direction from the ball's angles (`rm_burst_hit_dir`). A face of the world within 3 units along
  it gives its own normal (`R_BurstFace`, which walks the tree as the marks' `RM_MarkNode` does); where there is none (a
  door, a lift) the event's direction is the plane. The game's "no plane" direction, and a face of glass or water,
  give a small light without a plane that faces the eye, 7.2 units each way and 2 deep (`RM_BURST_HIT_FREE`).
- **Not through a wall.** Every sample stops at the depth of its pixel, as the fire's do, at each of the four places
  of a pixel after a scaler. Light under the face fades between 1.5 and 4.5 units behind it (`mtl_hit_backed`), and a
  ray that starts behind the face meets nothing (`mtl_hit_span`). No picture from behind a wall was made; the two
  rules are held by the host test.
- **Two hits at one place differ**, and one hit is one picture for its life: the seed is the place, the yaw and the
  tenth of a second in which the game made the ball.
- **Many at once.** The client has 64 explosions and the list of bursts has 64 places (`RM_BURST_MAX`), so a
  hyperblaster that never pauses fills it no further than the fire could. One more than the list holds is drawn at
  once, out of its order, and nothing is written past the list.
- **No depth, no mirror.** A hit writes no depth (the fire does, for the sparks behind it), and the water's mirror
  takes no hit for a fire.
- **What it lights and its sparks** are the game's and unchanged: the light of 150 units and the particles are made
  by the client, not by the model.

## The game's flash

The white ball with flat faces and yellow flecks that hangs in the air for a moment is `models/objects/flash/tris.md2`
(`CL_SmokeAndFlash`: where a bullet or a shot's pellet hits, and at the muzzle of a monster's gun). It is bright, lives
a tenth of a second, and comes with a second model, a puff of smoke (`models/objects/smoke/tris.md2`). With `r_burst 1`
the flash, again the game's own file alone, is the light of a hit without a face (`rm_burst_flash`): nothing says
which way the wall faces there. Its colour is a yellow white, and the whole course of a hit's light runs in its tenth
of a second. The welding sparks' flash is a beam and is left alone. The puff of smoke stays the game's model.

## The end of a burst is smoke

The evidence run found that an explosion of TASK457 ends as a thin orange haze, nowhere more than 9 levels of 255
darker than the place without it. Two causes, by reading and by the pictures: what burned kept a fifth of its heat to
the end, which still counted as fire, and what a ray's sum covered was cut to the model's alpha at that age, a third
and less after the first second.

- **The fire goes out** between 0.8 and 1.2 s (`mtl_burst_out`): the heat of every place, and the glow in the smoke's
  middle, fall to nothing. What is left is smoke, which takes the room's light alone: in a dark room it is black.
- **The smoke has a share of its own** (`mtl_burst_smoke_left`): all of it for 0.87 s, as the fire's, then
  `t (2 - t)` with `t` from 1 at 0.87 s to 0 at the burst's end, which is the game's. A sample's and a ray's part of
  fire is held to the fire's share as before, its part of smoke to the smoke's (`mtl_burst_left_of`).
- **What that hides, and for how long.** For the 1.5 s of the game's explosions:

  | age, s | the game's model hides | the fire's share (as before) | the smoke's share |
  |---|---|---|---|
  | 0.9 | 1 | 0.91 | 1.00 |
  | 1.0 | 0.375 | 0.34 | 0.96 |
  | 1.1 | 0.3125 | 0.24 | 0.87 |
  | 1.2 | 0.25 | 0.16 | 0.73 |
  | 1.3 | 0.1875 | 0.09 | 0.53 |
  | 1.4 | 0.125 | 0.04 | 0.29 |
  | 1.5 | gone | 0 | 0 |

  So from 0.87 s to the end, 0.63 s, a monster behind the densest smoke is hidden more than behind the model at that
  age, by up to 0.58 of the picture, at one second. It is never hidden more than by the model in its first second,
  which is opaque, and not for longer than the model lives. The weakest noise is eaten away from six tenths of the
  life on, so by 1.3 s the smoke is holes and wisps.
- **Thin on the way.** Once the fire is out a sample's smoke counts half (`mtl_burst_wisp`).
- **The mirrors** keep the fire's share for the whole burst: in water the end of an explosion is thinner than in the
  view.

## The fire in water keeps the flame's hue

The image of an explosion in `base1`'s water was a pale gold under an orange flame. Measured on a rocket's explosion
over the pool, the flame where it is lighter than before by 12 levels and its image where it is lighter by 10: the
image was the flame's colour at about half its light, over the water's own face, which the explosion lights, and over
what is behind the water. Its hue was up to 13 degrees redder than the flame's and it had a quarter of the flame's
saturation. No limit cut it: cutting the fire at 1 by each colour and not by one number changed next to no pixel.

The image now gives up nine tenths of its least number in all three, which keeps its hue, and is brought back to the
brightness it had (`mtl_rtw_fire_rich`, in moving water and in a still pool). Hue of the flame and of its image, in
degrees, at frames 21, 24, 27, 30 and 33 of 60 a second (the explosion starts at 20):

| look | the flame | the image before | apart | the image now | apart |
|---|---|---|---|---|---|
| Enhanced | 44.2 43.9 39.8 38.8 37.2 | 30.9 32.3 34.4 35.5 36.4 | 13.3 11.6 5.2 2.6 0.2 | 34.0 35.6 37.8 40.4 41.1 | 10.2 8.3 2.0 1.6 3.9 |
| Ray traced | 42.9 43.6 39.3 38.3 36.4 | 32.6 32.5 33.5 33.9 34.8 | 10.3 11.1 5.7 3.8 1.0 | 36.4 36.5 37.4 39.4 40.0 | 6.4 7.1 1.9 1.1 3.6 |

The image's mean colour at frame 24 in Enhanced went from 172, 148, 121 to 174, 149, 111, and at frame 33 from 162,
133, 89 to 165, 134, 67: as bright as it was, and less grey.

## The pictures

Pictures are from the game's data and are kept privately, not in the repository: a sheet of pairs at 1:1 (the game's
picture on the left, `r_burst 1` on the right) and a film of 7.6 s at half speed. Looked at cold, at 1280x720, in
`base1`: a wall at 100 and at 600 units, a floor, a soldier, a dark wall, a hyperblaster held, a shotgun's pellets, in
*Enhanced* as the menu writes it and in *Ray traced*; the near wall also with `r_bloom 0` and `1`, `r_metalfx 2`, and
`r_metalfx 3` with `r_rt_denoiser 2`.

- **Near and far.** In place of a yellow ball with flat faces there is a hot spot, white to yellow in its middle for
  the first pictures, with thin orange tongues of uneven length along the wall. At 600 units both are a small orange
  spark of a few pixels.
- **Five frames in a row.** Over the box of the hit the largest change from one picture to the next is the game's own
  light going on and off, and it is no larger than with the ball: 11.5 against 12.3 levels on the dark wall, 11.9
  against 14.2 on the floor.
- **The hyperblaster.** One hot spot after another; no pixel of the hit's box is white (250 or more in each colour) in
  any of 71 frames in either look. The largest step is 27.8 against the ball's 34.2 in Enhanced and 11.6 against 16.5
  in Ray traced.
- **Bloom and the scalers.** With `r_bloom 1` the hit has a soft glow round it. With `r_metalfx 2` it is as without a
  scaler. With `r_metalfx 3` and the denoiser it is drawn after the scaler, as the fire is, and is there; the game's
  sparks are smeared away in that mode with the setting off too.

## What differs from the ticket's words, and what still looks wrong

- **Within ten degrees:** nine of the ten measured frames are; the first frame in Enhanced is 10.2 apart (13.3
  before). The image is still far less saturated than the flame (0.26 to 0.43 against 0.8): two thirds of what shows
  there is the water.
- **The tongues are thin.** From straight on, in a dark place, a hit reads as a small star of uneven rays, a little
  like the legs of a spider; it is no ball, but it is not a splash of liquid fire either.
- **On a floor seen flat** the light's height shows as short upright strokes over the tongues.
- **A hit on a door or a lift** lies on the event's plane and is cut by the depth of what is there; it was not seen.
- **Green and blue** were not seen in the game, and an addon's own copy of the ball, if it differs from the base
  game's file, keeps the ball.
- **The smoke of the end is flat inside.** It is dark, its rim is torn, and holes open in it, but a ray through it
  is mostly at the share it may cover, so it reads as a grey pane with a ragged edge more than as rolling lumps. Its
  lumps rise by the noise's drift alone.
- **The puff of smoke** beside the game's flash is still a ball of polygons, now with a light in it that shows
  through the puff, since the light writes and tests no depth against what is translucent.
- **A hit is in no mirror**, and the water's mirror shows the end of an explosion thinner than the view does.
- No speed was measured (TASK431).

## Off is off

Every 30th frame of `demo1` as the pin capture writes it (640x360, a fixed seed), in Stock, Retro, Enhanced as the
menu writes it and Ray traced, with `r_burst 0`, from the renderer of the branch this lane started from and from this
lane's: 92 frames, none differs. And Stock and Retro with `r_burst 1` in this lane's renderer against `r_burst 0` in
the other: 46 frames, none differs.

## The tests

- `tests/metal/rm_burst_test.c`: the rules of a hit (the direction and the game's "no plane", the room's axes, the
  light without a face, the colour by skin, the refusals, what the fragment function is told), the light's
  arithmetic (gone at the game's time and at the room's end, tongues uneven over 32 seeds and of more than one
  length, the colours, a white middle at once and none at 0.13 s, no step from one sixtieth of a second to the next,
  two seeds two pictures, three hits of a hyperblaster with no white outside their middles, what a wall hides), the
  game's flash, and the end of a burst (the fire out, the smoke dark and lit by the room alone, the smoke's share
  never under the fire's, never over 1, none at the end, without a step).
- `tests/metal/rm_rtglass_test.c`: the image's colour keeps its hue and its brightness and gives up its white.
- `tests/check-ref-metal.sh`: 36 mutants of the hit, the flash and the smoke and 6 of the image's colour, each refused
  by the host test, and the source lines that no host test draws (the two fragment functions march a hit, a hit has
  no depth and no mirror, the flash goes the hit's way, the fire's march takes the smoke's share, the water takes
  the image's colour in both places).
