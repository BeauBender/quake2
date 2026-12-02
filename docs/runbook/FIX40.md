# Renderer entry points: a picture with no area, a model name too long (FIX40)

Card: FIX40 (#185), from the reviews of TASK44 and TASK81. Base: FIX63's branch at `a64cab5e`
(not yet merged; it rewrote `RE_Draw_CharScaled`). Changed: `src/client/refresh/soft/sw_draw.c`,
`src/client/refresh/soft/sw_model.c`, `src/client/refresh/gl1/gl1_model.c`,
`src/client/refresh/gl3/gl3_model.c`; new test `tests/unit/test_sw_draw.c`.

## The four sites

| Site | Closed by | Where |
|---|---|---|
| `soft` `RE_Draw_CharScaled`, horizontal bound | FIX63 (this card's base) | `sw_draw.c` at `a64cab5e`, line 95: `if (x >= vid_buffer_width \|\| (long long)x <= -8LL * iscale) return;` before any column arithmetic; the `ustart`/`uend` clip after it limits the drawn columns to `[ustart, uend)` inside the buffer |
| MD2 command stream indices read at draw time (`gl1_mesh.c`, `gl3_mesh.c`) | FIX3 (branch `fix3`, `25979ca7`) | `Mod_LoadMD2` in `src/client/refresh/files/models.c` of that branch, lines 327-373: every command lies inside `num_glcmds`, a 0 ends the stream inside it, every vertex index (each vertex's third int) is in `[0, num_xyz)`, else the model is refused and its hunk freed. The draw loops only see streams that passed |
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
returns on `cols`, `rows`, `w` or `h` of 0 or less before any allocation. A refusal draws nothing,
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

**`tests/unit/test_sw_draw.c`** (5 tests) includes `sw_draw.c` whole and stubs the renderer symbols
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

**Host harness for `Mod_ForName`** (scratch directory, not committed): a C file that includes the
renderer's model file whole (`-DMODEL_C=<file>`), stubs `Com_Error` (records the message,
`longjmp`s), `Com_Printf`, `Mod_ReclaimUnfinished` and `ri.FS_LoadFile`, and generates empty
functions for the other symbols the linker lists as undefined (none of them is reached on this
path). It names every slot but the last, then calls `Mod_ForName` with a name of
`sizeof(mod_known[0]) + 64` characters, so a copy runs past the end of `mod_known`. Built with
`-fsanitize=address,undefined -fno-sanitize-recover=undefined -g -O1`:

| Renderer | Pre-fix (`a64cab5e`) | Card |
|---|---|---|
| `soft` | exit 134, `AddressSanitizer: global-buffer-overflow sw_model.c:183 in Mod_ForName` | exit 0, `Mod_ForName: 'aaaa...' is too long`, no slot taken |
| `gl1` | exit 134, `AddressSanitizer: global-buffer-overflow gl1_model.c:196 in Mod_ForName` | exit 0, `Mod_ForName: "aaaa..." is too long`, no slot taken |
| `gl3` | exit 134, `AddressSanitizer: SEGV` at pc `0x42000000` (the overflow ran over the harness's state past `mod_known` and the return jumped to a corrupted address) | exit 0, `Mod_ForName: "aaaa..." is too long`, no slot taken |

No renderer model file is linked into the unit runner (`models.c` is included by
`test_bspgraph.c`, the renderer files are not), hence the harness.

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

## Checks

`make ref_soft ref_gl1 ref_gl3` (no warning), `make server game`, `make test`,
`tests/check-runbook-index.sh`, `tests/check-doc-links.sh`. `ref_metal` is not changed. The full
gate (`scripts/test.sh`) is run before the pull request.
