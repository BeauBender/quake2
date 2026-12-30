# TASK393: the README is about the game

The README says what the game is, what it needs and how to play it (#1687). It had 329 lines and has about 105.

## Where the rest went

- The long list of features and removals: `doc/010_index.md`, "What is new in this version". Changed on the way: the
  presentations are described as the menu shows them since [TASK388](TASK388.md), and the optimizer is called experimental.
- "Contributing" and "Upstream and credits": shorter in the README, and in `doc/080_contributing.md` and `FORK.md`.
- What CI checks: `docs/README.md` and `CLAUDE.md` had it. The old README said that the Metal shaders are never
  compiled in CI. They are: the build job of `macos.yml` runs a plain `make`. CodeQL's job alone sets
  `METAL_SHADERS=no`, because CodeQL does not analyse shaders, as the comment there says. `CLAUDE.md` gave another reason.
- "In progress" and "Planned" were lists of issues. The issues hold them; #795, #800, #856 and #914 were closed already.

## What "was run" rests on

- Apple M6, macOS 27.2 ([FIX356](FIX356.md)), 27.2.1 ([TASK124](TASK124.md)), 27.3 ([TASK247](TASK247.md)) and 27.3.1
  ([TASK354](TASK354.md)). `MACOS_MIN` is 14.0; no run on an older macOS is recorded.
- Apple M1 Max, macOS 27.3.1 ([TASK401](TASK401.md)), without a test of sound, mouse, keyboard and controller. No run on another chip is recorded.
- iPhone and iPad: simulators. The run on a device is #490.

## The ways to the game data

What the engine needs is in the code: `baseq2/pak0.pak` (`FS_FindGameData`, `src/common/filesystem.c`), numbered paks in
lower case, and music as `NN.ogg`, `TrackNN.ogg` or `trackNN.ogg` in `baseq2/music` or `music` (`src/client/sound/ogg.c`).
Nothing was downloaded for this card. Read on 2026-12-26:

| way | from | state |
|---|---|---|
| demo | the archive is a self-extracting ZIP and the files are in `Install/Data/baseq2`: an older README of the original project, <https://github.com/arielsbecker/yquake2> | not tried |
| GOG | `innoextract` unpacks Inno Setup installers, `-d` names the folder and the program's folder becomes `app`: <https://constexpr.org/innoextract/>, <https://man.archlinux.org/man/innoextract.1.en>; `app/baseq2` in an installer script for a GOG addon: <https://lutris.net/games/install/21436/view>; the place of the music: `ogg.c` | not tried |
| Steam | `@sSteamCmdForcePlatformType windows` on a Mac: <https://swissmacuser.ch/download-install-steam-game-files-on-mac-os/>; the folder is set before the login: Valve's page <https://developer.valvesoftware.com/wiki/SteamCMD>, seen as a search result only, since it refuses automated reads | the files are run, the download is not tried |

The data that the game is run with here has the names of a Steam copy: `baseq2` with `pak0.pak`, `pak1.pak`, `pak2.pak`,
`players` and `video`, and beside it `rerelease`, whose `baseq2/music` holds `track02.ogg` and on. Only names were read.
That this music plays from `baseq2/music` is read in `ogg.c` and was not run.

## Names that are gone

A script took every path, file name and code word out of `LICENSE`, `CHANGELOG` (this project's entry; the rest is
history), `CLAUDE.md` and `doc/080_contributing.md` and looked it up in the tree. What was corrected:

- `CHANGELOG`: a README section that is gone.
- `LICENSE`: where SDL 3 is built in, and when a system SDL is linked. No licence text or notice changed.
- `CLAUDE.md`, five sentences: what this is, the folder that `-portable` replaces, why CodeQL's build has no shaders,
  `ref_metal` as the only renderer, and "the renderer dylibs", which is one.
- `doc/080_contributing.md`: the rules of another project, one of which refused code by language models. It has this
  project's own rules now.
