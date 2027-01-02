# TASK442: metal and water mirror the monsters

Card #1839. One setting, `r_rt_mirror_models`, 0 by default, not saved and in no look or preset: its text is in
[the list of settings](../../doc/040_cvarlist.md). With 1, the mirror on polished metal
([TASK432](TASK432.md), `rm_rtdir_mirror`, *Ray traced* with `r_detail 1`) and the water (`r_rt_water`, the path of
`r_rt_water_hits 1`) show the alias models a ray meets: monsters, items, rockets, explosions, also those that the view
does not show. An explosion that `r_burst 1` draws as fire is the exception: while the fire stands in for its model the
model is in no ray's scene, and the mirrors show neither the ball nor the fire ([TASK457](TASK457.md)). The owner has not judged the pictures; until then no look has it on.

## What was there before

- **Metal.** The mirror's ray met a model (the mask of the ambient occlusion, which holds the models) and gave black:
  a monster before polished metal was a black hole in the mirror.
- **Water.** A model that the view shows came from the picture. One that it does not show (outside the view, or
  behind something) was passed over, and the ray went on to the wall behind it.

## One function for the colour at a hit

`rm_rthit_color` in `common/mtl_rthit_math.h`, which both callers use through `rm_rthit_over`:

```
static bool rm_rthit_color(device const uint *hits, constant rm_rthit_skins &skins, uint inst, uint prim, float2 bc,
		float spread, thread float4 &c)
```

- **What it reads.** The frame's table of hits (one buffer) and one texel of one skin (an array of 128 textures in
  one argument buffer). `inst`, `prim` and `bc` are the intersection's `instance_id`, `primitive_id` and
  `triangle_barycentric_coord`; `spread` is how wide a pixel is at the hit, in map units, and chooses the skin's mip.
- **What it gives.** True, with the skin's colour times the model's light in `c.rgb` and how solid the model is in
  `c.a`. False, with `c` untouched, for a hit the table knows nothing of.
- **What it costs a kernel.** Two buffer indices and no texture index. Both callers use 18 and 19.
- **A hit it knows nothing of.** A wall, a door or any other part of the map (the caller shades those itself, as
  before), a model past the limits below, and every hit while the setting is 0: then the table has no rows. The mirror
  on metal then gives black, as before; the water passes the model over, as before.
- `rm_rthit_over` lays the colour over what the ray has so far (front to back), and `rm_rthit_done` says when nothing
  behind counts any more (0.98 solid). So a fading explosion or a see-through model lets the wall behind it through.

## The table

Words of 32 bits, written once a frame by `RM_RT_Hits` (`rm_rtscene.c`) through the writer of `header/rm_rthit.h`, and
uploaded by `rmb_rt_hit_frame` (`rmb_rt.m`):

| words | what |
| --- | --- |
| 2 | how many rows, how many words in all |
| 5 a row, a row for each instance of the frame's scene | where the model's triangles start, how many, which skin, the light (red and green, then blue and how solid: 16 bits each, a light of 1 is 256) |
| 3 a triangle | a corner a word: its place in the skin, 16 bits each way |

- **Every read is checked first** (`mtl_rthit_at`): the count of words and rows, the instance, the start and the count
  of the triangles against the words, the triangle number, the skin's index. Weights that are no numbers or lie
  outside the triangle are held to it, and the place in the skin to the skin. A triangle with no area has a colour.
- **A model's file is checked against its length** (`rm_rthit_md2`), whatever its loader accepted: the header, the
  skin's size, both offsets and counts, and each index of a corner.
- **Limits.** 128 different skins a frame; a model past that gets no row and is mirrored as with 0. A table is at
  most 4 million words; one that does not fit has no rows. A second view in one frame (a menu's model) gets none.
- **The skin** is the one `R_DrawAliasModel` picks: the entity's own, the model's by `skinnum` (the pain skin too),
  else the first. The detailed models (`r_md5`) give the skin of their first mesh and their own triangles.
- **The light** is the stock light of the model's place (`R_LightPointAt`, then `rm_alias_shade` and
  `rm_alias_color` with the shading dot at 1): the same source the mirrored walls have, which are lit by their
  lightmap. The glow of an item, a shell's colour, full brightness and the mood of [TASK446](TASK446.md) go in as
  they do for a drawn model. It is one light for a whole model.
- **Which models.** Those of the water's mask: the weapon in the hand and the player's own model are in neither
  mirror. With the setting on, the mirror on metal takes that mask too, in place of the ambient occlusion's, so a ball
  of fire that shades nothing under `r_rt_live` is still mirrored.

## What it does not do

- In *Ray traced* a model that is looked at is lit per pixel by traced light; its mirror image has the stock light of
  its place. On the pictures of base1 the mirrored soldier was about a quarter brighter and warmer than the one
  looked at. Lighting the hit with the traced terms is the next step, and a ticket of its own.
- Walls and doors are still shaded by each caller's own code; the function answers for models alone.
- The water's render-stage pass (`rm_rtwater_rs.metal`, the development switch `r_rt_stage`) has no table and
  mirrors as with 0.
- Water at `r_rt_water_hits 0` is not changed.
- The detailed models use one skin a model. One with several meshes of different skins is mirrored in its first.

## How it is tested

- `tests/metal/rm_mirror_test.c`, built and run by `tests/check-ref-metal.sh`: a skin of two halves gives two
  colours; a triangle with no area and places outside the skin give a colour; every length of a cut-off model file
  and lying counts are refused with no read past the end (address sanitizer); the 128 skins; the light's and the
  solidity's bits; and the lines of the two shaders that ask the table. The check refuses 20 scratch mutants of the
  two headers and the two shaders, a shader's by the line that names what it broke.
- `r_rt_mirror_models` is in the table of `rm_rtgate.c`, and the speed measurement holds it at 0
  (`Optimize_SpeedCvar`): with the water's mirror on, as there, the table of models is work of each frame.
- Off is the picture of the commit before. Both engines played demo1 with the pin capture (640 x 360, a fixed seed)
  in *Stock*, *Retro*, *Enhanced* as the menu writes it, *Ray traced*, and *Ray traced* with `r_detail 1`: 688
  frames in each, 3440 in all, are equal byte for byte, and again with this engine run from the other one's
  directory. The 689th, the last of a run, is left out: it came out in three ways over the runs, and in two for the
  unchanged engine alone. demo2 was not compared. The frames are of game data and stay outside the repository.
- No GPU probe draws a model in a mirror yet: the probes build a scene of walls alone. That a model outside the view
  is at its place in the mirror is shown by the pictures below alone.

## What the pictures showed

Pairs in base1, the game paused between off and on, on a private sheet: a soldier and a health pack in a shallow
pool, in the view and just above its top edge; soldiers and an armour before and behind the player at the metal wall
of [TASK432](TASK432.md); with the detailed models, with `r_rt_adapt` and `r_rt_live`, and with the mood.

- **Water.** With the soldier above the top edge, off leaves a dark outline where his mirror image belongs; on shows
  him there in his camouflage, feet at the water line and head toward the viewer, and the armour and the soldier on
  the ledge beside the pool, which the view does not show either. In the look's own water (half a mirror, rippled)
  that is a broken, warm shape; in a still, full mirror it is a clear picture.
- **Metal.** The wall is worn and dark, and so is the change: the polished patches beside a soldier take his colour
  where they were black. At the default shine it is hard to see at all; at `r_detail_shine 4` it is a warm tint.
- **The light is not right yet in *Ray traced*.** In the still, full mirror the brighter half of the mirrored
  soldier measured 62, 46, 25 of 255 (red, green, blue) against 46, 38, 28 for the same soldier looked at: brighter
  and warmer. With the mood both are dimmed alike.
- **Turning.** Four frames of a turning view over the pool and before the wall, with the bilateral denoiser and with
  MetalFX's: the mirror image stays under the soldier, with no trail or band that off does not have. Over demo1 and
  demo2 the step from one frame to the next grows by 0.001 of 255 levels at most with the setting on, under either
  denoiser; but the demos hardly hold a model in a mirror (a frame changes by 0.08 levels at most), so this says
  little.
- **Not drawn:** a rocket, a bolt, an explosion, the pain skin, a door that opens, a deep pool.

Since [TASK459](TASK459.md) a model that the water of *Ray traced* mirrors has the light of the room and not the stock
light of its row, and a figure in moving water keeps its outline. Metal and floors mirror a model as above.

## Measured again with the other tickets

Made on the branch that holds all of these tickets, *Ray traced*. A step is the mean change of a picture to the next, in
levels of 255. Where a run with the setting off was made twice, the two were the same to the byte.

- **A see-through model over base1's pool** is see-through in the mirror too: fainter than itself, with the floor under
  the water seen through it.
- **A turning view with a large mirrored model** (base1's pool, 1280x720, 1/60 s a picture, 315 pictures): from 0 to 1 the
  mean step goes from 3.831 to 5.409, and with MetalFX's denoiser from 3.359 to 4.048, since a large light shape now
  moves in the waves. The pixels that blink are fewer (4269 to 3947 in a million; 3026 to 2287). Five pictures in a row
  show clean edges, no trail and no band. With a small mirrored soldier no step grows by more than 0.1.
