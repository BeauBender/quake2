# `soft`'s `RE_Draw_CharScaled`: rows clipped as drawn, an x outside the buffer refused first (FIX63)

Card: FIX63 (#302), from TASK118's review (#273, round 3, security notes N1 and N2). Base: `main`
at `4833118b`. Only `src/client/refresh/soft/sw_draw.c` changes.

## Trace on the base

`RE_Draw_CharScaled(int x, int y, int c, float scale)`, `src/client/refresh/soft/sw_draw.c`, as it
stood at `4833118b` (line numbers of that file):

- **Bottom rows at a fractional scale.** Line 89 refuses `y + 8 > vid_buffer_height`; line 124
  clips only when `y + iscale * (drawline + 1) > vid_buffer_height`, with the integer scale
  `iscale = (int) scale` (line 76). Line 132 then sets `drawline = drawline * scale`, the rows the
  loop at line 134 draws from `dest = vid_buffer + y * vid_buffer_width` (line 121). With scale 1.9
  (`iscale` 1) and y = 470 on 480 rows, the test at line 124 is `479 > 480`, false, so `drawline`
  stays 8 and 15 rows are drawn: rows 480 to 484 are past the frame. The worst y for a scale is
  the largest that passes line 124, `vid_buffer_height - 9 * iscale`; there the overrun is 3 rows at
  1.5, 6 at 1.9, 2 at 2.5, 5 at 2.9 and 4 at 3.9, as the card says. When line 124 does clip,
  `(int)((vid_buffer_height - y) / scale) * scale` stays within the frame.
- **x near the integer limits.** Line 114 sets `ustart = (x < 0) ? -x : 0` and line 116 tests
  `x + uend > vid_buffer_width` with `uend = 8 * iscale`. At `x = INT_MAX`, `x + uend` overflows
  (undefined; on arm64 it wraps negative), the clip is skipped and the loop writes `dest[x + u]`
  with `x + u` overflowing too. At `x = INT_MIN`, `-x` overflows (wraps to `INT_MIN`), so `ustart`
  is negative and `f = ustart * fstep` indexes the glyph atlas out of range at line 143. Any x
  short of the limits is already refused by line 118 (`ustart >= uend`).
- **y near the integer limit**, not in the card: line 89's `y + 8` overflows the same way, so a
  y within 8 of `INT_MAX` would pass it. The fix writes that test without the addition.

## Fix

- `y > vid_buffer_height - 8` in place of `y + 8 > vid_buffer_height` (the same test without the
  addition).
- Before any column arithmetic, `if (x >= vid_buffer_width || (long long)x <= -8LL * iscale)
  return;`. Line 118 already returned for exactly those x, so no in-buffer character is affected;
  after it `-x` and `vid_buffer_width - x` cannot wrap.
- The column clip compares before adding: `if (uend > vid_buffer_width - x)`.
- After `drawline = drawline * scale`, the rows drawn are limited to `vid_buffer_height - y` (y is
  at least 0 there: a negative y was set to 0 above). It only takes effect where the base drew past
  the frame, so every row the base drew inside the frame is drawn the same.

## Proof: the function's own text under ASAN and UBSAN

A scratch harness (outside the tree) extracts `RE_Draw_CharScaled` from the base file and from the
fixed file with `awk`, renames each by `#define`, and builds both into one program with
`cc -g -O1 -fsanitize=address,undefined -fno-sanitize-recover=undefined`. Stubs: `vid_buffer`
(an exact 640 x 480 `malloc`), `draw_chars` with a 128 x 128 atlas and its three mips after it in
one block (as `R_LoadPic` allocates them), `Get_BestImageSize` copied from `sw_image.c`, and an
empty `VID_DamageBuffer`. Each case is one process drawing `'A'`; `x` is clamped to the `int`
range as the float-to-int conversion saturates on arm64.

| Case (x, y, scale) | Base | Fixed |
|---|---|---|
| 100, 470, 1.9 | 134, `heap-buffer-overflow` | 0 |
| 100, 471, 1.9 | 134, `heap-buffer-overflow` | 0 |
| 100, 471, 1.5 | 134, `heap-buffer-overflow` | 0 |
| 100, 462, 2.5 | 134, `heap-buffer-overflow` | 0 |
| 100, 462, 2.9 | 134, `heap-buffer-overflow` | 0 |
| 100, 453, 3.9 | 134, `heap-buffer-overflow` | 0 |
| 100, 471, 1 and 100, 462, 2 (controls) | 0 | 0 |
| `INT_MAX`, 100, 1 and 2.5 | 134, `runtime error: signed integer overflow: 2147483647 + 8` (`+ 16`) | 0 |
| `INT_MIN`, 100, 1 and 2.5 | 134, `runtime error: negation of -2147483648 cannot be represented` | 0 |

Equality: 14 scales (1, 1.25, 1.5, 1.9, 2, 2.5, 2.9, 3, 3.5, 3.9, 4, 4.5, 6.9, 7.9), 20,000
pseudo-random (x, y, c) each over x from `-8 * iscale - 10` to `vid_buffer_width + 8 * iscale + 9`
and y from -10 to 489, both versions drawing into a frame with 64 slack rows after it:

```
equality: calls=280000 drew=250268 in-buffer differ=0 pre wrote past frame=848 post wrote past frame=0
```

Every frame byte is the same; the base wrote past the frame in 848 calls, the fix in none.

## Pins

`scripts/pins.sh record soft <scenario>` with `PINS_BASEDIR=<datadir>`, `BENCH_LOCK=0`,
`PINS_SEED=1`, `PINS_TIMEOUT=600` and a scratch `PINS_STORE`, once with the base `sw_draw.c` in
the tree (pin id `...-d393544733-...`) and once with the fix (`cinematic` with
`PINS_DEMO=idlog.cin PINS_EVERY=7`), then `scripts/pins.sh compare soft <scenario> --ref soft
--ref-id <base> --cand-id <fixed> --threshold 0 --bad-threshold 0`:

| Scenario | Result |
|---|---|
| `world` | `frames=23 failed=0 worst=0 worst_bad=0` |
| `hud2d` | `frames=23 failed=0 worst=0 worst_bad=0` |
| `hud2d-scale8` | `frames=23 failed=0 worst=0 worst_bad=0` |
| `hud2d-sharp` | `frames=23 failed=0 worst=0 worst_bad=0` |
| `models` | `frames=23 failed=0 worst=0 worst_bad=0` |
| `particles` | `frames=23 failed=0 worst=0 worst_bad=0` |
| `skywater` | `frames=23 failed=0 worst=0 worst_bad=0` |
| `cinematic` | `frames=12 failed=0 worst=0 worst_bad=0` |

The scenarios draw text at the default scale only; the fractional cases are the harness's.

## Left open

- At a fractional scale the rows past `8 * iscale` sample the glyph cell below
  (`sv = v * height / (iscale * asset_height)` reaches `(8 * scale - 1) / iscale` glyph rows, 14 at
  1.9), so the character shows the top of another glyph. For the last glyph row (`c` 240 to 255) that
  read leaves mip 0; with the harness's atlas exactly 128 x 128 the base reported a
  `global-buffer-overflow` READ at the sampling line. In the engine the other mips follow mip 0 in
  one block, so the read stays in the allocation for the stock 128 x 128 `conchars`; whether a
  larger `conchars` whose selected mip is the last one reads past its block was not traced. Fixing
  it changes drawn pixels at fractional scales, so it is left to a follow-up card.
- A `scale` of NaN or infinity reaching `(int) scale` is not handled here. `SCR_ClampScale` caps the
  2D scale at the window's size but lets a NaN through (its comparisons are false); whether a NaN
  reaches this function was not traced.

## Re-run at the merged head

Branch `fix63` with `origin/main` (`3a6d03bf6`) merged in (no conflict); `sw_draw.c` still carries the
fix. Build `client ref_soft` and `make test` (`ASAN_OPTIONS=symbolize=0`): `yq2test: 862 tests, 0 failed`.

Proof: the same harness, rebuilt (`RE_Draw_CharScaled` extracted by `awk` from `origin/main`'s file and
from the merged head's, `-fsanitize=address,undefined`, 640 x 480 exact `malloc`, 128 x 128 atlas with
its mips after it in one block). Status, then the first sanitizer line:

| Case (x, y, scale) | origin/main | merged head |
|---|---|---|
| 100, 470, 1.9 / 471, 1.5 / 462, 2.5 / 453, 3.9 | 134, `heap-buffer-overflow` WRITE | 0 |
| 100, 471, 1 and 100, 462, 2 (controls) | 0 | 0 |
| `INT_MAX`, 100, 1 and 2.5 | 134, `signed integer overflow` | 0 |
| `INT_MIN`, 100, 1 and 2.5 | 134, `negation of -2147483648` | 0 |

Pins: `scripts/pins.sh record soft <scenario>` with `PINS_BASEDIR` the owner's game data, `BENCH_LOCK=0`,
`PINS_SEED=1`, a scratch `PINS_STORE`, once with `origin/main`'s `sw_draw.c` in the merged tree (id
`...-d827447424-...`) and once with the fix; then `compare soft <scenario> --ref soft --threshold 0
--bad-threshold 0`:

| Scenario | Result |
|---|---|
| `world`, `hud2d`, `hud2d-scale8`, `hud2d-sharp`, `models`, `particles`, `skywater` | `frames=23 failed=0 worst=0 worst_bad=0` each |
| `cinematic` (`PINS_DEMO=idlog.cin PINS_EVERY=7`) | `frames=12 failed=0 worst=0 worst_bad=0` |

`retro` and `retro-filter` are not re-run: they need `ref_metal` since FIX362 and no longer record on
`soft`. The fractional-scale and integer-limit cases are the harness's, as before; the pin scenarios
draw text at the default scale only.
