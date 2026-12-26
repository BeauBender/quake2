# TASK387: the page "Textures and models"

Slice 6 of the settings menus' new order, [`docs/menus/STRUCTURE.md`](../menus/STRUCTURE.md). Slices 1 and 2 are in
[TASK384](TASK384.md), slice 3 in [TASK386](TASK386.md), slice 4 in [TASK385](TASK385.md).

## The page

| row | writes | applies |
|---|---|---|
| fine models | `r_md5` | as the page is left (one restart of the renderer) |
| texture filter | `gl_texturemode` | at once |
| anisotropy | `r_anisotropic` | at once |
| copy size, write again | nothing: what the next run is told | - |
| scale2x; on a Mac MetalFX spatial and VideoToolbox ML too | opens the page that asks, then `upscale_textures` | - |
| re-release pak0, import models | `import_md5 "<path>"` | at once |

Its door is "fine textures...", which switches `r_retexturing` and opens the page. It stands on "Preset actions" until
slice 7 puts it on Video. "upscale textures", "re-release pak0" and "import MD5 models" are gone from there, and "aniso filtering"
and "texture filter" from Video. The saved cvars and their values are what they were.

"preset actions..." opens under a renderer library of the player's own too: the copies need no Metal. "go back to",
"fit to this Mac" and "measure speed" are grey there, one by one, with the reason that the whole page had before; so are "fine
models" and "texture filter", which Metal alone reads.

## What the lines say

- "fine textures...": "no copies yet: open this to make them" where `CL_UpscaleAnyCopy()` finds none; on an iPhone and an iPad
  "tap name to make them", on a Vision Pro "pinch name". It looks, in the paks and the directories, for a `.png`, `.tga` or
  `.jpg` in the place of a texture, a sky or a skin. The game's own skies are there in `.tga`, and `import_md5` writes skins
  under `md5/`; neither counts, nor does a directory or a dead link with a picture's name.
- "fine models": "no models yet: import them below" where the soldier's `md5/tris.md5mesh` is not there.
- Each is looked up once as its page opens. The copies are looked up once more as the page behind the door is left, but only
  where there were none and a run of `upscale_textures` was on since; and once as a run ends that was on at the last look. Nothing looks while a level runs, or at a drawing.
- The look for the copies goes through the names in the paks first, which are in memory, and ends at the first copy. With no copy
  it looks at each loose name once, and at 65,536 of them at the most. On an Apple M6 with the files in 60 directories (the
  best of five, the disk's cache warm): 30,000 loose `.tga` 0.1 ms, before 680 ms; 30,000 `.wal` and no copy 40 ms, before
  171 ms; the longest case, 70,000 `.wal` and no copy, 86 ms, before 352 ms.
- "import models" is grey until a path is typed, and for a path with a quote or a control character in it.

## When the renderer restarts

The renderer reads `r_md5` as a model loads and `r_retexturing` as a texture loads, so a change of either marks the page, as the other
settings of this kind do, and leaving it restarts the renderer once; back to the old value, never. The door's own change
applies as the page behind it opens, so that its lines are true.

A restart ends a run of `upscale_textures`. So:

- what waits applies before the page opens that asks about a run, not in the run: a change on this page, at its door or on Video,
  "brightness" say;
- opening the page while a run is on restarts nothing: what waits does so until the door's page is left;
- while a run is on, the line of a row that asks for a restart says so. One rule draws each page behind Video, `RowsDraw`, and
  asks what the row at the cursor would do now; it has no list of rows:

| row | its line in a run |
|---|---|
| changed, and its page restarts as it is left: "brightness", "ray tracing...", "color intensity", "min. light level", "fine models", "fine textures...", and a switch or "reset ray tracing" of Ray tracing after an older build's `r_presentation 1` | leaving restarts and ends the run |
| "graphics preset" with a preset that waits and needs a restart | 30 fps, as Balanced; ends the run |
| each action of Video with such a preset, for it is written as a page opens; "go back to" where what it writes needs a restart | this restarts and ends the run |
| "ray tracing..." when a row of Video waits, "amounts..." and "tuning..." when one of Ray tracing does: they apply it as they open | this restarts and ends the run |
| "apply" with none | if this restarts, it ends the run |

A preset that needs no restart keeps "on leaving". Not covered: the question after a new video mode, whose "no, go back" restarts
the renderer again (the restart before it ended the run, so one is on only if a line started it in those 15 seconds), and what
is no row of a page: `vid_restart`, a line that writes `vid_renderer`, Alt + Return.

An import runs before the restart that leaving the page asks for, in the same frame, so its models are loaded by it.

## Where the plan and the code differed

- The plan greys "fine models" and "texture filter" never. Under a library of the player's own Metal's cvars do nothing, so
  they are grey there, as slice 1 has it.
- "anisotropy" and "texture filter" moved now, not with slice 7: a setting has one place.
- The refusal of `upscale_textures 2 vt` without the model names the page and the row, not the way to them, which slice 7 changes.
- The page that asks and the page of the progress are called "Fine textures", as slice 2 has it: a run makes those.
- No star is on "fine models", "fine textures..." and "anisotropy" yet, which a preset sets: slice 7 brings it for all rows.

## With what a preset sets (slice 4)

"fine textures...", "fine models" and "anisotropy" are three of the 13 rows that a preset sets. A change of one by hand makes the
preset read Custom, and its line names the row: "Quality but for: fine models". "go back to: Quality" stands on the page of the
door: it writes the preset's value again, restarts the renderer where a file is read anew, and the door shows "on". "copy size",
"write again", "texture filter" and the import are no part of a preset.

Under a library of the player's own no preset can be chosen, so "go back to" is grey there whatever is saved.

For slice 7: `PageKey` turns Enter on a list into nothing, which would shut the door "fine textures..." on Video;
"Preset actions" has `Default_MenuKey` for that reason.

## The tests

| what | held by |
|---|---|
| each row and the door by key, gamepad, a pinch and a tap, as a Mac and an iPhone; the restart before the page that asks; the page left and opened again in a run | `test_textures_page` (`tests/menu/menurows.h`) |
| rows, gaps, lines, how often it looks, one restart, Custom and back, a library of the player's own | `test_textures_and_models` (`tests/menu/videomenu_test.c`) |
| a change of "brightness" on Video before a run and in one; "MetalFX spatial" grey with its reason on a Mac that has not got it | `test_textures_page` |
| MetalFX spatial and VideoToolbox ML on a Mac alone; lengths, letters inside the window, nothing written by opening | the walk (`tests/menu/menuwalk.h`) |
| the three rows that a preset sets, under each preset: the line that names the row, and "go back to" | `gfxback_the_textures_page_has_the_presets_rows` (`tests/unit/test_gfx_saved.c`) |
| each row of every page behind Video, found by its doors, stepped and pressed in a run as each platform: it restarts just where its line says so, and the line goes with the run | `test_every_row_that_ends_a_run` (`tests/menu/menurows.h`) |
| what counts as a copy | `upscale_any_copy` (`tests/unit/test_upscale_cmd.c`) |
| a server's value is saved only when the player moves the row | `menu_every_item_over_a_server_value_is_saved`, which walks both pages now |
| no path with a control character reaches the console | `gfx_import_refuses_a_control_character` |

Red before the repairs of the panel: a restart ended the run after a change of "brightness" on Video; a directory `dir.png` or a dead
link `dead.png` counted as a copy; and with "MetalFX spatial" made live on a Mac without it no test failed. Red before the
last repairs: "graphics preset", "color intensity", "min. light level", "go back to", "apply" and
Video's three doors with a preset that waits ended a run and did not say so; "no copies yet" stood at the door after the end of a
run whose first file came once the page behind it was left.

Red before: on 24a8c01c8, under a library of the player's own, "preset actions..." was grey ("presets are Metal renderer
settings"), so nobody could reach scale2x from the menu there.

Seven broken copies of the code each fail `tests/check-video-menu.sh`, measured again on slice 4: a look at each drawing (101
looks for one), a restart as the page opens in a run, no restart before a run, the Mac's scalers on every platform, the models
always there, the door shut without Metal, and "go back to" live without Metal. An eighth, which imports whatever the path is, passes it: the row is grey, so no press gets there, and only the
unit test above calls the function itself.

Two lists name what is new: `menu_exempt` of `tests/check-ref-metal.sh` has one read each of `r_md5` and `r_retexturing`, the
values that the rows show, one more by name (`TexturesLine`), and one of `r_anisotropic` less; `tests/check-include-edges.sh` lets `videomenu.c` include `upscale.h`, as
`menu.c` does.

## Not shown

- Pictures of the page, and a run on a real iPhone, iPad, Apple TV or Vision Pro: the tests set the platform.
- A whole run of `upscale_textures` or an import started from the new page with game data. The tests hold the command that the page
  sends; the commands have not changed.
- How long the look for the copies takes on a disk whose cache is cold, or on an iPhone.
- Files that the player copies into place while the page behind the door is open: the door's line says so as "Preset actions" is
  opened the next time.
