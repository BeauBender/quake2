# TASK412: a preset still holds its rate on an iPhone that has become warm

Card: #1782. "measure speed" takes seconds, so it sees a cool phone. An iPhone 15 Pro Max drew Enhanced at 1/2 at 58.9 frames a second when it was
cool, at 42.7 after three minutes and at 35.1 after twenty; an iPad Pro with M4 had 104.2, and 103.9 after ten minutes ([TASK404](TASK404.md)).

## What was decided

- **Each time that was read on a chip whose name starts with `Apple A` counts 1.7 times**, for the owner decided so on 2026-12-30. On every other chip
  it counts as it is. `VIDGFX_WARM` in `src/client/menu/header/vidrules.h` is the number, 58.9 / 35.1 = 1.68 rounded up, and `VidRules_GfxWarm` the
  one rule that says whose times it is for.
- **It is used where a time decides**, in `Later` of `src/client/menu/gfxrounds.c`: the look that is timed next, the look of each preset and the change of
  the preset in use. A time of Ray traced counts 1.17 times for another reason ([TASK411](TASK411.md)), so on a phone 1.989 times.
- **What is saved is what was read.** A better number later needs no new measurement.
- **It is not put on the A17 Pro's row** in the table of speeds (`gfx_speeds`): its 0.099 is that of a warm phone.
- **A guess is divided by it**, in `VidRules_GfxSpeed`, and is still marked as a guess. A chip of the A series that has no row counts as 0.196 of an
  M6 from family 9 on, and not as a third, and as 0.087 below it, and not as 0.148. By that it has Stock in each preset, at any size of the frame:
  the least that a look with ray tracing takes is 33.7 ms, and Quality has 33.3.
- **The console says it**, once for each measurement that timed something, on such a chip alone: "each of these times counts 1.7 times for the presets,
  for a device with this chip may become warm and slower". It stands under the times as they were read, and over the line that says that a look is too slow.
- **The exception for the A17 Pro is gone**, by which no look counted as faster than its row, however fast it was read.
- **Who measures with a warm phone gets a lighter picture than needed.** That is the safe side, and the manual says to measure while it is cool.
  The times of the cool phone that such a measurement does not take again count longer by as much as the phone is slower now
  ([below](#measured-cool-and-again-warm)).

## The iPhone 15 Pro Max

Worked out with the sums of the code at 2442x1230, from the three times above; no preset was run on the phone. Times are ms a frame of Enhanced at 1/2.
Quality has 33.3, and Balanced 16.7. In brackets: with HDR, by the share that it added on an M6.

| "measure speed" ran | Read | Counted before | Counts now | Performance, Balanced | Quality with HDR | Quality without HDR |
| --- | --- | --- | --- | --- | --- | --- |
| never | | 31.7 (39.5) | 31.7 (39.5) | Stock, as before | Stock, as before | Stock, as before |
| cool | 17.0 | 31.7 (39.5) | 28.9 (36.0) | Stock, as before | Stock, as before | Enhanced at 1/2, as before |
| after 3 minutes | 23.4 | 31.7 (39.5) | 39.8 (49.6) | Stock, as before | Stock, as before | Stock, was Enhanced at 1/2 |
| after 20 minutes | 28.5 | 31.7 (39.5) | 48.4 (60.4) | Stock, as before | Stock, as before | Stock, was Enhanced at 1/2 |

- **On this phone nothing changes for a player**, for its display shows HDR.
- **Lighter** is Quality without HDR, where the phone was measured warm.
- **Nothing gets better on it.** A cool time counts 9 % less than before, which would give Quality with HDR Enhanced at 1/2 up to 2.78 million pixels and
  not 2.53. This phone has 3.00, and the smaller iPhone 15 Pro 2.46.
- **The difference is on the other phones.** Their times counted as they were read. With the cool times of this phone, Quality with HDR was Enhanced at 1/2
  on them and is Stock now.

## Measured cool, and again warm

A measurement of the cool phone went to its end, and a second one, on the phone that takes 1.68 times as long, is stopped after its first round.
Then the saved times are the new one, of Enhanced at 1/2, and those of the cool phone, each 1.68 times as long as it was read
([TASK411](TASK411.md#what-is-kept)). They count 1.7 times on top of that. By calculation, with the times of four devices as those of a phone that nobody
measured, HDR on and off, three presets and 61 widths (`gfxrounds_a_phone_measured_cool_and_then_warm`):

| 1464 picks | How many |
| --- | --- |
| Too heavy for the warm phone | 0 |
| Stopped after the first round, the same look as at the end of the warm measurement | 1351, the others lighter |
| The same, if the times of the cool phone were dropped, as they were before | 1182 |
| Cool again, and measured to the end: the look that the first measurement gave | 1464 |
| Cool again, and stopped after the first round: the same | 1122 |

So a player gets about the picture that a whole measurement of the warm phone gives, which is lighter than needed. It stays so until those looks are timed again:
the way back is to measure to the end while the phone is cool.

## A phone that nobody measured

At 2442x1230 again, by the guess, as long as "measure speed" has not run. The times are those of Enhanced at 1/2, as above. By a guess Quality has the
time of HDR in it on every display.

| Chip | Counted before | Counts now | Performance, Balanced | Quality |
| --- | --- | --- | --- | --- |
| `Apple A`, family 9 on, but not the A17 Pro | 27.1 (29.4) | 46.1 (50.0) | Stock, as before | Stock, was Enhanced at 2/3 |
| `Apple A`, below family 9 | 60.9 (66.2) | 103.6 (112.5) | Stock, as before | Stock, as before |

A preset in use keeps its look, and its line says "aims at 30 fps; tap name to fit again". "measure speed" times Enhanced at 1/2 first in any case, and
a phone on which 1.7 times what it read holds the rate gets it then.

## A speed that an older version saved

One number, `0.185000 v2 9 Apple A17 Pro GPU`, which counts until the next measurement. It was read on a cool phone too, so on a chip of the A series it
counts as 1.7 times slower.

- On an A17 Pro it counted as 0.099 at most. Now 0.185 counts as 0.109, and the three presets of the iPhone 15 Pro Max are Stock as before.
- On another phone the presets get lighter: 0.5 counts as 0.294, and Balanced at 2560x1440 is Enhanced at 1/2 and no more at full size.
- Nothing changes by itself. The preset in use keeps its look, and its line says "aims at 60 fps; tap name to fit again" where another one fits now.

## What the line of a preset says

It names the rate that the preset aims at, the preset that has the same picture, and whether the speed was measured or guessed. It names no rate that was
read. The look behind it is the one that holds with the factor: where 15 ms were read for Enhanced at 1/2, a phone's line of Balanced is "60 fps, as
Performance", and another device's "60 fps, as Quality".

## Tests

| What | Test |
| --- | --- |
| Which names count: `Apple A17 Pro GPU`, other A chips, `Apple A` alone; not `Apple M4 GPU`, `Apple M6`, an empty one, or one with `Apple A` later in it. The A17 Pro's row is not touched; an older version's number is | `vidrules_gfx_a_phones_chip_counts_as_warm` |
| The guess for four A chips, two of them below family 9, at eleven sizes from 1x1 on; other chips, and those with a row, keep their speed | `vidrules_gfx_a_phones_guess_counts_as_warm`, `vidrules_gfx_other_gpus_keep_their_looks` |
| Both tables' sizes and looks by the row and by the guess | `vidrules_gfx_fits_the_measured_gpu` |
| For each preset the longest time that holds and a thousandth of a ms more, on three A chips and five others, at two sizes, for the preset in use too | `gfxrounds_a_phones_time_counts_as_that_of_a_warm_one` |
| With Ray traced, with HDR that was not timed, with the A17 Pro's row alone, and with a guess | `gfxrounds_a_phones_factor_and_the_other_rules` |
| The first table, where the phone was measured | `gfxrounds_the_iphone_measured_cool_and_warm` |
| The times of four devices as those of a cool phone, stopped after each round: no preset too heavy for the warm one | `gfxrounds_nothing_too_heavy_wherever_it_is_stopped` |
| A phone measured cool, then warm and stopped, then cool again | `gfxrounds_a_phone_measured_cool_and_then_warm` |
| `optimize speed` on one device under two names: other looks are timed, the preset in use changes, the saved times are those that were read, and the console says once what they count, after a stop too | `optimize_speed_a_phones_times_count_as_warm` |
| The menu: the looks, the lines, an older version's number, and the guess | `gfxtimed_a_phones_times_count_as_warm` |

## Limits

- **One phone, one look, one run.** Whether another phone, another look or a hotter room gives 1.7 is not known.
- **The display may have held the 58.9.** Display sync was on, and Enhanced at 0.34 of the width, which draws less than half as much, had 60.0. If so, the
  cool time is shorter than 17.0 ms, and 1.7 is too small.
- **The name says nothing of the cooling.** An iPad mini, a plain iPad, an Apple TV or any other device with an A chip counts as a phone. None was timed.
- **By the guess a phone gets less than the one that was timed.** An iPhone 15 Pro has Enhanced at 1/2 in Quality by its row, and a phone with a newer
  chip has Stock until "measure speed" has run on it: a guess takes a larger part of the time not to shrink with the frame ([TASK374](TASK374.md)).

## What is left

Two runs on devices, for which #1762 is the ticket: an iPhone, and an iPad with an M chip. Each takes about 40 minutes, and a person for about five of them:

1. Leave the device unused and off the charger for 15 minutes. Start the game, and select Video, "measure speed" twice.
2. On "ray tracing..." choose "effects", on "MetalFX..." the scaler "temporal" and the 3D resolution 1/2. Leave the menu and let the game run for 20 minutes.
3. Select "measure speed" twice again, at once.
4. The log has a line `optimize speed: round 1, effects:0.5` for each of the two. The second time over the first is the factor of that device.
