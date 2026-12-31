# TASK411: "measure speed" times the picture that it chooses

Card: #1781. "measure speed" times one light look and works out the others from the times of an M6 ([TASK374](TASK374.md)). On an M1 Max that is
21 % too fast for Enhanced at full size ([TASK401](TASK401.md)). The card's answer is a few short rounds, each of the very look that a preset would
take.

Two files hold it. `src/client/menu/gfxrounds.c` is the calculation and the text that keeps the times. `src/client/menu/optimize.c` plays the
rounds, lends the settings and gives them back. The menu (`videomenu.c`) shows the result, and changes the preset in use when it is told to.

## What is timed next

`GfxRounds_Next`, `GfxRounds_Look` and `GfxRounds_Change` are sums over what they are given: the output's size, `r_gpu`, the looks that the device
draws, what was timed, what is in use, and what is left of the rounds and the seconds. They have no cvar, clock or state. The looks and the M6's times
are read from `vidrules.c` (`VidRules_GfxLook`, `VidRules_GfxTime`).

- **First Enhanced at 1/2**, the one look that was timed before. **Then the best Enhanced look that is expected to hold** the rate of the preset in use, of
  Quality, of Balanced and of Performance, until that one is timed. The expected time is the M6's, as many times as the timed looks around it took, on
  the line between them by the pixels drawn.
- **The preset in use has its own look timed too**, where no better one held. The card allows a lighter look only where the own one "was timed and
  was too slow", so without that round a preset from a smaller window would stay too heavy however often it is measured. It costs one more round,
  only then.
- **Ray traced comes last and once**, where the expected time fits. It needs time for two loads more, for the restarts before and after it.
- **A round begins only if 8 seconds and a load as long as the longest so far are left** of the 40. Slow loads give fewer rounds, not more
  seconds. The first load is not known before it is over, so `optimize.c` stops at 40 by the clock.
- **A preset gets what was timed and held.** The row of a measured chip counts as well for a look that was not timed, but only while the times of
  this device do not speak against it. A guess never counts. The last look has no ray tracing and is the answer where nothing else is.
- **HDR.** Quality's round is timed with HDR where the display shows it. Held with HDR is held without; too slow without is too slow with. A time
  without HDR counts for Quality with HDR only where it is within half of what the rate allows: how long HDR takes was measured on an M6 alone, and
  is at most a quarter of an Enhanced frame by its table. So a look that holds 60 is not refused to Quality when the player stops after one round.
- **No margin for noise**, as TASK374 decided for the fit. A reading that is 5 % too fast can give a preset that is 5 % too slow.

## The rounds

- **A round is one play of the demo in one look**: 60 frames or 2 seconds that are not timed, for the level's files are read then, and 180 that are.
  It ends after 8 seconds all the same.
- **A slow device.** A round with fewer than 20 timed frames counts only where the GPU's time for one of them is over the 33 ms of Quality, the slowest
  preset: that look is too slow. Else it was not timed. A round with no reading at all counts for nothing, not even as "too slow".
- **The way back is counted in.** A light other than the player's needs a restart of the renderer at the end, and a demo loop loads its level again.
  The time that these took is kept free of the 40 seconds. A load or a frame that is on cannot be cut, so the end can come later by one frame, or
  by a first load that alone is longer than what is left.
- **The settings are lent once and stay lent until the end.** Between two rounds only what differs goes back and is lent anew, in one go. So
  `config.cfg` has the player's own at every moment, and one that they change meanwhile waits for the end.
- **What ends a round ends the measurement**, but for its own end: Escape, a disconnect, another level, a `vid_restart` that somebody typed, a server's
  or the demo's text over a lent setting, a game that was begun between two rounds. The rounds before it count. The round that was on counts
  too when it was the demo, a level or the clock that ended it and it has enough frames; stopped by the player it does not.

## What changes at the end

- **The preset in use, and nothing else.** A better look only where it was timed and holds; a lighter one only where its own was timed and too slow. "In
  use" means that the player chose it: settings of their own that happen to be a preset's are not touched. Nor is one at a size of the frame that a
  server set, for that size is not the player's.
- **A preset that the player picks while it measures** is the one in use from then on.
- **"go back to" brings the look from before back**, once. It is kept in memory only, with the values as they were, so there is no new saved setting. The
  next press goes on to the player's own settings from before the preset. It is forgotten once another preset is picked, or the same one again.
- **When the program ends in the middle**, the rounds that are over are saved and the preset stays as it is. Nobody would see it change. Its line says
  "Enter fits it again" at the next start.
- **In a line of a server's or a demo's nothing is saved.** Such a line would choose the moment, and own what is written.

## What the player reads

| When | The line |
| --- | --- |
| before | `speed guessed; up to 40 s, Esc stops`, or `measured; again: up to 40 s, Esc stops`; on a touch screen `a tap stops` |
| after the first select | `plays a demo, up to 40 s: select again`, or `ENDS the game, up to 40 s: select again` |
| in a round | `measuring, round 2 of 4 at most`, and under it `Esc keeps what is done`; on a touch screen `a tap keeps what is done` |
| after it | `measured; Quality looks better now`, `measured; Quality is lighter now`, or `3 looks timed; nothing changed` |
| after a stop | `stopped; Quality is lighter now`, or `stopped; what was timed counts` |
| no round had a result | `no result, nothing changed; try again` |
| "go back to", after a change | `its look from before the measurement`, with the preset's name beside it |

## What is kept

One cvar as before, `vid_gpu_speed`, with another mark:

`v3 3456x2234 effects:0.5=12.285,effects:1:hdr=31.500 7 Apple M1 Max`

The size of the output, each timed look in the words of `vid_preset_saved` with its time in ms, and `r_gpu`. The times are what was read, not a share
of the M6's, so a new number in the table does not make them wrong. At another size of the output they are taken to follow the pixels, which was within
5 % on the M6.

- **An older value, `0.656000 v2 7 Apple M1 Max`, is still read** as before (`VidRules_GfxSpeedKept`), and counts until the
  next measurement.
- **The version before this one reads the new text as no speed**: its number has to come first. It goes by the row of the chip or the guess, as on a
  device that was never measured, and writes its own text at its next measurement. A second cvar for the new times would have kept the speed for it, at
  the price of two saved values that can contradict each other.
- **A broken text, or another GPU's, is none.** A look that is not in the table is left out.
- **A measurement that was stopped keeps the earlier times** of the looks that it did not come to, at the same size of the output (`GfxRounds_Keep`).
  Without that, one round after a full measurement would take looks away.

## What was tried

**The second part, the rounds in the game, is written and was not built or run yet.** What stands below of `optimize_speed_*` and `gfxtimed_*` is what
the tests are written to hold.

`make test`, without a GPU, with the rates of the M6, the M1 Max, the iPad Pro (M4) and the iPhone 15 Pro Max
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
| `optimize speed` with a turned clock and a stand-in for the demo: 420 cases of frames of 0.1 ms to 2 s, loads of 0 to 45 s and restarts of 0 to 3 s, from a game and from the demo loop: at most four rounds, and 40 seconds with the way back, or one load and one frame more | `optimize_speed_is_bounded_by_the_clock` |
| A stop in a load, in the warm-up, in a round, between two rounds and in the restart for Ray traced, in each of the four rounds, wherever it can happen, in eight ways (Escape, `optimize cancel`, a disconnect, another map, a typed `vid_restart`, a server's text, `timedemo 0`, the program's end): the rounds that are over are saved, the settings are the player's | `optimize_speed_stopped_at_each_point` |
| A stop while the renderer restarts on the way back | `optimize_speed_on_the_way_back` |
| The preset in use with a better look, a lighter one and none | `optimize_speed_changes_the_preset_in_use` |
| The real menu with the real measurement: the look, the line, "go back to" twice, with a restart and without | `gfxtimed_the_preset_in_use_and_back` |
| The player's own settings, own settings that are those of a preset, and a server's size: nothing changes | `gfxtimed_the_players_own_settings_stay` |
| A preset picked meanwhile | `gfxtimed_a_preset_picked_meanwhile` |
| A speed of the version before counts until a look was timed | `gfxtimed_a_speed_of_the_version_before` |
| The program's end in the first three rounds: `config.cfg` has the player's settings, and the times | `gfxtimed_quit_in_the_middle` |

## Limits

- **HDR's time on the other three devices is worked out**, as the share that it added on the M6. So is that of the Ray traced looks that nobody timed.
- **The iPhone's times are those of a cool phone.** After twenty minutes it takes 1.7 times as long ([TASK404](TASK404.md)). So a time that was read on
  an A17 Pro counts for no less than its row says of it warm (`GfxRounds_Warm`), as before. What is saved is what was read. TASK412 is to take
  its place.
- **Whether 180 counted frames give what 300 give was not measured.** It needs a Mac that traces rays. The number is one constant,
  `GFXROUNDS_FRAMES`. The 8 seconds follow from it: 60 and 180 frames at 30 a second, which a `_Static_assert` in `optimize.c` holds. With
  300 a round would need 12 seconds, and four of them 48, so the 40 seconds or the four rounds would have to change too.
- **No round was played on a GPU.** The machine that this was written on traces no rays, and the row is grey there.
- **A restart for Ray traced is a full restart of the renderer.** How long it takes on a device was not measured; the calculation takes the
  longest load so far for it.

## What is left

- Build it, run the tests, and play it once on a Mac and on a phone that trace rays: with a preset in use, with a stop, and with 180 and 300 frames.
- The size of a warm phone's margin (TASK412).
