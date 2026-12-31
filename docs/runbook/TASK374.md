# TASK374: a graphics preset is a target frame rate

Card: #1612, parts 1 and 2. The owner's rule of 2026-12-24: for a given GPU, Quality
aims at the highest fidelity with at least 30 frames a second, Balanced at the
highest with 60, Performance at the highest with 120. Before it a preset was
one fixed column of values ([TASK354](TASK354.md)). Part 2 is the short
measurement on the device that takes the place of the guessed speed
([below](#the-measurement)); since [TASK411](TASK411.md) it times the looks themselves, and
what stands here of its one look, its 15 seconds and its one number is what an older version did. FIX536 (#1662) put in the times measured at a
second output size, and HDR's.

## What was built

All of it is in `src/client/menu/vidrules.c`, pure, but for the menu's calls.

- `gfx_looks`: the looks, the best first, each with the time expected of a
  frame: every number that was measured is in this one table. `gfx_rows`: the cvars a preset sets, with the values that every look
  shares. `gfx_speeds`: the speed of a GPU as a share of the M6's.
- `VidRules_GfxFit`: preset, speed, output size and capabilities in, look
  out: the first of the list that the device can run and whose time is within
  1000 / target ms. The last look is the answer when none is. Times only grow
  with the pixels and shrink with the speed, so more pixels, a slower GPU or a
  higher target never give a better look. Quality's time has HDR's in it.
- `r_gpu`: the renderer says the highest Apple family and the device's name,
  as it says `r_metalfx_modes`: written at start, put back when changed, and
  not a server's to write.

## The list of looks

All on one Apple M6, full screen, Game Mode on, display sync off, quiet, without
`MTL_GPU_TIME`, `demo1.dm2`, the median of three runs: frames a second, and
1000 / that in ms. The last two columns are ms at 5120x2880.

| Look | 5120x2880 | 2560x1440 | Does not shrink | HDR adds |
| --- | --- | --- | --- | --- |
| Ray traced, full size, no scaler | 2.5, 400 (a) | **not measured** | 1.5, taken | 2.1, taken |
| Ray traced, 3/4 | 4.4, 227.3 (a) | 17.4, 57.5 | 0.9 | 3.8, taken |
| Ray traced, 2/3 | 5.5, 181.8 (a, at 0.67) | **not measured** | 1.5, taken | 3.8, taken |
| Ray traced, 1/2 | 9.6, 104.2 (a) | 36.8, 27.2 | 1.5 | 3.8, taken |
| Enhanced, full size, no scaler | 34.0, 29.4 | 131.8, 7.59 | 0.3 | 2.1 (31.7 fps) |
| Enhanced, 3/4 | 39.6, 25.3 | **not measured** | 0.3, taken | 3.8 (34.4 fps) |
| Enhanced, 2/3 | 46, 21.7 (a, at 0.67) | **not measured** | 0.3, taken | 3.8, taken |
| Enhanced, 1/2 | 65, 15.4 (a) | the GPU's time, 3.77 | 0.0 | 3.8, taken |
| Stock, full size, no scaler | 1525, 0.66 | **not measured** | 0.0, taken | 2.1, taken |

(a) is the card's comment of 2026-12-24, commit eb4b281e5, which is 1d13097ba
in this history (the same change); Ray traced at full size had the temporal
scaler on. The rest is from 2026-12-26, commit 1ef35a729, which is not in this
history: its content is that of the tag `last-four-renderers` (tree d324dcf70).
So the two rates of a Ray traced row are from two commits. The rates are
averages over the demo: a heavy scene is slower.

Enhanced at 1/2 was measured again on 1ef35a729: 68.8 frames a second, 14.5 ms.
The table keeps the slower 15.4, the cautious side for Balanced. It is also the
nearer one to what `optimize speed` reads there, 15.0 to 15.2 ms.

**The part that does not shrink.** With a quarter of the pixels, a look that
costs only pixels takes a quarter of the time. What is left over is the part
that stays: from the times at two output sizes it is (4 x small - large) / 3.
For Enhanced at full size: (4 x 7.59 - 29.4) / 3 = 0.3 ms. For Enhanced at 1/2
both times are the GPU's own (15.0 and 3.77 ms, 0.03 ms). A look with no time
at the small size takes the largest part of its presentation, which makes it
slower than it probably is ("taken" above). For Stock it does not matter: it is
the last look, and the answer whatever its time.

Before FIX536 this part was 7.4 ms for Enhanced and 6.6 for Ray traced: what the
line through two render scales, 1/2 and 0.67, left at no pixels, at one output
size. Few drawn pixels leave the scaler's pass and the other work at the size of
the output, and that does shrink with the output. So a small output was
expected to be far slower than it is. On the M6 itself at 2560x1440
`optimize speed` read 2.49 times an M6 once on 1ef35a729, and 2.39 once on
6360f9bfd, the `main` before it. With either speed Quality took Ray traced at
3/4 there, 17 frames a second for 30, and Balanced Ray traced at 1/2, 37 for 60.
Above 5120x2880 the same part made a frame look too fast.

**HDR.** Quality turns it on where the display can show it ([FIX534](FIX534.md)),
so its look has to hold 30 with HDR's time in it. The time is counted for
Quality on every display, also one that shows no HDR: the fit does not know the
display, and the look stays the same when the window moves to another one. It is
taken to shrink with the output, for all of it is work per pixel; nobody has
measured it at the small size. If it did not, Quality at 2560x1440 would still
have 27.2 + 3.8 = 31.0 of its 33.3 ms.

**Another GPU.** None but the M6 was measured here; the M1 Max has been since, with a row of its own ([TASK401](TASK401.md)), and so have an iPad Pro with M4 and an
iPhone 15 Pro Max ([TASK404](TASK404.md)). The starts are guesses,
meant to be cautious and marked so in the table: a third of the M6's speed
from Apple family 9 on, and 4/27 of it below; on a phone's chip each counts as 1.7
times slower since [TASK412](TASK412.md). The third has no better reason
than caution: too low a guess costs looks, too high a one costs the rate that
the preset names, and nothing measured shows that a third is low enough. The
step between the two is the one that the renderer's own
default size already makes (`rm_fx_default_rows`: 1080 lines from family 9 on,
720 below, so 2.25 times the pixels). The M6 is known by its whole name:
a family is the features a GPU has (`supportsFamily:`), not how fast it is.

With a guess, a small output keeps the larger part that does not shrink, 7.4 and
6.6 ms (`guess` in `gfx_looks`; `VidRules_GfxSpeed` gives a guess a sign, a
speed below 0). With the M6's parts a guess of a third would have given Balanced
Enhanced in place of Stock from 2560x1440 down, on GPUs that nobody has timed.
Enhanced at full size keeps 8.5, since its time fell from 39.4, which was on a
line, to the 29.4 measured: with 7.4 Quality would have taken it at 1920x1080,
where it took 3/4. So no preset has a heavier look on such a GPU than before, at
any size (`vidrules_gfx_a_guess_gives_no_heavier_look_than_before`), and where
HDR's time does not fit, Quality has a lighter one: Enhanced at 1/2 in place of
2/3 at 2560x1440, 2/3 in place of 3/4 at 1098x2334, Stock in place of 1/2 at
2752x2064. A measurement on the device ends the guess, and with it this part.

## What the presets give

| GPU, output | Performance | Balanced | Quality |
| --- | --- | --- | --- |
| M6, 5120x2880 | Stock, full | Enhanced, 1/2 | Enhanced, full |
| M6, 2560x1440 | Enhanced, full | Enhanced, full | Ray traced, 1/2 |
| not measured, family 9 on, 5120x2880 | Stock, full | Stock, full | Stock, full |
| not measured, family 9 on, 2560x1440 | Stock, full | Stock, full | Enhanced, 1/2 |
| not measured, family 9 on, 1920x1080 | Stock, full | Stock, full | Enhanced, 3/4 |
| not measured, below family 9 | Stock, full | Stock, full | Stock, full |

A chip whose name starts with `Apple A` and that is not measured has Stock in all three at any size ([TASK412](TASK412.md)).

`vidrules_gfx_fits_the_measured_gpu` holds these. On the M6 they are the same
with the speed that `optimize speed` measures at that size, and
`vidrules_gfx_presets_hold_their_rate_on_the_m6` holds each of the six against
the measured rate: 1525, 65 and 31.7 (with HDR) at 5120x2880, 131.8, 131.8 and
36.8 at 2560x1440. The last is without HDR; with it 28.1 ms are expected, 35 frames a
second, not measured.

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
  has a name on the MetalFX scale item.
- **No headroom.** A look is taken when its average is within the target.
  Balanced on the M6 at 5120x2880 has 65 for 60. Of the two sizes that were
  measured the tightest is Quality on the M6 at 5120x2880 with HDR, Enhanced at
  full size: 31.7 for 30, 31.5 of the 33.3 ms, and an average, where the owner's
  word is "at least 30". Before FIX536 it was Enhanced at 3/4, 34.4 with HDR.
  A size that was not measured can be tighter: at 1920x1080 Quality is Ray
  traced at 3/4, 33.27 of the 33.33 ms by the table, HDR's time in it.
- **No scaled Stock look.** On the M6 the scaler's pass costs more than the
  whole stock frame (135 fps at 1/2, 2085 at full size, on eb4b281e5).
- **Upscaled textures, MD5 models and anisotropy 16 are on in all three:**
  135.5 frames a second with the first two against 135.1 without, and
  TASK354's figures for the third. Where the files are missing the stock ones
  are drawn.
- **Without the temporal scaler** Enhanced below full size uses the spatial
  one, with the temporal one's time: for Stock at 1/2 the spatial one was the
  faster (461 fps against 135). Before this Balanced and Quality were Stock
  there.

## The measurement

`optimize speed`, behind "measure this device" of "preset actions...". Its
result is `vid_gpu_speed`, `<speed> v2 <r_gpu>`, which `GfxLookFor` takes before
the guess when the name is this GPU's.

**A speed of before FIX536** has no `v2`. It was worked out by the old part that
does not shrink, and is up to 2.5 times too high at a small output. The text
does not say at which size it was taken, so it cannot be worked out anew: it is
put aside, as another GPU's is. The presets go by the M6's times or by the guess
until the device is measured again, and the item says "speed guessed" on a GPU
that is not in the table. An older build does not read the new text either, and
goes by its guess. The mark stands for the time and the part of
`VIDGFX_SPEED_LOOK`: when one of the two changes, it has to
(`vidrules_gfx_a_speed_of_the_old_table_is_put_aside` fails until both do). A
preset that was picked with such a speed stays in force until it is picked
again; its line says "pick it again to fit".

**A thin mode of the optimizer**, not a second machine: it uses the
optimizer's play of the demo, its count of the frames that are the demo's, its
tick in every connection state and its return to the menu. It does not use
the search, the probe or the trials, which play the whole demo and so keep no
bound of 15 seconds.

**The look** is Enhanced at 1/2 (`VIDGFX_SPEED_LOOK`): work per pixel, all
four traced effects of that presentation and the temporal scaler. One leg, not
two. Enhanced decides Balanced at 5120x2880, and it is Stock with four
switches on, so for a player under Stock or Enhanced the renderer does not
restart. Ray traced would need a restart there and back out of the same 15
seconds. The look does not depend on the player's settings: every cvar that
the cost of a frame hangs on is at its default (the tuning cvars, the effects'
sizes, the debug views, what is drawn of the scene, the particles' sizes, the
client's part of the scene, its clock, the second view of `gl1_stereo`, the 3D
crosshair and the graphs), `viewsize` is 100 and `r_vsync` 0.
`r_presentation` is held too, at Stock or Enhanced as it is.
The list is `Optimize_SpeedCvar`. All are borrowed (`Cvar_Borrow`), so `config.cfg`
holds the player's at every moment. The upscaled textures and the MD5 models
stay as the player has them: they take a restart and cost nothing that shows
without Ray traced. What the MD5 models cost there was not measured.

**No server has a part in the result.** What holds:

- Before the measurement: whatever a server's line wrote to a cvar of the
  look, the look's own value is in force while it runs. The demo is the one
  that the player's `optimize_demo` names, not one that a server's line put
  there.
- During it: a line with a server's or the demo's text in it that changes a
  borrowed cvar ends the measurement with no result, also when a later line
  puts the value back. That is one rule in one place (`Cvar_LentWrites`, asked
  by `Opt_Check`), and it covers the renderer's own reports too
  (`metal_gpu_busy`, `metal_presented`, `r_rt_ab`), which are borrowed for
  good. The renderer's writes do not count, nor do a value that was there
  already, the player's lines and the engine's own writes.
- After it: the settings have the values, the writers and the player's earlier
  values that they had before (`Cvar_ServerReplaced`).

The cvars that `ref_metal`, the client's `cl_*.c`, its `vid/` or `frame.c`
register and the look does not hold are in `speed_free` of
`tests/unit/test_optimize.c`, each with its reason: read only as files load or
as the renderer starts, for Retro alone, for the 2D part, the
colours, the camera, the input or the connection, or refused from a server.
`optimize_speed_holds_all_that_the_frame_costs` fails on a new one until it is
in one of the two lists. `fov`, `cl_maxfps` and `vid_maxfps` are not held,
since a demo has its own field of view and idle time is not counted.

What it does not cover: a demo is trusted for its pictures, and for what its
text draws without writing a cvar. The player
who has no `demo1.dm2`, and plays one of that name that came from elsewhere,
measures that one.

**The time is the GPU's.** `metal_gpu_busy` is the time in which one of the
renderer's command buffers was on the GPU, by Metal's `GPUStartTime` and
`GPUEndTime`, over the frames completed. Why it is not a rate that something
else holds down:

- it is no rate: a frame that waits for the display, `vid_maxfps`, a hidden
  window or the CPU leaves the GPU idle, and idle time is not in it
  (`rm_busy_add`; `test_gpu_busy` in `tests/metal/rm_host_test.c`);
- buffers of two frames overlap on the GPU, so it is the union of their
  times, not the sum;
- the copy to the drawable can wait for the display on the GPU
  ([FIX51](FIX51.md)), so while it measures, the frame's drawing is committed
  apart from it, as under `MTL_GPU_TIME`, and the copy is left out. Unlike
  under `MTL_GPU_TIME` no frame waits for the one before.

What it does not take out: a GPU that has little to do lowers its clock, and
a frame then takes longer. On a Mac the measurement runs without display sync,
so three frames are always waiting for the GPU. iOS always syncs: a device
that draws the look faster than its display shows it may read too slow, which
is the cautious side. Nor is the copy's own cost in it (it is in the M6's
table). The table's times are 1000 / rate, so they equal the GPU's only where
the GPU is what holds the rate. For Ray traced at 1/2 the two are 104.2 and
106.0 ms (TASK354's run 1); for Enhanced at 1/2 14.5 and 15.0 to 15.2, the second
over the demo's first 360 frames.

**The bound.** The clock starts at the command. After 13 seconds the next
tick ends it, whatever was drawn; the tick runs on every client frame, in
every connection state. Where the renderer had to restart, the time of that
restart is taken off the 13 seconds, for there is one more on the way back,
and over a demo loop the time of the level's load too. The 2 seconds left are
for the step that is on when the time is up: one frame, a restart and the load
of a level each run to their end, and nothing can cut them. So a load of more
than 15 seconds is not bounded, nor one of more than 2 seconds that begins at
the end of the 13. `optimize_speed_is_bounded_by_the_clock` runs it with a
fake clock over frames from 0.1 ms to 2 s and restarts and loads of up to 12
seconds. No load has been timed on a phone.

**After a change that restarts the renderer.** An item such as "presentation"
or "brightness" restarts the renderer when the page is left, and starting the
measurement leaves the page. The measurement begins only once that restart
has run (`RunLine`), so the renderer starts with the player's new value, says
so only if it really refuses it, and never loads the level that the play has
just ended. "fit to this Mac" and the optimizer's own page wait in the same
way.

The measurement's own first restart waits until the client has left the old level (the first
tick after the play's `serverdata`). Asked for at the command, it loaded the
old level again over the collision model that the play had replaced, and a
game under Retro ended with "CM_InlineModel: bad number" and no result.

The first 60 frames (3 seconds at most) are left out, then up to 300 count;
under 20, or a speed outside 1/64 to 64, is no result. Every speed that is
reported is read back: six digits hold 1/64 whole.

**How wrong one number is.** The M6's own rates through it:

- Measured on the M6: 15.23, 15.04 and 14.96 ms at 5120x2880, so 1.01, 1.02 and
  1.03; 3.77 ms at 2560x1440, once, so 1.02. On the commit before (6360f9bfd)
  14.95, 15.01 and 15.53 ms, 1.03 to 0.99. The time of that look in `gfx_looks`,
  15.4 ms, by which the speed was worked out, needs no correction.
  `vidrules_gfx_speed_of_the_m6_is_one_at_both_sizes` holds each between 0.85
  and 1.2.
- The presets on the M6 stay the same while the speed reads 0.95 to 1.30 at
  5120x2880, and 0.91 to 1.42 at 2560x1440
  (`vidrules_gfx_speed_error_the_presets_bear`). Under 0.95 Quality is
  Enhanced at 3/4 at 5120x2880, and under 0.92 Balanced is Stock there, where
  it has 65 frames for 60; over 1.30 Balanced goes to 2/3. At 2560x1440
  Performance leaves Enhanced at full size under 0.91, Quality leaves Ray traced
  under 0.84 and goes to 2/3 over 1.42.
- For the look measured, at the output it was measured at, the fit holds what
  was timed. For another look or another output it rests on the M6's times,
  which is why the document says to measure at the size one plays at.
- The demo's first 360 frames are timed, not all 688 that the table's rates
  are over. For Ray traced at 1/2 the first hundred took 91 ms against 106
  for the run (TASK354), 14 percent less; for Enhanced the 360 take no less
  than the rate says (above).
- Ray traced against Enhanced on another GPU: a GPU without ray tracing in
  hardware (before family 9) loses more on Ray traced, so its speed from
  Enhanced is too high for that. It matters only where Ray traced at 1/2 is
  within 33 ms at all, HDR's time in it: at a speed of 0.85 and more at
  2560x1440, and in small windows at less.

**After it** the settings are the player's again (the renderer restarts again
where it had), the demo loop goes on from where the demo is, or the game that
it ended is gone, as the page had said, and the page opens again on the item.
A connection or a game that the player began meanwhile is not ended.
Nothing else is written: the presets say "pick it again to fit". The Escape
key, a controller's menu button, the touch menu button and a tap all reach
`M_Menu_Main_f`, which stops the measurement in place of opening the menu.

**Warm devices.** The item can be run at any time and says so. The menu does
not offer it by itself after play below the target: nothing watches the frame
rate in play today, and a low rate there has other causes (a cap, low power
mode, a server), so it would need a clock over minutes of play, a rule for
those causes and a place to say it. That is not a few lines.

## The menu

The first word of `vid_preset_saved` has the look that was chosen
(`preset=1:1:0.5`: the preset, `r_presentation`, `r_metalfx_scale`, and since
[TASK385](TASK385.md) `preset=1:effects:0.5`; `:hdr` after
it where Quality turned HDR on, [FIX534](FIX534.md)). The item
compares the cvars with that look, so a new window size does not make the
preset Custom. When another look would fit now, the line says "pick it again
to fit", and the item moved away and back counts as a choice. The word has
values, not a place in the list, so a changed list does not give it another
meaning; a look that is no longer there reads as none. The word of an older
build, `preset=1`, still names the preset; an older build finds the player's
values in a new save, and only does not know the preset.

Two presets can be the same look (every one without ray tracing). The word
tells them apart; without a save the first that fits is shown.

A preset that was in force under an older build may read Custom, or as another
preset whose look it happens to hold, until it is picked again: its values are
another look now.

"fit to this Mac" is greyed under a look at full size: it has no scaler, so
the optimizer has one size and would end the game to time it.

**A size that a server set.** A server's line can write `r_mode` and restart
the renderer, and a preset picked in that small frame would be saved as the
player's, far too heavy for their own size. So when the renderer started with
a server's value in one of `r_mode`, `r_customwidth`, `r_customheight`,
`vid_fullscreen`, `vid_highdpiaware`, `vid_displayindex` and `vid_rate`, the
size counts as not known until it starts again without one: the fit takes
5120x2880, or the frame if that has more pixels (at 6016x3384 the M6 does not
hold 60 with Enhanced at 1/2, which 5120x2880 would give), and the line does
not say "pick it again". A server's write that no restart followed does not
count: the frame is still the player's. `vid_rate` is there because it picks
between two modes of one size in points that may differ in pixels.

**A limit.** A video mode chosen in the same "apply" is not counted: the look
is for the frame as it is when the preset is written. The line says so
afterwards.

**After the game was quit** nothing says any more that a server had a hand in
the size: its `r_mode` is not saved and the player's own from before it is
gone from `config.cfg` too ([FIX158](FIX158.md)), so the next start has the
engine's default mode, with no mark. A preset picked then is fitted to that
frame, which may not be the size that the player had.

**What the lines say.** "30 fps, as Balanced; speed guessed": two presets are
the same look here, and what the fit rests on. The M6's table counts as
measured. While a preset is chosen and not written yet, a device without ray
tracing or the temporal scaler says that in place of the other preset's name:
the 40 characters do not hold both.

## Checks

`tests/unit/test_vidrules.c` (`vidrules_gfx_*`): the order of the list, the
fit over every look, preset, scaler mask, with and without ray tracing, 14
speeds and 11 sizes, the documented tables, the save's word.
`tests/unit/test_gfx_saved.c`: `gfxleave_a_preset_stays_when_the_size_changes`
`gfxleave_reads_the_save_of_an_older_build` and
`gfxleave_a_server_does_not_choose_the_size`, the three `gfxleave_a_servers_*`,
and the tests of TASK354 to TASK368 with the new looks.
`tests/menu/videomenu_test.c`: the page.
`gfxleave_a_servers_size_names_no_twin`: a preset in force is compared by the
look it was picked with. Part 2: `vidrules_gfx_speed_*` and `vidrules_gfx_presets_that_share_a_look`;
`optimize_speed_*` in `tests/unit/test_optimize.c` (the look, the restore over
22 cvars, the bound, every way to stop it, the refusals, a server's lines
before and during it, the player's connection). FIX536, in
`tests/unit/test_vidrules.c`: `vidrules_gfx_times_are_the_measured_ones`, the
table against the rates at both sizes and with HDR, and the tests named above;
`vidapply_a_measurement_waits_for_the_restart` in
`tests/unit/test_gfx_saved.c`; `cvar_borrowed_keeps_what_the_server_replaced`
in `tests/unit/test_cvar_source.c`; the item in
`tests/menu/videomenu_test.c` (`test_graphics_speed`); the menu key in
`tests/menu/menukey_test.c`; the union of the GPU's times in
`tests/metal/rm_host_test.c`.

`mir_cap` in `tests/check-ref-metal.sh` (the menu's copies of renderer rules)
went from 27 to 29: `VidRules_GfxTime` and `VidRules_GfxFit` take a float, the
speed of the GPU from the menu's own table. They read no cvar of the
renderer's and copy no rule of it, so both are exempt with that reason.

## Not measured

No rate was taken for TASK374 itself; the rates of 2026-12-26 are in
[the list](#the-list-of-looks), and what has none is marked there.
`scripts/bench/presets.sh --take-screen
HEAD` times the four looks that matter on the M6 at 5120x2880 and the stock
look with nothing on (`performance`, `balanced`, `quality`, `enhanced-1` and
`stock`), and Ray traced at 1/2, 2/3, 3/4 and full size (`raytraced-0.5`, `raytraced-0.67`,
`raytraced-0.75` and `raytraced-1`). Its `quality` is Enhanced at 3/4, which was
Quality on the M6 at this size before FIX536 and is `enhanced-1` now. Other than
at these two sizes nothing was timed on the M6, and no other GPU was, no phone
or tablet among them (#1612). Nobody has looked at the frames.

Six of TASK354's nine cases are gone by name, because each timed a value that
no preset has now:

- `quality-0.67`, `quality-0.75` and `quality-1` are back as `raytraced-*`,
  with the settings they were measured with (at full size the temporal scaler
  is on, which the look leaves off): Quality on the M6 is Enhanced at this
  size, and part 2 needs three drawn heights for the card's first criterion.
- `performance-spatial` and `performance-a0` (Stock at 1/2, with the spatial
  scaler and without anisotropy) and `stock-a16` (Stock at full size, only
  anisotropy 16 on) are dropped: no look is a scaled Stock one, and every
  preset has the textures, the models and anisotropy 16 on together.

`balanced` kept its name and was Ray traced at 1/2; `raytraced-0.5` times that
look now.

`optimize speed` itself has run on one device with ray tracing, the M6, and on no
iPhone or iPad. The development machine is a virtual one without it.
There a scratch build with the ray tracing and scaler refusals taken out ran
it in a window, to see it start, stop and restore, not for its rates (without
ray tracing the look is drawn as Stock): from the demo loop, over a game,
under Retro with both restarts, and stopped with Escape. The settings came
back each time, and so did the page. A demo loop went on, and a stopped run
kept the earlier speed.
