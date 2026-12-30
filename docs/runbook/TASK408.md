# TASK408: one command plays each map of the game through a build

Card: TASK408 (#1770). `scripts/play-maps.sh`; how to run it is in its header and in
[`doc/070_packaging.md`](../../doc/070_packaging.md), "Making a release". The self-test is `tests/check-play-maps.sh`.

## Decided

| What | Why |
|---|---|
| The table of the levels and exits is in the script, and is compared with what `listmaps` says, both ways | a map that is missing from the game's data is red, and so is one that nobody put into the table |
| "The player is back" means: the same map, within 24 units of the saved place, and the same direction within 5 degrees. Before the load the player has to be somewhere else | in a narrow place the player may not get far, but turns too. So a load that does nothing is red |
| Each map has a save of its own name | a save that was left from the map before would hide one that was not written |
| Behind a cinematic a file of commands runs, put into `nextserver`. The script compares first what the engine had put there | no command may wait behind a cinematic. The level that the engine would have started is checked all the same |
| In `base2` shells are left behind, and the save on the return has to hold more of them than a fresh `base2` | so the level was kept, and not made anew |
| The game gets SDL's sound driver `dummy`, besides a volume of 0 | nothing reaches a loudspeaker, and the sounds are loaded and mixed also on a Mac without a sound device |
| Full screen: the settings are looked at before each start, the command line names the window, and the game's own line `Setting mode` is read after it | the first start of the Mac app without settings fills the screen. One start in another window ends the run |
| The functions for the game's data, the player's own files, the files of commands and the pictures are read out of `scripts/mac-run.sh` and `scripts/check-mac-download.sh` | no second copy. When one of them has another name there, the script does not start; `tests/ci-map.txt` runs the self-test when those files change |
| When the script itself is killed, the process supervisor sees it and ends the game | seen in the self-test with a copy whose Ctrl-C did not stop the supervisor: the game was gone too |

The harmless lines of the console are a table in the script, each with its reason. `docs/runbook/TASK382.md` explains the two
skins of the tank.

## Shown

The finished script on commit 7ce592994, on 2026-12-30, on the virtual Mac of the development host, which has no ray tracing,
with the app of `make macos-app` and the full game, `--preset performance`. Its last lines:

```
ok    q2dm8     drawn, saved and loaded
ok    campaign  52 levels entered, with a save and a load in each of 10 units
ok    again     the last save of the campaign, in a new start
ok    your settings and saves and the game folder are as before
50 starts, 57 saves, 58 loads, 0 failed, 6 minutes
```

Status 0. Above them the 47 maps are `ok`. The lines before those say `version 1.0.0`, the GPU, `ray tracing: no`
and `preset=0:off:1`, which is the look "Stock".

Also there, with an older state of the script, whose checks were the same but for the last line's words and the end after Ctrl-C:

- a run without `--preset`: 50 starts, 57 saves, 58 loads, nothing failed, 6 minutes 7 seconds;
- without `--app`, with the game in `release/` and `--preset balanced`: Ctrl-C typed in a pseudo-terminal in the third map.
  Status 130, no game left and no temporary folder. The same with its output going to `head -3`, three times.

A control with the real game on commit 7ce592994: a folder with `pak0.pak` alone gives
`FAIL  maps      the game does not have q2dm1 q2dm2 q2dm3 q2dm4 q2dm5 q2dm6 q2dm7 q2dm8`. It was stopped after `base1`.

With 20 changed copies of the script, one part taken out of each, the self-test was red for 19. The one that stayed green is the
last row of the table above.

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

The script does the first, the fourth (one round) and the first half of the fifth. Sounds are mixed as in the third.

## Limits

- What it does not show is in the manual. Besides: the end picture of the campaign, a death, the autosave and the menus.
- No Mac with ray tracing has run it. There a line of the console may sound like a fault and be harmless: then it needs a row in
  the table, with its reason.
- A line that sounds like a fault is found by a list of words. A fault that is told in other words is not named.
- With the free demo it is red, since that has other maps.
- The bound is one for each start: 60 seconds, and 900 for the campaign.
