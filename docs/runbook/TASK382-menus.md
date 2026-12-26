# TASK382, step 5: the new order of the settings menus

The plan is [`docs/menus/STRUCTURE.md`](../menus/STRUCTURE.md), in nine slices. One section here for each slice that is
built.

## Slice 1: titles, widths, heights, and what a platform lacks

### The platform and its items

`VidRules_Platform()` says which platform the menus are drawn for: a Mac, an iPhone or iPad, an Apple TV or a Vision Pro.
`platform_items[]` in `src/client/menu/vidrules.c` says what each of them has; the pages ask `VidRules_Has()` as they are
built and add nothing for a "no". The rows under it move up, so there is no gap. No page has an `#if` on the platform any
more. A test sets the platform with `VidRules_SetPlatform()`; nothing else calls it.

| item | Mac | iPhone, iPad | Apple TV | Vision Pro |
|---|---|---|---|---|
| quit | yes | - | - | - |
| renderer, video mode, fullscreen, vertical sync, apply | yes | - | - | - |
| touch controls, touch size, left-handed | - | yes | - | - |
| address book | yes | yes | - | yes |
| Upscale textures: MetalFX spatial, VideoToolbox ML | yes | - | - | - |
| HDR, HDR peak (Renderer options, Tuning; the Optimizer's HDR rank) | yes | yes | - | - |
| the temporal scaler, the denoised one and MetalFX's denoiser; the Optimizer's denoising rank | yes | yes | yes | - |

What a platform has and this device or renderer cannot do is there, greyed, with the reason as its help line. The row
"display" is gone everywhere: it was there on an iPhone alone, greyed, with one entry.

The black bar at the bottom of a page with no help line is in the same table: not on an iPhone or iPad (FIX421), as before.

### Where the plan and the code differed

- The plan has the optimizer's ranks on every platform. An Apple TV and a Vision Pro lack HDR, and a Vision Pro MetalFX's
  denoiser: a rank for them decides nothing there, so it is not there. The numbers of the ranks are kept, so one can be
  missing in the row.
- The plan greys the renderer, the mode, fullscreen and vertical sync nowhere but says that an iPhone lacks them; the code
  greyed them there. They are gone, and "apply", which only they wait for, with them.
- The address book needs typing. An Apple TV's page is not there, and Join server starts on "refresh server list": without
  the address book its first item is a heading, on which the cursor stood.

### Widths and heights

A name has 18 letters at the most, a value 19, a help line 40, and a page 220 units (the key bindings 228). Every page has a
title: Options and Video keep their picture, the pages under them have a line of text.

`Menu_LayoutColumns` puts names and values around the middle and `Menu_LayoutLeft` gives a page with short names room for
long values; both keep the letters in the window of 320x240. Options was 230 units tall, and its last row stood under the
help line: its gaps are 5 units smaller.

### The test

`tests/menu/menuwalk.h`, a part of `menukey_test` (`tests/check-video-menu.sh`), opens every door from the main menu on,
and every page that a command opens, as each platform, once on a device that can do it all and once on one that can do
nothing of it. On each page, at 320x240, 640x480, 1280x720, 2250x1146 (an iPhone) and 1137x1923 (taller than wide):

- a title; the cursor on a row that can be chosen; no two rows in one place, and no gap of more than one row;
- names, values and help lines within their lengths, for each value of each list, and every letter inside the window;
- nothing written by opening and closing it, and no door to an empty page;
- and over all pages, that the items and values that differ between platforms are those of its table `differs[]`, no more
  and no fewer.

It sees two states of each page. `check-video-menu.sh` also reads every help line that is written out in the source; one
that a format or a "?" makes is seen only if a page shows it. Why a download of VideoToolbox's model failed is macOS's own
text, of any length: the help line says that it failed, and the console says why.

Run against the menus as they were (24859d1f2; the walk, with a header that stands for the platform function), it printed
807 faults on 232 pages. Of different ones:

| fault | before | now |
|---|---|---|
| a page with no title | 15 | 0 |
| a page too tall | 1 (Options) | 0 |
| a name longer than 18 letters | 18 | 0 |
| a value longer than 19 letters | 3 | 0 |
| a help line longer than 40 letters, on a page | 2 | 0 |
| a help line longer than 40 letters, in the source | 29 | 0 |
| an item with a letter outside the window | 71 | 0 |
| a page that writes a cvar as it opens | 1 (Deathmatch flags: `dmflags`, with the value that it has) | 0 |
| an item or value on a platform that lacks it, or one missing | 75 | 0 |

On an Apple TV without the address book the cursor's fault above came up while this slice was built; the old menus had the
book there.

### What a later slice does

Not in this slice, though a rule of the plan names it: three dots on every door; frame generation, colour light and "reset
to default" (slice 7); Retro among the presentations (slice 5); a page greyed because no keyboard, mouse, gamepad or gyro is
there (slices 2 and 3); one row for one cvar (slice 5); what a preset sets (slice 4).

Not held by the rule of 18 letters: an action that stands to the right of the middle, with no value beside it. Not held by
19: a value made of the player's own words, such as two keys bound to one action, a map, a mod, a model.

"upscale textures" has no three dots in Preset actions: with them it has 19 letters, and the door in Options to the same page
has none either.

### Not shown

- Pictures of the pages. The stored frames of the pins hold no menu; nothing was recorded.
- A real iPhone, iPad, Apple TV or Vision Pro. The test runs on a Mac and sets the platform; `tests/check-ios.sh` compiles
  the code for iOS, and `tests/check-tvos.sh` holds that a build for each of the four has its own platform.
- Closing Player setup with a skin that is not among the installed ones writes `skin` with one that is, as it always has.
