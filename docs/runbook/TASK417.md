# TASK417: Enhanced at full size, the AO below scale 1 at its traced size

Card: TASK417 (#1791). What followed: TASK420 (#1794).

## What changed

The Enhanced look traces the ambient occlusion at half the size of the view (`r_rt_ao_scale 0.5`). Until this card the traced
picture was brought up to the view's size first, and the accumulation over the frames and the denoiser ran there, on four times
the pixels. Now both run at the traced size, and the upsample comes last. At scale 1 nothing changed.

| step, `demo1` at 5120x2880, ms a frame | before | after |
| --- | --- | --- |
| `rm_rtao_trace_lo` | 1.93 | 1.92 |
| `rm_rtao_temporal` | 1.94 | 0.55 |
| `rm_rtao_denoise`, then `rm_rtao_denoise_lo` | 7.07 | 0.99 |
| `rm_rtao_upsample` | 2.54 | 2.59 |
| all steps | 30.03 | 22.70 |

The upsample itself is as it was. What `r_rt_stats` counts changed with the order of the steps: below scale 1 the pixels that
`rejected N of M` speaks of are the traced ones, a quarter of the view's at 0.5, and the darkened pixels and the fallbacks are
counted on the accumulated AO (`doc/040_cvarlist.md`). `rmb_rtao_denoises`, which the line about the render stage asks, answers
for the denoiser of the size that the view traces at.

| look, frames a second, median of three quiet runs | before (`1100c4945`) | after (`fe75f20a0`) |
| --- | --- | --- |
| Enhanced (`r_presentation 1`, no scaler) | 33.7 | 44.3 |
| Balanced | 65.9 | 75.2 |
| Quality | 39.3 | 46.6 |

Measured on the M6 on 2026-12-31, full screen, with `bench.sh baseline put` and compared with `bench.sh compare`. `before` is the
head of FIX571, on which this card stands, and `after` is that head with this card merged: both have the relaxed shader math, and
`after` has the history of the next section. 44.3 frames a second are 22.6 ms a frame. `bench.sh drift` at `1100c4945` after the
runs of both said `inside` for Balanced (67.8, limits 62.5 to 70.8) and Quality (39.1, limits 37.2 to 41.3), so the machine had
not changed between them; the values after the card are above those limits.

The table of the steps is from earlier local builds, one run each: `d0c55461e` before and `267fcd444` after, the second without
that history.

## The history at the traced size

The first version took a traced pixel's history from the nearest traced pixel, as the render size does. The pin `iq-h` at 640x480
showed what that costs: in frame 7 a lit panel in a recess of the wall was darker, 70.4 for 78.8 in the mean of its pixels, and
1.01 % of the picture's pixels differed by more than 8 levels from the build before the card, for 0.5 % allowed. With
`r_rt_denoiser 0`, which runs no accumulation, the two builds agree to 0.007 %.

Two things come together at the traced size:

- The nearest traced pixel is up to half a traced pixel from the point that the motion names, and in a steady slow move it is off
  the same way in every frame. The history then stands behind the picture. `tests/metal/rm_rtup_test.c` shows it on an edge that
  moves 0.3 traced pixels a frame: after 60 frames the accumulated edge is 2.74 traced pixels behind. At the render size the
  same lag is half as long in the picture.
- The accumulation tells two surfaces apart by their material and their distance from the eye. The side of a recess a few units
  deep has the wall's material and nearly its distance.

So the panel, three and a half traced pixels wide, took the AO of the recess about it. The repair: the history's AO is taken
between the four traced pixels about the point, by their weights, of those that hold the same surface (`mtl_rtup_hist`), and the
history keeps the surface in the place of the material, the material's id with the stored normal at 5 bits a part
(`mtl_rtup_surface`). A point on a traced pixel's centre reads that pixel alone, so a view that stands still is as before. The
edge of the test is then 0.04 traced pixels behind.

| `iq-h`, 640x480, frame 7, against the build before the card | pixels over 8 levels | score |
| --- | --- | --- |
| nearest traced pixel | 1.01 % | 0.0032 |
| the surface kept, nearest traced pixel | 0.65 % | 0.0030 |
| the surface kept, between four traced pixels | 0.29 % | 0.0021 |

The worst frame of `iq-e` went from 0.50 % to 0.21 %. Two other tries changed nothing on the panel and are not in the tree: the
filter's taps weighted as the render size's filter weighted them through the upsample (1.07 %), and more room for the distance on
a slanted surface (1.02 %).

It costs three more reads of the history for a traced pixel that moves: `rm_rtao_temporal` 0.78 ms for 0.55 ms at 5120x2880, and
60.9 frames a second for 61.3 on top of TASK420 (three runs each).

## Pictures

Against a build before the card (main with relaxed shader math), `pins.sh`'s own measure, 23 frames each, limits 0.02 for the
score and 0.005 for the share of pixels over 8 levels ("bad"):

| pin | the card's build | worst score | worst bad |
| --- | --- | --- | --- |
| `rt-ao`, `rt-all-e` (scale 0.5, no accumulation) | `ab644d609` | 0.000003 | 0.000013 |
| `iq-a` (scale 1, with accumulation) | `ab644d609` | 0.000138 | 0.000010 |
| `iq-e` (scale 0.5, with accumulation) | `ab644d609` | 0.001838 | 0.002122 |
| `iq-h` (scale 0.5, with accumulation) | `ab644d609` | 0.002103 | 0.002936 |
| Enhanced at 5120x2880 (a scenario of this card's own, not committed) | `ab644d609` | 0.001651 | 0.000902 |

`rt-ao`, `rt-all-e` and `iq-a` are within the limits (worst bad 0.000013): the new path runs only with accumulation and below
scale 1, and with relaxed shader math on both sides, at `abb775e57`, the three showed no difference in any frame. Of the
committed pins only `iq-e` and `iq-h` take the new path. The card's own commits after `ab644d609` change no arithmetic of a picture: the
guard of `mtl_rtup_hist` is written as a test of the bits and gives the same answer for every value.

Eight more pins have the AO on and were not compared: `iq-a-half`, `iq-b`, `iq-c`, `iq-ref`, `rt-all-h`, `rt-all-metalfx2`,
`rt-ao-entities` and `rt-ao-stage1`. Each sets scale 1 or `r_rt_temporal 0`, so none takes the new path.

Of the 689 frames of `demo1` in Enhanced at 640x480, five have more than 0.005 of their pixels over 8 levels from the build before:
614 to 616, 623 and 624, the worst 0.0257 in frame 615. The worst score is 0.0022. By eye no difference was seen in frame 615.

The frame-to-frame change (the mean difference of a frame and the next) over `demo1` at 640x480, at `a45546acf` against the build
before the card:

| pairs of frames | pairs | before | after |
| --- | --- | --- | --- |
| the whole demo | 688 | 0.03752 | 0.03746 |
| the stillest tenth | 69 | 0.00239 | 0.00235 |
| the frames after a fast turn | 294 | 0.03461 | 0.03455 |

A fast turn is a run of pairs in the fifth of the demo that changes most; the frames after it are the up to eight pairs that
follow, for 71 turns. Both are taken from the build before, so the two columns are of the same places.

## What holds it

- `tests/metal/rm_rtup_test.c` and `tests/metal/rm_rtdenoise_test.c` run the headers' rules, and `tests/check-ref-metal.sh` eight
  mutants of `mtl_rtup_hist`, `mtl_rtup_hist_w` and `mtl_rtup_surface` that the first must refuse.
- The host tests cannot see a kernel. The check pins as text the material's mask in `rm_rtao_denoise_lo`, and the four taps and
  their three tests in `rm_rtao_hist_lo`, and lists the calls between the kernels and the helpers. Before the review a denoiser
  that never ran below scale 1, and a history taken across two surfaces of one material, passed every check but the pictures.
- The denoiser's outputs are held by kernel, name and index: a history bound at an output's name passed before.

## Not done

The sun's and the dynamic lights' shadows below scale 1 take their history from the nearest traced pixel still
(`rm_rtsun_temporal_lo`, `rm_rts_temporal_lo`); nobody looked whether they show the same lag. The denoiser at the traced size
reaches one traced pixel; a wider reach was not tried.
