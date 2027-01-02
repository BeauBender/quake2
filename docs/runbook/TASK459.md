# TASK459: mirrors show monsters as they are lit, and explosions

With `r_rt_mirror_models 1` ([TASK442](TASK442.md)) metal and water mirror the
monsters. Three things were wrong with what they showed, and this ticket mends
them without a new setting:

- a mirrored model had the stock light of its row in the frame's table, brighter
  and warmer than the traced light it has when it is looked at;
- in moving water a figure was a broken shape;
- the fire of `r_burst 1` ([TASK457](TASK457.md)) was in no mirror.

Both settings stay off by default, and off is the picture as it was, to the byte.

## The light of a mirrored model

The table holds one light a model: `R_LightPointAt` at its place, with the
shading at its brightest. A model that is looked at in *Ray traced* is lit per
pixel by the traced direct light, the sky, the sun and the bounce
(`rm_rtm_trace`). In the still pool of `base1` the image of a soldier under a
lamp was twice as bright as the soldier, and that of one in a dark corner three
to four times.

- **Metal and floors** (`rm_rtdir_mirror_seen`, which the mirror on polished
  metal and the gloss's rays call). The glass of a monitor
  ([TASK450](TASK450.md)) traces the light at the place where its ray meets a
  model; the same is done here, once a pixel: at the first model that the
  pixel's mirror rays meet, a little before it and facing back along the ray,
  the direct light, the sky, the sun and the bounce are traced as a model's
  pixel traces them. `mtl_rtdir_mirror_relit` turns the stock light of the
  model's part of the ray's colour into that light, channel by channel, with
  the floor of a tenth that a model in the dark has. The cost is what a
  model's pixel costs: at most `MTL_RTDIR_MAX_RAYS` (32) shadow rays, the
  rays of the sky and the sun and one bounce ray, for a pixel of mirror whose
  ray meets a model. The gloss casts four rays a pixel and takes one new light
  for all of them. A pixel whose rays meet no model casts nothing more.
- **Water, a model the view shows.** Its colour comes from the picture, as
  before TASK442: that is the traced light itself and costs nothing. This is
  the cheaper answer that is as good to the eye, and it was there already.
- **Water, a model the view does not show** (behind the eye, above the view,
  hidden by a wall). One new light a model and not a ray: a kernel of its own
  (`rm_rtdir_relight`), run after the direct light's trace on the same
  encoder, writes the direct light on the six sides of each model into a table
  (two words of head, the frame's number and the count, then 24 numbers a
  model). The model's middle and reach come from its frame's size
  (`RM_RT_RelitPlace`); a side's place is moved before a wall by a ray at the
  map alone. That is at most 6 times 32 shadow rays and six rays more a model
  a frame, whatever the water's size. The water weights the sides by the
  mirrored direction (`mtl_relit_side`) and adds a fifth of the stock light's
  grey for what the room returns (`mtl_rtdir_mirror_room`). No sky and no
  bounce are traced for the table: their noise would flicker in a light that is
  stored once a frame. The water takes the table only when it carries this
  frame's number (`mtl_relit_at`); without it, as in *Enhanced*, a model the
  view does not show keeps the stock light.
- Tracing per ray in the water was weighed and left: the water's pass has none
  of the direct light's buffers.
- The passes are told whether the setting is on (`rm_mirror_u`, 464 bytes, at
  index 23 of the direct light's pass and 21 of the water's). With the setting
  off the player's own body of `r_rt_body` is mirrored as before.

### The means

Ray traced, 1280x720, the still pool of `base1` as a full mirror
(`r_rt_water_reflect 1`, `r_rt_water_normal 0`), the mean colour (of 255) of a
box on the soldier and of a box on his image:

| soldier | looked at | image, look-c2 | image, now | now against looked at |
| --- | --- | --- | --- | --- |
| under a lamp | 24.7 20.2 14.5 | 49.4 38.4 22.4 | 21.8 16.8 11.2 | 0.88 0.83 0.77 |
| in a dark corner | 16.0 12.8 9.4 | 54.9 37.8 17.7 | 20.1 18.3 13.6 | 1.26 1.43 1.45 |

The ticket asks for no more than a fifth of difference, or the reason.

- Under the lamp red and green are within a fifth and blue is 23 % lower.
- In the dark corner the image is a quarter to a half brighter. The soldier
  there is looked at in the floor of a tenth, and the image has the room's
  share, a fifth of the stock light's grey, in place of a traced bounce. With
  three tenths, the glass's share, it was 1.4 to 1.7 times; the darker was
  taken.
- The boxes are not the same part of the body to the pixel: the soldiers
  breathe, so two runs do not hold one pose, and the pool shows a soldier from
  below.
- **Metal and floors have no mean.** In `base1` the image of a soldier in the
  metal wall (`r_detail 1`, `r_detail_shine 4`) and in the corridor's floor
  (`r_rt_gloss 1`) is below the picture's noise: the mean of the setting on
  less the setting off over the wall is 0.0 0.0 0.0 in look-c2's engine and in
  this one. The light there is right by how it is made (the functions of a
  model's pixel) and by the tests of the rule, not by a measured mean.

## A figure in moving water

Each pixel of water mirrors along a direction that the ripple tilts
(`mtl_rtw_normal`). For the room that is the look. For a figure 300 units away
the whole tilt moves the end of the ray by more than a soldier's width, each
ripple another way, so he came back in pieces, with shards beside him.

With the setting on, a pixel of moving water first casts the ray with a quarter
of the tilt (`mtl_rtw_figure`). Where a model is the first thing it meets, the
pixel mirrors along that ray. Else the ray with the whole tilt is cast at the
map alone: the room ripples as it did, and no shard of a model stands beside the
figure. That is one ray more for a pixel of water that shows no model; none
with the setting off, and none in still water. The figure's ray has the mask
that sees the player's own body (`r_rt_body`), as the old ray has.

Seen in `base1` with the eye 302 units from a soldier across the pool:

- as a full mirror (`r_rt_water_reflect 1`): before, pieces; now a figure that
  stands on its head under him, at rest and while he walks;
- in the look's own water: the image is whole too, but in this dark room it is
  so faint that a still hardly shows it, before or now. It shows when an
  explosion lights him.

## The fire of r_burst in the mirrors

The models that the fire stands for are in no ray's scene, and the fire is
drawn after the water has read the picture, so no mirror had it.

- **The list.** Before the passes run, `R_BurstMirror` (called by
  `RM_RT_Hits`) makes the view's bursts, the first four of its entities that
  the fire stands for, each as the fire's pass takes it but from the world's
  origin. A fifth burst of a view is in no mirror. The fire's pass is not
  open then, so it is not asked whether it can draw: on a machine that cannot
  build its pipeline the mirrors would show the fire and the room the model.
- **The march** (`rm_mirror_fire`). A mirror's ray marches through each burst
  on its way to the first model it met or to where it stopped
  (`mtl_burst_span`), with `MTL_BURST_MIRROR_STEPS` (10) samples; the fire's
  own pass takes 16 to 40. A sample is `rm_burst_sample`, the one function
  that the fire's own pass marches with too, so the noise, the colours and the
  age are the burst's. A burst behind a wall is not mirrored.
- **Water.** The fire is laid over what the ray found, as the fire's own pass
  lays it over the picture. The picture that the water reads has no fire, so
  a burst is in the water once.
- **Metal.** The fire is part of the colour of the mirror's ray, under the
  limits that the metal has for the room in it. Where it stands, the
  highlights of the lamps, the burst's own light among them, give way by as
  much as the fire covers, and the brighter of the two is kept: never both,
  and never darker than without it.
- **Nothing is lit by it.** The mirrored fire changes the colour of a ray and
  is no light. The light of an explosion is the game's, as before.
- The loop of the fire's own pass now calls `rm_burst_sample` and does the
  same arithmetic. Two runs of one explosion cannot be compared to the byte:
  the game turns each explosion by chance.

## The pictures

A sheet of eight pairs, look-c2 left and this ticket right, each 640x360 at
1:1, and a film of six seconds (a soldier walks beside the pool, two explosions
over it). They are made from game data and kept outside the repository, with
the scripts that make them.

1. Still pool, soldiers the view does not show: their images were bright and
   warm and are now as dim as the room.
2. The same from above.
3. Moving water as a full mirror, a soldier at rest at 302 units: pieces, then
   a figure.
4. The look's own water, at rest: next to nothing in either.
5. The look's own water, he walks: next to nothing in either.
6. An explosion over the water: no fire in the water, then the fire under the
   explosion, bent by the ripples, and the soldier's image in its light.
7. The same explosion a little later.
8. Polished metal, an explosion 50 units behind the eye: no difference that
   the eye finds.

In the box of water under the explosion the red mean is 44 to 46 of 255 with
look-c2 (the explosion's light alone) and 49 to 70 now.

## What differs from the ticket's words

- **The means** are within a fifth for the soldier under the lamp in red and
  green only; the reasons are above. Metal and floors have no mean.
- **In metal the explosion is not seen.** With an explosion 50 units behind
  the eye before the wall of `base1` with its polished patches (`r_detail 1`,
  `r_detail_shine 4`), the two engines' pictures have means within 0.8 of 255
  at every frame, and the eye finds no image. The same wall gives a soldier
  no measurable image either. A trial that laid the fire over the wall's
  light beside the metal's limits, six times as bright, showed none, and was
  taken out again. Whether another wall shows it was not found.
- **The cost is not measured here.** The counts of rays are above; the timing
  belongs to the ticket that measures the look's effects together.
- In *Enhanced* the water's pass gets the list and the figure's rule too; only
  *Ray traced* was shot.

## Off is off

Every new step is behind `mir.models != 0u` or `mir.n != 0u`, and the table of
the new lights is made for no model.

- Every 30th frame of `demo1` with a fixed seed, 640x360, in *Stock*, *Retro*,
  *Enhanced* as the menu writes it and *Ray traced*, with
  `r_rt_mirror_models 0` and `r_burst 0`: 92 frames drawn by look-c2's engine
  and by this one, none differs.
- *Stock* and *Retro* with both settings at 1: 46 frames, none differs from
  look-c2's with both at 1, nor from look-c2's with both at 0.

## The tests

- `tests/metal/rm_rtglass_test.c`, built and run by
  `tests/check-ref-metal.sh`: the rule of the new light (its floor, its
  most, no number), the room's share, the sides' weights, the table's index,
  the figure's part of the tilt, the stretch of a ray in a burst.
- Eleven mutants of those rules, each refused by the line named beside it:
  `mirror-least-of-the-glass`, `mirror-no-floor`, `mirror-no-number`,
  `relit-side-behind`, `relit-other-frame`, `relit-past-the-count`,
  `figure-whole-tilt`, `figure-no-number`, `span-past-the-end`,
  `span-from-behind`, `span-left-behind`.
- Thirteen lines of the shaders and of the C side are held, among them each
  `if` that keeps off off.
- The body's rule holds the water's mask line twice now: the figure's ray and
  the old one.

## Left as it is

- A model's image in moving water ripples a quarter as much as the room around
  it, so it is a little too calm beside it.
- A model that only the ray with the whole tilt would have met is not mirrored
  by that pixel.
- The fire's image in moving water has hard edges, like folded cloth: the
  ripple's tilt comes in patches. Every image in this water has them.
- The fire in a mirror is not cut where a model passes in front of it behind
  the first model met; it ends at the first.
- The glass of a monitor (`r_rt_glass`) and the gloss's floors show no fire.
