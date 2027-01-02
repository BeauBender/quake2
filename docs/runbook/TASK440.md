# TASK440: light ripples on what lies under water

Card: TASK440 (#1837). A trial, off by default: no preset and no menu turns it on. The owner's look at the pictures
decides whether *Ray traced* gets it, and that change of the presets' table is not in this one.

## What

`r_rt_caustics` (`0` by default, saved with the configuration, read each frame): the strength, `1` the whole effect, `2`
the most. In the look *Ray traced* only (`r_presentation 3`), where the sun or a lamp of the map shines through the top
of water, the waves gather its light: thin bright lines wander over the floor and the walls of the pool, and the stone
between them is a little darker. The other looks read the setting as `0`.

- **They follow the light.** Each light has its own lines, in its own colour and from its own side, and a light that is
  behind something has none. So a place in the shadow has no ripple, and there is no rule for it: the ray to the light
  does not arrive.
- **They follow the water.** The waves go by the clock of the stock warp, which is a wave of 50 units in 2 pi seconds;
  a longer wave is slower for its length, as on real water. Flowing water carries them along at the 32 units a second
  that its picture moves.
- **Depth.** At the surface there is nothing (the light is not gathered yet), at 9 units half, and deep water takes the
  contrast away again: 37 % is left at 320 units and nothing at 900.
- **Only under water.** A dry surface, one under slime or lava, and one behind a fall have none. Mud neither: to the
  game it is water (`mud1_1`, in ten maps), but no light goes through it, so a face whose picture is called
  mud is left out by its name.
- **Not rippled**: the light of shots, explosions and lasers, the light that walls give back, and monsters and the player under
  water. Only the level itself (`MTL_GB_MAT_WORLD`) is.

With `0`, and in the looks that never have it, no pass, no pipeline, no buffer and no texture of it is made, and no
shader of before is changed.

## How

One compute pass, `rm_caustic_light`, over the direct light after it was traced, accumulated, denoised
(`rmb_rtdir_accumulate`) and brought to its brightness (`rmb_rtdir_tone`), and before the surfaces take it.

1. For each pixel of the level under the map's highest water it asks again for the lights that reach it, by the rules of
   `rm_rtdir_direct`: one ray to the sun and one to each of the twelve strongest lights.
2. The first water that a ray meets is looked up in a table with one word for each triangle of the map, made once a map by
   `rm_caustic.c`: the top of still water, the top of flowing water with its direction, or nothing. A face counts when it
   is level, water is two units under it, and neither a liquid nor a wall is two units over it.
3. The length of the way under water gives the depth, and Snell's law the place on the surface where the light came in
   (light under water is steeper than in the air).
4. The pattern at that place (`mtl_ctc_pattern` in `common/mtl_caustic_math.h`): the surface is eight waves of 23 to 78
   units. Each place of it bends its light aside by the slope there, and where neighbouring places send their light to one
   spot, that spot is bright. The light is one over how much a small patch of the surface is narrowed (the determinant of
   the landing). That is how real ripples come about, so they wander and break up instead of repeating a net.
5. What the lights with lines change of all the light at the pixel is put onto the light as a factor.

Why after the denoiser: lines that move would be smeared by the accumulation and leave trails, and the denoiser would
take the thin ones away. The pattern has no noise, so nothing has to smooth it. Lines finer than a pixel would flicker
when the view moves; so a pixel that covers more than 1.5 units of the floor shows less of them, and one that covers 9
shows none.

Why after the brightness: a sunlit floor already has the most light the picture can show, and lines on it were pressed
flat (the first trial; only the darker places were seen). Where the floor is as bright as that, it gives up to 42 % of its light for
the lines (`mtl_ctc_room`), so that they can stand out. A dim floor keeps its light: the mean of the pattern over the floor is 1.

The pattern repeats after 2,048 units and 1,024 seconds, all waves being whole numbers of both, so there is no jump at
either. One exception: flowing water whose direction is not along an axis jumps once in those 17 minutes.
