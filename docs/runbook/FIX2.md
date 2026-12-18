# FIX2: the WITH_RPATH library-injection point and the last OpenAL acknowledgement

Card FIX2 (#42). Trust-boundary epic: the engine loads libraries only from the OS or the recorded dependency set, never from a directory next to the binary.

## What was wrong

The Makefile's `WITH_RPATH` option (default on) put `@executable_path/lib` (`$ORIGIN/lib` on Linux) on the client's runpath, and its own comment said it could "inject custom libraries". A `lib/` next to the binary could shadow a library. `LICENSE` also still listed `- libopenal` as a library used in library form, though OpenAL was removed.

## Read-only check before the removal

Nothing in the macOS build uses that path. SDL3 is linked statically into the client, and the renderer dylibs bind their `SDL_*` calls to the executable's copy. `otool -L` on `release/quake2` and `release/ref_soft.dylib` lists no `@rpath` or `@executable_path` dependency (the dylib lists only its own id).

`otool -l release/quake2 | grep -A2 LC_RPATH`:

- Before (today's Makefile): one entry, `path @executable_path/lib (offset 12)`.
- After: no output.

`ref_soft.dylib` had no `LC_RPATH` before.

## What changed

- `Makefile`: the option and its comment, the iOS `override WITH_RPATH := no`, the `make config` line and the rpath LDFLAGS block are gone. `grep -n rpath Makefile` prints nothing.
- `CLAUDE.md`: `WITH_RPATH` is out of the feature-switch list. `doc/` never mentioned it.
- `LICENSE`: only the `- libopenal` bullet is removed; every copyright notice stays. The card records this as an owner-reversible decision.
- `tests/check-removed-deps.sh`: a scan refuses `WITH_RPATH` and any `-rpath` in the Makefile. It was committed red first: it printed the seven Makefile lines above and exited 1 on the old Makefile, and is green on the new one.

## Proof

`make config` lists no `WITH_RPATH`. `make client ref_soft` and `make game server` build. If a later card needs an rpath for a bundled library, it adds a narrowly scoped one and changes the check with it.
