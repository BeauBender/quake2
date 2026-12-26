# FIX17 slice 1: the renderers refuse a warped face with too many edges and light samples outside the lighting lump

Card: FIX17 (#115), audit record `docs/audits/asset-loaders.md`, defects D10 and D12. This slice is
the code each renderer has for itself; what the card still leaves open is at the end.

The parts up to "The last slice" are of the time of slice 1. gl1, gl3 and soft, which they name, have left the tree since
([TASK382](TASK382.md)); Metal is the only renderer.

## What is bounded, and where

| Defect | Site | Rule |
|---|---|---|
| D10 | gl1 `R_SubdivideSurface` (`gl1_warp.c`), gl3 `GL3_SubdivideSurface` (`gl3_warp.c`) | a warped face has 3 to 60 edges, checked before they are copied into `vec3_t verts[64]`; the test in `R_SubdividePolygon` came after the copy |
| D10 | gl1 and gl3 `calcTexinfoAndFacesSize` | a warped face of more than 60 edges is counted like any other. The function returned 0 for it, so the hunk had no room for the faces and `Hunk_Alloc` ended the program (`Sys_Error`) before the refusal |
| D10 | gl1 and gl3 `R_SubdividePolygon` | the two sides of a cut have room for 90 vertices, the most that 60 give; a side of more than 60 is refused at the next call, as before |
| D10 | gl1 and gl3 `R_BoundPoly` | a warped face that lies wholly beyond 9999 units on an axis is cut in the end; it was cut at the same place until the stack was gone |
| like D10 | soft `R_BuildPolygonFromSurface`, `R_ClipPolyFace` (`sw_poly.c`) | a translucent face has at most 128 edges, checked before they are copied, and a plane of the view has room for the 192 points it can make of them |
| like D10 | soft `R_DrawPoly` (`sw_poly.c`) | the two edges of a translucent polygon fill in no more rows than the view has |
| D12 | gl1, gl3 and soft `Mod_LoadFaces` | `Mod_LightRun` decides what a face's `lightofs` is worth; the rule is in the section after the next |
| D12 | gl1, gl3 and soft light point | `Mod_LightCoords` finds the sample, or that the point is not on the face, without an `int` overflow |

- Every refusal is `Com_Error(ERR_DROP)`: the map is dropped and the program goes on.
- The rules are in `src/client/refresh/files/surfbounds.h`, one copy for the renderers. Each
  `Mod_LoadBrushModel` keeps the lump's length in `lightlen` of its own `model_t`, which is internal to
  the renderer and not part of `ref.h`.
- `ref_metal` has the D10 rule already: `RM_SubdivideSurface` (`rm_warp.c`) refuses fewer than 3 or more
  than `RM_WARP_MAX_VERTS` (60) edges before its copy, and its hunk size does not depend on the edge count.
  For D12 it uses the same rule and the same room behind the light data since [FIX477](FIX477.md).
- `firstedge + numedges` against the surfedge lump (D11) is bounded for all four renderers by the shared
  `Mod_CheckFaceEdges` (`files/models.c`), which runs before any lump is read; its cases are in
  `tests/unit/test_bspgraph.c`.

## Faces with many edges

**How many a plane can make.** A side of a cut gets the vertices that are on it and one for each edge that
crosses. An edge that crosses ends on both sides and a vertex has two edges, so of n vertices, p of them on the
side, at most `2 * min(p, n - p)` edges cross. The most is 1.5 n, when the corners are on the two sides in turn. A
convex face gets n + 1 at most.

**gl1 and gl3** cut a warped face into pieces of 64 units. Each call takes 60 vertices at most, so 90 on a side are
enough for every depth of the recursion. A piece of 61 to 90 is refused with `ERR_DROP` at the next call. That was so
before too, but from 44 edges on a side could be written past its 64 vertices first. A face that loaded before
loads now, and gets the same pieces.

**soft** cuts no warped face, but it draws every translucent one (`SURF_TRANS33`, `SURF_TRANS66`) as a polygon of its
own: warped, flowing or plain, of the world or of a submodel. `R_BuildPolygonFromSurface` copies its edges, the four
planes of the view cut it, and after each plane more than 68 points are refused ("too many points").

- The bound on the copy is where the face is drawn, not in the loader, so a map with such a face still loads, and
  plays until the face is in view. The edges were copied without a count, into 70 points, and the first plane's
  distances were written to the stack.
- The bound is 128 and not 70, so that no face that was drawn is lost. A face of 71 edges and more can come to 68 or fewer
  after the first plane. In a scratch build at `-O2`, half of a square was drawn right with 70 edges, wrong with 71 to 73,
  and with 74 the program ended (`SIGABRT`, the stack check). It is drawn right with all of them up to 128 now.
- `R_DrawPoly` has a span for each row of the view. A polygon that is not convex can come down the view more than once, and
  its spans went past the end of that array. Where the right edge had more rows than the left one, spans of an earlier
  polygon were drawn. Both edges stop at the end of the array now, and the right one where the left one did.
- `R_DrawAlphaSurfaces` takes the list of the faces before it draws them. A refusal left the list as it was, so the first
  frame of the next map had faces of the map before it.

**What compilers write.** `qbsp3` and `q2tools-220` split a face at 20 edges (`MAXEDGES`). `ericw-tools` sets no limit
for Quake II (`maxedges` is 0), so a large sheet of water in a map it built can have more than any of these bounds.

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

**Not the usual rule.** For untrusted input the repository's rule is to refuse a bad value and not to go on with partial
data. Here a run that does not fit is accepted in two cases: a lit face within the 32 units, whose missing samples are
read as 0 from the room behind the lump, and a sky face, which gets no samples. Compilers write maps with both, so to refuse
them would lose valid maps, and nothing is read outside the lump and the room in either.

**Why 32 units.** A light tool and a renderer compute the extents from the same numbers: the smallest texture
coordinate of the corners is floored to a block of 16 units and the largest is ceiled. They need not round the
coordinate alike. The loaders sum in plain `float` as id's `qrad3` does, since [FIX475](FIX475.md); until then clang
fused their sum. Today's tools round a wider sum once. Two such values of one corner are far less than a block apart,
so each end can differ by one block and no more: the renderer's extent is at most 32 units larger than the tool's. That
happens when a corner is on the edge of a block, so mostly for brushes that were turned with their texture, and
it matters when the face is the last one of the lump. Such a face is drawn as before the slice, except that the
samples it reads past the lump are 0 now; they were up to 31 zero bytes and then the map's planes.

**The room behind the lump.** Each renderer keeps `MOD_LIGHT_ROOM` zero bytes behind the light data, for what it
reads of such a face past the lump's end. A face of n by m samples was written with n - 2 by m - 2 at least, so a
style lacks at most `2 * n + 2 * m - 4` samples. An extent is a short, so n and m are at most 2048, which gives
8,188 samples of 3 bytes for each of 4 styles: 98,256 bytes. That holds for a sky face of any size too, and for
the extent that soft raises from 0 to 16 (2 rows read, 1 written). So the rule bounds the whole run of a face, with no
second check of the size. A face that a compiler cut to 240 units needs 816 of them (18 by 18 samples for 16 by 16).

**Who reads `samples`.**

| Reader | gl1 | gl3 | soft |
|---|---|---|---|
| light map build | `R_BuildLightMap`, at load and each frame a light style changes; never for a sky, translucent or warped face | `GL3_BuildLightMap`, at load; the same faces | `R_BuildLightMap`, through the surface cache (`D_CacheSurface`): every face but a warped or flowing one and the world's sky; a sky face of a submodel gets there, and one that is translucent too |
| light point | `R_LightPoint`, one sample a style | `GL3_LightPoint`, the same | `R_LightPoint`, the same |
| dynamic lights | not from `samples` | in the shader | not from `samples` |

The light point passes over a warped face, in soft over a flowing one too, and over a sky face only with
`r_fixsurfsky` on, which is off by default. So a sky face's samples are read, and one whose run fits keeps them.
A face without samples is full bright in gl1 and gl3. In soft a map without a lump is full bright too, and in a lit
map a face without samples has dynamic light only. The light point is black over a face without samples, in all three;
it was the colour of the light point before it in gl1 and gl3, and an unset one in soft.

**Which sample a light point reads.** The one at the distance of its texture coordinate from `texturemins`, in blocks
of 16 units, if that is 0 to `extents` on both axes. The coordinate comes from the map's numbers and `texturemins` is a
short that may have wrapped, so in `int` the difference could wrap to a negative number, which passed the test and
became an index far before the lump. `Mod_LightCoords` takes it in `long long`, and a coordinate that no `int` holds is on
no face. The truncation is the one there was. `ref_metal` uses it too since FIX477, for `rm_lp_coords`, the same rule.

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
- If some other tool leaves a face that is not sky at offset 0 with four styles 0, its run is
  3,468 bytes for 256 by 256 units, 3,888 for the 272 by 272 that soft takes since [FIX480](FIX480.md), and up to 10,404 for the
  867 samples a style that gl1 takes and 41,616 for the 3,468 of gl3. It still fits in the lump of any map but a tiny one.

## Test

`tests/unit/facebounds.h` builds a whole map in memory (64 faces of one to four kinds; the plain one has 12
light bytes a style) and hands it to the real `Mod_LoadBrushModel` of each renderer. `test_gl1_model.c`,
`test_gl3_model.c` and `test_sw_model.c` include their loader and their `*_light.c` whole, the first two their
`*_warp.c` too and the third `sw_poly.c`, and stub what these draw with. The suite links the real shared loaders and the
real hunk. To reach soft's drawing takes 33 lines of stubs and a view of 32 by 32 pixels, one to a unit.

- `<gl1|gl3|sw>_model_refuses_light_samples_outside_the_lump`: maps that load (`-1`, an exact fit for 1, 2 and 4
  styles, a face with no style at the lump's end, a warped face with a wild offset); the last run that is taken
  and, one byte further or one byte shorter, the first that is refused, for 1, 2 and 4 styles, a face of 64 by
  64 units, a face of one row and a `SURF_NODRAW` face; and what is refused far outside (past the lump, `INT_MAX`,
  `-2`, `INT_MIN`).
- `<gl1|gl3|sw>_model_loads_turned_faces_a_light_tool_rounded_otherwise`: a face of 64 by 48 units turned by 20
  degrees, 5 by 4 samples for `ericw-tools` or `q2tools-220` and 5 by 5 for the loader; and a face that is larger at both
  ends of one axis, 5 by 10 samples for those tools and 7 by 10 for the loader. Each is the last face of a lump of the
  tool's size. (The slice had two others, which a loader that clang built made larger than id's tool did: 60 degrees, 5 by 5
  against 5 by 6, and 2 by 15 against 4 by 15. Since FIX475 the loaders give both the tool's size.)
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
- `<gl1|gl3>_model_refuses_a_warped_face_of_too_many_edges`: 4 and 60 edges load, 61 and 160 are refused. With the
  corners on both sides of the cut in turn, 40 edges load (60 on a side), and 44 and 60 are refused (66 and 90). A square
  20,000 units from the origin on each axis loads, on either side of it.
- `<gl1|gl3|sw>_light_point_reads_no_sample_when_the_coordinate_is_out_of_reach`: a coordinate of 2^31 - 32768 over
  `texturemins` of -32768, on each axis, and for soft 2^31 - 128 over -128; a plain face is lit at the same point.
- `light_coords_are_on_the_face_or_on_none`: the rule alone, in quarters of a unit around a face on both axes, and with
  what no `int` holds: 2^31, -2^31 - 1, 1e30, infinities and a NaN.
- `sw_poly_draws_a_translucent_face_inside_its_arrays`, for a plain, a warped and a flowing face: a square of 4 and of 68
  edges is drawn whole, 69 are refused after the plane; with half of it out of view 70 and 128 edges are drawn and 129 are
  refused; corners on both sides of the plane in turn give 96 and 192 points; and a polygon that comes down the view 34
  times, on its right edge and on its left one.

For each face with samples the cases also check that what the renderer reads, with the extents it keeps, ends
before the next allocation on the hunk, and that there are `MOD_LIGHT_ROOM` bytes behind the lump, all 0.

Run them with `make test TEST_ARGS=_model_`, and with `_light_point_`, `light_run`, `light_coords` and `sw_poly_`. The gate runs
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

The turned faces (those of the slice, the first one by 60 degrees), the first refused byte and the light point against the
second form of the rule, at `a8f9eddb`, which bounded the run with the renderer's own extents:

```
turned, all three:             surface 0 has its light samples at 0, outside the 75 bytes of light data
last run taken, all three:     surface 0 has its light samples at 9, outside the 12 bytes of light data
light point, gl1 and gl3:      check failed: color[0] == 0 && color[1] == 0 && color[2] == 0
```

The faces with many edges and the light point far from `texturemins`, against the renderers at `c4f121e4b`, with ASAN and
UBSAN, each line of the drawing case alone:

```
44 edges in turn, gl1, gl3:    index 64 out of bounds for type 'vec3_t[64]' (gl1_warp.c:196:20, gl3_warp.c:143:20)
20,000 units off, gl1, gl3:    AddressSanitizer: stack-overflow
light point, all three:        signed integer overflow: 2147450880 - -32768 (gl1_light.c:242, gl3_light.c:183, sw_light.c:135)
                               without UBSAN: AddressSanitizer: SEGV, a READ
soft, 128 and 129 edges:       index 71 out of bounds for type 'float[71]' (sw_poly.c:545:3)
soft, 64 edges in turn:        global-buffer-overflow, WRITE of size 20, 0 bytes after 'r_clip_verts'
soft, down the view 34 times:  global-buffer-overflow, 0 bytes after 't_spans', the case's array of spans
soft, 69 edges:                check failed: r_alpha_surfaces == NULL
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
| the room for a side of a cut (gl1, gl3), to 64 or by one | `index 64 out of bounds`, `index 89 out of bounds` |
| the refusal of a side of more than 60 (gl1, gl3) | no `ERR_DROP` for 44 edges in turn |
| the start of the bounds (gl1, gl3), to 9999 | `stack-overflow` |
| soft's bound on the edges, taken away or 129 | `sw_poly.c:551:2: runtime error: index 129 out of bounds for type 'float[129]'` |
| soft's bound on the edges, for 127 | a face of 128 edges is not drawn |
| soft's room for the points of a plane, by one | `global-buffer-overflow`, after `r_clip_verts` |
| the end of the spans, for the left or the right edge | `global-buffer-overflow`, after the spans |
| the right edge's end at the left one's | more pixels than the polygon has |
| the list of faces taken before they are drawn | it is there after the refusal |
| the light point's distance in `long long` | `SEGV` in the three light points |
| the `int` range of the coordinate, for both axes or for t | `1e+30 is outside the range of representable values of type 'long long'` |
| each of the four sides of the face in `Mod_LightCoords` | the rule's case, and for the two far sides the light points |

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
- 3,537,240 more faces had random extents up to the largest short, sky or not, with offsets and lumps mostly
  within 3 bytes of the smallest run: each verdict was that of the rule above, and the most read past the
  lump was 98,256 bytes, the whole room.
- "Refused" is the verdict of `Mod_LightRun`, not whether the map loads: soft refused a few turned faces of 240 units for
  their size ("Bad surface extents", see the open list) until [FIX480](FIX480.md), as it did before the slice.
- It is a model of the tools' formula. No light tool was run.
- The loaders of this table still had their own sum, which clang fused. With the one they share since
  [FIX475](FIX475.md), 1,000,000 turned faces for each of four roundings (fused, plain, `double`, `double` rounded to
  `float`): none refused, no extent more than 32 units larger, and a run at most 720 bytes past the lump.

## The same picture as before

Two programs outside the repository gave the renderers of `c4f121e4b` and these the same random maps:

- 200,000 light points in each of the three renderers, at `-O2` and at `-O0`, over 5,000 faces of 8 to 130 units, half of
  them turned, with random light data: 192,103 lit and 7,897 black, and the same hash of every colour, bit for bit.
- 3,000 warped rectangles of up to 900 units, within 9,300 units of the origin, half of them turned, in gl1 and gl3:
  192,027 pieces with the same bytes.

## Runs

On `65496aa2`, the last commit of the slice that changes a renderer; what follows it changes `doc/`, `docs/` and, so that it
builds in a debug build, `tests/unit/test_gl1_model.c` (`ee7b30c4f`):

- `make test`: 1091 tests, 0 failed.
- `make client game ref_gl1 ref_gl3 ref_soft`: no warning in a renderer file.
- Every stock map loaded, one after the other: `soft` 47 of 47, `gl1` 47 of 47, no refusal and no other error.
- One `make ASAN=1` build of `client game ref_gl1 ref_gl3 ref_soft`, and every stock map loaded and drawn in it for up to
  120 frames, windowed: `soft` 47 of 47, `gl1` 47 of 47 and `gl3` 47 of 47 (these two at 320 by 240, since the host's
  OpenGL is Apple's software one), and `soft` played `demo1.dm2` (688 frames) and `demo2.dm2` (617 frames). The address
  sanitizer reported nothing.
- No stock face has more than 20 edges, none of the 8,657 warped and 4,683 translucent ones either (counted in soft's
  `Mod_LoadFaces`), so the bounds for many edges are far from what the game has.
- Renderer pins, scenario `world`, the renderer of `c4f121e4b` against this one under the same engine, every frame compared
  at threshold 0:

  | Renderer | `demo1.dm2` | `demo2.dm2` |
  |---|---|---|
  | `soft` | 23 frames equal | 21 frames equal |
  | `gl1` | 23 frames equal in three of four pairs of records; in the other, 22 | 21 frames equal in three of four pairs; in the other, 20 |

  In the two unequal pairs frame 0 differs. In both demos the renderer of `c4f121e4b` draws two pictures of that frame
  itself, from run to run, and this one drew none but those.

On `4535cdac`, before the bounds for many edges and the light point's sample:

- `make test`: 1086 tests, 0 failed.
- `make client game ref_gl1 ref_gl3 ref_soft`: no warning in a renderer file.
- Every stock map loaded, one after the other: `soft` 47 of 47, `gl1` 47 of 47 (in two engines side by side), no
  refusal and no other error.
- The faces of those 47 maps, counted in soft's `Mod_LoadFaces`: 412,296, of them 8,657 warped and 4,815 sky.
  Every one that is not warped has samples, none has the offset -1, and no run passes the end of its lump, with soft's
  raised extents too. So no stock face is treated otherwise than before the slice, no light point can meet a
  stock face without samples, and the pins were not run on it.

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

As of slice 1. D7, D14 and the hunk size are closed now: see "The last slice" below.

- **D7**, open: `Mod_ForName` reads the first 4 bytes of a file that may hold 1 or 2.
- **D8**, closed on `main`: `Mod_DecompressVis` stops at the row, the buffer and the lump's end (`files/pvs.c`).
- **D9**, closed on `main` by FIX43: `Mod_CheckNodeTree` refuses a node with two parents.
- **D11**, closed on `main`: `Mod_CheckFaceEdges` (`files/models.c`) bounds a face's edge count, its `firstedge`, each
  surfedge and each edge's vertices, and all four loaders call it before they read a lump.
- **D13**, closed on `main`: `Mod_CheckLumps` bounds `nexttexinfo` and refuses a chain that never ends.
- **D14**, half open: `Mod_CheckNodes` bounds a node's faces and model 0's head node. A submodel's
  `firstface` and `numfaces`, and a negative `headnode` of a submodel, are still taken as they are.
- **The hunk size**, open: it is summed in `int` with no limit. `calcTexinfoAndFacesSize` (gl1, gl3) also
  still returns 0 for a texinfo number out of range, so that map ends the program (`Sys_Error`) where
  `Mod_LoadFaces` would refuse it. And it counts 49,152 bytes for each warped face, while the number of pieces grows with the
  area: 64 warped faces of four edges and 2048 units a side end the program too (`Hunk_Alloc: overflow`).
- **A valid map with a face of very many edges**, open: `ericw-tools` can write one (see above). gl1, gl3 and `ref_metal`
  refuse a warped face of more than 60, and gl1 and gl3 a cut that leaves 61, which a convex face of 60 can come to; soft
  refuses a translucent one that keeps more than 68 points after a plane. That was so before the slice.
- **A submodel's face in soft**, closed by [FIX480](FIX480.md): `R_DrawSolidClippedSubmodelPolygons` (`sw_bsp.c`) copied
  the edges of a face into `bedges[1000]` without a count, so one of more than 1000 was written past it.
- **The extents themselves**, closed by [FIX475](FIX475.md) (#1530) for maps lit as id's were: the renderers compute them as
  `qrad3` does, which is right for every lit face of the stock maps. For maps from `ericw-tools` and `q2tools-220`, which
  round otherwise, a turned face can still get a wrong width or height, so its light is skewed. On real maps that is
  one lit face in 4,900 (#1539, closed as not planned).
- **A turned face of 240 units in soft**, closed by [FIX480](FIX480.md) (#1535): it can come out as more than 256, which
  `CalcSurfaceExtents` refused ("Bad surface extents"), as it did before the slice.
- **A submodel's sky face in soft**, closed by [FIX480](FIX480.md): `R_RenderBmodelFace` drew it from the surface cache
  like any other face, and
  `CalcSurfaceExtents` does not hold a sky face to 256 units, so a wider one seen from close by ended in
  `ERR_FATAL` ("bad cache width", `D_SCAlloc`). A sky face that is translucent too got there from the world as well.

## The last slice: Metal alone

It was made for four renderers and landed when Metal was the only one, so it is what Metal needs. New are three
rules in `src/client/refresh/files/models.c`; each refusal is an `ERR_DROP` with a message, before a lump is loaded:

- `Mod_CheckNodes` refuses a submodel whose faces are not all in the faces lump, or whose head is neither a node nor a leaf of
  the map. Metal had a check of the faces and of a head past the last node, made when most of the map was loaded; this one
  takes its place. A negative head was not checked. The collision model, which loads the map first, refuses one that is no
  leaf of the map, so no map that loaded before is lost.
- `Mod_CheckHunkSize` refuses a map that takes more than 256 MB (`MOD_MAX_HUNK`). The sum is made in 64 bits. In an `int` it
  could wrap, and the program ended ("unable to virtual allocate").
- **The faces and their edges** are held to their limits by the shared checks. `Mod_CheckLumps` counts the faces with the
  other records (`MAX_MAP_FACES`), and `Mod_CheckFaceEdges` stops at the face that brings the edges of all faces together
  past `MAX_MAP_SURFEDGES`. Metal refused such a map before too, in `Mod_LoadFaces` and `rm_world_add`, which
  have the same two limits, but only after all edges were walked, so no map that loaded before is lost.

**A negative head** is the leaf -1 - head. base2 has such a submodel, without faces. Metal marks no lights from a leaf, so
one that has faces loads too, as before.

**Why 256 MB.** The largest stock map takes 5.5 MB (`lab`), and a map at every limit of the file format (`MAX_MAP_*`) 28 MB.
Only the leafs and the models are not yet held to their limits when the sum is made, so only a lump that is refused
for its count anyway can pass the bound. What a map takes beside the hunk has bounds of its own: `rm_world_bytes` for the
buffers of the world, `RM_LM_MAX_SLICES` for the light maps, `RM_WARP_MAP_MAX_OUT` for the pieces of its water.

### Where each defect is checked

`rm_*` is in `src/client/refresh/metal/`, `Mod_Check*` in `src/client/refresh/files/models.c`. `Mod_LoadBrushModel` (`rm_model.c`) calls the
five `Mod_Check*` functions of a map before it reads a lump. Where a test is named alone, it is in `tests/unit/`.

| Defect | The check | The test that fails without it |
|---|---|---|
| D7, a file too short for its kind | `Mod_ForName` (`rm_model.c`), before the first 4 bytes are read | `rm_model_a_refused_load_leaves_no_slot`: 1, 2, 3 and 4 bytes |
| D8, the visibility row | `Mod_CheckVis`: the clusters and their offsets; `Mod_ClusterPVS` (`rm_model.c`): the cluster; `rm_decompress_vis` (`rm_pure.c`): the row, the buffer and the end of the lump | `rm_model_cluster_out_of_range_sees_everything`, `bspcheck_vis_header_bounds`, `bspcheck_vis_offset_past_lump`, `tests/metal/rm_host_test.c` |
| D9, nodes that share children | `Mod_CheckNodes`, and `Mod_CheckNodeTree` in `Mod_LoadNodes` | `bspcheck_node_tree` |
| D10, the edges of a warped face | `RM_SubdivideSurface` (`rm_warp.c`), before the copy; `rm_warp_subdivide` (`rm_pure.c`): the coordinates, the depth, the pieces | `rm_model_refuses_a_warped_face_of_too_many_edges`, `tests/metal/rm_host_test.c` |
| D11, faces and edges | `Mod_CheckFaceEdges` | `bspcheck_face_edge_ranges` |
| the number of faces, and of their edges together | `Mod_CheckLumps`, `Mod_CheckFaceEdges` | `rm_model_holds_the_faces_and_their_edges_to_the_limits` |
| D12, the light samples | `Mod_LoadFaces` (`rm_model.c`) with `Mod_LightRun`; a light point with `Mod_LightCoords` (`rm_light.c`) | `rm_model_refuses_light_samples_outside_the_lump`, `test_refused` in `tests/metal/rm_lightload_test.c`; `light_coords_are_on_the_face_or_on_none` |
| D13, the chain of texinfos | `Mod_CheckLumps` | `bspcheck_texinfo_chains` |
| D14, the faces of a node | `Mod_CheckNodes` | `bspcheck_node_faces_once`, `bspcheck_node_faces_past_32k` |
| D14, a submodel | `Mod_CheckNodes` | `rm_model_refuses_a_submodel_outside_the_faces_and_nodes`, `test_damaged` in `tests/metal/rm_lightload_test.c`; the world's own faces: `rm_model_refuses_a_world_outside_the_faces` |
| the hunk size | `Mod_CheckHunkSize` | `rm_model_refuses_a_map_that_takes_too_much_memory`, `bspgraph_hunk_size_has_a_bound`, `bspgraph_hunk_size_does_not_wrap` |
| the texinfo of a face | `Mod_LoadFaces` (`rm_model.c`), before it is an index | `rm_model_refuses_a_face_without_a_texinfo`, `test_damaged` |

The checks of D7 and of the texinfo are Metal's own and older than this slice. They had no test that could fail for a file
of 1 or 2 bytes, or for a negative texinfo.

A warped triangle with corners near the largest `float` ended gl1 and gl3 (a cut that made no piece smaller). Metal
refuses a coordinate past 16,777,216 (`RM_WARP_COORD_MAX`) before the first cut.

### The time to a refusal

A map past one of the two limits of faces and edges, read by the real `Mod_LoadBrushModel` on a virtual Mac, an optimised build
without a sanitizer, one run each:

| Map | Before | Now |
|---|---|---|
| the worst one measured, a file of 1.4 MB | 15.4 s | 0.0004 s |
| a file of 3.0 MB, past the limit of faces | 7.3 s | 0.0002 s |
| at the limit of faces, which loads | 0.005 s | 0.003 s |
| at the limit of edges, which loads | 0.004 s | 0.003 s |

Past the limit of faces the time grew with the file, so one of 100 MB would have taken about 4 minutes (reckoned from the
second row, not run). Now the walk is never longer than `MAX_MAP_SURFEDGES` edges, whatever the file.

### Mutants

Each was made alone in a copy of the tree. The light test and the host test ran with the address sanitizer.

| Taken back | Result |
|---|---|
| D7: the length, or 3 or 5 for 4 | the console lacks "too short", or "unknown fileid" for 4 bytes |
| a submodel's faces | no `ERR_DROP`; `use-after-poison` in the light test |
| the check of the world's own faces (the loop over the models from 1) | no `ERR_DROP` |
| the limit of the faces, or of their edges together | the console lacks "more than 65536", or "more than 256000": a later face is named |
| either limit by one, less or more | the map at the limit is refused, or the one past it is refused for another reason |
| the node bound of its head, or the leaf bound | no `ERR_DROP`, in both tests |
| the leaf bound by one, or no leaf at all as a head | the legal submodel is refused, in both tests |
| `>=` for `>` at 256 MB, or 512 MB | `got 0, want 1`; the message lacks "268435457 bytes" |
| a lump's size in an `int` | the longest lump wraps |
| the sum in an `int`, or no call of the check | `unable to virtual allocate -2147373309 bytes`, the end of the program |
| the lower bound of a face's texinfo, or `>` for `>=` | `Segmentation fault`; `heap-buffer-overflow` and `use-after-poison` in the light test |
| D8, a cluster past the last, the clusters the lump has room for, the end of the row, the buffer or the lump; D9; D10, the count of edges or the bound of a coordinate; D11; D12, the refusal or the end of the face for a light point; D13, a number past the lump; D14, a node's faces | a test in the table above |

### The stock maps

On a virtual Mac without ray tracing, the renderer of the tree before this slice (a8612c562) against this one, under the same
engine:

- The 47 maps of the engine's `listmaps`, as [TASK382](TASK382.md) loads them: an engine for each, in a window of 640 x 480, without
  sound. All 47 load and draw with both, no refusal, no failed command buffer. Each world takes the same memory, vertices
  and light maps as before.
- Renderer pins, scenario `world`, `demo1.dm2`: 23 of 23 frames are the same bytes.

Not run: ray tracing, an iPhone or iPad, the mission packs, and a map beyond its first seconds.
