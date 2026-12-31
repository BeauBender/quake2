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
- **It is not put on a speed of the table** (`gfx_speeds`). The A17 Pro's 0.099 is that of a warm phone, and a chip that nobody measured keeps its guess.
  So a phone that was never measured has the presets that it had.
- **The exception for the A17 Pro is gone**, by which no look counted as faster than its row, however fast it was read.
- **Who measures with a warm phone gets a lighter picture than needed.** That is the safe side, and the manual says to measure while it is cool.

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
- **Nothing gets better on it.** A cool time counts 9 % less than before, which would give Quality with HDR Enhanced at 1/2 up to 2.79 million pixels and
  not 2.53. This phone has 3.00, and the smaller iPhone 15 Pro 2.46.
- **The difference is on the other phones.** Their times counted as they were read. With the cool times of this phone, Quality with HDR was Enhanced at 1/2
  on them and is Stock now.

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
| Which names count: `Apple A17 Pro GPU`, other A chips, `Apple A` alone; not `Apple M4 GPU`, `Apple M6`, an empty one, or one with `Apple A` later in it. The table's speeds and the guesses are not touched; an older version's number is | `vidrules_gfx_a_phones_chip_counts_as_warm` |
| For each preset the longest time that holds and a thousandth of a ms more, on three A chips and five others, at two sizes, for the preset in use too | `gfxrounds_a_phones_time_counts_as_that_of_a_warm_one` |
| With Ray traced, with HDR that was not timed, with the A17 Pro's row alone, and with a guess | `gfxrounds_a_phones_factor_and_the_other_rules` |
| The table above | `gfxrounds_the_iphone_measured_cool_and_warm` |
| The times of four devices as those of a cool phone, stopped after each round: no preset too heavy for the warm one | `gfxrounds_nothing_too_heavy_wherever_it_is_stopped` |
| `optimize speed` on one device under two names: other looks are timed, the preset in use changes, the saved times are those that were read | `optimize_speed_a_phones_times_count_as_warm` |
| The menu: the looks, the lines, and an older version's number | `gfxtimed_a_phones_times_count_as_warm` |

## Limits

- **One phone, one look, one run.** Whether another phone, another look or a hotter room gives 1.7 is not known.
- **The display may have held the 58.9.** Display sync was on, and Enhanced at 0.34 of the width, which draws less than half as much, had 60.0. If so, the
  cool time is shorter than 17.0 ms, and 1.7 is too small.
- **The name says nothing of the cooling.** An iPad mini, another iPad or any other device with an A chip counts as a phone. None was timed.
- **A phone that was never measured goes by the guess**, which knows no heat: at 2442x1230 Quality is Enhanced at 2/3 there, as before.

## What is left

Two runs on devices, for which #1762 is the ticket: an iPhone, and an iPad with an M chip. Each takes about 40 minutes, and a person for about five of them:

1. Leave the device unused and off the charger for 15 minutes. Start the game, and select Video, "measure speed" twice.
2. On "ray tracing..." choose "effects", on "MetalFX..." the scaler "temporal" and the 3D resolution 1/2. Leave the menu and let the game run for 20 minutes.
3. Select "measure speed" twice again, at once.
4. The log has a line `optimize speed: round 1, effects:0.5` for each of the two. The second time over the first is the factor of that device.
