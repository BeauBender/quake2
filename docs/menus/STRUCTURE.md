# The order of the settings menus

TASK382 (#1654), step 5. A proposal: no menu code was changed for it. It takes the menus of [`AUDIT.md`](AUDIT.md) as
if the Metal renderer were the only one, which is what step 4 of the card makes true, and gives every item one page,
one name and one help line. [The slices](#the-slices) build it.

A cvar keeps its name whatever the menu calls it, so a saved `config.cfg` means what it meant.

## What is wrong today

Counted from the 313 rows of `AUDIT.md`. 23 of its 33 pages hold settings or belong to them (254 rows); the other 10
(the main menu, games, saves, mods and servers: 59 rows) are not part of this, but for one link on "Multiplayer".

| What | Today | Proposed |
|---|---|---|
| Pages of settings | 23 | 25 |
| Rows on them (settings, actions, links, headings) | 254 | 241 |
| Most rows on one page, the key pages aside | 19 (Video, on iOS; 18 on a Mac) | 16 (Stick tuning, 4 of them headings) |
| Settings that can be set on two pages | 8 | 0 |
| Rows hidden until something else is set or connected | 11 | 0 |
| Steps down from the main menu to the deepest page | 5 | 5 |

There are two pages more because "Options" and "Gamepad" were each several subjects in one list.

**In two places.** `r_presentation` (Video, Tuning), `r_metalfx`, `r_metalfx_scale`, `r_hdr`, `r_hdr_peak`,
`r_rt_ao_rays` and `r_rt_water_hits` (Renderer options, Tuning), `r_rt_ao_scale` (Renderer options, Ray tracing). The
page "upscale textures" opens from Options and from "preset actions...". "accept" of the optimizer and "keep the
result" of its result page are one act.

**One thing with two names.**

| The thing | Its names today | Proposed |
|---|---|---|
| `r_metalfx` | MetalFX scaler, scaler, AI upscaling | upscaler |
| `r_metalfx_scale` | MetalFX scale, resolution | 3D resolution |
| `r_rt_ao_scale` | AO trace size, AO scale | AO size |
| `r_rt_water_hits` | water reflections, water hits | reflection source |
| How fast you turn | mouse speed, look sensitivity, yaw speed, yaw sensitivity | speed, on every page |
| Looking up and down reversed | invert mouse, invert pitch | invert look |
| The thing in your hands | gamepad, controller | gamepad |
| The spelling | crosshair color, colour space | color |

**One name for several things.** "water reflections" is a switch on one page and the choice of its method on another.
"preset" is a graphics preset, a set of key bindings, and a saved set of ray-tracing values. "customize controls" opens
two different pages. "resolution" in the optimizer is not the screen's. "reset to default(s)" does three things, and on
the video page it does not reset at all: `ResetDefaults` builds the page again from the settings in force.

**Where nobody looks.** The touch controls are under "customize gamepad". The texture files stand among the key
bindings, the monsters' models under "preset actions...". The denoiser and the rays of the ray tracing are under
"renderer options...", and HDR and the upscaler are also under Ray tracing > Tuning. The crosshair stands between the
mouse and the gamepad.

**For developers, among the rest.** The debug view, the flat light, the A/B side and the saved sets (8 rows) share a
page with the direction of the sun. The optimizer (14 rows) and its result (4) open from Ray tracing.

**Hidden, against the rule.** "show advanced" hides five speeds of the sticks. Rumble and gyro are missing without a
gamepad that has them; "local roll" and three rows of the gyro's acceleration while they do not apply.

**A trap.** "reset defaults" on Options runs `default.cfg` and `stuff/yq2.cfg` at the first press. The second also sets
`vid_fullscreen 0`, `viewsize`, the crosshair and the handedness, and nothing says so.

**Too wide.** At the smallest width that a menu can have, 320 units or 40 letters, "performance display" loses a
letter, "Ray traced (needs the MetalFX temporal scaler)" runs off the screen, and the pages at 30 percent of the width
(Ray tracing, Tuning, Optimizer) have room for about 11 letters of a name. 34 help lines in `src/client/menu/` are
longer than 40 letters. `tests/check-title-fit.sh` does not look at any of this: it checks the titles of the old
renderers' windows. A check of the menus is the first slice.

## The tree

```text
Main menu
|-- game, multiplayer, quit      as today
|     `-- multiplayer > player setup > download options
|-- options ................... sound, crosshair, and the doors to the controls
|     |-- mouse and keys
|     |     |-- key bindings
|     |     `-- chat and wave keys
|     |-- gamepad
|     |     |-- buttons
|     |     |-- alt buttons
|     |     |-- stick tuning                      advanced
|     |     `-- gyro                              advanced
|     |-- touch screen
|     `-- binding presets > confirm
`-- video ..................... the preset, the screen, the picture
      |-- (keep this screen?)
      |-- ray tracing
      |     `-- tuning                            advanced
      |-- texture files > confirm > progress
      `-- advanced                                advanced
            `-- test tools                        for developers
                  `-- optimizer > result
```

- **Two doors, as today.** The main menu is drawn from pictures in the game's own data, and those are "options" and
  "video". A third door would need a picture that the game does not have.
- **Simple** is what a player chooses by taste or by what they hold: everything on Options, Mouse and keys, Gamepad,
  Touch screen, Video and Ray tracing. **Advanced** is what a preset chooses for them, or what tunes a thing that is on
  already. It is always the last door of its page, never a switch that hides rows.
- **What most players want first is the first row of Video:** the preset. What a preset sets is one page further on, or
  under Ray tracing. Two of its rows, HDR and the picture style, are simple all the same: they are matters of taste.

## The pages and their order

| Page | Its one subject | The order, and why |
|---|---|---|
| Options | how the game sounds, and what you hold | the volumes, most used; the four ways to steer; the crosshair; last what is rare |
| Mouse and keys | the mouse and the keyboard | speed, bindings, then four habits set once |
| Gamepad | a gamepad | the four choices of taste, then the pages |
| Stick tuning | the curves of the sticks | speeds first, then stick by stick, as today |
| Gyro | aiming by turning the gamepad | on or off, speeds, acceleration, calibration |
| Touch screen | the controls on the glass | on or off, size, side |
| Video | the picture as a whole | preset with its two actions; the screen, with "apply" under what waits for it; the picture; the doors |
| Ray tracing | how light is drawn | the style first, for it decides the switches; the switches; the denoiser |
| Ray tracing: tuning | the amounts of each effect | by effect, in the order of the switches |
| Video: advanced | what a preset chooses | size, textures and light, display |
| Test tools | comparing two pictures | what to look at, the two sides, the sets, the optimizer |
| Texture files | files that this device makes | how, with what, then the re-release's |

## Rules for every page

1. **40 letters.** A name has at most 18 letters and ends in column 18; the cursor is in column 20; a value has at most
   19 letters from column 22; a help line has at most 40. That is the width at 320 units. In a wider window the pages
   that leave the view clear keep to its left, as far as 18 letters allow.
2. **Height.** At most 190 units of rows under a picture, and 220 with the title where that is text, of the 240 that the
   smallest window has. Key bindings is the one exception: its 24 rows of 9 units and the title take 228, and 232 are
   above the help line.
3. **Every page has a title.** Options and Video have pictures; the others get a line of text. Today Gamepad, Sticks,
   Gyro and the key pages have none.
4. **Greyed, never hidden,** with the reason as the help line. A value that does not apply is marked "(n/a)" in the
   list, with its reason in the help line, not in the value.
5. **A door ends in three dots.** An action does not.
6. **The help line says what the item does.** When a change applies is said there only if it is not at once.
7. **What cannot be taken back asks twice:** reset to defaults, measure speed, fit 3D resolution, run.

## The pages, drawn

Each frame is 40 letters wide, the narrowest screen. `>` is the cursor and `[---o------]` a slider; the last line is the
help of the item at the cursor. The values are examples.

### Options

```text
+----------------------------------------+
|           (picture: options)           |
|                                        |
|    effects volume > [-------o--]0.7    |
|      music volume   [-------o--]0.7    |
|             music   enabled            |
|       music order   default            |
|                                        |
| mouse and keys...                      |
|        gamepad...                      |
|   touch screen...                      |
|binding presets...                      |
|                                        |
|         crosshair   cross              |
|   crosshair color   white              |
|                                        |
| reset to defaults                      |
|     go to console                      |
|                                        |
|   how loud weapons and monsters are    |
+----------------------------------------+
```

### Mouse and keys

```text
+----------------------------------------+
|             Mouse and keys             |
|                                        |
|       mouse speed > [---o------]3.0    |
|   key bindings...                      |
| chat and waves...                      |
|                                        |
|       invert look   no                 |
|         free look   yes                |
|        lookstrafe   no                 |
|        always run   yes                |
|                                        |
| how far a move of the mouse turns you  |
+----------------------------------------+
```

### Gamepad

```text
+----------------------------------------+
|                Gamepad                 |
|                                        |
|        look speed > [----o-----]4      |
|       invert look   no                 |
|      stick layout   default            |
|            rumble   [-----o----]1.0    |
|                                        |
|        buttons...                      |
|    alt buttons...                      |
|   stick tuning...                      |
|           gyro...                      |
|                                        |
|      how fast the stick turns you      |
+----------------------------------------+
```

### Stick tuning

```text
+----------------------------------------+
|              Stick tuning              |
|                                        |
|             speed                      |
|        turn speed > [---o------]240    |
|       pitch speed   [--o-------]180    |
|  extra turn speed   [-o--------]90     |
| extra pitch speed   [-o--------]90     |
|         ramp time   [---o------]0.30   |
|                                        |
|        left stick                      |
|              expo   [--o-------]2.0    |
|      snap to axis   [---o------]0.15   |
|          deadzone   [---o------]0.16   |
|                                        |
|       right stick                      |
|              expo   [--o-------]2.0    |
|      snap to axis   [---o------]0.15   |
|          deadzone   [---o------]0.16   |
|                                        |
|       both sticks                      |
|   outer threshold   [-o--------]0.02   |
|                                        |
|    left and right, stick at its end    |
+----------------------------------------+
```

### Gyro

```text
+----------------------------------------+
|                  Gyro                  |
|                                        |
|         gyro mode > on, button disables|
|        gyro space   player             |
|        local roll   off                |
|                                        |
|        turn speed   [--o-------]2.5    |
|       pitch speed   [--o-------]2.5    |
|        tightening   [--o-------]3.0    |
|         smoothing   [-o--------]1.5    |
|                                        |
|      acceleration   off                |
|        multiplier   [--o-------]2.0    |
|   lower threshold   [-o--------]5      |
|   upper threshold   [------o---]75     |
|                                        |
|      place the gamepad on a flat,      |
|          stable surface to...          |
|         calibrate                      |
|                                        |
|           when the gyro aims           |
+----------------------------------------+
```

### Touch screen

```text
+----------------------------------------+
|              Touch screen              |
|                                        |
|    touch controls > yes                |
|        touch size   [-----o----]1.0    |
|       left-handed   no                 |
|                                        |
|  off keeps the buttons for the menus   |
+----------------------------------------+
```

### Video

```text
+----------------------------------------+
|            (picture: video)            |
|                                        |
|   graphics preset > Balanced           |
|     measure speed                      |
|   undo the preset                      |
|                                        |
|        resolution   [1920 1080 ]       |
|        fullscreen   native fullscreen  |
|             apply                      |
|     vertical sync   yes                |
|                                        |
|        brightness   [------o---]1.2    |
|     field of view   [-----o----]90     |
|    interface size   auto               |
|               HDR   off                |
|  performance info   off                |
|                                        |
|    ray tracing...                      |
|  texture files...                      |
|       advanced...                      |
|                                        |
|   aims at 60 fps; GPU speed measured   |
+----------------------------------------+
```

### Ray tracing

```text
+----------------------------------------+
|              Ray tracing               |
|                                        |
|     picture style > Enhanced           |
|                                        |
|           shadows   on                 |
|               sun   on                 |
| ambient occlusion   on                 |
| water reflections   on                 |
|        gun shadow   on                 |
|                                        |
|          denoiser   bilateral          |
|         tuning...                      |
| reset ray tracing                      |
|                                        |
| stock light with every effect below on |
+----------------------------------------+
```

### Ray tracing tuning

```text
+----------------------------------------+
|          Ray tracing: tuning           |
|                                        |
|        sun height > [------o---]55     |
|     sun direction   [-o--------]45     |
|         sun floor   [-----o----]0.50   |
|         sun scale   [-o--------]0.35   |
|                                        |
|          AO range   [-o--------]128    |
|        AO minimum   [----o-----]0.40   |
|           AO size   1/2                |
|           AO rays   2 rays             |
|                                        |
| reflection amount   [-----o----]0.50   |
|      water ripple   [-o--------]0.08   |
| reflection source   map surfaces       |
|                                        |
|        accumulate   [---------o]0.90   |
|                                        |
|     0 on the horizon, 90 overhead      |
+----------------------------------------+
```

### Advanced

```text
+----------------------------------------+
|            Video: advanced             |
|                                        |
|          upscaler > temporal           |
|     3D resolution   1/2                |
|  drawn at 960x540, shown at 1920x1080  |
| fit 3D resolution                      |
|  frame generation   n/a                |
|                                        |
|    texture filter   trilinear          |
|        anisotropy   16x                |
|   color intensity   [-o--------]2.0    |
|       overbrights   [-----o----]1      |
|     minimum light   [o---------]0      |
|                                        |
|          HDR peak   [----o-----]4.0    |
|       color space   sRGB               |
|                                        |
|     test tools...                      |
|                                        |
|   draws small, shows large (MetalFX)   |
+----------------------------------------+
```

### Test tools

```text
+----------------------------------------+
|               Test tools               |
|                                        |
|        debug view > none               |
|        flat light   [o---------]0.00   |
|                                        |
|         showing A                      |
|        B is stock                      |
|          set name   my_set             |
|          save set                      |
|          load set                      |
|          set as B                      |
|                                        |
|      optimizer...                      |
|                                        |
|    one effect alone, while it is on    |
+----------------------------------------+
```

### Optimizer

```text
+----------------------------------------+
|               Optimizer                |
|                                        |
|     3D resolution > 1                  |
|       ray tracing   2                  |
|               HDR   3                  |
|          upscaler   4                  |
| denoised upscaler   5                  |
|     picture style   6                  |
|                                        |
|            target   60                 |
|          set name   optimized          |
|                                        |
|               run                      |
|            cancel                      |
|    see the result                      |
|   save the result                      |
|                                        |
|     what to keep longest, 1 first      |
+----------------------------------------+
```

### Texture files

```text
+----------------------------------------+
|             Texture files              |
|                                        |
|         copy size > 2x                 |
|       write again   no                 |
|           scale2x                      |
|   MetalFX spatial                      |
|   VideoToolbox ML                      |
|                                        |
|   re-release pak0                      |
|     import models                      |
|                                        |
|         the size of the copies         |
+----------------------------------------+
```

The other pages look as today, with a title. The rows of the two pages of buttons are 20 at 9 units.

## Help lines

| Page | Item | Help line |
|---|---|---|
| Options | effects volume | how loud weapons and monsters are |
|  | music volume | how loud the music is |
|  | music | plays the music files of the game |
|  | music order | default: the track that the map names |
|  | mouse and keys... | mouse speed, key bindings |
|  | gamepad... | stick speed, buttons, rumble, gyro |
|  | touch screen... | the controls drawn on the glass |
|  | binding presets... | WASD, classic, gamepad defaults |
|  | crosshair | the mark in the middle of the view |
|  | crosshair color | applies at once |
|  | reset to defaults | keys, mouse, crosshair, window size |
|  | go to console | for typed commands |
| Mouse and keys | mouse speed | how far a move of the mouse turns you |
|  | key bindings... | which key does what |
|  | chat and waves... | the keys for chat, score and waves |
|  | invert look | yes: mouse forward looks down |
|  | free look | the mouse looks up and down too |
|  | lookstrafe | sidesteps with the mouse, on mouse look |
|  | always run | the run key then walks |
| Gamepad | look speed | how fast the stick turns you |
|  | invert look | yes: stick up looks down |
|  | stick layout | which stick walks and which looks |
|  | rumble | 0 is off |
|  | buttons... | which button does what |
|  | alt buttons... | the second set, with one button held |
|  | stick tuning... | speeds, curves and dead zones |
|  | gyro... | aim by turning the gamepad |
| Stick tuning | turn speed | left and right, stick at its end |
|  | pitch speed | up and down, stick at its end |
|  | extra turn speed | added while the stick is at its end |
|  | extra pitch speed | added while the stick is at its end |
|  | ramp time | seconds until the extra speed is full |
|  | expo | higher: finer near the middle |
|  | snap to axis | holds a push straight |
|  | deadzone | what counts as no push |
|  | expo | higher: finer near the middle |
|  | snap to axis | holds a push straight |
|  | deadzone | what counts as no push |
|  | outer threshold | what counts as a full push |
| Gyro | gyro mode | when the gyro aims |
|  | gyro space | which way of turning counts |
|  | local roll | rolling the gamepad turns you too |
|  | turn speed | left and right |
|  | pitch speed | up and down |
|  | tightening | holds slow, shaky moves back |
|  | smoothing | evens out small moves |
|  | acceleration | on: fast turns count for more |
|  | multiplier | how much more a fast turn counts |
|  | lower threshold | the speed at which it begins |
|  | upper threshold | the speed at which it is full |
|  | calibrate | takes a few seconds |
| Touch screen | touch controls | off keeps the buttons for the menus |
|  | touch size | the size of the buttons and sticks |
|  | left-handed | yes: fire is on the left |
| Video | graphics preset | the frame rate it aims at |
|  | measure speed | 15 s of a demo, for the presets |
|  | undo the preset | brings back your values from before |
|  | resolution | waits for "apply" |
|  | fullscreen | waits for "apply" |
|  | apply | then asks; 15 s, and the old is back |
|  | vertical sync | no: more frames, torn pictures |
|  | brightness | restarts the renderer on leaving |
|  | field of view | how wide the view is, in degrees |
|  | interface size | menu, console, score and crosshair |
|  | HDR | the display's extended range |
|  | performance info | frame rate and times on the screen |
|  | ray tracing... | traced light, shadows and water |
|  | texture files... | sharper textures, finer models |
|  | advanced... | what the presets choose for you |
| Ray tracing | picture style | one line for each style, as today |
|  | shadows | the dynamic lights cast shadows |
|  | sun | sunlight on what the sky can see |
|  | ambient occlusion | corners and gaps are darker |
|  | water reflections | the water mirrors the room |
|  | gun shadow | your weapon casts traced shadows |
|  | denoiser | cleans the grain of the traced light |
|  | tuning... | amounts, sizes and rays of each effect |
|  | reset ray tracing | these effects and their tuning |
| Ray tracing tuning | sun height | 0 on the horizon, 90 overhead |
|  | sun direction | degrees round the map |
|  | sun floor | the sun adds light only below this |
|  | sun scale | how strong the sunlight is |
|  | AO range | how far a corner darkens, in map units |
|  | AO minimum | how dark a corner may get |
|  | AO size | full: sharper, more GPU time |
|  | AO rays | 2 rays: less grain, more GPU time |
|  | reflection amount | how much the water mirrors |
|  | water ripple | how much waves bend the mirror |
|  | reflection source | map surfaces costs more GPU time |
|  | accumulate | blends the last frames' rays; 0 off |
| Advanced | upscaler | draws small, shows large (MetalFX) |
|  | 3D resolution | the size drawn, of the size shown |
|  | fit 3D resolution | ENDS the game; times the sizes |
|  | frame generation | not built yet; adds input delay |
|  | texture filter | pixelated: the look of 1997 |
|  | anisotropy | keeps floors sharp far away |
|  | color intensity | restarts the renderer on leaving |
|  | overbrights | how far lights go above full |
|  | minimum light | the darkest a wall may be |
|  | HDR peak | held to the display's headroom |
|  | color space | how the display reads the colors |
|  | test tools... | A/B, saved sets, optimizer |
| Test tools | debug view | one effect alone, while it is on |
|  | flat light | grey in place of the lightmaps |
|  | showing A | flips to the other side |
|  | B is stock | compares with the stock look |
|  | set name | letters, digits, '_' and '-' |
|  | save set | writes your settings under the name |
|  | load set | the set becomes your settings |
|  | set as B | compares with the set |
|  | optimizer... | finds settings that hold a frame rate |
| Optimizer | 3D resolution | what to keep longest, 1 first |
|  | ray tracing | the traced effects and their costs |
|  | HDR | HDR on or off |
|  | upscaler | spatial or temporal |
|  | denoised upscaler | the scaler that also takes the grain |
|  | picture style | reported only, never changed |
|  | target | a frame rate (60) or a time (12ms) |
|  | set name | letters, digits, '_' and '-' |
|  | run | ENDS the game; asks once more |
|  | cancel | stops the run, changes nothing |
|  | see the result | keep it, or compare it |
|  | save the result | as a set, under the name above |
| Texture files | copy size | the size of the copies |
|  | write again | yes: replaces the files there |
|  | scale2x | keeps pixel edges, adds no detail |
|  | MetalFX spatial | Apple's scaler, on the GPU |
|  | VideoToolbox ML | the best detail; may fetch a model |
|  | re-release pak0 | the path of its pak0.pak |
|  | import models | the finer monsters of the re-release |

An item that a list of today explains value by value keeps those lines (the presets, the styles, the performance
info), and a greyed one shows its reason.

**Pages that keep their rows.** The items of the confirm pages, the question and the optimizer's result keep their
lines, shortened to 40 letters where they are longer. The key pages have one line for all rows (which key changes,
which clears). New for Player setup and Download options:

| Item | Help line |
|---|---|
| name | what the other players see |
| model, skin | how the other players see you |
| handedness | which hand holds the weapon |
| connect speed | the most a server sends you |
| download options... | what a server may send you |
| allow downloading | no: none of the kinds below |
| maps, player models/skins, models, sounds | files the server has and you lack |

**Names on those pages** that are over 18 letters, or say "controller":

| Page | Today | Proposed |
|---|---|---|
| Buttons, alt buttons | long range: quickswitch 1 | long range weapon |
| Buttons, alt buttons | close range: quickswitch 2 | close range weapon |
| Buttons, alt buttons | explosives: quickswitch 3 | explosive weapon |
| Buttons, alt buttons | special: quickswitch 4 | special weapon |
| Buttons | alt buttons modifier | hold for alt set |
| Alt buttons | use invulnerability, use rebreather, use environment suit, use power shield, use quad damage | the same without "use" |
| Binding presets | the controller's defaults | the gamepad's defaults |

## Five things, and the way to them

Presses of a key or button from the main menu as it first opens, until the cursor stands on the item; in brackets, the
pages opened, which on a touch screen are the taps. Counted by the shorter way round, on a Mac, with a gamepad that has
no gyro and no rumble.

| What | Today | Then |
|---|---|---|
| Graphics preset | 3 (1) Video | 3 (1) Video |
| Resolution | 6 (1) Video; with "apply" and "yes" 13 | 6 (1) Video; with both 11 |
| Upscaling | 14 (2) Video > renderer options | 5 (2) Video > advanced |
| Sound volume | 3 (1) Options | 3 (1) Options |
| Mouse speed | 7 (1) Options | 8 (2) Options > mouse and keys |
| Stick speed | 10 (2) Options > customize gamepad | 9 (2) Options > gamepad |
| Key bindings | 9 (2) Options > customize controls | 10 (3) Options > mouse and keys > key bindings |

The mouse speed and the key bindings are one press and one page further than today. That is the price of an Options
page with one subject instead of 17 rows; both are the first two rows of their page.

## Where each of today's items goes

"joined": the setting stands in two places today and in one then. A row of `AUDIT.md` that is not here stays as it is,
on the page it is on; the second table counts those.

| Page today | Item today | Key in `AUDIT.md` | Fate | Page | Name | Why, or what else changes |
|---|---|---|---|---|---|---|
| Multiplayer | customize controls | `s_multiplayer_menu/s_customize_options_action` | moved, renamed | Mouse and keys | chat and waves... | the name stood for two pages (question 5) |
| Options | effects volume | `s_options_menu/s_options_sfxvolume_slider` | kept | Options | effects volume |  |
| Options | OGG volume | `s_options_menu/s_options_oggvolume_slider` | renamed | Options | music volume | OGG is a file format, not a player's word |
| Options | OGG music | `s_options_menu/s_options_oggenable_box` | renamed | Options | music | the same |
| Options | OGG playback mode | `s_options_menu/s_options_oggshuffle_box` | renamed | Options | music order | the same |
| Options | mouse speed | `s_options_menu/s_options_sensitivity_slider` | moved | Mouse and keys | mouse speed |  |
| Options | always run | `s_options_menu/s_options_alwaysrun_box` | moved | Mouse and keys | always run |  |
| Options | invert mouse | `s_options_menu/s_options_invertmouse_box` | moved, renamed | Mouse and keys | invert look | one name with the gamepad's |
| Options | lookstrafe | `s_options_menu/s_options_lookstrafe_box` | moved | Mouse and keys | lookstrafe |  |
| Options | free look | `s_options_menu/s_options_freelook_box` | moved | Mouse and keys | free look |  |
| Options | crosshair | `s_options_menu/s_options_crosshair_box` | kept | Options | crosshair |  |
| Options | crosshair color | `s_options_menu/s_options_crosshair_color_box` | kept | Options | crosshair color |  |
| Options | customize gamepad | `s_options_menu/s_options_customize_joy_action` | renamed | Options | gamepad... | every item that opens a page ends in three dots |
| Options | customize controls | `s_options_menu/s_options_customize_options_action` | moved, renamed | Mouse and keys | key bindings... | the name stood for two pages |
| Options | presets & defaults | `s_options_menu/s_options_presets_action` | renamed | Options | binding presets... | "defaults" stood for three acts |
| Options | reset defaults | `s_options_menu/s_options_defaults_action` | renamed | Options | reset to defaults | asks twice: `stuff/yq2.cfg` also turns fullscreen off |
| Options | go to console | `s_options_menu/s_options_console_action` | kept | Options | go to console | last: a keyboard without the key needs it |
| Options | upscale textures | `s_options_menu/s_options_upscale_action` | joined | Video | texture files... | stood here and in "preset actions..." |
| Gamepad | look sensitivity (slider) | `s_joy_menu/s_joy_preset_slider` | renamed | Gamepad | look speed | one name with "mouse speed" |
| Gamepad | look sensitivity (list) | `s_joy_menu/s_joy_preset_box` | renamed | Gamepad | look speed | the same row, while the speeds are "custom" |
| Gamepad | show advanced | `s_joy_menu/s_joy_advanced_box` | left out | - | - | it hides five rows, against the rule; the cvar has no other reader |
| Gamepad | yaw speed | `s_joy_menu/s_joy_yawspeed_slider` | moved, renamed | Stick tuning | turn speed | always shown |
| Gamepad | pitch speed | `s_joy_menu/s_joy_pitchspeed_slider` | moved | Stick tuning | pitch speed | always shown |
| Gamepad | extra yaw speed | `s_joy_menu/s_joy_extra_yawspeed_slider` | moved, renamed | Stick tuning | extra turn speed | always shown |
| Gamepad | extra pitch speed | `s_joy_menu/s_joy_extra_pitchspeed_slider` | moved | Stick tuning | extra pitch speed | always shown |
| Gamepad | ramp time | `s_joy_menu/s_joy_ramp_time_slider` | moved | Stick tuning | ramp time | always shown |
| Gamepad | invert pitch | `s_joy_menu/s_joy_invertpitch_box` | renamed | Gamepad | invert look | one name with the mouse's |
| Gamepad | rumble intensity | `s_joy_menu/s_joy_haptic_slider` | renamed | Gamepad | rumble | greyed without a motor, today hidden |
| Gamepad | sticks config | `s_joy_menu/s_joy_stickcfg_action` | renamed | Gamepad | stick tuning... |  |
| Gamepad | gyro options | `s_joy_menu/s_joy_gyro_action` | renamed | Gamepad | gyro... | greyed without a gyro, today hidden |
| Gamepad | customize buttons | `s_joy_menu/s_joy_customize_buttons_action` | renamed | Gamepad | buttons... |  |
| Gamepad | custom. alt buttons | `s_joy_menu/s_joy_customize_alt_buttons_action` | renamed | Gamepad | alt buttons... |  |
| Gamepad | touch controls | `s_joy_menu/s_joy_touch_box` | moved | Touch screen | touch controls | nobody without a gamepad opens "gamepad" |
| Gamepad | touch size | `s_joy_menu/s_joy_touch_scale_slider` | moved | Touch screen | touch size |  |
| Gamepad | left-handed | `s_joy_menu/s_joy_touch_swap_box` | moved | Touch screen | left-handed |  |
| Sticks | layout | `s_sticks_config_menu/s_stk_layout_box` | moved, renamed | Gamepad | stick layout | the one choice of this page that every player has |
| Sticks | left stick | `s_sticks_config_menu/s_stk_title_text[0]` | kept | Stick tuning | left stick | a heading |
| Sticks | expo (left) | `s_sticks_config_menu/s_stk_expo_slider[0]` | kept | Stick tuning | expo |  |
| Sticks | snap to axis (left) | `s_sticks_config_menu/s_stk_deadzone_slider[0]` | kept | Stick tuning | snap to axis |  |
| Sticks | deadzone (left) | `s_sticks_config_menu/s_stk_deadzone_slider[1]` | kept | Stick tuning | deadzone |  |
| Sticks | right stick | `s_sticks_config_menu/s_stk_title_text[1]` | kept | Stick tuning | right stick | a heading |
| Sticks | expo (right) | `s_sticks_config_menu/s_stk_expo_slider[1]` | kept | Stick tuning | expo |  |
| Sticks | snap to axis (right) | `s_sticks_config_menu/s_stk_deadzone_slider[2]` | kept | Stick tuning | snap to axis |  |
| Sticks | deadzone (right) | `s_sticks_config_menu/s_stk_deadzone_slider[3]` | kept | Stick tuning | deadzone |  |
| Sticks | both sticks | `s_sticks_config_menu/s_stk_title_text[2]` | kept | Stick tuning | both sticks | a heading |
| Sticks | outer thresh | `s_sticks_config_menu/s_stk_threshold_slider` | renamed | Stick tuning | outer threshold | no cut words |
| Gyro | gyro mode | `s_gyro_menu/s_gyro_mode_box` | kept | Gyro | gyro mode |  |
| Gyro | gyro space | `s_gyro_menu/s_gyro_space_box` | kept | Gyro | gyro space |  |
| Gyro | local roll | `s_gyro_menu/s_gyro_local_roll_box` | kept | Gyro | local roll | greyed out of local space, today hidden |
| Gyro | yaw sensitivity | `s_gyro_menu/s_gyro_yawsensitivity_slider` | renamed | Gyro | turn speed | one name with the sticks' |
| Gyro | pitch sensitivity | `s_gyro_menu/s_gyro_pitchsensitivity_slider` | renamed | Gyro | pitch speed | one name with the sticks' |
| Gyro | tightening | `s_gyro_menu/s_gyro_tightening_slider` | kept | Gyro | tightening |  |
| Gyro | smoothing | `s_gyro_menu/s_gyro_smoothing_slider` | kept | Gyro | smoothing |  |
| Gyro | acceleration | `s_gyro_menu/s_gyro_acceleration_box` | kept | Gyro | acceleration |  |
| Gyro | multiplier | `s_gyro_menu/s_gyro_accel_mult_slider` | kept | Gyro | multiplier | greyed with acceleration off, today hidden |
| Gyro | lower thresh | `s_gyro_menu/s_gyro_accel_lower_thresh_slider` | renamed | Gyro | lower threshold | the same |
| Gyro | upper thresh | `s_gyro_menu/s_gyro_accel_upper_thresh_slider` | renamed | Gyro | upper threshold | the same |
| Gyro | place the gamepad on a flat, | `s_gyro_menu/s_calibrating_text[0]` | kept | Gyro | place the gamepad on a flat, | text |
| Gyro | stable surface to... | `s_gyro_menu/s_calibrating_text[1]` | kept | Gyro | stable surface to... | text |
| Gyro | calibrate | `s_gyro_menu/s_calibrate_gyro` | kept | Gyro | calibrate |  |
| Upscale textures | factor | `s_upscale_menu/s_upscale_factor_list` | renamed | Texture files | copy size | "factor" of what? |
| Upscale textures | write again | `s_upscale_menu/s_upscale_force_box` | kept | Texture files | write again |  |
| Upscale textures | scale2x | `s_upscale_menu/s_upscale_scale2x_action` | kept | Texture files | scale2x |  |
| Upscale textures | MetalFX spatial | `s_upscale_menu/s_upscale_metalfx_action` | kept | Texture files | MetalFX spatial |  |
| Upscale textures | VideoToolbox ML | `s_upscale_menu/s_upscale_vt_action` | kept | Texture files | VideoToolbox ML |  |
| Video | graphics preset | `s_opengl_menu/s_gfx_list` | kept | Video | graphics preset | first: what most players want |
| Video | preset actions... | `s_opengl_menu/s_gfx_action` | left out | - | - | its page is dissolved into Video, Advanced and Texture files |
| Video | renderer | `s_opengl_menu/s_renderer_list` | left out | - | - | one renderer is left (step 4 of the card) |
| Video | video mode | `s_opengl_menu/s_mode_list` | renamed | Video | resolution |  |
| Video | brightness | `s_opengl_menu/s_brightness_slider` | kept | Video | brightness |  |
| Video | field of view | `s_opengl_menu/s_fov_slider` | kept | Video | field of view |  |
| Video | ui scale | `s_opengl_menu/s_uiscale_list` | renamed | Video | interface size |  |
| Video | fullscreen | `s_opengl_menu/s_fs_box` | kept | Video | fullscreen |  |
| Video | display (iOS only, greyed) | `s_opengl_menu/s_display_list` | left out | - | - | no setting on any machine: iOS alone shows it, with one value and no cvar |
| Video | vertical sync | `s_opengl_menu/s_vsync_list` | kept | Video | vertical sync |  |
| Video | aniso filtering | `s_opengl_menu/s_af_list` | moved, renamed | Advanced | anisotropy | a preset sets it |
| Video | multisampling | `s_opengl_menu/s_msaa_list` | left out | - | - | Metal has none (question 1) |
| Video | texture filter | `s_opengl_menu/s_filter_list` | moved | Advanced | texture filter |  |
| Video | renderer options... | `s_opengl_menu/s_ropts_action` | renamed | Video | advanced... | no player thinks of a "renderer" |
| Video | ray tracing... | `s_opengl_menu/s_rt_action` | kept | Video | ray tracing... |  |
| Video | presentation | `s_opengl_menu/s_pres_list` | moved, renamed | Ray tracing | picture style | it decides the switches below it |
| Video | performance display | `s_opengl_menu/s_perf_list` | renamed | Video | performance info | 19 letters do not fit 320 units |
| Video | reset to default | `s_opengl_menu/s_defaults_action` | left out | - | - | it resets nothing: it reads the page again from the settings in force |
| Video | apply | `s_opengl_menu/s_apply_action` | kept | Video | apply | right under the two items that wait for it |
| Preset actions | restore my settings | `s_gfx_menu/s_gfx_restore` | moved, renamed | Video | undo the preset | under the preset that it undoes |
| Preset actions | fit to this Mac | `s_gfx_menu/s_gfx_fit` | moved, renamed | Advanced | fit 3D resolution | says "this Mac" on a phone; stands under what it sets |
| Preset actions | measure this device | `s_gfx_menu/s_gfx_speed` | moved, renamed | Video | measure speed | under the preset that it is for |
| Preset actions | upscale textures... | `s_gfx_menu/s_gfx_upscale` | joined | Video | texture files... | stood here and on Options |
| Preset actions | re-release pak0.pak | `s_gfx_menu/s_gfx_pak` | moved, renamed | Texture files | re-release pak0 |  |
| Preset actions | import MD5 models | `s_gfx_menu/s_gfx_import` | moved, renamed | Texture files | import models |  |
| Renderer options | color intensity | `s_ropts_menu/s_intensity_slider` | kept | Advanced | color intensity |  |
| Renderer options | overbrights | `s_ropts_menu/s_overbrightbits_slider` | kept | Advanced | overbrights |  |
| Renderer options | min. light level | `s_ropts_menu/s_minlight_slider` | renamed | Advanced | minimum light |  |
| Renderer options | color light | `s_ropts_menu/s_colorlight_list` | left out | - | - | OpenGL 3.2 alone reads it (step 4) |
| Renderer options | MetalFX scaler | `s_ropts_menu/s_mfx_scaler_list` | renamed | Advanced | upscaler | had three names |
| Renderer options | MetalFX scale | `s_ropts_menu/s_mfx_scale_list` | renamed | Advanced | 3D resolution | had three names |
| Renderer options | drawn at ..., shown at ... | `s_ropts_menu/s_size_line` | kept | Advanced | (drawn at ..., shown at ...) | a line to read |
| Renderer options | frame generation | `s_ropts_menu/s_mfx_interp_list` | kept | Advanced | frame generation | greyed until it is built (question 1) |
| Renderer options | denoiser | `s_ropts_menu/s_denoiser_list` | moved | Ray tracing | denoiser | it cleans the traced light only |
| Renderer options | water reflections | `s_ropts_menu/s_rtw_hits_list` | moved, renamed | Ray tracing: tuning | reflection source | had the name of another setting |
| Renderer options | AO trace size | `s_ropts_menu/s_ao_scale_list` | joined | Ray tracing: tuning | AO size | stood twice |
| Renderer options | AO rays | `s_ropts_menu/s_ao_rays_list` | joined | Ray tracing: tuning | AO rays | stood twice |
| Renderer options | colour space | `s_ropts_menu/s_colorspace_list` | renamed | Advanced | color space | one spelling |
| Renderer options | HDR | `s_ropts_menu/s_hdr_list` | moved | Video | HDR |  |
| Renderer options | HDR peak | `s_ropts_menu/s_hdr_peak_slider` | kept | Advanced | HDR peak |  |
| Ray tracing | shadows | `s_rt_menu/rt_controls:shadows` | kept | Ray tracing | shadows |  |
| Ray tracing | sun | `s_rt_menu/rt_controls:sun` | kept | Ray tracing | sun |  |
| Ray tracing | ambient occlusion | `s_rt_menu/rt_controls:ambient occlusion` | kept | Ray tracing | ambient occlusion |  |
| Ray tracing | water reflections | `s_rt_menu/rt_controls:water reflections` | kept | Ray tracing | water reflections |  |
| Ray tracing | gun shadow | `s_rt_menu/rt_controls:gun shadow` | kept | Ray tracing | gun shadow |  |
| Ray tracing | sun floor | `s_rt_menu/rt_controls:sun floor` | moved | Ray tracing: tuning | sun floor |  |
| Ray tracing | sun scale | `s_rt_menu/rt_controls:sun scale` | moved | Ray tracing: tuning | sun scale |  |
| Ray tracing | AO range | `s_rt_menu/rt_controls:AO range` | moved | Ray tracing: tuning | AO range |  |
| Ray tracing | AO minimum | `s_rt_menu/rt_controls:AO minimum` | moved | Ray tracing: tuning | AO minimum |  |
| Ray tracing | AO scale | `s_rt_menu/rt_controls:AO scale` | moved, renamed | Ray tracing: tuning | AO size | the one row that stays of two |
| Ray tracing | water reflect | `s_rt_menu/rt_controls:water reflect` | moved, renamed | Ray tracing: tuning | reflection amount |  |
| Ray tracing | water ripple | `s_rt_menu/rt_controls:water ripple` | moved | Ray tracing: tuning | water ripple |  |
| Ray tracing | reset to defaults | `s_rt_menu/s_rt_defaults_action` | renamed | Ray tracing | reset ray tracing | says what it resets |
| Ray tracing | tuning... | `s_rt_menu/s_rt_tune_action` | kept | Ray tracing | tuning... |  |
| Ray tracing | optimizer... | `s_rt_menu/s_rt_opt_action` | moved | Test tools | optimizer... | it turns HDR and the upscaler too |
| Tuning | sun elevation | `s_tune_menu/rt_tune:sun elevation` | renamed | Ray tracing: tuning | sun height |  |
| Tuning | sun azimuth | `s_tune_menu/rt_tune:sun azimuth` | renamed | Ray tracing: tuning | sun direction |  |
| Tuning | AO rays | `s_tune_menu/rt_tune:AO rays` | kept | Ray tracing: tuning | AO rays | the one row that stays of two |
| Tuning | water hits | `s_tune_menu/rt_tune:water hits` | joined | Ray tracing: tuning | reflection source | stood twice |
| Tuning | accumulate | `s_tune_menu/rt_tune:accumulate` | kept | Ray tracing: tuning | accumulate |  |
| Tuning | flat light | `s_tune_menu/rt_tune:flat light` | moved | Test tools | flat light | for developers, not saved |
| Tuning | scaler | `s_tune_menu/rt_tune:scaler` | joined | Advanced | upscaler | stood twice |
| Tuning | debug view | `s_tune_menu/rt_tune:debug view` | moved | Test tools | debug view | for developers, not saved |
| Tuning | presentation | `s_tune_menu/rt_tune:presentation` | joined | Ray tracing | picture style | stood twice |
| Tuning | HDR | `s_tune_menu/rt_tune:HDR` | joined | Video | HDR | stood twice |
| Tuning | HDR peak | `s_tune_menu/rt_tune:HDR peak` | joined | Advanced | HDR peak | stood twice |
| Tuning | MetalFX scale | `s_tune_menu/rt_tune:MetalFX scale` | joined | Advanced | 3D resolution | stood twice |
| Tuning | (A/B flip) | `s_tune_menu/s_tune_ab` | moved, renamed | Test tools | showing A / showing B | says the side in view |
| Tuning | B: stock | `s_tune_menu/s_tune_stock` | moved, renamed | Test tools | B is stock |  |
| Tuning | preset name | `s_tune_menu/s_tune_name` | moved, renamed | Test tools | set name | "preset" stood for three things |
| Tuning | save preset | `s_tune_menu/s_tune_save` | moved, renamed | Test tools | save set | the same |
| Tuning | load preset | `s_tune_menu/s_tune_load` | moved, renamed | Test tools | load set | the same |
| Tuning | preset as B | `s_tune_menu/s_tune_asb` | moved, renamed | Test tools | set as B | the same |
| Optimizer | resolution | `s_opt_menu/opt_labels:resolution` | renamed | Optimizer | 3D resolution | it is the size of the 3D view, not the screen's |
| Optimizer | ray tracing | `s_opt_menu/opt_labels:ray tracing` | kept | Optimizer | ray tracing |  |
| Optimizer | HDR | `s_opt_menu/opt_labels:HDR` | kept | Optimizer | HDR |  |
| Optimizer | AI upscaling | `s_opt_menu/opt_labels:AI upscaling` | renamed | Optimizer | upscaler |  |
| Optimizer | denoising | `s_opt_menu/opt_labels:denoising` | renamed | Optimizer | denoised upscaler | it is `r_metalfx 3`, not the item "denoiser" |
| Optimizer | presentation | `s_opt_menu/opt_labels:presentation` | renamed | Optimizer | picture style |  |
| Optimizer | target | `s_opt_menu/s_opt_target` | kept | Optimizer | target |  |
| Optimizer | preset name | `s_opt_menu/s_opt_name` | renamed | Optimizer | set name |  |
| Optimizer | run | `s_opt_menu/s_opt_run` | kept | Optimizer | run |  |
| Optimizer | cancel | `s_opt_menu/s_opt_cancel` | kept | Optimizer | cancel | the menu's one way to end a run typed at the console |
| Optimizer | review | `s_opt_menu/s_opt_review` | renamed | Optimizer | see the result |  |
| Optimizer | flip A and B | `s_opt_menu/s_opt_flip` | joined | Optimizer result | flip before / after | the result page has the same item |
| Optimizer | save result | `s_opt_menu/s_opt_save` | renamed | Optimizer | save the result |  |
| Optimizer | accept | `s_opt_menu/s_opt_accept` | joined | Optimizer result | keep the result | two names for one act |

Four rows are new: "mouse and keys...", "touch screen...", "test tools..." and the heading "speed" of Stick tuning.

The rows that stay on their page. Their pages get a title, and the names above.

| Page today | Key in `AUDIT.md` | Rows |
|---|---|---|
| Main | `s_main` | 7 |
| Game | `s_game_menu` | 9 |
| Load game | `s_loadgame_menu` | 2 |
| Save game | `s_savegame_menu` | 2 |
| Mods | `s_mods_menu` | 2 |
| Multiplayer | `s_multiplayer_menu` | 3 |
| Join server | `s_joinserver_menu` | 4 |
| Address book | `s_addressbook_menu` | 1 |
| Start server | `s_startserver_menu` | 9 |
| Deathmatch flags | `s_dmoptions_menu` | 19 |
| Player setup | `s_player_config_menu` | 11 |
| Download options | `s_downloadoptions_menu` | 6 |
| Upscale confirm | `s_upscale_confirm_menu` | 2 |
| Binding presets | `s_keypresets_menu` | 2 |
| Preset confirm | `s_keypreset_confirm_menu` | 4 |
| Upscale progress | `s_upscale_progress_menu` | 1 |
| Video question | `s_ask_menu` | 2 |
| Optimizer result | `s_optres_menu` | 4 |
| Customize controls | `s_keys_menu` | 24 |
| Multiplayer controls | `s_multiplayer_keys_menu` | 7 |
| Gamepad buttons | `s_controller_buttons_menu` | 20 |
| Gamepad alt buttons | `s_controller_alt_buttons_menu` | 20 |

152 rows in the first table and 161 in the second are the 313 of `AUDIT.md`.

| Fate | Rows |
|---|---|
| kept, in the first table | 52 |
| renamed | 38 |
| moved | 21 |
| moved and renamed | 22 |
| joined | 12 |
| left out | 7 |
| on pages that keep their rows | 161 |

Settings that the presets write and no item shows, `r_md5` and `r_retexturing`, stay so: "undo the preset" brings the
player's values back.

## The slices

They come after step 4 of the card, which takes the renderer list, "color light", "multisampling" and the rules of the
old renderers away. Each leaves every setting reachable. Line counts are estimates, tests and documents included. Every
slice updates its rows of `AUDIT.md` (`tests/check-menu-audit.sh`), the menu paths named in `doc/030_configuration.md`
and `doc/040_cvarlist.md`, and passes `tests/check-video-menu.sh` and `make test`.

| # | What | Lines | Its tests |
|---|---|---|---|
| 1 | Titles in text; the rules of width and height as a test over every page; the 34 long help lines and the long values cut | 600 | `menukey_test.c`: every page that `M_Init` registers and those of the video menu, at 320x240 and at the sizes the file has for phones, tablets and a Mac: names, values, help lines and rows inside the screen, the title clear of the rows. It must fail on today's "performance display" |
| 2 | Options, Mouse and keys, Touch screen; "reset to defaults" asks twice | 650 | each item writes the cvar it wrote; the first press of the reset runs nothing, and the cursor moved away takes the question back; no touch screen: three greyed rows with a reason |
| 3 | Gamepad, Stick tuning, Gyro; nothing hidden | 700 | the same rows with and without rumble, gyro, local space and acceleration; a greyed row writes nothing; an old `joy_advanced` in a configuration changes nothing; the layout list keeps its flick entries |
| 4 | Texture files: the upscaler's page takes the import of the models; one door, from Video | 450 | the page opens from Video alone; the text of the model's download is clear of the rows; the path field takes a tap and a key |
| 5 | Video: "measure speed" and "undo the preset" under the preset, "apply" under the screen; the page "preset actions..." goes, and "fit 3D resolution" stands on Renderer options until slice 6 | 750 | the tests of `test_gfx_saved.c` on the new page; the end of a measurement opens Video on its item; the two warnings are taken back when the cursor leaves; "apply" is greyed with nothing to apply |
| 6 | Advanced in place of Renderer options; Ray tracing and its tuning, each setting once | 800 | a new rule of `check-menu-audit.sh`: no cvar in two rows, with a short list of exceptions, each with its reason (the two numbers of `r_rt_sun_angles`, `joy_pitchspeed` with its sign, `skin`, `dmflags`, the presets, the optimizer) |
| 7 | Test tools and the optimizer; the two joined items | 550 | "keep the result" does all that "accept" did, and the way back is as before; a run typed at the console can still be cancelled from the menu |
| 8 | The words: "presentation", "preset" and "MetalFX scaler" in reasons, the result page and the manual | 450 | a list of retired names that no text of the menus holds; `test_vidrules.c` for the reasons |

Two things to know before slices 6 and 7:

- `rt_tune` in `vidrules.c` is not only the rows of a page. It is also the list of what a saved set holds and what the
  A/B side compares. A row that leaves the page has to stay in the list, so the table needs a mark for "not shown
  here", and `check-menu-audit.sh`, which reads the rows from the table, has to know it.
- Leaving the result page puts the B side back (`OptResClose`), and "save the result" reads the B side (`OptResult`).
  Slice 7 has to trace what "see the result" and "save the result" find after "go back" before "accept" goes.

## Questions for the owner

1. **Two settings that Metal cannot use now.** Multisampling belongs to the old renderers; frame generation is planned
   for Metal and refused today. The rule is "greyed, never hidden". *My answer:* multisampling goes, because no setting
   is left to grey; frame generation stays, greyed, because it is coming.
2. **Test tools in every build?** The debug view, the A/B side and the optimizer would be seen by every player who opens
   Advanced. *My answer:* yes, as the last row of the last page. Hiding them would break the rule, and you use them on
   devices.
3. **The word for `r_presentation`.** Stock, Enhanced, Retro and Ray traced are a "presentation" today. *My answer:*
   "picture style". The cvar keeps its name.
4. **Titles in plain text.** Options and Video have title pictures in the game's data; the new pages have none.
   *My answer:* one line of the menu's own letters. New art would look foreign beside the old, or have to be drawn.
5. **The chat and wave keys leave Multiplayer.** "customize controls" there opens the seven keys for chat, score and
   waves. *My answer:* they go to Mouse and keys, so that every key is in one place, and Multiplayer has three rows.

## What this does not show

The pages are drawn by a script from the names and values above, which refused any that was too long; they are not
pictures of the game, and no slice has been built. The size of a row under a finger is as today: this makes the pages
shorter, not the rows taller. Whether players find things sooner was not tested with anyone.
