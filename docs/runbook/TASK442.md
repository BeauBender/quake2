# TASK442: metal and water mirror the monsters

Card #1839. One setting, `r_rt_mirror_models`, 0 by default, not saved and in no look or preset: its text is in
[the list of settings](../../doc/040_cvarlist.md). With 1, the mirror on polished metal
([TASK432](TASK432.md), `rm_rtdir_mirror`, *Ray traced* with `r_detail 1`) and the water (`r_rt_water`, the path of
`r_rt_water_hits 1`) show the alias models a ray meets: monsters, items, rockets, explosions, also those that the view
does not show. The owner has not judged the pictures; until then no look has it on.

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
- `r_rt_mirror_models` is in the table of `rm_rtgate.c` and in the speed-free list of `tests/unit/test_optimize.c`.
- Off is the picture of the commit before: the same scenes drawn by both engines in the four looks (*Enhanced* as
  the menu writes it) are equal byte for byte. The pictures are of game data and stay outside the repository.
- No GPU probe draws a model in a mirror yet: the probes build a scene of walls alone.
