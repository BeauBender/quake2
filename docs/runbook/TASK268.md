# A bounded md5mesh and md5anim parser (TASK268)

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
- [`tests/unit/test_md5.c`](../../tests/unit/test_md5.c): 13 tests on
  generated text.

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
A vertex normal is the normalized sum of its triangles' `(c - a) x (b - a)`.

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
| a position, texture coordinate, bound or frame component | 214.324 | `MD5_MAX_COORD` 65536 |
| a stored quaternion component | 1.0 | `MD5_MAX_QUAT` 1.01 (a rounding margin) |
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
