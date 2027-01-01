# Notes for Package Maintainers

This guide shows how Portmanbeau Quake II should be packaged and what
assumptions the games makes regarding binary and game data locations.
This fork targets Apple platforms only. The one package that it makes is
[the Mac download](#the-mac-download), a disk image; where a player finds it
is under [Getting the game](020_installation.md#getting-the-game). The notes
below describe the layout of a `make` build on macOS.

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
own that `vid_renderer` names. It looks for `game.dylib` in the directories
that it searches for game data, in the same order (see
[Executables](020_installation.md#executables)), and takes the first one that
it finds. So the directory that it writes to comes first: a `game.dylib` in
*~/Library/Application Support/Portmanbeau/baseq2/* is taken before the one in
*baseq2/* beside the executable. With `-portable` the one beside the executable
is the first. A mod's own directories come before every *baseq2/*, so that a
mod can ship its own game library.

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

GitHub chooses the commit of a nightly run: the tip of `main` when the run
starts, which can be many hours after its planned time. To release a newer
commit, wait for the next night. When a nightly run lost a job because no
runner took it, "Re-run failed jobs" on that run is enough: it runs on the
same commit. After a job was added or renamed on `main`, `scripts/release-tag.sh`
there refuses the nights before that change: check out the night's own commit
and run the script of that commit, which judges its night.

These are the steps, in the order in which they are done. Nothing is published
before step 8. From then on the tag is public, and from step 11 on the download.

1. `git fetch origin`. Then choose the commit and the name of the tag. The tag
   of a release with a Mac download is `v` and `APPVERSION` of
   *src/common/header/common.h* in that commit, for example `v1.0.0`. Then
   `scripts/release-tag.sh TAG SHA` with the full commit id. It makes nothing.
   On a releasable commit it prints the `git tag` command. On any other it says
   why not, and names the newest commit that is releasable, if there is one.
   When it prints an attempt above 1, jobs of that run were run again and
   passed: that counts, but look at what failed in the first attempt.
2. Run the whole gate on that commit, on a Mac that is not a virtual machine
   and has ray tracing, the Metal compiler and the model of VideoToolbox's
   scaler (*docs/runbook/FIX261.md*):
   `GATE_ALL=1 CHECK_REF_METAL_DEVICE_REQUIRE=1 UPSCALE_VT_REQUIRE=1 scripts/test.sh`.
   Without the two `_REQUIRE` variables the probe and the scaling can be left
   out there too, and the gate still passes.
3. Look at the open code scanning alerts of `main`. The script of step 1 says
   that CodeQL ran, not that it found nothing.
4. `scripts/release-mac.sh FOLDER`, in a clean checkout of that commit, makes a
   disk image to try. FOLDER is a folder that you made, outside the checkout.
5. Open the image, start the app from a copy, and read the read-me.
6. Let that app play the maps of the game:
   `scripts/play-maps.sh --app APP GAMEFOLDER`. On a Mac with ray tracing run it a
   second time, as `scripts/play-maps.sh --app APP --preset quality GAMEFOLDER`.
   Each run has to end with status 0. [The run over all maps](#the-run-over-all-maps)
   says what APP and GAMEFOLDER are, how long it takes and what it does not show.
   A line of the console that the script names can be harmless. Then it needs a
   row in the table `harmless` of the script. That is a new commit, which needs a
   nightly run of its own. So if you can, do this step before the day of the
   release too, with an app of `make macos-app`.

   Then, on a real Mac, once: `scripts/bench/presets.sh --take-screen SHA`, which
   times the graphics presets on `demo1`. It takes the whole screen for about 55
   minutes, and `BENCH_Q2_BASEDIR` names the game data. A person reads the table.
   On an M6 they compare it with *docs/runbook/TASK434.md*: the case `enhanced-1`
   had 60.5 frames a second there, `quality` (3/4 of the size, and no longer what
   the preset Quality gives) 55.8 and `balanced` (1/2) 84.2; `raytraced-0.5` had
   27.3 in *docs/runbook/TASK419.md*. On another Mac they compare it with the table
   of the release before, so keep the table with the notes of the release. For
   `demo2`, where *Ray traced* is slowest, `scripts/bench/bench.sh baseline put CASE
   SHA` does the same, with the screen and `BENCH_Q2_BASEDIR` as above, for the cases
   `look-5k-enhanced-1-demo2` (58.7) and `look-5k-raytraced-0.5-demo2` (15.9). No
   number stops the release by itself (*docs/decisions/0014-no-performance-gating.md*):
   one that is clearly lower gets a ticket, and a person decides.
7. `scripts/release-tag.sh --create TAG SHA` makes the annotated tag in your
   clone.
8. `git push origin refs/tags/TAG` publishes it. The script never pushes.
9. `scripts/release-mac.sh --draft FOLDER`, in the same checkout and with
   another FOLDER, an **empty** one, makes the image again and a draft release with
   it. This image is the one that players get. It has the same file name as that
   of step 4 and another SHA-256. The SHA-256 to give to others is the one of this
   step: the script prints it, and it stands in the text of the draft.
10. Check that image. Go to the FOLDER of step 9 (`cd`) and type
    `bash CHECKOUT/scripts/check-mac-download.sh --automatic IMAGE.dmg GAMEFOLDER CHECKSUM`,
    with the whole paths of your checkout and of GAMEFOLDER. CHECKSUM is the SHA-256
    in the text of the draft. The script starts the app out of the image, draws a
    map, loads a save after a restart and plays a demo with each graphics preset.
    Status 0 means that no step failed. Without `--automatic` it also asks a
    person about the picture, the sound and the controls, see
    [Game data on a Mac](020_installation.md#game-data-on-a-mac).
    It writes its report, `quake2-check.txt`, into the folder that you are in. In
    the checkout git would show that file, and step 9 would refuse the checkout as
    not clean. Never commit it.

    When a step failed, do not publish. Delete the draft on GitHub, and only the
    draft. If the image alone was at fault, do step 9 again with a new empty
    FOLDER. If the code has to change, the tag stays where it is, since it is
    public, and the repaired release gets the next version number, from step 1 on.
11. Read the draft on GitHub. Download the image from it once, and compare its
    `shasum -a 256` with the text of the draft. Then publish the draft there. The
    script never does.

Make a GitHub release only from a tag that is there already, since GitHub
otherwise makes the tag itself, on the tip of `main`. Step 9 sees to that. For a
release without a Mac download leave out steps 4, 5 and 9 to 11, take an app of
`make macos-app` for step 6, and make the release with
`gh release create TAG --verify-tag`.


### The run over all maps

`scripts/play-maps.sh --app APP GAMEFOLDER` is step 6 above. APP is an app of the
commit that gets the tag: the one out of the disk image, or the one that
`make macos-app` made there. GAMEFOLDER has the `baseq2` of the full game in it,
with `pak0.pak`, `pak1.pak` and `pak2.pak`. The script starts each map, saves, walks
away, loads, and looks whether the player is back. Then it takes one game through
the campaign, 39 levels entered 52 times, and reads its last save in a new start.
This took six to eight minutes on a virtual Mac on 2026-12-30
(*docs/runbook/TASK408.md*), in a small window and without a sound. Leave the
keyboard and the mouse alone while it runs. Status 0 means that all of it was
good. A line of the game's text with a word such as "error" or "cannot" in it is
a failure too, and is named, unless the script lists it as harmless. A skin or
another picture that is missing is named that way.

This way it draws no ray tracing, on any Mac. On a Mac that has it (the script
says `ray tracing: yes`), run it a second time with `--preset quality` in front of
GAMEFOLDER. The line `preset=2:...` then says which look that was.

It does not show these:

- the films between the units and the end picture: it gives the game no `video`
  folder, and a film that is not there ends at once;
- sound as a person hears it, and music;
- a controller, a key or the mouse: the player walks by commands;
- the menus, the full screen and the first start without settings;
- a death, and the save that the game makes by itself;
- an exit that is walked into: it goes to the next level by the exit's name;
- a level beyond the first seconds near its start;
- the free demo, a game with other players on their computers, and the mission packs.


### The Mac download

`scripts/release-mac.sh FOLDER`, in a clean checkout of the releasable
commit, makes the disk image and the text of the release in FOLDER. The
image has the app, the licences and a short read-me. The script builds in a
folder of its own, checks the finished image with
*scripts/release-mac-check.sh*, and publishes nothing. macOS sometimes stands
still while it makes the image. The script then ends that after two minutes,
tries once more, and stops with "failed: making the disk image" when the second
try stands still too: run it again.

`--test` makes an image of a commit that is not releasable, with TEST in its
name.

A release needs the script twice: in step 4 above for an image to try before the
tag is made, and in step 9, with `--draft` and when the tag is on GitHub, for the
image of the release. A second image of the same commit has another SHA-256. So
the two are two files, and step 10 looks at the second one, which nobody has
started before.

Without a Developer ID the app is signed ad hoc, and the read-me says how a
player opens it the first time. With one, set two variables for the command:
`RELEASE_MAC_IDENTITY`, the name of the "Developer ID Application" identity in
your keychain, and `RELEASE_MAC_NOTARY`, the name of a keychain profile that
`xcrun notarytool store-credentials` made. The app and the image are then signed,
notarized by Apple and stapled. When macOS asks for the key, choose "Allow",
never "Always Allow". **This way has not been run yet**: only the order of its
steps is tested, with stand-ins for Apple's tools.
