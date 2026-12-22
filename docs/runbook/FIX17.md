# FIX17 slice 1: the renderers refuse a warped face with too many edges and light samples outside the lighting lump

Card: FIX17 (#115), audit record `docs/audits/asset-loaders.md`, defects D10 and D12. This slice is
the code each renderer has for itself; what the card still leaves open is at the end.

## What is bounded, and where

| Defect | Site | Rule |
|---|---|---|
| D10 | gl1 `R_SubdivideSurface` (`gl1_warp.c`), gl3 `GL3_SubdivideSurface` (`gl3_warp.c`) | a warped face has 3 to 60 edges, checked before they are copied into `vec3_t verts[64]`; the test in `R_SubdividePolygon` came after the copy |
| D10 | gl1 and gl3 `calcTexinfoAndFacesSize` | a warped face of more than 60 edges is counted like any other. The function returned 0 for it, so the hunk had no room for the faces and `Hunk_Alloc` ended the program (`Sys_Error`) before the refusal |
| D12 | gl1, gl3 and soft `Mod_LoadFaces` | `lightofs + 3 * smax * tmax * nstyles <= ` the lighting lump's length, with `smax = (extents[0] >> 4) + 1`, `tmax` the same from `extents[1]`, and `nstyles` the styles before the first 255, at most 4: what `R_BuildLightMap` and `R_LightPoint` read. `-1` stays "no light data". A warped face gets no samples, since nothing reads them |

- Every refusal is `Com_Error(ERR_DROP)`: the map is dropped and the program goes on.
- The rules are in `src/client/refresh/files/surfbounds.h`, one copy for the three renderers. Each
  `Mod_LoadBrushModel` keeps the lump's length in `lightlen` of its own `model_t`, which is internal to
  the renderer and not part of `ref.h`.
- The software renderer does not cut warped faces, so it has no D10.
- `ref_metal` has both rules already: `RM_SubdivideSurface` (`rm_warp.c`) refuses fewer than 3 or more
  than `RM_WARP_MAX_VERTS` (60) edges before its copy, and `Mod_LoadFaces` (`rm_model.c`) calls
  `rm_lm_samples_ok`. Its hunk size does not depend on the edge count.
- `firstedge + numedges` against the surfedge lump (D11) is bounded for all four renderers by the shared
  `Mod_CheckFaceEdges` (`files/models.c`), which runs before any lump is read; its cases are in
  `tests/unit/test_bspgraph.c`.

## Test

`tests/unit/facebounds.h` builds a whole map in memory (64 equal faces, 12 light bytes a style) and hands
it to the real `Mod_LoadBrushModel` of each renderer. `test_gl1_model.c`, `test_gl3_model.c` and
`test_sw_model.c` include their loader whole, the first two their `*_warp.c` too, and stub what these
draw with. The suite links the real shared loaders and the real hunk.

- `<gl1|gl3|sw>_model_refuses_light_samples_outside_the_lump`: 8 maps that load (`-1`, an exact fit for 1, 2
  and 4 styles, a face with no style at the lump's end, a warped face with a wild offset) and 9 that are
  refused (1 byte past, past the lump, `INT_MAX`, `-2`, `INT_MIN`, a lump 1 byte short for 1, 2 and 4
  styles, no lump).
- `<gl1|gl3>_model_refuses_a_warped_face_of_too_many_edges`: 4 and 60 edges load, 61 and 128 are refused.

Run them with `make test TEST_ARGS=_model_refuses`. The gate runs the suite with and without ASAN and
UBSAN (`tests/check-unit-sanitizers.sh`).

The same cases against the five loader files of `main` at `267d27d55`:

```
gl1, gl3, soft light samples:  FAIL expected Com_Error(ERR_DROP) from Mod_LoadBrushModel(...)
gl1 warped face:               Sys_Error: Hunk_Alloc: overflow 9984 > 1647
gl3 warped face:               Sys_Error: Hunk_Alloc: overflow 7424 > 1647
```

Each change taken back alone fails its case:

| Taken back | Result |
|---|---|
| the edge bound before the copy (gl1, gl3) | `gl1_warp.c:278:3: runtime error: index 64 out of bounds for type 'vec3_t[64]'`, and `gl3_warp.c:227:3` |
| the `lightlen` assignment (gl1, gl3, soft) | the first lit map is refused |
| the count of a face of more than 60 edges (gl1, gl3) | `Sys_Error: Hunk_Alloc: overflow` |

## Runs

On `509bde39`, the merge with the lane ahead (FIX40); what follows it changes only `docs/runbook/`.

- `make test`: 1064 tests, 0 failed.
- `make client game ref_gl1 ref_gl3 ref_soft ref_metal`: no warning in a renderer file.
- Renderer pins, scenario `world`, the lane ahead's renderer against this one under the same engine, every
  frame compared at threshold 0:

  | Renderer | `demo1.dm2` | `demo2.dm2` |
  |---|---|---|
  | `soft` | 23 frames equal | 21 frames equal |
  | `gl1` | 23 frames equal in two of four pairs of records; in the other two, 22 | 21 frames equal |

  In the unequal pairs frame 0 differs. The lane ahead's own four records of that frame are not all equal
  either, and both sides draw the same two pictures of it, so the difference is from run to run.
- Every stock map loaded in one engine, one after the other: `soft` 47 of 47, `gl1` 47 of 47 (in
  two runs), no refusal and no other error.

## What the card still leaves open

- **D7**, open: `Mod_ForName` reads the first 4 bytes of a file that may hold 1 or 2.
- **D8**, closed on `main`: `Mod_DecompressVis` stops at the row, the buffer and the lump's end (`files/pvs.c`).
- **D9**, closed on `main` by FIX43: `Mod_CheckNodeTree` refuses a node with two parents.
- **D13**, closed on `main`: `Mod_CheckLumps` bounds `nexttexinfo` and refuses a chain that never ends.
- **D14**, half open: `Mod_CheckNodes` bounds a node's faces and model 0's head node. A submodel's
  `firstface` and `numfaces`, and a negative `headnode` of a submodel, are still taken as they are.
- **The hunk size**, open: it is summed in `int` with no limit. `calcTexinfoAndFacesSize` (gl1, gl3) also
  still returns 0 for a texinfo number out of range, so that map ends the program (`Sys_Error`) where
  `Mod_LoadFaces` would refuse it.
