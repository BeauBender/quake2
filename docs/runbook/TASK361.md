# TASK361: the Mac app asks for the folder with the game data

Card #1472. An app opened with a double click that found no game data ended
in the renderer with "Couldn't load pics/colormap.pcx". It now says what is
missing, offers a folder chooser, remembers the choice and goes on.

## What was built

- `FS_ChooseGameData` (`src/common/filesystem.c`) is the whole decision, and
  the one call that `FS_InitFilesystem` makes for it, in the macOS client
  only, once the search path is built and before any config runs. Its caller
  supplies the Finder question and the window, so the unit tests run it with
  their own. A start that finds `pics/colormap.pcx` is left as it is.
- `FS_FindGameData`: without the data, the remembered folder is put on the
  search path as its last directory, when it holds a readable
  `baseq2/pak0.pak` and the data is found with it. Else it is taken off
  again. A broken pak in its `baseq2` is skipped with a line, while the folder
  is tried. In a mod of that folder a broken pak ends the engine when `game`
  changes to the mod, as with `-datadir`.
- `FS_AskGameData`: the text and the chooser, again for every folder that is
  refused. The chosen folder is used at once and written to `datadir.path`.
- `VID_AskDataDir` (`src/client/vid/vid.c`): the alert (Choose Folder...,
  Quit) and SDL's folder dialog. Declining is `exit(0)`, not `Sys_Quit`,
  which writes the console history before it was read and so empties it. An
  error of SDL is not an answer: the start goes on and ends in the renderer's
  error, as it does without a window.
- `Sys_MissingDataMessage` has a macOS text; the iOS, tvOS and visionOS
  texts are as they were.
- `Sys_GetHomeDir` makes `~/.local` and `~/.local/share` on macOS. A new
  account has neither, and the engine ended there ("Couldn't create dir")
  before it could look for data.

SDL's dialog is modal without a window: `[dialog runModal]` at
`third_party/SDL3/src/dialog/cocoa/SDL_cocoadialog.m:209`, and the callback
is called at 217 or 224, before the function returns. The alert may be shown
before `SDL_Init` (`third_party/SDL3/include/SDL3/SDL_messagebox.h:152`), and
it makes the `NSApplication` the panel needs
(`third_party/SDL3/src/video/cocoa/SDL_cocoamessagebox.m:76`).

Music is the exception to "last": `OGG_InitTrackList` searches the raw paths
from the other end, so the chosen folder's music comes before the home
directory's, as a `-datadir` folder's does.

The remembered folder is not used, and no window opens, with `-datadir` or
`+set basedir` (whatever is there), `-portable` or `+set dedicated 1`. `q2ded`
has none of this code.

## When the window opens

Only when `[[NSRunningApplication currentApplication] launchDate]` is not nil
and the start has no arguments. The launch date "is not available for
applications that were launched without going through `LaunchServices`"
(AppKit, `NSRunningApplication.h`). A parent process id of 1 is no such
signal: a script's child whose shell has ended has it too, and has no launch
date. `open Quake2.app` with no `--args` is a double click for the
engine, also from a script.

Real starts, each with an empty home directory of its own and no game data:

| start | what it did |
|---|---|
| `open Quake2.app` | the text in the log, one alert window of 410x434, and the app waited until it was ended |
| `Quake2.app/Contents/MacOS/quake2` from a shell | no alert: "Couldn't load pics/colormap.pcx" and status 1, as before |
| `release/quake2` from a shell, output in a pipe | the same |

With `datadir.path` in place, `open Quake2.app` logs "Using the game data in
'<folder>', the folder chosen before." and reaches the main menu: an
`autoexec.cfg` in the scratch home directory opened it, wrote a screenshot of
it and quit. Its log, configuration and screenshot were in the home
directory, and the listing of the data folder was the same before and
after.

## The answers, given inside the process

A small library outside the repository was loaded into the built, unchanged
bundle: `open -n --env HOME=<scratch home> --env DYLD_INSERT_LIBRARIES=<library>
Quake2.app`. The bundle has only the linker's ad hoc signature and no hardened
runtime, so nothing was signed again. Launch Services still started it: the
launch date was set and `argc` was 1.

- The alert was the real one. A timer in the modal run loop found its button
  by the title and sent it `performClick:`.
- The folder panel was not shown. `runModal` of `NSOpenPanel` was replaced and
  returned OK or Cancel, and `URLs` the folder. SDL's code around it and the
  engine's are the real ones.
- The library logged the argument of `exit`. The system's own record of the
  end (`runningboardd`, "termination reported by launchd") agrees: its last
  number is 0 for each run below with status 0, and 256 for the one with
  status 1.
- The failed chooser is a real error of SDL: `SDL_FILE_DIALOG_DRIVER` was set,
  which SDL refuses on macOS (`SDL_cocoadialog.m`).

Each home directory was new, and each run ended by itself, in 8 s or less:

| answers | result |
|---|---|
| Quit | status 0, no `datadir.path` |
| Choose Folder..., then Cancel in the panel | status 0, no `datadir.path` |
| Choose Folder..., and SDL reports an error | "The folder chooser failed", then the renderer's "Couldn't load pics/colormap.pcx" and status 1, as without a window; no `datadir.path` |
| Choose Folder... with a folder that has no data, then Quit | "The game data is not in '<folder>'.", a second alert with the same text, status 0, no `datadir.path` |
| Choose Folder... with the game data | the same start reached the main menu; `datadir.path` holds the folder |
| none: the next start in that home directory, without the library | no alert, only the game's window; "the folder chosen before", and the main menu |

After the three that end with Quit or Cancel the home directory held what a
start that is ended at its alert leaves: the empty `baseq2` and
`baseq2/scrnshot`. For the last two it held an `autoexec.cfg` from the start,
for a small window and for the engine's own screenshot of the menu; the
listing of the data folder did not change.

## The file, and a server

`datadir.path` lies in the home directory, beside the game directories, and
holds one line. A file that is empty, longer than a path, relative, or holds
a control character or a second line is ignored as a whole.

The commands that write a file and that a server's line could run on the day of
this card, with the names they can make (`tests/baselines/player-only-commands.txt`
has today's list, without `condump`, [FIX511](FIX511.md), and `sv writeip`,
[FIX500](FIX500.md), and more):

| command | name |
|---|---|
| `condump` | `<game directory>/<name>.txt`, no `..` |
| `record`, `serverrecord` | `<game directory>/demos/<name>.dm2`, no `..` |
| `save`, `load` | `server.ssv`, `game.ssv`, `<map>.sv2`, `<map>.sav` in `<game directory>/save/<name>/`, no `..`, no `/` |
| `rt_preset` | `<game directory>/presets/rt-<name>.cfg` |
| `screenshot` | `<game directory>/scrnshot/q2_<number>.tga` |
| `download` and the server's own downloads | `<game directory>/<path>`, through `CL_DownloadFilter` |
| `game`, `disconnect`, `quit` | `<game directory>/config.cfg`; `quit` also `console_history.txt` in the home directory |
| `set logfile`, `set log_stats` | `<game directory>/qconsole.log`; `stats.log` in the working directory |
| `sv writeip` | `<game>/listip.cfg` in the working directory |

`import_md5`, `upscale_textures`, `setenv` and `in_probe script` are refused
from a server. None of the names is `datadir.path`, and the game directory is
a directory below the home directory. Two ways to the file were left, and
were closed:

- `set game datadir.path` made a directory of that name when no folder was
  remembered yet, and none could be saved then. `FS_GameDirValid` refuses the
  name.
- `game` can name a directory above the file: an app opened with a double
  click has `/` as its working directory, so `set game Users` and `exec
  <account>/.yq2/datadir.path` ran the file's text as a command, and an
  unknown command goes to the server. `FS_FOpenFile` refuses the name in
  every directory. (Any other text file at a known path can still be named
  this way.)

The folder is in no cvar. But its name is console text, like that of every
directory of the search path (`path`, the lines at the start), and console
text is not kept from a server. So a server cannot read or change the file,
and can still learn the folder's name, as it can the home directory's and a
`-datadir` directory's without this change. That is open: it needs a rule for
console text, not one for this folder.

`FS_BuildGameSpecificSearchPath("")` set the write directory to the first raw
path, which is the chosen folder here. With a chosen folder it is now the home
directory. Since [FIX491](FIX491.md) it is that without one too, where it was
the `-datadir` directory.

## Tests

`tests/unit/test_datadir.c`, 13 cases, each in a child with its own home
directory and with the player's answers in place of the window. Three of them
go through `FS_ChooseGameData`: a data directory on the command line wins, a
start that is no double click asks nothing, and Quit ends the start where a
failed window does not. 27 mutants of the new code in `filesystem.c` (each
refusal, each condition of `FS_FindGameData` and `FS_ChooseGameData`, the
roll-back, the write directory) each turn one of them red.

## Not proved

- No person has clicked. The alert's buttons were pressed from inside the
  process, and the system's folder panel has not been shown: how it looks,
  and that its Open and Cancel give what the replaced `runModal` gave, is not
  proved.
- A folder that macOS guards (Documents, Desktop, Downloads, an external
  disk): whether the system asks for access again at the next start.
- A home directory on an HFS+ volume, whose name comparison ignores some
  invisible characters that the refusal of the name does not know.
