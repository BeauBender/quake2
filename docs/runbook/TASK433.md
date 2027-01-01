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
- Of the passes that are here, the air (TASK426) is given the view without it (next part). A later one (the mirror on metal of TASK432)
  has to be given it.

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

## What holds it

- `tests/metal/rm_rtexp_test.c`, on the host: the card's test of the brightness (the same views at 30 and 120 frames a
  second, settled within two seconds, inside its two limits, a value that is no number leaves it where it was), the
  soft end, and the arithmetic of the returned light. 24 mutants are refused. `test_air` is the rule of the part above over 800 pairs of a wall's light
  and a haze: with the air on a wall is never lifted more, the view gains no more than the haze itself, and the
  brighter of two rooms stays the brighter one.
- `tests/metal/rm_rtdir_test.c`: what the host asks the kernel for with each switch.
- `tests/metal/rm_hdrlight_test.c`: a lamp's colour in each of the four places.
- `room_view()` and `rooms()` in `tests/metal/rmb_light_probe.m`, on the GPU: with the head room on and the brightness
  at 1 the picture is the plain one below the soft end; the returned light of a ceiling that a lamp lights, gone with
  the lamp; a glowing face; the lightmap's share; the meter, which reads
  more with the air on; the haze in the picture, the same at a brightness of 1 and 4 and less at a half.

## Pictures

@@PICS433@@

## How fast the brightness moves

@@FIGHT433@@

## Not looked at, and open

@@OPEN433@@
- The cost at 5120x2880 and whether the look still holds 30 frames a second at half of the width are not measured
  here; that is #1805.
