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
- **Depth takes light and colour.** Stock water lies over what is behind it with one alpha, 0.33 or 0.66, whether a
  hand deep or a room deep. Here the rim of a pool is clearer than that (0.45 of the face's alpha), and with the way
  through the water the share of the water's own colour grows to 0.9 and that colour gets darker, to 0.35 of itself
  (`mtl_rfr_absorb`, 63 % of the way at 190 units). Deep water is dark and cold and hides its floor; nothing gets
  brighter than the stock water but the floor of shallow water.
- **Glass.** A see-through face that is no water shifts what is behind it as a pane of 10 units does (index 1.5): not
  at all seen straight on, a few pixels at a slant.
- **The mirror.** In *Ray traced* the water's reflection (`r_rt_water`'s, the traced one) is mixed by the angle in place
  of `r_rt_water_reflect`'s one share: 3 % seen from straight above, 15 % at 60 degrees from it, all of it along the
  surface (`mtl_rfr_mirror`, Schlick's curve with the third power). In *Enhanced* the mirror is the one of today, mixed
  into the water's colour before the bend, over the bent picture. Glass mirrors nothing, as before.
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
2. The bent direction by Snell's law (`mtl_rfr_bend`; 1 : 1.33 for water, 1 : 1.5 for glass), and the shift of the
   place behind: the difference of the bent and the straight direction times the depth, at most 56 units
   (`mtl_rfr_shift`).
3. The pixel of the shifted place, at most 6 % of the view's width away and inside the view's rectangle
   (`mtl_rfr_pixel`).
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

`mtl_rfr_look` returns the colour and the cosine of the view against the tilted normal (`mtl_rfr_seen`); the mirror is
mixed after it, in `rm_fragment_rtw_trans_refract`. A mirror of the models goes there, or into what that function
reads as the reflection; the bend needs no change for it. The tilted normal is made in one place (`mtl_rfr_tilt`).

## What holds it

- `tests/metal/rm_refract_test.c`, on the host, through `tests/check-ref-metal.sh`: the setting's rule for each look;
  straight down on still water shifts nothing; Snell's law against its closed form; the shift grows with the depth and
  stops at its limit; a place in front is never taken; no number shifts nothing; the pixel stays in the picture; the
  waves; the depth's share and darkness; the mirror by the angle. 22 mutants of the header, each refused.
- The test was written together with the header, so it was never seen red as a whole; the mutants are what shows that
  each rule is held.
- Not held by a test: the walk itself (`mtl_rfr_look`, part 2 of the header) and the back end's copies and pipelines.
  They are seen in the pictures only.

## Off is the earlier picture

Frames of `demo1.dm2` through `scripts/pins.sh record` (23 frames a scenario, every 30th), from a build of the commit
before this change and from this one with the setting at its default, compared byte for byte: `world` (*Stock*),
`retro` (*Retro*), `rt-water` (*Enhanced* as `r_rt_water 1` makes it) and `rtprimary-world` (*Ray traced*): 0 of 23
differ in each. Those scenarios draw no weapon and no models.

The same four with the setting at 1, against this build with 0: `world` and `retro` 0 of 23, the two looks that never
have it; `rt-water` and `rtprimary-world` 1 of 23 each, the one frame with water in view. A view with no see-through
face is the earlier picture with the setting on too.

## Pictures

Made in a window of 1280x720, from places in `base1` (the pool of the first rooms), `fact1` (flowing water) and
`jail1` (a window), the setting 0 and 1 in one run, side by side at 1:1. They stay outside the repository. *Enhanced*
is run as the menu writes it: `r_presentation 0` with `r_rt_shadows`, `r_rt_sun`, `r_rt_ao` and `r_rt_water` on. A pair
is two moments of one run, so the water and the idle weapon have moved between them, and a count of differing pixels
says nothing here.

| Pair | Look | What is seen |
|---|---|---|
| pool from above | Enhanced, Ray traced | off: one veil of the water's picture over the floor. On: the grates and the drain of the floor are clear and bent, the water's veins are weaker, the deep middle darker |
| pool at a grazing angle | Enhanced, Ray traced | the near floor is seen through the water, the far water closes; in Ray traced the red wall stands in the far water |
| from below | Enhanced, Ray traced | next to no difference: the lamp and the ceiling above the water move a little with the waves |
| flowing water | Enhanced, Ray traced | the bed of the stream is seen under the near water; the far end is dark |
| a window, at a slant and nearly along the wall | Enhanced, Ray traced | what is behind the pane is shifted by a few pixels |
| a flyer over the pool, and the weapon | Enhanced, Ray traced | both keep the edge they had; nothing of them is in the water beside them |
| four frames of a turning view | Ray traced, and with `r_metalfx 3` | no band and no trail in the four |

## What is wrong or not known

- In *Ray traced*, seen from straight above, the mirror is 3 %. `base1`'s pool mirrors a lit sign of the ceiling at
  half strength today; with the setting it is all but gone from above and comes back at a slant. That is the card's
  rule, and it takes away a thing a player saw.
- The far end of `fact1`'s stream in *Enhanced*: where shallow water meets the far wall at a grazing angle the waves
  make a ragged light band.
- With `r_metalfx 3` the water of `base1` has blue specks, with the setting off as with it on. It is not of this
  change.
- Not looked at: `r_hdr 1`, a MetalFX scale below 1, a see-through face of a moving door or lift, a pane in front of
  water, the border of the picture at the largest shift, and `demo1` and `demo2` as a whole; the check of flicker is
  the four frames above and no more.
- The time: not measured.
