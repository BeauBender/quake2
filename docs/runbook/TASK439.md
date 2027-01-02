# TASK439: water and glass bend what is behind them

Card: TASK439 (#1836). A trial, off by default: no preset and no menu turns it on. The owner's look at the pictures
decides whether *Ray traced* gets it, and that change of the presets' table is not in this one.

## What

`r_refract` (`0` by default, saved with the configuration, read each frame). With `1`, in the looks *Enhanced* and
*Ray traced* only, by the rule of the bloom (`R_BloomLook`): *Enhanced* is `r_presentation 1`, and also what the menu
and the presets write for it, `0` with one or more of `r_rt_shadows`, `r_rt_sun`, `r_rt_ao` and `r_rt_water` on.
*Stock* with none of them and *Retro* never have it, whatever is set (`mtl_rfr_on`).

- **Water.** The floor of a pool is seen where the bent ray meets it, and it moves with the waves: the face's normal is
  tilted by the slopes of two waves (`mtl_rfr_wave`): the sine of the stock warp, an eighth of the place across the
  face plus the time, so the floor wobbles at the pace of the water's own picture, and a second, finer one that is not
  in step with it, so that the floor does not swing like a flag. Flowing water carries its waves along at 32 units a
  second.
- **Depth takes light and colour, seen from above.** Stock water lies over what is behind it with one alpha, 0.33 or
  0.66, whether a hand deep or a room deep. Here, seen from above, the rim of a pool is clearer than that (0.45 of the
  face's alpha), and with the depth of the straight view the share of the water's own colour grows to 0.9 and that
  colour gets darker, to 0.35 of itself (`mtl_rfr_absorb`, 63 % of the way at 190 units). Deep water is dark and cold
  and hides its floor.
- **At a slant the face is the stock one.** From about 25 degrees off the plumb line the water begins to keep the share
  and the light that the stock water gives it, and from 60 degrees it has them whole (`mtl_rfr_veil`, `mtl_rfr_share`,
  `mtl_rfr_light`): its foam and what it mirrors are as they were, and the bend is what is new there. The waves bend
  less at a slant too, by the cosine, so far water, where many waves fall into few pixels, lies calm. A texel of the
  water's picture as light as 0.5 keeps its stock share and light seen from above too (`mtl_rfr_foam`); `base1`'s
  water is darker than that, so there it is the angle that gives the foam back.
- **Shallow water bends less.** The bend fades to nothing over the last 12 units of depth under the surface
  (`mtl_rfr_shallow`), so a rim, and the end of a stream at a wall, do not tear.
- **Glass.** A see-through face that is no water shifts what is behind it as a pane of 10 units does (index 1.5): not
  at all seen straight on, a few pixels at a slant.
- **The mirror.** In *Ray traced* the water's reflection (`r_rt_water`'s, the traced one) is mixed by the angle in place
  of `r_rt_water_reflect`'s one share: 12 % seen from straight above, 23 % at 60 degrees from it, all of it along the
  surface (`mtl_rfr_mirror`, Schlick's curve with the third power). What shines is seen from every angle: where what is
  mirrored is light (0.5 and more of 1) its share is 26 % or more, and that floor falls to the 12 % at 0.15
  (`mtl_rfr_glint`). So the lit sign of `base1`'s ceiling stands in the pool seen from above, at about half of the
  strength it has without the setting. The mirror's picture is read where the waves move it to (the tilt times 16
  units), so it bends with them, and at a slant it adds no less light than the stock mirror does. In *Enhanced* the
  mirror is the one of today: the light that it adds is added after the bend, at the face's stock share, and where it
  darkens the face the face is as dark as today's, in both looks. Glass mirrors nothing, as before.
- **From below** the face keeps its stock alpha and its stock mirror, nothing is darkened, and the still surface bends
  nothing: only the waves move what is above the water, by up to what 22 units of way give.
- **Glass in front of water**: the pane shifts the level behind both; the water behind the pane stays where it is,
  unshifted, because the shift is taken from the picture of before the see-through faces (below). By the rule; no place
  with a pane before water was found to look at.

With `0`, and in the two looks that never have it, no draw differs: no texture and no pipeline of it is made, and the
one new branch of the stock draw (`rmb_draw_world_dyn`) asks a flag that only `R_RefractView` sets.

## How a face bends the picture

The see-through faces are drawn last, blended, in the forward pass of a G-buffer view (`R_DrawAlphaSurfaces`). Just
before them `R_RefractView` has the back end copy the picture and the depth as they stand: the level, the models, the
particles and the view weapon are in both. A face of the setting then does, for each of its pixels
(`mtl_rfr_look` in `common/mtl_refract_math.h`):

1. The place on the face and the place behind it, from the two depths; their distance is the depth of the water there.
   The way back from a pixel to the world is the inverse of the view's matrix, `mtl_mat_invert` in
   `common/mtl_matrix.h`: by elimination, in double; a matrix that has no inverse or holds no number gives 0, and the
   faces are then the stock ones for that view.
2. The bent direction by Snell's law (`mtl_rfr_bend`; 1 : 1.33 for water, 1 : 1.5 for glass), and the shift of the
   place behind: the difference of the bent and the straight direction times the depth, at most 56 units
   (`mtl_rfr_shift`), and for water times what the depth under the surface leaves of it (`mtl_rfr_shallow`).
3. The pixel of the shifted place, at most 6 % of the view's height away (`mtl_rfr_pixel`). Toward the four borders of
   the view the bend fades to nothing (`mtl_rfr_border`): over the last 36 % of the view's height at each of them, six
   times the most it looks aside, and softly. So no pixel looks past the border, and no two rows or columns look at the
   same one; the picture is drawn a third wider there at most. The waves' move of the mirror's picture has the same
   rule.
4. **Nothing in front is taken.** The depth copy is read at that pixel, the nearest of the four samples around it, and
   its place must lie behind the face's plane by more than half a unit (`mtl_rfr_take`). A weapon, a monster or a
   railing in front of the water fails that, and the pixel keeps the picture of its own place. So the edge of what
   stands in front is the edge it had.
5. The colour: the picture as it stands at the pixel, plus the copy at the shifted pixel, minus the copy at the pixel
   itself. Where no see-through face was drawn before, that is the copy at the shifted pixel. Where one was (a second
   pane, water behind glass), its colour stays in the picture and only the level behind it moves.

The picture as it stands is read in the fragment function itself (`[[color(0)]]`), as the Retro pass and the bloom
read it. That needs a GPU of Metal's Apple families, and `rmb_gbuf_refract_pipes` asks for `MTLGPUFamilyApple1` as
`rmb_resource.m` does for the Retro pass; elsewhere the log says `ref_metal: r_refract is off:` once, with the reason,
and the faces are the stock ones.

A number that is no number (a degenerate face, a depth of the far plane) shifts nothing: every rule returns zero for
it, by plain comparisons, which the shader compiler's relaxed math does not fold away.

## What it costs

The time is not measured (the card's order: the look first).

- Passes: none more, but the forward pass is ended and begun again once, with one blit of two copies between, in a
  view that has a see-through face and the setting on. A view with no such face copies nothing.
- Memory: two textures of the size the view is drawn at, the picture's format (4 bytes a pixel, 8 under `r_hdr`) and
  `Depth32Float` (4 bytes): 3.7 MB each at 1280x720, 59.0 MB each at 5120x2880. Made at the first view that wants
  them, freed with the G-buffer's attachments. The log has their lines, "r_refract's copy of the picture" and "of the
  depth".
- Pipelines: two, the blended world pipeline with the bending fragment function, and the same with the water's
  mirror (`rm_fragment_world_color_refract`, `rm_fragment_rtw_trans_refract`), and their float16 variants.
- For each pixel of a see-through face: two reads of the depth copy (one of them four samples), two of the picture's
  copy.

## For the next ticket (TASK442)

`mtl_rfr_look` returns the colour, the cosine of the view against the tilted normal and the pixel that the waves move
the mirror's picture to (`mtl_rfr_seen`); the mirror is mixed after it, in `rm_fragment_rtw_trans_refract`. A mirror of the models goes there, or into what that function
reads as the reflection; the bend needs no change for it. The tilted normal is made in one place (`mtl_rfr_tilt`).

## What holds it

- `tests/metal/rm_refract_test.c`, on the host, through `tests/check-ref-metal.sh`: the setting's rule for each look;
  straight down on still water shifts nothing; Snell's law against its closed form; the shift grows with the depth and
  stops at its limit; a place in front is never taken; no number shifts nothing; the pixel stays in the picture;
  at all four borders no two rows or columns look at one place with the whole bend, for `viewsize` 40 to 100 and windows
  from 320 wide; the waves; the depth's share and darkness; the mirror by the angle; what shines from every angle; the
  bend's fade in shallow water; the foam; the stock face at a slant; and the view's inverse (a view's matrix times its inverse both
  ways, a place to clip coordinates and back, rows changed over, a matrix with no inverse and one with no number).
  43 mutants, 39 of `mtl_refract_math.h` and 4 of `mtl_matrix.h`, each refused.
- The test was written together with the header, so it was never seen red as a whole; the mutants are what shows that
  each rule is held.
- Not held by a test: the walk itself (`mtl_rfr_look`, part 2 of the header) and the back end's copies and pipelines.
  They are seen in the pictures only.

## Off is the earlier picture

Frames of `demo1.dm2` through `scripts/pins.sh record` (23 frames a scenario, every 30th), from a build of the tree
without this change and from this one with the setting at its default, compared byte for byte: `world` (*Stock*),
`retro` (*Retro*), `rt-water` (*Enhanced* as `r_rt_water 1` makes it) and `rtprimary-world` (*Ray traced*):
0 of 23 differ in each. Those scenarios draw no weapon and no models.

The same four with the setting at 1, against this build with 0: `world` and `retro` 0 of 23, the two looks that never
have it; `rt-water` and `rtprimary-world` 1 of 23 each, the one frame with water in view. A view with no see-through
face is the earlier picture with the setting on too.

## Flicker

`demo1.dm2` and `demo2.dm2` whole, at 640x360 and 1/60 s a frame, each with the setting at 0 and at 1: the step from
each frame to the next, as the mean difference of a pixel in levels of 255, and how much larger it is with the setting.
The setting adds no flicker that this measure sees. But it sees little of the setting: `demo2` has no frame that the
setting changes, and `demo1` has them near its end only (frames 618 to 639), and the pool and the stream of the
pictures below are in neither.

| Look | Demo | Frames | Mean step without, with | 99th percentile without, with | Largest gain of one step |
|---|---|---|---|---|---|
| Enhanced | `demo1` | 689 | 3.458, 3.458 | 11.760, 11.761 | 0.006 |
| Enhanced | `demo2` | 618 | 2.814, 2.814 | 16.188, 16.188 | 0.000 |
| Ray traced | `demo1` | 689 | 3.501, 3.501 | 11.951, 11.952 | 0.011 |
| Ray traced | `demo2` | 618 | 2.763, 2.763 | 15.585, 15.585 | 0.000 |
| Ray traced, `r_metalfx 2` at half size | `demo1` | 689 | 3.074, 3.074 | 11.530, 11.531 | 0.010 |
| Ray traced, `r_metalfx 2` at half size | `demo2` | 618 | 2.481, 2.481 | 15.518, 15.518 | 0.000 |

## Pictures

Made in a window of 1280x720, from places in `base1` (the pool of the first rooms), `fact1` (flowing water) and
`jail1` (a window), side by side at 1:1. They stay outside the repository. *Enhanced* is run as the menu writes it:
`r_presentation 0` with `r_rt_shadows`, `r_rt_sun`, `r_rt_ao` and `r_rt_water` on. The two pictures of a pair are from
two runs with one fixed clock (`fixedtime`), the setting at 0 in one and at 1 in the other, so they are close to one
moment: the glints of the water lie at the same places in both. They are not the same frame to the pixel, and the
traced looks differ a little from run to run, so a count of differing pixels says nothing here.

| Pair | Look | What is seen |
|---|---|---|
| pool from above | Enhanced, Ray traced | off: one veil of the water's picture over the floor. On: the grates and the drain of the floor are clear and bent, the water's veins are weaker, the deep middle darker. In Ray traced the lit sign of the ceiling stands in the water, bent by the waves, at 51 to 60 % of its strength without the setting (three pairs) |
| pool at a slant | Enhanced, Ray traced | the water's face is the stock one, with the floor bent under it. Enhanced, the near water: 593 pixels of red glint without and 592 with, mean lightness 16.6 and 16.3 of 255. Ray traced: 692 and 624 |
| from below | Enhanced, Ray traced | next to no difference: the lamp and the ceiling above the water move a little with the waves |
| flowing water | Enhanced, Ray traced | the bed of the stream is seen under the near water; the far end, shallow and seen at a slant, is the stock water |
| a window, at a slant and nearly along the wall | Enhanced, Ray traced | what is behind the pane is shifted by a few pixels |
| a flyer over the pool, and the weapon | Enhanced, Ray traced | both keep the edge they had; nothing of them is in the water beside them |
| four frames of a turning view | Ray traced | no band and no trail in the four. With `r_metalfx 3` they were looked at before the rules of the slant and of the mirror changed, and not since |

## What is wrong or not known

- In *Ray traced* the lit sign in `base1`'s pool, seen from above, has about half of the strength it has without the
  setting. That is the owner's order (fainter, and bent by the waves); a player who knows the pool sees the difference.
- The clear rim and the dark depth are a look from above. A view 60 degrees down looks at the far part of a pool at a
  slant, and there the face goes over to the stock one: whole at 25 degrees off the plumb line, gone at 60.
- In *Ray traced* at a slant the near water has about a tenth fewer pixels of red glint than without the setting (692
  and 624 in one pair), and they have 83 % of the strength.
- `mtl_rfr_foam` keeps texels as light as 0.5 from above. The water of the three maps looked at is darker, so no
  picture shows that rule at work; the host test holds its numbers.
- With `r_metalfx 3` and `r_rt_denoiser 2` the water of `base1` had blue specks, with the setting off as with it on. The
  scaler was told the colour of the pool's floor for the water's. Mended in [FIX584](FIX584.md).
- Not looked at: `r_hdr 1`, a see-through face of a moving door or lift, and a pane in front of water.
  A MetalFX scale below 1 is in the flicker numbers only (`r_metalfx 2` at half
  size); no picture of it was looked at.
- Near a border of the view the bend is weaker than in the middle, down to none in the last row. Before that rule each
  row that wanted to look past the last one showed that one, as upright streaks. Share of the pixels that equal the one
  below, in the last rows, at 1280x720 (`waste2`, columns 20 to 320, rows 694 to 718; `base1`, columns 700 to 900, rows
  679 to 718):

  | Place | Look | Setting 0 | 1, cut off at the border | 1, faded |
  |---|---|---|---|---|
  | `waste2`, the slime | Ray traced | 4 % | 62 % | 6 % |
  | `waste2`, the slime | Enhanced | 10 % | 56 % | 14 % |
  | `base1`, the pool | Ray traced | 20 % | 57 % | 22 % |
  | `base1`, the pool | Enhanced | 32 % | 65 % | 32 % |
  | `base1`, `viewsize 60` | Ray traced | 12 % | 55 % | 11 % |
  | `base1`, `viewsize 60` | Enhanced | 20 % | 59 % | 20 % |
- The time: not measured.

## Measured again with the other tickets

Made on the branch that holds all of these tickets, *Ray traced*. A step is the mean change of a picture to the next, in
levels of 255. Where a run with the setting off was made twice, the two were the same to the byte.

- **A thin bar before water** (fact1, two bars placed before the stream): `r_refract` from 0 to 1 changes no pixel of the
  bars by more than 1 level, and the water right under them has no colour of theirs in it.
- **A turning view with MetalFX's denoiser** (1280x720, 1/60 s a picture): the mean step goes from 1.759 to 1.615 over
  base1's pool, from 0.368 to 0.318 in waste2 and from 1.089 to 1.109 at the bars. No single step grows by more than
  0.04. With the default denoiser: 1.729 to 1.654 and 0.776 to 0.690.
