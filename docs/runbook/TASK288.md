# TASK288: the Metal shaders use the shared view struct, with size assertions on both sides

## What changed

- **The hand copies are gone.** `rm_rtao.metal`, `rm_rtshadow.metal`, `rm_rtsun.metal` and
  `rm_rtptemporal.metal` each declared `struct rm_rtt_view`, and `rm_rtmtemporal.metal` the same fields as
  `struct rm_rtmt_view`. Each now binds `common/mtl_rtt_math.h`'s `mtl_rtt_view_t`, which every one of them
  already reached through its includes. The buffer indices are unchanged: 9 (AO, sun), 12 (shadows), 1
  (RT-primary's accumulation) and 19 (the models' accumulation).
- **Size assertions on both sides.** `common/mtl_rtt_math.h` asserts `sizeof(mtl_rtt_view_t) == 16` with
  `static_assert` under `__METAL_VERSION__` and `_Static_assert` for C. `rm_rtdir.metal` asserts
  `sizeof(rm_rtdir_view) == 192`, the value `rmb_rtdir.m` already asserted for the host's `rm_rtdir_view_t`.
- **`rm_rtp_dirview` stays a prefix struct, with offset assertions.** `rm_rtptemporal.metal` asserts its
  offsets (`inv` 0, `vp` 64, `eye` 80, with `__builtin_offsetof`: the Metal standard library has no
  `offsetof`), and `rmb_rtdir.m` asserts the same offsets of `rm_rtdir_view_t`. This is the smaller change:
  a shared leading struct would have to move out of `rm_rtdir.metal` into a header and rename every
  `v.inv`, `v.vp` and `v.eye` read in `rm_rtdir.metal` and the files that include it, while the host's
  `rm_rtdir_view_t` (plain `float` arrays) could not take that struct at all.
- **The check.** `tests/check-metal-struct-copies.sh` (fast group) refuses a struct a `.metal` file
  defines when a header its quoted includes reach (through included `.metal` files too) defines a struct
  with the same field names in the same order (types and comments left out, a comma declaration split
  into its names), or defines its name or `<name>_t`; or when any header in the renderer's `header/` or
  `common/` declares `<name>_t` with `typedef <T> <name>_t;`. The reached-name rule alone would not have
  caught any copy on the parent: the copies were named `rm_rtt_view` after the host's `rm_rtt_view_t` in
  `header/rm_rttemporal.h`, which no shader includes; that header's `typedef mtl_rtt_view_t
  rm_rtt_view_t;` is what the alias rule reads. `struct alignas(N) name` and `struct
  __attribute__((...)) name` are read as `struct name`, and a `find` or `grep` error while the includes
  are read is a failure, not an empty include list. It also requires each assertion above, with one value
  per key across the C and the Metal file.
- **Round 1.** The review found that the first version passed a copy whose layout differs from the
  header's (fields reordered, `int` or `uint32_t` for `uint`, comma declarations, `alignas`), and that its
  include scan ignored a `grep` error. The check gained the ordered field-name rule, the alias rule, the
  attribute parsing and the fail-closed scan in round 1, with a mutant for each below.

- **Later (TASK325).** The field-name rule takes a struct of at least three fields, so
  `struct rm_pix { int x; int y; };` is no longer called a copy of `mtl_mv_t`. An assertion in a comment or
  inside `#if 0` no longer counts.
- **Later (TASK328).** The check finds the pairs by name and the `dir-size` rows are gone; `assert-disagrees` is
  refused with the pair's message. See `docs/runbook/TASK328.md`.

## What the check does not see

- A copy whose fields are renamed, or reordered under a name that no header has or aliases.
- A copy with one or two fields, under such a name.
- An assertion that another condition leaves out, a swapped `#ifdef __METAL_VERSION__` say. Both rows of
  `rtt-size` are then still there, each on the wrong side. The build of `rm_rttemporal.c` says so: it
  does not include `<assert.h>`, without which a bare `static_assert` is an error before C23.
- A reorder of `rm_rtdir_view`'s scalars that keeps its size. Only its size and the offsets of its first
  three fields (the prefix `rm_rtp_dirview`) are asserted. The host's `rm_rtdir_view_t` beside it must be read by eye.

## The check on the parent and its mutants

On the parent tree (`86f292b6b`), before the fix, it exits 1 with these lines:

```
check-metal-struct-copies: a shader copies a header's struct, or a shared struct's assertions are missing or disagree:
src/client/refresh/metal/rm_rtao.metal:495: struct rm_rtt_view has the fields of src/client/refresh/metal/common/mtl_rtt_math.h's mtl_rtt_view_t
src/client/refresh/metal/rm_rtmtemporal.metal:50: struct rm_rtmt_view has the fields of src/client/refresh/metal/common/mtl_rtt_math.h's mtl_rtt_view_t
src/client/refresh/metal/rm_rtptemporal.metal:59: struct rm_rtt_view has the fields of src/client/refresh/metal/common/mtl_rtt_math.h's mtl_rtt_view_t
src/client/refresh/metal/rm_rtshadow.metal:872: struct rm_rtt_view has the fields of src/client/refresh/metal/common/mtl_rtt_math.h's mtl_rtt_view_t
src/client/refresh/metal/rm_rtsun.metal:151: struct rm_rtt_view has the fields of src/client/refresh/metal/common/mtl_rtt_math.h's mtl_rtt_view_t
src/client/refresh/metal/common/mtl_rtt_math.h: no static_assert(sizeof(mtl_rtt_view_t) == N assertion (rtt-size)
src/client/refresh/metal/common/mtl_rtt_math.h: no _Static_assert(sizeof(mtl_rtt_view_t) == N assertion (rtt-size)
src/client/refresh/metal/rm_rtdir.metal: no static_assert(sizeof(rm_rtdir_view) == N assertion (dir-size)
src/client/refresh/metal/rmb_rtdir.m: no _Static_assert(offsetof(rm_rtdir_view_t,inv) == N assertion (dir-inv)
src/client/refresh/metal/rm_rtptemporal.metal: no static_assert(__builtin_offsetof(rm_rtp_dirview,inv) == N assertion (dir-inv)
src/client/refresh/metal/rmb_rtdir.m: no _Static_assert(offsetof(rm_rtdir_view_t,vp) == N assertion (dir-vp)
src/client/refresh/metal/rm_rtptemporal.metal: no static_assert(__builtin_offsetof(rm_rtp_dirview,vp) == N assertion (dir-vp)
src/client/refresh/metal/rmb_rtdir.m: no _Static_assert(offsetof(rm_rtdir_view_t,eye) == N assertion (dir-eye)
src/client/refresh/metal/rm_rtptemporal.metal: no static_assert(__builtin_offsetof(rm_rtp_dirview,eye) == N assertion (dir-eye)
Use the header's type in the shader (mtl_rtt_view_t, say); keep each ASSERTS row's assertion, with one value per key.
```

Each mutant runs on a scratch copy of `src/client/refresh/metal/`, must be refused by its own line, and
must not already be in the tree's own verdict.

| Mutant | Edit | Refused by |
| --- | --- | --- |
| `copy-readded` | `struct rm_rtt_view` with the four fields appended to `rm_rtao.metal` | `struct rm_rtt_view has the fields of src/client/refresh/metal/common/mtl_rtt_math.h's mtl_rtt_view_t` |
| `name-taken` | `struct mtl_rtt_view { float a; }` appended to `rm_rtptemporal.metal` | `struct mtl_rtt_view: src/client/refresh/metal/common/mtl_rtt_math.h defines mtl_rtt_view_t` |
| `copy-renamed` | the four fields as `struct rm_rtx_view` appended to `rm_rtsun.metal` | `struct rm_rtx_view has the fields of` |
| `assert-removed` | the `_Static_assert` of `mtl_rtt_view_t` deleted | `no _Static_assert(sizeof(mtl_rtt_view_t) == N assertion` |
| `assert-disagrees` | `rm_rtdir.metal`'s 192 changed to 208 | `dir-size is 192, rm_rtdir.metal says 208` |
| `copy-reordered` | `struct rm_rtt_view` with `move` before `alpha` appended to `rm_rtao.metal` | `struct rm_rtt_view: src/client/refresh/metal/header/rm_rttemporal.h aliases rm_rtt_view_t` |
| `copy-alignas` | the four fields as `struct alignas(16) rm_rta_view {` appended to `rm_rtshadow.metal` | `struct rm_rta_view has the fields of src/client/refresh/metal/common/mtl_rtt_math.h's mtl_rtt_view_t` |
| `copy-int-types` | `struct rm_rti_view` with `float alpha, move; int reset; uint32_t seq;` appended to `rm_rtsun.metal` | `struct rm_rti_view has the fields of src/client/refresh/metal/common/mtl_rtt_math.h's mtl_rtt_view_t` |
| `reach-unreadable` | `common/mtl_rtt_math.h` made unreadable (mode 000; skipped where that file stays readable) | `<copy>/src: cannot list the shaders and headers or read their #includes` |

The first version of the check (before round 1) exits 0 on each of `copy-reordered`, `copy-alignas` and
`copy-int-types` applied to the tree, and with `header/rm_rtdir.h` unreadable its verdict on the tree is
empty (the `grep` error is ignored).

## The layout, before and after

Measured on this pull request's source tree, with the fix, and on its base `86f292b6b`, which is on
`main`. The commits after the fix change only docs (this file and `docs/runbook/INDEX.md`) and the check
script, none of which is built.

| Struct | Side | Size | Offsets | Source |
| --- | --- | --- | --- | --- |
| `mtl_rtt_view_t` (`rm_rtt_view_t`) | C | 16 | `alpha` 0, `move` 4, `reset` 8, `seq` 12 | a host `sizeof`/`offsetof` print, same header before and after |
| `rm_rtt_view` (the parent's copies) | Metal | 16 | 0, 4, 8, 12 | `static_assert`s over the parent's copy, compiled with `xcrun metal` |
| `rm_rtmt_view` (the parent's copy) | Metal | 16 | | the same |
| `mtl_rtt_view_t` | Metal | 16 | | the header's `static_assert`, compiled in every unit |
| `rm_rtdir_view_t` | C | 192 | `inv` 0, `vp` 64, `eye` 80 | a host print, and `rmb_rtdir.m`'s assertions |
| `rm_rtdir_view` | Metal | 192 | `vp` 64, `eye` 80 | the parent's copy probed; `rm_rtdir.metal`'s assertion after |
| `rm_rtp_dirview` | Metal | 96 | `inv` 0, `vp` 64, `eye` 80 | the parent's copy probed; `rm_rtptemporal.metal`'s assertions after |

A field added without the assertion updated fails the build (each on a scratch copy of the renderer's
directory, compiled as the Makefile compiles it):

```
== metal rm_rtao.metal with a field added to mtl_rtt_view_t
./common/mtl_rtt_math.h:316:1: error: static_assert failed due to requirement 'sizeof(mtl_rtt_view_t) == 16' "the accumulation's view is the host's 16 bytes"
static_assert(sizeof(mtl_rtt_view_t) == 16, "the accumulation's view is the host's 16 bytes");
1 error generated.
metal exit 
== cc (C side) with the same header
./common/mtl_rtt_math.h:318:16: error: static assertion failed due to requirement 'sizeof(mtl_rtt_view_t) == 16': the accumulation's view is the kernels' 16 bytes
1 error generated.
== metal rm_rtdir.metal, a field added to rm_rtdir_view
rm_rtdir.metal:85:1: error: static_assert failed due to requirement 'sizeof(rm_rtdir_view) == 192' "the view is rm_rtdir.h's 192 bytes (rmb_rtdir.m asserts the host's)"
1 error generated.
== metal rm_rtptemporal.metal, a field put before rm_rtp_dirview's inv
rm_rtptemporal.metal:61:1: error: static_assert failed due to requirement '__builtin_offsetof(rm_rtp_dirview, inv) == 0' "rm_rtdir_view_t's inv"
rm_rtptemporal.metal:62:1: error: static_assert failed due to requirement '__builtin_offsetof(rm_rtp_dirview, vp) == 64' "rm_rtdir_view_t's vp"
rm_rtptemporal.metal:63:1: error: static_assert failed due to requirement '__builtin_offsetof(rm_rtp_dirview, eye) == 80' "rm_rtdir_view_t's eye"
3 errors generated.
== cc rmb_rtdir.m's assertions over rm_rtdir.h with a field added to rm_rtdir_view_t
<scratch>/asserts.h:1:16: error: static assertion failed due to requirement 'sizeof(rm_rtdir_view_t) == 192': the view is rm_rtdir.metal's 192 bytes
1 error generated.
```

## The pins

`scripts/pins.sh record metal <scenario>` with `PINS_SEED=1`, `BENCH_LOCK=0`, `PINS_STORE` a scratch
store outside every work tree and `PINS_BASEDIR` the owner's game data. The reference is the parent's
renderer: `src/client/refresh/metal/` checked out from `86f292b6b` into the branch's tree, `make ref_metal`,
the client relinked (its sources include none of the changed headers, but `pins.sh` refuses a binary
older than any header under `src/`), and recorded; then the branch head's files restored, rebuilt and
recorded. The scenarios are the stateless `rt-ao`, `rt-shadows`, `rt-sun` and `rt-all-e`, and the three
that run the changed temporal kernels: `iq-c` (AO, shadows and sun accumulated, `r_rt_temporal 0.9`),
`rtprimary-denoise` (`rm_rtp_temporal`) and `rtprimary-models-temporal` (`rm_rtm_temporal`). Every frame
is also compared byte for byte with `cmp`. The first field of each key below is the work tree's `HEAD`
when `pins.sh` recorded: a lane commit that the squash merge does not keep, so it names no commit to look
up. The reference's second field is the checksum `pins.sh` adds for uncommitted changes under `src/`,
here the parent's `src/client/refresh/metal/` checked out into that tree.

```
bytes rt-ao: ref fbf4a84729d0-d215658477-4214356829 cand fbf4a84729d0-4214356829: frames 23 identical 23 differing 0
  frames=23 failed=0 worst=0 worst_bad=0 threshold=0.02 bad_threshold=0.005
bytes rt-shadows: ref fbf4a84729d0-d215658477-2350489448 cand fbf4a84729d0-2350489448: frames 23 identical 23 differing 0
  frames=23 failed=0 worst=0 worst_bad=0 threshold=0.02 bad_threshold=0.005
bytes rt-sun: ref fbf4a84729d0-d215658477-3682342071 cand fbf4a84729d0-3682342071: frames 23 identical 23 differing 0
  frames=23 failed=0 worst=0 worst_bad=0 threshold=0.02 bad_threshold=0.005
bytes rt-all-e: ref fbf4a84729d0-d215658477-1733814058 cand fbf4a84729d0-1733814058: frames 23 identical 23 differing 0
  frames=23 failed=0 worst=0 worst_bad=0 threshold=0.02 bad_threshold=0.005
bytes iq-c: ref fbf4a84729d0-d215658477-4165408507 cand fbf4a84729d0-4165408507: frames 23 identical 23 differing 0
  frames=23 failed=0 worst=0 worst_bad=0 threshold=0.02 bad_threshold=0.005
bytes rtprimary-denoise: ref fbf4a84729d0-d215658477-2404586468 cand fbf4a84729d0-2404586468: frames 23 identical 23 differing 0
  frames=23 failed=0 worst=0 worst_bad=0 threshold=0.02 bad_threshold=0.005
bytes rtprimary-models-temporal: ref fbf4a84729d0-d215658477-1806062918 cand fbf4a84729d0-1806062918: frames 23 identical 23 differing 0
  frames=23 failed=0 worst=0 worst_bad=0 threshold=0.02 bad_threshold=0.005
```

## The build

A clean `make VERBOSE=1 ref_metal` (its objects, `.air` files, dylib and metallib removed first) on the
source tree of this pull request (the later commits change only docs and the check script), the Metal
shaders on (the default):
exit 0, no warning, every one of the 20 units compiled and linked into `release/ref_metal.metallib`
(each line cut before its `-o`):

```
xcrun -sdk macosx metal  -c src/client/refresh/metal/rm_shaders.metal
xcrun -sdk macosx metal  -c src/client/refresh/metal/rm_rt.metal
xcrun -sdk macosx metal  -c src/client/refresh/metal/rm_gbuf.metal
xcrun -sdk macosx metal  -c src/client/refresh/metal/rm_rtshadow.metal
xcrun -sdk macosx metal  -c src/client/refresh/metal/rm_rtshadow_temporal.metal
xcrun -sdk macosx metal  -c src/client/refresh/metal/rm_rtshadow_lo.metal
xcrun -sdk macosx metal  -c src/client/refresh/metal/rm_rtshadow_rs.metal
xcrun -sdk macosx metal  -c src/client/refresh/metal/rm_rtao.metal
xcrun -sdk macosx metal  -c src/client/refresh/metal/rm_rtao_rs.metal
xcrun -sdk macosx metal  -c src/client/refresh/metal/rm_rtsun.metal
xcrun -sdk macosx metal  -c src/client/refresh/metal/rm_rtsun_lo.metal
xcrun -sdk macosx metal  -c src/client/refresh/metal/rm_rtdenoise.metal
xcrun -sdk macosx metal  -c src/client/refresh/metal/rm_rtwdenoise.metal
xcrun -sdk macosx metal  -c src/client/refresh/metal/rm_rtwater.metal
xcrun -sdk macosx metal  -c src/client/refresh/metal/rm_rtwater_lo.metal
xcrun -sdk macosx metal  -c src/client/refresh/metal/rm_rtdir.metal
xcrun -sdk macosx metal  -c src/client/refresh/metal/rm_rtptemporal.metal
xcrun -sdk macosx metal  -c src/client/refresh/metal/rm_rtpdenoise.metal
xcrun -sdk macosx metal  -c src/client/refresh/metal/rm_rtmodel.metal
xcrun -sdk macosx metal  -c src/client/refresh/metal/rm_rtmtemporal.metal
xcrun -sdk macosx metallib build/release/ref_metal/*.air (the 20 units) -o release/ref_metal.metallib
===> LD release/ref_metal.dylib
exit 0
```
