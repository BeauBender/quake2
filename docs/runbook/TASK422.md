# TASK422: the models of the re-release come by themselves

Card: TASK422 (#1796). The copy and its checks are those of `import_md5` ([TASK269](TASK269.md)); how the models are drawn is in
[TASK270](TASK270.md). What a player reads is in
[the installation guide](../../doc/020_installation.md#the-models-of-the-re-release).

## What a start does

1. `CL_MD5AutoBegin` (`src/client/cl_md5import.c`) runs in `CL_Init` once the configuration is loaded, and before the renderer
   registers `r_md5`. It looks for `rerelease/baseq2/pak0.pak` in each directory that the game searches for *baseq2*, but the one
   that it writes in. Where there is one and nothing has set `r_md5`, it registers the cvar with `1`.
2. `CL_MD5AutoCopy` runs at the end of `CL_Init`: there is a window, and no level is loaded. With `r_md5` on it copies the models
   that the game does not find yet (`CL_MD5ImportMissing`) into *baseq2* of the write directory.

It prints one line when it copied or failed. Else it says nothing.

## Decisions

- **`r_md5` stays `0` by default in the renderer.** With `1` for everybody a player without the re-release would get a line in the
  console for each model, and each pin that does not set it would depend on what lies in the write directory. So the value is `1`
  only where the pak is, and only when nobody has set one. The first start of a player is the only start without a value: the
  engine saves every archived cvar.
- **A saved `0` counts as switched off.** A version before this one saved `0` for everybody, and nothing tells the two apart. Such a
  player switches "fine models" on once, or chooses a preset, and the next start copies. The other way round, a choice would be overruled.
- **No file remembers that it was done.** Each start reads the pak's directory and looks for the 614 names. So a model that is
  missing comes back, and what a killed start left is completed. What that costs is below.
- **What the game finds is left alone,** wherever it is, whatever its bytes are. `import_md5` replaces a file that differs. A start
  must not: it could be the player's own model, in the write directory or in *baseq2* of the game folder, which the write directory
  would hide.
- **All or none.** The first file that cannot be written ends the copy, and what this start had written is removed again. A disk that
  is full has then as much room as before, for `config.cfg` and the savegames.
- **The meshes last.** A model without its `.md5mesh` is drawn from its MD2. So when the program is killed in the middle, no model is
  there in part. The next start copies the rest.
- **Not where the game writes.** A server's download goes there. `CL_DownloadFilter` refuses the name `pak0.pak`, but it compares
  bytes, and a volume that folds letter case takes more spellings for the same name (the reason that it refuses each name at the
  top of a game directory). So a pak in that place is no source.
- **Not with a mod.** Its *autoexec.cfg* runs as the player's text and could set `r_md5 1`, and what it brings would hide names. The
  next start without a mod copies.
- **Not with `-portable`.** It keeps to its own folder, as it does for the folder that the player chose (TASK361). The pin harness and the
  benchmark start the game with it, on a game folder that has the re-release: their pictures and times stay what they were.
- **No command, and no cvar that starts it.** The two functions have one caller, `CL_Init`, before any connection. A call after that
  finds nothing to do.
- **The write directory of an iPhone or iPad is its data folder,** so nothing changes there. That is for a card of its own.

## A copy that takes long

Before each file the time is looked at. After one second the console says "Copying the detailed models of the re-release. This is
done once.", and one frame is drawn, which shows the console.

It is not reached on this Mac (an M6, with other builds running, so these are upper bounds):

| What | Files | Time |
| --- | --- | --- |
| first start of the game, from the re-release's own pak | 614, 43.8 MB | 0.16 s, one start, the console's line |
| first copy, unit level, a pak of random bytes with 14,663 entries | 614, 44.0 MB | 0.13 to 0.19 s, 5 copies |
| a later start's look at the same pak, all files there, unit level | 614 | 10.7 to 16.4 ms, 15 looks |

The unit-level numbers are of a test that is not committed. A later start of the whole game, with the pak beside it and without, has not
been timed: that needs a Mac with nothing else running.

## Tests

`tests/unit/test_md5import.c`, the cases `md5auto_*`: starts in a child, with a home directory and a game folder of their own, on small
paks that the test writes.

- `first_start_and_later_ones`: the six files of the pak and nothing else of it, one line, `r_md5` on and saved; a later start writes and
  says nothing; a missing file comes back, and only by a start.
- `starts_that_copy_nothing`: no re-release, `r_md5 0`, a pak in the write directory, `-portable`, a mod, a mod that sets `r_md5 1`. The
  files below the home directory are counted, and `r_md5` keeps its value.
- `failures_leave_nothing_and_are_tried_again`: a pak that is cut, one that is none, one without models, a directory that cannot be
  written, a git work tree, a file where *models* should be, and a write that fails at the first mesh. One line, no file left, and the
  next start copies all six.
- `killed_at_each_file`: the program ends before each of the six files. Every mesh that is there has all of its files, and the next start
  copies the rest.
- `leaves_what_the_game_finds`, `slow_copy_is_on_the_screen`.

`cl_main.c` is not linked into the suite. Two rows of `tests/check-call-sites.sh` hold the two calls in `CL_Init`, each between its
neighbours.

Fifteen lines of `cl_md5import.c` were undone one at a time in a copy of the tree, each with the test that has to be red named
beforehand; each was. The object file is deleted before each run: `make` 3.81 compares whole seconds, and a first round without that
tested the change before.

## Real starts

In a window of 640x480, on an M6, each player with a home directory of its own:

| Start | Seen |
| --- | --- |
| first start, nobody touches it | 614 files copied; the demo that the game shows first, its first level, draws 11 models from their MD5; `r_md5 "1"` saved |
| the same player again | not a word about a copy; 21 models loaded as MD5 |
| `+set r_md5 0`, then again without it | nothing copied, `r_md5 "0"` saved both times |
| a game folder without *rerelease* | nothing copied, not a word, `r_md5 "0"` as before |
| home directory on a disk of 30 MB | "cannot be written (No space left on device)", no file left below *models*, the level is played with the models of 1997 |
| that home directory copied to a disk with room | 614 files copied, 21 models loaded as MD5 |
| a client with the limit of one second set to zero | the frame of the copy shows the console with "Copying the detailed models of the re-release. This is done once." |

## Left

- A player whose data is in the write directory, and every iPhone and iPad, still has to use "import models".
- A program that is killed while it writes a file leaves that one file with a *.tmp* name, as `import_md5` does.
- A file that can never be written, because a folder of the player's has its name, say, makes each start copy the others and remove them
  again. The console names it each time.
- A model of the player's own without a `.md5scale` gets that of the re-release beside it, when that model has one.
