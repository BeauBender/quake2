# TASK443: dust motes drift in the light in the air

Card #1840. `r_rt_dust 1`, off by default and in no preset: with the light in the
air on (`r_rt_air 1`, [TASK426](TASK426.md)) small specks of dust drift through
the air and catch its light, and the air itself is a little uneven. It is a part
of the air and has no row in the effect table: the looks are the air's, *Ray
traced* and *Enhanced* however it is written, and without `r_rt_air` it does
nothing. Its two settings are in `doc/040_cvarlist.md`.

## How the picture is made

- **Where the specks are** is arithmetic, `common/mtl_dust_math.h`. Nothing is
  stored and nothing is simulated. The world is a grid of cells that drifts with
  a slow wind (about one unit a second, sinking a little); each cell has one
  speck, whose place is a hash of the cell plus a slow wander by the time: two
  turns on each axis, a wide slow one and a small quicker one, each with its own
  speed and start. There are two grids, a fine one (cells of 16 units, to 176
  units from the eye) and a coarse one (40 units, to 440), so that a shaft at
  the far side of a room has specks too, fewer of them. The time is the view's
  (`refdef_t.time`), so a demo shows the same specks each time it is played.
- **The list of a view** is made on the host each frame (`mtl_dust_list`, called
  by `RM_Dust_View` in `rm_dust.c`): the cells about the eye that are within the
  cone of the view, each cell's middle looked at first so that most cells cost a
  few multiplications. The map says where no speck can be (`dust_solid`): in a
  wall's solid, outside the map, and in water, slime or lava. At most 6144, which
  the widest view does not reach (about 5600 in a map that is all air).
- **A speck's light** is asked once a speck and frame by `rm_dust_light`
  (`rm_dust.metal`), on the air's own compute encoder: four times the air's own
  question at that place (`rm_rta_at`: one light of those in reach by its weight
  with a shadow ray, and the sun), with numbers that are the speck's own and do
  not change from frame to frame. So a speck is lit where the air about it is,
  and is dark behind a pillar that shadows the shaft, and it does not flicker.
- **The draw** (`rm_vertex_dust`, `rm_fragment_dust`) is one instanced call after
  the air's light, added to the picture, before the translucent faces, the
  particles and the sprites. A speck is a soft disc. The G-buffer's depth hides
  it behind what is nearer, softly over the last 6 units, so it does not cut
  into a wall.
- **The uneven haze** is one factor on the air's density in `rm_rta_trace`
  (`mtl_dust_haze`): wide clouds of about 170 units with wisps of about 60 in
  them, 0.55 to 1.45 of the even air and 1 in the mean, drifting at about nine
  units a second. The air's own smoothing over the frames takes the rest of the
  grain out of it.

## The rules, and where each is held

- **Fine.** A speck is between 1/480 and 1/360 of the picture's height wide
  and never under 1.5 pixels: 1.5 to 2 pixels at 1280x720, 3 to 4 at 2560x1440,
  6 to 8 at 5120x2880 (`mtl_dust_fine`, `mtl_dust_width`). The ticket asked for
  "a few" there: these 6 to 8 are what it got, and the test holds them. It keeps its share of
  the picture at every size. A first version had a least width in pixels alone,
  and at 2560x1440 the specks of a beam could hardly be seen: a speck of 1.5
  pixels there has a quarter of the light it has at 1280x720. The near ones are
  a third wider than the far ones and no more.
- **Not before the eye.** None nearer than 14 units, and it comes in softly to
  28 (`mtl_dust_fade`). Nearer than 90 units a speck is out of focus: wider,
  and each pixel of it fainter, its light spread over its width.
- **Of different sizes.** In focus a speck is a glint whose brightness comes
  from its size (`mtl_dust_catch`: a quarter to all), its turn
  (`mtl_dust_glint`: it glints slowly, 0.3 to 1) and its distance (half at 260
  units). The air's light is held below white before that share is taken
  (`mtl_dust_tone`), or every speck in a bright shaft would be equally white: a
  field of stars.
- **Hardly at all in the dark.** Below a knee (`MTL_DUST_KNEE`) a speck fades
  with the eighth power of the air's light; from the knee up the curve is the
  gentler one, and a beam's specks are what they were before that was added.
  The levels were looked at with a throwaway build that coloured each speck by
  the air's light at its place: in base1 the hall's dim air has 0.25 to 0.5,
  the window room's beam 0.5 to 2, a dark room less than 0.25; the knee is 0.5. The faint light that fills most rooms of
  the game, from light entities with no lamp, shows next to no specks; a shaft
  and the air about a lamp show all of them.
- **Pale.** A speck's colour is a little more than half way from its light's to
  grey (`MTL_DUST_PALE`). An orange speck by an orange lamp reads as a spark.
- **As cold as the air.** With `r_rt_mood` the sun's light on a speck loses the warmth that the sun's light in the air
  loses (`cool`, handed on by `RM_Dust_View`). A lamp's light on it keeps its own, as in the air.
- **Under water: none.** No speck in water, and none at all for an eye under
  water. The haze is as uneven there as elsewhere.
- **Under the open sky: none from the sun.** The air keeps a tenth of the sun's
  light there (`MTL_RTA_YARD`); the specks keep none, because before a dark sky
  they are stars. A lamp in a yard still lights the specks about it.

## What to know before a change

- Off must be the picture of before, to the byte. With `r_rt_dust 0` the scene
  leaves the air's view as it is (`haze` 0) and the back end has no speck; the
  trace multiplies by exactly `1.0f` and never calls the noise. The host test
  of the scene holds the first two, drawn frames of the four looks the whole.
- `mtl_rta_view_t` grew by `haze` and `time` (104 bytes). Nothing else of the
  air changed but the three calls in `rmb_rtair.m` and the two in
  `rm_rtairscene.c`.
- The shaders are built with relaxed math, and `tests/check-ref-metal.sh` refuses
  a function of the library that holds an instruction marked as knowing no NaN.
  The compiler marks a product so when it reorders it itself: a constant factor
  beside a fade (`MTL_DUST_SHOW`, which is why the host multiplies it into the
  strength), and the 2 of `mtl_dust_sharp` beside the sum in `mtl_dust_radius`,
  which is held to 0..1 once more for it: the compiler takes a constant factor
  into a sum, and nothing through a limit. Read the library
  with `xcrun -sdk macosx metal-objdump -d` after a change to the arithmetic.
- `rm_dust.metal` includes `rm_rtair.metal`, which includes the direct light's:
  every entry point of both is renamed at the top of the file, or the library
  has two of each.
- The specks go to the GPU in the frame ring (98 KB at the most); their light is
  in one private buffer, written by the compute pass and read by the draw of the
  same frame.
- The list costs host time each frame while the dust is on: about 31,000 cells
  are looked at and a few thousand specks placed. It is not timed here; the cost
  is timed with the other effects (#1805).

## Tests

- `tests/metal/rm_dust_test.c` over the header: the same place and time give the
  same specks, and the list is every speck of the cells about the eye that is in
  the view, each cell asked one by one; a step of the eye moves none; never more
  than `MTL_DUST_SPEED` (3.3 units a second) from the first second to hours in;
  none where the map says solid; never more than the limit, and nothing written
  past it; none nearer than 14 units; the width at 5120x2880; no grid (the
  places within the cells are even and one axis says nothing of another); the
  haze's mean, range, softness and slowness; the place, the width and the depth of
  a speck that is drawn after the scaler. `tests/check-ref-metal.sh` runs it
  and refuses 45 mutants of the header.
- `tests/metal/rm_dustscene_test.c` over `rm_dust.c`, the map and the back end
  stubbed: off changes nothing and gives no speck; on, the specks are in air
  only; strength 0, an eye under water and no map give none; the picture's size and
  the scale of a view under a scaler; the mood's cold is the air's. 14 mutants.
- Not tested on the host: the two shaders and `rmb_dust.m`. They are proven by
  the pictures alone.

## What is left

- The strength is the owner's to name (`r_rt_dust_strength`, default 1).
- Under MetalFX's denoiser (`r_rt_denoiser 2`) the specks are drawn after it, over
  the picture at its own size (`rmb_dust_fx_late`, called by `rmb_fx_upscale`),
  without the scaler's jitter and hidden by the small view's depth. Drawn before
  it, as they were at first, the denoiser took a fine bright dot for noise: in
  base1's hall at half size (1280x720, density 1.5, strength 2) 71 pixels were
  brighter by 24 of 255 with the dust and 2 by 48. Now it is 696 and 269, at full size
  without a scaler 728 and 253, and the specks are at the same places. What is drawn
  into the view after the walls (glass, water's face, smoke, a sprite) no longer
  lies over a speck behind it there.
- With any other scaler the specks are drawn at the size the view is rendered at, before MetalFX. A
  speck keeps its share of the picture there (`mtl_dust_drawn`), and one that
  cannot be drawn finer than the view's pixels has its light spread
  (`mtl_dust_spread`): at half the size a fine speck is 3 pixels of the picture
  wide with a quarter of the light in each. A first version did not, and a
  scaled view showed fat white specks, like snow. The picture's size is the
  view's rectangle in the frame, in pixels (`RM_ViewOutRows`, what
  `metal_view_size` shows as the second size); the refdef's is in points.
- The scaler has no motion of theirs, so with the temporal scaler a speck takes
  the motion of the wall behind it while the view turns.
- A speck behind glass or the water's face is drawn before that face and so is
  seen through it, as the air's light is.
- The explosions, shots and dynamic lights do not light the specks, as they do
  not light the air.

## Measured again with the other tickets

Made on the branch that holds all of these tickets, *Ray traced*. A step is the mean change of a picture to the next, in
levels of 255. Where a run with the setting off was made twice, the two were the same to the byte.

- **demo1 and demo2 with MetalFX** (640x360, each picture, `r_rt_air 1`), `r_rt_dust` from 0 to 1: with its denoiser the
  mean step goes from 9.959 to 10.009 and from 9.930 to 10.005; with its temporal scaler from 9.677 to 9.706 and from
  9.726 to 9.766. The largest gain of one step is 1.2. The motes are small light specks near the lamps; none has a trail.
