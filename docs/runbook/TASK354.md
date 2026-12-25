# TASK354: three graphics presets in one menu item

Card: #1423. The code half: the item, its table, its actions and the docs.
The timing half: one command that times the presets, which has not run
against the game yet, and figures taken before it was written, on the M6 on
2026-12-23, with the same nine cases as they then were. The owner's look at a
frame of each preset comes later.

**[TASK374](TASK374.md) replaced the presets' values.** A preset is a target
frame rate now, and its values come from a list of looks. The table, the
functions `VidRules_GfxMatch` and `VidRules_GfxValue` by preset, the
fallbacks and the nine cases below are as they were before it; the menu's
item, its actions, the save and the rules on a run still stand.

## What was built

- One table, `gfx_rows` in `src/client/menu/vidrules.c`, one row per cvar,
  one column per preset; a timing run changes numbers there and nothing
  else. Two cells are placeholders, each marked with a comment: Quality's
  `r_metalfx_scale` 0.75 and Performance's `r_anisotropic` 16.
- The rules, pure, in `vidrules.c` (`VidRules_GfxValue`, `VidRules_GfxMatch`,
  `VidRules_GfxPreset`, `VidRules_GfxSaveText`, `VidRules_GfxSavedValue`):
  without ray tracing (`r_rt_available 0`) Balanced and Quality write
  `r_presentation 0` and the item's status says "no ray tracing: stock
  light" (decision 0014: nothing greyed for speed). Off Metal the item is
  greyed with its reason.
- The menu (`src/client/menu/videomenu.c`): "graphics preset" is the first
  item of the video page, "preset actions..." the second. "apply" writes
  the chosen preset (`GfxApply`; until TASK368: now `GfxLeave`, as the page
  is left, and not over an item moved after it) after every item of its row,
  which since slice D of [TASK335](TASK335.md) write as they move, so its row
  stands. The renderer, the video mode and fullscreen, which are in no row,
  wait for "apply". The page's one `vid_restart` is asked for it only when
  the renderer does not run a restart value ([FIX444](FIX444.md)).
  The player's own values go to `vid_preset_saved` once, before the first
  preset is written (`GfxSave`); a player who never moves the item
  gets no write. `M_Init` registers `vid_preset_saved` archived, so the
  save is written again at every quit. A server's line may not set it
  (`cvar_playeronly`), and a table value a server wrote is left out of
  the save.
- "preset actions...": "restore my settings" (the table's cvars only,
  numbers only: a server cannot set the save, but the read-back stays
  strict all the same), "fit to this Mac" (`optimize_rank resolution`,
  then `optimize run fitted`, then the player's own `optimize_rank` set
  back once the run has read it, but not when a server wrote the rank;
  armed by a first select; the optimizer's result screen keeps the size
  only on "keep"), "upscale textures..." (opens the existing upscale
  page, the only place that may fetch VideoToolbox's model, decision
  0013), and "import MD5 models" with its "re-release pak0.pak" field
  (`import_md5 "<path>"`; a path with a quote or a control character
  runs nothing).

## Placement

At the smallest virtual height, 240, the iOS video page now has 19 rows.
On every platform, not only iOS, the first row starts at 34 and the gap
before "renderer options..." is one row, not two, so the first row is below the banner (42) and the last ends
above the status bar (232); `test_the_banner_is_clear_of_the_items`
checks the banner and the screen's bottom on both builds.

## Checks run (no engine, no window)

- `make test TEST_ARGS=vidrules_gfx`: red first (the eight functions
  undefined at link), then `yq2test: 4 tests, 0 failed`.
- `tests/check-video-menu.sh`: red first (`no menu item named "graphics
  preset"`), then ok on the desktop and iOS builds
  (`test_graphics_presets`).
- `tests/check-menu-audit.sh`, `tests/check-cvar-docs.sh`,
  `tests/check-include-edges.sh`: ok.

## The command

```sh
export BENCH_Q2_BASEDIR=/path/to/quake2     # holds baseq2/
scripts/bench/presets.sh --take-screen HEAD
```

It runs the nine `scripts/bench/cases/preset-5k-*.case` files, or the ones
named after the commit, inside one hold of the bench lock and prints one
table. It needs:

- a bare-metal Mac with ray tracing and MetalFX's temporal scaler, a display
  that can show 5120x2880, the screen unlocked, and nobody at the keyboard:
  it takes the whole screen for about an hour (an estimate: the run below
  took 32 minutes with its ray-traced runs cut at 60 seconds). By its bounds
  it can take 3.6 hours after the build: for each case a pre-warm of 60 s and
  three runs, each with a wait of at most 120 s for a quiet Mac and a wall of
  100 s, or 640 s for a ray-traced case;
- game data in one folder: the `pak` files, the textures that
  `upscale_textures` writes and the re-release's MD5 models. A Balanced or
  Quality case without the last two runs all the same, on the stock ones.
  Nothing refuses that, so look for "drawn from its MD5" in a run's log
  (`BENCH_Q2_LOGS` keeps the logs).

The table has the rate of each run and, as medians of the three, the time of
a frame, the frames presented a second (`metric.presented_rate`), the size
drawn and the GPU's clock. It has no GPU time of a frame, since no run
without `MTL_GPU_TIME` has it; the `rtcost-5k-*` cases
(`doc/100_renderpins.md`) are the ones for that. The presented rate is counted
from 0.1 s after the first frame (`metal_rate_start`): the stock look plays
the whole demo in less than the default 1 s, so on 2026-12-23 it had no such
rate.

The cases set `metal_stats 1`, without which the renderer prints neither the
presented rate nor the frames without a drawable. Any value but 0 also puts a
MetalFX scaler's pass in a command buffer of its own and cuts the frame's in
two around it (`rmb_fx_set_timing`, `rmb_frame_cut`): that adds no wait, but
what it costs the cases with a scaler has not been measured.

It is a script of its own, not a verb of `bench.sh`: what it adds is the
screen it takes, for how long, which cases, and the columns of a game's
table, and `bench.sh` may name none of these. The lock, the store and every
refusal are `bench.sh`'s, asked through its commands (`baseline runs` is new:
it prints the run files of a baseline).

## What a run must show to count

The rules are in the quake2 adapter, so they hold for every case:

- **Game Mode**, for a case with `game_mode=1` (the preset cases have it): a
  run whose `pre.game_mode` is not `on` is refused. On 2026-12-23 the engine's
  own line said full screen while the game was in a window. `on` says that
  Game Mode was on at some moment of the run, not all through it.
- **A drawable no smaller than the case's size**, for a case with
  `fullscreen=1`. `SetMode_impl` (`rm_main.c`) prints "Setting mode ...
  (vid_fullscreen 1)" before it asks for the window, and
  `GLimp_InitGraphics` (`glimp_sdl3.c`) falls back to a window of 640x480
  and returns success, with no second mode line.
- **A demo that ended**: the timedemo line must come before the TERM, and for
  a case with `frames=` (the preset cases have 688) it must not say fewer.
  `CL_Disconnect` (`cl_network.c`) prints the same line whenever the engine
  leaves the demo, for the frames played so far: at a TERM, at Quit in the
  menu, when the connection drops. The adapter took it for the demo's. In a
  case without `frames=` the last two still pass.

A case, not a run, is refused before the build when its `metric=` is a frame
rate (`fps`, `presented_rate`) or the demo's time (`td_seconds`) and it
sets `env.MTL_GPU_TIME=1`. With that variable the renderer commits a frame's drawing apart from its copy to the
drawable and then waits, at the end of every frame, until the GPU has
finished it (`rmb_frame_end`, `rmb_encode.m`); without it up to three frames
are in flight. Of the 39 cases that set it, the 30 `rtcost-5k-*` ones measure
`gpu_frame_ms` and pass. The other nine were the preset cases, which no
longer set it.

The rule on the TERM reaches cases of other cards. The six `present-*-vsync1` cases
gave the demo 6 seconds, and at 60 Hz it needs 11.5: their stored runs have
269 to 369 of its 689 frames. They give it 22 seconds now, which is a new
case hash, so their stored baselines (60 frames a second, the display's
rate) are measured again when next needed. In the stored timed runs of the
other timedemo cases the demo ended. An engine from before FIX227 (2026-11-28) wrote
its log in blocks, so its timedemo line can follow the TERM line though the
demo had ended: a timedemo run of such a commit that the TERM ends is
refused. One whose engine quits by itself, as in the preset cases, has no
TERM line and is judged like any other.

## The figures of 2026-12-23

One Apple M6, macOS 27.3.1, 5120x2880 full screen with Game Mode on, engine
`1cbcc8f48`, `demo1.dm2` (688 frames), three runs of each case, every run
quiet and without a thermal warning. The values are those of runs 1, 2 and 3.

**The rates were taken with the measuring aid `MTL_GPU_TIME=1`**, under which
every frame ends in a wait for the GPU (above). So they are lower than those
of the same run without it, most of all the fast ones, and compare only with
each other. The cases no longer set it. They are rates of a timedemo without
display sync: a game in play is held to the display's rate by `r_vsync 1` and
to 300 by `vid_maxfps`.

| Case | fps | Frames of the demo | GPU ms a frame, median | GPU ms, p95 | GPU MHz | CPU MHz (`pacc0`) |
|---|---|---|---|---|---|---|
| `stock` | 772.2 / 855.7 / 754.4 | 688 / 688 / 688 | 1.3206 / 1.2575 / 1.3137 | 3.1986 / 4.8695 / 4.348 | 1150 / 1249 / 1216 | 4749 / 4177 / 4211 |
| `stock-a16` | 780.0 / 827.9 / 757.7 | 688 / 688 / 688 | 1.3847 / 1.2952 / 1.3305 | 3.0378 / 3.4317 / 4.4891 | 1303 / 1294 / 1238 | 4148 / 4199 / 4242 |
| `performance` | 113.6 / 122.6 / 116.9 | 688 / 688 / 688 | 5.8564 / 6.2071 / 6.7499 | 6.6507 / 6.983 / 7.2923 | 1643 / 1646 / 1635 | 4191 / 4701 / 4741 |
| `performance-a0` | 124.4 / 124.1 / 124.2 | 688 / 688 / 688 | 6.115 / 6.1957 / 6.1504 | 6.844 / 6.8911 / 6.8206 | 1640 / 1641 / 1644 | 4478 / 4447 / 4505 |
| `performance-spatial` | 298.4 / 299.1 / 296.0 | 688 / 688 / 688 | 6.4302 / 6.4297 / 6.5037 | 7.8969 / 7.7594 / 8.1871 | 1518 / 1516 / 1504 | 4343 / 4331 / 4331 |
| `balanced` | 9.4 / 9.4 / 9.4 | 543 / 542 / 552 | 105.983 / 106.131 / 105.957 | 126.375 / 126.242 / 126.052 | 1726 / 1727 / 1727 | 4549 / 4503 / 4519 |
| `quality-0.67` | 5.9 / 5.8 / 5.9 | 339 / 344 / 339 | 160.909 / 161.08 / 161.006 | 212.516 / 211.366 / 212.044 | 1727 / 1726 / 1726 | 4519 / 4461 / 4480 |
| `quality-0.75` | 4.9 / 5.0 / 5.0 | 290 / 286 / 286 | 197.307 / 197.114 / 197.152 | 236.171 / 232.219 / 233.387 | 1727 / 1726 / 1727 | 4488 / 4468 / 4462 |
| `quality-1` | 2.8 / 2.8 / 2.8 | 165 / 165 / 165 | 348.409 / 348.6215 / 348.4115 | 373.682 / 373.966 / 371.832 | 1726 / 1726 / 1726 | 4421 / 4407 / 4415 |

The table is read from the run files, with `S` the store of that run:

```sh
for c in stock stock-a16 performance performance-a0 performance-spatial balanced quality-0.67 quality-0.75 quality-1; do
	awk -F= -v c="$c" '{ v[$1] = v[$1] " / " $2 } END {
		n = split("metric.fps metric.td_frames metric.gpu_frame_ms metric.gpu_frame_ms_p95 freq.gpu.mhz freq.pacc0.mhz", k, " ")
		printf "| `%s` |", c; for (i = 1; i <= n; i++) printf " %s |", substr(v[k[i]], 4); print "" }' \
		"${S:?}"/*/*/"preset-5k-$c"/*/set-1/r-*.run
done
```

**The four ray-traced cases rest on part of the demo.** Their runs were sent
TERM after 60 seconds, with 542 to 552 of the 688 frames played for Balanced,
339 to 344 at 0.67, 286 to 290 at 0.75 and 165 at full size. So the four are
not figures of the same frames, and the part they lack is not cheaper: in
Balanced's first run the GPU time was 91 ms a frame over the first hundred
frames and 121 ms over the fifth. Over the first hundred frames alone, the
same part for all four, it was 91, 158, 196 and 343 ms (run 1, from the
`gpu_ms` lines of the logs). The cases now give those runs 600 seconds, which
is only a bound, since the engine quits when the demo ends, and the adapter
refuses a run that is cut short. The changed settings give every case a new
hash, so the command measures all nine again, and the figures above are not
its baselines.

What they say, at 5120x2880 on this one M6:

- **A scaler costs more than it saves for the stock look.** One pass of it
  takes about 2.5 ms of GPU time: the median of the 33 timed passes in the
  logs of a case's three runs (`scaler <n> ms`) is 2.65 ms in `performance`,
  2.53 in `performance-a0` and, for the spatial scaler, 2.52 in
  `performance-spatial`. The stock look draws a whole frame at full size in
  1.3 ms of GPU time, so what half the size saves cannot pay for the pass.
  The GPU ran at 1150 to 1303 MHz in the stock cases, below its top clock of
  1735, so 1.3 ms is not the least that the stock look can take. The rates,
  with the aid, were 780 frames a second without a scaler (`stock-a16`), 298
  with the spatial one and 117 with the temporal one.
- **A frame's GPU time is not its length.** It is the sum over the frame's
  command buffers, and buffers that run at the same time count twice, so in
  the spatial case it is longer (6.4 ms) than the frame itself (3.4 ms). In
  Performance the frame is longer (8.6 ms) than its GPU time (6.2 ms). At
  least part of the rest is the aid, under which the CPU's work on a frame
  and the GPU's take turns; the runs do not show how large that part is.
- **Not every frame of the stock look was shown.** 198 to 260 of the 705
  frames of the `stock` runs, and 154 to 209 of those of `stock-a16`, found
  no drawable (`metric.no_drawable`): they were drawn, they count in the
  rate, and they were not shown. In the other cases it was 5 to 32.
- **Anisotropy 16 costs nothing that shows.** With and without it the median
  GPU times differ by 0.02 ms without a scaler and by 0.06 ms with the
  temporal one. Without a scaler the rates overlap; with the temporal scaler
  the median is 117 frames a second with it and 124 without, but its three
  runs spread over 9 frames a second.
- **The Ray traced look does not reach a playable rate at any of the
  scales.** Over the part of the demo played, a frame takes 106 ms of GPU
  time at half size, 161 at 0.67, 197 at 0.75 and 348 at full size. The GPU
  ran at its top clock, and that time is nearly the whole frame (9.4, 5.9,
  5.0 and 2.8 frames a second), so the GPU is the limit and the aid can have
  taken little from these rates.

So the card's table of settings is not confirmed for Balanced and Quality,
and the scaler in Performance does the opposite of its purpose here. This
change sets no new values. Measure the nine cases again first, without the
aid and to the end of the demo. Then, each as a case beside these:

- the look's cost by effect: Ray traced with each effect off in turn, at one
  scale;
- lower scales than 0.5;
- a smaller output size, 2560x1440 pixels (`hidpi=0`), for the stock look,
  Performance and Balanced;
- the same on the other machines that the presets are for.

## The bench tests

`tests/check-bench-quake2.sh`: red first on the adapter as it was (a run
without Game Mode, a timedemo line at the TERM and a fall back to a window
were each accepted, and `game_mode` was an unknown setting), then green. The
rule on the aid was red first too: a frame rate with it was accepted, and
then the nine preset cases were refused, and no other of the 71.

There is a mutant for each rule on a run, for the rule on the aid, and for
six properties of `presets.sh`: the word asked for, the names checked first,
the end at a refused case, a baseline not measured again, the one hold and
the medians. The refusals of `game_mode=1` without `bundle=1` and of `frames=`
without a timedemo, and the script's exit status, have a test and no mutant.
Its quiet marker's four hours, the commit held by its id, the `-` for a value
that a run lacks and the end on an interrupt (143, no table) have neither. A
median rests on the runs that have the value, and the row does not say how
many they are.
The run files' listing is in `tests/check-bench.sh` (`t_store`).

## Open

- The first run of the command against the game: all nine cases without the
  aid, Balanced and Quality over the whole demo. Then values for the presets
  that hold a playable rate.
- The owner's look at a frame of each preset.

Closed since: the presentation item offers Ray traced, and a preset asks
that item's rule for its look ([TASK193](TASK193.md)); without the
temporal scaler it writes the scaler the GPU runs ([FIX439](FIX439.md)).
