# Renderer entry points: a picture with no area, a model name too long (FIX40)

Card: FIX40 (#185), from the reviews of TASK44 and TASK81. It was written on FIX63's branch at
`a64cab5e` (2026-12-02) and lands with FIX284, FIX281 and FIX462 on `main` at `b97bd315`; the last section,
"At the merged head", says what `main` did meanwhile and has the runs on the merged tree. Commit
ids and line numbers before that section are of the old branch. Changed: `src/client/refresh/soft/sw_draw.c`,
`src/client/refresh/soft/sw_model.c`, `src/client/refresh/gl1/gl1_model.c`,
`src/client/refresh/gl3/gl3_model.c`; new tests `tests/unit/test_sw_draw.c`,
`tests/unit/test_sw_model.c`, `tests/unit/test_gl1_model.c`, `tests/unit/test_gl3_model.c`.

## The four sites

| Site | Closed by | Where |
|---|---|---|
| `soft` `RE_Draw_CharScaled`, horizontal bound | FIX63 (this card's base) | `sw_draw.c` at `a64cab5e`, line 95: `if (x >= vid_buffer_width \|\| (long long)x <= -8LL * iscale) return;` before any column arithmetic; the `ustart`/`uend` clip after it limits the drawn columns to `[ustart, uend)` inside the buffer |
| MD2 command stream indices read at draw time (`gl1_mesh.c`, `gl3_mesh.c`) | FIX3, on `main` since FIX280 (`aa2e5e2f`) | `Mod_LoadMD2` in `src/client/refresh/files/models.c`: every command lies inside `num_glcmds`, a 0 ends the stream inside it, every vertex index (each vertex's third int) is in `[0, num_xyz)`, else the model is refused and its hunk freed. The draw loops only see streams that passed |
| `soft` stretched and scaled pictures, zero width with a positive height | this change | below |
| `Mod_ForName` name copied into a `MAX_QPATH` slot | this change (`soft`, `gl1`, `gl3`); `ref_metal` already refused it | below |

## Trace on the base: the 2D paths

`src/client/refresh/soft/sw_draw.c` at `a64cab5e`:

- `RE_Draw_StretchPicImplementation(x, y, w, h, pic)` (line 192), reached from `RE_Draw_StretchPic`
  (caller's `w`, `h`), `RE_Draw_PicScaled` (`scale * asset_width`, `scale * asset_height`),
  `RE_Draw_PicScaledCol` without a tint, and `RE_Draw_StretchRaw`. The coordinate test (line 201)
  passes `w = 0` and negative sizes. Then: line 237 `(skip + v) * pic_height / h`; line 246
  `h / pic_height`; lines 254 and 310 `(pic_width << SHIFT16XYZ) / w`. A zero `w` with a positive
  `h` reaches the division by `w` on every opaque or transparent stretch.
- `RE_Draw_PicScaledCol` with a tint (line 426): `w`, `h` from the scale (a scale under
  `1 / asset_width` gives `w = 0`), line 475 `/ h`, line 478 `/ w`.
- `RE_Draw_StretchRaw` (line 349): `cols`, `rows` become the picture's size; `rows = 0` makes
  `pic_height = 0` (`Get_BestImageSize` returns the image's size) and line 246 divides by it; a
  negative `cols` with `r_retexturing` sizes `malloc` from a negative product.
- `RE_Draw_TileClear` already refuses `w <= 0 || h <= 0` (line 547) and divides only by the loaded
  picture's size; `RE_Draw_Fill` does not divide; `RE_Draw_CharScaled` divides by the loaded
  `conchars` size and by `iscale`, which is at least 1.

The change: `RE_Draw_StretchPicImplementation` returns on `w <= 0 || h <= 0` before anything else,
and on a `pic_width` or `pic_height` of 0 or less after `Get_BestImageSize`;
`RE_Draw_PicScaledCol` returns on `w <= 0 || h <= 0` after computing them; `RE_Draw_StretchRaw`
returns on `cols` or `rows` of 0 or less before any allocation, and leaves a rectangle with no area
to `RE_Draw_StretchPicImplementation`. A refusal prints nothing and draws nothing,
as a picture with no area drew nothing before on the paths that did not divide.

## Trace on the base: `Mod_ForName`

`soft` (`sw_model.c` line 183), `gl1` (`gl1_model.c` line 196) and `gl3` (`gl3_model.c` line 698)
copy the name with `strcpy(mod->name, name)` into a `char name[MAX_QPATH]` slot, with no length
check before it. `ref_metal` (`rm_model.c` line 334) already refuses a name of `sizeof(mod->name)`
or more with `ERR_DROP` and is not changed. Each renderer's image loader refuses a name of
`sizeof(image->name)` or more with `Com_Error(ERR_DROP, "%s: ... is too long", __func__, name)`
(`sw_image.c` line 267 with `'%s'`, `gl1_image.c` line 880 and `gl3_image.c` line 411 with
`"%s"`). The change puts the same check, with the same message as its renderer's image loader,
right after the empty-name check, before the name is looked up, a slot is taken or anything is
copied.

## Tests

**`tests/unit/test_sw_draw.c`** (7 tests) includes `sw_draw.c` whole and stubs the renderer symbols
it uses (`scale2x` is the real one). On arm64 an integer division by zero does not trap, so a
refusal is observed as: no `VID_DamageBuffer` call, no `Get_BestImageSize` call, the buffer
unchanged. Each refusal test has a positive control that draws.

| Test | Pre-fix (`a64cab5e`'s `sw_draw.c`) | Card |
|---|---|---|
| `sw_draw_stretchpic_refuses_no_area` (`w`, `h` of 0 or negative, opaque and transparent) | FAIL, 12 checks | ok |
| `sw_draw_picscaled_refuses_no_area` (1x16 picture at scale 0.5: `w = 0`, `h = 8`) | FAIL | ok |
| `sw_draw_picscaledcol_refuses_no_area` (the same, tinted and untinted) | FAIL, 2 checks | ok |
| `sw_draw_stretchraw_refuses_no_area` (zero or negative `cols`, `rows`, `w`, `h`, with and without `r_retexturing`) | FAIL, then died by a signal (negative `cols` with `r_retexturing`) | ok |
| `sw_draw_stretchpic_draws_a_picture_with_area` | ok | ok |
| `sw_draw_stretchpic_refuses_a_picture_with_no_pixels` (a loaded image of height 0, then of width 0, opaque and transparent, drawn at the asset width) | not asked of the base; with the guard `pic_width <= 0 \|\| pic_height <= 0` replaced by `if (0)` it FAILS, 3 checks (the pixel-less picture is copied onto the buffer) | ok |
| `sw_draw_picscaledcol_clips_a_negative_y` (tinted picture at y = -1 and y = -16, with 32 rows of guard bytes before and after the frame buffer; y = 2 as the in-range control) | FAIL, guard bytes overwritten, 2 checks (`dest` was above the buffer) | ok |

**`tests/unit/test_sw_model.c`, `test_gl1_model.c`, `test_gl3_model.c`** (2 tests each) include the
renderer's model file whole (the Makefile lists each as a dependency of its test object, and gives
`test_gl3_model.o` `-Isrc/client/refresh/gl3/glad/include`, which `glad.h` needs for
`KHR/khrplatform.h`; no source or header is changed). They stub the symbols the model file links
against (image, lightmap and subdivision entry points, `r_worldmodel` and its kin) and set
`ri.FS_LoadFile` to a loader that finds nothing. The names the three renderers (and the stubs) share
(`registration_sequence`, gl1's `Mod_*`, `r_worldmodel`, ...) are renamed with a `#define` before the
include, so the objects link side by side.

| Test (per renderer) | Pre-fix (`a64cab5e`'s model file) | Card |
|---|---|---|
| `<r>_model_forname_refuses_a_name_the_slot_cannot_hold` (names of `sizeof(mod_known[0].name)`, one more and 64 more characters: `T_EXPECT_DROP`, the message holds `too long`, `mod_numknown` unchanged) | the run dies on `Trace/BPT trap` (the fortified `strcpy` aborts) for `soft`, `gl1` and `gl3` | ok |
| `<r>_model_forname_accepts_a_name_one_shorter_than_the_slot` (not refused, takes a slot, the load finds no file) | ok | ok |

The earlier scratch ASan harness (a copy past the end of `mod_known`: `global-buffer-overflow` at
`sw_model.c:183`, `gl1_model.c:196`, an `AddressSanitizer: SEGV` for `gl3`) is the same defect seen
under a sanitizer; these tests see it without one.

**The soft `y < 0` trace (`RE_Draw_PicScaledCol`).** `RE_Draw_StretchPicImplementation` (the untinted
path and `RE_Draw_PicScaled`) clips a negative `y`: it skips the rows above the buffer (`skip = -y`,
`height += y`, `y = 0`) and takes the source row as `(skip + v) * pic_height / h`, so a picture
partly above the buffer draws its visible rows and a picture wholly above draws none. The tinted
loop had no such step: `dest = vid_buffer + y * vid_buffer_width + x` was above the buffer. It now
does the same, with the same names. For `y >= 0`, `skip` is 0 and `height` is `h`, so the loop is the
one it was: the soft pins are not re-run, since no in-range draw (`y >= 0`) changes by a byte.
`x < 0` and a picture past the right or bottom edge are still refused, as before and as the
sibling does.

## Pins

The base (`a64cab5e`) and the card (`829cea57`), each from `git archive` in a scratch directory and
built with `make client game ref_soft ref_gl1`. Both `quake2` binaries are byte-identical (`cmp`;
the change is in the renderer modules), so both get the same pin id: the base is the record and
the card is `--run 2`. `BENCH_LOCK=0`, a scratch `PINS_STORE`, `PINS_BASEDIR=<datadir>`,
`PINS_BIN=<scratch>/release/quake2` of each; `PINS_SEED=1` for `models`, `dlights`,
`dlights-lmcubic`, `particles` and `particles-cap`, `PINS_DEMO=idlog.cin PINS_EVERY=7` for
`cinematic`, `demo1.dm2` for the rest. Then `pins.sh compare <r> <scenario> --ref <r> --ref-id
<base> --cand-id <base>-r2 --threshold 0 --bad-threshold 0`.

**`soft`:**

| Scenarios | Result |
|---|---|
| `world`, `world-fullbright`, `world-lmcubic`, `world-scale8`, `hud2d`, `hud2d-scale8`, `hud2d-sharp`, `skywater`, `models`, `dlights`, `dlights-lmcubic`, `particles`, `particles-cap`, `retro`, `retro-filter` | 23 of 23 frames each, `failed=0 worst=0 worst_bad=0`, status 0 |
| `cinematic` | 12 of 12, `failed=0 worst=0 worst_bad=0`, status 0 |

**`gl1`:** this host has no accelerated OpenGL; `ref_gl1` falls back to an unaccelerated context
(`engine.log`: `No accelerated OpenGL context available, using an unaccelerated one`,
`GL_RENDERER: Apple Software Renderer`, see `doc/100_renderpins.md`), so its pins run here.

| Scenario | Result |
|---|---|
| `hud2d` | 23 of 23, `failed=0 worst=0`, status 0 |
| `cinematic` | 12 of 12, `failed=0 worst=0`, status 0 |
| `world` | 22 of 23 identical; frame 0 differs in 23 bytes (score 0.000000, OVER at threshold 0) |
| `models` | 22 of 23 identical; frame 0 differs in 5019 bytes (score 0.000260, bad 0.004583) |

The `world` and `models` frame 0 differences are not the change: two more records of the base
binary (`--run 3`, `--run 4`) differ from the base's first record in exactly the same frame by the
same byte count, and the card's run, `--run 3` and `--run 4` of the base are byte-identical to each
other on every frame (`cmp`). The first `gl1` record of a scenario in a fresh store draws its first
frame differently from every later record.

## At the merged head

`main` at `cf678409` is merged in, and later `b97bd315`, which has the same `sw_draw.c`, `sw_model.c`,
`gl1_model.c` and `gl3_model.c`. What `main` had done meanwhile, and what the merge decided:

- **The character's horizontal bound** is on `main` as FIX63 (`e5880070`). Its text in `sw_draw.c` is
  the branch's own, so the branch adds nothing there, and `docs/runbook/FIX63.md` and its index row are
  `main`'s. FIX63 proved it with probes outside the tree, so this card adds the test:
  `sw_draw_charscaled_is_clipped_at_the_left_and_right_edges`.
- **The MD2 command stream** is validated on `main` (FIX280, `aa2e5e2f`), and so are a triangle's
  indices. The tests are `main`'s, in `tests/unit/test_bspgraph.c`: `md2_glcmd_xyz_at_count` and
  `md2_glcmd_xyz_negative` (the vertex index), `md2_glcmd_count_past_stream`,
  `md2_glcmd_strip_one_int_short`, `md2_glcmd_count_int_min` and `md2_glcmd_no_end` (the vertex count).
  This card adds none.
- **`ref_metal`** refuses a long model name before its `strcpy` (`rm_model.c`), so it is not changed.
- **`RE_Draw_StretchRaw`** no longer tests `w` and `h` itself: the mutant without that test survived,
  because the function it calls refuses the same rectangle.

### Who can meet a refusal

- **No area.** Every HUD picture with `r_hudscale 0`, which hides the HUD: `SCR_GetHUDScale` returns 0 for
  it, so the pictures are 0 by 0. They drew nothing on `main` and draw nothing now, and neither prints
  anything. Otherwise a picture of a player's own has an area: the console background is `viddef.width` by
  `viddef.height` in `soft` (`Con_BackRect`; `Con_BackKeep43` is off there), the other HUD scales and the
  menu and crosshair scales are at least 1 (`SCR_ClampScale`, `SCR_GetDefaultScale`) and a loaded picture is
  at least 1 by 1 (`R_LoadPic8`). A scale that is a NaN is in [FIX281](FIX281.md).
- **The tinted picture above the top.** Its one caller is the crosshair (`SCR_DrawCrosshair`), centred
  in a view that is itself centred, at a scale of at most a 240th of the window's height. A stock
  crosshair never reaches the top. A picture of 241 rows or more does, and is then refused by the bottom
  bound in most cases, but where a view size leaves an odd margin (240 rows, `viewsize` 43, a picture of
  241 rows at scale 1) it starts at `y = -1`, ends on the last row and passes: `main` then writes one row
  above the buffer. So the clip of `631f7839` is kept; `main` lacks it. The replay driver forwards
  only a tinted picture wholly inside the frame (`Rep_InFrame`).
- **The model name.** Every name in `src/client` comes from a `MAX_QPATH` buffer filled by a bounded
  copy, from a literal, or from a configstring, which `CL_ParseConfigString` holds to the same size. The
  longest name that fits, `MAX_QPATH - 1` characters, is accepted (tested). The refusal is `ERR_DROP`.

### Tests on `main`'s sources and mutants at the merged head

The merged tree with the four renderer files of `cf678409`, each test run alone:

| Test | On `main`'s sources |
|---|---|
| `sw_draw_stretchpic_refuses_no_area` | FAIL, 12 checks; under `UBSAN` `runtime error: division by zero` |
| `sw_draw_picscaled_refuses_no_area` | FAIL; under `UBSAN` the same division |
| `sw_draw_picscaledcol_refuses_no_area` | FAIL, 3 checks; under `UBSAN` the tinted path's own division |
| `sw_draw_stretchraw_refuses_no_area` | FAIL, 11 checks, then died by a signal; under `ASAN` a `heap-buffer-overflow` |
| `sw_draw_stretchpic_refuses_a_picture_with_no_pixels` | FAIL, 4 checks |
| `sw_draw_picscaledcol_clips_a_negative_y` | FAIL, 5 checks (the guard bytes above the buffer first) |
| `sw_model_forname_refuses_a_name_the_slot_cannot_hold`, and the same of `gl1` and `gl3` | the fortified `strcpy` stops the run, in each of the three |
| `sw_draw_charscaled_is_clipped_at_the_left_and_right_edges` | ok at scale 1, since `main` has the clip; FAIL, 304 checks, at 1.5 and 2.5, all of them the rows that FIX281 corrects |
| `sw_draw_stretchpic_draws_a_picture_with_area`, `<r>_model_forname_accepts_a_name_one_shorter_than_the_slot` (the controls) | ok |

The character test draws a glyph with a colour for each column, across, touching and outside each edge, at
scales 1, 1.5 and 2.5 and at an `x` of `INT_MIN` and `INT_MAX`, and compares the whole frame and the guard
bytes around it.

One mutant per check, at the merged head:

| Mutant | Result |
|---|---|
| character: no early return on `x`; no `uend` clip; no `ustart` clip | `sw_draw_charscaled_is_clipped_at_the_left_and_right_edges` fails, each (2560, 760 and 600 checks) |
| character: the early return on the left alone | passes, and is the same function: at `x >= vid_buffer_width` the `uend` clip leaves no column |
| stretched: the test of `w` gone; the test of `h` gone | `sw_draw_stretchpic_refuses_no_area` fails, each |
| stretched: the test of the image's width gone; of its height gone | `sw_draw_stretchpic_refuses_a_picture_with_no_pixels` fails, each |
| raw: the test of `cols` gone; of `rows` gone | `sw_draw_stretchraw_refuses_no_area` dies by a signal; fails |
| tinted: the test of `w` gone; of `h` gone | `sw_draw_picscaledcol_refuses_no_area` fails, each |
| tinted: `if (y < 0)` never taken | `sw_draw_picscaledcol_clips_a_negative_y` fails, 5 checks |
| `Mod_ForName` in `soft`, `gl1` and `gl3`: the check gone; `>` in place of `>=` | `<r>_model_forname_refuses_a_name_the_slot_cannot_hold` dies in `strcpy`, all six |

### Pins

One run for FIX40, FIX284 and FIX281, in one tree at `2dd9e610`: `scripts/pins.sh record` with this
tree's renderers, then with `main`'s `sw_draw.c`, `sw_model.c`, `gl1_model.c` and `gl3_model.c` in their place (the two builds' `ref_soft` and `ref_gl1` differ,
their `quake2` does not), `PINS_BASEDIR=<datadir>`, a scratch `PINS_STORE`, `PINS_SEED=1` for the `models`,
`dlights*` and `particles*` scenarios, `PINS_DEMO=idlog.cin PINS_EVERY=7` for `cinematic`. Then
`compare <renderer> <scenario> --ref <renderer> --ref-id <main's> --cand-id <this> --threshold 0
--bad-threshold 0`, and `cmp` of every frame file.

| Renderer | Scenarios | Result |
|---|---|---|
| `soft` | `hud2d`, `hud2d-scale8`, `hud2d-sharp`, `world`, `world-fullbright`, `world-lmcubic`, `world-scale8`, `skywater`, `models`, `dlights`, `dlights-lmcubic`, `particles`, `particles-cap` | `frames=23 failed=0 worst=0 worst_bad=0` each; 0 of 23 files differ |
| `soft` | `cinematic` | `frames=12 failed=0 worst=0 worst_bad=0`; 0 of 12 files differ |
| `gl1` | `hud2d`; `cinematic` | `failed=0 worst=0 worst_bad=0`; 0 of 23 and 0 of 12 files differ |
| `gl1` | `world`; `models` | frames 1 to 22 identical, frame 0 not (`worst=0`; `worst=0.00026 worst_bad=0.004583`) |

Frame 0 of `world` and `models` in `gl1` is not this change: it differs between two records of one build
(in `world` for both builds, in `models` for this tree's), and `main`'s first `world` record has the same
frame 0 as this tree's second. Four more records of each build, in a fresh store with only `gl1_model.c`
swapped, are byte-identical on every frame, frame 0 included, eight of eight in each of the two scenarios.

The 14 `soft` scenarios were recorded again for all four cards, FIX462 included, at `3d11ebcf`, with `main` at
`b97bd315` merged in, against `main`'s `sw_draw.c` and `sw_model.c`: the same table, `failed=0 worst=0
worst_bad=0` in each and no file different. The `gl1` ones were not: nothing in `gl1` has changed since.

`retro` and `retro-filter` are not run: they need `ref_metal` since FIX362. The pinned scenes draw at whole
scales only; the fractional ones are the unit tests' (FIX281).

### Left open

Nothing in this card. The source row `(skip + v) * pic_height / h`, an `int` product that a tall enough
picture passes at any scale, and the comments in `src/client/vid/refrecord.c` about the tinted path are
closed in the same lane by [FIX462](FIX462.md), which also names what is left of the column step.
