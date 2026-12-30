# TASK408: one command plays each map of the game through a build

Card: TASK408 (#1770). `scripts/play-maps.sh`; how to run it is in its header and in
[`doc/070_packaging.md`](../../doc/070_packaging.md), "Making a release". The self-test is `tests/check-play-maps.sh`.

## Decided

| What | Why |
|---|---|
| The table of the levels and exits is in the script, and is compared with what `listmaps` says, both ways | a map that is missing from the game's data is red, and so is one that nobody put into the table |
| "The player is back" means: the same map, within 24 units of the saved place, and the same direction within 5 degrees. Before the load the player has to be somewhere else | in a narrow place the player may not get far, but turns too. So a load that does nothing is red |
| Each map has a save of its own name | a save that was left from the map before would hide one that was not written |
| The films between the units are not played: the game gets the `.pak` files and `demos/demo1.dm2`, and a film that is not there ends at once. The engine still goes through the film's end to the next level | that is what `link_data` of `scripts/mac-run.sh` gives. The level that the engine puts into `nextserver` is compared with the table; then a file of commands takes its place, since no command may wait behind a film |
| In `base2` shells are left behind, and the save on the return has to hold more of them than a fresh `base2` | so the level was kept, and not made anew |
| The game gets SDL's sound driver `dummy`, besides a volume of 0 | nothing reaches a loudspeaker, and the sounds are loaded and mixed also on a Mac without a sound device |
| Full screen: the settings are looked at before each start, the command line names the window, and the game's own line `Setting mode` is read after it | the first start of the Mac app without settings fills the screen. One start in another window ends the run |
| The folder for temporary files is refused when somebody else can write to it, or to one above it (`sv_parents` of `scripts/lib/supervise.sh`) | the script removes its own folder at the end. A link that somebody put in its place would lead that into another folder |
| The functions for the game's data, the player's own files, the files of commands and the pictures are read out of `scripts/mac-run.sh` and `scripts/check-mac-download.sh` | no second copy. When one of them has another name there, the script does not start; `tests/ci-map.txt` runs the self-test when those files change |
| When the script itself is killed, the process supervisor sees it and ends the game | seen in the self-test with a copy whose Ctrl-C did not stop the supervisor: the game was gone too |

The harmless lines of the console are a table in the script, each with its reason. `docs/runbook/TASK382.md` counts the maps
with the two skins of the tank; more about those is under "Limits".

## Shown

The script of commit b06b065a6, on 2026-12-30, on the virtual Mac of the development host, which has no ray tracing, with the
app of `make macos-app` and the full game, `--preset quality`. Its last lines:

```
ok    q2dm8     drawn, saved and loaded
ok    campaign  39 levels, entered 52 times, with a save and a load in each of 10 units
ok    again     the last save of the campaign, in a new start
ok    your settings and saves and the game folder are as before
50 starts, 57 saves, 58 loads, 0 failed, 6 minutes
```

Status 0. Above them the 47 maps are `ok`. The first lines say `version 1.0.0`, the GPU, `ray tracing: no` and
`preset=2:off:1`: without ray tracing the preset Quality draws the look "Stock".

With earlier states of the script, on the same Mac:

- `--preset performance` (commit 7ce592994) and no `--preset`: 50 starts, 57 saves, 58 loads, nothing failed, 6 minutes each;
- without `--app`, with the game in `release/` and `--preset balanced`: Ctrl-C typed in a pseudo-terminal in the third map.
  Status 130, no game left and no temporary folder. The same with its output going to `head -3`, three times;
- a folder with `pak0.pak` alone: `FAIL  maps      the game does not have q2dm1 q2dm2 q2dm3 q2dm4 q2dm5 q2dm6 q2dm7 q2dm8`.
  It was stopped after `base1`.

The self-test was run on 36 copies of the script of commit b06b065a6, one part taken out of each: 35 were red. The one that stayed
green has no stop for the game in its clean-up, which is the row about the supervisor in the table above.

## Beyond the card

- `--preset`, with a check that the game took it: without it no Mac draws ray tracing here.
- The first lines of the output, with the version, the GPU, whether it has ray tracing, and the look of the preset: so that
  whoever reads the result knows what was drawn.

## The release 1.0.0

Before there was this script, scratch scripts did the same and more for commit 1e30bb4f8, on the same Mac on the same day:

| Run | Starts | Maps | Saves | Loads | Failures |
|---|---|---|---|---|---|
| each map alone, preset Performance | 48 | 47 | 47 | 47 | 0 |
| each map alone, preset Quality, with Metal's validation on | 48 | 47 | 47 | 47 | 0 |
| each map alone, preset Performance, sounds mixed for a device that plays nothing | 48 | 47 | 47 | 47 | 0 |
| one game through the campaign, twice in one program | 1 | 39, entered 104 times | 25 | 20 | 0 |
| a new start: the last save, then that of the first unit | 1 | 2 | | 2 | 0 |
| the end: `end.cin` and the last picture | 1 | 1 | | not judged | 0 |
| new game, intro, death, autosave, in two starts | 2 | 2 | 0 | 4 | 0 |
| a start without a command: logo and demos, 150 seconds | 1 | 2 demos | | | 0 |
| together | 150 | | 166 | 167 | 0 |

The script does the first, the fourth (one round, without the films) and the first half of the fifth. Sounds are mixed as in the third.

## Limits

- What it does not show is in the manual: the films, ray tracing without `--preset quality` or on a Mac that has none, sound that
  is heard, the menus, a death and the rest.
- No Mac with ray tracing has run it. There a line of the console may sound like a fault and be harmless: then it needs a row in
  the table, with its reason.
- A line that sounds like a fault is found by a list of words. A fault that is told in other words is not named.
- A skin that is missing is not named. The game says so only with `r_validation 1`. That was tried, and left out: with the preset
  Quality the full game then names four in the first 34 maps, where the trial was stopped. `players/male/grunt.pcx` and `grunt_i.pcx` are missing because the
  script gives the game no `players` folder. The two of the tank commander, with `..` in their names, are refused by
  `FS_FOpenFile` since FIX170: in `jail4` a build without that check loads both.
- With the free demo it is red, since that has other maps.
- The bound is one for each start: 60 seconds, and 900 for the campaign.
