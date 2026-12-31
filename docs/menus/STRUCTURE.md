# The order of the settings menus

**Built: this is the order that the settings menus have, made in nine slices (the table under "The slices").** The drawings
and tables below are the plan as it was agreed; "What is not as planned", at the end, has in one place what was decided
differently while it was built, and what is left. [`AUDIT.md`](AUDIT.md) lists the menus as they are. What each slice did:
[`TASK384.md`](../runbook/TASK384.md) (slices 1 and 2), [`TASK386.md`](../runbook/TASK386.md) (3),
[`TASK385.md`](../runbook/TASK385.md) (4), [`TASK388.md`](../runbook/TASK388.md) (5), [`TASK387.md`](../runbook/TASK387.md) (6),
[`TASK389.md`](../runbook/TASK389.md) (7), [`TASK390.md`](../runbook/TASK390.md) (8) and
[`TASK391.md`](../runbook/TASK391.md) (9).

TASK382 (#1654), step 5, second round. It takes the menus of
[`AUDIT.md`](AUDIT.md) with the Metal renderer as the only one, which it is since step 4 of the card. "Today" is commit
939900fc2, when the menus still had the item "renderer". A cvar keeps its name whatever
the menu calls it, so a saved `config.cfg` means what it meant. Lines of code are those of commit 939900fc2.

## In short

1. **One pattern.** A row whose name ends in three dots shows and changes one big thing on the first page; what belongs to
   it is on the page behind its name, and nowhere else.
2. **Video says at a glance** which preset is in force and whether ray tracing, HDR, MetalFX and fine textures are on. A
   preset changes those rows in sight. A `*` marks each value that the preset chose.
3. **The last thing you touched wins,** and the rows show it. A change by hand makes the preset "Custom", and the row
   under it goes back.
4. **The picture is beside the rows,** not dimmed, and is drawn anew after each change.
5. **What the platform cannot do is not there; what this device cannot do is grey,** with the reason.

| What | Today | Round one | Now: Mac | Now: iPhone, iPad |
|---|---|---|---|---|
| Rows on Options | 17 | 12 | 10 | 11 |
| Rows on Video | 18 (19 on iOS) | 15 | 15 | 11 |
| Pages of settings | 23 | 25 | 23 | 23 |
| Rows on them | 254 | 241 | 210 | 205 |
| Steps down to the deepest page | 5 | 5 | 4 | 4 |

The number of pages is that of today, and the page count is not where it got simpler: the two first pages did, each at
one look, with nothing on them that is for developers.

## The owner's example, answered

"When I ran the latest build on my iPhone, I found that HDR was not enabled."

- **Why.** Every preset wrote `r_hdr 0`. FIX534 changes that: Quality writes `r_hdr 1` where the display can show it,
  Balanced and Performance write `0`.
- **What the player sees here.** Choose Quality, and three rows below it `HDR...` turns to `*on` at once.
- **A Quality from before** stays in force with HDR off. FIX534's line says "pick it again to fit"; in a list that means
  moving away and back. Here Enter, or a tap on the picture, on the preset's own row picks it again, and the line says
  "aims at 30 fps; Enter fits it again".
- **"Quality should reflect the maximum at 30 frames per second."** It does as far as the speed is known. Only the M6,
  the M1 Max, the M4 of an iPad and the A17 Pro are measured; every other GPU from Apple family 9 on is taken as a third
  of the M6, a cautious guess (`docs/runbook/TASK374.md`, `docs/runbook/TASK401.md`, `docs/runbook/TASK404.md`).
  So on another phone "measure speed", right under the preset, may give a better Quality. The line says "guessed" until
  then. An iPhone 15 Pro Max has Stock with HDR in Quality: warm, it is not expected to hold 30 with the effects and HDR.
- **"Those all refer to options of ray tracing and HDR."** The four rows under the preset are what it is made of.

## The tree

```text
Main menu
|-- game, multiplayer (> player setup > download options; chat and wave keys)
|-- quit ........................ not on iPhone, iPad
|-- options
|     |-- key bindings...
|     |-- mouse speed...          > Mouse and keys > (the changes of a key layout)
|     |-- gamepad...              > Gamepad > buttons | stick tuning | gyro
|     `-- touch controls...       iPhone, iPad only
`-- video
      |-- (keep this screen?)     Mac only
      |-- ray tracing...          > amounts
      |-- HDR...
      |-- MetalFX...
      |-- fine textures...        > (confirm) > (progress)
      `-- advanced...             > optimizer > (result)
```

## The row that switches and opens

`        MetalFX...  *on, 3/4`: the name is the door, the value is the switch.

| With | Change it | Open its page |
|---|---|---|
| Keys | Left, Right | Enter |
| Gamepad | d-pad left, right | A |
| Touch | tap the value | tap the name, or OK of the touch pad |
| Pinch on a Vision Pro | on the value | on the name |
| Mouse on a Mac or an iPad | Left, Right of the keyboard | a button anywhere: it is Enter on the row that the cursor is on |

- Enter does nothing useful on a list today: `Menu_SelectItem` runs the item's callback with the value it has. A tap
  anywhere on a list's row steps it (`Menu_PointerSpin`), and on a slider's name does nothing (`Menu_PointerSlide`). So
  only a tap on a list's name changes its meaning, and only on rows with dots.
- **A grey value does not shut the door.** The door is shut only where every row behind it is grey: a phone without a mouse
  still opens "always run" behind `mouse speed...`.
- The page's title repeats the state ("Ray tracing: effects"); the switch itself is not on it again.
- MetalFX "on" writes the best scaler that the GPU has: temporal, else spatial. "off" writes 0; the 3D resolution stays.

## Presets, and what wins

**"Preset" means a graphics preset, only.** A set of keys is a "key layout". A saved set of ray tracing values is a "set".

**What a preset sets, and where it stands:**

| Setting | Row |
|---|---|
| `r_presentation`, and the five ray tracing switches (new, below) | Video: ray tracing...; Ray tracing: the five switches |
| `r_rt_denoiser` | Ray tracing: denoiser |
| `r_hdr` (Quality: on where the display can) | Video: HDR... |
| `r_metalfx`, `r_metalfx_scale` | Video: MetalFX...; MetalFX: scaler, 3D resolution |
| `r_retexturing` | Video: fine textures... |
| `r_md5` | Textures and models: fine models |
| `r_anisotropic` | Textures and models: anisotropy |

**The mark.** A `*` before a value: the preset chose it and it is still so. A setting without a mark is the player's; a
preset neither sets it nor minds a change of it (AO rays, HDR peak, brightness).

**Three states:**

| State | graphics preset | go back to | Marks |
|---|---|---|---|
| In force | Quality | my own settings: the values from before the first preset | on all it chose |
| Changed by hand | Custom; the line names the change: "Quality but for: HDR", or "Quality but for 3 settings" | Quality: chosen again, all its values | on those that are still its own |
| None | Custom; "your own settings; no preset chosen" | grey: "no preset was chosen yet" | none |

From a changed preset, "go back to" twice gives back the player's own settings.

**What a server wrote over.** A value of the preset in force that a server wrote again, with the same number, is no longer
the player's, and is not saved. On a Mac "apply" makes it theirs again. An iPhone, an iPad, an Apple TV and a Vision Pro
have no "apply": there leaving Video does it, with no restart, and never a server's line that closes the page.
Where a server wrote over a value of the player's before the first preset was chosen, the player's own is what "go back to"
brings, not the server's.

**Ray tracing is one row** in place of "presentation" and a page of switches that it overrules:

| Value | What it is | Written |
|---|---|---|
| off | the light of 1997 | `r_presentation 0`, the five switches 0 |
| effects | shadows, sun, ambient occlusion and water on top of it; today "Enhanced" | `r_presentation 0`, those four 1 |
| all light | traced light in place of the light maps; today "Ray traced" | `r_presentation 3` |
| Retro | the look of a 3dfx card; it traces nothing, and is the step before "off" (TASK186) | `r_presentation 2` |
| some effects | shown when the switches are neither. As built it stays in the list then, and brings the player's own mix back; "all light" keeps that mix too (TASK388) | `r_presentation 0`, the switches of the mix |

"effects" can be written as switches because Enhanced is no more than that: its table reads four switches as 1
(`src/client/refresh/metal/common/rm_pres_table.h`) and the renderer asks for it nowhere else. An old
`r_presentation 1` still reads "effects". Two things follow. No switch is grey under "effects" any more: today a player
who wants all but the sun has to find "Stock" first. And off, effects and each switch show in the next frame; only
"all light" and Retro restart the renderer, which reads `r_presentation` as it starts (`RI_Init`, `rm_main.c`). Retro was
"awaiting review" until the owner accepted it on 2026-12-30 (TASK186). It needs neither ray tracing nor a scaler, so it can
be chosen on every device: on one that traces no rays the row is live, with Retro and off, and the others are "(n/a)".

**What wins when they disagree:** the last thing touched.

| You change | Then |
|---|---|
| the preset | it writes all its values, the switches too |
| ray tracing... | it writes the five switches; the preset is Custom |
| a switch, under "effects" or "off" | that switch; the row above says "some effects"; the preset is Custom |
| a switch, under "all light" | grey: "all light does this itself". Only the gun shadow is free |
| MetalFX or its scaler, under "all light" below full size | grey: "all light uses temporal" |
| the scaler, with the MetalFX denoiser | grey: "set by the denoiser" |
| anything, at the console or by a server | the rows show what is in force, as today; a server's line over what the player chose with the row goes as Video is left, but one over "all light" (TASK388) |

**A hole this closes.** The preset's table (`gfx_rows`, `vidrules.c:2042`) does not have the five switches. So today
Performance leaves `r_rt_shadows 1` on, and says "Performance", though it aims at 120 frames with no traced
light at all. With the switches in the
table it turns them off, keeps the player's values for "go back to", and a shadow turned on by hand reads "Custom".

## The preview

**What it is.** The part of the view beside the rows, not dimmed. No second picture is drawn. FIX533 keeps the view behind
a menu as a still picture and draws it anew 0.15 seconds after the last change of a setting; the first scene shows at once,
and up to 31 more follow where a scaler or the denoiser has to settle. The Video pages stop dimming it and put their
rows on a plain dark panel, 41 letters wide. So the preview shows the real pixels, at the real size and in HDR.

- **Mac, iPad.** The automatic menu size leaves 640 units of width or more in any window of 640 pixels
  (`SCR_GetDefaultScale`, `cl_screen.c:2118`). The panel is at the left; about half of the view stays clear.
- **Phone, landscape.** The touch pad has the d-pad at the bottom left and OK and Back at the bottom right
  (`Touch_MakeLayout`), and it takes a tap before a row does. The panel stands between them. The view is clear on both sides
  of it, half of it in all, with the pad's keys over its lower corners.
- **Phone, portrait.** The panel is at the top, over the whole width; the view is clear below.
- **No room** (a window under 640 pixels, a menu size set by hand): no panel, and the page is dimmed as today.

**The line under the picture** says what it shows:

| Moment | Line | What the player sees |
|---|---|---|
| nothing waits | as set now | the settings in force |
| a preset is chosen that starts the renderer again | Enter shows Quality (touch: tap here for Quality) | the rows have Quality's values and marks already; the picture is still the old one |
| Enter, or the tap | - | the loading picture, then this page on the same row, with the new picture |
| no level and no demo runs | start a game to see it here | plain black |

A preset that needs no restart is written as the list moves, and the picture follows. That is most of them, now that
"effects" are switches: only a step to or from "all light" waits, or the first time that fine textures or models change.
Leaving the page, or opening another from it, applies what waits, as today (`GfxLeave`, `GfxForPage`).

As built (TASK390): a step of the preset writes nothing, whether it needs a restart or not (TASK389), so "Enter shows
Quality" is there for every preset that waits, and the picture follows with that Enter, not with the step. Two lines more:
"as set now; the rest on leaving", and "Enter ends the run for Quality". An iPad whose touch pad reaches under the panel has
it down to the pad's keys. The optimizer's pages have it since slice 9.

What it cannot show: motion, and speed. The preset's line has the frame rate it aims at.

## The pages, drawn

Each panel is 40 letters wide. `>` is the cursor, `*` a value the preset chose, `~` a grey row, `[---o------]` a slider;
the last line is the help of the row at the cursor. Values are examples: the Mac's are Quality on an M6 at 5120x2880.

### Options

```text
 Mac                                         iPhone, with nothing connected
+----------------------------------------+  +----------------------------------------+
|           (picture: options)           |  |           (picture: options)           |
|                                        |  |                                        |
|    effects volume   [-------o--]0.7    |  |    effects volume   [-------o--]0.7    |
|      music volume   [-------o--]0.7    |  |      music volume   [-------o--]0.7    |
|             music   default            |  |             music   default            |
|                                        |  |                                        |
|   key bindings... >                    |  |   key bindings...~                     |
|    mouse speed...   [---o------]3.0    |  |    mouse speed...~  [---o------]3.0    |
|        gamepad...   [----o-----]4      |  |        gamepad...~  [----o-----]4      |
|                                        |  | touch controls... > yes                |
|         crosshair   cross              |  |                                        |
|   crosshair color   white              |  |         crosshair   cross              |
|                                        |  |   crosshair color   white              |
| reset to defaults                      |  |                                        |
|     go to console                      |  | reset to defaults                      |
|                                        |  |     go to console                      |
|                                        |  |                                        |
|          which key does what           |  |   no: only the buttons for the menus   |
+----------------------------------------+  +----------------------------------------+
```

As built, `gamepad...` is grey on an iPhone only where the touch controls are off too: the touch sticks reach the game as a
gamepad does, and its look speed is theirs. Touch controls keeps its place on an iPhone when a gamepad is connected. The order: sound; what you hold; the crosshair;
what is rare.

### Video

```text
 A preset in force. Mac, a window of 640 by 360 units
+----------------------------------------+-------------------------------------+
|            (picture: video)            |                                     |
|                                        |                                     |
|   graphics preset > Quality            |                                     |
|        go back to   my own settings    |                                     |
|     measure speed                      |                                     |
|                                        |                                     |
|    ray tracing...  *effects            |                                     |
|            HDR...  *on                 |                                     |
|        MetalFX...  *on, 3/4            |                                     |
|  fine textures...  *on                 |   the view, as drawn, not dimmed:   |
|                                        |   a still picture, made anew once   |
|        brightness   [------o---]1.2    |          after each change          |
|     field of view   [-----o----]90     |                                     |
|    interface size   auto               |                                     |
|                                        |                                     |
|        resolution   [1920 1080 ]       |                                     |
|        fullscreen   native fullscreen  |                                     |
|             apply                      |                                     |
|     vertical sync   yes                |                                     |
|                                        |                                     |
|       advanced...                      |                                     |
|                                        |                                     |
|   aims at 30 fps; GPU speed measured   |              as set now             |
+----------------------------------------+-------------------------------------+
```

```text
 One value changed by hand: the sun is off   No preset was ever chosen
+----------------------------------------+  +----------------------------------------+
|            (picture: video)            |  |            (picture: video)            |
|                                        |  |                                        |
|   graphics preset > Custom             |  |   graphics preset > Custom             |
|        go back to   Quality            |  |        go back to~  -                  |
|     measure speed                      |  |     measure speed                      |
|                                        |  |                                        |
|    ray tracing...   some effects       |  |    ray tracing...   off                |
|            HDR...  *on                 |  |            HDR...   off                |
|        MetalFX...  *on, 3/4            |  |        MetalFX...   off                |
|  fine textures...  *on                 |  |  fine textures...   on                 |
|                                        |  |                                        |
|        brightness   [------o---]1.2    |  |        brightness   [------o---]1.2    |
|     field of view   [-----o----]90     |  |     field of view   [-----o----]90     |
|    interface size   auto               |  |    interface size   auto               |
|                                        |  |                                        |
|        resolution   [1920 1080 ]       |  |        resolution   [1920 1080 ]       |
|        fullscreen   native fullscreen  |  |        fullscreen   native fullscreen  |
|             apply                      |  |             apply                      |
|     vertical sync   yes                |  |     vertical sync   yes                |
|                                        |  |                                        |
|       advanced...                      |  |       advanced...                      |
|                                        |  |                                        |
|      Quality but for: ray tracing      |  |  your own settings; no preset chosen   |
+----------------------------------------+  +----------------------------------------+
```

On a phone or a tablet four rows are gone, for the platform has none of them. "2/3" is what the table gives at 2868x1320
with a guessed speed:

```text
 iPhone, iPad: Quality                       iPhone, iPad: Balanced
+----------------------------------------+  +----------------------------------------+
|            (picture: video)            |  |            (picture: video)            |
|                                        |  |                                        |
|   graphics preset > Quality            |  |   graphics preset   Balanced           |
|        go back to   my own settings    |  |        go back to > my own settings    |
|     measure speed                      |  |     measure speed                      |
|                                        |  |                                        |
|    ray tracing...  *effects            |  |    ray tracing...  *off                |
|            HDR...  *on                 |  |            HDR...  *off                |
|        MetalFX...  *on, 2/3            |  |        MetalFX...  *off                |
|  fine textures...  *on                 |  |  fine textures...  *on                 |
|                                        |  |                                        |
|        brightness   [------o---]1.2    |  |        brightness   [------o---]1.2    |
|     field of view   [-----o----]90     |  |     field of view   [-----o----]90     |
|    interface size   auto               |  |    interface size   auto               |
|                                        |  |                                        |
|       advanced...                      |  |       advanced...                      |
|                                        |  |                                        |
|   aims at 30 fps; GPU speed guessed    |  |   your values from before the preset   |
+----------------------------------------+  +----------------------------------------+
```

The phone in landscape, with the touch pad and the clear view on both sides:

```text
+------------------+----------------------------------------+------------------+
|                  |            (picture: video)            |                  |
|   the view, as   |                                        |   the view, as   |
|   drawn, not     |   graphics preset > Quality            |   drawn, not     |
|   dimmed         |        go back to   my own settings    |   dimmed         |
|                  |     measure speed                      |                  |
|      [ ^ ]       |                                        |                  |
|   [ < ] [ > ]    |    ray tracing...  *effects            |          [ OK ]  |
|      [ v ]       |            HDR...  *on           (...) |  [ Back ]        |
+------------------+----------------------------------------+------------------+
```

### Ray tracing

```text
 Quality in force                            The sun turned off by hand
+----------------------------------------+  +----------------------------------------+
|          Ray tracing: effects          |  |       Ray tracing: some effects        |
|                                        |  |                                        |
|           shadows  *on                 |  |           shadows  *on                 |
|               sun >*on                 |  |               sun > off                |
| ambient occlusion  *on                 |  | ambient occlusion  *on                 |
| water reflections  *on                 |  | water reflections  *on                 |
|        gun shadow  *off                |  |        gun shadow  *off                |
|                                        |  |                                        |
|          denoiser  *bilateral          |  |          denoiser  *bilateral          |
|           AO rays   2 rays             |  |           AO rays   2 rays             |
|           AO size   1/2                |  |           AO size   1/2                |
| reflection source   map surfaces       |  | reflection source   map surfaces       |
|        accumulate   [---------o]0.90   |  |        accumulate   [---------o]0.90   |
|                                        |  |                                        |
|        amounts...                      |  |        amounts...                      |
| reset ray tracing                      |  | reset ray tracing                      |
|                                        |  |                                        |
|    sunlight on what the sky can see    |  |    sunlight on what the sky can see    |
+----------------------------------------+  +----------------------------------------+
```

```text
 No preset, ray tracing off                  A preset that chose "all light"
+----------------------------------------+  +----------------------------------------+
|            Ray tracing: off            |  |         Ray tracing: all light         |
|                                        |  |                                        |
|           shadows > off                |  |           shadows~>*off                |
|               sun   off                |  |               sun~ *off                |
| ambient occlusion   off                |  | ambient occlusion~ *off                |
| water reflections   off                |  | water reflections~ *on                 |
|        gun shadow   off                |  |        gun shadow  *off                |
|                                        |  |                                        |
|          denoiser~  bilateral          |  |          denoiser  *bilateral          |
|           AO rays~  2 rays             |  |           AO rays~  2 rays             |
|           AO size~  1/2                |  |           AO size~  1/2                |
| reflection source~  map surfaces       |  | reflection source   map surfaces       |
|        accumulate~  [---------o]0.90   |  |        accumulate   [---------o]0.90   |
|                                        |  |                                        |
|        amounts...                      |  |        amounts...                      |
| reset ray tracing                      |  | reset ray tracing                      |
|                                        |  |                                        |
|    the dynamic lights cast shadows     |  |       all light does this itself       |
+----------------------------------------+  +----------------------------------------+
```

```text
+----------------------------------------+
|          Ray tracing: amounts          |
|                                        |
|        sun height > [------o---]55     |
|     sun direction   [-o--------]45     |
|         sun floor   [-----o----]0.50   |
|         sun scale   [-o--------]0.35   |
|          AO range   [-o--------]128    |
|        AO minimum   [----o-----]0.40   |
| reflection amount   [-----o----]0.50   |
|      water ripple   [-o--------]0.08   |
|                                        |
|     0 on the horizon, 90 overhead      |
+----------------------------------------+
```

### HDR, MetalFX

```text
 HDR                                         MetalFX
+----------------------------------------+  +----------------------------------------+
|                HDR: on                 |  |              MetalFX: on               |
|                                        |  |                                        |
|          HDR peak > [----o-----]4.0    |  |            scaler >*temporal           |
|       color space~  sRGB               |  |     3D resolution  *3/4                |
|                                        |  | drawn at 3840x2160, shown at 5120x2880 |
|                                        |  | fit 3D resolution                      |
|                                        |  |                                        |
|     held to the display's headroom     |  |    temporal is sharper than spatial    |
+----------------------------------------+  +----------------------------------------+
```

### Textures and models

```text
 Mac                                         iPhone, iPad
+----------------------------------------+  +----------------------------------------+
|          Textures and models           |  |          Textures and models           |
|                                        |  |                                        |
|       fine models >*on                 |  |       fine models >*on                 |
|    texture filter   trilinear          |  |    texture filter   trilinear          |
|        anisotropy  *16x                |  |        anisotropy  *16x                |
|                                        |  |                                        |
|         copy size   2x                 |  |         copy size   2x                 |
|       write again   no                 |  |       write again   no                 |
|           scale2x                      |  |           scale2x                      |
|   MetalFX spatial                      |  |                                        |
|   VideoToolbox ML                      |  |   re-release pak0                      |
|                                        |  |     import models                      |
|   re-release pak0                      |  |                                        |
|     import models                      |  |                                        |
|                                        |  |                                        |
|     the monsters of the re-release     |  |     the monsters of the re-release     |
+----------------------------------------+  +----------------------------------------+
```

### Advanced; Mouse and keys

As built, "B is stock" is "B is the default", for "Stock" is a retired word, and the page has "color light" too.

```text
 Advanced: the same on Mac, iPhone, iPad     Mouse and keys: the same on all three
+----------------------------------------+  +----------------------------------------+
|            Video: advanced             |  |             Mouse and keys             |
|                                        |  |                                        |
|  performance info > off                |  |        always run > yes                |
|   color intensity   [-o--------]2.0    |  |       invert look   no                 |
|       overbrights   [-----o----]1      |  |         free look   yes                |
|     minimum light   [o---------]0      |  |        lookstrafe   no                 |
|                                        |  |                                        |
|        debug view   none               |  |    WASD and mouse                      |
|        flat light   [o---------]0.00   |  |  classic Quake II                      |
|         showing A                      |  |     gamepad's own                      |
|        B is stock                      |  |   undo the layout                      |
|          set name   my_set             |  |                                        |
|          save set                      |  |                                        |
|          load set                      |  |                                        |
|          set as B                      |  |                                        |
|                                        |  |                                        |
|      optimizer...                      |  |                                        |
|                                        |  |                                        |
|   frame rate and times on the screen   |  |         the run key then walks         |
+----------------------------------------+  +----------------------------------------+
```

### Gamepad; Touch controls

```text
 Gamepad                                     Touch controls (iPhone, iPad)
+----------------------------------------+  +----------------------------------------+
|                Gamepad                 |  |             Touch controls             |
|                                        |  |                                        |
|       invert look   no                 |  |        touch size > [-----o----]1.0    |
|      stick layout   default            |  |       left-handed   no                 |
|            rumble > [-----o----]1.0    |  |                                        |
|                                        |  |                                        |
|        buttons...                      |  |                                        |
|   stick tuning...                      |  |                                        |
|           gyro...~                     |  |                                        |
|                                        |  |                                        |
|                0 is off                |  |   the size of the buttons and sticks   |
+----------------------------------------+  +----------------------------------------+
```

The other pages are lists without a surprise; their rows are in the table below. Buttons and alt buttons are one page
with one more row at its top, "showing", which says which of the two sets the 20 rows are.

As built, "showing" is "main set" or "alt set"; "stick layout" lists flick stick, which looks up and down with the gyro, as
"(n/a)" where the gamepad has none; "gyro..." says "this gamepad has no acceleration sensor" where that is what is missing,
for the game takes a gyro only with one; and the text over "calibrate" ends in "then", for three dots are a door's.

## Shown, grey, or not there

The owner's rule of 2026-12-25: grey what the platform supports and the hardware does not; hide what the platform does not
support. Also grey: a gamepad, a gyro or a motor that is not connected, and what a preset or another setting rules out.
What the game does not have yet is not a setting.

**Not there, and the evidence.** The headers are those of the macOS 27.2 and iOS 27.2 SDKs, which carry the same marks.

| What | Not on | Evidence |
|---|---|---|
| vertical sync | iPhone, iPad, Apple TV, Vision Pro | `displaySyncEnabled` is `API_UNAVAILABLE(ios, tvos, watchos, visionos)`: QuartzCore.framework/Headers/CAMetalLayer.h:143. `rmb_set_vsync` has it behind `TARGET_OS_OSX` |
| resolution, fullscreen, apply, the question after it | the same | the app has the whole screen at its own size: `platform_items[]` and `VidRules_Has`, `vidrules.c`, by `VidRules_Platform` |
| quit | the same | "iOS has no quit", `TARGET_OS_IPHONE`, `menu.c:814`; the command still works |
| touch controls and its page | Mac, Apple TV, Vision Pro | `Touch_Supported` is 1 for `TARGET_OS_IOS` alone, `touch.c:975` |
| VideoToolbox ML | iPhone, iPad, and the others | **the game, not the system**: `cl_upscale_vt.m` is built for macOS alone (`TARGET_OS_OSX`, `cl_upscale_cmd.c:66`). Apple's scaler is there from iOS 26: `API_AVAILABLE(macos(26.0), ios(26.0)) API_UNAVAILABLE(tvos, visionos, watchos)`, VideoToolbox.framework/Headers/VTFrameProcessor_SuperResolutionScaler.h:84 (question 4) |
| MetalFX spatial, for texture files | the same | the game again, same branch (decision 0012 of `docs/decisions/`). The scaler of the 3D view is another thing and is there |
| HDR... and its page | Apple TV | `wantsExtendedDynamicRangeContent` is `API_UNAVAILABLE(tvos, watchos)`: CAMetalLayer.h:128 |
| HDR... and its page | Vision Pro | the game reads no headroom there: `vidrules.c:1692` |
| MetalFX: temporal, denoised | Vision Pro | `API_UNAVAILABLE(visionos)`: MetalFX.framework/Headers/MTLFXTemporalScaler.h:18, MTLFXTemporalDenoisedScaler.h:29 |
| address book | Apple TV | no keyboard: `TARGET_OS_TV`, `menu.c:5572` |

HDR (iOS 16), the three MetalFX scalers of the 3D view (iOS 16 and 26), ray tracing, the gamepad with its motor and gyro, a
mouse and a keyboard are there on iPhone and iPad: what a device lacks of them is grey. Apple TV has MetalFX from tvOS 27.1.

**How a row goes.** The page is built without it, as `s_display_list` is today on a Mac. The rows after it move up, and so
does the gap when a whole group is gone. A page with no row left goes with its door. The cvar is not touched:
a `config.cfg` with `r_vsync 0` keeps it. A page keeps its cursor by the item, not by a number.

**Values in a list.** A list leaves out what the platform lacks and marks "(n/a)" what the device lacks; such a value cannot
be chosen, and its reason is the help line.

| List | Not there | "(n/a)" when |
|---|---|---|
| ray tracing... | all light on Vision Pro | effects, some effects and all light: "this device traces no rays"; all light: no temporal scaler, "needs the MetalFX temporal scaler" (`VidRules_LightRule`) |
| scaler | temporal, denoised on Vision Pro | the GPU lacks it: `VidRules_ScalerModeAvailable`, `vidrules.c:86` |
| denoiser | - | MetalFX: the GPU has no denoised scaler. Today the whole row is grey then, so "off" cannot be chosen either |
| all others | - | never: the code has no branch for a platform or a GPU in them |

## Every item

"new": no item has it today. "Both" is the Mac, and iPhone and iPad. Every row under "Ray tracing" and "Gamepad" is
also grey when its door is, and every row of Video, Ray tracing and Textures that waits for a restart says so in its line
while it waits. A list that is explained value by value today keeps those lines (the presets, ray tracing, the performance
info).

| Item | Today | Shown on | Greyed when: where the code knows it; the line shown | Help line |
|---|---|---|---|---|
| **Options** | | | | |
| effects volume | Options: effects volume | both | never | how loud weapons and monsters are |
| music volume | Options: OGG volume | both | music is off (new): "music is off" | how loud the music is |
| music | Options: OGG music, OGG playback mode | both | never | off, or the order of the tracks |
| key bindings... | Options: customize controls | both | neither a keyboard nor a mouse, whose buttons its page binds too: `IN_Devices`, `sdl3.c`; "connect a keyboard or a mouse"; never on an Apple TV, whose remote sends keys | which key does what |
| mouse speed... | Options: mouse speed, presets & defaults | both | the speed only, no mouse: `SDL_HasMouse`, as `glimp_sdl3.c:1343` asks; "no mouse; Enter: run, key layouts" | Enter: invert look, run, key layouts; on an iPhone or iPad "tap name: ...", on a Vision Pro "pinch name: ..." in both |
| gamepad... | Options: customize gamepad; Gamepad: look sensitivity (slider), look sensitivity (list) | both | no gamepad: `show_gamepad`, `sdl3.c:3579`; "connect a gamepad" | its look speed; Enter: buttons, rumble, with "tap name" or "pinch name" as the row above; with the touch controls alone "look speed by touch; tap name: buttons" |
| touch controls... | Gamepad: touch controls | iPhone, iPad | never | no: only the buttons for the menus |
| crosshair | Options: crosshair | both | never | the mark in the middle of the view |
| crosshair color | Options: crosshair color | both | no crosshair: `SCR_DrawCrosshair`, `cl_screen.c:2157`; "the crosshair is off" | applies at once |
| reset to defaults | Options: reset defaults | both | never | controls as at a first start; asks first |
| go to console | Options: go to console | both | never | for typed commands |
| **Mouse and keys** | | | | |
| always run | Options: always run | both | never | the run key then walks |
| invert look | Options: invert mouse | both | no mouse, as above | yes: mouse forward looks down |
| free look | Options: free look | both | no mouse, as above | the mouse looks up and down too |
| lookstrafe | Options: lookstrafe | both | no mouse, as above | sidesteps with the mouse, on mouse look |
| WASD and mouse | Binding presets: WASD with mouse look, classic Quake II, the controller's defaults | both | never | shows the changes first; undo below |
| classic Quake II | the same row | both | never | shows the changes first; undo below |
| gamepad's own | the same row | both | no gamepad, as above | shows the changes first; undo below |
| undo the layout | Binding presets: undo the last preset | both | none was applied: `menu.c:3299`; "no layout to undo" | the keys as they were before it |
| **Gamepad** | | | | |
| invert look | Gamepad: invert pitch | both | never | yes: stick up looks down |
| stick layout | Sticks: layout | both | never | which stick walks and which looks |
| rumble | Gamepad: rumble intensity | both | no motor: `show_haptic`, `sdl3.c:3326`, `:3600`; "this gamepad has no rumble" | 0 is off |
| buttons... | Gamepad: customize buttons, custom. alt buttons | both | never | which button does what |
| stick tuning... | Gamepad: sticks config | both | never | speeds, curves and dead zones |
| gyro... | Gamepad: gyro options | both | no sensor: `show_gyro`, `sdl3.c:3362`, `:3411`; "this gamepad has no gyro" | aim by turning the gamepad |
| **Touch controls** | | | | |
| touch size | Gamepad: touch size | iPhone, iPad | never | the size of the buttons and sticks |
| left-handed | Gamepad: left-handed | iPhone, iPad | never | yes: fire is on the left |
| **Stick tuning** | | | | |
| turn speed | Gamepad: yaw speed | both | never | left and right, stick at its end |
| pitch speed | Gamepad: pitch speed | both | never | up and down, stick at its end |
| extra turn speed | Gamepad: extra yaw speed | both | never | added while the stick is at its end |
| extra pitch speed | Gamepad: extra pitch speed | both | never | added while the stick is at its end |
| ramp time | Gamepad: ramp time | both | never | seconds until the extra speed is full |
| left stick | Sticks: left stick | both | never | a heading |
| expo | Sticks: expo (left) | both | never | higher: finer near the middle |
| snap to axis | Sticks: snap to axis (left) | both | never | holds a push straight |
| deadzone | Sticks: deadzone (left) | both | never | what counts as no push |
| right stick | Sticks: right stick | both | never | a heading |
| expo | Sticks: expo (right) | both | never | higher: finer near the middle |
| snap to axis | Sticks: snap to axis (right) | both | never | holds a push straight |
| deadzone | Sticks: deadzone (right) | both | never | what counts as no push |
| both sticks | Sticks: both sticks | both | never | a heading |
| outer threshold | Sticks: outer thresh | both | never | what counts as a full push |
| **Gyro** | | | | |
| gyro mode | Gyro: gyro mode | both | never | when the gyro aims |
| gyro space | Gyro: gyro space | both | never | which way of turning counts |
| local roll | Gyro: local roll | both | space is not local: `menu.c:2078`; "only in local space" | rolling the gamepad turns you too |
| turn speed | Gyro: yaw sensitivity | both | never | left and right |
| pitch speed | Gyro: pitch sensitivity | both | never | up and down |
| tightening | Gyro: tightening | both | never | holds slow, shaky moves back |
| smoothing | Gyro: smoothing | both | never | evens out small moves |
| acceleration | Gyro: acceleration | both | never | on: fast turns count for more |
| multiplier | Gyro: multiplier | both | acceleration is off: `menu.c:2138`; "acceleration is off" | how much more a fast turn counts |
| lower threshold | Gyro: lower thresh | both | the same | the speed at which it begins |
| upper threshold | Gyro: upper thresh | both | the same | the speed at which it is full |
| place the gamepad on a flat, stable surface to... | Gyro: place the gamepad on a flat, stable surface to... | both | never | text, two lines |
| calibrate | Gyro: calibrate | both | never | takes a few seconds |
| **Video** | | | | |
| graphics preset | Video: graphics preset | both | never | aims at 30 fps; GPU speed measured |
| go back to | Preset actions: restore my settings | both | nothing is kept: `vid_preset_saved` is empty, `videomenu.c:3245`; "no preset was chosen yet" | your values from before the preset |
| measure speed | Preset actions: measure this device | both | `Optimize_SpeedRefusal`, `optimize.c:1220`; its reasons, as today | 15 s of a demo; the presets then fit |
| ray tracing... | Video: ray tracing..., presentation | both | - (TASK186: Retro and off need no ray tracing) | Retro, off, effects or all light traced |
| HDR... | Renderer options: HDR | both | no headroom, or no reading: `VidRules_Hdr`, `vidrules.c:1678`; "this display has no HDR" | brighter than white, where it can |
| MetalFX... | Video: renderer options... (dissolved) | both | no scaler: `HasAnyScaler`, `vidrules.c:130`; "this GPU has no MetalFX" | draws small, shows large |
| fine textures... | Options: upscale textures; Preset actions: upscale textures... | both | never | sharper copies of the textures |
| brightness | Video: brightness | both | never | restarts the renderer on leaving |
| field of view | Video: field of view | both | never | how wide the view is, in degrees |
| interface size | Video: ui scale | both | never | menu, console, score and crosshair |
| resolution | Video: video mode | Mac | never | waits for "apply" |
| fullscreen | Video: fullscreen | Mac | never | waits for "apply" |
| apply | Video: apply | Mac | nothing waits (new); "nothing to apply" | then asks; 15 s, and the old is back |
| vertical sync | Video: vertical sync | Mac | never | no: more frames, torn pictures |
| advanced... | new | both | never | colors, frame rate, test tools |
| **Ray tracing** | | | | |
| shadows | Ray tracing: shadows | both | no ray tracing: `VidRules_RTItem`, `vidrules.c:767`; "this device traces no rays"; all light is on: `VidRules_RTRow`, `vidrules.c:920`; "all light does this itself" | the dynamic lights cast shadows |
| sun | Ray tracing: sun | both | the same two | sunlight on what the sky can see |
| ambient occlusion | Ray tracing: ambient occlusion | both | the same two | corners and gaps are darker |
| water reflections | Ray tracing: water reflections | both | the same two | the water mirrors the room |
| gun shadow | Ray tracing: gun shadow | both | no ray tracing | your weapon casts traced shadows |
| denoiser | Renderer options: denoiser | both | no ray tracing, or ray tracing is off; "ray tracing is off" | cleans the grain of the traced light |
| AO rays | Tuning: AO rays; Renderer options: AO rays | both | AO is off: `VidRules_AOOn`, `vidrules.c:885`; "turn on ambient occlusion first" | 2 rays: less grain, more GPU time |
| AO size | Ray tracing: AO scale; Renderer options: AO trace size | both | the same | full: sharper, more GPU time |
| reflection source | Tuning: water hits; Renderer options: water reflections | both | the water is off: `turn_on`, `vidrules.c:758`; "turn on water reflections first" | map surfaces costs more GPU time |
| accumulate | Tuning: accumulate | both | the denoiser is off or MetalFX: `vidrules.c:1103`; "off: the denoiser is off" (or "is MetalFX") | blends the last frames' rays; 0 off |
| amounts... | Ray tracing: tuning... | both | no ray tracing | sun, shade and water, in numbers |
| reset ray tracing | Ray tracing: reset to defaults | both | no ray tracing | these rows and the amounts |
| **Ray tracing: amounts** | | | | |
| sun height | Tuning: sun elevation | both | the sun is off: `turn_on`; "turn on sun first" | 0 on the horizon, 90 overhead |
| sun direction | Tuning: sun azimuth | both | the same | degrees round the map |
| sun floor | Ray tracing: sun floor | both | the same | the sun adds light only below this |
| sun scale | Ray tracing: sun scale | both | the same | how strong the sunlight is |
| AO range | Ray tracing: AO range | both | AO is off, as above | how far a corner darkens, in map units |
| AO minimum | Ray tracing: AO minimum | both | the same | how dark a corner may get |
| reflection amount | Ray tracing: water reflect | both | the water is off, as above | how much the water mirrors |
| water ripple | Ray tracing: water ripple | both | the same | how much waves bend the mirror |
| **HDR** | | | | |
| HDR peak | Renderer options: HDR peak | both | HDR is off: `vidrules.c:1714`; "HDR is off" | held to the display's headroom |
| color space | Renderer options: colour space | both | HDR is on: `VidRules_Item`; "set by HDR" | how the display reads the colors |
| **MetalFX** | | | | |
| scaler | Renderer options: MetalFX scaler | both | MetalFX is off: "MetalFX is off"; all light or the denoiser decides: `vidrules.c:1079`; "all light uses temporal", "set by the denoiser" | temporal is sharper than spatial |
| 3D resolution | Renderer options: MetalFX scale | both | MetalFX is off | the size drawn, of the size shown |
| (drawn at, shown at) | Renderer options: drawn at ..., shown at ... | both | never | a line to read |
| fit 3D resolution | Preset actions: fit to this Mac | both | MetalFX is off, or no preset is in force: `videomenu.c:3255`; "choose a preset first"; or the size is full | ENDS the game; times the sizes |
| **Textures and models** | | | | |
| fine models | new | both | under a library of the player's own; "Metal renderer only" | the monsters of the re-release |
| texture filter | Video: texture filter | both | under a library of the player's own; "not available in this renderer" | pixelated: the look of 1997 |
| anisotropy | Video: aniso filtering | both | never | keeps floors sharp far away |
| copy size | Upscale textures: factor | both | never | the size of the copies made below |
| write again | Upscale textures: write again | both | never | yes: replaces the files there |
| scale2x | Upscale textures: scale2x | both | a run is on: `menu.c:3128`; "a run is on" | makes them; keeps pixel edges |
| MetalFX spatial | Upscale textures: MetalFX spatial | Mac | no scaler: `CL_UpscaleMetalFXAvailable`; its reason, or a run is on | makes them with Apple's scaler |
| VideoToolbox ML | Upscale textures: VideoToolbox ML | Mac | `CL_UpscaleVTAvailable` (macOS below 26, the size, the model); its reason | the best detail; may fetch a model |
| re-release pak0 | Preset actions: re-release pak0.pak | both | never | the path of its pak0.pak |
| import models | Preset actions: import MD5 models | both | no path is typed (new); "type the path above" | copies the finer models from it |
| **Advanced** | | | | |
| performance info | Video: performance display | both | never | frame rate and times on the screen |
| color intensity | Renderer options: color intensity | both | never | restarts the renderer on leaving |
| overbrights | Renderer options: overbrights | both | never | how far lights go above full |
| minimum light | Renderer options: min. light level | both | never | the darkest a wall may be |
| debug view | Tuning: debug view | both | no ray tracing | one effect alone, while it is on |
| flat light | Tuning: flat light | both | no ray tracing | grey in place of the lightmaps |
| showing A | Tuning: (A/B flip) | both | B is empty: as today | flips to the other side |
| B is stock | Tuning: B: stock | both | never | compares with the stock look |
| set name | Tuning: preset name | both | never | letters, digits, '_' and '-' |
| save set | Tuning: save preset | both | the name is refused: `VidRules_PresetNameError`; its reason | writes your settings under the name |
| load set | Tuning: load preset | both | the same | the set becomes your settings |
| set as B | Tuning: preset as B | both | the same | compares with the set |
| optimizer... | Ray tracing: optimizer... | both | as today: `VidRules_Optimize`, `vidrules.c:624` | finds settings that hold a frame rate |

**Joined with another row:** Tuning "scaler" (MetalFX: scaler); Tuning "MetalFX scale" (MetalFX: 3D resolution); Tuning "HDR" (Video: HDR...); Tuning "HDR peak" (HDR: HDR peak); Tuning "presentation" (Video: ray tracing...); Optimizer "flip A and B" (Optimizer result: flip before / after); Optimizer "accept" (Optimizer result: keep the result).

**Optimizer** keeps its page: "3D resolution" (today "resolution"); "ray tracing"; "HDR"; "scaler" (today "AI upscaling"); "denoised scaler" (today "denoising"); "all light" (today "presentation"); "target"; "set name" (today "preset name"); "run"; "cancel"; "see the result" (today "review"); "save the result" (today "save result"). All shown everywhere, grey as today.

| Left out | Why |
|---|---|
| Video: renderer | one renderer is left (step 4 of the card); it is gone already |
| Video: multisampling | Metal has none |
| Renderer options: color light | no longer true: it was left out because OpenGL 3.2 alone read it, and Metal reads it since step 1 of the card. Slice 7 keeps a row for it |
| Renderer options: frame generation | nothing in the game generates frames: the renderer forces `r_metalfx_interp` to 0 (`rm_fxscene.c:194`); back when it is built |
| Video: display (iOS only, greyed) | no setting anywhere: iOS alone shows it, with one value and no cvar |
| Video: reset to default | resets nothing: it reads the page again |
| Video: preset actions... | its page is dissolved |
| Gamepad: show advanced | its five rows have a page |

**As today.** 160 rows on 21 pages stay as they are but for a title and shorter lines: the game, saves, mods, servers and
player pages, the key pages, both sets of gamepad buttons, and the pages that ask, show progress or show a result. Three names
change: Multiplayer's "customize controls" is "chat and wave keys...", "alt buttons modifier" is "hold for alt set", and the
four "quickswitch" rows are "long range weapon", "close range weapon", "explosive weapon", "special weapon".

126 rows of `AUDIT.md` are in the table, 12 on the optimizer's page, 7 joined, 8 left out and 160 as today: 313.

## Five things, and the way to them

Presses from the main menu as it first opens until the cursor is on the item; in brackets, the pages opened. Counted from the
order of the rows, on a Mac. "Taps" is a finger on a phone, until the setting has changed once.

| What | Today | Now | Taps today | Taps now |
|---|---|---|---|---|
| Graphics preset | 3 (1) | 3 (1) | 2 | 2 |
| MetalFX on or off | 14 (2) | 8 (1) | 3 | 2 |
| Resolution (Mac) | 6 (1); applied and kept 13 | 8 (1); 13 | - | - |
| Sound volume | 3 (1) | 3 (1) | 2 | 2 |
| Mouse speed | 7 (1) | 7 (1) | 2 | 2 |
| Stick speed | 10 (2) | 8 (1) | 3 | 2 |
| Key bindings, page open | 9 (2) | 7 (2) | 2 | 2 |

Counted in choices, Enter on a row, from the main menu (TASK394): a graphics preset is two away at most, ray tracing three.
`tests/menu/menuchoices.h` walks there.

Resolution is two presses further to reach and as many to apply. It stands below the picture's rows because a Mac player sets
it once, and because the first look of Video is then the same on every device.

## Tried and dropped

- **A page "Mouse and keys" with the bindings behind it** (round one): a page more for the two things used most.
- **Test tools as a page of its own** (round one): Advanced is the page for those who tune; its rows fit there.
- **The preset as a door**, with a page that lists what it chose: the marks say it where each value stands.
- **A small picture of the whole view** in a corner: made smaller it hides just what MetalFX and texture settings change.
- **The whole view drawn into the space beside the rows**: the scaler would be made anew at each opening and closing.
- **HDR's two rows on Video**: one page less, but the one big feature without the pattern.
- **One page for ray tracing and its amounts**: 19 rows, more than a look.
- **Chat and wave keys on the key page**: 24 rows are its limit.
- **Applying a preset by itself a second after the last key**: the renderer would start again under the player's hand.

## Rules for every page

1. A name has at most 18 letters, a value 19, a help line 40. The rows take 320 units of width and, with their title, at
   most 220 of height; Key bindings alone takes 228.
2. Every page has a title: a picture for Options and Video, a line of text for the others.
3. Three dots end the name of a door, and of nothing else.
4. The help line says what the item does, or why it is grey. It says when a change applies only if that is not at once.
5. What cannot be taken back asks twice.
6. A cvar has one row. The summary rows of Video are the first exception: MetalFX... and ray tracing... switch what the page
   behind them has in detail. `tests/check-menu-audit.sh` lets these further kinds through, each cvar by name and with its reason
   (`tworows`):
   - a preset, which sets what other rows show, and "go back to", which empties what the preset kept;
   - a question that puts the old value back ("apply");
   - one half, one bit or the sign of a value: the sun's two numbers, a model and its skin, the boxes of the deathmatch flags,
     "invert look";
   - the places of a ranking (the optimizer), and "run", which starts with the target that its own row holds;
   - a choice of what to start: each skill of a new game;
   - a box that stands in for a slider where the value fits none of its steps (the speeds of the sticks).

## The slices

They come after step 4 of the card, which is done. Slices 1 and 2 are TASK384 (#1672), slice 3 is TASK386 (#1674), slice 4 is TASK385 (#1673), slice 5 is TASK388 (#1678), slice 6 is TASK387 (#1676). Each leaves every setting reachable. Line counts are estimates, tests and documents
included. Every slice updates its rows of `AUDIT.md` and the menu paths in `doc/030_configuration.md` and
`doc/040_cvarlist.md`, and passes `tests/check-menu-audit.sh`, `tests/check-video-menu.sh` and `make test`.

| # | What | Lines | Its tests |
|---|---|---|---|
| 1 (built) | Titles, widths, heights; what the platform lacks is not there | 700 | one table of item, platform and state, and a test that goes through **every item of every page as a Mac, an iPhone or iPad, an Apple TV and a Vision Pro**: there or not as the table says, no gap doubled, no empty page with a door, the cursor on a row that is there, no cvar written by opening and closing; the texts inside the panel at each size |
| 2 (built) | The row that switches and opens; Options, Mouse and keys, Touch controls; the reset asks twice | 750 | keys, pad, a pinch and a tap on name and value; a grey value with an open door; a keyboard, a mouse, a gamepad that comes and goes while the page is open |
| 3 (built) | Gamepad, Buttons, Stick tuning, Gyro | 650 | the same rows with and without rumble, gyro, local space, acceleration; both sets of buttons bind what they bound |
| 4 (built) | What a preset sets: the five switches; "effects" as switches; which values are the preset's; Custom and its line | 600 | `test_gfx_saved.c`: a switch on before Performance is off after it and back after "go back to"; saves of older builds, with `r_presentation 1` too; FIX534's tests stay |
| 5 (built) | Ray tracing and its amounts | 750 | the table "what wins", a case for each row; a new rule of `check-menu-audit.sh`: a cvar has one row, with a list of exceptions |
| 6 (built) | Textures and models | 450 | no VideoToolbox and no MetalFX spatial off the Mac; the line says when the files are missing |
| 7 (built) | Video; HDR; MetalFX; "preset actions..." and "renderer options..." go | 800 | the three states, each mark; a preset changes the four rows before it is written; a stale Quality is fitted by Enter |
| 8 (built) | The preview, on FIX533 | 500 | the panel clear of the touch pad at phone sizes in both directions; dimmed where there is no room; the line for each moment; one scene for one change |
| 9 (built) | Advanced and the optimizer; the retired words | 650 | "keep the result" does all that "accept" did; no text of the menus says "presentation", "Enhanced" or "preset" for another thing |

To know before building:

- Slice 4 changes the save's first word, which holds `r_presentation` (`VidRules_GfxWord`), and what the optimizer and the
  speed measurement read as Enhanced. `GFX_SAVELEN` has to be checked for 13 rows.
- Slice 5: `rt_tune` is also the list of what a saved set holds and the A/B side compares. A row that leaves the page stays
  in the list, with a mark.
- Slice 8 needs a renderer that draws the still view under 2D, which FIX533 has. It adds nothing to the renderer's API.
- Slice 9: leaving the result page puts the B side back (`OptResClose`); trace what "save the result" finds after it. (It found nothing; it writes the result itself now.)

## What is not as planned

Decided differently while it was built:

| plan | as built | why | where |
|---|---|---|---|
| "B is stock" | "B is the default" | "Stock" is a retired word | TASK391 |
| "showing A" and "showing B" | with a saved set as B its name stands there, 10 letters of it | two sets could not be told apart | TASK391 |
| "color light" is left out with OpenGL | a row of "Video: advanced" | Metal reads it now | TASK384 |
| "some effects" is only shown | it can be chosen again until the game ends | a step past it would lose the player's own mix | TASK388 |
| a preset that needs no restart is written as the list moves | each preset waits for Enter, a tap on the picture, or the page being left | no step writes anything that the player did not choose | TASK389, TASK390 |
| "gamepad..." is grey on an iPhone without a gamepad | only where the touch controls are off too | the touch sticks reach the game as a gamepad | TASK384 |

Left:

- "reflection source" is "reflection" in the optimizer's result: the longer name does not fit its line of 40 letters.
- A set that was put on B between a run and the opening of its result is not there after "go back" ([TASK391](../runbook/TASK391.md)).
- A mouse click on a Mac has no place: it is Enter on the row of the cursor. No slice was to change that.
- The time of a frame with the panel is not measured ([TASK390](../runbook/TASK390.md), "Open").
- Nothing of the nine slices was tried on an iPhone, an iPad, an Apple TV or a Vision Pro.

## Questions for the owner

1. **The words off, effects, all light** for ray tracing, in place of Stock, Enhanced and Ray traced. *My answer:* yes.
2. **Should the first choice of a preset measure the speed by itself** where it is guessed? It takes 15 seconds and ends a
   game that runs. *My answer:* no; the line says "guessed", and "measure speed" is the row but one below.
3. **A detail that no preset sets,** AO rays or a sun turned lower, leaves the preset in force. *My answer:* yes, else nobody
   could adjust anything and still have Quality.
4. **VideoToolbox for textures on iPhone and iPad.** Apple has it there since iOS 26; the game does not build it. *My answer:*
   not there, as you said. Building it would be a card of its own.

The answers of round one that this keeps: new pages have titles in plain text, and the test tools are in every build. The
question about frame generation is answered by the new rule.

## What this does not show

The pages are drawn by a script from one list of names, values and help lines, which refused any that was too long and any
row of `AUDIT.md` that was forgotten. They are not pictures of the game, and nobody has tried the pages on a device. The
space beside the panel is worked out from the code, not measured on a phone or an iPad. That "effects" as switches look like
Enhanced is shown by a test of what the renderer reads (slice 4), not by a frame of each. A row under a finger is as tall as today.
