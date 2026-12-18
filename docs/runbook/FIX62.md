# FIX62: `soft` sized its scan-line tables by the buffer's width, so a buffer taller than wide wrote past them

## What happened

TASK118's review (#273, round 2, security note N1) found that `SWimp_CreateRender`
(`src/client/refresh/soft/sw_main.c`) allocates `newedges` and `removeedges` with one entry per
column of the buffer, while the edge code indexes them by scan line. The card was traced only. This
card traced every index site, ran the overflow under `ASAN=1` and fixed it. The trace found a second
table of the same kind in the same function, `warp_rowptr`, and a read past `intsintable` on the
same path. Both are on the underwater view (`sw_waterwarp`). All three predate TASK118 and come from
the 2001 source.

## The trace (main at `4833118b`)

The buffer is `vid_buffer_width` x `vid_buffer_height`, and `RE_InitContext` passes them to
`SWimp_CreateRender(width, height)`. `RE_RenderFrame` clamps the 3D view to the buffer first
(`R_ClampViewToBuffer`, `sw_view.c`): `y` in `[0, height - 1]`, `height` in `[1, height - y]`. So
`r_refdef.vrectbottom = vrect.y + vrect.height` (`R_ViewChanged`, `sw_misc.c`) is at most the
buffer's height. The warp path's view is `0, 0, r_newrefdef.width, r_newrefdef.height`
(`R_SetupFrame`, `sw_misc.c`), inside the same bound.

`newedges` and `removeedges` (allocated `width` entries):

- `R_EmitEdge` (`sw_rast.c`): both ends are clamped to `fvrecty_adj` = `vrect.y - 0.5` and
  `fvrectbottom_adj` = `vrectbottom - 0.5`, and `ceilv0`, `r_ceilv1` are their `ceil`, so each is in
  `[vrect.y, vrectbottom]`. A horizontal edge (`ceilv0 == r_ceilv1`) returns. Otherwise `v` is the
  smaller and `v2` the larger minus 1, so both are in `[vrect.y, vrectbottom - 1]`. Written as
  `newedges[v]` (lines 369 to 376) and `removeedges[v2]` (383 and 384).
- `R_BeginEdgeFrame` (`sw_edge.c`, lines 97 to 102) clears `vrectbottom - vrect.y` entries of each
  from `vrect.y`, the same range.
- `R_ScanEdges` (`sw_edge.c`): `iv` runs from `vrect.y` to `bottom - 1`, `bottom = vrectbottom - 1`,
  then reads the last scan at `iv = bottom` (lines 653 to 704), the same range.

So both tables are read and written by row, at most row `height - 1`; `height` entries are enough,
with no slack needed and none in the original.

Every other table `SWimp_CreateRender` sizes by one dimension:

- `warp_rowptr` (allocated `width + AMP2*2`): `D_WarpScreen` (`sw_scan.c`) writes
  `warp_rowptr[v]` for `v` from 0 to `r_newrefdef.height + AMP2*2 - 1` (line 65) and reads
  `warp_rowptr[v + turb[u]]`, `v < height`, `turb[u] <= AMP2*2`. Indexed by row: the same bug.
- `warp_column` (`width + AMP2*2`): written for `u` up to `r_newrefdef.width + AMP2*2 - 1`, read at
  `turb[v] + u`, `u < width`. Indexed by column, as sized.
- `intsintable` (`width + CYCLE`): `D_WarpScreen` reads `turb[v]` for `v < r_newrefdef.height` and
  `turb[u]` for `u < width`, where `turb = intsintable + (time*SPEED & (CYCLE-1))`. Indexed by both,
  so it needs the longer side plus `CYCLE`: a read past it on a portrait buffer.
- `sintable` and `blanktable` (`width + CYCLE`): read only as `r_turb_turb[... & (CYCLE-1)]`
  (`sw_poly.c`), inside their first `CYCLE` entries.
- `vid_polygon_spans` (`height + 1`): one span per scan line plus the end mark (`R_PolygonScanLeftEdge`,
  `sw_poly.c`). Indexed by row, as sized.
- `swap_buffers`, `r_warpbuffer`: `width * height`.

## The fix (`sw_main.c` only)

- `newedges`, `removeedges`: `height` entries.
- `warp_rowptr`: `height + AMP2*2` entries, the same slack as before on the right side.
- `sintable`, `intsintable`, `blanktable`: `max(width, height) + CYCLE` entries, and `R_InitTurb`
  fills them to that size.

On a buffer at least as wide as tall (every mode but a portrait custom one), the turbulence tables
have the same size and contents as before; `newedges`, `removeedges` and `warp_rowptr` are smaller
or the same and nothing reads past their new end (the trace above). The values a frame reads are
the same, so drawn pixels are unchanged: the pins below.

## Proof under `ASAN=1`

`make ASAN=1 client game ref_soft`; the binary, `ref_soft.dylib` and `baseq2/game.dylib` copied to
a scratch directory with a console script in its `baseq2/`, run there as

```sh
perl -e 'alarm 150; exec @ARGV' ./quake2 -datadir <datadir> -portable +set vid_renderer soft \
  +set vid_fullscreen 0 +set r_mode -1 +set r_customwidth 480 +set r_customheight 640 \
  +set s_initsound 0 +set vid_highdpiaware 0 +exec <script>
```

Script `land`: `developer 1`, `map base1`, 120 `wait`s, `screenshot`, 30 `wait`s, `quit`. Script
`water`: the same, with `god`, `notarget`, `noclip`, 30 `wait`s and `teleport 420 773 -308` (under
the large pool of base1, the spot of `scripts/pins/demos/water.cfg`) after the first 120 `wait`s.
Every run printed `Setting mode -1: 480x640 (vid_fullscreen 0)` and `Drawable size: 480x640`.

| Build | Script | Status | Sanitizer |
|---|---|---|---|
| main (`4833118b`) | `land` | 134 | `heap-buffer-overflow`, `WRITE of size 5120` in `R_BeginEdgeFrame sw_edge.c:99`, `0 bytes after 3840-byte region` allocated in `SWimp_CreateRender sw_main.c:2633` (`newedges`: 480 pointers, cleared for 640 rows) |
| `newedges`, `removeedges` fixed (`c2051cad`) | `land` | 0 | none; `Wrote q2_0000.tga` |
| `newedges`, `removeedges` fixed (`c2051cad`) | `water` | 134 | `heap-buffer-overflow`, `WRITE of size 8` in `D_WarpScreen sw_scan.c:65`, `0 bytes after 3888-byte region` allocated in `SWimp_CreateRender sw_main.c:2639` (`warp_rowptr`: 486 pointers) |
| card (`bc9f7b99`) | `land` | 0 | none; `Wrote q2_0000.tga` |
| card (`bc9f7b99`) | `water` | 0 | none; `Wrote q2_0001.tga` |

The `intsintable` read was not reported on its own: the `warp_rowptr` write stops the run first.
The card's `water` run reads `turb[v]` for every row up to 639 and is clean.

## Pins

The base (`4833118b`) and the card (`bc9f7b99`), each from `git archive` in a scratch directory and
built with `make client game ref_soft`. Both `quake2` binaries are byte-identical (`cmp`; the change
is in `ref_soft.dylib` only), so the harness gives both the same pin id: the base is the record and
the card is `--run 2`. `BENCH_LOCK=0`, a scratch `PINS_STORE`, `PINS_BASEDIR=<datadir>`,
`PINS_BIN=<scratch>/release/quake2` of each; `PINS_SEED=1` for `models`, `dlights`,
`dlights-lmcubic`, `particles` and `particles-cap`, `PINS_DEMO=idlog.cin PINS_EVERY=7` for
`cinematic`, `demo1.dm2` for the rest. Then `pins.sh compare soft <scenario> --ref soft --ref-id
<base> --cand-id <base>-r2 --threshold 0 --bad-threshold 0`:

| Scenarios | Result |
|---|---|
| `world`, `world-fullbright`, `world-lmcubic`, `world-scale8`, `hud2d`, `hud2d-scale8`, `hud2d-sharp`, `skywater`, `models`, `dlights`, `dlights-lmcubic`, `particles`, `particles-cap`, `retro`, `retro-filter` | 23 of 23 frames each, `failed=0 worst=0 worst_bad=0`, status 0 |
| `cinematic` | 12 of 12, `failed=0 worst=0 worst_bad=0`, status 0 |

Every frame of the pins is 640x480, a landscape buffer, where the tables keep their old contents.
No pin draws the underwater warp (`skywater` with `demo1.dm2` shows no water warp, per its
scenario file); its path at 480x640 is covered by the `water` run above.

## Checks

`make ref_soft server game` (no warning), `make test` (648 tests, 0 failed),
`tests/check-runbook-index.sh`, `tests/check-doc-links.sh`. The full gate (`scripts/test.sh`) is
run before the pull request.

## Re-run at the merged head (`a54b1fc1b`, branch merged with main `3a6d03bf6`, 2026-12-18)

The merge had no conflict. Same recipes as above, `-datadir` the owner's game data:

- `ASAN=1`, `symbolize=0`, 480x640, `base1`: main (`3a6d03bf6`) `land` and `water` both status 134,
  `heap-buffer-overflow`, `WRITE of size 5120` (`R_BeginEdgeFrame`); merged head `land` and `water`
  both status 0, no sanitizer line, screenshot written.
- Pins, main's `quake2` and `ref_soft` against the merged head's, `--threshold 0 --bad-threshold 0`:
  every scenario in the table above except `retro` and `retro-filter` is `failed=0 worst=0
  worst_bad=0` (23 frames, `cinematic` 12). `retro` and `retro-filter` now refuse to record on
  `soft`: their scenarios require a `ref_metal` log line, so they are not soft pins any more.
- `make test`: 862 tests, 0 failed.
