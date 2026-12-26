# TASK390: the view beside the Video pages

Slice 8 of the settings menus' new order, [`docs/menus/STRUCTURE.md`](../menus/STRUCTURE.md), "The preview". It builds on the
still picture behind a menu ([FIX533](FIX533.md)) and on the page of [TASK389](TASK389.md).

## What a player sees

The rows of Video and of every page behind it but the optimizer's stand on a black panel, 41 letters wide. The rest of the
window is the game's view: the real pixels, not dimmed. No second picture is drawn. A page asks for it with
`menuframework_s.preview`.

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
"pause", which stood in the middle of the window, is not drawn while a panel is up.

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
| the word "pause" is not over the picture | the same |
| another level and a lost connection: no view handed over, then the new one | `menu_view_of_another_level` |

Seen red while it was built: with the pad at twice its size the d-pad's upper key was taken for the console's, and letters lay
under it; a page was placed before it was known whether it has a panel, so a tap before its first frame missed its row.

## Open

- **The time of a frame is not measured.** `scripts/video-page-time.sh --take-screen <before> <after>` does it, under the bench
  lock, in `base1`; it has not been run, so that it works from end to end is not shown either. In the code the panel fills a
  part of the frame opaque, where the page before blended the whole of it.
- Nothing here ran on a device, and no picture of it was looked at.
- The progress of a run that makes textures (`SCR_DrawUpscale`) is drawn in the middle of the window over any menu, so over the
  panel's edge too, as it was over the rows before.
- The optimizer's pages have no panel: slice 9.
