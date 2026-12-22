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

A map is refused only when no light tool can have written a face's samples where its offset says. The run of a
face is `3 * smax * tmax * nstyles` bytes from `lightofs`, with `smax = (extents[0] >> 4) + 1`, `tmax` the same
from `extents[1]`, and `nstyles` the styles before the first 255, at most 4.

| The face | Its samples |
|---|---|
| any face of a map without a lighting lump, whatever its offset | none |
| `lightofs` is -1, or the face is warped | none |
| the run fits with each extent 32 units less, but not less than 0 | at `lightofs` |
| a sky face whose run does not fit even so | none |
| any other face whose run does not fit even so | the map is refused |

**Why 32 units.** A light tool and a renderer compute the extents from the same numbers: the smallest texture
coordinate of the corners is floored to a block of 16 units and the largest is ceiled. They need not round the
coordinate alike. clang fuses the sum by itself (the `Makefile` turns that off for gcc only), and other tools
use plain `float`, `double` or x87. Two such values of one corner are far less than a block apart, so each end can
differ by one block and no more: the renderer's extent is at most 32 units larger than the tool's. That
happens when a corner is on the edge of a block, so mostly for brushes that were turned with their texture, and
it matters when the face is the last one of the lump. Such a face is drawn as before the slice, except that the
samples it reads past the lump are 0 now; they were up to 31 zero bytes and then the map's planes.

**The room behind the lump.** Each renderer keeps `MOD_LIGHT_ROOM` zero bytes behind the light data, for what it
reads of such a face past the lump's end. A face of n by m samples was written with n - 2 by m - 2 at least, so a
style lacks at most `2 * n + 2 * m - 4` samples. An extent is a short, so n and m are at most 2048, which gives
8,188 samples of 3 bytes for each of 4 styles: 98,256 bytes. That holds for a sky face of any size too, and for
the extent that soft raises from 0 to 16 (2 rows read, 1 written). So the rule is the whole bound, with no
second check of the size. A face that a compiler cut to 240 units needs 816 of them (18 by 18 samples for 16 by 16).

**Who reads `samples`.**

| Reader | gl1 | gl3 | soft |
|---|---|---|---|
| light map build | `R_BuildLightMap`, at load and each frame a light style changes; never for a sky, translucent or warped face | `GL3_BuildLightMap`, at load; the same faces | `R_BuildLightMap`, through the surface cache (`D_CacheSurface`): every face but a warped or flowing one and the world's sky; a sky face of a submodel gets there |
| light point | `R_LightPoint` | `GL3_LightPoint` | `R_LightPoint` |
| dynamic lights | not from `samples` | in the shader | not from `samples` |

The light point passes over a warped face, and over a sky face only with `r_fixsurfsky` on, which is off
by default. So a sky face's samples are read, and one whose run fits keeps them. A face without samples is
full bright in gl1 and gl3. In soft a map without a lump is full bright too, and in a lit map a face without
samples has dynamic light only. The light point is black over a face without samples, in all three; it was the
colour of the light point before it in gl1 and gl3, and an unset one in soft.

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

## Test

`tests/unit/facebounds.h` builds a whole map in memory (64 faces of one to four kinds; the plain one has 12
light bytes a style) and hands it to the real `Mod_LoadBrushModel` of each renderer. `test_gl1_model.c`,
`test_gl3_model.c` and `test_sw_model.c` include their loader and their `*_light.c` whole, the first two their
`*_warp.c` too, and stub what these draw with. The suite links the real shared loaders and the real hunk.

- `<gl1|gl3|sw>_model_refuses_light_samples_outside_the_lump`: maps that load (`-1`, an exact fit for 1, 2 and 4
  styles, a face with no style at the lump's end, a warped face with a wild offset); the last run that is taken
  and, one byte further or one byte shorter, the first that is refused, for 1, 2 and 4 styles, a face of 64 by
  64 units, a face of one row and a `SURF_NODRAW` face; and what is refused far outside (past the lump, `INT_MAX`,
  `-2`, `INT_MIN`).
- `<gl1|gl3|sw>_model_loads_turned_faces_a_light_tool_rounded_otherwise`: a face of 64 by 48 units turned by 60
  degrees, 5 by 5 samples for a tool in plain `float` and 5 by 6 for a loader that clang built; and a face that
  is larger at both ends of one axis, 2 by 15 samples for the tool and 4 by 15 for the loader. Each is the last
  face of a lump of the tool's size.
- `light_run_never_reads_past_the_room_behind_the_lump`: the rule alone, for every extent of a short on one axis
  and seven on the other: the shortest lump that is taken, one byte less, and the most that is read past it,
  which is `MOD_LIGHT_ROOM`.
- `<gl1|gl3|sw>_light_point_over_a_face_without_samples_is_black`: after a light point over a lit face.
- `<gl1|gl3|sw>_model_loads_a_map_that_was_never_lit`: no lump, with the offsets 0, -1, 500 and -2.
- `<gl1|gl3|sw>_model_loads_a_sky_face_without_samples`: a lit face and a sky face of 1024 by 1024 units over
  a lump of 12 bytes; a lit sky face keeps its samples; a sky face of one row, where soft reads two, with a
  lump of its size, of the smallest that is taken, and of one byte less.
- `<gl1|gl3|sw>_model_loads_a_narrow_face_at_the_end_of_the_lump`: 0 by 256 and 256 by 0 units, four styles.
- `<gl1|gl3|sw>_model_loads_all_unlit_faces_of_a_map_that_was_never_lit` and
  `..._loads_sky_and_narrow_faces_in_one_lit_map`: a plain, a sky, a warped and a narrow face in one map,
  before the light pass and after it.
- `<gl1|gl3>_model_refuses_a_warped_face_of_too_many_edges`: 4 and 60 edges load, 61 and 128 are refused.

For each face with samples the cases also check that what the renderer reads, with the extents it keeps, ends
before the next allocation on the hunk, and that there are `MOD_LIGHT_ROOM` bytes behind the lump, all 0.

Run them with `make test TEST_ARGS=_model_`, `TEST_ARGS=_light_point_` and `TEST_ARGS=light_run`. The gate runs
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

The turned faces, the first refused byte and the light point against the second form of the rule, at `a8f9eddb`,
which bounded the run with the renderer's own extents:

```
turned, all three:             surface 0 has its light samples at 0, outside the 75 bytes of light data
last run taken, all three:     surface 0 has its light samples at 9, outside the 12 bytes of light data
light point, gl1 and gl3:      check failed: color[0] == 0 && color[1] == 0 && color[2] == 0
```

Each of these changes taken back alone fails its case:

| Taken back | Result |
|---|---|
| the edge bound before the copy (gl1, gl3) | `gl1_warp.c:278:3: runtime error: index 64 out of bounds for type 'vec3_t[64]'`, and `gl3_warp.c:227:3` |
| the `lightlen` assignment (gl1, gl3, soft) | a lit face has no samples |
| "no lump, no samples" | an unlit map is refused |
| "-1 is no samples", "a warped face has none" | such a face refuses the map |
| "a sky face that does not fit has none" | the lit map with the large sky is refused |
| the samples of a sky face that fits | they are gone |
| the refusal of any other face | no `ERR_DROP` for a lit face outside the lump |
| the 32 units, for 0 or for 16 | the turned faces refuse the map: the first one, or the one that is larger at both ends |
| the 32 units, for 48 | no `ERR_DROP` one byte past the last run that is taken |
| a negative extent stays negative | it is taken as 0 |
| the room behind the lump (gl1, gl3, soft) | there are not `MOD_LIGHT_ROOM` bytes before the planes |
| one sample of the room | a face reads 3 bytes more than there are |
| the black start of the light point (gl1, gl3, soft) | the colour of the light point before it |
| the count of a face of more than 60 edges (gl1, gl3) | `Sys_Error: Hunk_Alloc: overflow` |

One line has no case: the room's part in the sum of the hunk's size. Each renderer adds 1 MB (soft) or 5 MB (gl1,
gl3) to that sum, so a load does not fail without it.

## The rule against a model of the light tools

A program outside the repository made 2,000,000 random rectangular faces: a quarter upright, the rest turned about
the vertical or any axis, with the texture along their edges as a brush turned with its texture has, scales
0.25 to 4, up to 240 units of texture, 1 to 4 styles. Each was the last lit face of a lump of exactly the size that a
light tool writes, with the tool's extents in five roundings. The loaders' extents came from the real extent
functions of gl1, gl3 and soft, the verdict from the real `Mod_LightRun`, and the address sanitizer watched the
reads in a buffer of the lump and `MOD_LIGHT_ROOM` bytes. The three renderers gave the same numbers:

| The tool's sum | Refused before, clang's build | Refused before, without fusing | Refused now |
|---|---|---|---|
| fused as clang does it | 0 | 134,761 (6.7%) | 0 |
| fused in the other order | 128,739 (6.4%) | 134,819 (6.7%) | 0 |
| plain `float` | 100,450 (5.0%) | 0 | 0 |
| `double` | 20,018 (1.0%) | 33,673 (1.7%) | 0 |
| `double` rounded to `float` | 96,004 (4.8%) | 121,138 (6.1%) | 0 |

- "Before" is the rule at `a8f9eddb`. Upright faces were among the refused ones, at scales that `float` does not hold,
  such as 0.75.
- No extent differed by more than 32 units. The most read past the lump was 696 bytes, all of them 0, and
  nothing was read past the room.
- 4,000,000 more faces had random extents up to the largest short, sky or not, with offsets and lumps mostly
  within 3 bytes of the smallest run: each verdict was that of the rule above, and the most read past the
  lump was 98,256 bytes, the whole room.
- It is a model of the tools' formula. No light tool was run.

## Runs

On `4535cdac`, which has the rule as it is above; what follows it changes only `doc/` and `docs/`.

- `make test`: 1086 tests, 0 failed.
- `make client game ref_gl1 ref_gl3 ref_soft`: no warning in a renderer file.
- Every stock map loaded, one after the other: `soft` 47 of 47, `gl1` 47 of 47 (in two engines side by side), no
  refusal and no other error.
- The faces of those 47 maps, counted in soft's `Mod_LoadFaces`: 412,296, of them 8,657 warped and 4,815 sky.
  Every one that is not warped has samples, none has the offset -1, and no run passes the end of its lump, with soft's
  raised extents too. So no stock face is treated otherwise than before the slice, no light point can meet a
  stock face without samples, and the pins were not run again.

On `509bde39`, the merge with the lane ahead (FIX40), which still had the first form of the rule:

- Renderer pins, scenario `world`, the lane ahead's renderer against this one under the same engine, every
  frame compared at threshold 0:

  | Renderer | `demo1.dm2` | `demo2.dm2` |
  |---|---|---|
  | `soft` | 23 frames equal | 21 frames equal |
  | `gl1` | 23 frames equal in two of four pairs of records; in the other two, 22 | 21 frames equal |

  In the unequal pairs frame 0 differs. The lane ahead's own four records of that frame are not all equal
  either, and both sides draw the same two pictures of it, so the difference is from run to run.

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
- **The extents themselves**, a card of its own: a renderer that rounds otherwise than the light tool takes a wrong
  width or height for a turned face's light map, so its light is skewed. In soft such a face of 240 units can also come
  out as more than 256, which `CalcSurfaceExtents` refuses ("Bad surface extents"), as it did before the slice.
- **A submodel's sky face in soft**, open: `R_RenderBmodelFace` draws it from the surface cache like any other face, and
  `CalcSurfaceExtents` does not hold a sky face to 256 units, so a wider one seen from close by ends in
  `ERR_FATAL` ("bad cache width", `D_SCAlloc`). By trace, not run.
- **`ref_metal`** refuses the turned face too, for the same reason: a card of its own.
