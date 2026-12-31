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

| look, frames a second, median of three runs | before | after |
| --- | --- | --- |
| Enhanced (`r_presentation 1`, no scaler) | 33.7 | 44.8 |
| Balanced | 67.4 | 77.8 |
| Quality | 39.2 | 47.0 |

Measured on the M6 in a quiet window, full screen, with `bench.sh baseline put`. Both tables are of local builds that never land:
`d0c55461e` before, `267fcd444` after, each with the timing of the steps and relaxed shader math merged in, and the second
without the history of the next section, which came later. The table of the steps is one run each. They show what the change
gives. They are no measurement of this card's own head, which has safe shader math and that history.

`bench.sh drift` compares a commit with its own stored runs, so it says whether the machine still gives what a baseline says;
two commits are compared with `bench.sh compare`. No drift run was made for the tables above.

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
committed pins only `iq-e` and `iq-h` take the new path. The commits after `ab644d609` change no arithmetic of a picture: the
guard of `mtl_rtup_hist` is written as a test of the bits and gives the same answer for every value.

The frame-to-frame change over the 688 pairs of `demo1` at 640x480 was 0.03746 in the mean at `ab644d609` for 0.03752 before, and
0.00225 for 0.00230 in the stillest tenth. That is a mean over the whole demo; the frames after a turn have no measure of their
own.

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
