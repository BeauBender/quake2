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
- While either switch is on the light is traced at 1/16 of its size. The 16-bit target ends at 1, so it then holds 16
  times as much. `rm_rtexp_tone` brings it back after the accumulation, with the contrast and a soft end at 1.6.

## Returned light

- With `r_rt_live` the host asks `rm_rtdir.metal` for no bounce, and a pass of its own (`rm_rtlive.metal`) adds the returned light before the accumulation.
- Where a ray ends: two of the map's lights and faces, chosen by strength with their odds taken out, and one moving
  light, each with a shadow ray; the sun and the sky; the face's own glow; and a quarter of the stock lightmap in place
  of the later turns. All times the mean colour of the face's texture.
- The moving lights reach further and an explosion's is orange, direct and returned. The added reach grows with the
  square of the light's size: with the same factor for all, a rocket in flight lit a room as much as its explosion.
- The returned light alone is smoothed before it is added (`rm_rtlive_add`, `r_rt_live_smooth`): seven by seven pixels,
  two apart, of the same plane. The filter that follows the accumulation works only on pixels with a short history, so
  it left the grain of a settled picture.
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
- Of the passes that are here, the air (TASK426) takes the factor out. A later one (the mirror on metal of TASK432)
  has to be given it.

## What holds it

- `tests/metal/rm_rtexp_test.c`, on the host: the card's test of the brightness (the same views at 30 and 120 frames a
  second, settled within two seconds, inside its two limits, a value that is no number leaves it where it was), the
  soft end, and the arithmetic of the returned light. 21 mutants are refused.
- `tests/metal/rm_rtdir_test.c`: what the host asks the kernel for with each switch.
- `room_view()` and `rooms()` in `tests/metal/rmb_light_probe.m`, on the GPU: with the head room on and the brightness
  at 1 the picture is the plain one below the soft end; the returned light of a ceiling that a lamp lights, gone with
  the lamp; a glowing face; the lightmap's share; the meter.

## Pictures

@@PICS433@@

## How fast the brightness moves

@@FIGHT433@@

## Not looked at, and open

@@OPEN433@@
- The cost at 5120x2880 and whether the look still holds 30 frames a second at half of the width are not measured
  here; they are with the plan's last ticket.
