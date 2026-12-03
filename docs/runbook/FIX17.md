# FIX17 slice 1: the renderers refuse a warp face with too many edges and a lightofs outside the lighting lump

Card: FIX17 (#115), audit record `docs/audits/asset-loaders.md`, defects D10 and D12. This slice
is the per-renderer sites only. `files/models.c`, `files/pvs.c` and `src/common/collision.c` are
FIX3's and stay as they are; D7, D8, D9, D11, D13 and D14 are slice 2.

## Trace of every site

Read on `main` at the start of the slice (`4833118b`); the card is from November.

| Defect | Site | Present at the start | Bound the fix needs |
|---|---|---|---|
| D10 | `gl1_warp.c` `R_SubdivideSurface` | yes: `numedges` edges copied into `vec3_t verts[64]`, the 60-vertex test is in `R_SubdividePolygon`, after the copy. `Mod_CheckFaceEdges` (D11, already in) only gives `numedges >= 3` and the edge indices, so a `short` count up to 32767 got through | `3 <= numedges <= 60` before the copy |
| D10 | `gl3_warp.c` `GL3_SubdivideSurface` | yes, the same | the same |
| D10 | `rm_warp.c` `RM_SubdivideSurface` | no: `numedges` must be 3 to `RM_WARP_MAX_VERTS` before the copy (and `rm_warp_subdivide` bounds the output) | none |
| D10 | soft | no equivalent: `sw_model.c` does not cut a warp face | none |
| D12 | `gl1_model.c` `Mod_LoadFaces` | yes: only `-1` is special, any other value is `lightdata + i` | `lightofs + 3 * smax * tmax * nstyles <= lighting lump size`, with `smax = (extents[0] >> 4) + 1`, `tmax = (extents[1] >> 4) + 1`, `nstyles` the styles before the first 255 (at most `MAXLIGHTMAPS`): what `R_BuildLightMap` and `R_LightPoint` read. A warp face reads none |
| D12 | `gl3_model.c` `Mod_LoadFaces` | yes, the same (`MAX_LIGHTMAPS_PER_SURFACE` styles) | the same |
| D12 | `sw_model.c` `Mod_LoadFaces` | yes, the same (`sw_light.c` reads `3 * smax * tmax` a style) | the same |
| D12 | `rm_model.c` `Mod_LoadFaces` | no: `rm_lm_samples_ok` is the same rule, with `lightlen` | none |

The models had no lump length for the bound: `Mod_LoadLighting` (in `files/models.c`, not touched)
copies the lump and returns nothing. gl1, gl3 and soft now keep `lightlen` in their own `model_t`
(`header/model.h`, renderer-internal, not a `ref.h` struct), set beside the `Mod_LoadLighting`
call as `rm_model.c` already does.

## Change

- `src/client/refresh/files/surfbounds.h`: `Mod_WarpEdgesOk`, `Mod_LightStyles`,
  `Mod_LightSamplesOk` (header-only, one rule for the three renderers; ref_metal keeps
  `rm_lm_samples_ok`, which is the same arithmetic).
- gl1 and gl3 `R_SubdivideSurface`: `Com_Error(ERR_DROP, "warp face with %d edges, at most %d")`
  before the copy. A stock map is unchanged: `R_SubdividePolygon` already refused more than 60
  vertices, after the overrun.
- gl1, gl3 and soft `Mod_LoadFaces`: a lightofs whose run leaves the lump is `Com_Error(ERR_DROP)`,
  naming the surface, the offset, the lump size and the map. A warp face gets `samples = NULL`
  (it is never read), as in ref_metal.

## Test

`tests/refresh/refresh_bounds_test.c` includes the real loader of one renderer whole (`-DT_GL1`,
`-DT_GL3`, `-DT_SOFT`; gl1 and gl3 with their `*_warp.c`), over `shared.c` and the stubs of
`tests/refresh/refresh_stubs.c`, and calls the real `Mod_LoadFaces` on a crafted face lump, built with
ASAN and UBSAN by `tests/refresh/build.sh`. `tests/check-refresh-bounds.sh` runs the three (a
`fast` check). The cases: `lightofs` -1, 0, an exact fit, one byte past, past the lump, 2^30, -2,
INT_MIN, a lump one byte short, no lighting lump; a warp face with a wild `lightofs`; a warp face of
4, 60 (loads), 61 and 100 edges (refused). Both bounds are exercised through the real loaders, so
gl1 and gl3 are covered too (they compile host-side with no GL headers: only the stubs of GL calls
the test never reaches).

Red, on the unfixed loaders (commit `0e1006b4`):

```
gl1:  gl1_warp.c:271:3: runtime error: index 64 out of bounds for type 'vec3_t[64]'
      FAIL !load_face(4, 1) ... !load_face(4, 0) (the lightofs cases)
gl3:  gl3_warp.c:220:3: runtime error: index 64 out of bounds for type 'vec3_t[64]'
soft: FAIL x7 lightofs cases; refresh_bounds_test: 14 checks, 7 failed
```

Green, on the fix: `gl1: 19 checks, 0 failed`, `gl3: 19 checks, 0 failed`, `soft: 14 checks, 0 failed`.

## Left for slice 2

D7 (`Mod_ForName` short file), D8 (`Mod_DecompressVis` and `Mod_ClusterPVS`), D9
(`Mod_NumberLeafs`), D13 (`nexttexinfo`) and D14 (node and submodel face ranges), plus the `int`
`hunkSize` sum: all in `files/models.c` and `files/pvs.c`, which wait for FIX3. D11 is already
done by `Mod_CheckFaceEdges`, except the `numedges` bound D10 now has. Stock maps rendering
unchanged is the orchestrator's check against game data; nothing here ran the game.

## Rework round 1

The correctness review (I1, N3, N4) of `a268129`:

- **I1, the `lightlen` assignment.** The real `Mod_LoadBrushModel` cannot run under the harness stubs
  (every shared loader it calls aborts), and the harness sets `lightlen` itself. So the assignment is
  pinned textually in `tests/check-refresh-bounds.sh`, the way `tests/check-bsp-loader.sh` pins its
  call order: in each of `gl1_model.c`, `gl3_model.c` and `sw_model.c` the line
  `mod->lightlen = header->lumps[LUMP_LIGHTING].filelen;` must exist exactly once, after the
  `Mod_LoadLighting` call and before the `Mod_LoadFaces` call. Mutant: the line deleted from all three
  loaders gives `check-refresh-bounds: src/client/refresh/gl1/gl1_model.c does not set mod->lightlen
  from the lighting lump between Mod_LoadLighting and Mod_LoadFaces` (and the same for gl3 and soft),
  exit 1.
- **N3, several styles.** `styles = {0,1,255,255}`, `lightofs 0`: `lightlen 23` is refused and
  `lightlen 24` loads, in each renderer with its own extents (gl1 and gl3: 21 checks, soft: 16).
- **N4.** `tests/ci-checks.txt` lists `check-refrecord.sh` before `check-refresh-bounds.sh`, as
  `tests/ci-map.txt` does.
