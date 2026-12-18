# Neutralise SDL's dynamic API override (TASK64)

The statically linked SDL3 honours the environment variable `SDL3_DYNAMIC_API`: a library
path in it makes SDL forward every call to that library. A compiler flag cannot turn this
off (`third_party/SDL3/src/dynapi/SDL_dynapi.h` refuses a command-line `SDL_DYNAMIC_API`),
and `third_party/` is not edited. The client clears the variable at the top of `main`.

## When SDL reads the variable

Traced in the vendored source before the fix:

- The read is in `SDL_InitDynamicAPILocked` (`third_party/SDL3/src/dynapi/SDL_dynapi.c`,
  `getenv(SDL_DYNAMIC_API_ENVVAR)` on Unix, `GetEnvironmentVariableA` on Windows), reached
  only through `SDL_InitDynamicAPI`.
- `SDL_InitDynamicAPI` is called from the `_DEFAULT` stubs the jump table starts with (the
  `SDL_DYNAPI_PROC` block that defines `fn##_DEFAULT`), that is, at the first SDL call of the
  process.
- There is no constructor: `grep` for `constructor` over `third_party/SDL3/src` finds one
  comment (in `hidapi/ios/hid.m`) and `dynapi/` has none. Nothing reads the variable at load
  time, so clearing it at the top of `main` works, provided no SDL call runs before `main`.
- No SDL call runs before `main`. On macOS `SDL_main.h` is not included by the client's
  `main.c` and `main` is the C entry point. On iOS, tvOS and visionOS `SDL_main.h` renames
  `main` to `SDL_main` and SDL's UIKit `main` runs `UIApplicationMain`; there
  `SDL_DYNAMIC_API` is 0 (`SDL_dynapi.h`, `TARGET_OS_IPHONE`), so the variable is never read.
  The `unsetenv` runs there too and does nothing of interest.
- Windows is not covered. `src/backends/windows/main.c` includes `SDL_main.h` without
  `SDL_MAIN_HANDLED`, which renames our `main` to `SDL_main` and adds SDL's own entry point;
  that calls `SDL_RunApp`, which reads the variable before our code runs, so a clear in `main`
  would be too late. Windows is not built or tested (record 0008). A fix would need
  `SDL_MAIN_HANDLED` plus `SDL_SetMainReady` and its own clear before the first SDL call; it is not done.

## The change

- `src/backends/unix/main.c`: `unsetenv("SDL3_DYNAMIC_API")` directly after the two `setvbuf`
  lines at the top of `main`, before any call that can reach SDL. The dedicated server builds
  this file too and has no SDL; the call is harmless.
- `docs/DEPENDENCIES.md`: the SDL3 "Note" row.

## The check

`tests/check-sdl-dynapi.sh` (a `fast` check) builds the client, builds a scratch dylib that
exports `SDL_DYNAPI_entry` and writes a marker file when called, and runs
a copy of `release/quake2` in the scratch directory, `-portable -datadir <empty scratch dir> +quit` with `SDL3_DYNAMIC_API` naming it.
With no game data the client initialises SDL, finds no renderer and exits
("Error: No usable renderer found!"); no game data is read. The marker must not exist, and the
log must contain `refresher initialization`, so a client that dies before SDL starts cannot
pass.

| State | Result |
| --- | --- |
| Before the fix (`dff67f6b`) | `check-sdl-dynapi: FAIL: SDL called SDL_DYNAPI_entry of the library SDL3_DYNAMIC_API named` |
| After the fix | `check-sdl-dynapi: OK` |

## Rework round 1

- I1 (Windows ran too late): the Windows change is taken out of `src/backends/windows/main.c`
  (the file is back to its state before TASK64), and the docs above and `docs/DEPENDENCIES.md`
  now say Windows is not covered, why, and what a fix would need. Nothing is implemented there.
- I2 (the check touched the real `release/`): with `-portable` the binary's own directory is
  searched and written. The check now copies `release/quake2` to `<scratch>/bin/quake2` after
  the build and runs the copy, so the binary's directory is scratch too.
- Proof, planted file: `release/baseq2/autoexec.cfg` holding `echo PLANTED_AUTOEXEC_READ` sits
  next to the real `release/quake2`; the copy run in the check's layout does not execute it
  (the log has no `PLANTED_AUTOEXEC_READ`), while running `release/quake2` itself does.
- Proof, listing: `find release | sort` before and after a check run is identical (no
  `qconsole.log`, `console_history.txt` or `scrnshot` added).
- N4 stays as it was: the marker and the `refresher initialization` line are the judge.

## Round after main

- I1 (correctness): the check ran `make client` in the shared checkout and copied `release/quake2`,
  while the gate runs checks in parallel. It now builds in its own `mktemp -d` tree, as
  `tests/check-unit-sanitizers.sh` does (copy of `Makefile` and `src`, `third_party/sdl3.make`, a
  symlink to `third_party/SDL3`) and uses `<tree>/release/quake2`. It writes nothing outside the
  scratch directory.
- N2 (correctness): `config.mk` is not copied, and `DEBUG= STATIC_MODULES=` are on the make line, so
  neither an untracked `config.mk` nor those variables in the environment change the build.
- I2 and N1 (spec, correctness): the INDEX line says Windows is not covered, and the check's header
  names `src/backends/unix/main.c`.
- Proof: `git status --porcelain --ignored` and `ls -d release build` are the same before and after a
  run (no `release/` or `build/` exists); the plain run prints `check-sdl-dynapi: OK`; a scratch
  copy of the tree with the `unsetenv` line deleted prints `check-sdl-dynapi: FAIL: SDL called
  SDL_DYNAPI_entry of the library SDL3_DYNAMIC_API named`.
- Wall time: the one engine run is bounded by a perl alarm of 60 seconds, written in `tests/baselines/wallclock-selftests.txt` as one `alarm` use.

## Gate fix, 2026-12-18

- The merge gate failed `tests/check-unix-linebuf.sh`: `main()` must start with `setvbuf(stdout, ...)`,
  and TASK64 had put `unsetenv("SDL3_DYNAMIC_API")` first. In `src/backends/unix/main.c` the two
  `setvbuf` lines are first again and the `unsetenv` follows them. `setvbuf` makes no SDL call, and the
  first SDL-reaching call in `main()` is `Qcommon_Init(argc, argv)`, after the argument loop, so the
  variable is still cleared before SDL starts.
- `tests/check-sdl-dynapi.sh` needed no change: it judges the behaviour (the marker file and the
  refresher line), not the statement order, so it holds for any placement before the first SDL call.
  `check-unix-linebuf.sh` is unchanged.
- Proof, scratch edits of `main.c`, reverted after: with the `unsetenv` deleted, and with it moved to
  just after `Qcommon_Init`, the check prints `check-sdl-dynapi: FAIL: SDL called SDL_DYNAPI_entry of
  the library SDL3_DYNAMIC_API named`. No mutant case is added to the check: each would be a second
  full client build, and the baseline of the wall-clock self-tests is unchanged.
