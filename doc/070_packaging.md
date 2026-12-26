# Notes for Package Maintainers

This guide shows how Portmanbeau Quake II should be packaged and what
assumptions the games makes regarding binary and game data locations.
This fork publishes no binary packages and targets Apple platforms only;
the notes below describe the layout of a `make` build on macOS.

Executables have no file extensions and libraries are given with the
*.dylib* extension.


## The Executables

Portmanbeau Quake II expects all binaries (executables and libraries) to be
in the same directory or, in the case of *game.dylib*, in the mod-specific
subdirectory.

So the binary directory should look somehow like this:

* /path/to/quake2/
  * quake2
  * q2ded
  * ref_metal.dylib and *ref_metal.metallib* (macOS only)
  * baseq2/
    * game.dylib
  * xatrix/
    * game.dylib
  * ... (the same for other addons)

Portmanbeau Quake II will get the directory, the `quake2` executable is in,
from the system and then look in that directory (and nowhere else!) for
the renderer library, `ref_metal.dylib`, or the `ref_<name>.dylib` of your
own that `vid_renderer` names. It will look for `game.dylib` there
first, but if it's not found in the binary directory, it will look for
it in all directories that are also searched for game data.  This is for
better compatibility with mods that might ship their own game library.

We want all binaries to be in the same directory to ensure that people
don't accidentally update only parts of their Portmanbeau Quake II
installation, so they'd end up with a new quake2 executable and an old
renderer library (`ref_metal.dylib`) and report weird bugs.

The static build (`make STATIC_MODULES=1 ...`, see the
[Installation Guide](020_installation.md)) links the game and the renderer
into the *quake2* executable and has no such libraries, but it needs
`ref_metal.metallib`, the renderer's shaders, beside the executable.


## The SYSTEMWIDE and SYSTEMDIR options

The Makefile allows to enable the *SYSTEMWIDE* feature to force Portmanbeau
Quake II to search the game data in an system specific directory. That
directory can be given in the Makefile. If no directory is given the
game defaults to */usr/share/games/quake2/*.

The `SYSTEMDIR` is meant to contain only the game data and *not* the
binaries. It allows several Quake2 source ports to share the same game
data.


## Alternative startup config

Portmanbeau Quake II has support for an alternative startup config. That
config overrides some global values with sane defaults. It may be a good
idea to install it. Copy yq2.cfg to the baseq2/ subdirectory in the
gamedata directory.


## Making a release

A release tag goes only on a commit of `main` that the nightly run of
`.github/workflows/macos.yml` verified: one scheduled run on that exact
commit that ran, without a selection, every check of `tests/ci-checks.txt` and
both CodeQL analyses, with no job failed, skipped, cancelled or missing. The
head of a pull request is never releasable, nor is a commit of `main` that
only the runs of a pull request or a push covered.

No night covers everything, whichever attempt passed. Its runner is a virtual
machine without ray tracing, where checks leave parts out and still pass,
above all the light's GPU probe of `tests/check-ref-metal.sh` with its mutants
and the real VideoToolbox scaling of `tests/check-upscale-vt.sh`, and the
checks of `tests/ci-local-only.txt` never run there. Step 2 covers these.

1. `git fetch origin`, then `scripts/release-tag.sh TAG SHA` with the full
   commit id. It makes nothing. On a releasable commit it prints the
   `git tag` command. On any other it says why not, and names the newest
   commit that is releasable, if there is one. When it prints an attempt above
   1, jobs of that run were run again and passed: that counts, but look at
   what failed in the first attempt.
2. Run the whole gate on that commit, on a Mac that is not a virtual machine
   and has ray tracing, the Metal compiler and the model of VideoToolbox's
   scaler (*docs/runbook/FIX261.md*):
   `GATE_ALL=1 CHECK_REF_METAL_DEVICE_REQUIRE=1 UPSCALE_VT_REQUIRE=1 scripts/test.sh`.
   Without the two `_REQUIRE` variables the probe and the scaling can be left
   out there too, and the gate still passes.
3. Look at the open code scanning alerts of `main`. The script says that
   CodeQL ran, not that it found nothing.
4. `scripts/release-tag.sh --create TAG SHA` makes the annotated tag in your
   clone.
5. `git push origin refs/tags/TAG` publishes it. The script never pushes.
   Make a GitHub release only from a tag that is there already
   (`gh release create TAG --verify-tag`), since GitHub otherwise makes the
   tag itself, on the tip of `main`.

GitHub chooses the commit of a nightly run: the tip of `main` when the run
starts, which can be many hours after its planned time. To release a newer
commit, wait for the next night. When a nightly run lost a job because no
runner took it, "Re-run failed jobs" on that run is enough: it runs on the
same commit. After a job was added or renamed on `main`, the script there
refuses the nights before that change: check out the night's own commit and run
the script of that commit, which judges its night.
