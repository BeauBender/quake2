# TASK433: the light that is in the room now, and a brightness that follows it

Card #1812. Both parts are for the Ray traced look (`r_presentation 3`) alone, off by default and in no preset:
`r_rt_adapt` and `r_rt_live`, with their strengths, are in [the list of settings](../../doc/040_cvarlist.md). A view
that *Enhanced* lends its lights for (TASK426's air) never has either. The owner has not judged the look yet.

## What was there

- **Brightness.** One exposure a map, fitted at its load.
- **Returned light.** A returned ray read the stock lightmap where it ended.
- **Did a rocket light the returned light? Only partly.** Under this look the stock path still adds the moving lights
  to the lightmaps of the faces that are marked and drawn in this view (`R_AddDynamicLights`), and the returned ray
  reads those. So the light was there without a shadow, cut at a lightmap's brightest, and missing from every face
  behind the player.

## Brightness

- `rm_rtexp_meter` takes the mean log light of every eighth pixel's world light before the brightness, and the host
  reads it two or three frames later. The goal is `(r_rt_adapt_goal / mean) ^ r_rt_adapt_amount` within the two limits.
- It moves by time: at most 3 stops a second, then an exponential end. Up at once; down only when the views have asked
  for less for half a second on end, so an explosion does not darken its own picture.
- The factor goes on the exposure, the sky, the sun and the bounce in the host's view, so the models follow.
- What is drawn over the traced picture in the stock light has to ask for it: `RM_RTDir_Bright` gives the brightness that
  this frame's view was handed over with, and 0 where nothing is followed. Smoke, dust and blood with `r_particle_soft`
  do ([TASK428](TASK428.md), "In Ray traced with a brightness that follows").
- While either switch is on the light is traced at 1/16 of its size. The 16-bit target ends at 1, so it then holds 16
  times as much. `rm_rtexp_tone` brings it back after the accumulation, with the contrast and a soft end at 1.6.

## Returned light

- With `r_rt_live` the host asks `rm_rtdir.metal` for no bounce, and a pass of its own (`rm_rtlive.metal`) adds the returned light before the accumulation.
- Where a ray ends: two of the map's lights and faces, chosen by strength with their odds taken out, and one moving
  light, each with a shadow ray; the sun and the sky; the face's own glow; and a quarter of the stock lightmap in place
  of the later turns. All times the mean colour of the face's texture.
- The moving lights reach further and an explosion's is orange, direct and returned (a ball of fire since [TASK453](TASK453.md)). The added reach grows with the
  square of the light's size: with the same factor for all, a rocket in flight lit a room as much as its explosion.
- A shot's light ends softly while either switch is on (`mtl_rtshot_add` in `common/mtl_rtmove_math.h`). The stock rule
  stops at 64 of 255, along the straight lines of its eight-sided distance. Made brighter by `r_rt_adapt` that stood as a
  yellow patch with hard edges on a dark wall beside a muzzle flash. Here the same strength runs out from 128 to 0 and the
  distance is a circle's, so the light reaches a little further and is weaker at its rim; near by it is the stock one. The
  host marks such a light with `MTL_RTSHOT` where a ball of fire has its radius; with both off it does not, and the
  stock rule is asked to the bit.
- The returned light alone is smoothed before it is added (`rm_rtlive_add`, `r_rt_live_smooth`): seven by seven pixels,
  1, 5 and 6 away to each side (`mtl_rtlive_tap`), of the same plane. The filter that follows the accumulation works only
  on pixels with a short history, so it left the grain of a settled picture.
- The distances are uneven for a reason. Two, four and six away, as at first, an even pixel never meets an odd one: each
  second pixel keeps the noise of its own, and that is a grid. With MetalFX's denoiser (`r_rt_denoiser 2`,
  `r_metalfx 3`) no filter and no history of ours follows, so it was seen, every fourth pixel of a picture drawn
  from half size. Now at most a quarter of any pattern of 2 to 4 pixels is left, for as many reads and as far a reach.
- Models keep the stock bounce.

## Comparing two pictures

- `r_rt_adapt 2` holds the brightness. Without it the picture with more light is made darker, and the two look alike.
- The settings are saved. A config written by an older build keeps that build's defaults: take the `r_rt_adapt` and
  `r_rt_live` lines out of it before judging new ones.

- An explosion looks pink with the brightness alone, and that is its colour: the game gives it red 1, green and blue
  0.5. Off, the middle of the wall is cut at a lightmap's brightest in all three channels and turns grey, and only the
  edge shows the pink. The brightness and the soft end are one factor for the three channels. `r_rt_live` makes it orange.

## A pass that reads the view's light

- While either switch is on, the view's light is kept at the brightness / `MTL_RTEXP_HEAD`. A pass that compares that
  light with the lightmap, with a fixed limit or with a step of the shown picture has to scale by the same factor.
- The direct light itself was such a pass. Since TASK419 it asks no shadow ray for a light too weak to be seen in the
  picture, and it took the sixteenth for the picture's light, so it left out sixteen times as much as it may.
  `rm_rtdir_view_head` now gives it the brightness that is shown beside the one that is stored, and `rm_rtdir.metal`
  weighs by that (`shown`). With both switches off the value is 0 and the kernel weighs as it did.
- Of the passes that are here, the air (TASK426) is given the view without it (next part). The mirror on
  metal (TASK432) reads a stored light, the lightmap where its ray ends, and holds what it gives under a fixed cap.
  Both take the factor from `bounce[2]` of the view, where `rm_rtdir_view_head` leaves it (0, which counts as 1, with both
  switches off). Without it polished metal was up to sixteen times too bright.
- What was read for the same fault and needs nothing: in `rm_rtdir.metal` the lamps, the sky, the sun, the moving lights
  and the stock bounce, which go by the view's own scaled values; in `rm_rtlive.metal` the lightmap's share, scaled by
  the host, and `MTL_RTLIVE_LIMIT`, which is a limit of the shown light; in `rm_rtair.metal` every term, since it is
  given the plain view; the marks' second draw, which writes a tilt and no light.

## The switches in the middle of a map

- The head room is another scale, so the accumulation starts again when it comes or goes (`thead` in `rmb_rtdir.m`),
  as it does for another `r_rt_direct_show`. Before, the first view was 12.7 times too bright and healed over 30 frames.
- A measure that no view has read yet is dropped when a map's lights are set and while `r_rt_adapt` is off. Before, a new
  map, and the switch turned on again, began at the brightness of what was seen before.
- Both switches need the tone pass, so `RM_RTDir_View` asks for it before it builds anything for them. Refused, or with
  `r_rt_adapt_contrast 0`, both are off and the view is the one without them.

## With light in the air

`r_rt_air` (TASK426) and `r_rt_adapt` together turned a dark room of base1 flat and bright orange: the brightness was
measured on the walls alone, so it went to its limit of 4, and it lifted the haze as well.

- The measure counts the haze. The next frame's `rm_rtexp_meter` reads the air's light of this one and adds it to the
  wall's, `MTL_RTEXP_AIR` times as strong: haze goes to the eye as it is, and of a wall's light the eye gets what its
  picture returns, about a third. So air before a dark wall lifts that wall less.
- The haze itself is not lifted (`mtl_rtexp_air`). It is drawn as the settings say while the brightness is above 1, and
  goes down with the rest below it.
- It is made from the exposure and the sun without these two switches (`rmb_rtdir_set_plain`), so it is the haze of
  *Enhanced*.

## A bright lamp keeps its colour

This part is no switch: it changes *Ray traced* wherever a light is too bright for the picture.

- Each channel of the light was cut at the picture's most by itself. A lamp of base1 is far above it in red and in
  green, both stopped at 1, and orange turned yellow. Stock scales the three together when it makes its lightmaps.
- `mtl_light_hold` does the same: the strongest channel stops and the others go down with it. It stands in the world's
  light (`mtl_rtdir_light`, `mtl_rtsky_light`), in a glowing face's own light (`mtl_rtdir_self_pack`) and, past the soft
  end of the two switches, in the finished pixel (`mtl_gb_held`).
- Light that reaches the most in no channel is what it was, to the bit. White lamps are too. A coloured one is darker
  in its weaker channels, and so is the floor right before it.
- So the stored pictures of the `rtprimary-*` scenarios may differ from a picture made now, with every switch off, and
  that is on purpose: wherever a coloured light is past the most.

## What holds it

- `tests/metal/rm_rtexp_test.c`, on the host: the card's test of the brightness (the same views at 30 and 120 frames a
  second, settled within two seconds, inside its two limits, a value that is no number leaves it where it was), the
  soft end, and the arithmetic of the returned light. 26 mutants are refused.
  `test_taps`: what the smoothing leaves of a regular pattern. `test_air` is the rule of the part above over 800 pairs of a wall's light
  and a haze: with the air on a wall is never lifted more, the view gains no more than the haze itself, and the
  brighter of two rooms stays the brighter one.
- `tests/metal/rm_rtdir_test.c`: what the host asks the kernel for with each switch.
- `tests/metal/rm_rtdirscene_test.c`, on the host: what the view, the lights, the brightness and the measure are with
  the tone pass there and refused. Four mutants are refused.
- `tests/metal/rm_rtmove_test.c`, `test_shot`: the soft end of a shot, as much light as before, round, the stock one near by and
  nothing from behind. Eight mutants of the header and three of `rm_rtdirscene.c` are refused.
- `tests/metal/rm_hdrlight_test.c`: a lamp's colour in each of the four places.
- `room_view()` and `rooms()` in `tests/metal/rmb_light_probe.m`, on the GPU: with the head room on and the brightness
  at 1 the picture is the plain one below the soft end; the returned light of a ceiling that a lamp lights, gone with
  the lamp; a glowing face; the lightmap's share; the meter, which reads
  more with the air on; the haze in the picture, the same at a brightness of 1 and 4 and less at a half.
  `smooth_grid()` runs the smoothing over stripes of every second pixel: 0.227 of them is left, and with the taps of
  before all of it. `seams()`: a switch turned on and off in the middle of a map, a measure of before, and a mirrored
  lightmap with the head room and without. Five mutants are refused.

## Pictures

Made in a window of 2600x1464 pixels, *Ray traced*, no MetalFX, and looked at. They
stay outside the repository.

- **A dark hall in base1**: with both switches on the far walls, the roof's beams and the monster come out of the
  black, and the lamp stays orange. With the light in the air on as well the picture keeps its dark and its bright
  parts at a strength of 2 and of 4.
- **A lamp switched off** (mine2): with `r_rt_live 1` the light that it returned goes with it. The floor before the
  player is 8, 4, 1 of 255 with the lamp on and 4, 2, 1 with it off; with the stored light it is 2, 1, 0 in both. The far
  red lamp's light stays. The place is very dark either way.
- **A rocket in a small room of grey-red brick**: off, one wall and the near corner are dark. With the live light the
  whole room is orange from the blast, the corner too.
- **The sun through an opening**: with the live light the crate, the pillar and the ceiling beside the patch of sun are
  lit by it; off they are nearly black.
- **Coloured lamps**: beside a blue lamp the wall goes over into the red of the sunlit floor; under an orange one the far
  wall turns red. A door stood open in one picture of the second place, so only its left half compares.
- **A dark corridor, then daylight**: the corridor comes up from a mean of 6 of 255 to 20 and 25, and the yard after it
  settles within two seconds without a white picture.

Three dark places, a monster 160 units and more away. The mean difference to what is behind it in steps of 255, and the
same as a share of the light of both:

| Place | off | `r_rt_adapt 1` | and `r_rt_live 1` |
|---|---|---|---|
| base1, the hall | 15.0, 0.64 | 21.8, 0.39 | 23.2, 0.40 |
| base1, before lamps | 16.5, 0.58 | 31.8, 0.43 | 38.0, 0.44 |
| jail1, a corridor | 11.7, 0.64 | 18.5, 0.53 | 16.9, 0.53 |

So the difference in the picture grows by 44 to 130 %, and the share falls: what was black behind the monster is no
longer black. Two to three times as many of its pixels differ by more than 6 steps. In the first place, with
`r_rt_adapt 1` alone, the lifted floor shows a fine grain.

*Enhanced* does not read the two switches: the same monsters there give the same numbers with and without them, within
the monster's own movement.

## How fast the brightness moves

The rule's own limit is 3 stops a second, a factor of 8. A fire fight by script in jail2, one value a frame of 1/60 s:

| | Frames | Brightness | Most in one second | In one frame |
|---|---|---|---|---|
| `r_rt_adapt 1` | 3,196 | 1.42 to 2.16 | 43 % up, 34 % down | 0.05 stops |
| and `r_rt_live 1` | 1,558 | 0.57 to 1.36 | 113 % up, 58 % down | 0.05 stops |

## Turning views, over demo1 and demo2

Every frame of both demos in a window of 640x360, drawn with the effect and without it. How much a frame blinks is how
much it differs from both of its neighbours beyond what those two differ from each other: a light that comes or goes
for good counts as nothing, one that is there for a single frame counts in full. In steps of 255, over the whole
picture; the largest single values are gun flashes and fast turns, which blink without the effect too.

| Path, *Ray traced*, off and on | demo1, mean | its 99th percentile | demo2, mean | its 99th percentile |
|---|---|---|---|---|
| no MetalFX, `r_rt_adapt` and `r_rt_live` | 3.50, 5.94 | 12.0, 13.3 | 2.76, 4.75 | 15.6, 14.9 |
| MetalFX from half size, those and `r_rt_air` | 3.07, 4.58 | 11.5, 11.9 | 2.48, 3.78 | 15.5, 15.0 |
| MetalFX's denoiser from half size, the same three | 3.04, 4.65 | 10.6, 12.3 | 2.43, 3.84 | 11.4, 14.2 |

The mean grows by about half to three quarters, and the picture's brightness grows too, by 24 to 27 steps in the
mean difference; how much of the one comes from the other was not taken apart. The four frames that the switches change the
most in each run were looked at with the frames beside them: no flicker and no trails from the brightness or the
live light.

The grid of the smoothing above was found in these pictures. How strong a pattern of every fourth pixel is on the floor
beside the yellow lamp of demo1, frame 463, with MetalFX's denoiser from half size, in steps of 255:

| Window | before | now |
|---|---|---|
| 640x360 | 0.49 | 0.06 |
| 1280x720 | 0.08 | 0.02 |
| 2560x1440 | 0.12 | 0.02 |

With the live light off it was 0.02 at 640x360. In the other paths at that size the strength was 0.03 to 0.14,
the largest in *Enhanced*, which has no live light: no MetalFX, MetalFX without its denoiser, `r_rt_denoiser 2` without
MetalFX, and `r_metalfx 3` with `r_rt_denoiser 1`. The blinking is the same with the old distances and the new ones, within
0.02 of a step in the mean, over both demos with MetalFX's denoiser and with no MetalFX.

## Not looked at, and open

- Turning views were looked at in a small window only, see above. What the new distances of the smoothing cost is not
  measured: it reads as many pixels as before.
- Whether the contrast is "not lower" depends on the measure, see above; the owner has not judged this look.
- The cost at 5120x2880 and whether the look still holds 30 frames a second at half of the width are not measured
  here; that is #1805.
