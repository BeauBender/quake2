# TASK394: the Mac app looks finished the first time it is opened

## Icon, name, version

- **Icon.** A portmanteau, the travelling case that opens in two halves, with light in the gap. `stuff/macos/icon.c` draws it
  with CoreGraphics from numbers in the file. `make macos-app` compiles that program for the build host, runs it, and makes
  `AppIcon.icns` from its ten pictures with `iconutil`. No picture is in the repository. At 32 pixels and less the buckles
  and the seam are left out, because they are only grey there.
- **Name.** The Finder shows an app's file name, so the bundle is now `Portmanbeau Quake II.app`; `CFBundleName` and
  `CFBundleDisplayName` say the same. An app that was built before as `Quake2.app` stays where it is, with what `-portable`
  wrote in it. The bench adapter takes either name, for older revisions, and keeps its copy as `Quake2.app`.
- **Version.** `APPVERSION` in `src/common/header/common.h`, 1.0.0, is the only place. The Makefile reads it for the Mac
  app's Info.plist. The window title, the console, the version line at the start, `--help`, the crash report and the first
  line of a saved ray tracing preset show it. `YQ2VERSION` stays 8.71pre: it is in the cvar `version`, which servers
  send, and in the crash report as the engine's version. The iPhone, iPad, Apple TV and Vision Pro apps keep 8.71 in their
  Info.plist and "Quake II" as their name: this card is the Mac app's.

## First start

`Qcommon_FirstStart` (`src/common/frame.c`) is the one decision. It is a first start when the folder that the game saves in has
no `config.cfg`, or an empty one: neither for the mod that starts nor for the game without a mod. Then `vid_fullscreen 2`
and `r_mode -2` run behind `default.cfg` and `config.cfg`, and in front of `autoexec.cfg`, which wins.

- **A `config.cfg` beside the game data is not a saved setting of this game.** The old Quake II wrote one into its own folder,
  which is the folder that a player chooses. The engine still runs it, for its keys and the rest, but its mode (1024x640 in
  the data used for the run below) gives way at a first start.
- A `yq2.cfg`, which only a player puts there, and `+set` of `vid_fullscreen`, `r_mode` or `gl_mode` on the command line turn
  the decision off. The scripts that start the game give one, and get what they got before. A pin run and a dedicated
  server are never a first start.
- The values are saved in `config.cfg` at the end, like any other. Every later start is then one with saved settings.
- The menu's scale needed no change. `r_menuscale -1` follows the window, and gives 3 at 1920x1080 and 8 at 5120x2880.

## Two and three choices

No row was moved. From the main menu "video" is the first choice, and the graphics preset and `ray tracing...` are both on
that page. The five ray tracing switches are on the page behind the second one. `tests/menu/menuchoices.h` goes there by keys through the
real menus.

## No game data

The window and the folder chooser were there (TASK361, FIX464). New is what a wrong folder gets: the window comes again and
says what is wrong with that folder. It knows four cases: no `baseq2/pak0.pak`; `baseq2` itself was chosen; a `pak0.pak` that is
damaged, unreadable or not from Quake II; and a path that cannot be used.

## Tests

| what | test |
|---|---|
| first start, saved settings, files and arguments that win | `config_first_start_fills_the_screen` |
| the display's own pixels and the size of the menu there | `hidpi_first_start_has_a_readable_menu` |
| a wrong folder | `datadir_wrong_folder_says_why` |
| two and three choices | `tests/menu/menuchoices.h`, in `tests/check-video-menu.sh` |
| name, version and icon of the built app | `tests/check-macos-app.sh`, (e) |
| one place for the version | `tests/check-compat-names.sh` |

## Runs

With the built app, a scratch home and the full game data, on 2026-12-26:

- **First start, SDL's `dummy` video driver, which shows nothing.** The engine ran the old `config.cfg` beside the data and
  then asked for `Setting mode -2: 1024x768 (vid_fullscreen 2)`, the size of that driver's display. The same start with
  a saved `r_mode 4` and `vid_fullscreen 0` asked for `Setting mode 4: 640x480 (vid_fullscreen 0)`, and the file kept both.
- **In a window.** The console says "Portmanbeau Quake II v1.0.0"; the preset and `ray tracing...` are on the first look of Video.
- **Opened as the Finder does (`open`), without game data.** The window came up, and the system names its owner Portmanbeau Quake II.

Not shown: the first start in full screen on a real display, the icon in the Dock, the menu bar, and a click through the
window and the folder chooser. The answers of the chooser are held by the unit tests alone.
