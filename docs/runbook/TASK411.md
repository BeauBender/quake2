# TASK411: "measure speed" times the picture that it chooses

Card: #1781. "measure speed" times one light look and works out the others from the times of an M6 ([TASK374](TASK374.md)). On an M1 Max that is
21 % too fast for Enhanced at full size ([TASK401](TASK401.md)). The card's answer is a few short rounds, each of the very look that a preset would
take.

**This is the first part: the calculation and the text that keeps the times.** `src/client/menu/gfxrounds.c` and its header, with
`tests/unit/test_gfxrounds.c`. Nothing in the game calls them yet, so nothing changes for a player.

## What it decides

`GfxRounds_Next`, `GfxRounds_Look` and `GfxRounds_Change` are sums over what they are given: the output's size, `r_gpu`, the looks that the device
draws, what was timed, what is in use, and what is left of the rounds and the seconds. They have no cvar, clock or state. The looks and the M6's times
are read from `vidrules.c` (`VidRules_GfxLook`, `VidRules_GfxTime`).

- **First Enhanced at 1/2**, the look that is timed today. **Then the best Enhanced look that is expected to hold** the rate of the preset in use, of
  Quality, of Balanced and of Performance, until that one is timed. The expected time is the M6's, as many times as the timed looks around it took, on
  the line between them by the pixels drawn.
- **The preset in use has its own look timed too**, where no better one held. The card allows a lighter look only where the own one "was timed and
  was too slow", so without that round a preset from a smaller window would stay too heavy however often it is measured. It costs one more round,
  only then.
- **Ray traced comes last and once**, where the expected time fits. It needs time for two loads more, for the restarts before and after it.
- **A round begins only if 8 seconds and a load as long as the longest so far are left** of the 40. Slow loads give fewer rounds, not more
  seconds. The first load is not known before it is over, so whoever plays the rounds has to stop them at 40.
- **A preset gets what was timed and held.** The row of a measured chip counts as well for a look that was not timed, but only while the times of
  this device do not speak against it. A guess never counts. The last look has no ray tracing and is the answer where nothing else is.
- **HDR.** Quality's round is timed with HDR where the display shows it. Held with HDR is held without; too slow without is too slow with. A time
  without HDR counts for Quality with HDR only where it is within half of what the rate allows: how long HDR takes was measured on an M6 alone, and
  is at most a quarter of an Enhanced frame by its table. So a look that holds 60 is not refused to Quality when the player stops after one round.
- **No margin for noise**, as TASK374 decided for the fit. A reading that is 5 % too fast can give a preset that is 5 % too slow.

## What is kept

One cvar as before, `vid_gpu_speed`, with another mark:

`v3 3456x2234 effects:0.5=12.285,effects:1:hdr=31.500 7 Apple M1 Max`

The size of the output, each timed look in the words of `vid_preset_saved` with its time in ms, and `r_gpu`. The times are what was read, not a share
of the M6's, so a new number in the table does not make them wrong. At another size of the output they are taken to follow the pixels, which was within
5 % on the M6.

- **An older value, `0.656000 v2 7 Apple M1 Max`, is still read** by the function that reads it today (`VidRules_GfxSpeedKept`), and counts until the
  next measurement.
- **The version before this one reads the new text as no speed**: its number has to come first. It goes by the row of the chip or the guess, as on a
  device that was never measured, and writes its own text at its next measurement. A second cvar for the new times would have kept the speed for it, at
  the price of two saved values that can contradict each other.
- **A broken text, or another GPU's, is none.** A look that is not in the table is left out.
- **A measurement that was stopped keeps the earlier times** of the looks that it did not come to, at the same size of the output (`GfxRounds_Keep`).
  Without that, one round after a full measurement would take looks away.

## What was tried

`make test` on this branch, without a GPU, with the rates of the M6, the M1 Max, the iPad Pro (M4) and the iPhone 15 Pro Max
([TASK374](TASK374.md), [TASK401](TASK401.md), [TASK404](TASK404.md)):

| What | Held by |
| --- | --- |
| Four devices, with their row and as chips nobody measured, HDR on and off, each preset and each look in use, stopped after each round: no preset too heavy | `gfxrounds_nothing_too_heavy_wherever_it_is_stopped` |
| Without HDR, a row or a preset in use: 2, 2, 4 and 2 rounds, under 20 seconds with a guessed second for each load | `gfxrounds_the_four_devices_get_what_their_times_say` |
| 61 widths, the times of the M1 Max and of the iPad: none too heavy; at most one and two of 183 lighter than could be | `gfxrounds_no_width_gives_a_too_heavy_picture` |
| Loads of 0.1 to 32 seconds, the same in each round: 1 to 4 rounds, 40 seconds at most | `gfxrounds_the_limits_hold_with_slow_loads` |
| Each round 5 % too fast or too slow, in every order | `gfxrounds_a_reading_may_be_off_by_five_percent` |
| Any of five looks that cannot be timed | `gfxrounds_a_look_that_cannot_be_timed_is_passed_over` |
| Broken texts, and a good one with each character changed to each other one | `gfxrounds_a_broken_text_is_none` |

## Limits

- **HDR's time on the other three devices is worked out**, as the share that it added on the M6. So is that of the Ray traced looks that nobody timed.
- **The iPhone's times are those of a cool phone.** After twenty minutes it takes 1.7 times as long ([TASK404](TASK404.md)). Today a speed that was
  measured on an A17 Pro counts for no more than its row. Whoever calls this has to keep that until the card on warm phones is done, or Quality
  there gets Enhanced at 1/2.
- **Whether 180 counted frames give what 300 give was not measured.** It needs a Mac that traces rays, and no log with the time of each frame was on the
  machine that this was written on.

## What is left

The rounds themselves: `optimize speed` plays them, the settings are switched between them and come back, the page and the manual say what happens.
