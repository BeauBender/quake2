# TASK392: the game has its own name, folder and app id

The owner decided on 2026-12-26 that the name is Portmanbeau and that references to Yamagi go (#1686). No decision record
held the rule that this replaces; it stood in the header of `tests/check-compat-names.sh`, which now holds the new names.

## The folder

`Sys_GetHomeDir` (`src/backends/unix/system.c`) alone says where it is, and `CFGDIRNAME` (`common.h`) is its name. The
configuration, saves, screenshots, `qconsole.log`, `console_history.txt`, `datadir.path` and the enlarged textures are all
below what it returns, so none of their code changed. The crash report goes to the terminal only.

| platform | folder |
|---|---|
| macOS | `~/Library/Application Support/Portmanbeau`; `XDG_DATA_HOME` is not read |
| iPhone, iPad, Apple TV, Vision Pro | the app's *Documents*, as before |
| Linux and the BSDs (not built or tested, record 0008) | `$XDG_DATA_HOME/Portmanbeau`, else `~/.local/share/Portmanbeau`; with `WITH_XDG=no` `~/.Portmanbeau` |
| Haiku, Windows (the same) | `~/config/settings/Portmanbeau`; `Portmanbeau` in the user's documents, where `stdout.txt` is too |

- `-cfgdir NAME` is `~/NAME` and `-portable` is beside the program, as before. A player who gives `-cfgdir .yq2` asks for
  that folder and gets it.
- The code that looked for `~/.yq2` first is gone. Nothing is moved or imported; `doc/010_index.md` has the line that
  copies an old folder.
- `~/Library` and `~/Library/Application Support` are made where a home lacks them, open to the user alone, as macOS makes them.
- The scripts (pins, bench, simulator) start the game with `-portable` or in an app's own container, so they never used the folder.

`tests/check-own-folder.sh` builds the real `q2ded` and game module and starts them in a scratch home that holds both old
folders with configs and saves in them: a map, a changed setting, a save, a quit, and a start that loads the save. It does
so plainly, with `XDG_DATA_HOME` set to where the second folder is, and with a `config.cfg` that names both folders. Every
name, mode, size, time and content in them stays. A server saves no settings and the client needs a window, so what a
client saves is held by the unit tests (`test_gfx_saved.c`, `test_config_kept.c`, `fs_plain_home_dir`) and by the run below.

## Names

New: the version line and the crash report ("Portmanbeau Quake II ... based on id Software's Quake II"), the first line of a
saved ray tracing preset, the Mac app's default id `io.github.beaubender.portmanbeau`, the Windows program
`portmanbeau.exe` that the wrapper `quake2.exe` starts (not built here), the Makefile's title, `stuff/` and `doc/`.

What stays, and why:

| name | reason |
|---|---|
| `YQ2-1` to `YQ2-5` | the version tags that a savegame holds and the loader compares |
| the `version` cvar (`8.71pre arm64 <date> Darwin`) | sent to servers and clients; it holds no project's name |
| protocol 34, the game API, the renderer API | compared by servers, demos and modules; no name in them |
| `yq2.cfg` | the engine runs it by name at the start, and players and mods have files of that name |
| `baseq2`, `quake2`, `q2ded` | the data directory of every Quake II, and programs that scripts start by name |
| `org.yquake2.quake2`, the iPhone and iPad app's id | an app with another id is another app: the installed one's saves would stay behind |
| `YQ2VERSION`, `YQ2ARCH`, `YQ2_COM_PRIdS`, the queue `yq2.upscale.vt.fetch`, `yq2test` | internal; no player sees them |
| "YAMAGI QUAKE II BY" and its names on the credits screen | the people who wrote the code are still named |
| the inherited notices, `LICENSE`, two comments that credit a fix | the GPL asks for the notices |
| `README.md`, `FORK.md` | they say where the code came from |

The game downloads over its own protocol only (record 0001), so there is no user agent. The app is still called "Quake II" in the
Finder, and in the titles of its alerts; its name there and its version are #1688's.

## Notices

133 files carried "Copyright (C) 2026 Yamagi Quake II contributors". None of them was there at the fork point, and none is
vendored; they carry "Copyright (C) 2026 Portmanbeau Quake II contributors" now. `src/client/keybind.c` holds code that was moved out of an
inherited file, and keeps id Software's line above it. `tests/check-notices.sh` compares the notices of every
inherited file with `tests/baselines/inherited-notices.txt`, and that list with the commit where the history is there.
Files that this fork added without any notice were left as they are.

## Savegames

Run on 2026-12-27 on an Apple M6 with the full game's data, in a window, each home a scratch folder:

- The client of `58e553d2e`, the commit before the change, started `base1`, set `sensitivity 4.25`, saved as `before` and
  quit. What it wrote went to `.local/share/YamagiQ2`, and a copy of that to `.yq2`.
- The client with the change, in a home with both of those: `base1`, `sensitivity 5.5`, `save mine`, quit. Its folder holds the
  save and a `config.cfg` with 5.5.
- `save/before` copied into the new folder: `load before` put the game on `base1`, and `save after` worked.
- After both starts every name, mode, size, time and content in the two old folders was the same.
