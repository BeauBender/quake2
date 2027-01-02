# TASK430: worn metal and floors mirror the room in Ray traced, a trial

`r_rt_gloss` lets the smooth places of a wall by its class show a soft, blurred
mirror of the room, and a long soft smear of each lamp, in the *Ray traced* look
alone. It is a trial: off by default, in no preset, and `doc/040_cvarlist.md`
has the setting. Its value is the strength, `0` to `2`; `1` is what it was tuned
at. Off, every look draws what it drew before, to the byte (below).

This is the part for metal and floors. Water and glass are not in it, and the
wet places were not tried: see "What is left".

## How it is made

- **What is shiny comes from TASK451.** The class of a wall by its texture's name
  and the polish of each texel ([TASK451](TASK451.md)) are read as they are; no
  list of textures is added. With `r_material 0` the walls pack the same polish
  as `r_material 1` would, for the mirror alone (`mtl_gloss_packs`): TASK451's
  highlights and its darkening stay off then, and only the mirror is new. With
  `r_material` on, both show, and the polish is divided by that setting's
  strength again, so that the mirror has the same polish either way. It is
  packed in eight bits: above `r_material 1` a polish above 1 is cut.
- **The polish of a place** is the mean of its own and of four places' a few
  pixels about it, of those that are walls by their class (`rm_rtgloss_polish`).
  A worn floor's texels are polished and dull by turns; a mirror in every second
  texel was specks and no picture of the room.
- **The step.** A place sends a mirror ray when that polish is above **0.25**
  (`MTL_GLOSS_STEP`, `mtl_gloss_sends`), and mirrors in full from 0.6 on, with a
  smooth rise between (`mtl_gloss_smooth`). By the table of TASK451: bare metal,
  pipes, grates and worn floors send one from their polished texels; painted
  metal only faintly (its middle polish is 0.32, a little above the step);
  concrete never (its polish ends at 0.24); rock, flesh, wood and a wall of no
  class have no polish and send none. A stained texel (rust, dirt) of bare metal
  has a polish of 0.13 at most and of a grate 0.08, and sends none where the
  stain is wider than those few pixels; a single texel of rust among polished
  ones only lowers the mean. A stained texel of a pipe can have 0.35 and of a
  worn floor 0.26, so the most polished of those still send one, faintly.
  Beyond 1200 units nothing is polished and nothing mirrors.
- **The share.** What a place mirrors is the strength times that rise times the
  slant (`mtl_gloss_share`): 0.03 looked at straight, and the rest by the square
  of how far the eye is from straight, 0.85 at most. A floor at one's feet
  mirrors next to nothing, the far end of a hall a good part.
- **One ray** (`rm_rtgloss_ray`), from the eye's mirror direction about a facet
  that leans from the face by the roughness (0.32 at most), on the numbers of the
  frame's noise tile that the bounce uses. At its end: a face of the map or of a
  door, as the bounce shades it (its lightmap times its mean colour, times the
  head room of [TASK433](TASK433.md)); a lamp's own light; the sky; or nothing.
  What one ray brings is held to the head room's 1.0 by its strongest channel.
- **A dark plate mirrors as brightly as a light one.** The light attachment is
  multiplied by the wall's picture at the end, which would make a mirror in
  black metal black. The mirror's light is divided by how light the place's own
  picture is (not below 0.06, `mtl_gloss_lift`), so the mirror is what it shows.
  For that the kernel reads the place's own colour from the G-buffer, once for a
  place that mirrors.
- **It takes what it gives.** A place that mirrors a share loses 0.7 of that
  share of its dull light (`mtl_gloss_keep`), and the whole is held under the
  top of a wall by its class (0.8 of the head room), as a whole, so that it
  keeps its colour.
- **The lamps.** One ray seldom finds a small lamp, and when it does it is a
  speck. So each light of the place adds a highlight of its own beside TASK451's
  (`mtl_gloss_smear`, through `RM_RTDIR_SHINE`): the square of the normalised
  lobe, times the stretch of a slant (`1/(4 n.l n.v)`, 6 at most), times 2.5 of
  the share. It is long towards the eye on a floor seen at a slant, and is
  broken where the polish is. In the macro it is a statement of its own after
  TASK451's line, run only where a place mirrors.
- **What it costs in rays:** one more for each pixel that mirrors, none for any
  other, and none when off. No speed was measured (#1805).

## What the mirror shows, and what it cannot

- The map and its brush models (doors, lifts) are in the structure with a table
  of their triangles, and are seen with their lightmap and mean colour. This was
  read in the code, and no picture of a moving door in a mirror was made.
- **A monster or a thing is a dark shape.** Models are in the structure with no
  table (`inst[2 * id] == 0xffffffff`): a ray that ends on one knows neither its
  picture nor its light, and brings nothing. To show them, the structure needs
  their triangles' colour and the light at their place (TASK442, #1839).
- The mirror's face has no picture, only a mean colour: a striped wall is one
  colour in it. At this blur that is hard to see.

## The places

Pairs at 1280x720, `r_rt_gloss 0` beside `1`, in the owner's sheet (outside the
repository). Mean of the whole picture, red green blue, levels of 255, measured
before the mood, the low sun and the explosions' light were merged in:

| place | off | on | change |
| --- | --- | --- | --- |
| base1, the first corridor's floor | 32.73 16.75 10.90 | 32.59 16.57 10.65 | -0.4 % -1.1 % -2.3 % |
| base1, the worn floor by the crates | 26.98 15.06 10.24 | 26.90 14.92 10.05 | -0.3 % -0.9 % -1.8 % |
| base1, a soldier in a dark hall | 10.25 5.61 3.47 | 10.76 5.86 3.57 | +4.9 % +4.3 % +3.0 % |
| base2, the column beside the lamp | 35.21 28.88 18.82 | 35.86 29.31 18.94 | +1.8 % +1.5 % +0.7 % |
| base2, a floor under a lamp | 16.82 13.92 10.18 | 17.01 14.02 10.19 | +1.1 % +0.7 % +0.1 % |
| base2, rock and water | 26.30 16.23 10.94 | 26.57 16.31 10.89 | +1.0 % +0.5 % -0.5 % |
| base2, crates | 44.03 36.61 26.54 | 44.43 36.83 26.55 | +0.9 % +0.6 % +0.0 % |
| waste2, a floor under a lamp | 21.27 12.52 2.19 | 21.35 12.56 2.19 | +0.3 % +0.3 % +0.2 % |
| waste2, a metal corner | 57.65 27.33 3.00 | 57.54 27.26 2.99 | -0.2 % -0.3 % -0.3 % |
| waste2, a lit hall | 60.07 30.23 4.04 | 59.62 29.98 4.01 | -0.7 % -0.9 % -0.7 % |

No picture is lighter or darker by more than 0.7 of a level of 255. Two pictures of
the same place with the setting off differ by about 0.01 levels, the trace's
noise.

What was seen:

- **base2, the column and the floor under the lamp:** between the lamp and the
  eye the floor has a pale, patchy sheen where it was evenly lit, and the stains
  of the floor stay dull and dark in it. It reads as worn metal that was wet
  once. The patches have hard edges at this size.
- **base1, the corridor and the worn floor:** a faint grey sheen at the far end
  of the floor, the red of the tiles a little weaker. Small.
- **The soldier in the dark hall:** the floor behind the soldier is a little
  lighter in patches; no shape of the soldier was made out in the floor.
- **waste2:** next to nothing. Why its floors mirror so little was not looked
  into.
- **Rock and water:** the rock is the same. A far plate by the water changes a
  little. The water is `r_rt_water`'s and is not touched.

## What was measured in motion

Every frame of demo1 (689) and demo2 (618) at 640x360, off and at 1, by
TASK425's measure: how much a frame blinks, the steps to it and from it less the
step past it, in levels of 255. It was measured before that merge, while the
smear was still a term of the highlight's line.

| scalers | demo | off: mean, 99th | on: mean, 99th | largest gain of one frame |
| --- | --- | --- | --- | --- |
| none | demo1 | 3.501, 11.951 | 3.480, 11.814 | 0.271 |
| none | demo2 | 2.763, 15.585 | 2.760, 15.561 | 0.146 |
| `r_rt_denoiser 2`, `r_metalfx 3`, half size | demo1 | 3.041, 10.559 | 3.021, 10.612 | 0.263 |
| `r_rt_denoiser 2`, `r_metalfx 3`, half size | demo2 | 2.426, 11.393 | 2.422, 11.435 | 0.134 |
| `r_metalfx 2`, half size | demo1 | 3.074, 11.530 | 3.060, 11.517 | 0.259 |
| `r_metalfx 2`, half size | demo2 | 2.481, 15.518 | 2.478, 15.486 | 0.145 |

The pictures blink no more with the mirror than without, as a mean; the one
frame that gains most gains a quarter of a level. The frames about the four
places of each run that gain most are in the owner's second sheet.

## What was proven

- **The arithmetic and the kernel's lines** (`tests/metal/rm_gloss_test.c`, run
  by `tests/check-ref-metal.sh` as `rm_gloss_test`): off and what is no number
  give no share, no ray and a dull light that is kept whole; each class of the
  real table against the step; the share by polish, slant and strength and its
  limit; the lift, the smear and its limits; the lines of `rm_rtdir.metal` and
  `rm_rtgloss.h` that use them, with 17 mutants of the shader's text in the test
  itself and 32 of the header in the check.
- **The scene's side** (`tests/unit/test_rm_detailscene.c`): off, a draw is told
  nothing and nothing is made; the mirror alone packs the polish of
  `r_material 1` in the traced look only, not with `r_fullbright`; the kernel is
  told the strength, 2 at most, the head room and what the polish was packed
  with.
- **Off is the picture as it was.** Each 15th frame of demo1, 46 of 689 at
  640x480, drawn by the build of the commit before this change and by this
  one's with `r_rt_gloss 0`: in Stock, Retro, Enhanced and Ray traced every
  frame is the same file. At `1`, all 46 of Ray traced's differ. That was run
  before the mood, the low sun and the explosions' light were merged in.
- **Not proven: off with `r_material 1` and `r_detail 1`.** There the same
  comparison differed in 10 of the 46 frames, while the lamps' smear was a
  term of TASK451's highlight line with a factor of 0. The smear is a
  statement of its own since, which runs only where a place mirrors, and the
  highlight's line is the text it was. The comparison was not run again
  before this page was written, and no second run of the old build told
  whether two of its runs are the same there at all.
- The speed measure holds `r_rt_gloss` at `0` (`src/client/menu/optimize.c`).

## What is left

- **Water and glass** are left to TASK439 (`r_refract`, `rm_rtwater.metal`),
  which reworks them now. So "glass by the angle" of this ticket and a pair of a
  window are not made here.
- **Wet places** (a few dark patches with a clearer mirror) were not tried. They
  are not left out because they looked painted on; nobody looked.
- **Models in the mirror** with their picture and light: TASK442 (#1839).
- **The patches' hard edges** near the eye, and a sheen on small ledges that is
  stronger than on the floor beside them.
- **The strength.** At `1` the mirror is small in base1 and waste2; at `2` the
  patches of base2 are strong. The owner's slide decides.
- **The listed wall's mirror** of TASK432 (`rm_rtdir_mirror`) reads its lightmap
  without the head room of TASK433, so with `r_rt_adapt` or `r_rt_live` its
  mirror is out of step with this one's. That was read in the code and seen in
  no picture, and it was not changed here.
- **Speed**, and a place in the presets: #1805.
