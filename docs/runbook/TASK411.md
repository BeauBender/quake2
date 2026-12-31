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
- **The preset in use has its own look timed too**, where no better one held, so that a preset from a smaller window is judged by a time and not by what is
  expected. It costs one more round, only then. A Ray traced one, with its two restarts, has that round only where it is expected to take at most 1.1 times what
  the rate allows (`GFXROUNDS_NEAR`), and then the last one is kept for it. So a second measurement does not take away what the first one
  found to hold without timing it again ([below](#a-second-measurement)). One that is farther off would take the seconds for nothing.
- **Ray traced comes last and once**, where the expected time fits, or nearly for the look in use. It needs time for two loads more, for the restarts before and after it.
- **A round begins only if 8 seconds and a load as long as the longest so far are left** of the 40. Slow loads give fewer rounds, not more
  seconds. The first load is not known before it is over, so `optimize.c` stops at 40 by the clock.
- **A preset gets what was timed and held.** The row of a measured chip counts as well for a look that was not timed, but only while the times of
  this device do not speak against it. A guess never counts. The last look has no ray tracing and is the answer where nothing else is.
- **HDR.** Quality's round is timed with HDR where the display shows it. Held with HDR is held without; too slow without is too slow with. A time
  without HDR counts for Quality with HDR only where it is within half of what the rate allows: how long HDR takes was measured on an M6 alone, and
  is at most a quarter of an Enhanced frame by its table. So a look that holds 60 is not refused to Quality when the player stops after one round.
  What the preset in use changes to where its own look is too slow follows the same rule, for it is what a pick gives.
- **A time of Ray traced counts as 1.17 times what was read** (`GFXROUNDS_TRACED_LATER`), for the demo gets heavier for it after the frames that a round
  times ([below](#180-frames)). So 30 ms that were read are too slow for Quality, and 28 are not. What is saved is what was read.
- **Ray traced goes by its own times once there is one.** Until then it is expected to take as much longer than on the M6 as the Enhanced looks did. A
  chip's row that says too much of 1/2 is taken to say as much too much of 2/3 and 3/4.
- **No margin for noise**, as TASK374 decided for the fit. A reading that is 5 % too fast can give a preset that is 5 % too slow.

## The rounds

- **A round is one play of the demo in one look**: 60 frames or 2 seconds that are not timed, for the level's files are read then, and 180 that are.
  It ends after 8 seconds all the same.
- **A slow device.** A round with fewer than 20 timed frames counts only where the GPU's time for one of them is over the 33 ms of Quality, the slowest
  preset: that look is too slow. Else it was not timed. A round with no reading at all counts for nothing, not even as "too slow".
- **The way back is counted in.** A light other than the player's needs a restart of the renderer at the end, and a demo loop loads its level again.
  The time that these took is kept free of the 40 seconds. A load or a frame that is on cannot be cut, and how long the next load or the first restart
  takes is not known before it. So the end can come later: by one frame, by a first load that alone is longer than what is left, or by what a later load
  takes more than those before it. Then the way back comes on top.
- **The settings are lent once and stay lent until the end.** Between two rounds only what differs goes back and is lent anew, in one go. So
  `config.cfg` has the player's own at every moment, and one that they change meanwhile waits for the end.
- **All times are of one size of the output**: that of the first frame that counts, so a change while the first level loads ends nothing. Where the size
  is another one later (a window that is resized or folded, or a video mode that waited for a restart), the measurement ends without the round that was
  on. The rounds before it have the size that they had, and the preset in use stays, for what was timed is not what is shown now.
- **What ends a round ends the measurement**, but for its own end: Escape, a disconnect, another level, a `vid_restart` that somebody typed, a server's
  or the demo's text over a lent setting, a game that was begun between two rounds. The rounds before it count, where a stop does
  ([below](#what-is-kept)). The round that was on counts too when it was the demo, a level or the clock that ended it and it has enough frames; stopped by the player it does not. So a demo of fewer than
  about 240 frames gives one look: its end is the end of the first round.

## What changes at the end

- **The preset in use, and nothing else.** It goes by the times of this measurement, as a pick does from then on. After a stop that does not count
  ([below](#what-is-kept)) it stays.
- **A better look only where it was timed and holds. Where its own is too slow, the one that a pick gives at that moment:** the best that was timed and
  holds, for Quality with HDR also one that was timed without it in half of the time, or one that the row of the chip gives while the times do not speak
  against it; and where there is none Stock, which is never timed.
- **Its own is too slow where it was timed and did not hold.** A Ray traced one also where it has no time, and the others say that it takes longer than the
  rate allows. That is a preset picked in a small window and measured in a larger one: an M6 at 2560x1440 has 57.5 ms for Ray traced at 3/4, which
  its row gives to Quality at 1920x1080. A row alone takes nothing away.
- **An Enhanced one without a time goes by what the others say only once the measurement has ended by itself**, for then no round is to come that would
  time it. After a stop it stays.
- **HDR is not touched.** `r_hdr`, and what the save says of it, stay as they were. Where the display shows HDR and Quality is in use it is on already. On a
  display without it, it is the player's setting, and back on the other one Quality is there with HDR as before.
- **What is expected of Ray traced can be wrong** ([below](#ray-traced-given-up-by-what-is-expected)). "go back to" undoes it.
- **"In use" means that the player chose it:** settings of their own that happen to be a preset's are not touched. Nor is one at a size of the frame that a
  server set, for that size is not the player's, nor one of which the player had changed a setting by hand that a server has written since: what is in
  force and the player's own value under it both have to be the preset's.
- **Quality in use without HDR on a display that shows it is left as it is**, for it was picked on another display, or by a version that left HDR off. Its look is
  timed with HDR, as a new pick has it, which is not what it draws, and nothing turns HDR on by itself. Its line says "Enter fits it again", and the times
  are saved. The preset is left as it is too where HDR is on, or off, by a server's word alone.
- **What is in use is asked before the new times are saved.** A preset saved by a version that wrote no look with it is known by the look that it
  would get now, and the new times change that. Such a one that keeps its look can read as Custom afterwards, where the times would give it another.
- **A preset that the player picks while it measures** is the one in use from then on.
- **"go back to" brings the look from before back**, once. It is kept in memory only, with the values as they were, so there is no new saved setting. A
  value that a server had written is a server's again, with the player's own under it, and is not saved. Only the rows that the new look was written to go
  back: what the player has set since in one that had its value already, or for which it has none, stays, also where the look from before had another
  value there; then the preset reads as one that was changed by hand. The next press goes on to the player's own settings from before the preset. It is
  forgotten once another preset is picked, or the same one again where that changes something, and when the game is quit.
- **When the program ends in the middle**, the rounds that are over are saved as after a stop, and the preset stays as it is. Nobody would see it change. Its line says
  "Enter fits it again" at the next start.
- **Where a setting that is lent was changed, `timedemo` too, or the size of the picture, or the renderer was started again and no round had asked for
  it, the preset in use stays.** It may have been a server's or the demo's text, which would choose the moment, and who asked for a restart is not known.
  The times of the rounds that are over are saved as after a stop.
- **A demo that is over early is a demo that is over**, whatever ended it, its own text too: what was timed until then is saved, and counts for the preset
  in use. So a demo's text can choose that moment. It can choose no look: that is by the times, as at any other end, and "go back to" undoes it. The
  times are those of the demo that played, whoever made it (`optimize_demo` in [the manual](../../doc/040_cvarlist.md)).
- **Where the measurement ends within a line of a server's or the demo's**, one that opens a menu say, nothing is saved: the line would own what is written.

## What the player reads

| When | The line |
| --- | --- |
| before | `speed guessed; up to 40 s, Esc stops`, or `measured; again: up to 40 s, Esc stops`; on a touch screen `a tap stops` |
| after the first select | `plays a demo, up to 40 s: select again`, or `ENDS the game, up to 40 s: select again` |
| in a round | `measuring, round 2 of 4 at most`, and under it `Esc or menu stops it` on a Mac and `a tap or menu stops it` elsewhere |
| after it, also where the 40 seconds or the demo were over first | `measured; Quality looks better now`, `measured; Quality is lighter now`, or `3 looks timed; nothing changed` |
| after a stop | `stopped; Quality is lighter now`, or `stopped; what was timed counts`; where it does not count, `stopped; the earlier one still counts` |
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
- **All of it is of one measurement.** One that has ended by itself takes the place of what was saved, also where it timed fewer looks.
- **One that was stopped, whatever stopped it, does so only where nothing is saved for this GPU at this size, or where it has timed at least as many looks.**
  Else it is thrown away: what is saved and the preset in use stay as they are, and the line says so.
- **Earlier times are not put beside the new ones.** They may be of a cooler device or of another demo, and what makes them fit is a guess, which can take a look
  away that holds or leave one that is too heavy.
- **At a size that a server set the times are saved as at any other**, and those of the player's own size go. Picks are right all the same as far as the times
  follow the pixels, and the next measurement at their own size has them again. The calculation does not know whose size it is.

## What was tried

`make test`, without a GPU, with the rates of the M6, the M1 Max, the iPad Pro (M4) and the iPhone 15 Pro Max
([TASK374](TASK374.md), [TASK401](TASK401.md), [TASK404](TASK404.md)):

| What | Held by |
| --- | --- |
| Four devices, with their row and as chips nobody measured, HDR on and off, each preset and each look in use, stopped after each round: no preset that is picked then is too heavy. At the end the one in use is not either | `gfxrounds_nothing_too_heavy_wherever_it_is_stopped` |
| Ray traced in use at 61 widths: what giving it up by what is expected costs ([below](#ray-traced-given-up-by-what-is-expected)) | `gfxrounds_a_ray_traced_look_in_use_at_each_width` |
| An M6 at 2560x1440 with each Ray traced look in use, for Quality and Balanced; and a time that keeps one | `gfxrounds_a_ray_traced_look_in_use_that_cannot_hold`, `gfxrounds_a_time_keeps_a_ray_traced_look` |
| A Ray traced look in use at each side of 1.1 times what the rate allows: the last round is its, with HDR and without, where its restarts fit | `gfxrounds_a_ray_traced_look_in_use_gets_its_round` |
| An Enhanced look in use that had no turn: it stays after a stop, and at the end goes by what is expected of it | `gfxrounds_an_enhanced_look_in_use_that_had_no_turn`, and two rows of `optimize_speed_changes_the_preset_in_use` with a load of 15 seconds |
| A second measurement with a Ray traced look in use that the first one timed ([below](#a-second-measurement)) | `gfxrounds_a_second_measurement_with_ray_traced_in_use` |
| Without HDR, a row or a preset in use: 2, 2, 4 and 2 rounds, under 20 seconds with a guessed second for each load | `gfxrounds_the_four_devices_get_what_their_times_say` |
| 61 widths, the times of the M1 Max and of the iPad: none too heavy; at most one and two of 183 lighter than could be | `gfxrounds_no_width_gives_a_too_heavy_picture` |
| Loads of 0.1 to 32 seconds, the same in each round: 1 to 4 rounds, 40 seconds at most | `gfxrounds_the_limits_hold_with_slow_loads` |
| Each round 5 % too fast or too slow, in every order | `gfxrounds_a_reading_may_be_off_by_five_percent` |
| Ray traced read at 28, 28.48, 28.5, 30 and 33 ms: the first two are given to Quality; the same at half the pixels, for the preset in use, and what is saved | `gfxrounds_ray_traced_counts_as_longer_than_it_was_read` |
| Any of five looks that cannot be timed | `gfxrounds_a_look_that_cannot_be_timed_is_passed_over` |
| Broken texts, and a good one with each character changed to each other one | `gfxrounds_a_broken_text_is_none` |
| `optimize speed` with a turned clock and a stand-in for the demo: 420 cases of frames of 0.1 ms to 2 s, loads of 0 to 45 s and restarts of 0 to 3 s, from a game and from the demo loop: at most four rounds. With loads of 12 s and less, the same in each round, all of it, the way back too, is over in 40 seconds and one frame. With 31 s and more there is one round, and the way back comes on top: 70 s at most in these cases, where Ray traced was in use and the demo loop had to load its level again | `optimize_speed_is_bounded_by_the_clock` |
| The same with a load of 12 seconds in the second, third or fourth round, after loads of 0.25 to 6 seconds: 1008 cases, 47 seconds at most, the way back included | `optimize_speed_a_later_load_that_is_longer` |
| A stop in a load, in the warm-up, in a round, between two rounds and in the restart for Ray traced, in each of the four rounds, wherever it can happen, in eight ways (Escape, `optimize cancel`, a disconnect, another map, a typed `vid_restart`, a server's text, `timedemo 0`, the program's end): the rounds that are over are saved, the settings are the player's | `optimize_speed_stopped_at_each_point` |
| A stop while the renderer restarts on the way back | `optimize_speed_on_the_way_back` |
| Another width or height of the frame in a load, in the warm-up, in a round, between two rounds and in the restart for Ray traced, in each of the four rounds where it can happen: no time under a size that is not its own, and no change of the preset | `optimize_speed_the_size_of_the_frame_changes` |
| The renderer starts with another width, in the first round and in the last | `optimize_speed_a_restart_changes_the_size` |
| The preset in use with a better look, a lighter one and none | `optimize_speed_changes_the_preset_in_use` |
| A whole measurement with two looks after one with four: the two are saved. One in which no round had a result leaves the four | `optimize_speed_saves_one_measurement` |
| A stop after one, two or three rounds with one to four looks saved, or a set of another width, height or GPU, of the version before, a broken one or none, in five ways (Escape, `optimize cancel`, a server's text, another size, the program's end): it counts where the rule says so, and else what is saved stays letter by letter, and the preset with it | `optimize_speed_a_stop_leaves_a_longer_measurement` |
| Its own look too slow, and nine ends in the second round: it changes after Escape, the demo's end and the clock, and stays after a server's text, `timedemo 0`, a `vid_restart` and another size, and after Escape in the same frame as a server's text or another size | `optimize_speed_what_ends_it_and_the_preset_in_use` |
| The real menu with the real measurement: the look, the line, "go back to" twice, with a restart and without, with HDR and without | `gfxtimed_the_preset_in_use_and_back` |
| Quality in use without HDR on a display that shows it: nothing changes, and the times are saved | `gfxtimed_quality_without_hdr_stays_without` |
| Quality with HDR, measured on a display without it: another look, and HDR stays on, in force and in `config.cfg` | `gfxtimed_hdr_stays_on_a_display_without_it` |
| Quality picked in a small window with Ray traced, and measured in a larger one, to the end and stopped: what a new pick gives; three pairs of sizes | `gfxtimed_a_preset_from_a_smaller_window` |
| A stop after the first round, on a device that takes 1.11 times as long as at a whole measurement before, with HDR, on a chip without a row and on an M6 whose Quality was picked in a small window since: nothing changes. The same measurement to its end replaces the first | `gfxtimed_a_stop_after_a_whole_measurement_changes_nothing` |
| A preset that waits on an open page, and an item moved after it | `gfxtimed_what_waits_on_an_open_page_waits_on` |
| A preset saved without its look | `gfxtimed_a_preset_saved_without_its_look` |
| "go back to" where a server had written a value: it is a server's again, and `config.cfg` has none of it | `gfxtimed_a_servers_value_stays_a_servers` |
| "go back to" where the player has set HDR or the denoiser since, which the new look had left as it was: that stays | `gfxtimed_what_the_look_left_alone_stays` |
| The player's own settings, own settings that are those of a preset, a server's size, and a preset that was changed by hand under a server's value: nothing changes | `gfxtimed_the_players_own_settings_stay` |
| A preset of which a server wrote a value again in another spelling is in use still | `gfxtimed_a_preset_that_a_server_wrote_again` |
| A preset picked meanwhile | `gfxtimed_a_preset_picked_meanwhile` |
| A speed of the version before counts until a look was timed | `gfxtimed_a_speed_of_the_version_before` |
| The program's end in the first three rounds: `config.cfg` has the player's settings, and the times | `gfxtimed_quit_in_the_middle` |

Then 73 faults were put into a copy of the code, one at a time, and each was refused by at least one of the tests `gfxrounds_*`, `optimize_*` and
`gfxtimed_*`. Among them: Ray traced taken as it was read, no clock, a stop that always counts or never does, a server's line that saves, an end of the program that
keeps what was lent, another size not looked at, own settings taken for a preset in use, HDR turned on or off by a change, a Ray traced look in use without a round of
its own, a setting of Ray traced's rays that is not held, and "go back to" that writes over what the player has set since.

## Ray traced given up by what is expected

Four devices, with their row and without, HDR on and off, three presets, each of the four Ray traced looks in use and 61 widths from 1280 to 5120:
11,712 measurements by calculation (`gfxrounds_a_ray_traced_look_in_use_at_each_width`). The iPhone's GPU counts as warm under its own name
([TASK412](TASK412.md)), and as it was read without its row.

| | Of | How often |
| --- | --- | --- |
| Stopped after the first round, and a look is gone that the whole measurement keeps | 9240 stops | 20 |
| The same after the second round | 6083 | 9 |
| The same after the third | 1578 | 1 |
| Stopped after the first, second or third round, and one stays that is too slow, by 84 % at most | the same | 53, 40 and 9 |
| At the end a look is gone that would have held | 11,712 | 25 |
| At the end one stays that is too slow, by less than 3 % | 11,712 | 3 |

Those that stay after a stop are nearly all on the M1 Max's GPU as a chip without a row, for it loses more with Ray traced than the others. At the
sizes that the four devices were measured at there is no such case: each of the 288 plays with Ray traced in use gives it up, 96 of them as a phone's
chip that nobody measured, after the first round as at the end, and rightly. A look that is gone at the end though it would have held is one that was read as too slow, by 2 % at most, or had no time at
all, and no row says that it holds.

## A second measurement

The same four devices, with their row and without, HDR on and off, three presets and widths in steps of 4, where the first measurement timed a Ray traced look
for the preset and found it to hold: 1,873 cases. The second one is a whole one at the same size, on a device that takes a little longer
(`gfxrounds_a_second_measurement_with_ray_traced_in_use`):

| Takes | The look is gone | Of these without a round of its own | Of these it would have held |
| --- | --- | --- | --- |
| 0.99 times as long, or the same | 0 | 0 | 0 |
| 1.005 | 20 | 0 | 20 |
| 1.011 | 51 | 0 | 51 |
| 1.02 | 96 | 0 | 96 |
| 1.03 | 146 | 0 | 104 |
| 1.05 | 244 | 0 | 103 |
| 1.1 | 472 | 0 | 96 |
| 1.15 | 700 | 132 | 124 |

No look that is too heavy is in use at the end. Up to 1.1 each one that goes was timed again. Those that would have held were read as too slow, for with 1.17 a round
counts 2 % more here than the whole demo takes. The same comes out with loads of 4 seconds, and all of it is over within the 40 seconds; with 5 seconds and more some
have no time left for a round of their own (calculated once and in no test).

## 180 frames

The mean GPU time of a frame in ms, on an M6 at 5120x2880, `demo1.dm2`, HDR and vsync off, the machine warm, commit 6ad43ff42 of the branch
`measure-1230`, a measuring branch that is not merged:

| Look | Frames 61 to 240, a round's | 61 to 360 | All 688 |
| --- | --- | --- | --- |
| Enhanced at 1/2, three runs | 15.42, 15.58, 15.58 | 15.48, 15.69, 15.67 | 15.10, 15.33, 15.27 |
| Enhanced at full size, three runs | 32.47, 32.47, 32.48 | 32.82, 32.80, 32.80 | 31.19, 31.13, 31.12 |
| Ray traced at 1/2, one run | 92.24 | 101.30 | 105.76 |

- **For Enhanced 180 frames are enough.** They give what 300 give within 1.1 %, and 1.6 to 4.4 % more than the whole demo. That is the careful side.
- **For Ray traced they read too little**: 12.8 % less than the whole demo. In an earlier run the first hundred frames had 91 ms of 106
  ([TASK374](TASK374.md)), 14.2 % less. So a time of it counts as 1.17 times what was read, which covers both: 105.76 is 1.147 times 92.24, and 106 is
  1.165 times 91.
- **The number is one constant**, `GFXROUNDS_FRAMES`. The 8 seconds follow from it: 60 and 180 frames at 30 a second, which a `_Static_assert` in
  `optimize.c` holds. With 300 a round would need 12 seconds, and four of them 48, so the 40 seconds or the four rounds would have to change too.

## Limits

- **HDR's time on the other three devices is worked out**, as the share that it added on the M6. So is that of the Ray traced looks that nobody timed.
- **The iPhone's times are those of a cool phone.** After twenty minutes it takes 1.7 times as long ([TASK404](TASK404.md)), so each time that was read
  on a chip of the A series counts 1.7 times ([TASK412](TASK412.md)).
- **The 1.17 is from one GPU and one size.** Two runs on the M6 at 5120x2880 gave it, both at 1/2. Whether another GPU, or a smaller frame, has the same
  share is not known. A device that is so slow that 8 seconds are over before the 180 frames times fewer of them.
- **Four rounds can be too few for the look in use**, and so can 40 seconds with long loads. It goes by what is expected then. In the calculation above with an
  Enhanced look in use four rounds were too few in 7 of 11,712, for Quality with HDR on the iPhone's GPU, and it went each time, rightly. With loads of 12 seconds,
  which leave time for one or two rounds, 185 of 46,272 stay that are too slow, by 46 % at most, and 4 go that would have held, by 1 % at most (241 widths,
  calculated once and in no test).
- **Quality in use without HDR on a display that shows it can stay far too slow**, for it is left as it is. An M6 whose Quality was picked at 1280x720 has Ray
  traced at full size, and keeps it: by its table 101 ms of 33.3 at 2560x1440, and 400 at 5120x2880. Picked at 1920x1080 it is 3/4, 57.5 ms at 2560x1440. The way out is
  the preset's line, "Enter fits it again".
- **The last whole measurement counts, whatever the device was like then.** One on a warm or a busy device gives lighter looks until the next whole one.
- **Ray traced has one round.** Where the look in use was timed in it and did not hold, a lighter Ray traced look has no time, and the preset gets an Enhanced one. In 33 of
  the 1,873 cases a lighter one would have held at 1.02 times as long with 2 % to spare, and in 81 at 1.05 (calculated once and in no test).
- **The MD5 models and the textures are not held**, so a change of `r_md5` on the way does not end the measurement. What the models cost Ray traced was not measured.
- **No round was played on a GPU.** The machine that this was written on traces no rays, and the row is grey there.
- **A restart for Ray traced is a full restart of the renderer.** How long it takes on a device was not measured; the calculation takes the
  longest load so far for it.

## What is left

- Play it once on a Mac that traces rays (#1763), and on an iPhone and an iPad (#1762): with a preset in use, to the end and with a stop.
