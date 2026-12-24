# TASK343: an include-edge check, and the perf display's rule moves out of the menu's rules header

From the architecture review of the window to 91e8af0aa (AR-03 and AR-08).

## What changed

- **The perf display's rule is client level.** `PerfDisplay_Index`, `_Name`, `_Values`, `_Mode` and `_Next` (were
  `VidRules_Perf*` in `src/client/menu/vidrules.c`) are in `src/client/perfdisplay.c`, declared in
  `src/client/header/perfdisplay.h`. The file is pure: `_Mode` returns a `perfmode_t` (the same two fields as
  `vidrule_t`) and tests the renderer name itself (`metal`, case folded), where it called `VidRules_Renderer`.
  Behaviour is unchanged. Its tests moved with it to `tests/unit/test_perfdisplay.c`; the file is in the client
  and the unit suite's object lists in the `Makefile`. `cl_screen.c` and `menu/videomenu.c` call the new names;
  `tests/metal/rm_reader_parity_test.c` still holds `PerfDisplay_Index` equal to the renderer's `rm_hud_mode`
  (`tests/check-ref-metal.sh` builds `perfdisplay.c` into that test, and its mirror-tag check reads
  `perfdisplay.c` as well as `vidrules.c`).
- **`cl_screen.c` includes no menu header.** The optimizer's in-run text is behind one client-side query,
  `M_OptimizeText` (declared in `header/client.h` beside `M_UpscalePageShown`, defined in the new
  `src/client/menu/optdisplay.c`, over `Optimize_Running`, `Optimize_View` and `VidRules_OptimizeText`).
  `SCR_DrawOptimize` draws what it returns. `M_UpscalePageShown` is the same kind of query (TASK331): declared in
  `header/client.h`, so it is a client-side call, not a menu-only symbol.
- **`tests/check-include-edges.sh`** (in `gate_quick`, `tests/ci-checks.txt` and `tests/ci-map.txt`'s `fast`
  group: a quick text check with no build).
  - *Edges.* Every quoted `#include` under `src/client` (but `refresh/`, read as a target only) that crosses
    from one layer (core, `input/`, `menu/`, `sound/`, `vid/`) to another must be on the list at the top of the
    script, with its reason (an include of `src/common` needs none). A new edge fails; so does a listed edge no
    file has, and a line with no reason.
  - *vidrules.h.* `src/client/*.c` and `src/client/vid/*.c` may not include `menu/header/vidrules.h`, listed or not.
  - *Calls.* `src/client/cl_*.c` may not call an `M_*` function that a menu header declares and `header/client.h`
    does not, unless the call is on the `#call` list with its reason (empty today). The rule covers calls from
    `src/client/cl_*.c` to menu-layer functions named `M_*` (declared in a menu header or defined non-static in
    `menu/*.c`, and not declared in `header/client.h`) and nothing else: other menu-layer names (`OptSearch_*`,
    `Optimize_*`) and other core files are out of its reach, and a follow-up card covers them.
  - *Mutants,* run in a scratch copy, eleven (see Rework 1 to 3), each refused: `vidrules.h` included by `cl_view.c`, and by `vid/vid.c`; a
    menu-only `M_PushMenu` call in `cl_view.c`; a new unlisted edge; a list line with its reason cut; a stale line.
- **Left listed.** The vid layer's include of `header/upscale.h` stayed on the list here (`VID_CheckChanges` called
  `CL_UpscaleShutdown`, TASK331). It left with the client job seam of [TASK345](TASK345.md): `vid.c` calls `CL_JobsEnd` now.
  `cl_main.c`, `cl_network.c` and `cl_view.c` include `menu/header/optsearch.h`, listed with the real call: `cl_main.c` calls `Optimize_Tick`, `cl_network.c` calls
  `Optimize_DemoEnd` and `cl_view.c` calls `Optimize_Frame` (the optimizer's frame and demo hooks, defined in
  `menu/optimize.c`).

## How to add an edge

Add a `#allow <from> | <to> | <reason>` line to `tests/check-include-edges.sh`. The reason says why the layer
needs the file; if the answer is "it is convenient", move the function to a client-level header instead, as this card
did for the perf display.

## Rework 1

Main was merged in (`scripts/test.sh` `gate_quick=` resolved to main's list plus `check-include-edges.sh`, with the
no-putenv and allowed-drift comment kept). Fixes from the correctness review:

- **I1.** `#allow src/client/keybind.c | src/client/input/header/touch.h` added (TASK342's edge); the check is green on
  the merged tree (55 edges).
- **I2.** A seventh mutant: a copy of the script with `#allow src/client/cl_view.c | src/client/menu/header/vidrules.h`
  appended, run on the vidrules-in-core tree, so only the vidrules rule can refuse it. With the rule's refusal line
  removed from a scratch copy the check prints `the vidrules rule does not refuse an allowed edge`; with it, `7 of 7
  mutants refused`.
- **N1.** The vidrules rule tests `${from#src/client/}` for no `/` (core files only), so `input/touch.c` is not matched.
- **Security N1.** `edges()` now emits `file|include` and splits on `|`; a case includes `sound/header/a b.h` and
  requires the edge to be seen whole. With the old blank-separated form in a scratch copy the check prints `an include
  with a space in its name is not seen whole`.
- **N2.** `_Static_assert` in `src/client/menu/optdisplay.c` ties `M_OPTIMIZE_LINES` and `M_OPTIMIZE_LINELEN` to
  `VIDOPTRES_LINES` and `VIDOPTRES_LINELEN`.

## Rework 2

All fixes are in the `call` rule of `tests/check-include-edges.sh`. Each proof is the first line the check printed on a
scratch copy of the tree with the mutant appended to `cl_view.c`, then the line the previous script (fix reverted) printed.

- **Correctness I1.** The comment strip deleted any line whose first non-blank character is `*`; now only `/*` lines and
  a `*` followed by a blank, `/` or the end of the line go. Mutant `*slot = M_GetActiveMenu();`: with the fix
  `calls M_GetActiveMenu, which only a menu header declares`; reverted, `55 edges, all listed with a reason` (passed).
- **Security N1.** The `/\*.*\*/` strip was greedy; each comment is now stripped separately
  (`/\*([^*]|\*+[^*/])*\*+/`). Mutant `/* a */ M_PushMenu(0); /* b */`: with the fix `calls M_PushMenu, ...`;
  reverted, `55 edges, all listed with a reason` (passed).
- **Spec I1.** The menu-only set is now the `M_*` names the menu headers declare plus the non-static `M_*` functions
  defined at the start of a line in `src/client/menu/*.c` (16 today, not the 39 the review counted; it counts the
  headers' too), minus `header/client.h`. Mutant `extern void M_Menu_Video_f(void);` and a call: with the fix
  `calls M_Menu_Video_f, ...`; reverted, passed. The real tree stays green (55 edges, no new call hit).
- **Correctness N2.** A control runs before the copy-based mutants: the unmutated copy must print nothing.
- **Counts.** Ten mutants (header, this file, `INDEX.md`); the `gate_quick` comment gives 12 s, measured 12 to 17 s
  (`tests/check-include-edges.sh` alone, 11 of 11 mutants refused).

## Rework 3

- **Spec I1.** The three `optsearch.h` allow lines named `Optimize_Running` and a header with no menu symbol, which was
  false. They now name the real calls (`Optimize_Tick`, `Optimize_DemoEnd`, `Optimize_Frame`); the script header and
  "Left listed" say what the call rule covers and that the rest is a follow-up card.
- **Correctness N1.** A `*` continuation line that closes the comment and has code (` * ends here */ M_PushMenu(0);`)
  was deleted whole. The strip now removes only up to the first `*/` of such a line and keeps the code. Mutant 11
  (`call-after-closing-star-line`): with the fix refused; reverted, passed (see the hand-back).
- **Correctness N2.** `perfdisplay_next_cycles` in `tests/unit/test_perfdisplay.c` is now `perfdisplay_next_cycles_rule`,
  so `yq2test --list | awk '{print $1}' | sort | uniq -d` prints nothing.
- **Counts.** Eleven mutants (header, this file, `INDEX.md`).
