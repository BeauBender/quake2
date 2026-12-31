# Portmanbeau Quake II Documentation

Welcome to the Portmanbeau Quake II documentation. Here is documented how
Portmanbeau Quake II is installed and configured. Please make sure to read
through the whole guide before asking questions!

Portmanbeau Quake II is based on id Software's Quake II source release.
[FORK.md](../FORK.md) names the project and the commit its code was taken
from; the git history is the record of every change since.

Some general hints:

* No matter what's the current keyboard layout or on which platform the
  game is running, the console is always opened and closed by pressing
  **Left Shift + Escape**.
* Portmanbeau Quake II saves its configuration, savegames and screenshots to
  *~/Library/Application Support/Portmanbeau*, a folder no other Quake II
  uses. It does not look for the files of another Quake II. To bring them
  along, copy the folder yourself before the first start, for example
  `cp -R ~/.yq2 ~/Library/Application\ Support/Portmanbeau` (or
  *~/.local/share/YamagiQ2* in place of *~/.yq2*).
  If you have started the game already, move its new folder away first, or
  the copy ends up inside it.
  If Portmanbeau Quake II is started with the `-portable` switch all data is
  saved in the same directory as the executables. On iOS, iPadOS, tvOS and
  visionOS the app's *Documents* folder is used instead, see the
  [Installation Guide](020_installation.md).

The documentation is split into several documents:

* [Index File](010_index.md)
* [Installation Guide](020_installation.md)
* [Configuration Guide](030_configuration.md)
* [List Of All New Console Variables](040_cvarlist.md)
* [List Of All New Commands](050_commands.md)
* [Multiplayer Server Configuration](060_multiplayer.md)
* [Packaging Guide For Maintainers](070_packaging.md)
* [Contributing Guide](080_contributing.md)
* [Unit Tests, Pins And Coverage](085_unittests.md)
* [File Listings](090_filelists.md)
* [Renderer Frame Pins](100_renderpins.md)

## What is new in this version

What Portmanbeau Quake II adds to the code it was taken from. Each item says how
to turn it on and where it is described. Gameplay, the network protocol, the
savegame format and the interface of the game module are unchanged in every
mode; only the keys of a first start are not those of 1997. The default look,
Stock, keeps the original light; every other look below is optional.

* **W, A, S and D, and the mouse.** With no settings of your own yet, W, A, S
  and D walk and the mouse looks around. For the arrow keys of 1997 choose
  "options", "mouse speed...", "classic Quake II" and "apply". See
  [Keyboard](020_installation.md#keyboard).
* **Graphics presets.** "graphics preset", the first item of the video page,
  aims at 120 frames a second (Performance), 60 (Balanced) or 30 (Quality), with
  the best look expected to hold that on your GPU at the size of your window. The
  rate is an estimate. See [Graphics presets](030_configuration.md#graphics-presets).
* **The Metal renderer, `ref_metal`.** A native renderer for macOS, iOS,
  iPadOS, tvOS and visionOS, and the only renderer of the game on each of
  them. It draws the world, models, water, sky, sprites, beams and
  particles, and its frames are checked against recorded ones
  (record and replay of renderer frames,
  [doc/100_renderpins.md](100_renderpins.md)). See "Graphics (the Metal
  renderer's own settings)" in [doc/040_cvarlist.md](040_cvarlist.md) and the plan
  in [docs/plans/ref-metal-native.md](../docs/plans/ref-metal-native.md).
* **Ray tracing.** Hardware-accelerated effects layered on the stock
  lighting, on a GPU that reports ray-tracing support (Apple GPU family 6
  or later; the renderer prints which path it took at start, and
  `r_rt_available` says whether it has one): ray-traced shadows for dynamic
  lights (`r_rt_shadows 1`), a sun (`r_rt_sun 1`), ambient occlusion
  (`r_rt_ao 1`) and water reflections (`r_rt_water 1`). All are off by
  default. The page behind "ray tracing..." sets them, with a temporal
  accumulation and a bilateral denoiser (`r_rt_temporal`,
  `r_rt_denoiser 1`). The design is in
  [docs/plans/metal-raytracing-design.md](../docs/plans/metal-raytracing-design.md).
* **Presentations.** The row "ray tracing..." of the video page chooses how the
  whole picture is lit: "off", the default; "effects", the stock light with the
  four effects above; or "all light", which replaces the lightmap with
  direct light from the map's lights, sky light, the sun and one bounce of
  indirect light, one ray each. "all light" needs a GPU with the MetalFX
  temporal scaler. The console has a fourth look, Retro, a 16-bit 3dfx
  Voodoo-class picture that needs no ray tracing; the menu does not offer it.
  See `r_presentation` in [040_cvarlist.md](040_cvarlist.md).
* **MetalFX upscaling and denoising.** `r_metalfx 1` is the spatial
  scaler, `2` the temporal scaler and `3` the temporal denoised scaler;
  `r_metalfx_scale` sets the size the 3D view is drawn at.
  `r_rt_denoiser 2` runs the denoised scaler on the ray-traced effects.
  `r_metalfx_modes` says what the GPU has. The choices are in the video
  menu, greyed with a reason where they do not apply
  ([doc/040_cvarlist.md](040_cvarlist.md)). Decisions
  [0011](../docs/decisions/0011-metalfx-framework.md) and
  [0012](../docs/decisions/0012-metalfx-in-the-client.md).
* **VideoToolbox and MetalFX texture upscaling, macOS.**
  `upscale_textures 2 vt` (or `4`) writes upscaled PNG replacements of the
  game's textures with VideoToolbox's machine-learning scaler (macOS 26 or
  later), `upscale_textures 2 metalfx` does so with MetalFX's spatial
  scaler, and `r_retexturing 1` loads them. See
  [doc/030_configuration.md](030_configuration.md) and
  [decision 0013](../docs/decisions/0013-videotoolbox-in-the-client.md).
* **HDR and EDR output.** `r_hdr 1` draws into a 16-bit floating-point
  target and shows it with extended dynamic range, tone mapped to a peak
  set by `r_hdr_peak` and held to the display's headroom;
  `metal_hdr_info` prints the layer's state. It is in the video menu ("HDR..."), and
  the MetalFX scalers run on its 16-bit colour. Off by default; see
  [doc/040_cvarlist.md](040_cvarlist.md). Run on a Mac;
  it is not confirmed on an iPhone.
* **A tuning harness.** `rt_preset` saves and loads presets of the
  ray-tracing settings and `rt_ab` toggles between your own settings and
  the defaults, or a preset set with `rt_preset ab` ([doc/050_commands.md](050_commands.md)).
* **A settings optimizer, experimental.** It often does not finish.
  `optimize run` plays a benchmark demo and
  suggests the ray-tracing and MetalFX settings that best meet a target
  you set (`optimize_target`); `optimize undo` puts back the B side and A/B
  state from before the run (it reverts no setting, since `optimize` never writes
  one). It is never a gate ([doc/050_commands.md](050_commands.md),
  [decision 0014](../docs/decisions/0014-no-performance-gating.md)).
* **iPhone and iPad.** `make ios` builds an app for the simulator and
  `make ios IOS_SDK=iphoneos` an unsigned device build that
  `scripts/ios-device.sh` signs with your own developer identity and
  installs; its `deploy` command does all of it and copies the game data. The
  game, `ref_metal` and the vendored SDL3 are linked into one executable. Touch controls (a move stick, a look stick and buttons, drawn
  inside the safe area), a physical gamepad, and the game data from the
  Files app are in; `in_touch` turns the touch controls on or off. The
  window follows the iPhone Duo's change of size live, with no renderer
  restart; a real fold is not shown yet. See "Game data on iPhone and
  iPad", "Playing on iPhone and iPad" and "The iPhone Duo" in
  [doc/020_installation.md](020_installation.md) (the simulator build
  is "iPhone and iPad (simulator)") and "Touch controls" in
  [doc/040_cvarlist.md](040_cvarlist.md).
* **tvOS (Apple TV simulator).** `make ios IOS_SDK=appletvsimulator`. The
  menus work with the Siri Remote or a controller. A real Apple TV is not
  verified, and an Apple TV has no Files app, so how the game data gets
  onto one is not settled. See "Apple TV (simulator)" in
  [doc/020_installation.md](020_installation.md).
* **visionOS (Apple Vision Pro simulator).** `make ios IOS_SDK=xrsimulator`.
  The game runs in a window on `ref_metal`, with the game data in the app's
  *Documents* folder (the Files app), a controller and pinch input. It is
  not run on a headset. See "Apple Vision Pro (simulator)" in
  [doc/020_installation.md](020_installation.md).
* **A macOS app, and Game Mode.** `make macos-app` builds
  `Portmanbeau Quake II.app`, the client, the game and `ref_metal` in one
  bundle. [Getting the game](020_installation.md#getting-the-game) says where
  the download is. Its Info.plist, and those of the iPhone, Apple TV and Vision Pro
  apps, carry the keys that let the system's Game Mode apply. See
  [doc/020_installation.md](020_installation.md).
* **No package manager, no system SDL.** On macOS the client builds SDL3 from the
  vendored source in `third_party/SDL3/` into a static library. The build
  needs Xcode's toolchain and Apple's Metal compiler, a separate Xcode
  component (`xcodebuild -downloadComponent MetalToolchain`), or
  `make METAL_SHADERS=no`, which builds without that compiler and leaves the
  Metal renderer unable to start. PNG, JPEG and TGA textures are decoded
  with Apple's ImageIO. See [CLAUDE.md](../CLAUDE.md) and
  [docs/DEPENDENCIES.md](../docs/DEPENDENCIES.md).
* **Static modules.** `make STATIC_MODULES=1 client`
  links the game and the Metal renderer into the executable, with no `dlopen`.
  It is the way to the platforms that forbid loading code at run time; a
  code mod in a game directory is not loaded in that build.
* **MD5 models in the Metal renderer.** `import_md5 <pak>` copies the
  re-release's MD5 models from your own copy of its `pak0.pak` into the
  write directory, and `r_md5 1` draws them, in the place and pose of the
  originals but for a few frames, and in the ray-traced scene too. The first
  start that finds the folder *rerelease* in the game folder does both by
  itself, once; without that folder they are off by default. See
  [The models of the re-release](020_installation.md#the-models-of-the-re-release).

Removed, to shrink what has to be trusted
([docs/plans/trust-boundary.md](../docs/plans/trust-boundary.md),
[docs/DEPENDENCIES.md](../docs/DEPENDENCIES.md)):

* HTTP downloads and libcurl
* the OpenAL sound backend; SDL audio is the only backend
* the older renderers; Metal is the only one, and the game does not run
  on a system without it. The dedicated server and the game library still
  build on other systems
* zip pack files; packs are `.pak` only
* CMake and the Windows build scripts; GNU Make is the only build
* SDL2 support; SDL3 is the only SDL

Hardened: the download path and the asset loaders. See the architecture
review [docs/reviews/2026-11-17-fork-window.md](../docs/reviews/2026-11-17-fork-window.md),
the per-card results in [docs/runbook/INDEX.md](../docs/runbook/INDEX.md) and
the trust-boundary plan
[docs/plans/trust-boundary.md](../docs/plans/trust-boundary.md). The unit suite
also runs under AddressSanitizer and UndefinedBehaviorSanitizer
(`tests/check-unit-sanitizers.sh`), in the gate and in CI.
