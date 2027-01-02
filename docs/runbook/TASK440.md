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
  that its picture moves, if all of that water flows one way. Where a current lies beside still water, or a river bends,
  the lines stay in their place under all of it, moving as the still water's do (`ctc_one_way` in `rm_caustic.c`).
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
   is level, water is two units under it, and neither a liquid nor a wall is two units over it. Faces of one model
   within a unit of one height are one water; if their words differ, all of them get the still water's.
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

## What it costs

The time is not measured (the card's order: the look first).

- Nothing in a map without water, and in a view that can show none (`RM_RTSun_ViewNoWater`).
- Otherwise one compute pass, with up to 13 rays for each pixel of the level under the map's highest water, covered or not.
  A map with water in its upper part has most of its pixels there: that is the first thing to look at when it is timed.
- Memory: one texture like the light's, and four bytes for each triangle of the map.

## What holds it

- `tests/metal/rm_caustic_test.c`, on the host: the mean over the pattern's whole square at six depths and three times,
  and over time, is 1 within 1 and 2 %; it comes round after its period and its loop; the lines are few and thin; it moves
  softly; nothing at the surface and in the deep; no number gives 1; Snell's law; the room; which faces count. 43
  mutants of `mtl_caustic_math.h` are refused.
- `tests/metal/rm_causticscene_test.c`, over `rm_caustic.c` with a small map: slime, lava, mud, a fall, a floor, water
  under water or under a wall, and a file's numbers that point outside the map's tables have no word; off asks the map
  nothing. Water that flows one way keeps its flow; a current in still water, two ways of flowing and water as good as
  level have one pattern; a step, or still water of another model, parts them. 30 mutants are refused.
- Both were written after the code they test; the mutants are what shows that each rule is held.
- Not held by a test: the shader's walk and the back end's pass. They are seen in the pictures and counts below only.

## Off is the earlier picture

Small demos recorded at the places below (a still view, then a turning one) and `demo1.dm2`, played with `pins_capture` by
a build of the tree without this change and by this one with the setting at 0, compared byte for byte at 640x360: *Stock*,
*Retro*, *Enhanced* as the menu writes it, *Ray traced*, and *Ray traced* with `r_rt_air`, `r_rt_adapt`, `r_rt_live`,
`r_rt_mood` and `r_refract` on. In each, every 10th frame of four places (a pool under the sky, one under lamps, slime, a dry
room; 47 frames) and every 30th of `demo1` (23). All are the same, but for two things that the build without this
change does not repeat either:

- the last frame of the first place, drawn after the demo's end: that build against itself, five runs, differs there
  and nowhere else;
- `demo1` with `r_rt_adapt` on: the brightness follows the real time, not the demo's. One pair of runs was the same, the
  next differed in 15 of 23 frames, and that build against itself in 11 to 22. With `r_rt_adapt 0` and the other
  trials on, 0 of 23 differ between the two builds.

With the setting at 1: *Stock*, *Retro* and *Enhanced* are as with 0 (25 frames each, that last frame aside). In *Ray
traced*, 22 frames each of a slime pool, a lava pool and a dry room, with and without the other trials: 0 differ.

## Flicker

The measure of TASK425: the step from each frame to the next, as the mean difference of a pixel in levels of 255, at
640x360. A demo's frames are 0.1 s apart, so these steps are larger than those of play. *Ray traced*; MetalFX is
`r_metalfx 2` at half size with `r_rt_denoiser 2`. The pools are a still view and then one that turns.

| Place | Frames | Default: mean step without, with | largest | MetalFX: mean step without, with | largest |
|---|---|---|---|---|---|
| pool under the sky, from above (`waste2`) | 130 | 3.242, 3.225 | 7.794, 7.704 | 2.896, 2.834 | 7.503, 7.292 |
| the same, in the water | 108 | 1.852, 1.888 | 4.942, 4.744 | 2.682, 2.581 | 6.733, 6.220 |
| pool under lamps and some sun, in the water (`cool1`) | 108 | 1.354, 1.572 | 3.546, 3.548 | 2.066, 2.105 | 4.793, 4.660 |
| basin with a lit rim, in the water (`boss2`) | 107 | 1.908, 1.819 | 4.658, 4.649 | 2.036, 1.967 | 4.573, 4.616 |
| `demo1` | 688 | 8.530, 8.530 | 35.216, 35.216 | 7.998, 7.998 | 35.330, 35.330 |
| `demo2` | 617 | 8.511, 8.511 | 105.328, 105.328 | 8.025, 8.025 | 76.335, 76.335 |

In `cool1` with the default denoiser the mean step is 16 % larger with the setting: lines that move are a change from
frame to frame, and the measure cannot tell them from flicker. The largest step is the same. Frames of a turning view over
`waste2`'s pool were looked at with both denoisers: no band and no trail; MetalFX draws the lines softer.
The demos say little: `demo1` has 27 frames that the setting changes, `demo2` none.

## Pictures

In a window of 1280x720, outside the repository. Each pair is the same frame of the same demo, so the setting is all that
differs.

| Place | What is seen |
|---|---|
| `waste2`, a pool in the sun | from above, from the side and in the water: uneven bright lines on the rock, darker between them. Faint with *Ray traced* as the menu writes it, plain with the other trials on |
| `cool1`, a pool under lamps and some sun | in the water: streaks on the walls and lines on the lit floor. From above hardly anything with *Ray traced* as it is; on the sunlit part of the floor with the other trials on |
| the same without the sun (`r_rt_live_sun 0`) | the lamps alone: streaks on the walls in the water; from above nothing that the eye finds |
| `boss2`, `strike` | fine lines in the basin; lines on the one sunlit face of the rock, none on the shaded rock beside it |
| a dry room, slime, lava | the same to the byte |

## What is wrong or not known

- **Pools under lamps, seen from above, hardly show it.** Their floors are dark, the water's own picture, a net of light
  veins, lies over them, and where many lamps reach one place their lines level each other out, as real ones do. `base1`,
  `bunk1`, `fact1`, `biggun` and `hangar2` were looked at. It was not forced.
- On walls under lamps that hang high the lines are nearly upright streaks: light that comes from straight above slides
  down a wall. It is what the rule gives, and it looks a little like stains until it moves.
- A river that bends or meets still water has lines that do not drift with it. Before that rule the lines and the dark
  between them ended at a straight, hard edge on the floor, which looked like the edge of a face of the rock: it was the
  light that came through the next face of the water, whose pattern had flowed elsewhere (`waste2`, where a current
  crosses a still pool). Most of the large waters of `waste1`, `waste2` and `cool1` are of that kind.
- A floor in full sun is darker by up to 42 % between its lines (`mtl_ctc_room`), so a sunlit pool as a whole is darker
  than without the setting.
- Glass between the lamp and the water is passed as the trace passes it; the lines do not bend at it.
- Not looked at: `r_hdr 1`, flowing water from close by, water in a moving brush entity, and the time it takes.

## Measured again with the other tickets

Made on the branch that holds all of these tickets, *Ray traced*. A step is the mean change of a picture to the next, in
levels of 255. Where a run with the setting off was made twice, the two were the same to the byte.

- **A turning view with MetalFX's denoiser** (1280x720, 1/60 s a picture), `r_rt_caustics` from 0 to 1: the mean step goes
  from 0.368 to 0.356 under the sky of waste2, from 0.611 to 0.602 over a pool with a lamp and from 0.308 to 0.293 under
  its water. No single step grows by more than 0.005. The lines keep their shape from picture to picture.
