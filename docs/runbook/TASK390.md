# TASK390: the view beside the Video pages

Slice 8 of the settings menus' new order, [`docs/menus/STRUCTURE.md`](../menus/STRUCTURE.md), "The preview". It builds on the
still picture behind a menu ([FIX533](FIX533.md)) and on the page of [TASK389](TASK389.md).

## What a player sees

The rows of Video and of every page behind it stand on a black panel, 41 letters wide. The rest of the
window is the game's view: the real pixels, not dimmed. No second picture is drawn. A page asks for it with
`menuframework_s.preview`. The optimizer's two pages do so since slice 9 ([TASK391](TASK391.md), #1681).

## Where it is

`Menu_PreviewPlace` (`qmenu.c`) takes the frame, the menu scale and the touch pad's keys as they are drawn on it
(`IN_TouchOverlay`), and gives the panel, the part of it for the rows, the view and the place of the line. It is asked in each
frame, so a turned phone or a gamepad that takes the pad away moves the page.

| frame | panel |
|---|---|
| 640 units wide or more, no pad (a Mac, a gamepad) | at the left, the whole height |
| the same, with the pad reaching under it (an iPad) | at the left, down to the pad's keys |
| 1.7 times as wide as high or more, with the pad (a phone sideways) | between the keys, in the middle where that fits |
| higher than wide, 120 units or more left between it and the pad | at the top, the whole width |
| any other | none: the page as before, dimmed, or undimmed where `keepview` had it so |

A key at the very top, the console's, may lie over the panel; the rows then start under it. The frame lies in the safe
rectangle (`rm_safe_window.h`), so the notch and the rounded corners are outside it, the panel and the view alike. The word
"pause", which stood in the middle of the window, is not drawn while a panel is up. Nor are the status bar, the speed, the
help computer, the inventory and a message in the middle: the panel and the line would cut them in half. They are back as the
page closes.

## The line

`VID_MenuPreviewLine` (`videomenu.c`), on a bar at the foot of the view, above the pad's keys, wrapped where it is narrow.

| moment | Mac, Apple TV | iPhone, iPad | Vision Pro |
|---|---|---|---|
| nothing waits | as set now | the same | the same |
| a preset waits | Enter shows Quality | tap here for Quality | pinch here for Quality |
| it waits, the cursor on another row | not Quality yet; Enter on its row | tap here for Quality | pinch here for Quality |
| it waits, needs a restart, and a run makes textures | Enter ends the run for Quality | a tap here ends the run for Quality | a pinch here ... |
| another row waits for the page to be left | as set now; the rest on leaving | the same | the same |
| no picture | start a game to see it here | the same | the same |

Enter on the preset's row, or a press anywhere on the view, applies the preset (`GfxForPage`, as opening a page does) and the
page stays. A message box takes the first press.

A preset that is in force like that is the player's choice, as a row's is: a server's line that comes before the page is left
takes none of it (`MineNote` in `GfxForPage`). One that the renderer refused is no choice, and the server's value stays
(`MineForget` in `GfxRefused`). Neither slice 8 nor the lines below it had this; it was found where they met.

**Against the plan.** The plan writes a preset that needs no restart as the list moves. Slice 7 writes none before the page is
left, and its tests hold that, so each one waits for Enter here.

## No picture

There is one only while the client is in a level (`ca_active`), the level's models are loaded (`refresh_prepped`) and no film
runs. Otherwise the whole frame is filled black under the page, whatever was drawn there last. The line reads that state and
the menu's own; it follows no pointer of the level. `V_RenderView` hands no view to the renderer between the end of a level and
the first frame of the next, and that frame takes a new copy of the scene.

## How often the view is drawn

As FIX533 has it: once, 0.15 seconds after the last key, or 32 times with a temporal scaler or the denoiser's history. A page
that is left alone writes no cvar, and nothing else asks for a scene. A server's line that changes a setting draws it as well.

## Tests

| what | test |
|---|---|
| panel, rows, view, line, keys and every letter as rectangles: 21 windows of a Mac, iPad and iPhone, held both ways, each menu scale, four pad sizes, both sides, pad hidden, 8 pages | `test_preview_places` (`tests/menu/menupreview.h`) |
| without the room: letter for letter the page without a panel, and dimmed as before | the same |
| the line on four platforms; Enter, a gamepad's A, a mouse's button, a tap | `test_preview_words` |
| no level, loading, a film, a lost connection with the page open | `test_preview_without_a_game` |
| 300 frames of each page write nothing | `test_preview_left_alone` |
| a preset's 13 cvars at once: one scene, or 32; then none in 1000 frames | `menu_view_follows_a_preset_once` (`tests/unit/test_menu_hold.c`) |
| a server's line after a preset that Enter, or a page's opening, put in force: what the preset wrote stays the player's | `vidpage_a_preset_shown_beside_the_page_and_a_servers_line` (`tests/unit/test_gfx_saved.c`) |
| a preset that the renderer refused, over a server's value, and the page left after it | `gfxleave_the_players_own_value_stays_under_a_servers` |
| the word "pause" is not over the picture | the same |
| another level and a lost connection: no view handed over, then the new one | `menu_view_of_another_level` |

Seen red while it was built: with the pad at twice its size the d-pad's upper key was taken for the console's, and letters lay
under it; a page was placed before it was known whether it has a panel, so a tap before its first frame missed its row.

## What the real game showed

The pages were opened in a window of the game, in `base1` and with no level, at 1920x1080, 1280x720, 640x480, 500x400 and
310x240 points, driven by `in_probe script` of a build with `-DYQ2_INPUT_PROBE`; the engine's `screenshot` took the pictures.
They hold licensed game data and stay outside the repository. Three faults that no test had shown:

| what was wrong | why | repaired in |
|---|---|---|
| the health stood on the black panel, and the weapon's picture lay over the line under the view | `RDraw_Fill` was drawn at once and the pictures before it waited in the batch, as in gl1, so they came out on top | `rm_draw.c`: a fill draws the batch first. Held by the flush points of `tests/check-ref-metal.sh` |
| with the order right, the panel and the line cut the status bar and the help computer in half | they span the window | `cl_screen.c`: they are not drawn beside a page. Held by `menu_view_follows_a_preset_once` |
| a build with `YQ2_INPUT_PROBE` did not compile | slice 3 took `ControllerAltButtons_MenuKey` away | `menu.c`; `tests/check-video-menu.sh` compiles it |

## Open

- **The time of a frame is not measured.** `scripts/video-page-time.sh --take-screen <before> <after>` does it, under the bench
  lock, in `base1`. A short form of it (one turn at 640x360, one finished build in both places) ran to its table; the two
  builds of the whole script did not run. On that Mac both rows said 120 frames a second: the display held a window at its
  own rate, `r_vsync 0` or not. There the script shows only that a frame takes no longer than 8.3 ms.
- Nothing here ran on a device, and nobody saw the touch layouts.
- Seen on a Mac that traces no rays, whose display has no HDR and which has MetalFX's spatial scaler alone: ray tracing, HDR
  and the temporal scaler in the picture beside a page were not seen.
- The progress of a run that makes textures (`SCR_DrawUpscale`) is drawn in the middle of the window over any menu, so over the
  panel's edge too, as it was over the rows before.
