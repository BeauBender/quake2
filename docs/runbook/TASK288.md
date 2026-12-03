# TASK288: the Metal shaders take the shared view struct, size-asserted on both sides

`common/mtl_rtt_math.h` defines `mtl_rtt_view_t`, and
`header/rm_rttemporal.h` makes `rm_rtt_view_t` a typedef of it. Four shader
units redeclared it by hand as `struct rm_rtt_view` (`rm_rtao.metal`,
`rm_rtshadow.metal`, `rm_rtsun.metal`, `rm_rtptemporal.metal`) and one as
`struct rm_rtmt_view` (`rm_rtmtemporal.metal`), although every one of them
includes the header (directly, or through `common/mtl_rtp_math.h` or
`common/mtl_rtmt_math.h`). `rm_rtptemporal.metal`'s `rm_rtp_dirview` is a
hand-copied prefix of `header/rm_rtdir.h`'s `rm_rtdir_view_t`. Only
`rmb_rtdir.m` asserted a size (`rm_rtdir_view_t`, 192 bytes, C side only).

## Field-by-field trace

Every copy was compared with the header struct before it was deleted.

| Field | `mtl_rtt_view_t` (C) | each `rm_rtt_view` and `rm_rtmt_view` (Metal) | Offset |
|-------|----------------------|------------------------------------------------|--------|
| `alpha` | `float` | `float` | 0 |
| `move` | `float` | `float` | 4 |
| `reset` | `unsigned` | `uint` | 8 |
| `seq` | `unsigned` | `uint` | 12 |

Size 16 on both sides, no padding: the five copies are the header struct
under another name, so the kernels read the same bytes.

| Field | `rm_rtdir_view_t` (C) | `rm_rtp_dirview` (Metal) | Offset |
|-------|-----------------------|--------------------------|--------|
| `inv` | `float[16]` | `float4x4` | 0 |
| `vp` | `float[4]` | `float4` | 64 |
| `eye` | `float[4]` | `float4` | 80 |

`rm_rtp_dirview` is 96 bytes, the first 96 of the 192 the back end binds.

## The change

- The five hand copies are gone; the kernels take
  `constant mtl_rtt_view_t &` at the same buffer indices (9 in `rm_rtao` and
  `rm_rtsun`, 12 in `rm_rtshadow`, 1 in `rm_rtptemporal`, 19 in
  `rm_rtmtemporal`).
- `common/mtl_rtt_math.h` asserts `sizeof(mtl_rtt_view_t) == 16`:
  `static_assert` under `__METAL_VERSION__`, `_Static_assert` otherwise.
- `header/rm_rtdir.h` asserts `sizeof(rm_rtdir_view_t) == 192` and the
  offsets `rm_rtp_dirview` reads (`vp` at 64, `eye` at 80); `rm_rtdir.metal`
  asserts `sizeof(rm_rtdir_view) == 192` and `rm_rtptemporal.metal`
  `sizeof(rm_rtp_dirview) == 96`. Of the two ways the card offers for
  `rm_rtp_dirview`, the host-side `offsetof` assertion is the smaller one.
- `tests/check-metal-struct-copies.sh` (CI group `fast`) refuses a struct a
  `.metal` file defines when its stem (the name without a leading `rm_`,
  `rmb_` or `mtl_` and a trailing `_t`) is a type of a header that file
  includes, and refuses a missing size assertion from its table. Its
  self-cases, on a scratch copy of the tree: `struct rm_rtt_view` re-added to
  `rm_rtsun.metal`, and the size assertions removed.

## Proof

The check, red against the tree before the change (the first lines; the six other missing assertions follow):

    check-metal-struct-copies: rm_rtao.metal: struct rm_rtt_view copies mtl_rtt_view_t (common/mtl_rtt_math.h), which the file includes; use the header's type
    check-metal-struct-copies: rm_rtptemporal.metal: struct rm_rtt_view copies mtl_rtt_view_t (common/mtl_rtt_math.h), which the file includes; use the header's type
    check-metal-struct-copies: rm_rtshadow.metal: struct rm_rtt_view copies mtl_rtt_view_t (common/mtl_rtt_math.h), which the file includes; use the header's type
    check-metal-struct-copies: rm_rtsun.metal: struct rm_rtt_view copies mtl_rtt_view_t (common/mtl_rtt_math.h), which the file includes; use the header's type
    check-metal-struct-copies: common/mtl_rtt_math.h: no size assertion "_Static_assert(sizeof(mtl_rtt_view_t) == ..."
    check-metal-struct-copies: self-case copy: ok (refused)
    check-metal-struct-copies: self-case assert: ok (refused)

and green after it:

    check-metal-struct-copies: self-case copy: ok (refused)
    check-metal-struct-copies: self-case assert: ok (refused)
    check-metal-struct-copies: ok

A field added to a struct without the assertion updated fails the build, on
a scratch copy of the tree (`xcrun metal -fsyntax-only`, `cc -fsyntax-only`):

    mtl_rtt_math.h:313:1: error: static_assert failed due to requirement 'sizeof(mtl_rtt_view_t) == 16'
    mtl_rtt_math.h:315:16: error: static assertion failed due to requirement 'sizeof(mtl_rtt_view_t) == 16'
    rm_rtdir.metal:86:1: error: static_assert failed due to requirement 'sizeof(rm_rtdir_view) == 192'
    rm_rtdir.h:340:16: error: static assertion failed due to requirement 'sizeof(rm_rtdir_view_t) == 192'

`make ref_metal` with the Metal shaders on compiles every shader unit into
`release/ref_metal.metallib` and links `release/ref_metal.dylib`.

The RT scenario pins (`scripts/pins.sh compare`) were not run by the
implementing agent: its environment set no `PINS_BASEDIR` (the game data)
and held no pin store at the default `~/.quake2-pins`. They stay open on the
card.

## Rework round 1

The correctness review found that `tests/check-metal-struct-copies.sh`
did not refuse `struct rm_rtmt_view` re-added to `rm_rtmtemporal.metal`: its
stem rule maps `rm_rtmt_view` to `rtmt_view`, not to `rtt_view`, so a copy
with a different name could come back and nothing would fail.

The check now also compares layouts. For each struct in a `.metal` file it
takes the (type, name) member sequence, reads `uint`, `unsigned`,
`unsigned int` and `uint32_t` as one spelling, and refuses the struct when
the sequence equals that of a struct in a header the file reaches through its
includes, whatever the name. The name rule is kept: it still refuses a copy
whose members were changed.

A third self-case appends
`struct rm_rtmt_view { float alpha; float move; uint reset; uint seq; };` to
`rm_rtmtemporal.metal` and must be refused. Revert proof, the real tree plus
that struct, old script then this one:

    old: check-metal-struct-copies: ok
    new: check-metal-struct-copies: rm_rtmtemporal.metal: struct rm_rtmt_view has the layout of mtl_rtt_view_t (common/mtl_rtt_math.h), which the file includes; use the header's type

Notes folded in: the assert self-case removes only the Metal-side
`static_assert` line and keeps the `_Static_assert` line (said in a comment),
and the header comment says the build, not this check, catches a wrong size
value.
