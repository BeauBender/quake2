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
  therefore have no haze before them. Where the sky is seen,
  `rm_fragment_rta_sky` does it by another rule, see "Before the sky".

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
  which is what keeps a monster in a dark room visible. Not before the sky, see
  "Before the sky".
- The kept picture is at half the size, and a traced pixel stands for the first
  pixel of its block of four, not for the block's middle. `rm_rta_gather` reads the
  last view's picture with that in the place it asks for. A first version left it
  out and read a quarter of a traced pixel up and to the left each time: with 0.93
  of each view kept, an edge of haze in a still view settled some pixels to the
  right and down, and a thin shaft lost a part of its light.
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

## Outside the view

With `viewsize` below 100 the picture has a border that is no part of the view. The
air's light was drawn over it too; both of its passes now leave the pixels that
have no material, as the resolve does. The GPU probe has the case.

## Before the sky

Haze before a bright sky veils it and never adds to it: of the air's light and of
the sky, a pixel keeps the brighter, channel by channel (`rmb_rtair_sky_pipe`, a
pass of its own over the pixels whose material in the G-buffer is the sky's; the
sky is drawn at a depth like a wall's, so the depth does not say it). A first version added
there as over a wall: base3's orange sky, 183 79 3 of 255, went to 245 123 38 and
cut off at white in red. It is 183 79 35 now: the sky's own red and green, and in
blue the haze. Before a dark sky the air's light is seen as it is.

With MetalFX's denoiser (`r_metalfx 3`, or `r_rt_denoiser 2`) that sky turned purple
in blots and dots, in 23 % of its pixels, with blue up to 255. The cause, as far as
the inputs and the results on base3 show it, in a window of 1280x720:

- The denoiser is given the picture and the G-buffer's albedo as the diffuse
  albedo (`rm_fx_dn_inputs`). What it does inside is not documented; the results are
  those of a filter that works on the one divided by the other. Where the two are
  alike the result is the picture; a picture that the albedo does not explain came
  back wrong where the albedo is next to 0.
- The sky's albedo is the sky's texel and its picture is the same texel
  (`r_rt_gbuffer_show 1` reads 183 79 3 there, as the picture without the air). The
  air's light was put into the picture alone. In blue the picture was then 38 over
  an albedo of 3, and of 0 in many texels: twelve times and more what the albedo
  says, beside red and green at 1.3 and 1.6 times.
- It is not a value over the range or one that is no number: at `r_hdr 0` the
  picture has 8 bits. It is not the order of the passes either: the air's light
  without the denoiser, and the denoiser without the air, show no purple.

So the air's pass over the sky is drawn twice, into the picture and into the
albedo (`rmb_rtair_fx_post`, in a pass that the G-buffer opens for it): both hold the same over the sky again, and the
denoiser gives the sky back as it got it. The albedo is read by nothing else after
that pass but the development view `r_rt_gbuffer_show 1`. Over walls nothing
changed, neither the picture nor the albedo.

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
  Seven mutants are refused. Then a view of the sky alone: before a black sky the
  air's light is what is seen and the albedo is the same as the picture, and a sky
  of 0.75 stays 0.75 in both (three mutants: the pass adds, the albedo is left
  out, the sky is taken by its depth and not by its material). Then `air_kept`, the gather alone
  over a picture that stands still: an edge and a shaft three traced pixels wide
  lie where a view with nothing kept has them, and the shaft keeps its light (one
  mutant: the place read without the half pixel).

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

Made in a window of 2600x1464 pixels and looked at, each place without and with the air, in *Ray traced* and in
*Enhanced* as the menu writes it (`r_presentation 0` with the four layers on), no MetalFX. They stay outside the
repository.

| Place | What the air changes |
|---|---|
| base1, a room with an opening in the roof, the player in its light | a shaft with two clear edges falls across the room, and the wall beside it stays as dark as it was. Without `mtl_rta_before` the whole room was one orange veil: the mean change of the picture was 50 of 255, and is 22 |
| base1, a hall with a shaft and lamps | the shaft is cut by the opening's edges, the lamps glow along the wall. At a strength of 0, 2 and 4 both looks show the same light |
| base1, lamps in a dark room | a glow about each lamp, and the pillar before them stays black |
| base1 and base3, yards under the open sky | a soft haze far off, black stays black before it |
| base1, loaded in *Stock*, then the air on, then the layers on | nothing in *Stock*; the glow is there at once in *Enhanced*, and gone when the air is off |

A monster 160 units and more away in three dark places (base1 twice, jail1), its pixels found by a picture without it.
Given are the mean difference to what is behind, in steps of 255, and the same as a share of the light of both:

| Place | *Enhanced* off | on | *Ray traced* off | on |
|---|---|---|---|---|
| 1 | 17.4, 0.48 | 15.9, 0.25 | 15.0, 0.64 | 19.1, 0.41 |
| 2 | 22.3, 0.45 | 20.9, 0.24 | 16.5, 0.58 | 22.9, 0.37 |
| 3 | 20.0, 0.65 | 17.8, 0.38 | 11.7, 0.64 | 11.5, 0.46 |

The monster was seen at a glance in each of the pictures. By the numbers it stands out less with the air on: in
*Enhanced* the difference falls by 6 to 11 %, and the share falls in all six.

## Turning views, over demo1 and demo2

Every frame of both demos in a window of 640x360, drawn with the effect and without it. How much a frame blinks is how
much it differs from both of its neighbours beyond what those two differ from each other: a light that comes or goes
for good counts as nothing, one that is there for a single frame counts in full. In steps of 255, over the whole
picture; the largest single values are gun flashes and fast turns, which blink without the effect too.

| Path, with `r_rt_air` off and on | demo1, mean | its 99th percentile | demo2, mean | its 99th percentile |
|---|---|---|---|---|
| *Enhanced*, no MetalFX | 3.46, 3.51 | 11.8, 11.2 | 2.81, 2.96 | 16.2, 16.1 |
| *Enhanced*, MetalFX from half size | 3.08, 3.14 | 11.4, 10.8 | 2.55, 2.70 | 16.1, 16.0 |
| *Ray traced*, no MetalFX | 3.50, 3.51 | 12.0, 10.8 | 2.76, 2.88 | 15.6, 15.6 |

So the air adds about 0.15 of a step to the mean at most. The four frames that it changes the most in each run were looked
at with the frames beside them: no flicker, no bands and no trails from the air. A fine grid near lamps with
MetalFX's denoiser was not the air's: it was there with `r_rt_air 0` too, and came from `r_rt_live` (TASK433).

## Not looked at, and open

- That a monster is seen "as well as before" does not hold by the share above. The
  strength is the owner's to name.
- Turning views were looked at in a small window only, see above.
- The cost at 5120x2880 in demo1 and demo2 and the frame rate it leaves are not
  measured here; that is #1805.
