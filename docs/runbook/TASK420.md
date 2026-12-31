# TASK420: Enhanced at full size, from 45 to 61 frames a second at 5120x2880

Card: TASK420 (#1794). Before it: [TASK417](TASK417.md).

## The result

`demo1` in the Enhanced look (`r_presentation 1`, no scaler) at 5120x2880, full screen, on the M6, the median of three runs in a
quiet window, stored with `bench.sh baseline put`: 44.9 frames a second before (44.8 to 45.0), 60.7 after (60.6 to 60.9). Both
sides carry the timing of the steps and relaxed shader math, merged on local branches that never land, as in TASK417. Without
TASK417's repair of the AO's history, which this branch holds too and which costs 0.23 ms, it was 61.3 (61.1 to 61.5).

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

Every picture is the same to the byte as before, in every pin scenario that draws one of these effects (below): each step leaves
out work whose result is known, and none changes a result.

## The count

One run of `demo1`, 685 frames, on a branch that only counts (it never lands). Shares of the 14,745,600 pixels of a frame, the
median and the mean over the frames:

| | median | mean |
| --- | --- | --- |
| the sun: pixels of the world | 98.67 % | 97.57 % |
| too bright for the sun (no ray) | 11.30 % | 23.10 % |
| facing away from the sun (no ray) | 21.21 % | 24.98 % |
| a ray wanted | 53.49 % | 49.48 % |
| lit by the sun | 0.00 % | 0.11 % |
| the sun's denoiser: in a tile of 8x8 with no sample | 72.56 % | 67.75 % |
| the sun's denoiser: a sample, and every sample its filter reads is the same | 26.63 % | 31.26 % |
| the sun's denoiser: filtered | 0.00 % | 0.00 % (p95 0.01 %) |
| the shadows, in the 329 frames with a dynamic light: in a light's range | 32.65 % | 31.02 % |
| the shadows: a ray cast | 24.27 % | 22.95 % |
| the shadows: in shadow | 0.07 % | 0.69 % |
| the water, in the 28 frames that show any: pixels of a reflection | 5.54 % | 4.59 % |
| the AO: pixels with an AO below 1 | about 85 % | |

648 of the 685 frames have no pixel that the sun lights: `demo1` is indoors. So nearly all of the sun's work gave the answer
"shadow" to a question whose answer could be known beforehand.

## What each step works on now

- **The sun's denoiser.** The accumulation writes three bits for each tile of 8x8 pixels: a sample that is not 0, one that is
  not 1, and whether any pixel holds a sample. The denoiser returns before any read in a tile with no sample (67.75 % of the
  pixels in the mean), and after reading its own pixel where the tiles its 5x5 reach touches hold only 0 or only 1 (31.26 %):
  a weighted mean of equal values is that value, whatever the weights, and `tests/metal/rm_rtdenoise_test.c` holds that to the
  bit. It filters what is left: 0.00 % in the mean and 0.01 % at the 95th percentile, in this demo.
- **The sun's accumulation** leaves the history of a pixel with no sample as it is where the tile had none two accumulations
  before, which is when the texture it writes was last written. The tile words are three sets on the GPU, one an accumulation,
  cleared there in the order of the frames.
- **The sun's ray.** No ray is cast in a view from which no ray toward the sun can meet the sky: in 332 of the 685 frames. A
  ray is cast for 23.61 % of the pixels in the mean, for 49.48 % before. How the view is judged is the next section.
- **The sun's trace and accumulation are one pass** while the view accumulates. The G-buffer is read once a pixel and the light
  written once.
- **The water's search** for marked pixels, which read every pixel of the frame, is left out in a view that can show no water
  once the reflection holds its zeros: it runs in 229 of 645 timed frames. 28 frames of the demo show water.
- **The water's blur** of a reflection that is 0 everywhere is left out likewise.
- **The shadows and the AO** work on what they did. For the shadows a first try (no history for a pixel that no light reaches)
  saved 0.3 ms of 6.4 in the frames with a light and was dropped: the time is in the rays and the lights' arithmetic, not in the
  history. The AO has no still share to leave out, about 85 % of the pixels hold an AO below 1.

## The view that cannot see the sky

The map's visibility data says which leaves can be seen from a leaf. A leaf "may see the sky" when a leaf with a sky face (or a
leaf of water, glass or mist, which the data does not see through as a ray does, or one touching such a leaf) is in its
visibility set and lies in the sweep of the leaf's box toward the sun: at least as far that way as the leaf begins, and over it
on both axes across (`rm_rtsun_swept`). The view casts no sun ray when no leaf in the eye's visibility set and in the frustum
may see the sky. The answers are worked out for every leaf when the map or the sun's direction changes, not in the frames. With
no visibility data, with `r_novis` or `r_lockpvs`, with the eye outside the map, or on a map too large for the bound, every ray
is cast as before.

It rests on the visibility data being conservative, as the engine's own drawing does. Checked two ways: `tests/metal/rm_rtsun_test.c`
puts 20,000 boxes on a ray from a point of another box toward the sun, in any direction, and the rule leaves none out; and the
count branch cast every ray and printed the flag: in the 332 frames with the flag no pixel was lit. The first form of the test
asked by cluster and without the sweep, and held in 70 frames only.

## Pictures

The merged head of this card against the final head of TASK417, the same build settings, recorded on the M6:

- 31 pin scenarios, 23 frames each, at 640x480 and their own sizes: `rt-sun`, `rt-sun-half`, `rt-sun-hdr`, `rt-sun-stage1`,
  `rt-water`, `rt-water-half`, `rt-water-ss-third`, `rt-water-stage1`, `rt-water-entities`, `rt-water-entities-half`, `skywater`,
  `rt-shadows`, `rt-shadows-half`, `rt-shadows-md5`, `rt-shadows-stage1`, `rt-shadows-entities`, `rt-ao`, `rt-ao-stage1`,
  `rt-ao-entities`, `rt-all-e`, `rt-all-h`, `rt-all-metalfx2`, `iq-a`, `iq-a-half`, `iq-b`, `iq-c`, `iq-e`, `iq-h`, `iq-ref`,
  `retro`, `retro-filter`: every frame the same to the byte.
- The Enhanced look at 5120x2880 (a scenario of this card's own, not committed): the 23 frames of the pins and every one of the
  689 frames of `demo1`: the same to the byte.

So the change from frame to frame is the same too: over the 688 pairs of `demo1` the mean score is 0.037464 on both sides, and
0.002253 in the stillest tenth.

Pairs at 1:1 from the 5120x2880 frames, before on the left: the edge of the sun's shadow on the ledge outdoors, the tunnel's
mouth between outdoors and indoors, a room without sun, the water below the ledge, and the floor under a muzzle flash. No pixel
differs in any of them.

## Not done

- The margin over 60 is small.
- A sun ray by pixel and not by view (a bit for each surface that may see the sky) would save the rays of the other 353 frames'
  indoor pixels; `rm_rtsun_temporal` is now the largest step with the shadows'.
- `rm_rtao_upsample`, 2.6 ms: not looked into by experiment. It reads three G-buffer textures, four traced pixels and the light
  and writes the AO and the light for every pixel; joining it with the sun's pass would save one read and one write of the
  light. That is inferred from the code, not measured.
- The water's search still runs in about 200 frames that show no water, where a leaf of water is in the visibility set.
- `r_rt_stats` counts a pixel of the class "ray" as a ray also in a view where none is cast.
