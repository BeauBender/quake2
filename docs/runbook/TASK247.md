# TASK247: Game Mode on every Apple target

Apple turns Game Mode on only for an app the system knows is a game, running full screen and frontmost. The engine was a bare `quake2` executable with no bundle, and none of the iOS, tvOS and visionOS Info.plists said it was a game. This card adds a macOS app bundle (`make macos-app`), the game keys in every Info.plist, a `bundle=1` case setting in the bench adapter that runs the engine from the bundle and records what `gamepolicyd` logged, and a run on the M6 that shows whether Game Mode engaged.

## What Apple says

- "The OS uses the LSApplicationCategoryType to determine whether an app is a game. Game mode activates when a game is full screen, and is the front most app." (an Apple engineer, <https://developer.apple.com/forums/thread/739387>)
- Set `GCSupportsGameMode` true and `LSApplicationCategoryType` to a games category; macOS 26 adds `LSSupportsGameMode`. (<https://developer.apple.com/forums/thread/782343>)
- Apple silicon, macOS 14 or later, and full screen are required. (<https://support.apple.com/105118>)
- There is no public API to read the state. `gamepolicyd` logs it, and a non-bundled process did not get Game Mode. (<https://developer.apple.com/forums/thread/830674>)

## The keys, checked against Apple's documentation pages

Read from the documentation data behind each page (`developer.apple.com/documentation/bundleresources/information-property-list/<key>`):

| Key | What the page says | Where we set it |
|---|---|---|
| `LSSupportsGameMode` | "A Boolean value indicating whether the app supports Game Mode." Introduced iOS 18.6, iPadOS 18.6, macOS 26.0. "If you don't include this key in your Info.plist, Game Mode might not turn on for your game." | macOS, iOS, tvOS, visionOS |
| `GCSupportsGameMode` | "A Boolean value indicating whether the app supports game mode." Introduced iOS 18.0 and iPadOS 18.0, deprecated 18.6: "Use LSSupportsGameMode instead." | macOS (the forum thread above names it for macOS), iOS, tvOS, visionOS |
| `LSApplicationCategoryType` | "The category that best describes your app for the App Store." Platform listed: macOS 10.0. The value `public.app-category.action-games` is in the page's list of games categories (also `public.app-category.games` and 18 more). | macOS, iOS, tvOS, visionOS |

The documentation lists no platform for these keys on tvOS and visionOS, and `LSApplicationCategoryType` only on macOS. The card asks for the keys in every Info.plist and an unknown key is ignored, so they are there; whether tvOS or visionOS act on them is not documented and not tested here (no Game Mode state can be read on them from this host).

## The trace

How `VID_LoadRenderer` finds the renderer: `VID_GetRendererLibPath` in `src/client/vid/vid.c` is

    snprintf(path, len, "%sref_%s.%s", Sys_GetBinaryDir(), renderer, lib_ext);

and `Sys_GetBinaryDir` (`src/backends/generic/misc.c`) is the directory of the executable (`_NSGetExecutablePath`, the name cut off). So the renderer dylib is looked for beside the executable. `ref_metal` opens `ref_metal.metallib` from the directory of its own code (`rmb_resources_open`, `src/client/refresh/metal/rmb_resource.m`), which is the same directory. The game library is `baseq2/game.dylib` found through the filesystem search path, which includes the binary's directory (`FS_AddDirToRawPath(binarydir, ...)`, `src/common/filesystem.c`). With `-portable` the home and the configuration are beside the binary too. So `Contents/MacOS/` must hold `quake2`, `ref_*.dylib`, `ref_*.metallib` and `baseq2/game.dylib`.

How the iOS bundle is made (`Makefile`, the `ifeq ($(IOS_MODE),1)` section): the executable is the static client, so the bundle is a flat `Quake2.app/` with `quake2`, `Info.plist` (from `IOS_PLIST_IN`, filled by `sed` for `@BUNDLE_ID@`, `@VERSION@`, `@PLATFORM@`, `@MIN_OS@`, then `plutil -lint`) and `ref_metal.metallib`; no dylibs, and its objects go under `IOS_ROOT`. The macOS bundle cannot be flat (a macOS bundle has `Contents/`) and keeps the dynamic modules, so `make macos-app` copies from the default build's `release/`.

## The bundle

Since [FIX356](FIX356.md) the bundle's programs are built for `MACOS_MIN` in a root of their own, not copied from `release/`, and the `ref_*` files in the bundle are removed before the copy; the text below is as of this card.

`make macos-app` (`Makefile`, after the iOS section; macOS only, not part of `all`) builds `client game ref_metal` as the default build does, then writes `build/<release|debug>/Quake2.app`:

    Contents/Info.plist                 from stuff/macos/Info.plist.in
    Contents/MacOS/quake2
    Contents/MacOS/ref_*.dylib          every one the build made
    Contents/MacOS/ref_*.metallib
    Contents/MacOS/baseq2/game.dylib

`MACOS_BUNDLE_ID` (default `org.yquake2.quake2`) and `MACOS_MIN` (default 14.0, the first macOS with Game Mode) are the variables. Make refuses either unless `MACOS_BUNDLE_ID` holds only letters, digits, dots and hyphens and `MACOS_MIN` is a version such as 14.0, as it does `IOS_BUNDLE_ID` and `IOS_MIN`: both go into the single-quoted `sed` that fills the Info.plist. The default `make` and the layout of `release/` do not change. The bundle is left with the linker's ad hoc signature: `-portable` writes `config.cfg` and the saves under `Contents/MacOS/`, which a deep signature over the whole bundle would not allow. A copy for other machines needs signing as the iOS device bundle is (`scripts/ios-device.sh`); that is not done here.

A rebuild keeps what `-portable` wrote. The target never removes the bundle or a directory in it: it makes the directories with `mkdir -p`, writes `Contents/Info.plist` over the old one, and replaces each file it copies by its exact name (`quake2`, `baseq2/game.dylib`, each `ref_*` file), removing it first so that the copy is a new file and the kernel does not check it against the old one's signature. A file that a build no longer makes (a renderer left out) stays. `tests/check-ios.sh` refuses a `make -n macos-app` that removes `Quake2.app`, `Contents` or `Contents/MacOS` recursively.

The Info.plist carries `LSApplicationCategoryType` `public.app-category.action-games`, `GCSupportsGameMode` true, `LSSupportsGameMode` true, `NSHighResolutionCapable` true, `LSMinimumSystemVersion`, the bundle identifier, the version and `CFBundleExecutable` `quake2`. The three game keys are also in `stuff/ios/Info.plist.in`, `Info-tvos.plist.in` and `Info-visionos.plist.in`.

## The bench adapter

`scripts/bench/adapters/quake2.sh` has a case setting `bundle=0|1`. With `bundle=1` the build copies `build/release/Quake2.app` beside `release/` in the build directory (the case's targets must include `macos-app`, or the build is refused) and the run starts `Quake2.app/Contents/MacOS/quake2`, with the saved configuration and the demo copy under that directory's `baseq2/`.

Launch: the engine is started directly, not through `open -a`. Game Mode engaged that way (below), and a LaunchServices launch makes the process a child of `launchd`, not of the supervisor in `bench_bounded`, so it would not be in the run's process group (the TERM at `seconds=` and the wall-time stop reach that group only), and its standard error would not reach the run's log. That was reasoned from how `open` works, not tried. So `open -a` was not needed and not chosen.

Recording: after the run the adapter reads `log show --start <launch> --end <exit> --predicate 'process == "gamepolicyd" AND eventMessage CONTAINS[c] "game mode"'` and writes one line, `pre.game_mode=on|off|unknown`, into the run's record (the core keeps the preflight's `pre.` lines in a file it copies into every run record; the adapter replaces its own line there; `scripts/bench/core/` is not changed). The wording `gamepolicyd` uses on this host is "Game mode status is now on" and "... now off" (the card's "Game mode is on, with N user game processes" is the older wording, and is matched too). A line "on" anywhere in the window is `on`; otherwise "off" is `off`; a log that says only "paused", no line, or no readable log, is `unknown`, and so is anything else the reading gives (nothing at all, if it is killed). The log is always the system's: no variable stands in for it, so one inherited from a caller cannot replace a real run's; the self-test redefines the reading function (`q2_gamepolicyd_log`) inside its own subshell. `on` means the system had Game Mode on during the run, not that this process caused it: another game process could, so a run with Game Mode already on beforehand is not told apart.

`tests/check-bench-quake2.sh` has fixture cases for it (the bundle's engine runs, an on log, the older wording, an off log, a log with only "paused", no status line, an empty log and a missing log, two verdicts recorded over a preflight that already held `pre.game_mode=on` leaving one line with the second, no verdict recorded as `unknown`, a case without `bundle=1` recording no line, a build with no bundle, the build copying the bundle, the targets without `macos-app`). Its bundle runs are tried again when the TERM came before the stand-in's trap, as the other runs are (FIX242). Nine mutants (the bundle engine not run, an off and an unknown log read as on, a paused log read as off, the saved configuration kept, the bundle not copied, a second verdict appended, no verdict recorded empty, the line recorded without `bundle=1`) are each caught with the fault they must cause.

## The window's full-screen cases

The 30 `rtcost-5k-*` cases of `scripts/bench/cases/` (the Retro ones included) are full screen (`fullscreen=1`, since TASK243 P1, #898) and now also carry `bundle=1`, with `macos-app` added to their targets:

    targets=client game ref_metal macos-app
    settings=renderer=metal size=2560x1440 fullscreen=1 bundle=1 ...

So the window runs them from `Quake2.app`, and each run record has a `pre.game_mode` line. Nothing else in them changed; their numbers are compared only within one window, as before. Dry runs of these cases against the engine were not repeated here (the screen was needed for the one real run).

## A real run

Measured on the engine at `edb63e0b8` (2026-11-29), before main was merged into this branch (`54d628560`); `git diff --stat edb63e0b8 54d628560 -- src Makefile` is 50 files, 4167 insertions and 500 deletions, 17 of them under `src/client/refresh/metal`, `src/client/vid` and `src/backends`. So the run below is of the older engine. Built with `BENCH_LOCK=0 scripts/bench/bench.sh lock run build -- make -j8 macos-app`, the screen unlocked, `caffeinate` on. The bundle was run once from `Contents/MacOS/quake2` against the owner's game data with `-portable`, `+set vid_fullscreen 1 +set vid_renderer metal +set s_initsound 0 +demomap demo1.dm2`, through `bench_bounded` (TERM after 20 s, the wall 40 s), exit status 0. The engine's log says "Setting mode 9: 1024x640 (vid_fullscreen 1)" and tears down cleanly (0 unreleased objects). Nothing touched the keyboard or the mouse.

`log show` over the run (11:49:45 to 11:50:05 local), `gamepolicyd`, messages with "game mode":

    11:49:47.631  Game mode status is now paused.
    11:49:47.631  Game mode is now unavailable.
    11:49:47.863  Game mode is now available.
    11:49:47.864  Game mode status is now on.
    ...
    11:50:05.248  Game mode is now unavailable.
    11:50:05.248  Game mode is now available.
    11:50:05.248  Game mode status is now paused.
    11:50:05.248  Game mode is now unavailable.
    11:50:05.913  Game mode disabled.
    11:50:05.914  Game mode status is now off.

Game Mode engaged about 2 s after the launch and went off with the exit (the process was listed by `gamepolicyd`'s RunningBoard as `anon<quake2>` in this run). The adapter's reading of that window is `pre.game_mode=on`. Not shown: a control run of the bare `release/quake2` full screen, so this does not prove the bundle was the reason (the forum thread says a non-bundled process did not get it). One run, as the card says; the log is kept outside the repository with the card's other results.

## Runs after the merge (2026-12-11)

The engine is `54d628560`, the merge of main into this branch. The Makefile's `macos-app` recipe changed after these runs (`80aced369`, which stopped removing the bundle on a rebuild, and `b58c6da86`, which makes a failed renderer copy fail the target); `src` did not. `git diff --stat 54d628560 b58c6da86 -- src Makefile` prints `Makefile | 13 ++++++++++---` (10 insertions, 3 deletions), and the later commits of the branch touch neither. The bundle runs below and the `plutil` evidence came from the earlier recipe. Built with `scripts/bench/bench.sh lock run build -- make -j4 macos-app` (exit 0); `plutil -p build/release/Quake2.app/Contents/Info.plist` shows `LSApplicationCategoryType` `public.app-category.action-games`, `GCSupportsGameMode` true, `LSSupportsGameMode` true, `NSHighResolutionCapable` true, `LSMinimumSystemVersion` 14.0, version 8.71. `Contents/MacOS/` holds `quake2`, `ref_metal.dylib`, `ref_metal.metallib` and `baseq2/game.dylib` (the targets build `ref_metal` only).

The screen of the host was locked for both runs. Each ran `Contents/MacOS/quake2 -datadir "$Q2DATA" -portable +set vid_renderer metal +set s_initsound 0 +map base1`, where `$Q2DATA` is the owner's game data, read only, and was sent TERM by `timeout` (its status 124; the engine shut down cleanly, "0 unreleased" in `ref_metal`'s teardown).

- Windowed (`+set vid_fullscreen 0`, 30 s): "Setting mode 9: 1024x640 (vid_fullscreen 0)", "Successfully loaded ref_metal.dylib as rendering backend.", "Loading library: game.dylib", "Map: base1". The game runs from the bundle.
- Full screen (`+set vid_fullscreen 1`, 25 s, 09:53:08 to 09:53:33 local): "Setting mode 9: 1024x640 (vid_fullscreen 1)". `log show --predicate 'process == "gamepolicyd"'` over that window printed, beside RunningBoard's process-state lines:

      09:53:09.077  Found game GameProcess(Optional("quake2"), pid=..., euid=..., labelReason=LSSupportsGameMode (Info.plist))
      09:53:09.079  Game mode status is now paused.
      09:53:09.079  Gaming session is now active with ID ...
      09:53:09.081  UpdateGamingSessionState=true

  and 1.5 s after the exit "Game mode status is now off". So `gamepolicyd` took the bundle for a game because of its Info.plist's `LSSupportsGameMode`, and held Game Mode paused rather than on: with the screen locked the game is not frontmost. The adapter's reading of such a window is `pre.game_mode=unknown` (neither "on" nor "off" in it). Game Mode on, full screen and frontmost, needs the screen unlocked; the November run above showed it then, on the older engine, and the section below shows it on the engine of 2026-12-19.

## Full screen on an unlocked screen (2026-12-19, TASK321)

The engine is `0a02787acefd20b54f53466b6758cb70e2badc47` (main that day), built with `scripts/bench/bench.sh lock run build -- make -j8 macos-app` (exit 0), on macOS 27.3 on the M6, with the screen unlocked.

The run was `Quake2.app/Contents/MacOS/quake2 -datadir "$Q2DATA" -portable +set vid_renderer metal +set s_initsound 0 +set vid_fullscreen 1 +map base1`, sent TERM after 25 s. Its exit status was 0, it printed "Setting mode 9: 1024x640 (vid_fullscreen 1)", and `ref_metal`'s teardown reported 0 unreleased. `log show --predicate 'process == "gamepolicyd"'` over 15:41:43 to 15:42:12 local printed, among other lines:

      15:41:44.333  Found game GameProcess(Optional("quake2"), pid=..., euid=..., labelReason=LSSupportsGameMode (Info.plist))
      15:41:44.336  Game mode status is now paused.
      15:41:44.478  Game mode enabled.
      15:41:44.486  Game mode status is now on.
      15:41:45.469  Game mode status is now paused.
      15:41:46.613  Game mode status is now on.
      15:42:09.406  Game mode status is now paused.
      15:42:10.451  Game mode disabled.
      15:42:10.550  Game mode status is now off.

Game Mode was on for about 23 s, until the exit, after one pause of about 1 s just after the start. Someone was using the keyboard when the game took the screen; whether that caused the pause was not looked into.

The adapter's reading: its own `q2_game_mode` function, fed this window, gave `on`, the value `pre.game_mode` gets. The run was started by hand, not by `bench.sh`, so no run record holds the line. No timing was taken.

## Checks

`bash tests/check-bench-quake2.sh`, `bash tests/check-ios.sh` (which now checks the game keys in the iOS, tvOS and visionOS templates, the macOS Info.plist and `make -n macos-app`'s layout, release and debug, with mutants) and the doc checks were run; outputs are in the hand-back.
