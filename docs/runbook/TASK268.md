# A bounded md5mesh and md5anim parser (TASK268)
<!-- index: a bounded `md5mesh` and `md5anim` parser in `src/client/refresh/files/md5.c` (caps at least twice the player's re-release copy's maxima, every count and index checked before use), bind pose, frame joints and skinning; 13 unit tests on generated files, red then green; the local probe parses all 199 meshes and 199 animations with 0 refusals -->

Card: TASK268 (#942), part 1 of 3 of the MD5 models (P3 of
[`docs/plans/high-resolution.md`](../plans/high-resolution.md)): the parser
alone, shared by every renderer, with no renderer or cvar change.

## Change

- [`src/client/refresh/files/md5.h`](../../src/client/refresh/files/md5.h) and
  [`md5.c`](../../src/client/refresh/files/md5.c): a tokenizer over a buffer of
  known length, the md5mesh and md5anim grammars (MD5 version 10, in the order
  Doom 3 writes them), and the joint and skinning arithmetic. The module needs
  the C library alone.
- `Makefile`: `md5.o` in `ref_metal`'s objects (part 3 calls it) and in the
  unit suite's.
- [`tests/unit/test_md5.c`](../../tests/unit/test_md5.c): 18 tests on
  generated text (13, 3 from review round 1 and 2 from round 2).

Nothing calls the parser yet: a grep of `src` and `tests` for `MD5_Parse`,
`MD5_FrameJoints`, `MD5_SkinMesh`, `MD5_CheckPair`, `MD5_BindPose` and
`md5.h` finds only `md5.c`, `md5.h` and `test_md5.c`. No existing reader or
writer changed (`models.c` and its callers are untouched).

## The API

| Function | Does |
|---|---|
| `MD5_ParseMesh(buf, len, &model, &err)` | joints (name, parent, bind pose), meshes (shader, vertices with texture coordinates and weight start and count, triangles, weights) |
| `MD5_ParseAnim(buf, len, &anim, &err)` | hierarchy (name, parent, flags, first component), a box per frame, the base frame, the components of every frame |
| `MD5_FreeModel`, `MD5_FreeAnim` | free and zero |
| `MD5_CheckPair(&model, &anim, &err)` | the same joint count, and each joint's name and parent |
| `MD5_BindPose(&model, out, capacity, &err)` | the model's joints in model space |
| `MD5_FrameJoints(&anim, frame, out, capacity, &err)` | one frame's joints in model space |
| `MD5_PoseMatrix(&pose, m)` | the 3x4 matrix of a pose |
| `MD5_SkinMesh(&model, mesh, joints, n, positions, normals, capacity, &err)` | one mesh skinned into caller-provided arrays, three floats a vertex |

Every entry returns an `md5_status_t` (`MD5_OK`, `MD5_ERR_ARG`,
`_TRUNCATED`, `_SYNTAX`, `_NUMBER`, `_COUNT`, `_INDEX`, `_NOMEM`,
`_MISMATCH`); `md5_error_t` holds the code, the line and a short reason. A
refused parse frees what it allocated and leaves the result zeroed.

A stored quaternion's w is `-sqrt(1 - x^2 - y^2 - z^2)`, or 0 when that term
is negative; in that case x, y and z are scaled to unit length, so every
orientation handed on is a unit quaternion. A frame's joint is its parent's
pose times its own: position `parent.pos + rotate(parent.orient, pos)`,
orientation `parent.orient * orient` (Hamilton's product), normalized. A
vertex is the biased sum of `joint.pos + rotate(joint.orient, weight.pos)`.
A vertex normal is the normalized sum of its triangles' `(c - a) x (b - a)`,
its length taken in double, or (0, 0, 1) when that sum is zero or not
finite. The negative w with Hamilton's product is equivalent to id Tech 4's
positive w with a transposed matrix: `(x, y, z, -w)` is minus the conjugate
of `(x, y, z, w)`, the same turn as the conjugate, whose matrix is the
transpose.

## The format in the player's re-release copy

Read by a local probe, not committed (its source is in a local folder
outside the repository), which reads each entry of the player's re-release
`pak0.pak` in place by its offset into a heap buffer of exactly its length.
Counts and keywords only:

- 199 `md5mesh` and 199 `md5anim`, 200 meshes in all.
- Keywords: `MD5Version` (always 10), `commandline`, `numJoints`,
  `numMeshes`, `joints`, `mesh`, `shader`, `numverts`, `vert`, `numtris`,
  `tri`, `numweights`, `weight`; `numFrames`, `frameRate`,
  `numAnimatedComponents`, `hierarchy`, `bounds`, `baseframe`, `frame`. No
  other word.
- 1543 `//` comments, no
  `/* */` comment, CR LF line ends (835859 CR bytes), no tab, no byte above
  127, no NUL, no number with an exponent, no quoted string over a line.
- In every animation the flags use exactly `numAnimatedComponents`
  components (199 of 199), so the parser requires that.

## Caps and the measured maxima

Each cap is a named constant in `md5.h`, at least twice the largest the
player's copy holds.

| Count | Largest seen | Cap |
|---|---|---|
| `numJoints` (mesh and animation) | 47 | `MD5_MAX_JOINTS` 128 |
| `numMeshes` | 2 | `MD5_MAX_MESHES` 16 |
| `numverts` (a mesh) | 3089 | `MD5_MAX_VERTS` 8192 |
| `numtris` (a mesh) | 3258 | `MD5_MAX_TRIS` 16384 |
| `numweights` (a mesh) | 3650 | `MD5_MAX_WEIGHTS` 16384 |
| a vertex's weights | 7 (smallest 1) | `MD5_MAX_VERT_WEIGHTS` 16 |
| `numFrames` | 799 | `MD5_MAX_FRAMES` 2048 |
| `frameRate` | 30 (smallest 24) | `MD5_MAX_FRAMERATE` 240 |
| `numAnimatedComponents` | 282 | 6 x `numJoints`, at most `MD5_MAX_COMPONENTS` 768 |
| a joint or shader name | 16 and 15 bytes | `MD5_MAX_NAME` 64 with the NUL |
| a file | 1902880 bytes | `MD5_MAX_FILE` 16 MB |
| a position, texture coordinate, bound or frame position component | 214.324 | `MD5_MAX_COORD` 65536 |
| a stored quaternion component: joints, base frame, and the frame components the flags mark as one | 1.0 in joints and base frames; in frames, within the cap (none refused) | `MD5_MAX_QUAT` 1.01 (a rounding margin) |
| a bias | 1.0 (smallest 0.000001) | `MD5_MAX_BIAS` 4 |

## The probe's results

At the branch's head, the probe built with `-fsanitize=address,undefined`:

- 199 meshes parsed, 0 refused; 199 animations parsed, 0 refused.
- 199 mesh and animation pairs (same directory), 0 mismatched by
  `MD5_CheckPair`.
- Every frame of every pair skinned: 0 non-finite positions or normals, no
  sanitizer report. 21834866 skinned vertices fall inside their frame's
  `bounds` (with 0.5 units of slack) and 258779 (1.2 %) outside; 10 models
  have more than 1 % outside, 8 of them the two-joint player weapon models
  and 2 single-joint models.
- The product order: over the 119 models with more than one joint, the
  parent-times-child order puts 98.8 % of the skinned vertices inside the
  bounds, the child-times-parent order 63 %.
- The winding: 198 of the 200 meshes have a negative signed volume under
  `(b - a) x (c - a)` at the bind pose, so the triangles wind clockwise seen
  from outside and `MD5_SkinMesh` uses `(c - a) x (b - a)` for the outward
  normal.
- The composed base frame equals the mesh's bind joints (within 0.01) in 91
  of 199 pairs: a base frame is not always the bind pose in these files,
  which the parser does not assume.

## Tests

`tests/unit/test_md5.c` (13 tests), every text copied into a heap buffer of
exactly its length with no NUL after it:

- `md5_mesh_parses`, `md5_anim_parses`: the valid two-joint, one-mesh model
  and its two-frame animation.
- `md5_bind_pose_skins`, `md5_frames_skin`: bind-pose positions and normals
  and frame 1's joints, positions and normals against hand-computed values;
  frame 0 equals the bind pose; the pose matrix; outputs too small, a mesh or
  frame out of range.
- `md5_quat_w`: w from x, y and z, and 0 past unit length.
- `md5_counts_over_cap`: each count one over its cap, and below 1.
- `md5_anim_components`: an oversized `numAnimatedComponents`, one the flags
  do not use, a component range past the end, flags past six bits, a frame
  with a component too few or too many.
- `md5_indexes_out_of_range`: parents that are not earlier joints (mesh and
  animation), entries out of sequence, a triangle's vertex, a weight's joint
  and a vertex's weight range out of range; a first index of 2147483647,
  whose reason names the last index without wrapping (red before the fix:
  `2147483647..-2147483648`).
- `md5_truncated`: every proper prefix of both files refused (most as
  `MD5_ERR_TRUNCATED`, "end of file"), named cut points, no text, a null
  buffer, a length over `MD5_MAX_FILE`.
- `md5_missing_keyword`, `md5_bad_numbers` (NaN, infinities, hexadecimal,
  out of range, malformed, too long, a non-integer count; accepted signs and
  exponents), `md5_bad_names` (too long, a newline or NUL in a string, a NUL
  elsewhere), `md5_pair_mismatch` (a name, a parent, the joint count).

Red then green: with the stub of the first commit all 13 failed
(`yq2test: 13 tests, 13 failed`); with the parser all 13 passed. With the
normals first written as `(b - a) x (c - a)`, the two skinning tests
updated to the measured winding failed (`13 tests, 2 failed`), then passed.
A mutant that lets the tokenizer read one byte past the buffer is reported
by the address sanitizer in `MD5_Next` (`heap-buffer-overflow`).

`make test`: 620 tests, 0 failed. `make ASAN=1 UBSAN=1 test`: 620 tests, 0
failed. `make ref_metal` builds with `md5.o`. `scripts/coverage.sh` passes
(`src/client/refresh/files` 75.00 %).

## Review round 1

The correctness pass found four wrong versions of `md5.c` that passed all
13 tests: every fixture turned about z, so the quaternions commuted. Three
tests were added, and three findings fixed.

- `md5_turns_compose`: a root turned 90 degrees about z and a child 90
  degrees about x, through a hierarchy with QY|QZ (flags 48) on the root
  and QX alone (flags 8) on the arm; a second frame turns the root about
  y. Skinned positions against hand-computed ones (a weight on the arm at
  (0, 1, 0) skins to (0, 10, 1)), and every frame orientation of norm 1.
- `md5_quat_w`: `( 0.6 0.6 0.6 )` also gives x, y and z of 1 / sqrt(3).
- `md5_frame_orientations_unit`: a chain of 128 joints, each turned by
  `( 0.3 0.4 0.5 )`; every orientation within 1e-6 of unit length (about
  1e-7 with the normalization, 5.8e-6 without).
- `md5_huge_normal_unit`: two chains of 64 joints at the coordinate cap,
  three vertices of 16 weights with a bias of 4, and 2048 triangles on
  them. The summed normal's squared length overflowed float, and the
  normal came out (0, 0, 0). `MD5_SkinMesh` now takes the length in
  double and gives (0, 0, 1) for a length of 0 or one not finite.
- A frame component the flags mark as a quaternion part is held to
  `MD5_MAX_QUAT`, as in the joints and the base frame; it was held to
  `MD5_MAX_COORD`. `md5_bad_numbers` refuses a frame quaternion component
  of 2.0 and accepts a frame position component of 2.0.
- The comment on w in `md5.c` said w is derived "as Doom 3 derives it". It
  now says what the code does (see The API).

The four mutants, each made in a scratch copy and never committed, run
with the branch's `test_md5.c` under a stand-in runner with ASAN and UBSAN:

| Mutant | Result |
|---|---|
| the joint product reversed, `MD5_QuatMul(orient, p->orient, ...)` | `16 tests, 3 failures`: `frame 0 vertex 0: got (-1.000000 10.000000 0.000000), want (0.000000 10.000000 1.000000)` |
| xyz not rescaled when w is 0, `float s = 1.0f;` | `16 tests, 1 failures`: `orientation 1: got (0.600000 0.600000 0.600000), want (0.577350 0.577350 0.577350)` |
| `MD5_QuatNormalize` a no-op, `if (len < 0)` | `16 tests, 1 failures`: `an orientation 5.84123e-06 off unit length` |
| QX read into y and QY into x | `16 tests, 7 failures`: `frame 0 vertex 0: got (-1.000000 10.000000 0.000000), want (0.000000 10.000000 1.000000)` |
| the branch's head | `16 tests, 0 failures` |

Red before each fix, green after:

- the normal: `normal 0: got (-0.000000 0.000000 0.000000), want
  (-0.707107 0.000000 0.707107)`, for each of the three vertices;
- the frame quaternion cap: `anim '5 -0.70710678 20 0' -> '5 2.0 20 0': got
  0 "", want 4 "range"`.

`make test`: 623 tests, 0 failed. `make ASAN=1 UBSAN=1 test`: 623 tests, 0
failed. The local probe on the player's copy, rebuilt against this `md5.c`
with ASAN and UBSAN, gives the same totals as before: 199 meshes and 199
animations, 0 refused, 0 pairs mismatched, 0 non-finite skinned values,
21834866 skinned vertices inside the bounds and 258779 outside.

Left for part 3, as the reviews say:

- `MD5_FrameJoints` returns poses already in model space, so a frame
  blended between two frames is the caller's job: blend in model space,
  positions linearly and orientations by nlerp, flipping one quaternion's
  sign when their dot product is negative. A `MD5_FrameJointsLerp` can be
  added later without breaking the API.
- A shader name may hold any byte but a control byte, a quote or a
  newline, so `..`, `/`, `\` and `:` pass the parser. Part 3 opens a
  shader only through `FS_FOpenFile`, which refuses a `..` component, and
  never through `Q_fopen` or a path join of its own. It prints a refusal's
  reason with `"%s"`, since the reason echoes up to 24 bytes of the file.

## Review round 2

Round 2 adds two tests, `md5_general_turns` and `md5_frame_caps_by_kind`
(tests only; `md5.c` and `md5.h` are unchanged).

- `md5_general_turns`: the root and the arm both turn about all three axes
  (root frame components `0.1 0.2 0.3`, arm `-0.4 0.5 0.2`, arm bind
  position `(10, -3, 7)`). The expected joint position and the three
  skinned vertices come from a rotation built with Rodrigues' formula in
  double, and `MD5_PoseMatrix` times `(w, 1)` is checked for each weight in
  all three columns.
- `md5_frame_caps_by_kind`: a frame QX of 2.0 and a frame QZ of 2.0 on the
  arm are refused with `MD5_ERR_NUMBER`; with the ranges overlapping (`root
  -1 56 0`, then `arm 0 7 0`) component 0 of 0.1 parses and of 2.0 is
  refused.

Six mutants, each made in a scratch copy of `md5.c` and never committed,
run against the branch's `test_md5.c` under a stand-in runner with ASAN and
UBSAN:

| Mutant | Result |
|---|---|
| `mulsign`: `- a[0] * b[2]` to `+` in `MD5_QuatMul` out[1] | `18 tests, 1 failed`: `general vertex 0: got (0.391294 -3.934687 12.392527), want (0.344777 -3.853123 12.213823)` |
| `mulw`: `- a[0] * b[0]` to `+` in out[3] | `18 tests, 1 failed`: `general vertex 0: got (0.264728 -3.746028 11.870292), want (0.344777 -3.853123 12.213823)` |
| `posemat`: m[0][1] `x * y - w * z` to `+` | `18 tests, 1 failed`: `general matrix 0: got (-0.917710 -3.853123 12.213823), want (0.344777 -3.853123 12.213823)` |
| `posemat2`: m[1][2] `y * z - w * x` to `+` | `18 tests, 1 failed`: `general matrix 0: got (0.344777 -2.580572 12.213823), want (0.344777 -3.853123 12.213823)` |
| `capqx`: `bit >= MD5_ANIM_QX` to `>` | `18 tests, 1 failed`: `st == MD5_ERR_NUMBER: got 0, want 4` |
| `capoverlap`: last writer wins, `else cap[k] = MD5_MAX_COORD` | `18 tests, 1 failed`: `st == MD5_ERR_NUMBER: got 0, want 4` |
| the branch's head | `18 tests, 0 failed` |
