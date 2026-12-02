# FIX3: the collision model bounds every area and area portal index, the MD2 loader every triangle and command index

The card named five paths from a map or model file to an unchecked index, in
`src/common/collision.c` and `src/client/refresh/files/models.c` (`Mod_LoadMD2`). It is
older than FIX43, FIX137 and the other loader cards, so the first step was a read-only trace of
each path on main (4833118b) to see which ones were still open.

## Trace on main

| Path | State on 4833118b | Proof (symbol: line) |
|---|---|---|
| 1a. leaf `cluster` | closed by FIX137 | `CMod_CheckLeafClusters`: 1831-1846 refuses a cluster below -1, or not below the lump's count when there is visibility; called from `CM_LoadMap`: 2109; `CM_ClusterVisInput`: 2269-2283 answers any other cluster with the no-vis row |
| 1b. leaf `area` | open | `CMod_LoadLeafs`: 1533 copies `in->area` unchecked; `CM_WriteAreaBits`: 243 indexes `map_areas[area]` with no check; `CM_AreasConnected`: 205 tests only `area > numareas` (no lower bound, `area == numareas` passes) |
| 2. area portal ranges, portal numbers, other areas | open | `CMod_LoadAreas`: 1732-1733 copies `numareaportals` and `firstareaportal` unchecked; `CMod_LoadAreaPortals`: 1763 copies `portalnum` and `otherarea` unchecked; `FloodArea_r`: 148-154 indexes `map_areaportals`, `portalopen` and `map_areas` by them at load and on every `CM_SetAreaPortalState` |
| 3. visibility offsets | closed by FIX137 | `CMod_LoadVisibility`: 1801-1806 refuses a cluster count that does not fit the lump, 1808-1817 every PVS or PHS offset outside `0..filelen` |
| 4. node cycles | closed by FIX43 (in FIX23) | `CMod_CheckNodeTree`: 1359-1460, a load-time walk with its own stack: a child with two parents, a node not reached from a root (a cycle) and a path deeper than `MAX_NODE_DEPTH` (1024) are refused; called from `CM_LoadMap`: 2097-2103 |
| 5. MD2 triangle and command indices | open | `Mod_LoadMD2`: 275-276 copy `index_xyz` and `index_st` unchecked (the software renderer's `R_AliasPreparePoints` indexes `verts[]` and `pstverts[]` by them, `sw_alias.c` 271-286); 306-317 copy the command stream and only warn when its last int is not 0; gl1's `R_DrawAliasFrameLerp` walks it until a count of 0 and indexes `s_lerped[order[2]]` (`gl1_mesh.c` 171, 203) |

## The fix

- `CMod_CheckAreas` (`collision.c`, called from `CM_LoadMap` right after the area portal lump)
  refuses with `Com_Error(ERR_DROP)` and the map's name: a leaf whose area is not below the area
  count (a map without an area lump keeps its one area 0), an area whose
  `firstareaportal + numareaportals` range is negative or past the area portal count, and an area
  portal whose portal number is not below the area portal count (the bound
  `CM_SetAreaPortalState` already applies to the game's calls) or whose other area is not below
  the area count. Every index `FloodArea_r`, `CM_WriteAreaBits` and `CM_AreasConnected` takes from
  the file is then inside its array; the runtime functions are unchanged.
- `Mod_LoadMD2` refuses, with `Com_Printf` and `return NULL` after freeing its hunk as its other
  refusals do: a triangle whose vertex index is not below `num_xyz` or whose st index is not below
  `num_st`, and a command stream that has no terminating 0 inside `num_glcmds` ints, a command whose
  vertices run past them (the count is widened to `long long` before it is negated, so
  `INT_MIN` is refused rather than overflowed), or a vertex index not below `num_xyz`. The walk is
  the renderers' walk, bounded by `num_glcmds`, once at load.
- `rm_md2_check` (ref_metal, `rm_pure.c`) also refuses the out-of-range triangle indices: the Metal
  host test holds it to the loader (every model it passes, the loader loads), and its
  60,000-model fuzz found models it passed that the loader now refuses (red:
  `FAIL tests/metal/rm_host_test.c:6102: same && accepted > 1000 && refused > 1000 && hunk_overflow == 0`).
  The host test's stream cases the loader now refuses (counts of 1, 2, 7, `INT_MAX`, `INT_MIN`, a
  vertex index of 4 or -1, no terminating 0) moved from "the loader passes" to "both refuse",
  with three new triangle cases. The command-stream rules ref_metal had (counts of 3 or more, a
  0 inside the stream, indices below `num_xyz`) are stricter than the loader's, so nothing it
  passed before is refused now except by the triangle rule.
- `docs/audits/asset-loaders.md`: the rows for the five paths say which card fixed each.

## Tests, red and green

All in `tests/unit/test_bspgraph.c`, which already builds synthetic maps for `CM_LoadMap` and
compiles `files/models.c` whole (so `Mod_LoadMD2` runs in the suite with the real hunk). Its map
builder gained an area lump (`g.areas`, `g.nareas`; without them the one empty area as before).

- `cmarea_stock_shape`: three areas (0 unused, 1 and 2 joined by portal 1), loads; the areas are
  apart until `CM_SetAreaPortalState(1, true)` joins them and apart again after it closes.
- `cmarea_leaf_area_at_count`, `cmarea_leaf_area_negative`, `cmarea_leaf_area_one_area` (area 0
  loads on the one-area map, area 1 is refused), `cmarea_portal_range_past_count`,
  `cmarea_portal_first_negative`, `cmarea_portal_count_negative`, `cmarea_portalnum_at_count`,
  `cmarea_portalnum_negative`, `cmarea_otherarea_at_count`, `cmarea_otherarea_negative`: each
  refused at load, the message naming the map and the value.
- `md2_stock_shape`: one triangle over three vertices and a strip of three, loads.
- `md2_tri_xyz_at_count`, `md2_tri_xyz_negative`, `md2_tri_st_at_count`, `md2_tri_st_negative`,
  `md2_glcmd_xyz_at_count`, `md2_glcmd_xyz_negative`, `md2_glcmd_count_past_stream`,
  `md2_glcmd_count_int_min`, `md2_glcmd_no_end`: each returns NULL with the reason on the console
  and no hunk held.

The red run, the tests on 4833118b's `collision.c` and `models.c`,
`make test TEST_ARGS="cmarea_ md2_"` (the second line of each `cmarea_` failure, the console
message check, is left out):

```
FAIL cmarea_leaf_area_at_count (tests/unit/test_bspgraph.c:1760): expected Com_Error(ERR_DROP) from CM_LoadMap(name, false, &checksum)
FAIL cmarea_leaf_area_negative (tests/unit/test_bspgraph.c:1760): expected Com_Error(ERR_DROP) from CM_LoadMap(name, false, &checksum)
FAIL cmarea_leaf_area_one_area (tests/unit/test_bspgraph.c:1760): expected Com_Error(ERR_DROP) from CM_LoadMap(name, false, &checksum)
FAIL cmarea_otherarea_at_count (tests/unit/test_bspgraph.c:1760): expected Com_Error(ERR_DROP) from CM_LoadMap(name, false, &checksum)
FAIL cmarea_otherarea_negative (tests/unit/test_bspgraph.c:1760): expected Com_Error(ERR_DROP) from CM_LoadMap(name, false, &checksum)
FAIL cmarea_portal_count_negative (tests/unit/test_bspgraph.c:1760): expected Com_Error(ERR_DROP) from CM_LoadMap(name, false, &checksum)
FAIL cmarea_portal_first_negative (tests/unit/test_bspgraph.c:1760): expected Com_Error(ERR_DROP) from CM_LoadMap(name, false, &checksum)
FAIL cmarea_portal_range_past_count (tests/unit/test_bspgraph.c:1760): expected Com_Error(ERR_DROP) from CM_LoadMap(name, false, &checksum)
FAIL cmarea_portalnum_at_count (tests/unit/test_bspgraph.c:1760): expected Com_Error(ERR_DROP) from CM_LoadMap(name, false, &checksum)
FAIL cmarea_portalnum_negative (tests/unit/test_bspgraph.c:1760): expected Com_Error(ERR_DROP) from CM_LoadMap(name, false, &checksum)
FAIL md2_glcmd_count_int_min (tests/unit/test_bspgraph.c:1969): loaded, expected "command 1 at 0 has 2147483648 vertices, past the 11 ints of its stream"
FAIL md2_glcmd_count_past_stream (tests/unit/test_bspgraph.c:1969): loaded, expected "command 1 at 0 has 4 vertices, past the 11 ints of its stream"
FAIL md2_glcmd_no_end (tests/unit/test_bspgraph.c:1969): loaded, expected "command stream has no end in its 10 ints"
FAIL md2_glcmd_xyz_at_count (tests/unit/test_bspgraph.c:1969): loaded, expected "command 1 names vertex 3 (3 vertices)"
FAIL md2_glcmd_xyz_negative (tests/unit/test_bspgraph.c:1969): loaded, expected "command 1 names vertex -1 (3 vertices)"
FAIL md2_tri_st_at_count (tests/unit/test_bspgraph.c:1969): loaded, expected "triangle 0 has vertex 1 and st 3 (3 vertices, 3 st)"
FAIL md2_tri_st_negative (tests/unit/test_bspgraph.c:1969): loaded, expected "triangle 0 has vertex 2 and st -32768 (3 vertices, 3 st)"
FAIL md2_tri_xyz_at_count (tests/unit/test_bspgraph.c:1969): loaded, expected "triangle 0 has vertex 3 and st 2 (3 vertices, 3 st)"
FAIL md2_tri_xyz_negative (tests/unit/test_bspgraph.c:1969): loaded, expected "triangle 0 has vertex -1 and st 0 (3 vertices, 3 st)"
yq2test: 21 tests, 19 failed
```

The two stock-shape cases pass on both sides. With the fix: `make test` gives
`yq2test: 669 tests, 0 failed`; `make test ASAN=1 UBSAN=1 TEST_ARGS="cmarea_ md2_ bspgraph_ cmvis_ slot_reclaim"`
gives `yq2test: 48 tests, 0 failed`. The Metal host test, built as `tests/check-ref-metal.sh`
part (a) builds it (ASAN and UBSAN, `-Werror`), prints `rm_host_test: 13175 checks, 0 failed`.

The MD2 path did not need a scratch harness: `Mod_LoadMD2` is in the unit runner through
`test_bspgraph.c`'s `#include` of `models.c`.

## Other checks

- `cc -fsyntax-only` on `models.c` with the Makefile's `ref_soft` flags (`-O2 -Wall -pipe
  -fomit-frame-pointer -fno-strict-aliasing -fwrapv -fvisibility=hidden -arch arm64
  -Wno-missing-braces -fno-common -DYQ2OSTYPE="Darwin" -DYQ2ARCH="arm64"
  -Ithird_party/SDL3/include`): no output, exit 0.
- `make server game`: builds `q2ded` and `game.dylib` with no warning.

## Stock assets

Not run with game data in this lane. By trace: the portal number bound is the one the engine
already applies when the game opens a portal (`CM_SetAreaPortalState` refuses a number not below
the area portal count; the game passes a `func_areaportal`'s `style`, `g_misc.c` 41 and
`g_func.c` 1306), and the other rules only keep each index inside the lump it names. That the map
compiler writes a portal's `style` equal to its portal number is not traceable in this repository.
For models, ref_metal's `rm_md2_check`, whose command-stream rules are stricter than the loader's
new ones, accepted all 240 game models (`docs/plans/ref-metal-native.md`, the TASK90 row); the
triangle-index rule has no such run yet. A sweep of the stock maps and models through `CM_LoadMap`
and `Mod_LoadMD2`, as FIX137's harness did for the maps, would close that.
