# TASK459: water shows monsters as they are lit, and explosions

With `r_rt_mirror_models 1` ([TASK442](TASK442.md)) metal and water mirror the
monsters. Three things were wrong with what they showed, and this ticket mends
them without a new setting:

- a mirrored model had the stock light of its row in the frame's table, brighter
  and warmer than the traced light it has when it is looked at;
- in moving water a figure was a broken shape;
- the fire of `r_burst 1` ([TASK457](TASK457.md)) was in no mirror.

Both settings stay off by default, and off is the picture as it was, to the byte.

The work had two rounds. The first built all three for water and for polished
metal. The second made the fire in moving water what a flame over water looks
like, measured why the metal showed nothing, and took out of the metal what
only cost rays there. This page says what stands after the second.

## The light of a mirrored model

The table holds one light a model: `R_LightPointAt` at its place, with the
shading at its brightest. A model that is looked at in *Ray traced* is lit per
pixel by the traced direct light, the sky, the sun and the bounce
(`rm_rtm_trace`). In the still pool of `base1` the image of a soldier under a
lamp was twice as bright as the soldier, and that of one in a dark corner three
to four times.

- **Water, a model the view shows.** Its colour comes from the picture, as
  before TASK442: that is the traced light itself and costs nothing.
- **Water, a model the view does not show** (behind the eye, above the view,
  hidden by a wall). One new light a model and not a ray: a kernel of its own
  (`rm_rtdir_relight`), run after the direct light's trace on the same
  encoder, writes the direct light on the six sides of each model into a table
  (two words of head, the frame's number and the count, then 24 numbers a
  model). The model's middle and reach come from its frame's size
  (`RM_RT_RelitPlace`); a side's place is moved before a wall by a ray at the
  map alone. That is at most 6 times 32 shadow rays and six rays more a model
  a frame, whatever the water's size. The water weights the sides by the
  mirrored direction (`mtl_relit_side`) and adds what the room returns
  (`mtl_rtdir_mirror_room`): a fifth of the stock light's grey. A light with
  no colour above a tenth is a tenth (`mtl_rtdir_mirror_relit`), the floor
  that a model which is looked at has. No sky and no bounce are traced for
  the table: their noise would flicker in a light that is stored once a
  frame. The water takes the table only when it carries
  this frame's number (`mtl_relit_at`); without it, as in *Enhanced*, a model
  the view does not show keeps the stock light.
- Tracing per ray in the water was weighed and left: the water's pass has none
  of the direct light's buffers.
- The water's pass is told whether the setting is on (`rm_mirror_u`, 464
  bytes, at index 21). With the setting off the player's own body of
  `r_rt_body` is mirrored as before.
- **Metal and floors** mirror a model in the stock light of its row, as
  TASK442 left them. The first round traced the light there too; why it is out
  again is under "Polished metal" below.

### The means

Ray traced, 1280x720, the still pool of `base1` as a full mirror
(`r_rt_water_reflect 1`, `r_rt_water_normal 0`), the mean colour (of 255) of a
box on the soldier and of a box on his image, from the first round:

| soldier | looked at | image, look-c2 | image, first round | against looked at |
| --- | --- | --- | --- | --- |
| under a lamp | 24.7 20.2 14.5 | 49.4 38.4 22.4 | 21.8 16.8 11.2 | 0.88 0.83 0.77 |
| in a dark corner | 16.0 12.8 9.4 | 54.9 37.8 17.7 | 20.1 18.3 13.6 | 1.26 1.43 1.45 |

The ticket asks for no more than a fifth of difference, or the reason.

- Under the lamp red and green are within a fifth and blue is 23 % lower.
- In the dark corner the image's box is a quarter to a half brighter than
  the soldier's. The second round looked for the cause in the new light and
  it is not there. That soldier is in the view, so his image is the
  picture's and has no light of the table. With two boxes of the second
  round's own on three pictures (not the first round's boxes), the image's
  box reads 20.2 16.1 10.6 in the first round's picture, 19.5 15.7 10.5 now
  and 18.9 15.4 10.3 with `r_rt_mirror_models 0`, where the water has no
  table at all; the soldier's box reads 15.1 12.0 9.0, 14.8 11.7 8.8 and
  12.7 10.2 7.7. The image's box is as bright with the setting off: it
  holds what the pool shows around the figure, and the pool shows him from
  below. A rule that gave a model without direct light nothing back from
  the room was tried and taken out again: it moved the image's box by 3 %,
  which is what two runs differ by, and in a dark corner a fifth of the stock
  light's grey is under the floor of a tenth, which such a model has either
  way.
- The boxes are not the same part of the body to the pixel: the soldiers
  breathe, so two runs do not hold one pose, and the pool shows a soldier from
  below.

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

## The fire of r_burst in water

The models that the fire stands for are in no ray's scene, and the fire is
drawn after the water has read the picture, so no mirror had it.

- **The list.** Before the passes run, `R_BurstMirror` (called by
  `RM_RT_Hits`) makes the view's bursts, the first four of its entities that
  the fire stands for, each as the fire's pass takes it but from the world's
  origin. A fifth burst of a view is in no mirror.
- **A fire that cannot be drawn is in no mirror.** The fire's pass is not
  open when the list is made, so it cannot be asked. `R_BurstTakes`, which
  the list, the rays' scene and the models' places in the passes ask, says no
  from a fire that could not be drawn until one is drawn again: the model is
  then in the rays' scene and the list is empty, so a mirror shows what the
  room shows, the model. The first frame on such a machine still has the
  fire in the water. No machine without the fire's pipeline was at hand: this
  is by the code, and a line of it is held by the check.
- **The march** (`rm_mirror_fire`). A mirror's ray marches through each burst
  on its way to the first model it met or to where it stopped
  (`mtl_burst_span`). A sample is `rm_burst_lit`, the one function that the
  fire's own pass marches with too, so the noise, the colours and the age are
  the burst's. A burst behind a wall is not mirrored.
- **A still pool is a clean mirror.** One ray, the room's own, with
  `MTL_BURST_MIRROR_STEPS` (10) samples; the fire's own pass takes 16 to 40.
- **Nothing is lit by it.** The mirrored fire changes the colour of a ray and
  is no light. The light of an explosion is the game's, as before.
- The picture that the water reads has no fire, so a burst is in the water
  once.

### Moving water: streaks, not a picture

The first round sent the one ray of the room through the burst. The warp that
tilts it has few, large waves (50 units), and a tilt of `r_rt_water_normal`
(0.08) moves the end of a ray by about the width of the burst. Each slope of a
wave so mirrored a whole piece of the fire: one sheared picture with hard edges
in it, like cut cloth. And it was pale: `base1`'s pool lays its mirror on at
`r_rt_water_reflect` (a half) of the face's alpha (a third or two thirds), of a
colour that 8 bits hold to 1.

A flame over moving water is streaks and patches of its colour, drawn out
toward the eye and broken by the ripples. So, for a burst alone and only in
water that moves (`rm_rtw_fire`, the rules in `common/mtl_rtw_math.h`):

- **A finer ripple** lies on the warp's (`mtl_rtw_fine`): three waves of 18.7,
  10.8 and 6.1 units that go three ways, each faster for its length by the
  warp's clock, at 1.5 times the warp's tilt together. The first is
  `r_refract`'s finer wave ([TASK439](TASK439.md)), so the fire breaks where
  the pool's floor wobbles. The room's picture does not get it.
- **Four directions a pixel**, their normals spread over 1.5 times the tilt
  each way along the line in which the eye looks over the water
  (`mtl_rtw_fire_tilt`): there many waves fall into one pixel, and that is
  what draws a flame's image out toward the eye. Each pixel takes its four at
  its own place within the four parts of the spread, so neighbours fill it
  between them; the directions at the ends count less (`mtl_rtw_fire_soft`),
  so a streak ends softly.
- **Brighter where the ripple leans toward the fire** (`mtl_rtw_fire_share`):
  by the angle between the way to the eye and each ripple's normal, 1 seen
  from straight above, which is what the room has at every angle, up to 4
  along the surface, by Schlick's curve with the third power, as the lamps'
  mirror of `r_refract` has it. The still pool has this too, by its flat
  face. Before that the fire's colour is brought to at most 1 by one number
  for its three, so it keeps its hue and is no whiter than the fire is in the
  picture. Since [TASK461](TASK461.md) the image then gives up nine tenths of
  its least number at its own brightness (`mtl_rtw_fire_rich`): it was a pale
  gold under an orange flame.
- **The samples.** Each direction marches a burst with 5 samples: 20 for a
  pixel and a burst that meet, where the first round took 10. A direction
  that misses a burst costs the test of its stretch alone. No ray is traced
  for any of this: the room's ray says how far the fire's may go. All of it
  runs only in a frame whose view has a burst.
- **Brighter than 1.** The reflection is stored in 8 bits. In a frame with a
  burst in it the kernel stores every reflection of the view at a quarter of
  itself (less for one that is still above 1, so that it keeps its colour:
  `mtl_rtw_store`) and sets a bit of the pixel's class
  (`MTL_RTW_CLASS_FIRE`); the three shaders that lay the mirror on a face
  multiply it back (`mtl_rtw_stored`). Where the face's colour times its
  alpha is then more than the blend can lay down, the alpha rises to it and
  the hue stays (`mtl_rtw_carry`). The 3 by 3 blur and the upsample of a
  smaller traced size work on the stored numbers, which is the same for them,
  and the upsample keeps the bit (`mtl_rtw_class`). In such a frame the
  room's reflection has steps of 4 of 255 before its share of the face, in
  place of 1.

What it is against the first round is on the sheet: rows 1 to 5 are five
pictures in a row of one explosion.

## Polished metal takes neither the fire nor the new light

The first round put the fire on the metal's mirror ray and traced the light at
the first model that such a ray met, and saw nothing of either on `base1`'s
wall. The second round measured why, with an explosion 50 units behind the eye
before that wall (`r_detail 1`, `r_detail_shine 4`, 1280x720). A build for the
measurement alone (not in the tree) summed, over the pixels whose mirror ray met
the fire, what the wall's shader had in hand, and wrote the sums where the
direct light's counts are printed (`r_rt_stats 2`). Means over those pixels, in
the light attachment's units, the wall's top being 1.0:

| | the flash | its light gone, the fire dense | the fire thins |
| --- | --- | --- | --- |
| mirror rays a frame | 686,773 of 921,600 pixels | the same | the same |
| of them met the fire | 0.04 to 0.4 % | 0.6 to 0.9 % | 0.8 to 0.2 % |
| polish, steps of 3 | 1.2 | 1.2 | 1.2 |
| the fire covers of such a ray | 0.75 to 0.93 | 0.87 to 0.95 | 0.68 to 0.03 |
| the ray's light before the metal's limit | 3.8 to 5.6 | 3.1 to 4.1 | 2.2 to 0.4 |
| the metal's limit leaves of it | 0.41 to 0.54 | 0.50 to 0.60 | 0.72 to 1.0 |
| the wall's own dull light | 0.85 to 0.91 | 0.17 to 0.20 | 0.18 to 0.19 |
| the room above it leaves of the gloss | 0.06 to 0.09 | 0.51 to 0.54 | 0.56 to 0.94 |
| left of the mirror in that pixel's light | 0.09 to 0.14 | 0.78 to 0.82 | 0.77 to 0.34 |

The three columns are the first explosion's frames, every second one read:
nine at the flash, ten after the explosion's light has gone in steps, eleven
while the fire thins. The second explosion had the most rays in the fire of
any frame, 8,484 (1.2 %), where the fire covered 0.14 of such a ray.

- **The roughness.** Most of those pixels have the first of three steps of
  polish (the mean is 1.2), a roughness of 0.58 (`mtl_detail_rough`): the
  ray's facet leans up to about 19 degrees from the bump's, so the ray leaves
  within about 37 degrees of the mirror's direction. The burst fills a small
  part of that: in no frame did more than 1.2 % of the wall's rays meet it. Those pixels lie scattered over the wall, and the
  light's history makes their mean of them: at the best moment 0.9 % of the
  pixels times 0.81, which is 0.007 of the top, 2 of 255 before the wall's
  colour is on it. The first round's pictures say the same: the two engines'
  frame means agreed within 0.8 of 255.
- **The limits.** At the flash the explosion's own light has the wall at 0.85
  to 0.89 of its top already; the metal's rule that old steel has no spark
  (`mtl_material_top`) leaves a tenth for all gloss, and the rule that rusty
  steel is no looking glass (0.4 of `r_detail_shine`) had halved the ray
  before.
- **What the metal does show** is the explosion's own light: the wall goes
  to its top in it, and a lamp's highlight with it, as in look-c2. That is
  the gleam this metal has by its own rules, and it is wide and warm. A
  picture of the fire is not in it at this roughness.
- **Taken out**, since they only cost rays: the fire's march on the metal's
  mirror ray (a test of its stretch for every mirror ray and burst, 10 samples
  where they met), and the light traced at the first model that a mirror ray
  of metal or of a glossy floor met (at most 32 shadow rays and the sky's,
  the sun's and one bounce ray for such a pixel). `rm_rtdir.metal` and
  `rm_rtgloss.h` are look-c2's again but for the kernel of the water's table,
  and the detail unit reads no buffer 23. The soldier in the wall was not
  measured by itself in the second round: the first round had his image at
  0.0 0.0 0.0 against the picture without him, in the wall and in the
  corridor's floor, and the rays' spread and the two limits above are his
  too.
- The glass of a monitor ([TASK450](TASK450.md)) keeps its own traced light.

## The pictures

They are made from game data and kept outside the repository, with the scripts
that make them. The first round's sheet (`owner.png`) and film are beside the
second's.

The second sheet (`owner2.png`): eight pairs, the first round left and now
right, each 640x360 of a 1280x720 picture at 1:1.

1. to 5. Five pictures in a row of one explosion over moving water, about 40
   milliseconds of the game apart (the game ran at its own pace, 25 pictures
   a second). Left the cut cloth. Right streaks and dashes of the fire's
   colour, longest toward the eye, soft at their ends, another shape in each
   picture.
6. The same water from the film's place, with a soldier behind the fire.
7. No pair: left the moving water of now, right the still pool of now at the
   same age, a clean mirror.
8. Polished metal, an explosion 50 units behind the eye: the wall in the
   explosion's light, left with the fire's march and right without it.

The film (`film2.mp4`, 6 seconds, 150 pictures): a soldier walks beside the
moving water and two explosions go off over it.

## What differs from the ticket's words

- **The means** are within a fifth for the soldier under the lamp in red and
  green only; the reasons are above. Metal and floors have no mean.
- **In metal the explosion's fire is not seen**, and since the second round
  it is not marched there either; the numbers are above.
- **The cost is not measured here.** The counts of rays and samples are
  above; the timing belongs to the ticket that measures the look's effects
  together.
- In *Enhanced* the water's pass gets the list and the figure's rule too; only
  *Ray traced* was shot.
- Only `base1`'s pool was shot, whose water is a see-through face. The shader
  that lays the mirror on water that is not see-through
  (`rm_fragment_rtw_blend`) and the one of `r_refract` have the same rule for
  a frame with a burst and were not shot; nor was a smaller traced size
  (`r_rt_water_scale`).
- The film was made and its pictures were looked at one by one, not playing.

## Off is off

Every new step is behind `mir.models != 0u` or `mir.n != 0u`, the table of
the new lights is made for no model, and the class's new bit is set only in a
frame with a burst.

- Every 30th frame of `demo1` with a fixed seed, 640x360, in *Stock*, *Retro*,
  *Enhanced* as the menu writes it and *Ray traced*, with
  `r_rt_mirror_models 0` and `r_burst 0`: 92 frames drawn by look-c2's engine
  and by this one, none differs (after the second round, against look-c2 as
  it stood then).
- The first round also drew *Stock* and *Retro* with both settings at 1: 46
  frames, none differed from look-c2's with both at 1, nor with both at 0.

## The tests

- `tests/metal/rm_rtglass_test.c`, built and run by
  `tests/check-ref-metal.sh`: the rule of the new light (its floor, its
  most, no number), the room's share, the sides' weights, the table's
  index, the figure's part of the
  tilt, the stretch of a ray in a burst; and of the second round the finer
  ripple's three waves, the four parts of the spread and their weights, the
  share by the angle, the normal of a direction, the stored part and the
  class's bit, and the face's colour that the blend can lay down.
- Twenty-nine mutants of those rules, each refused by the line named beside it:
  the first round's eleven (`mirror-least-of-the-glass`, `mirror-no-floor`,
  `mirror-no-number`, `relit-side-behind`, `relit-other-frame`,
  `relit-past-the-count`, `figure-whole-tilt`, `figure-no-number`,
  `span-past-the-end`, `span-from-behind`, `span-left-behind`) and eighteen
  of the second (`fine-in-step`, `fine-no-number`, `fine-one-wave`,
  `tilt-no-grain`, `tilt-past-the-spread`, `soft-hard-ends`,
  `soft-past-the-ends`, `share-flat`, `share-above-the-top`,
  `fire-normal-no-spread`, `fire-normal-no-fine`,
  `fire-normal-in-still-water`, `stored-every-water`, `store-cut-white`,
  `class-drops-the-fire`, `carry-always-opaque`, `carry-turns-white`,
  `carry-what-fits`).
- Lines of the shaders and of the C side are held, among them each `if` that
  keeps off off: fourteen of this ticket after the second round, which added
  four (the stored part's `if` in the kernel and in two shaders, the still
  pool's one ray, `R_BurstTakes`) and took the metal's three away.
- The body's rule holds the water's mask line twice: the figure's ray and
  the old one.

## Left as it is

- A model's image in moving water ripples a quarter as much as the room around
  it, so it is a little too calm beside it.
- A model that only the ray with the whole tilt would have met is not mirrored
  by that pixel.
- The fire's dashes in moving water stand a little like the rungs of a ladder:
  three waves are few. Its streak is narrower than the fire, and in the first
  pictures of an explosion paler than the fire. [TASK461](TASK461.md) brings
  its hue to about ten degrees of the flame's and less; it is still far less
  saturated, since the water's own face shows under it.
- The fire in moving water does not ripple with the room's picture around it:
  it has the finer ripple and the room has not.
- The fire's directions take the length of the room's ray for their own, so a
  wall that only one of them would meet does not cut it.
- The fire in a mirror is not cut where a model passes in front of it behind
  the first model met; it ends at the first.
- The glass of a monitor (`r_rt_glass`), the gloss's floors and polished metal
  show no fire.
- A see-through face that carries a fire brighter than its alpha writes a
  higher alpha into the picture's own alpha there; nothing reads that.
