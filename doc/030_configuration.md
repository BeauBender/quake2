# Configuration Guide

Portmanbeau Quake II provides a lot of configuration options. This guides
shows how to configure Portmanbeau Quake II to match you needs. This guide
is for advanced users, if you just want to play you're likely happy
with the defaults and the options that can be set through the menu.


## The Renderer

Portmanbeau Quake II draws with Metal, on a Mac, iPhone, iPad, Apple TV
and Apple Vision Pro. It can add upscaling and ray tracing. If the display
looks too bright or too dark, adjust it through the menu or through the
*vid_gamma* cvar. When Metal cannot start, the game ends with a message
that says why, in the terminal and, where the game was opened as an app,
in a box. The settings and the savegames stay as they were.

### Ray tracing with the Metal renderer

On a Mac or an Apple device whose GPU traces rays, the Metal renderer
can add ray-traced effects, all off by default so
the stock look is kept. "ray tracing..." of the video menu is the one
choice: "off" is the light of 1997; "effects" adds shadows of the dynamic
lights, sun, darker corners and water that mirrors the room; "all light"
traces the light in place of the light maps. "Retro", the step before "off", traces nothing:
it is the look of a 3dfx card (see "The look of a 3dfx card" below), and runs on
every device. "off" and "effects" show in the
next frame, with no `vid_restart`, unless "all light" or "Retro" is what runs. "all light" and "Retro"
restart the renderer when you leave the page, the way back from them does so too,
and the line of the row says so. On a device that traces no rays you can choose "Retro" and "off";
the others are marked "(n/a)". The name of the row opens the page "Ray tracing", with a
switch for each effect ("shadows", "sun", "ambient occlusion", "water
reflections", "gun shadow"), the "denoiser", "AO rays", "AO size", "reflection
source" and "accumulate". With only some of them on, the row says "some
effects"; step past it to "off", "effects" or "all light", and "some
effects" stays in the list until you quit, after a graphics preset too, and
brings your own switches back. "all light" and "Retro" keep them too. "amounts..." opens the page
"Ray tracing: amounts" with eight sliders: "sun height", "sun direction",
"sun floor", "sun scale", "AO range", "AO minimum", "reflection amount" and
"water ripple". The debug views, the comparison of two sets of values and
the optimizer are on "Video: advanced" (below). "reset ray tracing" asks first, then puts every row of both
pages back to its default. The 3D view beside the rows is not dimmed, so
the effect can be judged while it is changed (see "The picture beside the
rows" below). Every value is saved with the configuration. The row is
greyed, and shut, under another renderer (a library of your own). On a device without ray
tracing it is greyed too, but its page can be looked at. Under "all light" the switches that
it decides are greyed, and so is a row while its effect is off, each with its reason on
the status bar. The cvars are described in `040_cvarlist.md`, under
`r_rt_`.


### The video page

The video page has the graphics preset first, then a row for each of the four
big features, then what you may set at any time:

* "graphics preset", "go back to" and "measure speed" (see below).
* "ray tracing...", "HDR...", "MetalFX..." and "fine textures..." say whether
  the feature is on. Left and Right switch it on the page; Enter opens its own
  page, with the details. On an iPhone, an iPad and a Vision Pro a tap (or a
  pinch) on the value switches it, and one on the name opens the page.
* "brightness", "field of view" and "interface size", the size of the menu,
  the console, the score and the crosshair.
* "resolution", "fullscreen", "apply" and "vertical sync", on a Mac only.
* "advanced...", the page "Video: advanced": "performance info", "color
  intensity", "overbrights", "minimum light" and "color light"; the test
  displays "debug view" and "flat light"; the rows that compare and save sets
  of ray tracing values; and "optimizer...". See "Compare and save sets of
  values" and "The optimizer" below.

The page "HDR" has "HDR peak" and "color space". An Apple TV and a Vision Pro
have no "HDR...": there "color space" is on "Video: advanced". The page
"MetalFX" has the "scaler", the "3D resolution" (the size that the 3D view is
drawn at, of the size shown), a line with both sizes in pixels, and "fit 3D
resolution" (see below). "MetalFX..." turned on picks the best scaler that the
GPU has. What your device or display lacks is grey, and its line says why.

A star before a value says that the graphics preset chose it. After a change
by hand that row has no star, and the others keep theirs.

### Another resolution or fullscreen

A Mac's video page has the rows "resolution", "fullscreen", "apply" and
"vertical sync". An iPhone, an iPad, an Apple TV and a Vision
Pro have one screen at its own size, and none of them.

The resolution and fullscreen can leave you without a
picture, so the page changes them only at "apply", which restarts the renderer and then asks whether to keep
what you see. "yes, keep it" keeps it. "no, go back", Escape, or no answer
for 15 seconds brings back the resolution and fullscreen that ran
before, with one more restart. If the renderer cannot start again, the game
ends with a message that says why. Until you say yes `config.cfg` holds
the old ones, so a game that ends meanwhile starts with them. A resolution or
fullscreen that the renderer does not take is
undone without a question, and a message names it. "apply" writes only the
items you changed, and with none changed it restarts nothing, unless a
graphics preset that you applied needs it (see below). "fullscreen window"
has the size of the desktop, so it sets the resolution to that too (`r_mode -2`), and that
stays if you later go back to a window. A value set in the console, by a
configuration file or by a server is not asked about.

### The picture beside the rows

On the Video page and the pages behind it the rows
stand on a black panel, and the rest of the window shows the game's view,
not dimmed, with the settings as they are now. It is a still picture: a
moment after a change it is drawn anew, and a menu that you leave alone
draws nothing. It shows neither motion nor speed. On a Mac and on an iPad
held sideways the panel is at the left, on a phone held sideways between the
touch buttons, and on a device held upright at the top. In a window less
than 640 units of the interface size wide, or where the touch buttons leave
no room, the page looks as it did before: over the whole window. The game's
view behind it is dimmed then, but not behind "Ray tracing", "Ray tracing:
amounts" and "Optimizer". Behind "Optimizer result" it is not dimmed while a
game runs and a finished result waits for your choice.

A line under the picture says what it shows:

* "as set now": the settings that are in force.
* "Enter shows Quality": you chose a preset, and the rows show it already,
  the picture not yet. Enter on the row of the preset (A on a gamepad)
  applies it, and the page stays. With a finger "tap here for Quality", on a
  Vision Pro "pinch here for Quality": anywhere on the picture. With the
  cursor on another row it says "not Quality yet; Enter on its row". Leaving
  the page applies the preset too, as before.
* "Enter ends the run for Quality": the same, but the renderer starts again
  for it, which ends the run that makes textures.
* "as set now; the rest on leaving": a setting such as "brightness" waits
  until you leave the page.
* "start a game to see it here": no game runs, and it is black there.

### Compare and save sets of values

"Video: advanced" compares your settings, side A, with a second set, side B,
which is every ray tracing value at its default until you choose another. No
setting is written while B is on.

* "showing A" flips to the other side, and then says "showing B", or the name
  of the set that is B. The picture beside the rows follows.
* "B is the default" makes B the defaults again.
* "set name" is the name that the next three rows use: letters, digits, `_`
  and `-`.
* "save set" writes your values under that name, "load set" makes the set your
  own values, and "set as B" compares with it.

"debug view" shows one effect alone, and "flat light" is grey in place of the
light maps. A set holds the rows of "Ray tracing" but for the denoiser, those
of its amounts, "HDR" and "HDR peak", the "scaler" and the "3D resolution".

### The optimizer

Video > advanced... > optimizer... looks for the settings that hold a frame
rate. Rank what matters to you ("3D resolution", "ray tracing", "HDR",
"scaler", "denoised scaler", "all light"), set a "target", and "run" plays a
benchmark that ends the current game (the `optimize` command in
`050_commands.md`); besides its trials it plays the demo once more, as long as
one trial, to time your settings as they are, and the row says so before the
start. "set name" is the name that the result is saved under. While it runs, a
line at the top left says which trial is playing and the most there will be;
Esc opens the page "Optimizer result" over the main menu (for a run started
from the menu; a run typed at the console shows only the main menu), where
"cancel the run" stops it and changes nothing, as "cancel" on the page
"Optimizer" does.

When the run ends, "Optimizer result" opens by itself. It shows the target and
whether it was met, the frame time and rate of your settings, timed before the
first trial ("before"), and of the result, and each setting the result
changes, with its menu name, your value and the result's, or "nothing to
change". When your settings already meet the target it says that no change is
recommended, and its cursor starts on "go back"; "keep the result" is still
there, for a result that also meets it with more of what you ranked.

* "keep the result" makes it yours with one press: it writes the settings that
  the result changes and leaves the others as they are. To undo it, load the
  set `before-optimize`: "set name" and "load set" on "Video: advanced".
* "flip before / after" shows your settings or the result, and the page says
  which is in use.
* "go back", Esc, or leaving the page any other way puts everything back as it
  was before the run, and a quit keeps nothing either.

Nothing is lost by going back: "see the result" on the page "Optimizer" opens
the last result again, and it can be kept there until the game quits, also when
the run was typed at the console, or when you kept it and undid it. "save the
result" writes it as a set under "set name" and changes none of your settings.
A run that failed or was cancelled opens the same page with the reason, and
your settings as they were; a failed run that had timed trials names the set
its closest result was saved as.

A setting that "ray tracing..." decides by itself is not tried, and your own
value of it stays; the console's report says "set by the presentation". Under
"all light" that is every ray-traced effect, the gun shadow too unless
`r_rt_direct_models` is `0`, and, where the view is drawn smaller than the
window, the scaler: "scaler" and "denoised scaler" are then tried at full size
only, and on a device without the temporal scaler at no size, for "all light"
then runs no scaler. With `r_rt_denoiser 2` on a device that has the denoised
scaler, that scaler runs while a ray-traced effect is on, so "denoised scaler"
is not tried, and "scaler" only once the search has turned every effect off;
the report then says "set by the denoiser". A setting that would draw nothing
is not tried either, and your own value of it stays: the sun on a map with too
little sky, and the gun shadow once the search has turned every ray-traced
effect off. The rays and the size of the ambient occlusion, and the hits of the
water reflections, are yours again once the search has turned that effect off.

### Graphics presets

The first item of the video page, "graphics preset", sets several of the
Metal renderer's settings together. Each preset aims at a frame rate, with
the best look that is expected to hold it on your GPU and at the size of
your screen or window:

* **Performance**: 120 frames a second.
* **Balanced**: 60 frames a second.
* **Quality**: at least 30 frames a second.

So the same preset can have all light traced in a small window, the effects
on a large screen, and no ray tracing on a slower GPU, and two presets can be
the same look; the item's line then names the other one ("30 fps, as Balanced"). The
rate is an estimate, not a promise: only the Apple M6, the Apple M1 Max, the M4
of an iPad Pro and the A17 Pro of an iPhone 15 Pro Max have
been measured (HDR only on the M6), and for every other GPU, a plain M1,
an M1 Pro or the M4 of a Mac too, the speed is a guess, meant to be cautious, until you
measure your own device (below). The line says which of the two it is
("speed guessed" or "speed measured"). The iPhone 15 Pro Max slows down as
it gets warm. On a device with an A17 Pro the presets go by the speed that it has
then, and "measure speed" can only lower it. A speed that an older version measured
no longer counts, since it was too high on a small screen: measure the device
again. The M1 Max comes with 24 or with 32 GPU cores, and it was not recorded
which one was measured. An iPad Air with M4 has the same GPU name as the iPad
Pro, but one GPU core fewer. It was not timed, and its line says "speed measured"
all the same. When a preset is slower on your Mac or iPad than it says, choose
"measure speed" (below): it gives your own device's number. The list of the
looks is in [the cvar list](040_cvarlist.md), at `vid_preset_saved`.

A preset keeps the look it had when you chose it. When the window or the
display has changed since, so that another look would fit, the item's line
says so, "aims at 30 fps; Enter fits it again": one press of Enter, or a tap
on the row's name (a pinch on a Vision Pro), picks it again for the size that
you have now. A resolution that you change in the same "apply" counts from the
next time you pick the preset. A preset picked in an older version may read Custom, or as
another preset: pick it again. While the renderer runs at a size that a
server set (the resolution, fullscreen or another cvar that decides it), a
preset is fitted as for a screen of 5120x2880, or for the frame if that has
more pixels; the preset in force keeps its look, also when you pick it again
for HDR (below).

Quality also turns HDR on (`r_hdr 1`) where the display can show it: where
the row "HDR..." can be used. Balanced and
Performance turn HDR off. On a display that cannot show it, or while the
game does not know yet whether it can, Quality leaves HDR off and is
Quality all the same, and it stays Quality when the window moves to another
display. When HDR could be on by now, the item's line says "Enter fits it
again", at any size of the frame; so it does after an update from a version
whose Quality had HDR off. Nothing turns it on by itself. If you turn HDR on
under Balanced or Performance, the item reads Custom. If you turn HDR off
after Quality turned it on, the item reads Custom, and its line "Quality but
for: HDR". Where Quality is another preset's look with HDR, its line says so
("30 fps, Balanced+HDR"). Only the preset that you applied last is named:
settings changed by hand are Custom, also where another preset has the same.

Stepping through the presets writes nothing, and the rows "ray tracing...",
"HDR...", "MetalFX..." and "fine textures..." show at once what the preset
sets, each with its star. The preset
shown is written as you leave the page, or as you open another page from it.
To leave your settings as they are, step back to where the row was, or press
"go back to", which reads "my own settings" while a preset waits. A row of
the page that you move after you picked the preset, "HDR..." say, keeps
your value: the rest of the preset is in force, and the preset's item then
reads Custom, unless what you chose is what the preset draws. So it does
after you change a setting of the preset on one of the pages behind.

A preset sets the ray tracing switches too: "shadows", "sun", "ambient
occlusion" and "water reflections" are on where the row "ray tracing..." says "effects" and
off where it says "off", and "gun shadow" is off in all of them. So Performance turns off a
shadow that you had on. The effects are switches, so a step between two
presets restarts the renderer only to or from "all light".

When you change a setting of the preset by hand, the item reads Custom and
its line names the change: "Quality but for: HDR", or "Quality but for 3
settings". "go back to", under it, then has the preset's name beside
it and chooses that preset again. With a preset in force it says "my own
settings", which are the values from before the first preset. "All light"
decides the four effects by itself, so a switch of them that you move
under it changes neither the picture nor the preset.

The renderer then restarts by itself, once and only when it is needed, and
the game goes on: for a value marked "restart" in the table that changed,
or that was written (in the console, by a server) since the renderer
started, so that the renderer may still run another one, or for another
item that you changed and that needs one. The other values show in the
next frames. If the renderer does not start with the preset, the game
ends with a message that says why, and the preset stays in `config.cfg`.

With another resolution or fullscreen chosen too, "apply" writes
them all in one restart; it asks about those two alone, and "no, go
back" keeps the preset. "apply" with a preset also restarts for an
`r_mode` that you typed in the console since the renderer started. A new
custom size (`r_customwidth`, `r_customheight`), `vid_renderer` or
`vid_fullscreen` typed in the console may not be noticed: type
`vid_restart`.

A command from a server that closes the page but
not the connection drops a preset that is not written yet. The item reads
Custom while any of the preset's values differs, and a preset is never
chosen for you: until you choose one, nothing is written.

`r_md5` and `r_retexturing` draw the re-release's models and the
upscaled textures where their files are there, and the stock ones
where they are not; every preset has them on. On a device without ray
tracing every preset has "ray tracing..." off (`r_presentation 0`). Without the
MetalFX temporal scaler none has "all light", and a view with the effects below the
full size uses the spatial scaler (`r_metalfx 1`). The item's line says
what the device lacks; nothing is greyed for speed. Under another renderer
the item is greyed with its reason.

Before the first preset is written, your own values of these settings
are kept in `vid_preset_saved`. "go back to: my own
settings" writes them back (and a `vid_restart` if one is needed)
and empties the save, so the next preset keeps your values again. A
value a server had written is not yours and is not kept; your own from
before that is. Where that one is not known any more the setting stays at
the preset's value, also when that is every one of them: "go back to" then
says that none of yours was kept, and only empties the save. A preset
chosen while "measure speed" runs is in force when that ends, and your own
values are kept as at any other time. A setting that you change while it runs, in a menu,
in the console or with a key (`inc`, `dec`, `toggle`, `sizeup`, `sizedown`), is kept too: it
counts from the value that comes back when the measurement ends (your own, or a server's that
was in force), and is in force and saved from then on. While the preset you
applied last is in force, "apply" also takes back a value of it that a
server wrote over with the same number, so that it is saved; where you
had set another number before the server did, it does not. An iPhone, an
iPad, an Apple TV and a Vision Pro have no "apply": there you take such a
value back by leaving the video menu, which does not restart the renderer
for it.

"fit 3D resolution" on the page "MetalFX", with a preset in force, runs the settings optimizer (below) on the
view's size alone (it is greyed under a preset whose view is drawn at full
size: there is no other size to time): its run takes `resolution` in place of `optimize_rank`,
and your own rank there stays as it is. It says first that it ends the game, and on a second
select, without moving to another item in between, runs `optimize run
fitted`; its result screen keeps the size it found only when you choose
"keep" (a kept size other than the preset's reads Custom).
"measure speed" replaces the guess about your GPU by a measurement.
The first select says what it will do, and that it ends the game if one is
on; the second starts it. It plays a demo as fast as it goes for at most 15
seconds, in one look of its own, and then opens the page again with the
result ("0.43 of an M6"). Escape, the menu button of a controller or of the
touch controls, or a tap stops it; then none of your settings has changed. It writes none of
your settings: where a preset would be another look now, its line says
"aims at 60 fps; Enter fits it again". A phone or a tablet is slower when it is warm, so measure
again after you have played for a while if the frame rate has dropped; the
last result counts. Measure at the screen or window size that you play at.
It is greyed on a device without ray tracing, where no preset has any, and without MetalFX's temporal scaler.
With the files of the free demo it is greyed too, and says "needs the full game,
not the free demo": the recording that it plays is not in them. Nothing is broken
then. The graphics presets work without a measurement, with the speed that is known or guessed for your GPU.

"fine textures..." switches the sharper copies of the textures
(`r_retexturing`), and its name opens the page "Textures and models". Its
line says when no copies are there yet.

"Textures and models" holds "fine models" (`r_md5`, the monsters of the
re-release; its line says when they are not imported yet), "texture filter"
and "anisotropy", then what makes the sharper copies ("Textures upscaled on
your own machine", below; on a Mac the only place that may fetch
VideoToolbox's model), and at the end "import models", which runs
`import_md5` on the path typed in the "re-release pak0" field. It is greyed
until a path is there. "fine models" and "fine textures..." restart the
renderer once, as you leave the page; a run that makes copies ends then, so
while one is on the line of each setting that restarts the renderer, on the
other pages of the video menu too, says so. Under a renderer library of your own the
page is there too: the texture filter and "fine models" are greyed, and
`scale2x` works.

## Choosing a Sound System

Portmanbeau Quake II plays sound through SDL. The **SDL** sound system
provides an experience like the original client. The audio driver can be
chosen with the `s_sdldriver` cvar.

## Tuning for Precise Timings

Portmanbeau Quake II comes with a highly evolved asynchronous client. While
the default settings are usually good, some players may want to tune for
more precise timing or better vertical synchronization accuracy.

Quake II was never meant to run on todays hardware. Modern hardware is
hundred times faster than the hardware of 1997. Faster hardware brings
higher framerates, which make inaccuracies scattered all over the code
visible and a problem.
We're unable to fix all those inaccuracies, because the game data, the
network protocol and the whole look and feel depends on them. We can
just try work around them.

If your computer is **fast enough** to reach at least 60fps in Portmanbeau Quake II
(this should be the case for most machines these days, including Laptops
 with integrated GPUs),
the following settings should give you the best results:

* Make sure that `busywait` is set to `1`. That's the default. Setting
  it to `0` saves some CPU time (and thus increase battery life and
  reduce heat), but can mess up the timings, which can lead to tearing-
  and / or micro stuttering.
* Set `cl_async` to `1` (the default) to avoid glitches especially in
  physics/movement when rendering at high framerates (>90fps).
* `cl_maxfps` should usually be set to `-1` (the **new** default) so
  the engine can choose a packet framerate that should be ideal.
* If your display's refreshrate isn't detected correctly, set
  `vid_displayrefreshrate`.
* If your display has a vertical refreshrate of 60Hz, just enable vsync
  (`r_vsync 1`) and make sure `vid_maxfps` is at least `60`, which
  by default is the case.
* If you have a display that runs at more than 60Hz, enabling vsync should
  still make the game run well, but you get best results by running it at
  a render framerate that's a multiple of 60fps, for example by setting
  `vid_maxfps` to `120` (for 144Hz displays).
* If you have vsync disabled, you should set `vid_maxfps` to a framerate
  that your computer can reach.

For **slower machines** (that can't consistently reach 60fps) it makes
sense to disable the asynchronous client all together by setting
`cl_async` to `0` and limiting the framerate to a value <= 90, to avoid
the aforementioned glitches in parts of the game where your machine
reaches more than 90fps after all.  
This is done by setting `vid_maxfps` (to `80`, for example). 
`cl_maxfps` is ignored with `cl_async 0`, and every render frame is
also a client/server frame.

The [cl_async entry in the cvar documentation](040_cvarlist.md#general)
has some more information on the asynchronous client.

## Getting a classic look and feel

Portmanbeau Quake II has some features to provide a better experience on
modern hardware. For example widescreen support, HUD scaling or FOV
alterations. Not all users may like these changes.


### HUD scaling

All levels of scaling can be switched off in the *Video* menu. It's also
possible to switch only parts of the scaling off, for example the menu
and the console can be scaled, but the HUD not. The cvars are:

* `r_consolescale` for the console.
* `r_hudscale` for the HUD.
* `r_menuscale` for the menu.
* `crosshair_scale` for the crosshair.

Please note that's not always clear which GUI elements are part of what
subsystem. The loading plaque is part of the menu and not of the HUD,
for example.


### Field of View

Portmanbeau Quake II has a different FOV calculation then the original
client. Portmanbeau Quake II determines the optimal FOV (horizontal and
vertical) with the *Horplus* algorithm and the gun is rendered always
with a static FOV of 80, the original client only had a vertical FOV
applied to everything.

* The FOV itself can be altered through the *Video* menu or the `fov`
  cvar. That gives a smaller or wider FOV, but not the classic Quake II
  look because the Horplus algorithm is still active.
* The Horplus algorithm can be disabled by setting `horplus` to `0`.
* The gun can be rendered with the global FOV by setting `r_gunfov` to
  the same value as `fov`.


### 4/3 Cinematics

While the original Quake II client stretched cinematics over the whole
window, Portmanbeau Quake II always renders them with 4/3 aspect. The old
behavior can be enforced by setting `cin_force43` to `0`.


### Sound system

Portmanbeau Quake II has some new sound effects in addition to the
original ones.

The new sound effects can be disabled with:

* `s_underwater` set to `0` disables the underwater effect.


### Renderer

The Metal renderer can be set to give a classic look and feel. The *Retro*
look does it in one step (see "The look of a 3dfx card");
the cvars below do it one by one.

* `cl_lights`: Set to `0` to disable the dynamic lighting.

* `gl_texturemode`: Set to `GL_NEAREST` to disable the texture
  filtering, giving a classic pixel look. Additionally disabling
  anisostropic filtering makes it look even more authentic.

* `gl1_pointparameters`: When set to `0` the particles are rendered as
  blurry octagon.

* `gl1_particle_square`: When set to `1` the particles are rendered as
  squares.

* `gl3_colorlight`: When set to `0`, the lights and
  lightmaps are colorless (greyscale-only), like in the original soft
  renderer.

### The look of a 3dfx card

"Retro" draws the game about as a 3dfx card of 1999 did: 16-bit colours, that
card's smoothing, and its brighter dark tones. Set it with "ray tracing..." of
the video menu, or with `r_presentation 2` and `vid_restart` at the console.

* The status bar, the console and the menus look as they did on such a card
  too, brighter than in the other looks.
* In a window of more than 480 lines the 3D view is drawn at 480 lines and
  enlarged. Text and the status bar are not.
* Ray tracing, MetalFX, HDR and the newer effects are off while it is on. The
  menus show them grey, and your settings for them are kept.
* A graphics preset ends it. "go back to" brings it back.
* `r_retro_filter` sets the smoothing: `1` is that of a Voodoo3, `2` that of a
  Voodoo2, `0` is none. `r_retro_gamma` sets the brightness: `2` is that of
  the card, `0` is none. Both are for the console and show at once.

## Where the configuration and saves live on iPhone and iPad

On iOS the home directory is the app's *Documents* folder, not
the *~/Library/Application Support/Portmanbeau* of a Mac. *config.cfg*, *save/* and
*scrnshot/* are written to *Documents/baseq2/* (or the directory of the
active mod), next to the game data, and the Files app shows them under
"On My iPhone" (or "On My iPad") > "Quake II". The options *-cfgdir* and
*-portable* have no effect there; *-portable* prints a line that says so,
because the app bundle is read-only. A start with no game data writes
there too, before it shows the alert and quits: *qconsole.log* and
*scrnshot/* in *Documents/baseq2/*, and *console_history.txt* in
*Documents/*. See [Installation](020_installation.md) for the game data.

## When the game does not save your settings

The game writes *config.cfg* only over a file whose settings it has loaded.
When the file could not be loaded whole, or when you, an editor or a second
running game changed it while the game ran, the console says that the file
"holds settings that this session has not loaded". The file stays as it is,
and what you change in that session is not saved. You then have two ways:

* Type `exec config.cfg` in the console. The file's settings replace the
  session's, and the game saves again.
* Move the file away, or give it another name. The game then saves the
  session's settings in a new *config.cfg*.

See `exec` in the [list of commands](050_commands.md) for the files that
cannot be loaded.

The file can also be one that cannot be written, on a full disk for example.
Then the console says `Couldn't write config.cfg, this session's settings are
not saved:` with the reason behind it, and the file holds what it held before.
A file that you have protected against changes is kept in the same way.
The game writes the new file as `config.cfg.<number>.tmp` first; a game that is
killed in the middle of that leaves this small file, and you can delete it.

## Saves that earlier versions made after a mod

Once you had gone back from a mod to the base game, earlier versions wrote
saves and screenshots to the *baseq2/* of the *-datadir* directory, or
without that option to the one of the directory the game was started in. To
see them again, move what is in its *save/* and *scrnshot/* to the same
folders of the *baseq2/* that the game writes to
(*~/Library/Application Support/Portmanbeau/baseq2/*, with *-portable* the
one next to the binary), but not over a save of the same name.


## Retexturing Packs

Portmanbeau Quake II has full support for retexturing packs. They just need
to be installed and should be picked up automatically. To disable the
retexturing pack at a later time set `r_retexturing` to `0`.

* The most comprehensive build retexturing pack is hosted by the project that
  [FORK.md](../FORK.md) names; this repository does not host it.
* And there's an AI upscale of the original textures:
  https://github.com/Calinou/quake2-neural-upscale/releases

Retexturing packs can be installed by placing the pak files in
the *baseq2* directory. Archives distributed as `.pk3` or zip files must
be extracted into the game directory as loose files, or repacked as
`.pak`, because this fork loads only `.pak` archives.

A replacement is a `.tga`, `.png` or `.jpg` file beside the original
texture's `.wal` or `.pcx`, looked for in that order, and it is used
when it is at least as large as the original. The formats and the order
are unchanged; the files are decoded by the system's ImageIO on Apple
platforms. A file must hold the type its extension names (a PNG named
`.tga` is refused with a message, as are other image types such as GIF),
no side may be larger than 16384 pixels, and an image may have at most
2^26 pixels (64 megapixels, for example 8192x8192 or 16384x4096). PNG
and TGA files decode to the same pixels as before (a 16-bit TGA to
within one level); JPEG files do not decode byte for byte: the JPEG IDCT and the
chroma upsampling differ from the old decoder's by up to tens of levels
at edges (the stock rerelease JPEGs differ by up to 56 levels, and 11.8%
of their colour bytes differ).

The two skins of the tank commander are an exception: a loose file does not
replace them. The game's own pak names them
`models/monsters/tank/../ctank/skin.pcx` and `pain.pcx`, and a replacement is
found only in a `.pak`, under the same name with its own ending, such as
`models/monsters/tank/../ctank/skin.png`.

Some files that loaded before are now refused with a message, because
ImageIO decodes them to wrong pixels or not at all:

* CMYK and YCCK JPEGs;
* paletted PNGs with a pixel whose index is past the palette;
* colour-mapped TGAs (image types 1 and 9) whose colour map entries are
  not 24-bit, for example a 32-bit map with alpha;
* colour-mapped TGAs (types 1 and 9) with a 24-bit map whose first entry
  index is not 0, and colour-mapped TGAs with 16-bit indices;
* TGAs with 15-bit pixels, and truecolour (type 2) TGAs with 8-bit
  pixels;
* truecolour TGAs that carry a colour map, which ImageIO does not
  decode;
* truncated JPEGs, which end inside their image data, and run-length
  TGAs cut inside a run of pixels.

Re-save such a file as an RGB or RGBA PNG, or as a 24-bit or 32-bit
truecolour TGA without a colour map.

Other truncated PNGs and TGAs are refused, as before, with one
exception: a PNG whose compressed data is complete but holds fewer rows
than the image declares now loads, with the missing rows filled in
(black in an RGB image). A run-length TGA that ends between two runs
still loads, as it did before.

The loader looks for a sky face as a
`.png` first when it is at least the size of the stock face (see
"Textures upscaled on your own machine" below), else as a `.tga`, and
then, now on every platform, as the `.pcx`, before the Heretic II
formats: when no `.tga` or `.png` face decodes, the sky is drawn from
its `.pcx` faces. On platforms other than macOS,
iOS, iPadOS, tvOS and visionOS there is no decoder for PNG, JPEG or TGA
at all: replacements are not loaded there, and the stock skies are
always drawn from their `.pcx` faces.

### Textures upscaled on your own machine

The console command `upscale_textures 2` (or `4`) makes replacements
from your own game data: it writes a PNG twice (four times) the size of
every world texture (`textures/**/*.wal`), sky face (in `env/`) and
model and player skin (`.pcx` under `models/` and `players/`, not the
`_i.pcx` icons) into the write directory, the one the startup line
"Using '...' for writing." names, under the same name with `.png`. With
`r_retexturing 1` the renderer loads them at the original's size, as
it loads a texture pack.

The stock game data has each face of a sky twice: as a `.tga` in full colour
and as a `.pcx` with 256 colours. The game draws the `.tga`, so the PNG
is made from the `.tga`. A face that has no `.tga`, or one that cannot be
read, however large, is made from its `.pcx`. When the `.tga` can be read
and is larger than 1024 pixels on a side the face is refused: a copy of the
`.pcx` could take the place of the better picture.

Earlier versions made the skies from the `.pcx`. You see that as broad
bands of one colour in the clouds. Files that are there are left alone, so
these skies stay until you replace them:

* Delete the `.png` files in the folder `env` of the write directory, and
  give the same command as before. It makes only the files that are
  missing. If you put a sky pack of your own in that folder, keep its files.
* Or give the command with `force` (in the menu, "write again"). It makes
  every file again, the textures and skins too.

The new skies show after a `vid_restart`.

The palette indices are scaled with scale2x (EPX), once per doubling,
and converted with the game's palette as the renderer converts an 8-bit
texture: index 255 stays transparent, skins are flood-filled first.
World textures are scaled as repeating tiles, so they still tile
without a visible seam; skins and skies keep their own edges. No new
colour is made: the result is sharper pixel art, not new detail. A sky
made from a `.tga` is scaled the same way in its own colours, without the
palette. Up close its clouds are made of small squares; the backends below
make them smooth.

That is the default backend, `scale2x`. On macOS a second one is
there: `upscale_textures 2 metalfx` (or `4 metalfx`, with `force` after
it to write every file again) scales with MetalFX's spatial scaler on
the GPU. The indices are converted with
the palette first (skins flood-filled, index 255 taking a neighbour's
colour), a world texture is padded with four texels of its own opposite
edges (scale2x needs one), scaled in one pass, and cut back, so it still
tiles, as MetalFX reads more than one texel around each one; the alpha
is then set from index 255 of the source, by nearest neighbour,
because MetalFX does not keep it. Unlike scale2x it filters the colours
rather than copying texels. On the machine it was measured on it wrote
the same bytes for the same tile every time. Where it is unsupported (not
macOS, a macOS without MetalFX, no Metal device, or a device MetalFX
does not support) the command says why in one line and uses `scale2x`.
The output names are the same for both backends and a PNG does not
record which one made it, so a run with the other backend skips the
files already there unless `force` is given; the summary line names
the backend when it is `metalfx`.

The page "Textures and models" (the video page, "fine
textures...") runs the command: "copy size" is the
factor, "write again" says whether files already there are written again, and there is one item
per backend (an iPhone, an iPad, an Apple TV and a Vision Pro have
`scale2x` alone). On a Mac `MetalFX spatial` is greyed, with its reason, where it is
not available; the menu finds that out without making a Metal or
MetalFX object, so on a machine where a run then finds it unsupported,
the item is greyed with that run's reason afterwards.

A backend item opens a confirm page first. It says how many files the
run would write (those not there yet, or all of them when "write again"
is yes; a source the run refuses is counted too), the most disk space
they can need, how much is free where they are written, and that it
can take minutes. `start` runs the command; it is greyed, with both
sizes, when they need more than is free. `back` returns. The space
needed is an upper bound, worked out from each source's width and
height at the factor (of a sky with two files, the larger one that is not
over 1024 pixels on a side): 4 bytes a pixel and one a row, the PNG's image
data when its pixels do not compress at all, then 1/256 of that for
its deflate blocks and chunk headers, and 1024 bytes a file for the
PNG's other chunks, each file rounded up to whole blocks of the disk.
An image that compresses is written smaller.
While the run goes, a progress page shows its
progress; Escape, or `cancel`, stops it after the texture it is on, as
`upscale_cancel` does. When it ends the page shows the end lines (what
was written, or why it stopped) and, when a file was written, that with
`r_retexturing 1` they show after a `vid_restart`, then the line that
said a backend was unsupported and scale2x was used, and the first file
that failed and why (the others are counted). A line the command
refuses (the model not downloaded yet, a git work tree, ...) is shown
there too. While a run is under way, one from the console included, the
backend items are greyed with "a run is on"; a run started from
the console opens no page, and its progress shows over the screen as
before.

* A file that exists is left alone; `upscale_textures 2 force` writes
  every file again. A link, or anything else that is not a regular
  file, at an output name is never written through: it is left alone,
  and with `force` refused. Each PNG is written to a temporary file in
  its directory, synced to disk and renamed to its name only when all
  of it was written, so a failed write leaves the earlier file, or
  none. A file whose directory cannot be made, or has no real path, is
  not written and counts as failed.
* The run goes on across frames, so the game keeps drawing; the
  screen shows how many files are done, of how many, and about how
  long is left. `upscale_cancel` stops it after the texture it is on:
  the files written stay, none is left half written, and the command
  without `force` goes on from there, skipping what is done. After a
  run with `force`, the files it did not reach keep their earlier
  copies; `upscale_textures <factor> [backend] force` writes them all
  again. A
  map change, a connection, a demo, another game directory,
  `vid_restart` or quitting stops it the same way.
* One line reports the files written, skipped, refused and failed and
  the bytes written. It says so when a listing stopped at its limit
  (4096 directories or 65536 files of a kind), and it counts the loose
  directories that were not walked because their names are refused (see
  below): in either case not every file was looked at.
* Names are taken only when they consist of `a`-`z`, `A`-`Z` (kept as
  they are), `0`-`9`, `_`, `-`, `+`, `.` and `/`, have no `..`, no
  leading `/`, no empty component or component that begins with a dot,
  and fit 63 characters with `.png`. `+` is the prefix of the animated
  textures (`+0btshoot1` and the frames after it), so the 77 of the
  stock data are upscaled too. Others are refused: in the stock data
  two skins named with `..`, `models/monsters/tank/../ctank/skin.pcx`
  and `models/monsters/tank/../ctank/pain.pcx`. A source larger than
  1024 pixels on a side is refused.
* Nothing is written when the write directory is inside a git work tree
  (a `.git` entry in it or any directory above it), and no file is
  written whose own directory is in one, such as a `textures`
  directory that is a repository or a link into one: the results come
  from id Software's data and must not be committed anywhere.
* Only you can start the command: the text of a server or a demo does
  not, also when the server ends the connection first. Your own line is
  refused while a demo plays and while you are connected to a server that
  is not local.
* The stock sky faces are also shipped as `.tga` files, and for every
  other image the loader looks for a `.tga` before a `.png`. For a sky
  face, with `r_retexturing 1`, a `.png` that is at least the size of
  the stock face is used first: a generated PNG in the write directory
  would otherwise always lose to the pak's `.tga`, and the skies would
  stay as they were. The stock face's size is the one in the
  header of its `.tga`; with no readable `.tga` there is no stock
  size, so any `.png` is used, at its own size.
* The renderer uploads the `.png` at its own size.
* As for every retexturing replacement, the `.png` is looked up by its
  own name along the search path and the first one found wins, whichever
  directory the `.tga` of that name is in: a `.png` in the write
  directory, including one that came from a server download, or one in
  `baseq2` when a mod ships a stock-size face of the same name, is used
  over it. A smaller or undecodable `.png` is ignored, and the order is `.tga`,
  `.png`, `.jpg` as before. An undecodable `.png` prints one decode
  error per lookup; when no face decodes, the `.pcx` fallback is a
  second lookup and prints it again.
* There is no PNG encoder off Apple platforms; the command does
  nothing there.
