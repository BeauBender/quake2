# FIX17 slice 1: the renderers refuse a warped face with too many edges and light samples outside the lighting lump

Card: FIX17 (#115), audit record `docs/audits/asset-loaders.md`, defects D10 and D12. This slice is
the code each renderer has for itself; what the card still leaves open is at the end.

## What is bounded, and where

| Defect | Site | Rule |
|---|---|---|
| D10 | gl1 `R_SubdivideSurface` (`gl1_warp.c`), gl3 `GL3_SubdivideSurface` (`gl3_warp.c`) | a warped face has 3 to 60 edges, checked before they are copied into `vec3_t verts[64]`; the test in `R_SubdividePolygon` came after the copy |
| D10 | gl1 and gl3 `calcTexinfoAndFacesSize` | a warped face of more than 60 edges is counted like any other. The function returned 0 for it, so the hunk had no room for the faces and `Hunk_Alloc` ended the program (`Sys_Error`) before the refusal |
| D12 | gl1, gl3 and soft `Mod_LoadFaces` | `Mod_LightRun` decides what a face's `lightofs` is worth; the rule is in the next section |

- Every refusal is `Com_Error(ERR_DROP)`: the map is dropped and the program goes on.
- The rules are in `src/client/refresh/files/surfbounds.h`, one copy for the three renderers. Each
  `Mod_LoadBrushModel` keeps the lump's length in `lightlen` of its own `model_t`, which is internal to
  the renderer and not part of `ref.h`.
- The software renderer does not cut warped faces, so it has no D10.
- `ref_metal` has the D10 rule already: `RM_SubdivideSurface` (`rm_warp.c`) refuses fewer than 3 or more
  than `RM_WARP_MAX_VERTS` (60) edges before its copy, and its hunk size does not depend on the edge count.
  For D12 its `Mod_LoadFaces` (`rm_model.c`) calls `rm_lm_samples_ok`, which keeps the reads inside the
  lump but refuses maps that are valid: a map without a light pass, and a small lit map with a large sky
  face. That fault is on `main` and is a card of its own, #1527.
- `firstedge + numedges` against the surfedge lump (D11) is bounded for all four renderers by the shared
  `Mod_CheckFaceEdges` (`files/models.c`), which runs before any lump is read; its cases are in
  `tests/unit/test_bspgraph.c`.

## The rule for the light samples

A map is refused only when a renderer would read a face's samples outside the lump. The run of a face is
`3 * smax * tmax * nstyles` bytes from `lightofs`, with `smax = (extents[0] >> 4) + 1`, `tmax` the same from
`extents[1]`, and `nstyles` the styles before the first 255, at most 4.

| The face | Its samples |
|---|---|
| any face of a map without a lighting lump, whatever its offset | none |
| `lightofs` is -1, or the face is warped | none |
| the run fits | at `lightofs` |
| a sky face whose run does not fit | none |
| any other face whose run does not fit | the map is refused |

**Who reads `samples`.**

| Reader | gl1 | gl3 | soft |
|---|---|---|---|
| light map build | `R_BuildLightMap`, at load and each frame a light style changes; never for a sky, translucent or warped face | `GL3_BuildLightMap`, at load; the same faces | `R_BuildLightMap`, through the surface cache (`D_CacheSurface`): every face but a warped or flowing one and the world's sky; a sky face of a submodel gets there |
| light point | `R_LightPoint` | `GL3_LightPoint` | `R_LightPoint` |
| dynamic lights | not from `samples` | in the shader | not from `samples` |

The light point passes over a warped face, and over a sky face only with `r_fixsurfsky` on, which is off
by default. So a sky face's samples are read, and one whose run fits keeps them. A face without samples is
full bright in gl1 and gl3. In soft a map without a lump is full bright too, and in a lit map a face without
samples has dynamic light only.

**What the compilers write**, from the public sources of `qbsp3` and `qrad3`, `q2tools-220` and
`ericw-tools`:

| | No light pass | Sky, after the light pass | Warped, after it | `SURF_NODRAW`, after it | Skip and hint |
|---|---|---|---|---|---|
| `qbsp3`, `qrad3` | offset 0, styles 0 0 0 0 | left at that | left at that | lit | no face |
| `q2tools-220` | offset 0, styles 0 0 0 0 | offset -1 | offset -1 | no face | no face |
| `ericw-tools` | offset -1, styles 255 | lit; -1 with a light grid | lit | no face, or offset -1 | no face, or offset -1 |

- A light tool that lights a face fills the styles it does not use with 255.
- A face of a trigger's submodel is lit like any other; `ericw-tools` gives the `trigger` texture -1.
- `qbsp3` cuts every face to 240 units but a sky face or a warped one. A sky face of 1024 by 1024 units
  with four styles asks for 50,700 bytes from offset 0, and a small map's lump is shorter.
- If some other tool leaves a face that is not sky at offset 0 with four styles 0, its run is at most
  3,468 bytes (256 by 256 units), so it fits in the lump of any map but a tiny one.

**The software renderer** raises an extent of 0 to 16 (`CalcSurfaceExtents`, one cache block at least), so
it reads two rows where the light tool wrote one. The run is bounded with the extents from before that, as
in gl1 and gl3, and `SW_LIGHT_ROOM` (204) zero bytes stand behind the lump for the second row: at most 17
samples of 3 bytes for each of 4 styles, since a face other than sky is at most 256 units. A sky face may be
of any size, so its run must fit with the raised extents, or it has no samples. Its `R_LightPoint` starts
from black, since a face without samples sets no colour.

**What stays refused though a compiler wrote it:** a light tool that computes with more precision than the
renderers' `float` can round a face's extent the other way at a multiple of 16. The renderer then reads a row
the tool did not write; for the last face of the lump that row is outside it. No stock map has such a face.

## Test

`tests/unit/facebounds.h` builds a whole map in memory (64 faces of one to four kinds; the plain one has 12
light bytes a style) and hands it to the real `Mod_LoadBrushModel` of each renderer. `test_gl1_model.c`, `test_gl3_model.c` and
`test_sw_model.c` include their loader whole, the first two their `*_warp.c` too, and stub what these
draw with. The suite links the real shared loaders and the real hunk.

- `<gl1|gl3|sw>_model_refuses_light_samples_outside_the_lump`: 7 maps that load (`-1`, an exact fit for 1, 2
  and 4 styles, a face with no style at the lump's end, a warped face with a wild offset) and 10 that are
  refused (1 byte past, past the lump, `INT_MAX`, `-2`, `INT_MIN`, a lump 1 byte short for 1, 2 and 4
  styles, for a `SURF_NODRAW` face and for a face of one row).
- `<gl1|gl3|sw>_model_loads_a_map_that_was_never_lit`: no lump, with the offsets 0, -1, 500 and -2.
- `<gl1|gl3|sw>_model_loads_a_sky_face_without_samples`: a lit face and a sky face of 1024 by 1024 units over
  a lump of 12 bytes; a lit sky face keeps its samples; a sky face of one row, where soft reads two.
- `<gl1|gl3|sw>_model_loads_a_narrow_face_at_the_end_of_the_lump`: 0 by 256 and 256 by 0 units, four styles.
- `<gl1|gl3|sw>_model_loads_all_unlit_faces_of_a_map_that_was_never_lit` and
  `..._loads_sky_and_narrow_faces_in_one_lit_map`: a plain, a sky, a warped and a narrow face in one map,
  before the light pass and after it.
- `<gl1|gl3>_model_refuses_a_warped_face_of_too_many_edges`: 4 and 60 edges load, 61 and 128 are refused.

For each face with samples the cases also check that what the renderer reads, with the extents it keeps, is the
lump and then zeroes before the next allocation on the hunk.

Run them with `make test TEST_ARGS=_model_refuses` and `make test TEST_ARGS=_model_loads`. The gate runs
the suite with and without ASAN and UBSAN (`tests/check-unit-sanitizers.sh`).

The same cases against the five loader files of `main` at `267d27d55`:

```
gl1, gl3, soft light samples:  FAIL expected Com_Error(ERR_DROP) from Mod_LoadBrushModel(...)
gl1 warped face:               Sys_Error: Hunk_Alloc: overflow 9984 > 1647
gl3 warped face:               Sys_Error: Hunk_Alloc: overflow 7424 > 1647
```

The `loads` cases against the first form of the rule, at `d0bd5b34`, which refused every run that does not
fit (gl1 and gl3 already loaded the narrow face):

```
never lit, all three:          surface 0 has its light samples at 0, outside the 0 bytes of light data
sky, all three:                surface 1 has its light samples at 0, outside the 12 bytes of light data
narrow, soft:                  surface 1 has its light samples at 12, outside the 216 bytes of light data
all in one unlit map, all:     surface 0 has its light samples at 0, outside the 0 bytes of light data
all in one lit map, all:       surface 1 has its light samples at 0, outside the 216 bytes of light data
```

Each change taken back alone fails its case:

| Taken back | Result |
|---|---|
| the edge bound before the copy (gl1, gl3) | `gl1_warp.c:278:3: runtime error: index 64 out of bounds for type 'vec3_t[64]'`, and `gl3_warp.c:227:3` |
| the `lightlen` assignment (gl1, gl3, soft) | a lit face has no samples |
| "no lump, no samples" | an unlit map is refused |
| "-1 is no samples", "a warped face has none" | such a face refuses the map |
| "a sky face that does not fit has none" | the lit map with the large sky is refused |
| the samples of a sky face that fits | they are gone |
| the refusal of any other face | no `ERR_DROP` for the 10 maps |
| soft: the extents from before the clamp | the narrow face refuses the map |
| soft: the room behind the lump, or 192 bytes of it in place of 204 | the read passes the start of the planes |
| soft: the raised extents for a sky face | a sky face of one row keeps samples it has no room for |
| the count of a face of more than 60 edges (gl1, gl3) | `Sys_Error: Hunk_Alloc: overflow` |

## Runs

On `51451fb1`, which has the rule as it is above; what follows it changes only `doc/` and `docs/`.

- `make test`: 1079 tests, 0 failed.
- `make client game ref_gl1 ref_gl3 ref_soft ref_metal`: no warning in a renderer file.
- Every stock map loaded in one engine, one after the other: `soft` 47 of 47, `gl1` 47 of 47 (in
  two runs), no refusal and no other error.

On `509bde39`, the merge with the lane ahead (FIX40), which still had the first form of the rule:

- Renderer pins, scenario `world`, the lane ahead's renderer against this one under the same engine, every
  frame compared at threshold 0:

  | Renderer | `demo1.dm2` | `demo2.dm2` |
  |---|---|---|
  | `soft` | 23 frames equal | 21 frames equal |
  | `gl1` | 23 frames equal in two of four pairs of records; in the other two, 22 | 21 frames equal |

  In the unequal pairs frame 0 differs. The lane ahead's own four records of that frame are not all equal
  either, and both sides draw the same two pictures of it, so the difference is from run to run.
- The same 47 stock maps loaded in `soft` and `gl1`. That form refused every run that does not fit, so each
  face of those maps fits, in soft with the raised extents too. The rule gives such a face the same samples,
  and the pins were not run again.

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
