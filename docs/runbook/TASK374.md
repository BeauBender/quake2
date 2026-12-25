# TASK374: a graphics preset is a target frame rate

Card: #1612, part 1. The owner's rule of 2026-12-24: for a given GPU, Quality
aims at the highest fidelity with at least 30 frames a second, Balanced at the
highest with 60, Performance at the highest with 120. Before it a preset was
one fixed column of values ([TASK354](TASK354.md)). Part 2, a short
measurement on the device, is not built.

## What was built

All of it is in `src/client/menu/vidrules.c`, pure, but for the menu's calls.

- `gfx_looks`: the looks, the best first, each with the time expected of a
  frame. `gfx_rows`: the cvars a preset sets, with the values that every look
  shares. `gfx_speeds`: the speed of a GPU as a share of the M6's.
- `VidRules_GfxFit`: preset, speed, output size and capabilities in, look
  out: the first of the list that the device can run and whose time is within
  1000 / target ms. The last look is the answer when none is. Times only grow
  with the pixels and shrink with the speed, so more pixels, a slower GPU or a
  higher target never give a better look.
- `r_gpu`: the renderer says the highest Apple family and the device's name,
  as it says `r_metalfx_modes`: written at start, put back when changed, and
  not a server's to write.

## The list of looks

| Look | ms at 5120x2880 on the M6 | Source |
| --- | --- | --- |
| Ray traced, full size, no scaler | 400 | 2.5 fps, with the temporal scaler on |
| Ray traced, 3/4 | 227.3 | 4.4 fps |
| Ray traced, 2/3 | 181.8 | 5.5 fps at 0.67 |
| Ray traced, 1/2 | 104.2 | 9.6 fps |
| Enhanced, full size, no scaler | 39.4 | **not measured** |
| Enhanced, 3/4 | 25.4 | **not measured** |
| Enhanced, 2/3 | 21.7 | 46 fps at 0.67 |
| Enhanced, 1/2 | 15.4 | 65 fps |
| Stock, full size, no scaler | 0.48 | 2085 fps, before upscaled textures and MD5 models |

Source: the card's comment of 2026-12-24. One Apple M6, 5120x2880, full
screen, Game Mode on, quiet, without `MTL_GPU_TIME`, `demo1.dm2`, the median
of three runs, commit eb4b281e5. They are averages over the demo: a heavy
scene is slower.

The two times that are not measured are on the line through the two rates
beside them (1/2 and 0.67), by the pixels drawn. That is the cautious side:
the step from 0.34 (109 fps) to 1/2 costs more for each pixel than the one
from 1/2 to 0.67, so the real curve bends down. At full size there is no
scaler's pass either, which the line does not take off.

**Another output size.** The part of a look's time that the same line leaves
at no pixels (7.4 ms Enhanced, 6.6 Ray traced) stays; the rest goes with the
number of pixels. No other size has been measured. Some of the 7.4 ms is the
scaler's pass, which a smaller output makes shorter, so a small output is
probably faster than expected here.

**Another GPU.** None but the M6 has been measured. The starts are guesses,
marked so in the table: a third of the M6's speed from Apple family 9 on, and
4/27 of it below. The step between the two is the one that the renderer's own
default size already makes (`rm_fx_default_rows`: 1080 lines from family 9 on,
720 below, so 2.25 times the pixels). The M6 is known by its whole name:
a family is the features a GPU has (`supportsFamily:`), not how fast it is.

## What the presets give

| GPU, output | Performance | Balanced | Quality |
| --- | --- | --- | --- |
| M6, 5120x2880 | Stock, full | Enhanced, 1/2 | Enhanced, 3/4 |
| M6, 2560x1440 | Stock, full | Enhanced, full | Ray traced, 1/2 |
| not measured, family 9 on, 5120x2880 | Stock, full | Stock, full | Stock, full |
| not measured, family 9 on, 2560x1440 | Stock, full | Stock, full | Enhanced, 2/3 |
| not measured, below family 9 | Stock, full | Stock, full | Stock, full |

`vidrules_gfx_fits_the_measured_gpu` holds these.

## Decisions, the owner's to change

- **No look is drawn below 1/2 of the width.** At 1/3, one drawn pixel in nine,
  the scaler makes up most of the picture, and thin things (rails, text on
  walls, far monsters) are what it loses first, while Stock at full size has
  them sharp. So below 1/2 Ray traced is not better than Enhanced at full
  size, nor Enhanced better than Stock at full size. This is a judgement: no
  frames were compared for it. What it costs on the M6 at 5120x2880: nothing
  for the three targets but the choice of Enhanced at 1/3 (109 fps at 0.34,
  short of 120).
- **Ray traced at 1/2 is over Enhanced at full size.** The order of the
  presentations is the owner's; that it holds down to 1/2 is part of the same
  judgement.
- **The sizes are the menu's own** (1/2, 2/3, 3/4, full), so a preset's size
  has a name on the MetalFX scale item. By the numbers 5/6 would hold 30 on
  the M6 too (29.6 ms); a rate that is not measured was not worth a size of
  its own.
- **No headroom.** A look is taken when its average is within the target.
  Balanced on the M6 has 65 for 60.
- **No scaled Stock look.** On the M6 the scaler's pass costs more than the
  whole stock frame (135 fps at 1/2, 2085 at full size).
- **Upscaled textures, MD5 models and anisotropy 16 are on in all three:**
  135.5 frames a second with the first two against 135.1 without, and
  TASK354's figures for the third. Where the files are missing the stock ones
  are drawn.
- **Without the temporal scaler** Enhanced below full size uses the spatial
  one, with the temporal one's time: for Stock at 1/2 the spatial one was the
  faster (461 fps against 135). Before this Balanced and Quality were Stock
  there.

## The menu

The first word of `vid_preset_saved` has the look that was chosen
(`preset=1:1:0.5`: the preset, `r_presentation`, `r_metalfx_scale`). The item
compares the cvars with that look, so a new window size does not make the
preset Custom. When another look would fit now, the line says "pick it again
to fit", and the item moved away and back counts as a choice. The word has
values, not a place in the list, so a changed list does not give it another
meaning; a look that is no longer there reads as none. The word of an older
build, `preset=1`, still names the preset; an older build finds the player's
values in a new save, and only does not know the preset.

Two presets can be the same look (every one without ray tracing). The word
tells them apart; without a save the first that fits is shown.

**A limit.** A video mode chosen in the same "apply" is not counted: the look
is for the frame as it is when the preset is written. The line says so
afterwards.

## Checks

`tests/unit/test_vidrules.c` (`vidrules_gfx_*`): the order of the list, the
fit over every look, preset, scaler mask, with and without ray tracing, 14
speeds and 11 sizes, the documented tables, the save's word.
`tests/unit/test_gfx_saved.c`: `gfxleave_a_preset_stays_when_the_size_changes`
and `gfxleave_reads_the_save_of_an_older_build`, and the tests of TASK354 to
TASK368 with the new looks. `tests/menu/videomenu_test.c`: the page.

`mir_cap` in `tests/check-ref-metal.sh` (the menu's copies of renderer rules)
goes from 27 to 29: `VidRules_GfxTime` and `VidRules_GfxFit` take a float, the
speed of the GPU from the menu's own table. They read no cvar of the
renderer's and copy no rule of it, so both are exempt with that reason.

## Not measured

No rate was taken for this change. `scripts/bench/presets.sh --take-screen
HEAD` times the four looks that matter on the M6 at 5120x2880 and the stock
look with nothing on: `performance`, `balanced`, `quality`, `enhanced-1` and
`stock`. Its first run confirms or corrects the two times that are not
measured. Nothing times 2560x1440 or another GPU yet, and nobody has looked at
the frames.

## What part 2 finds ready

`GfxSpeed` in `videomenu.c` is the one place that says how fast the GPU is. A
speed that was measured goes in there (the expected time of a look over the
time it took, `VidRules_GfxTime` at speed 1), and the fit, the item's line and
the save follow. It has to be kept in a cvar of its own, which a server may
not write.
