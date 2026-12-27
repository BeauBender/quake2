# TASK391: advanced settings, the optimizer, and one meaning for each word

Slice 9, the last, of the settings menus' new order, [`docs/menus/STRUCTURE.md`](../menus/STRUCTURE.md).

## What a player sees

- "advanced..." on Video has everything for those who tune: the colors and the frame rate display as before, the test displays
  "debug view" and "flat light", the rows that compare and save sets of ray tracing values, and "optimizer...". The page
  "Tuning" is gone, and "Ray tracing" has neither "tuning..." nor "optimizer..." any more.
- The optimizer's result is kept with one press, "keep the result" on the page "Optimizer result". "flip A and B" and "accept"
  on the page before it did the same and are gone.
- "Preset" is a graphics preset and nothing else. A saved group of ray tracing values is a "set". "Presentation", "Enhanced"
  and "Stock" are in no menu.
- The optimizer's two pages have the game's view beside them, as the other Video pages have since [TASK390](TASK390.md).

Cvars, commands, their words and the files are what they were. `doc/040_cvarlist.md` says which word of the menu is which.

## "keep the result" and "accept"

"accept" was `rt_preset load <result>`, live only while the result was on side B. That was so after a run typed at the console,
and after a run of the menu until its result page was left. "keep the result" was the row of the result page. Compared:

| | "accept" | "keep the result" |
|---|---|---|
| writes | every line of the result's file, so a row that the player changed since the run went back to what it was | the rows that the result changes; the others stay |
| over a server's value | the player's, saved | the same |
| B afterwards | the result | what it was before the run |
| undo | the set `before-optimize` | the same |
| after a run at the console | live | the row was there, but grey, "nothing to change", when the player had changed a setting since: what it compared was from the run |
| a second time, after an undo | live | grey until the game ended |
| after a run that was refused | live | the page showed only the refusal, and the result behind it was out of reach |

The first and the third row are kept as "keep the result" has them. The last three were faults, and are repaired in
`Optimize_Choose` (`optimize.c`):

- opening the result page compares anew with the settings as they are, also while B holds the result already, and the side that
  shows stays;
- a result that is no longer in force (`Opt_InForce`) can be kept again;
- a refused run gives its page back to the result before it, once the refusal was read.

"save the result" had the same fault: it saved what B held, and leaving the result page empties B. `Optimize_SaveResult` writes
the result itself.

## A server's line after "load set" or "keep the result"

Both are the player's choice, as a row that they move is (record 0021 and `MineNote`, [TASK389](TASK389.md)): with the video page
open or under theirs, a server's line that comes before it is left takes none of the values. `rtpreset.c` says so of each
value that it writes (`VID_MenuSetWritten`, `videomenu.c`). A set that a server's line loaded is no such choice. "load set" also
makes a value the player's where a server had written the same number already; it passed over that one before.

## The check of the words

`tests/check-menu-audit.sh` reads every string of the client's sources but the renderers': names, values, help lines, titles,
boxes and the formats of texts that are built at run time. Left out are comments, what `Com_Printf`, `Com_DPrintf` and
`Com_Error` print, and `_Static_assert`. A string with "preset", "presentation", "enhanced" or "stock" as a word fails unless
the list `wordsok` has it with a reason, and an entry that nothing needs fails too. Seven copies of the sources, one with each
kind of text, are refused in each run.

What a source cannot show, the walk reads as it is drawn (`WalkWords`, `tests/menu/menuwalk.h`): every page as each platform,
the three sides of "showing A", and each end of a run. "preset" is let through on Video and MetalFX alone. Five kinds of text
with a retired word, a typed one among them, are shown to be faults there.

## Tests

| what | test |
|---|---|
| "keep the result" writes what "accept" wrote: after a run of the console and of the menu, the page left and opened again, after a refused run, and again after an undo | `optimize_keep_does_what_accept_did` (`tests/unit/test_optimize.c`) |
| the player changed settings between the run and the page | `optimize_keep_after_the_consoles_run_and_a_change` |
| "save the result" after the page was left | `optimize_save_the_result_after_its_page` |
| a result, `before-optimize` and the ranking of the build before slice 1 (283814b00) | `rtpreset_and_result_of_the_build_before_the_new_menus` (`tests/unit/test_rtpreset.c`); the text is written out in the test after that build's `RTPreset_SaveSet`, which has not changed since |
| the rows of the page on each platform, their lines, and the commands that they queue | `test_advanced_page` (`tests/menu/videomenu_test.c`) |
| "load set" and "keep the result", then a server's line, then the page is left | `vidpage_a_set_and_a_result_and_a_servers_line` (`tests/unit/test_gfx_saved.c`) |
| both pages on the four platforms, and their letters inside the window | the walk (`tests/menu/menuwalk.h`) |
| both pages and the longest result beside the view | `test_preview_places` (`tests/menu/menupreview.h`) |
| no setting without a row | `tests/check-menu-audit.sh` |
| the manual names each row of the pages | `vidpage_the_manual_names_its_rows` (`tests/unit/test_gfx_saved.c`) |

Red on a copy of `optimize.c` without the repair, one copy for each: the page not compared anew while B holds the result
(three of the tests), a kept result that cannot be kept again, a refused run that hides the result before it, and "save the
result" from side B alone (one test each).

## Looked at in the game

A build with `-DYQ2_INPUT_PROBE`, a window of 1280x720, `base1`, Metal, keys by `in_probe`, on a Mac without ray tracing, with
no HDR and with the spatial scaler alone; `optimize_seconds` 60, `optimize_rounds` 2, "scaler" on and "3D resolution" 1/2.

- "advanced...", "optimizer..." and, after a run by "run" pressed twice, "Optimizer result" have the picture beside them, or
  "start a game to see it here", for the run has ended the game. No status bar is drawn beside any of them.
- "keep the result" wrote the one setting that differed (`r_metalfx_scale` 0.5 to 1), and the page said `kept; undo: load set
  before-optimize`, also when it was opened again in the next game.
- The box of "set name" hid the lower half of the number in "target", as before this slice: the two stood 10 units apart, and
  the box of a field takes 16. They stand 16 apart now, and the walk of every page (`tests/menu/menuwalk.h`) refuses two
  fields that are closer. Before: `Mac, Optimizer, target: its box is under that of "set name" (10)`.

## Not shown

- Nothing here ran on a device.
- Going back from the result puts side B back to what it was before the run. A set that the player put on B between the run and
  the opening of the page is lost by it, as before this slice.
