# TASK433: the light that is in the room now, and a brightness that follows it

Card #1812, a first trial of the look. Both parts are for the Ray traced look (`r_presentation 3`) and off by default:
`r_rt_adapt` and `r_rt_live`, with their strengths, are in [the list of settings](../../doc/040_cvarlist.md).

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

- `rm_rtdir.metal` is unchanged: its text is pinned, and off must stay the same picture. With `r_rt_live` the host
  asks it for no bounce, and a pass of its own (`rm_rtlive.metal`) adds the returned light before the accumulation.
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

## For whoever lands second with TASK432

- While either switch is on, the view's light is kept at the brightness / `MTL_RTEXP_HEAD`. A pass that compares that
  light with the lightmap or with a fixed limit has to scale them by the same factor: the mirror on the metal
  (`r_detail_shine`) did not, and the metal came out far too bright. `rmb_rtdir_set_scale` hands it the factor.

## Open

- Speed was not measured under the lock for timings.
- The contrast and the strengths were judged in five rooms.
