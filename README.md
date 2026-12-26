# Portmanbeau Quake II

![A pool on the map cool1, rendered by ref_metal with ray-traced lighting: the water mirrors the wall, the lamps and an Enforcer standing in a doorway](docs/images/readme-rt.png)

The map `cool1` in `ref_metal`'s *Ray traced* presentation
(`r_presentation 3`): the map's lights, the sun, the sky light and one
bounce are traced in place of the lightmap, and the pool is a traced
reflection (`r_rt_water`), with sky, bounce and reflection set stronger
than their defaults. The presentations and their cvars are described in
[doc/040_cvarlist.md](doc/040_cvarlist.md) (`r_presentation`, `r_rt_*`).

Screenshot: Quake II © id Software, rendered by this engine from a legally
owned copy of the game data, which is not included. This project is not
affiliated with or endorsed by id Software, Bethesda or Microsoft.

Portmanbeau Quake II is Quake II for Apple platforms, with a native Metal
renderer as its primary engine. It is a fork of
[Yamagi Quake II](https://github.com/yquake2/yquake2), which descends from
Icculus Quake II and id Software's Quake II source release, so the game,
its maps and its rules are id Software's. The fork keeps gameplay, the
savegame format and the network protocol as they are, and adds a renderer
and targets that upstream does not have: `ref_metal` with optional ray
tracing, MetalFX upscaling and denoising, HDR output, and builds for iOS,
iPadOS, tvOS and visionOS (simulator builds for the last two). Only Apple
platforms are built and tested
([docs/decisions/0008-apple-platforms-only.md](docs/decisions/0008-apple-platforms-only.md)).

The project's home is <https://github.com/BeauBender/quake2>. Bug reports
and patches are not accepted there. The fork was taken from Yamagi Quake II
at upstream commit `9dbf6992` (2026-10-15); see [FORK.md](FORK.md).

This fork is built with [Maxine](https://maxine.run), which runs coding
agents in their own virtual machines on a Mac. Its plugin plans, builds,
reviews and ships the work as a small engineering team would: changes come
from cards, are reviewed, pass the gate in `scripts/test.sh`, and land
through pull requests.

Game data is not in this repository and is required to run anything; see
[Build and run](#build-and-run) and
[doc/020_installation.md](doc/020_installation.md).

Gameplay, the network protocol and savegames are unchanged in every mode,
and no mode changes the game module, whose API is unchanged. The look is unchanged in the default setup: the Metal
renderer with its default presentation, Stock.
Every other look and effect below is optional.

## What this fork adds

Everything in this section is merged on `main`. Each item says how to turn
it on and where it is documented; cvars are described in
[doc/040_cvarlist.md](doc/040_cvarlist.md) and commands in
[doc/050_commands.md](doc/050_commands.md).

* **The Metal renderer, `ref_metal`.** A native renderer for macOS, also
  linked into the iOS, iPadOS, tvOS and visionOS builds, where it is the
  only renderer. It draws the world, models, water, sky, sprites, beams and
  particles, and its frames are checked against recorded ones
  (record and replay of renderer frames,
  [doc/100_renderpins.md](doc/100_renderpins.md)). On macOS it is the default
  renderer. See "Graphics
  (Metal only)" in [doc/040_cvarlist.md](doc/040_cvarlist.md) and the plan
  in [docs/plans/ref-metal-native.md](docs/plans/ref-metal-native.md).
* **Ray tracing.** Hardware-accelerated effects layered on the stock
  lighting, on a GPU that reports ray-tracing support (Apple GPU family 6
  or later; the renderer prints which path it took at start, and
  `r_rt_available` says whether it has one): ray-traced shadows for dynamic
  lights (`r_rt_shadows 1`), a sun (`r_rt_sun 1`), ambient occlusion
  (`r_rt_ao 1`) and water reflections (`r_rt_water 1`). All are off by
  default. They need a device that traces rays. The video menu's Ray
  tracing screen sets them, with a temporal
  accumulation and a bilateral denoiser (`r_rt_temporal`,
  `r_rt_denoiser 1`). The design is in
  [docs/plans/metal-raytracing-design.md](docs/plans/metal-raytracing-design.md).
* **Presentations.** `r_presentation` (video menu, "presentation") selects
  the look of the whole picture: `0` Stock, the default, `1` Enhanced (the
  stock lighting with the four ray-traced effects above on), `2` Retro (a
  16-bit 3dfx Voodoo-class look, needs no ray tracing) and `3` Ray traced
  (RT-primary), which replaces the lightmap with direct light from the
  map's lights, sky light, the sun and one bounce of indirect light, one
  ray each. Enhanced and Ray traced need ray tracing, and the menu offers
  Ray traced only on a GPU with the MetalFX temporal scaler. Retro is
  greyed in the video menu, "awaiting review", until the owner accepts the
  look; the console still sets it. See `r_presentation` in
  [doc/040_cvarlist.md](doc/040_cvarlist.md).
* **MetalFX upscaling and denoising.** `r_metalfx 1` is the spatial
  scaler, `2` the temporal scaler and `3` the temporal denoised scaler;
  `r_metalfx_scale` sets the size the 3D view is drawn at.
  `r_rt_denoiser 2` runs the denoised scaler on the ray-traced effects.
  `r_metalfx_modes` says what the GPU has. The choices are in the video
  menu, greyed with a reason where they do not apply
  ([doc/040_cvarlist.md](doc/040_cvarlist.md)). Decisions
  [0011](docs/decisions/0011-metalfx-framework.md) and
  [0012](docs/decisions/0012-metalfx-in-the-client.md).
* **VideoToolbox and MetalFX texture upscaling, macOS.**
  `upscale_textures 2 vt` (or `4`) writes upscaled PNG replacements of the
  game's textures with VideoToolbox's machine-learning scaler (macOS 26 or
  later), `upscale_textures 2 metalfx` does so with MetalFX's spatial
  scaler, and `r_retexturing 1` loads them. See
  [doc/030_configuration.md](doc/030_configuration.md) and
  [decision 0013](docs/decisions/0013-videotoolbox-in-the-client.md).
* **HDR and EDR output.** `r_hdr 1` draws into a 16-bit floating-point
  target and shows it with extended dynamic range, tone mapped to a peak
  set by `r_hdr_peak` and held to the display's headroom;
  `metal_hdr_info` prints the layer's state. It is in the video menu, and
  the MetalFX scalers run on its 16-bit colour. Off by default; see
  [doc/040_cvarlist.md](doc/040_cvarlist.md). Run on a Mac; see
  In progress for the iPhone.
* **A tuning harness.** `rt_preset` saves and loads presets of the
  ray-tracing settings and `rt_ab` toggles between your own settings and
  the defaults, or a preset set with `rt_preset ab` ([doc/050_commands.md](doc/050_commands.md)).
* **A settings optimizer.** `optimize run` plays a benchmark demo and
  suggests the ray-tracing and MetalFX settings that best meet a target
  you set (`optimize_target`); `optimize undo` puts back the B side and A/B
  state from before the run (it reverts no setting, since `optimize` never writes
  one). It is never a gate ([doc/050_commands.md](doc/050_commands.md),
  [decision 0014](docs/decisions/0014-no-performance-gating.md)).
* **iPhone and iPad.** `make ios` builds an app for the simulator and
  `make ios IOS_SDK=iphoneos` an unsigned device build that
  `scripts/ios-device.sh` signs with your own developer identity and
  installs; its `deploy` command does all of it and copies the game data. The game, `ref_metal` and the vendored SDL3 are linked into one
  executable. Touch controls (a move stick, a look stick and buttons, drawn
  inside the safe area), a physical gamepad, and the game data from the
  Files app are in; `in_touch` turns the touch controls on or off. The
  window follows the iPhone Duo's change of size live, with no renderer
  restart; a real fold is not shown yet. See "Game data on iPhone and
  iPad", "Playing on iPhone and iPad" and "The iPhone Duo" in
  [doc/020_installation.md](doc/020_installation.md) (the simulator build
  is "iPhone and iPad (simulator)") and "Touch controls" in
  [doc/040_cvarlist.md](doc/040_cvarlist.md).
* **tvOS (Apple TV simulator).** `make ios IOS_SDK=appletvsimulator`. The
  menus work with the Siri Remote or a controller. A real Apple TV is not
  verified, and an Apple TV has no Files app, so how the game data gets
  onto one is not settled. See "Apple TV (simulator)" in
  [doc/020_installation.md](doc/020_installation.md).
* **visionOS (Apple Vision Pro simulator).** `make ios IOS_SDK=xrsimulator`.
  The game runs in a window on `ref_metal`, with the game data in the app's
  *Documents* folder (the Files app), a controller and pinch input. It is
  not run on a headset. See "Apple Vision Pro (simulator)" in
  [doc/020_installation.md](doc/020_installation.md).
* **A macOS app, and Game Mode.** `make macos-app` builds `Quake2.app`, the
  client, the game and `ref_metal` in one bundle. Its Info.plist, and those
  of the iPhone, Apple TV and Vision Pro apps, carry the keys that let the
  system's Game Mode apply. See
  [doc/020_installation.md](doc/020_installation.md).
* **No package manager, no system SDL.** On macOS the client builds SDL3 from the
  vendored source in `third_party/SDL3/` into a static library. The build
  needs Xcode's toolchain and Apple's Metal compiler, a separate Xcode
  component (`xcodebuild -downloadComponent MetalToolchain`), or
  `make METAL_SHADERS=no`, which builds without that compiler and leaves the
  Metal renderer unable to start. PNG, JPEG and TGA textures are decoded
  with Apple's ImageIO. See [CLAUDE.md](CLAUDE.md) and
  [docs/DEPENDENCIES.md](docs/DEPENDENCIES.md).
* **Static modules.** `make STATIC_MODULES=1 client`
  links the game and the Metal renderer into the executable, with no `dlopen`.
  It is the way to the platforms that forbid loading code at run time; a
  code mod in a game directory is not loaded in that build.
* **MD5 models in the Metal renderer.** `import_md5 <pak>` copies the
  re-release's MD5 models from your own copy of its `pak0.pak` into the
  write directory, and `r_md5 1` (off by default) draws them, in the place
  and pose of the originals but for a few frames, and in the ray-traced
  scene too.

Removed, to shrink what has to be trusted
([docs/plans/trust-boundary.md](docs/plans/trust-boundary.md),
[docs/DEPENDENCIES.md](docs/DEPENDENCIES.md)):

* HTTP downloads and libcurl
* the OpenAL sound backend; SDL audio is the only backend
* the older renderers; Metal is the only one, and the game does not run
  on a system without it. The dedicated server and the game library still
  build on other systems
* zip pack files; packs are `.pak` only
* CMake and the Windows build scripts; GNU Make is the only build
* SDL2 support; SDL3 is the only SDL

Hardened: the download path and the asset loaders. See the architecture
review [docs/reviews/2026-11-17-fork-window.md](docs/reviews/2026-11-17-fork-window.md),
the per-card results in [docs/runbook/INDEX.md](docs/runbook/INDEX.md) and
the trust-boundary plan
[docs/plans/trust-boundary.md](docs/plans/trust-boundary.md). The unit suite
also runs under AddressSanitizer and UndefinedBehaviorSanitizer
(`tests/check-unit-sanitizers.sh`), in the gate and in CI.

## In progress

Open cards for work that is started, or that waits on a device or a
decision. None of this is described as working.

* HDR on an iPhone: the display's headroom is read now; confirming it on an
  EDR iPhone is [#1033](https://github.com/BeauBender/quake2/issues/1033). HDR in the Metal renderer as a whole is card
  [#553](https://github.com/BeauBender/quake2/issues/553).
* The iPhone Duo in portrait: reference frames ([#484](https://github.com/BeauBender/quake2/issues/484)). The iPhone and iPad
  app opens in portrait and follows a turn on the simulators ([#795](https://github.com/BeauBender/quake2/issues/795)), and
  the touch controls have a portrait layout ([#800](https://github.com/BeauBender/quake2/issues/800)); neither has been run
  on a device.
* The Retro presentation: reference frames ([#533](https://github.com/BeauBender/quake2/issues/533)).
* The ray-tracing cost tables on the Mac ([#835](https://github.com/BeauBender/quake2/issues/835)), the denoiser's follow-ups
  ([#905](https://github.com/BeauBender/quake2/issues/905), [#914](https://github.com/BeauBender/quake2/issues/914)) and the settings optimizer's follow-up ([#1361](https://github.com/BeauBender/quake2/issues/1361)).
* Render-stage ray queries on a GPU of Apple family 9 or later, as
  `r_rt_stage 1`, a development setting off by default ([#856](https://github.com/BeauBender/quake2/issues/856)).

## Planned

Open backlog cards. Nothing here exists yet.

* Apple TV: where the game data lives on a real Apple TV, and a run on one
  ([#1215](https://github.com/BeauBender/quake2/issues/1215)).
* Apple Vision Pro: a person's check of look-and-pinch menus, a window
  resize and typing, on the simulator or a headset
  ([#1288](https://github.com/BeauBender/quake2/issues/1288)).
* iPhone and iPad: touch, a controller and a run on a device ([#490](https://github.com/BeauBender/quake2/issues/490)); ray
  tracing on an iPhone, checked effect by effect ([#959](https://github.com/BeauBender/quake2/issues/959)).
* Ray-tracing cost on modest hardware: an M1 Mac and an iPhone ([#249](https://github.com/BeauBender/quake2/issues/249),
  [#539](https://github.com/BeauBender/quake2/issues/539)); hardware-RT tuning on M3 or later ([#32](https://github.com/BeauBender/quake2/issues/32)); refit against rebuild
  of the acceleration structures ([#105](https://github.com/BeauBender/quake2/issues/105)).

## Build and run

This repository holds the engine only. It has none of Quake II's game data
(maps, models, textures, sounds), and nothing runs without it. To play, you
need your own licensed copy of Quake II, for example the CD release or the
Steam or GOG.com version, and you supply its files yourself. The game data
is id Software's copyrighted work; it is not distributed here, and it must
never be committed to this repository.

1. Build the engine:

   ```sh
   make                      # client, server, game and the renderer, into release/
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
make ref_metal                       # the Metal renderer alone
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
no library is installed. `make` also compiles the shaders of the Metal
renderer, which needs Apple's Metal compiler, a separate Xcode component
(`xcodebuild -downloadComponent MetalToolchain`), or
`METAL_SHADERS=no`. The dedicated server and the game module need only the
Xcode toolchain.

CI builds and tests on macOS only. It builds the default targets, links the
static modules executable (`tests/check-static-modules.sh --full`), runs the
unit tests, the coverage check and the invariants in `tests/ci-checks.txt`.
Those include `check-ios.sh`, which compiles the iOS simulator objects and,
when the iPhone SDK is present, the device objects; `check-tvos.sh` and
`check-visionos.sh`, which compile the tvOS and visionOS simulator objects
when the runner image has those SDKs and otherwise report skipped; and
`check-unit-sanitizers.sh`. CodeQL, nightly, compiles `ref_metal` without its
shaders, and Cppcheck analyses the source on a Linux runner.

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

The repository is public to read. The project is maintained by one person.
Issues and pull requests are not open to others, so bug reports and
patches are not accepted here.

## Upstream and credits

* [Yamagi Quake II](https://github.com/yquake2/yquake2), the upstream of
  this fork. Bugs in upstream belong in its tracker.
* Icculus Quake II, on which Yamagi Quake II is built.
* id Software's Quake II 3.21 source release.

The files in this repository are modified from upstream; the git history
is the record of every change. Released under the GPL version 2; see [LICENSE](LICENSE). The copyright
notices are upstream's and are unchanged.
