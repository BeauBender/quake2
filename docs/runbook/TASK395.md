# TASK395: one command makes the Mac download

Card: TASK395 (#1689). How to use it: "The Mac download" in [the packaging guide](../../doc/070_packaging.md).

## What the image has

The app, a link to *Applications*, *Read me first.txt* and the folder *Licences*. The app has a copy of that folder, because
a player keeps only the app.

- **The source.** `scripts/release-mac.sh` builds from `git archive` of the commit, in a folder below `$TMPDIR`, with an
  environment of its own. A `config.mk`, a flag or an old object of the checkout cannot get in. The read-me, the text of the release
  and `SourceCommit` in the Info.plist name the commit.
- **The licences.** Which parts are built in was read from the compiler's own lists (`*.d`): the game, stb_vorbis, Gyro, and SDL
  3 with HIDAPI, yuv2rgb, miniz, stb_image, a part of SDL_gfx, the headers of OpenGL ES, EGL and Vulkan by the Khronos Group,
  and the header of OpenGL by the Mesa project (`include/SDL3/SDL_opengl.h`). HandmadeMath, glad and stb_image_resize are gone
  from the tree. *LICENSE* has all but the last four (stb_image, SDL_gfx, Khronos, Mesa). *Other notices.txt* takes the text of
  those from the source. The Vulkan headers are the exception: their licence is Apache 2.0, whose text is not in the tree, so
  the file names the licence and gives its address. It also lists each file of SDL that names another owner, from the compiler's
  lists. `LICENSE` itself was not changed.
- **The shader library.** codesign refuses a file in *Contents/MacOS* that is no program ("code object is not signed at all").
  So `ref_metal.metallib` is in *Contents/Resources* in the download, with a link in its old place, where the renderer opens it.
  `make macos-app` is unchanged.

## What macOS asks a player

Read on 2026-12-26:

- [Open a Mac app from an unknown developer](https://support.apple.com/guide/mac-help/mh40616/mac), in the guide for macOS 27:
  System Settings, Privacy & Security, "Open Anyway", then the login password. The button is there for about an hour after
  the player tried to open the app.
- [Safely open apps on your Mac](https://support.apple.com/en-us/102445), of May 27, 2026: the same way, and the app is an
  exception from then on.

The read-me says these steps and nothing else: no advice to switch Gatekeeper off or to type a command. The steps were not
tried on a downloaded copy.

## Signing

- **Ad hoc:** the two libraries, then the app with the same entitlement (FIX545), then `codesign --verify --deep --strict`.
- **With a Developer ID: not run yet**, there is none. The libraries and the app are signed with the hardened runtime; the
  app goes to Apple as a ZIP and gets its ticket, so that a copy of it opens without a network; then the image is made, signed,
  notarized and stapled too. Each wait is an hour at most, and the answer must be "Accepted", because `notarytool` can end
  well on a file that Apple refused.
- **One entitlement,** `com.apple.security.cs.disable-library-validation`. The hardened runtime loads only libraries of the same
  signer or of Apple. The app's own are, but the game library of an addon or a mod, which `doc/020_installation.md` tells players to
  add, is not.

## The first start with a mod's folder that is a link

A first start fills the screen, and a start is a first one when no settings are saved (`src/common/frame.c`). With a mod, the
settings of the game without it were looked for at the mod's folder and "..". When that folder is a link, the system
follows ".." from the link's target, so saved settings were missed. The path is now built from the folder that the game
writes in. `config_first_start_fills_the_screen` in `tests/unit/test_config_kept.c` holds it.

## Tests

`tests/check-release-mac.sh` makes a small game in a scratch repository with the real script. It holds the order of the steps, a
failure at each one, the refusals, a signal, and each kind of bad image (a program for Intel, a library of the build machine, a
search path, a home path, a host or an account name, game data, another version or commit, a changed file after signing).

A pipe into the search of names lost what it found, since a pipe has a shell of its own; the case with an extended attribute
showed it.

A signal is tried while the app is signed, while the image is attached to be checked (before it is there, after, and when it
cannot be detached), just before and just after the image gets its name in the folder, and during `gh`. The script says each time
what there is.

What the check of an image does not see: text inside compressed data, such as the pictures of the icon and the logs in
`.fseventsd`, and a host or account name shorter than three characters; it says when it leaves such a name out.

## The old release on GitHub

"Pull request evidence" (tag `pr-evidence`) is a pre-release with pictures of pull requests, eight files, none of them a program. GitHub
never marks a pre-release as the latest one. Nothing on GitHub was changed.

## Runs

On 2026-12-26, in a virtual machine with macOS 27, whose GPU has no ray tracing. Each start was from a copy of the app out of the
image, in a window, with a scratch home and the full game's data: the map `base1`, a screenshot, quit.

- **The image,** a test build of this change (`--test`): made in under a minute, 3.7 MB, and its check passed.
- **Ad hoc, as in the image:** it started, loaded the renderer and the game library, and ended with exit 0.
- **The hardened runtime, tried ad hoc:** with the entitlement the same start works. Without it macOS refuses
  `ref_metal.dylib` ("different Team IDs"). An ad hoc signature has no team, so this shows that the entitlement does its work;
  it does not show a start with a Developer ID.

`hdiutil create` says on macOS 27 that it is deprecated in favour of `diskutil image create`. It still works, and older systems lack the other. It can stand still: [FIX546](FIX546.md) has the limit and why the image is still made this way.

Not shown: a download through a browser with the way through System Settings, a start from *Applications* by a double click, and
`--draft` on GitHub.
