# TASK422: the models of the re-release come by themselves

Card: TASK422 (#1796). The copy and its checks are those of `import_md5` ([TASK269](TASK269.md)); how the models are drawn is in
[TASK270](TASK270.md). What a player reads is in
[the installation guide](../../doc/020_installation.md#the-models-of-the-re-release).

## What a start does

1. `CL_MD5AutoBegin` (`src/client/cl_md5import.c`) runs in `CL_Init` once the configuration is loaded, and before the renderer
   registers `r_md5`. It looks for `rerelease/baseq2/pak0.pak` in each directory that the game searches for *baseq2*, but the one
   that it writes in. The first start that finds one sets `r_md5` to `1` and the mark `cl_md5_given` to `1`; both are saved. A start
   that finds the mark leaves `r_md5` alone, and one that finds no pak leaves the mark alone.
2. `CL_MD5AutoCopy` runs at the end of `CL_Init`: there is a window, and no level is loaded. With `r_md5` on it copies the models
   that the game does not find yet (`CL_MD5ImportMissing`) into *baseq2* of the write directory. Before the first write it looks at the
   path of each file, and leaves out each model that something is in the way of.

It prints one line when it copied, one when it left a model out, and one when it failed. Else it says nothing.

## Decisions

- **`r_md5` stays `0` by default in the renderer.** With `1` for everybody a player without the re-release would get a line in the
  console for each model, and each pin that does not set it would depend on what lies in the write directory. So a start sets it to
  `1`, and only where the pak is.
- **Once, over a saved `0`.** Version 1.0.0 saves `r_md5 "0"` in the `config.cfg` of each player who switched "fine models" on neither
  by itself nor with a preset. A rule that spares a saved `0` would reach none of them, and nothing in the file tells that `0` from a choice. **So a player who had switched "fine models" off
  before a start found the re-release gets them switched on once**, be it in 1.0.0 or in this version, which saves the same `0` as long
  as it has found none; the guide says so. When they switch them off again, `cl_md5_given` keeps every
  later start away from it. This was decided in the rework after the first review.
- **Not over the command line.** `+set r_md5 0` is somebody's word in this version, and is told from the file's `0`
  (`Cvar_LoadWrote`). The mark is set all the same, so the `0` that this start saves stands too.
- **The mark is no setting.** `resetall` leaves it, as it leaves `vid_gl3_taken`: at `0` the next start would overrule the player
  again. No server's line can write it. It is registered at each start, with `-portable` and with a mod too, for a cvar that nobody
  registers is not saved again.
- **The mark does not say that the files are there.** It is set with `r_md5`, before the copy: were it set after a copy that worked, a
  player who switches the models off after one that failed would be overruled. Each start reads the pak's directory and looks for the
  614 names. So a model that is missing comes back, and what a killed start left is completed. What that costs is below.
- **What the game finds is left alone,** wherever it is, whatever its bytes are. `import_md5` replaces a file that differs. A start
  must not: it could be the player's own model, in the write directory or in *baseq2* of the game folder, which the write directory
  would hide. It is not asked who made it either: a file that a server sent under such a name counts as there, and only `import_md5`
  puts the pak's in its place. A server could place one before this change too.
- **What the game does not find, but is there, is left alone too:** a file without the right to read it, a directory, a link to
  nothing. `lstat` says that something has the name, and then nothing is written there or removed.
- **Something in the way leaves out its model, not the run.** That is such a thing at a file's name, a file or a link where a
  directory goes, a directory that cannot be written, or a git work tree. A model is a directory `models/<...>/md5`: its missing files are
  copied together or not at all. The first version ended the whole run there: a server's download named `models/monsters` made each start
  write most of the 44 MB and remove it again. Now such a start writes nothing once the other models are there, and says in one line
  what is in the way, until it is gone.
- **All or none of the rest.** The first file that cannot be read or written ends the copy, and what this start had made is removed
  again, the last file first, with the directories that were made for it and no others. A disk that is full has then as much room as
  before, for `config.cfg` and the savegames.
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

**A pak on a volume that does not answer holds the start.** The look is between two files, and a read that hangs is not ended: a game
folder on a network volume that stalls keeps the start where it is, with at most that line on the screen. So does the rest of the
start, which reads the levels and pictures from the same folder.

The one second is not reached on this Mac (an M6, with other builds running, so these are upper bounds, taken before the rework):

| What | Files | Time |
| --- | --- | --- |
| first start of the game, from the re-release's own pak | 614, 43.8 MB | 0.16 s, one start, the console's line |
| first copy, unit level, a pak of random bytes with 14,663 entries | 614, 44.0 MB | 0.13 to 0.19 s, 5 copies |
| a later start's look at the same pak, all files there, unit level | 614 | 10.7 to 16.4 ms, 15 looks |

The unit-level numbers are of a test that is not committed.

### A later start of the whole game

`scripts/md5-starts.py times --take-screen release <new directory>`, 20 pairs of starts of one player who has the models: the game
folder with the pak, and without it.

| Start | Median | From, to |
| --- | --- | --- |
| A, with the re-release | 164.6 ms | 149.1 to 171.3 ms |
| B, without | 162.4 ms | 140.1 to 168.1 ms |
| A - B, pair by pair | 3.2 ms | -11.8 to 28.0 ms |

Measured on the M6 on 2026-12-31 with the build of 163eaae5b, in a quiet window. The difference has a standard deviation of 8.9 ms
over the 20 pairs, more than its median. Both rows are of this card's build.

Against the build before the card (8f5694ff1 of main; this card's own build had not merged that commit's change
of the renderer yet), the same evening, 30 rounds of three starts in turn, the same player:

| Start | Median | From, to |
| --- | --- | --- |
| main, with the re-release beside the game | 166.2 ms | 149.1 to 186.6 ms |
| this card, with it | 171.1 ms | 158.1 to 199.1 ms |
| this card, without it | 166.3 ms | 143.8 to 189.1 ms |

Round by round this card takes 5.8 ms more than main (the median; the mean is 8.2 with a standard error of 2.0). **So a later start with
the models there is longer by about 5 to 8 ms in 170**, the look at the 614 files, and one without the re-release is not.

## Tests

`tests/unit/test_md5import.c`, the cases `md5auto_*`: starts in a child, with a home directory and a game folder of their own, on small
paks that the test writes. A start runs the player's `config.cfg` as the engine does, and a test that needs it ends the game, which
saves it.

- `first_start_and_later_ones`: the six files of the pak and nothing else of it, one line, `r_md5` on and saved; a later start writes and
  says nothing; a missing file comes back, and only by a start.
- `switched_on_once`: the `config.cfg` of 1.0.0 with the re-release beside it, and with the folder added at a later start: on, and copied.
  Switched off after that, three more starts leave it off and copy nothing, with a `resetall` between them.
- `keeps_a_value_that_is_on`: a saved `2` stays.
- `starts_that_copy_nothing`: no re-release, fine models off since, `+set r_md5 0` over each saved value, a pak in the write directory,
  `-portable`, a mod, a mod that sets `r_md5 1`. The files below the home directory are counted, and `r_md5` and the mark are compared.
- `leaves_out_a_model_with_something_in_its_way`: nine things in the way of one of two models. The other one is copied, what was there
  has its inode, its mode and its size, a second start writes nothing, and once it is gone the model comes.
- `takes_back_only_what_it_made`: a write that fails at the last file, beside a file with mode 000 and an empty directory of the player's.
  Both are there after it, and nothing of the run is.
- `failures_leave_nothing_and_are_tried_again`: a pak that is cut, one that is none, one without models, a directory that cannot be
  written, a git work tree, a file where *models* should be, and a write that fails at the first mesh. One line, no file left, and the
  next start copies all six.
- `killed_at_each_file`: the program ends before each of the six files. Every mesh that is there has all of its files, and the next start
  copies the rest.
- `leaves_what_the_game_finds`, `slow_copy_is_on_the_screen`, `missing_with_odd_arguments`.

That a server's line cannot write the mark is in `tests/unit/test_cmd_playeronly.c`. Two rows of `tests/check-call-sites.sh` hold the
two calls in `CL_Init`, each between its neighbours.

What the rework added was undone in a copy of the tree, 24 changes of a line or a few, each with the test that has to be red named
beforehand. Each was red: the model as a whole, a link and a file where a directory goes, a path that cannot be looked at, the right
to write, the git tree, what stands at the file's name (once at the first look alone, once at both looks), the size, the length of the
path, the directories of this run and their order, a name that the pak has twice, no `tick`, the arguments, a pak whose every model is
left out, the mark set, read and registered at each start, the switch over a saved `0`, not over the command line and not over another
value, `resetall`, and a server's line. The object file and the test program are deleted before each run: `make` 3.81 compares whole
seconds, and a first round that deleted the object alone ran two changes with the program of the change before.

## Real starts

`scripts/md5-starts.py starts --take-screen release <new directory>` makes eleven starts of the game in a window of 640x480, each player
with a home directory of its own, and says for each whether it left what it has to. On the M6 on 2026-12-31, with the build of
163eaae5b, all eleven did:

| Start | Files | `r_md5` | Models loaded from their MD5 |
| --- | --- | --- | --- |
| first, untouched | 614, in 0.18 s | 1 | 25 |
| later | 614 | 1 | 21 |
| switched off | 614 | 0 | 0 |
| later again | 614 | 0 | 0 |
| off from the first | 0 | 0 | 0 |
| the start after it | 0 | 0 | 0 |
| saved by 1.0.0, no folder *rerelease* | 0 | 0 | 0 |
| the folder is there now | 614, in 0.10 s | 1 | 21 |
| something in the way of some models | 382 | not read | not read |
| a full disk ("No space left on device" in the console) | 0 | 1 | 0 |
| the same with room | 614, in 0.10 s | 1 | 21 |

These were seen before the rework, on an M6, with the scripts that this one replaces:

| Start | Seen |
| --- | --- |
| first start, nobody touches it | 614 files copied; the demo that the game shows first, its first level, draws 11 models from their MD5; `r_md5 "1"` saved |
| the same player again | not a word about a copy; 21 models loaded as MD5 |
| `+set r_md5 0`, then again without it | nothing copied, `r_md5 "0"` saved both times |
| a game folder without *rerelease* | nothing copied, not a word, `r_md5 "0"` as before |
| home directory on a disk of 30 MB | "cannot be written (No space left on device)", no file left below *models*, the level is played with the models of 1997 |
| that home directory copied to a disk with room | 614 files copied, 21 models loaded as MD5 |
| a client with the limit of one second set to zero | the frame of the copy shows the console with "Copying the detailed models of the re-release. This is done once." |

The last one needs a client that is built for it, so the script does not make it.

## Left

- A player whose data is in the write directory, and every iPhone and iPad, still has to use "import models".
- A program that is killed while it writes a file leaves that one file with a *.tmp* name, as `import_md5` does.
- A pak that names a file and then another one below it cannot be copied whole: each start then copies the others and removes them
  again. The re-release's was copied, so it has no such names.
- Which MD2 the copied models are drawn for is in [FIX575](FIX575.md).
- A detailed model of the player's own without a `.md5scale` gets that of the re-release beside it, when that model has one.
- With a mod that has a `config.cfg` of its own, the mark in that file is another one. It decides nothing: a start with a mod copies nothing.
