# TASK420: Enhanced at full size spends no time where the sun and the water do not reach

Card: TASK420 (#1794). Before it: [TASK417](TASK417.md).

## The result

`demo1` in the Enhanced look (`r_presentation 1`, no scaler) at 5120x2880, full screen, on the M6 on 2026-12-31, the median of
three quiet runs each, stored with `bench.sh baseline put` (`scripts/bench/cases/preset-5k-enhanced-1.case`) and compared with
`bench.sh compare`:

| | commit measured | frames a second |
| --- | --- | --- |
| before: TASK417 | fe75f20a0 | 44.3 (43.5 to 44.8) |
| after: TASK417 with this card | 5cf9c547c | 61.1 (61.0 to 61.3) |

The table of the steps is from earlier local builds, one run each: 267fcd444 before and 8db5c0ba4 after, this card's code before
its review. Only the later one has TASK417's repair of the AO's history, which costs about 0.23 ms of the AO's steps.

| step, ms a frame, one run with the steps timed | before | after |
| --- | --- | --- |
| the sun: `rm_rtsun_trace` | 3.90 | in the next |
| the sun: `rm_rtsun_temporal` | 1.49 | 3.23 |
| the sun: `rm_rtsun_denoise` | 3.38 | 0.27 |
| the water: `rm_rtw_compact` | 1.27 | 0.45 |
| the water: `rm_rtw_denoise` | 0.23 | 0.09 |
| the dynamic lights' shadows: `rm_rts_temporal` | 3.24 | 3.27 |
| the AO, four steps | 6.05 | 6.31 |
| all steps | 22.70 | 16.77 |

Each step leaves out work whose result is known, and none is meant to change a result. What was compared, and at which size, is
under "Pictures"; what holds the rules is under "Checks".

## The count

One run of `demo1`, 685 frames, on a branch that only counts (it never lands) and was made from the code before the review:
it had no rule for a sky face on a brush entity, which can only lower the number of frames without a sun ray. Shares of the 14,745,600 pixels of a frame, the
median and the mean over the frames:

| | median | mean |
| --- | --- | --- |
| the sun: pixels of the world | 98.67 % | 97.57 % |
| too bright for the sun (no ray) | 11.30 % | 23.10 % |
| facing away from the sun (no ray) | 21.21 % | 24.98 % |
| a ray wanted | 53.49 % | 49.48 % |
| lit by the sun | 0.00 % | 0.11 % |
| the sun's denoiser: in a tile of 8x8 with no pixel to filter | 72.56 % | 67.75 % |
| the sun's denoiser: a pixel to filter in the tile, and every sample its filter reads is the same | 26.63 % | 31.26 % |
| the sun's denoiser: filtered | 0.00 % | 0.00 % (p95 0.01 %) |
| the shadows, in the 329 frames with a dynamic light: in a light's range | 32.65 % | 31.02 % |
| the shadows: a ray cast | 24.27 % | 22.95 % |
| the shadows: in shadow | 0.07 % | 0.69 % |
| the water, in the 28 frames that show any: pixels of a reflection | 5.54 % | 4.59 % |
| the AO: pixels with an AO below 1 | | 83.2 % (85.3 % of the pixels it traces) |

648 of the 685 frames have no pixel that the sun lights: `demo1` is indoors. So nearly all of the sun's work gave the answer
"shadow" to a question whose answer could be known beforehand.

## What each step works on now

- **The sun's denoiser.** The accumulation writes three bits for each tile of 8x8 pixels: a sample that is not 0, one that is
  not 1, and a pixel to filter, one whose count of samples is from 1 to below 16. The denoiser returns before any read in a tile
  with no pixel to filter, because it has no sample or because every history in it is full (67.75 % of the pixels in the
  mean; how much of it is which was not counted), and after reading its own pixel where the tiles its 5x5 reach touches hold only 0 or only 1 (31.26 %):
  a weighted mean of equal values is that value, whatever the weights, and `tests/metal/rm_rtdenoise_test.c` holds that to the
  bit. It filters what is left: 0.00 % in the mean and 0.01 % at the 95th percentile, in this demo.
- **The sun's accumulation** leaves the history of a pixel with no sample as it is where the tile had none two accumulations
  before, which is when the texture it writes was last written. The tile words are three sets on the GPU, one an accumulation,
  cleared there in the order of the frames. The sun at a reduced size (`r_rt_sun_scale` below 1) writes the same histories without
  words, so after it every pixel is written for two accumulations, as with new histories.
- **The sun's ray.** No ray is cast in a view from which no ray toward the sun can meet the sky: in 332 of the 685 frames. A
  ray is cast for 23.61 % of the pixels in the mean, for 49.48 % before. How the view is judged is the next section.
- **The sun's trace and accumulation are one pass** while the view accumulates. The G-buffer is read once a pixel and the light
  written once.
- **The water's search** for marked pixels, which read every pixel of the frame, is left out in a view that can show no water
  once the reflection holds its zeros: it runs in 229 of 645 timed frames. 28 frames of the demo show water.
- **The water's blur** of a reflection that is 0 everywhere is left out likewise.
- **The shadows and the AO** work on what they did. For the shadows a first try (no history for a pixel that no light reaches)
  saved 0.3 ms of 6.4 in the frames with a light and was dropped: the time is in the rays and the lights' arithmetic, not in the
  history. The AO has no still share to leave out, 83 % of the pixels hold an AO below 1.

## The view that cannot see the sky

The map's visibility data says which leaves can be seen from a leaf. A leaf "may see the sky" when a leaf with a sky face (or a
leaf of water, glass or mist, which the data does not see through as a ray does, or one touching such a leaf) is in its
visibility set and lies in the sweep of the leaf's box toward the sun: at least as far that way as the leaf begins, and over it
on both axes across (`rm_rtsun_swept`). The view casts no sun ray when no leaf in the eye's visibility set and in the frustum
may see the sky. The answers are worked out for every leaf when the map or the sun's direction changes, not in the frames. With
no visibility data, with `r_novis` or `r_lockpvs`, with the eye outside the map, with a brush entity in the frame that has a sky
face (it is in no leaf, and a ray that meets it lights its pixel), or on a map too large for the bound, every ray is cast as
before. The bound is one sum of the faces of the leaves, the tests of boxes and the bytes of the visibility rows. A
row is read to twice its length at the most (`rm_decompress_vis`): a lump full of runs of no zeros was walked to its end for
each leaf before, seconds for a map made to do that.

The answers belong to one map of one start of the renderer. A start sets the registration sequence back and the world is always
the same slot of the models, so the first maps of two starts cannot be told apart by these two: `RM_RTSun_Init` forgets the marks.

It rests on the visibility data being conservative, as the engine's own drawing does. Checked two ways: `tests/metal/rm_rtsun_test.c`
puts 20,000 boxes on a ray from a point of another box toward the sun, in any direction, and the rule leaves none out; and the
count branch cast every ray and printed the flag: in the 332 frames with the flag no pixel was lit. The first form of the test
asked by cluster and without the sweep, and held in 70 frames only.

## Pictures

**The code as it is built now**, with relaxed shader math (FIX571) on both sides: 68b26f09f against TASK417 at c9ce581cc, recorded on
the M6 on 2026-12-31. The 31 scenarios below, 23 frames each, the 23 frames of the Enhanced look at 5120x2880 and all 689 frames of
`demo1` at 640x480 are the same to the byte. So the change from frame to frame is the same too.

The records below are older ones, and both of their sides have safe math, from before FIX571.

This card's code before its review (fe17ee6fd) against TASK417 at ab644d609, the same build settings, recorded on the M6:

- 30 pin scenarios, 23 frames each, at 640x480 and their own sizes: `rt-sun`, `rt-sun-half`, `rt-sun-hdr`, `rt-sun-stage1`,
  `rt-water`, `rt-water-half`, `rt-water-ss-third`, `rt-water-stage1`, `rt-water-entities`, `rt-water-entities-half`, `skywater`,
  `rt-shadows`, `rt-shadows-half`, `rt-shadows-stage1`, `rt-shadows-entities`, `rt-ao`, `rt-ao-stage1`, `rt-ao-entities`,
  `rt-all-e`, `rt-all-h`, `rt-all-metalfx2`, `iq-a`, `iq-a-half`, `iq-b`, `iq-c`, `iq-e`, `iq-h`, `iq-ref`, `retro`,
  `retro-filter`: every frame the same to the byte.
- `rt-shadows-md5`, 23 frames at 640x480, with the data that has the detailed models, after the review's repairs (69b4a5cfb):
  complete, and the same to the byte.

All but `rt-shadows-md5` were recorded again with this card's code after the review's repairs (ac6719846) on 2026-12-31, against the same records of
TASK417: the 30 scenarios and the 23 frames of the Enhanced look at 5120x2880 are the same to the byte, and so are 688 of
the 689 frames of `demo1` at 640x480. In the last one, 73 pixels differ by 1 of 255. Two more recordings of ac6719846 differ
from each other in that frame too and in none of the other 688, so it is not the change.

- The Enhanced look (a scenario of this card's own, not committed): 23 frames at 5120x2880, and every one of the 689 frames of
  `demo1` at 640x480: the same to the byte. At 5120x2880 no more than the 23 frames were compared.

So the change from frame to frame, over `demo1` at 640x480, is the same too: over the 688 pairs the mean score is 0.037464 on
both sides, and 0.002253 in the stillest tenth (68 pairs).

None of these scenarios starts the renderer again onto another map, changes the traced size while it runs, or shows a sky face on
a brush entity. The review found a fault in each of the three; they are repaired and held by the checks below.

Pairs at 1:1 from the 5120x2880 frames, before on the left: the edge of the sun's shadow on the ledge outdoors, the tunnel's
mouth between outdoors and indoors, a room without sun, the water below the ledge, and the floor under a muzzle flash. No pixel
differs in any of them.

## Checks

All are part of `tests/check-ref-metal.sh`, each with mutants that it must refuse.

- `tests/metal/rm_rtsunscene_test.c` runs `rm_rtsunscene.c` whole on small maps: the first maps of two renderer starts, a large
  map followed by a small one under another sun, a sky or water face on a brush entity, the visibility set, the sweep, the
  frustum, the second cluster of the eye for the sun and for the water, the contents that end the data's sight, and each
  term of the bound.
- `tests/metal/rm_rtdenoise_test.c` holds the rules of the tiles that the kernels and the back end share
  (`common/mtl_rtd_math.h`): the bits, the filter over equal samples, the tiles a pixel's reach touches, which set of words is
  written and read, and when a history is left.
- `tests/metal/rmb_light_probe.m` draws 27 views of 24x24 pixels (nine tiles) on the GPU, with traced and untraced parts that
  change, a shadow edge on and off the tiles' borders, and a change to the reduced size and back. It draws them from the library
  and from one built without the skips: every byte of the light is the same.
- Not covered by a check: the water's two skips (no picture shows a difference if the zeros are wrong, because the blend draws
  water pixels alone), and the barrier between the words' writer and their reader.

## Not done

- The margin over 60 is small.
- A sun ray by pixel and not by view (a bit for each surface that may see the sky) would save the rays of the other 353 frames'
  indoor pixels; `rm_rtsun_temporal` is now the largest step with the shadows'.
- `rm_rtao_upsample`, 2.6 ms: not looked into by experiment. It reads three G-buffer textures, four traced pixels and the light
  and writes the AO and the light for every pixel; joining it with the sun's pass would save one read and one write of the
  light. That is inferred from the code, not measured.
- The water's search still runs in about 200 frames that show no water, where a leaf of water is in the visibility set.
- `r_rt_stats` counts a pixel of the class "ray" as a ray also in a view where none is cast.
