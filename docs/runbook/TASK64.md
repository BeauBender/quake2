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
- The Windows entry (`src/backends/windows/main.c`) includes `SDL_main.h` and is built from the
  system SDL, whose dynapi reads the variable the same way. `SetEnvironmentVariableA` clears
  it. Untested: CI builds Apple platforms only (record 0008).

## The change

- `src/backends/unix/main.c`: `unsetenv("SDL3_DYNAMIC_API")` as the first statement of
  `main`. The dedicated server builds this file too and has no SDL; the call is harmless.
- `src/backends/windows/main.c`: `SetEnvironmentVariableA("SDL3_DYNAMIC_API", NULL)`, first.
- `docs/DEPENDENCIES.md`: the SDL3 "Note" row.

## The check

`tests/check-sdl-dynapi.sh` (a `fast` check) builds the client, builds a scratch dylib that
exports `SDL_DYNAPI_entry` and writes a marker file when called, and runs
`release/quake2 -portable -datadir <empty scratch dir> +quit` with `SDL3_DYNAMIC_API` naming it.
With no game data the client initialises SDL, finds no renderer and exits
("Error: No usable renderer found!"); no game data is read. The marker must not exist, and the
log must contain `refresher initialization`, so a client that dies before SDL starts cannot
pass.

| State | Result |
| --- | --- |
| Before the fix (`dff67f6b`) | `check-sdl-dynapi: FAIL: SDL called SDL_DYNAPI_entry of the library SDL3_DYNAMIC_API named` |
| After the fix | `check-sdl-dynapi: OK` |
