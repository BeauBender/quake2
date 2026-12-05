# Portmanbeau Quake II

Portmanbeau Quake II is based on Yamagi Quake II, which descends from
Icculus Quake II and id Software's Quake II source release. It is a
long-lived fork, an enhanced client for id Software's Quake II. It exists
for two reasons: to run and extend the game on code that can be read and
verified in full, and to give it a native renderer on Apple platforms.
The project's home is <https://github.com/BeauBender/quake2>. Bug reports
and patches are not accepted there.

The fork was taken from Yamagi Quake II at upstream commit `9dbf6992`
(2026-10-15) and was byte-identical to it at that point.
Game data is not in this repository and is required to run
anything; see [doc/020_installation.md](doc/020_installation.md).

Gameplay, the network protocol, savegames and the game module are unchanged
in every mode. The look is unchanged in the default setup: the stock
renderers, and the Metal renderer with its default presentation, Stock.
Every other look and effect below is optional.

## How it differs from upstream

Removed, to shrink what has to be trusted
([docs/plans/trust-boundary.md](docs/plans/trust-boundary.md),
[docs/DEPENDENCIES.md](docs/DEPENDENCIES.md)):

* HTTP downloads and libcurl
* the OpenAL sound backend; SDL audio is the only backend
* the OpenGL ES renderers
* zip pack files; packs are `.pak` only
* CMake and the Windows build scripts; GNU Make is the only build
* SDL2 support; SDL3 is the only SDL

Added, all optional:

* A native Metal renderer, `ref_metal`
  ([docs/plans/ref-metal-native.md](docs/plans/ref-metal-native.md)). It is
  in the tree, `make ref_metal` builds it (it is not part of plain `make`),
  and `+set vid_renderer metal` selects it.
* Four ray-traced effects, each off by default: dynamic-light shadows
  (`r_rt_shadows`), ambient occlusion (`r_rt_ao`), water reflections
  (`r_rt_water`) and sun light (`r_rt_sun`). They need a device that traces
  rays.
* Four presentations, set with `r_presentation`: 0 Stock, the default;
  1 Enhanced, the stock lighting with the four effects on; 2 Retro, a
  16-bit dithered look; 3 Ray traced, the lightmap replaced by traced direct
  light. Retro and Ray traced are greyed in the video menu, "awaiting
  review", until the owner accepts the look; the console still sets them.
  Enhanced and Ray traced need ray tracing. See
  [docs/plans/presentation-modes.md](docs/plans/presentation-modes.md) for the
  design and [doc/040_cvarlist.md](doc/040_cvarlist.md) for the cvars.
* HDR output, `r_hdr`, off by default
  ([doc/040_cvarlist.md](doc/040_cvarlist.md)).
* MetalFX upscaling, `r_metalfx`, off by default
  ([doc/040_cvarlist.md](doc/040_cvarlist.md)).
* A tuning harness, the commands `rt_preset` and `rt_ab`: saved presets and
  an A/B toggle against your own settings
  ([doc/050_commands.md](doc/050_commands.md)).
* A settings optimizer, the `optimize` command and the `optimize_*` cvars. It
  suggests settings and is never a gate
  ([doc/050_commands.md](doc/050_commands.md),
  [docs/decisions/0014-no-performance-gating.md](docs/decisions/0014-no-performance-gating.md)).

Hardened: the download path and the asset loaders. See the architecture
review [docs/reviews/2026-11-17-fork-window.md](docs/reviews/2026-11-17-fork-window.md),
the per-card results in [docs/runbook/INDEX.md](docs/runbook/INDEX.md) and
the trust-boundary plan
[docs/plans/trust-boundary.md](docs/plans/trust-boundary.md). The unit suite
also runs under AddressSanitizer and UndefinedBehaviorSanitizer
(`tests/check-unit-sanitizers.sh`), in the gate and in CI.

## Build and run

This repository holds the engine only. It has none of Quake II's game data
(maps, models, textures, sounds), and nothing runs without it. To play, you
need your own licensed copy of Quake II, for example the CD release or the
Steam or GOG.com version, and you supply its files yourself. The game data
is id Software's copyrighted work; it is not distributed here, and it must
never be committed to this repository.

1. Build the engine:

   ```sh
   make                      # client, server, game and the renderers, into release/
   make server game          # the parts that need no SDL
   scripts/test.sh           # the gate; every commit must pass it
   ```

2. Set up the game data from your copy, in a directory of its own:
   * Copy `pak0.pak` and the `video/` folder from your Quake II into a
     `baseq2/` folder there.
   * A full version also needs the 3.20 patch. The guide calls it required,
     and recommends applying it by hand even to a copy sold already patched.
   * The addons, The Reckoning and Ground Zero, need their own `pak0.pak`, in
     `xatrix/` and `rogue/`.
   * The soundtrack is optional and has to be extracted from the CD or copied
     from the GOG.com release.

   The exact steps and the files' MD5 checksums are in
   [doc/020_installation.md](doc/020_installation.md), under "The Full
   Version" and "Music Extraction". The free demo, with only the first few
   levels, also runs; it is set up as that guide's "The Demo Version" says.

3. Run the game, pointing `-datadir` at the directory that holds `baseq2/`:

   ```sh
   release/quake2 -datadir /path/to/quake2 -portable
   ```

   `-portable` keeps the configuration and the saves next to the binary.

On iPhone and iPad the app holds no game data either: you copy your
`baseq2/` files into the app's folder in the Files app (see "Game data on
iPhone and iPad" in [doc/020_installation.md](doc/020_installation.md)).

### Other Apple builds

```sh
make ref_metal                       # the Metal renderer; then run with +set vid_renderer metal
make ios                             # iOS simulator app, static, ref_metal
make ios IOS_SDK=iphoneos            # iPhone and iPad device
make ios IOS_SDK=appletvsimulator    # Apple TV simulator
make ios IOS_SDK=xrsimulator         # Apple Vision Pro simulator
```

`scripts/ios-sim.sh` runs the simulator app and `scripts/ios-device.sh`
signs, installs and launches the device app. The steps are in
[doc/020_installation.md](doc/020_installation.md): "Compiling one
executable with the modules linked in (MacOS)", "iPhone and iPad
(simulator)", "Apple TV (simulator)", "Apple Vision Pro (simulator)" and
"Running on an iPhone or iPad".

### Platforms and what CI checks

The targets are macOS, iOS, iPadOS, tvOS and visionOS. Linux, the BSDs and
Windows are unmaintained (see
[docs/decisions/0008-apple-platforms-only.md](docs/decisions/0008-apple-platforms-only.md)).

On macOS the client builds SDL3 from its own source in `third_party/SDL3`, so
nothing is installed. The dedicated server and the game module need only the
Xcode toolchain.

CI builds and tests on macOS only. It builds the default targets, links the
static modules executable (`tests/check-static-modules.sh --full`), runs the
unit tests, the coverage check and the invariants in `tests/ci-checks.txt`.
Those include `check-ios.sh`, which compiles the iOS simulator objects and,
when the iPhone SDK is present, the device objects; `check-tvos.sh` and
`check-visionos.sh`, which compile simulator objects only; and
`check-unit-sanitizers.sh`. CodeQL compiles `ref_metal` without its shaders,
and Cppcheck analyses the source on a Linux runner.

Built only locally, never in CI: the linked app bundles (`tests/check-ios.sh
--full` builds the iOS simulator bundle with `make ios` and, with the iPhone
SDK, the device bundle with `make ios IOS_SDK=iphoneos`), the Metal shaders,
runs in a simulator or on a device, and any run with game data.

## Documentation

* [doc/010_index.md](doc/010_index.md): the user documentation. It comes
  from upstream and is updated as features are removed.
* [FORK.md](FORK.md): where the fork came from, the `upstream` remote and
  the sync policy.
* [docs/README.md](docs/README.md): a map of the repository for working on
  the code, with the plans and decision records.

## Contributing

The repository is public to read. Issues and pull requests are open to its
owner only, so bug reports and patches are not accepted here.

## Upstream and credits

* [Yamagi Quake II](https://github.com/yquake2/yquake2), the upstream of
  this fork. Bugs in upstream belong in its tracker.
* Icculus Quake II, on which Yamagi Quake II is built.
* id Software's Quake II 3.21 source release.

The files in this repository are modified from upstream; the git history
is the record of every change. Released under the GPL version 2; see [LICENSE](LICENSE). The copyright
notices are upstream's and are unchanged.
