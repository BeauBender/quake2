# The MetalFX report (TASK114)

`scripts/metalfx-report.sh` makes a local HTML report that compares every MetalFX option the
renderer on this Mac supports. The owner chooses the scaler, the denoiser and whether frame
generation is offered from it, on the M6 and on modest hardware. The report holds frames made from
game data, so it stays on the machine that made it: the generator refuses an output path inside a
git work tree, through a symbolic link at any component, or that it cannot write, and nothing from
a run goes into the repository, an issue, a pull request or a release (the pull request of a
change to the generator carries numbers only).

"Inside a git work tree" means a `.git` entry at the output path or at any directory above it
(or `git rev-parse` saying so from the deepest directory that exists). A work tree that is
separated from its git directory (`core.worktree`, or a bare repository used with `--work-tree`,
as some dotfile setups do) leaves no mark on its own path, so the generator cannot see it: keep
`--out` away from such a tree yourself.

**Run it** (macOS with the Xcode tools; nothing else is installed):

```sh
make client game ref_metal
scripts/metalfx-report.sh run --out <a folder outside every repository> --basedir <game data>
```

`--runs N` (default 5) is the number of `timedemo` rounds, `--gpu-runs N` (3) the rounds that
read the GPU times, `--size WxH` (1280x720) the window, `--every N` (30) the capture cadence of the quality
records, `--scenarios a,b` and `--only id,...` narrow it. The cadence must be one that
`scripts/pins/text/demo1.dm2-every<N>.txt` exists for (1, 30): `scripts/pins.sh` refuses a record whose demo frames
draw text that file does not declare, and a cadence without a file declares none, so a record fails as soon as a captured frame holds any text (the demo draws some). Pause other work for the run: it alternates the native run and every option run by
run, and records the `uptime` load average at each start and the engine commit.

**What it does.** It asks the engine, not a log line, what exists: one run with nothing set and
the console command `cvarlist` gives the cvars the engine has (and `r_metalfx_modes`, the bit set
of supported modes); an option runs only when every cvar it sets is in that list and, for
`r_metalfx`, its mode is a bit of `r_metalfx_modes`; then a second run with the option set asks
`cvarlist` again, and the option is kept only when each value reads back as asked. The option
table is `scripts/metalfx-report/options.tsv` (id, label, scenarios, `cvar=value` list): the rows for
`r_rt_denoiser` (`den1`, `fx3-s50-den1`, `den2`, `den2-s50`: the default denoiser alone and under the scaler, and
the denoised scaler alone and at 0.5) are there already and appear on a host once the engine has that cvar, with no
change to the generator. A scenario runs when every `r_rt_*` or `r_metalfx*` cvar its file sets exists (the others,
such as the software renderer's, are harmless to ref_metal), so the `rt-*` scenarios appear with the
ray-traced effects. For each option and scenario:

- `timedemo` fps over N alternated runs, as a range (no validation layer, so the layer's cost
  is not in the number);
- the GPU time of the frame (the sum of its `gpu_ms` lines, `MTL_GPU_TIME` in `doc/040_cvarlist.md`) and of the scaler pass
  (`metal_stats`), as a range of per-run medians, and the internal and output size;
- the quality against the same renderer at native size with `r_metalfx 0`, over the frames of
  one seeded record (`PINS_SEED`, `MTL_DEBUG_LAYER=1`, a scratch `PINS_STORE`): `framediff`'s
  score and bad fraction, and the structural measure SSIM of `scripts/metalfx-report/ssim.c`
  (luma, 8x8 windows every 4 pixels; 1 is identical);
- matched crops of one frame, the same window for every option, the window being where the
  first option differs most from native.

What no hook gives is written "not measured here" in the report with the hook that would give
it: the input-to-present delay, the presented frame rate and the interpolator's GPU time (frame
generation is not built yet), the shimmer and ghosting of a still camera (the harness's cadence
does not capture consecutive frames), and generated-frame crops.

**Output.** In `<out>`: `metalfx-<host>-<date>.html` (one self-contained file, images as base64
PNG, no external script, font or link; the generator checks that and refuses to write one that
has any) and the folder `metalfx-<host>-<date>/` with the plain-text results: `meta.tsv`
(host, device, family, `r_metalfx_modes`, commit, uptime at start and end), `results.tsv` (one
row per option and scenario), `skipped.tsv` (what did not run and why) and `crops/`.

**Merging hosts.** Copy another host's results folder (not its HTML) to this one and pass it:

```sh
scripts/metalfx-report.sh run --out <folder> --basedir <game data> --other <that host's results folder>
scripts/metalfx-report.sh report --dir <this host's results folder> --other <the other's> --html <file>
```

The second form rebuilds the page from existing results without an engine.

**Chunks of one run.** A run split so that no call holds the host lock for more than 20 minutes
(`--scenarios a,b` per call, each call with an `--out` of its own, since one results folder is
made per host and day) is combined by `report` with one `--dir` for each chunk, no hand merge:

```sh
scripts/metalfx-report.sh run --out <out>/c1 --basedir <game data> --host-name <host> --scenarios rt-ao,rt-ao-entities
scripts/metalfx-report.sh run --out <out>/c2 --basedir <game data> --host-name <host> --scenarios rt-water,rt-water-entities
scripts/metalfx-report.sh report --dir <out>/c1/metalfx-<host>-<date> --dir <out>/c2/metalfx-<host>-<date> --html <file>
```

`report` refuses (exit 3) a chunk of another host, engine commit, tree state, device, size, seed,
run count or build check, and a row (option and scenario) that two chunks both hold; nothing is
averaged or chosen between chunks. Chunks are split by scenario, never by `--only`, because every
chunk runs the native row of its scenarios. The merged page has the crops of every chunk, and its
rows are those one full run gives ([FIX86](FIX86.md)). The other host's
numbers show beside this host's, per scenario and option, and an option that host could not run
shows its reason; images come only from the host the report is built on. A results folder is
validated when read (a regular file, header, column count, every number, option and scenario
names that are plain names, a known status), and a malformed one is an error.

**Reruns and the engine's own state.** Every engine run starts from the engine's defaults: the
generator moves the binary's `baseq2/config.cfg` aside to `config.cfg.mfx-saved` for the whole
run, removes what the previous run saved before each engine run, sets first, to its default,
every cvar an option sets, every gating cvar a scenario sets and each `r_rt_*` or `r_metalfx*`
cvar the probe's `cvarlist` marks as archived (the `*` column; only an archived cvar can be
carried by `config.cfg`), and puts your file back at the end, also after an error, Ctrl-C,
SIGTERM or SIGHUP. The cvars a run sets do not go on the command line (the engine stops at 128
arguments, and a `+set` costs three of them): the generator writes them as `set name value`
lines into `mfx-run.cfg` in the binary's `baseq2/` for that run, runs the engine with one
`+exec mfx-run.cfg`, and removes the file with the held `config.cfg`. Only the window, renderer,
sound and display-sync cvars stay on the command line. A name or value that cannot be one console
token (a quote, a semicolon, a newline, a space) refuses the run, naming its cvar. `plan` prints
the argument count of the largest engine command line of any run (a timed run, a probe or a record) and its kind;
`run` refuses a scenario whose own record (the native one) would go over the limit, and skips, with
the reason in `skipped.tsv`, an option's row whose record would: `scripts/pins.sh` passes every `set` line of
the record's scenario as three words (45 words of its own, 128 in all), so the generator keeps only the last
`set` of a cvar in that scenario, an option's `r_metalfx` over the scenario's own costing nothing. See [FIX86](FIX86.md).

A record that fails, or that `pins.sh` refuses since something was not drawn, costs its option's row (`error`, with the
reason) and not the scenario's others; without the native record the scenario has none. `r_metalfx 3` in a scenario with no
ray-traced effect runs as 2: that is measured as before, the scratch scenario naming the engine's line for it. An option whose
probe logs that the device does not support what it sets is skipped with that line ([FIX365](FIX365.md)).

Some failures cost the whole scenario: every row of it, the native one and those already measured too, is `error`. One
failure of one option is enough. They are:

- a timed run or a GPU run that does not execute its console script, prints no timedemo line or is stopped at `--timeout`;
- a GPU run whose log holds no frame line (`ref_metal: gpu_ms ... frame`), or a `gpu_ms` line that cannot be read;
- a record that is itself stopped at 900 s. The engine may take 600 s of them, and an engine that is stopped at its 600 s is a
  failed record, which costs its option's row alone;
- a record whose frames are not the native record's, by their numbers;
- a frame that cannot be read, or that `framediff` or `ssim` cannot compare.

A scenario can be named that sets `r_metalfx` or names a line of the engine itself. The scratch scenario names the line of
mode 3 where its cvars ask for `r_metalfx 3` and turn on no ray-traced effect, and nowhere else, whatever the scenario's own
file names, so `world-metalfx3` is measured with every mode. Where it would have to name that line and the scenario names
another one, the option is skipped before the first run, since `scripts/pins.sh` takes one line. This is the generator's own
reading of the cvars. With the sun as the only effect, a GPU with ray tracing logs the line only on a map with
under 2 % sky or with the sun's development view on (`r_rt_sun_show`, [FIX370](FIX370.md)). `demo1.dm2` has more sky and no scenario turns that view on, so the mode 3 rows of `rt-sun`, `rt-sun-half` and `rt-sun-stage1` are
measured. For `retro`, `retro-filter` and the `rtprimary-`
scenarios the rows do not compare the modes. The verdict of each scenario is in [FIX368](FIX368.md).

**One run per engine binary at a time.** The generator holds a non-blocking exclusive lock on
the binary's `baseq2/` folder and on this checkout's `scripts/pins/scenarios/` folder for the
whole run, and a run that cannot take either is refused with exit 3, naming the one it found held.
The locks are on the folders themselves, so no lock file is made and nothing becomes untracked.
Without this, a second run would take the first run's saved `config.cfg` for a killed run's and
lose it.

**After a kill.** A SIGKILL or a power cut cannot be caught. It leaves your file at
`config.cfg.mfx-saved` (and the run's own `config.cfg` beside it, if the engine had written
one). Under the lock a `config.cfg.mfx-saved` can only be a killed run's, so the next run puts it
back before it does anything. When both files exist, neither is deleted: the newer `config.cfg`
is kept as `config.cfg.mfx-newer` (`.1`, `.2` when that name is taken), the saved one becomes
`config.cfg`, and the run says both names; merge what you want from the kept one by hand.
SIGTERM, SIGHUP and Ctrl-C during a quality record also end the engine `pins.sh` started (it runs
in a process group of its own, which is ended). `--replace` empties the earlier run's `crops/` and
result files, and a crop is embedded only for a row that ran. The freshness check and the commit
in `meta.tsv` are those of the tree the binary is in (`<tree>/release/quake2`, run through
`--bin` or `PINS_BIN` too); a binary outside such a tree is not checked, is recorded with the commit
`unknown`, and the generator says so. The scratch scenarios the quality records need are written to
`scripts/pins/scenarios/mfxr-*.cfg` (pins.sh reads scenarios only from there; git ignores them) and
removed when the run ends or at the start of the next.

**Self-test.** `tests/check-metalfx-report.sh` (in the gate) needs no engine and no game data.
It feeds synthetic results, synthetic TGAs and a fake engine, in a scratch directory with the
caller's `GIT_*` variables and git configuration removed, and then runs every assertion against a
mutant of the line it covers.


## The M6 report

One run on the M6 (Apple M6, family apple5, `r_metalfx_modes` 31), 2026-11-29. The engine is
`c2cd6e97` (the report's `commit`, a clean tree, build checked: the `task114-m6` branch with the main and
TASK113 slice 2 merges, which builds `r_rt_denoiser 2`), at 1280x720, 5 `timedemo` rounds and 3 GPU
rounds, seed 1, `--every 30`, run in 29 chunks of at most three scenarios (two from the sixth chunk on,
since the fourth, of three, took 22 minutes), each chunk its own `--out` and its own call, the host lock
off (`BENCH_LOCK=0`) and no pre-warm. The report is local to that machine, in a local folder outside
every repository; it is not in any repository, issue or pull request. The M1-family report is not
required: decision 0014, item 4, "No card needs an M1-class Mac".

**Counts.** 875 rows (one per option and scenario), 63 scenarios (every scenario file in
`scripts/pins/scenarios/`, none left out), 0 errors, 4 skipped rows. 16 options are defined: the 12
`r_metalfx` rows run on all 63 scenarios, and the 4 denoiser rows (`den1`, `den2`, `den2-s50`,
`fx3-s50-den1`) on the 15 `rt-*` scenarios, so 63 native rows + 756 + 56 = 875.

**Skipped (from `skipped.tsv`).** `den1`, `den2`, `den2-s50` and `fx3-s50-den1` on `rt-all-h`, each
with the reason "the record would put 129 arguments on the engine's command line (the limit is 128)".
`scripts/pins.sh` puts each `set` line of a record's scenario on the engine's command line as three
words (45 words of its own, 27 lines of `rt-all-h`), and the engine takes 128: those four rows add a
28th cvar. The generator skips an option's row whose record cannot fit, with that reason, and still
refuses a scenario whose own record (the native one) is over. It keeps only the last `set` of a cvar
in the record's scratch scenario (the later one wins anyway), which is what lets the other twelve rows
of `rt-all-h`, whose option sets cvars the scenario already sets, fit (126 words; 132 before). Nothing
else was skipped; every option ran where it applies. An earlier try of this run's tenth chunk had all
17 `rt-all-h` rows in error (the 129-word record of `den1`, which the generator's own count, 42 fixed
words where there are 45 since `con_notifytime` joined the driver `set` pairs, had put at 126), and
was rerun with the corrected count; that chunk is not in the report.

**Denoiser rows.** `den1` is `r_rt_denoiser 1` alone, `den2` is `r_rt_denoiser 2` alone, `den2-s50`
adds `r_metalfx_scale 0.5` and `fx3-s50-den1` is `r_metalfx 3` at 0.5 with `r_rt_denoiser 1`. The
`metal_stats` lines of a timedemo of each (rt-ao and rt-shadows on), taken beside the run:

| row | stats line `denoiser` | stats line `metalfx` |
|---|---|---|
| `den1` | bilateral (`r_rt_denoiser 1`) | none (no scaler) |
| `den2` | MetalFX (`r_rt_denoiser 2`), in place of the accumulation and the bilateral pass, the scaler runs as temporal denoised | temporal denoised, input 1280x720, output 1280x720 |
| `den2-s50` | as `den2` | temporal denoised, input 640x360, output 1280x720 |
| `fx3-s50-den1` | bilateral (`r_rt_denoiser 1`) | temporal denoised, input 640x360, output 1280x720 |

At `r_rt_denoiser 2` `r_metalfx` reads 3 while an effect is on, so `den2-s50` and `fx3-s50-den1`
differ only in the denoiser that runs before the scaler, and their quality numbers are the same to
the fourth decimal. No change to `mfx.py` was needed to run these rows: they are two lines of `options.tsv`.

**The `-interp` rows are not frame generation.** Their quality numbers equal their twins' without
`-interp` in every scenario, as in the earlier run: frame generation is not built in `ref_metal`. The
card's frame-generation measures (input-to-present delay, presented frame rate, the interpolator's GPU
time) are not measured; the generator's not-measured list says why.

**Quality.** Median over the scenarios an option ran on, and the worst scenario. framediff score
and bad fraction are framediff's against the same seeded record at native size (`r_metalfx 0`, 0 is
identical); ssim is `scripts/metalfx-report/ssim.c`'s (1 is identical).

| option | scenarios | score, median / max | bad fraction, median / max | ssim, median / min |
|---|---|---|---|---|
| `fx1-s75` | 63 | 0.0037 / 0.0125 | 0.0562 / 0.4644 | 0.9814 / 0.9169 |
| `fx1-s50` | 63 | 0.0045 / 0.0156 | 0.0896 / 0.4702 | 0.9708 / 0.9019 |
| `fx1-s34` | 63 | 0.0059 / 0.0209 | 0.1391 / 0.5651 | 0.9498 / 0.8366 |
| `fx2-s75` | 63 | 0.0025 / 0.0093 | 0.0455 / 0.4644 | 0.9863 / 0.9177 |
| `fx2-s50` | 63 | 0.0035 / 0.0136 | 0.0932 / 0.4702 | 0.9738 / 0.9019 |
| `fx2-s34` | 63 | 0.0052 / 0.0198 | 0.1387 / 0.5468 | 0.9529 / 0.8355 |
| `fx3-s75` | 63 | 0.0036 / 0.0093 | 0.1200 / 0.4644 | 0.9823 / 0.9177 |
| `fx3-s50` | 63 | 0.0048 / 0.0136 | 0.1723 / 0.4702 | 0.9685 / 0.9019 |
| `fx3-s34` | 63 | 0.0061 / 0.0198 | 0.2163 / 0.5468 | 0.9498 / 0.8355 |
| `den1` | 14 | 0.0000 / 0.0028 | 0.0000 / 0.0407 | 1.0000 / 0.9842 |
| `den2` | 14 | 0.0031 / 0.0047 | 0.1786 / 0.2634 | 0.9876 / 0.9626 |
| `den2-s50` | 14 | 0.0051 / 0.0066 | 0.2937 / 0.3063 | 0.9662 / 0.9347 |
| `fx3-s50-den1` | 14 | 0.0051 / 0.0066 | 0.2936 / 0.3063 | 0.9662 / 0.9347 |

The three `-interp` rows repeat `fx1-s50`, `fx2-s50` and `fx3-s50` and are left out. The denoiser rows
ran on 14 scenarios (the fifteenth, `rt-all-h`, is the skipped one). `den1` is the default denoiser
with the scenario's own `r_metalfx`, so it equals native (ssim 1) wherever the scenario leaves
`r_metalfx` at 0; the one exception is `rt-all-metalfx2` (0.984), which sets `r_metalfx 2` itself.

**Timing is information only.** The fps, frame-time and scaler-time columns of the report were taken on a shared, loaded host and are
not a measurement (decision 0014, item 3). The one-minute load average read 1.25 to 9.39 (median 2.96)
at the starts and ends of the 29 chunks and 1.25 to 14.10 (median 3.99) at the 4,375 timed runs, with
other lanes and the self-test of this card running beside it. Timing is taken in the owner's quiet window under #835.
