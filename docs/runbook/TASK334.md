# TASK334: a performance display in the video menu, with Apple's Metal HUD

Asked for by the owner: an easy switch for the frame counter, or for Apple's Metal performance HUD.

## What was done

- **One item, two cvars.** The video menu's "performance display" (below "presentation") has four values: off,
  FPS, FPS with details and Metal HUD. It drives the existing `cl_showfps` (its meaning unchanged: 0 to 3) and one
  new archived cvar, `metal_hud` (`1` on, any other value off, as `metal_colorspace` reads `1`). Choosing a value
  writes both (`0/0`, `1/0`, `3/0`, `0/1`), so the item reads back what they hold, as it is drawn: `metal_hud 1`
  is Metal HUD whatever `cl_showfps` is, else `cl_showfps` 1 is FPS, from 2 up FPS with details, and any other
  value, which `SCR_Framecounter` draws nothing for (1.5, say), off. Off `ref_metal` the item can rest on the
  greyed Metal HUD, which writes nothing, so that its status bar shows why; the cvars still hold the value before. One new
  cvar rather than a third "mode" cvar: a mode cvar beside `cl_showfps` could disagree with it, while `metal_hud`
  and `cl_showfps` each mean one thing and the console may still combine them.
- **Live.** The item writes at once (no apply, no restart). `ref_metal` registers `metal_hud` itself and, in the
  same place it applies `metal_colorspace` between frames, applies it when the cvar's `modified` flag is set: one
  flag test per frame. At attach it puts the wanted state on the new layer; at detach it turns off a HUD it turned
  on. A layer it never turned on is left alone, so `MTL_HUD_ENABLED=1` still works while `metal_hud` stays 0; with
  the environment's HUD on, `metal_hud` 1 then 0 turns it off too, since the setting then holds the layer. No module API struct changed.
  The renderer reads the cvar through `rm_hud_mode` (`rm_pure.c`), which `tests/metal/rm_reader_parity_test.c`
  holds equal to the menu's reading (`VidRules_PerfIndex`, tagged `mirror: rm_hud_mode`) over the sweep of values.
- **`perfdisplay_next`** (`cl_screen.c`) steps off, FPS, FPS with details, Metal HUD, off; it skips the HUD
  unless `vid_renderer` is `metal`. It can be bound to a key or a controller button.
- **Kept.** Both cvars are `CVAR_ARCHIVE`; the client registers `metal_hud` too, so it is kept under every renderer.
- **Not available.** Off `ref_metal` the item shows "Metal HUD (ref_metal only)", its status bar says why, and
  choosing it writes nothing; the other three values stay live. The item is never hidden.
- **The rules** are pure functions in `src/client/menu/vidrules.c` (`VidRules_PerfIndex`, `_PerfName`,
  `_PerfValues`, `_PerfMode`, `_PerfNext`), tested in `tests/unit/test_vidrules.c`; the command in
  `tests/unit/test_cl_screen.c`; the menu item in `tests/menu/videomenu_test.c`.
- Nothing is gated on performance (decision 0014): the HUD only shows numbers.

## Proof

Red, 13114f6d4 (the tests against stubs), `make test TEST_ARGS=vidrules_perf`: `yq2test: 4 tests, 4 failed`.
Green from the next commit.

15 mutants of the rules in `vidrules.c`, each built and run with `make test TEST_ARGS=perf`; 14 killed: the HUD
for any non-zero `metal_hud`; the HUD test dropped; the finite test dropped; each boundary of `cl_showfps` (`<= 1`,
`<= 2`); the name's range test dropped; FPS with details writing 2; the HUD keeping the FPS text; the values'
range clamp dropped; the mode's range test and its renderer test dropped; the step's range clamp dropped, the
availability ignored, and the step that stays put. The survivor changes `VidRules_PerfNext`'s last return, which
is not reached: off is always available, so the loop returns first.

## What Apple documents

From Apple's documentation (developer.apple.com, read 2026-12-15):

- `CAMetalLayer.developerHUDProperties`, "The properties of the Metal performance heads-up display", is available
  from iOS 16.0, iPadOS 16.0, Mac Catalyst 16.0, macOS 13.0, tvOS 16.0 and visionOS 1.0. This build's floors
  (macOS 14.0, iOS and tvOS 17.0, visionOS 1.0) are all at or above those, so no OS test is needed and no
  platform is greyed for it.
- "Customizing the Metal Performance HUD": "You can customize the Metal Performance HUD programmatically by
  configuring the `CAMetalLayer` instance's `developerHUDProperties` dictionary", key `mode`, values `default`,
  `main`, `disabled`: "Enable or disable the Metal HUD for this layer." The code sets `mode` only.
- "Monitoring your Metal app's graphics performance": `MTL_HUD_ENABLED=1` "Enables the Metal Performance HUD" from
  the environment, that is at launch, so it needs a restart; the property does not, and was chosen. For iOS,
  iPadOS and tvOS the same page says, of the Developer settings: "The Metal Performance HUD appears for apps you
  build and install yourself to your development devices." Neither page says whether the property works in an
  App Store build; that is not known here and is left for a device test.

## Pins, screenshots and benchmarks

- The `screenshot` command and the pins' capture (`SCR_PinsCapture` runs `screenshot tga` before `R_EndFrame`)
  read the renderer's own colour target, and pins taken with the HUD on showed no change. Shown: three pin captures of `demo1.dm2` under `ref_metal`, 640x480, timedemo, the world scenario's
  cvars, 23 frames each: HUD off against HUD off, 0 of 23 frames differ; HUD off against `metal_hud 1`, 0 of 23.
- A pin run never reads the saved configuration (`CL_PinsRun`), and the bench adapter deletes `config.cfg` before
  every run, so both start at `metal_hud 0` and `cl_showfps 0` unless a scenario or case sets them; the pin
  scenarios already set `cl_showfps 0` and `pins.sh` lists it among the frame cvars. No harness file was changed.

## Shown on macOS

`make ref_metal client game`, then `release/quake2 -datadir <game data> -portable +set vid_renderer metal ...
+demomap demo1.dm2`. A scratch build (not committed) printed `rmb_layer.developerHUDProperties` after each set:
`{ mode = default; }` at attach with `metal_hud 1`, `{ mode = disabled; }` at detach. So the layer takes the
property and the HUD is turned off at teardown. The HUD itself was not seen: this session cannot capture the
screen. With `MTL_HUD_ENABLED=1 MTL_HUD_LOG_ENABLED=1` in the environment (no code of this card involved) the
engine crashed inside Metal (`_MTLAddCompilerServiceCompileTimeStats`, a pipeline compile); with the property
and no environment it ran to the end.

## Shown in the iOS simulator

`scripts/ios-sim.sh run --out <dir> --launch "+set metal_hud 0 +set cl_showfps 0" --launch "+set metal_hud 1
+set cl_showfps 0" --shot 25` (the synthetic data, iPhone 17, iOS 27.2): `ios-sim: run ok, 2 start(s)`, `launcher:
no crash`; both starts ran `ref_metal` (`Using the linked-in renderer: ref_metal`). The two simulator screenshots
are byte for byte the same, and both are black (the synthetic data's console). So the simulator showed no HUD in
`simctl io screenshot`; whether the simulator draws the HUD at all, or that screenshot leaves it out, is not
known. The script deleted its device.

## Review round 1

- `tests/metal/rmb_cs_probe.m` (`hud_case`) runs `rmb_hud_set`, `rmb_attach` and `rmb_detach` on standalone
  layers: attach with `metal_hud 0` leaves `developerHUDProperties` nil, 1 gives mode `default`, 0 `disabled`, 1
  then detach `disabled`, the next layer attached `default` (the wanted value is kept), and a layer preset to
  `default` (standing in for `MTL_HUD_ENABLED`) is left as it is by attach and detach with `metal_hud 0`.
  `tests/check-ref-metal.sh` runs two more colour-space mutants of `rmb_device.m`: the "only turn off what we
  turned on" guard dropped from `rmb_hud_apply` and `rmb_detach` (`hudguard`), and detach leaving the HUD on
  (`hudleft`). The guard dropped from `rmb_detach` alone changes nothing: `rmb_hud_apply`'s own test stops it.
- `VidRules_PerfIndex` reads `cl_showfps` as `SCR_Framecounter` draws it: 1.5 was FPS and is now off, infinity
  was off and is now FPS with details. Of the mutants above, the finite test and the `<= 1` boundary are gone
  with the code they changed.

## Not shown

- The HUD on a screen on macOS (now TASK339, #1285), and on an iPhone, iPad, Apple TV or Vision Pro device; whether an App Store or
  TestFlight build shows it.
- The menu item and `perfdisplay_next` by hand in the running game (both are covered by the menu and unit tests).

## Owner's steps

The on-screen check (the HUD seen on macOS and on devices) is card TASK339, #1285; the steps below are its
starting point.

1. On the Mac, `vid_renderer metal`: Video, "performance display": FPS shows the counter, FPS with details its two
   lines, Metal HUD Apple's HUD at the top right, off none; each at once. Quit and start: the choice is kept.
2. `bind F11 perfdisplay_next`, press F11 four times: the same four, then off.
3. `vid_renderer gl3`: the item says "Metal HUD (ref_metal only)" and choosing it changes nothing; F11 skips it.
4. On an iPhone or iPad with a development build: the same; note whether the HUD shows.
