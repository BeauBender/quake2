# Fast math and the NaN guards of the RT shaders: the evidence for the choice (TASK261)
<!-- index: the evidence for fast math off or a derived guard in the RT shaders: the compiler lowers every guard compare to `fcmp fast` (G2 to a fast `maxnum`) and folds `x != x`, while `isfinite` stays the same integer test as the bit helper; `METAL_FAST_MATH=yes|relaxed|no` builds each, and every pin passes the comparator (safe up to 20 levels, relaxed up to 3); the 39 files the shaders reach, derived by `metal -MM`; the choice and the GPU timing open -->

The architecture review's AR-17 (window 62) found that FIX212, FIX213, FIX219 and FIX222 fixed one
cause four times: the Metal shaders build with fast math, so a float compare "written so that a NaN
fails" lowers to a compare that assumes no NaN. Each fix is pinned in `tests/check-ref-metal.sh`
over a hand-kept list of files and names, and `common/mtl_rtup_math.h` (TASK126) escaped the lists.
The card asks the owner to choose between (a) fast math off for `ref_metal.metallib`, and (b) fast
math kept, with a guard whose file set is derived from the shaders' includes. This first slice
gathers the evidence for that choice: the compiler's own lowering of the guards, a build switch for
option (a) with its pins, and the file set and guard forms option (b) would cover. It times
nothing (decision 0014): the RT cells' GPU time is measured in a quiet window, and the choice is
the owner's. `mtl_rtup_math.h` and `mtl_rtd_math.h` are unchanged; their fix depends on the choice.

**So far.** The compiler emits every float compare as `fcmp fast` (no NaN, no infinity assumed),
turns `(w > 0.0f) ? w : 0.0f` into a `maxnum` that carries the same flags, and folds a plain
`x != x` NaN test to the constant 0. `isfinite` and `isnan` do not fold: the Metal library lowers
them to an integer test of the float's bit pattern in every math mode, the same IR as the bit
helper the four fixes introduced (`MTL_RTT_BITS`). Both the library call and the helper test a
value that fast math produced, which LLVM's rules leave undefined when it is a NaN, so under fast
math neither is a guarantee past the compiler's front end; with fast math off both are exact. With
`METAL_FAST_MATH=no` every pin below passes the pins' comparator against the default build; frames
change by at most 20 levels in a channel, on at most 8.5% of the pixels (`rt-all-metalfx2`), and
most RT frames by a few levels on under 0.1%. `relaxed` stays within 1 level of the default, 3 in
`rt-all-metalfx2`.

## The compiler and its math modes

The toolchain on this host is `Apple metal version 32023.922 (metalfe-32023.922.4)`, macOS SDK
27.2. `xcrun metal --help` names the option:

```
  -fmetal-math-mode=<value>
                          Controls floating-point optimizations: fast (allows aggressive, unsafe floating-point optimizations) | relaxed (allows aggressive, unsafe floating-point optimizations but preserves infs and nans) | safe (disables unsafe floating-point optimizations). Default is 'fast'.
```

(`-fmetal-math-fp32-functions=fast|precise`, a separate option, picks the `metal::fast` or
`metal::precise` single-precision library functions; it is left at its default in every build
here.) The default and `-fmetal-math-mode=fast` emit byte-identical IR. What each mode writes into
the IR, read from the compiled kernels:

| Mode | Float compares | Function attributes | Flag for the GPU compiler |
|---|---|---|---|
| fast (default) | `fcmp fast` (`nnan ninf nsz arcp contract afn reassoc`) | `"no-nans-fp-math"="true"`, `"no-infs-fp-math"="true"`, `"unsafe-fp-math"="true"` | `air.compile.fast_math_enable` |
| relaxed | `fcmp reassoc nsz arcp contract afn` (no `nnan`, no `ninf`) | `"unsafe-fp-math"="true"`, `"approx-func-fp-math"="true"`; no `no-nans` or `no-infs` | `air.compile.fast_math_disable` |
| safe | plain `fcmp` | `"no-trapping-math"="true"` only | `air.compile.fast_math_disable` |

The AIR is compiled again, to the GPU's code, when the library is loaded; that step is not
observable here, so what follows is the front end's output, the last point the source's intent
can be read from.

## The lowering of the guards

A probe kernel per guard (the source is under *Reproduce*), compiled with `xcrun metal -S
-emit-llvm` in each mode. The `mtl_rtup_math.h` lines are TASK126's; the `mtl_rtd_math.h` ones are
the three `isfinite` guards in the header FIX222 edited.

| Guard | Source | fast (default) | relaxed / safe |
|---|---|---|---|
| G1 `mtl_rtup_div` | `!(v > 0.0f) \|\| !isfinite(v)` (`mtl_rtup_math.h:62`) | `fcmp fast ogt`; `isfinite` an integer test, not folded | `fcmp ogt` (relaxed: without `nnan`); the same integer test |
| G2 `mtl_rtup_tap_w` | `(w > 0.0f) ? w : 0.0f` (`:152`) | no compare: `tail call fast float @llvm.maxnum.f32(float %w, float 0.0)` | `fcmp ogt` and `select`: a NaN gives 0 |
| G3 `mtl_rtup_weights` | `isfinite(e)` (`:205`) | integer test, not folded, of `e = select fast (fcmp fast ogt dn, d), fsub fast, fsub fast` | the same test of `e` from plain `fsub` |
| G4 `mtl_rtup_light` | `!(ws > 0.0f)` (`:336`) | `fcmp fast ogt` then `select ..., float 1.0` | `fcmp ogt` then `select`: a NaN gives 1 |
| D1 `mtl_rtd_add` | `!(w > 0.0f) \|\| !isfinite(w) \|\| !isfinite(v)` (`mtl_rtd_math.h:187`) | `fcmp fast ogt`; both `isfinite` integer tests, not folded | `fcmp ogt`; the same tests |
| D2 `mtl_rtd_result` | `isfinite(mean)` (`:216`) | integer test of `mean = fdiv fast`, not folded | the same test of a plain `fdiv` |
| D3 `mtl_rtd_result` | `isfinite(v)` (`:221`) | integer test, not folded | the same |
| control | `isnan(x)` | `and i32 %x, 2147483647` then `icmp ugt i32 ..., 2139095040` | the same |
| control | `x != x` | **folded away**: the kernel stores the constant 0 | `fcmp uno` |
| control | `mtl_rtt_positive(a * b)` (FIX212's helper) beside `isfinite(a * b)` | `fmul fast`, then `bitcast` and `icmp ult` (helper) and `and`/`icmp ne` (isfinite) of the same value | plain `fmul`, the same tests |

The `isfinite` lowering, from the probe (fast):

```
  %9 = bitcast float %6 to i32
  %10 = and i32 %9, 2139095040        ; 0x7f800000, the exponent
  %11 = icmp eq i32 %10, 2139095040   ; not finite
```

G2 in fast mode, the compare replaced by a `maxnum` with the fast flags:

```
  %56 = fmul fast float %55, %44
  %57 = tail call fast float @llvm.maxnum.f32(float %56, float 0.000000e+00)
```

and in safe mode:

```
  %57 = fcmp ogt float %56, 0.000000e+00
  %58 = select i1 %57, float %56, float 0.000000e+00
```

The `x != x` control, fast, then safe:

```
define void @p_c_selfne(... %0, ... %1, i32 noundef %2) {
  %5 = getelementptr inbounds i32, i32 addrspace(1)* %1, i64 %4
  store i32 0, i32 addrspace(1)* %5, align 4

  %6 = load float, float addrspace(1)* %5, align 4
  %7 = fcmp uno float %6, 0.000000e+00
```

**Reading.**

- Every compare guard (G1's first half, G2, G4, D1's first half) is a fast compare in the default
  build. Under `nnan` a NaN operand makes the result poison, so "a NaN fails" is not what the IR
  says; G2 is not a compare at all any more.
- `isfinite` does not fold to true, in any mode: the Metal library writes it as the integer test
  that FIX212's `MTL_RTT_BITS` helper writes by hand, and the IR of the two is the same shape. So
  `isfinite` is exactly as strong as the bit helper, no weaker.
- Neither is a guarantee under fast math: both test a value an `fsub fast`, `fmul fast` or `fdiv
  fast` produced, and such a value is poison when it would be a NaN. The front end keeps the tests;
  whether the GPU compiler keeps them is not observable from here, and the IR permits it not to.
- G1 (`mtl_rtup_div`) has no shader caller: `rm_rtshadowscene.c`, `rm_rtsunscene.c` and
  `rm_rtwaterscene.c` call it on the host, in C built without fast math, so its guard holds there.
- In relaxed and safe mode every guard means what its comment says.

### The guards in the real kernels

`rm_rtshadow_lo.metal` (the shadows' reduced-size unit, which calls `mtl_rtup_weights` and
`mtl_rtup_light`) compiled with `-gline-tables-only`, each instruction matched to its source line
by its debug location:

```
fast:
mtl_rtup_math.h:144  %1122 = fcmp fast ogt float %1121, 0.000000e+00
mtl_rtup_math.h:152  %1152 = tail call fast float @llvm.maxnum.f32(float %1151, float 0.000000e+00)
mtl_rtup_math.h:203  %1182 = fcmp fast ogt float %1181, %936
mtl_rtup_math.h:203  %1185 = select fast i1 %1182, float %1183, float %1184
                     %1186 = bitcast float %1185 to i32            ; isfinite(e), line 205
                     %1187 = and i32 %1186, 2139095040
                     %1188 = icmp eq i32 %1187, 2139095040
mtl_rtup_math.h:336  %1507 = fcmp fast ogt float %1505, 0.000000e+00
mtl_rtup_math.h:336  %1509 = select i1 %1507, float %1508, float 1.000000e+00
safe:
mtl_rtup_math.h:144  %1080 = fcmp ogt float %1079, 0.000000e+00
mtl_rtup_math.h:152  %1111 = fcmp ogt float %1110, 0.000000e+00
mtl_rtup_math.h:152  %1112 = select i1 %1111, float %1110, float 0.000000e+00
mtl_rtup_math.h:203  %1140 = fcmp ogt float %1139, %901
mtl_rtup_math.h:336  %1460 = fcmp ogt float %1458, 0.000000e+00
mtl_rtup_math.h:336  %1462 = select i1 %1460, float %1461, float 1.000000e+00
```

`rm_rtdenoise.metal` (`mtl_rtd_add`, `mtl_rtd_result`), fast: line 187 is `fcmp fast ogt` beside
two `bitcast`/`and i32 ..., 2139095040`/`icmp eq` tests; lines 216 and 221 select on the same
integer tests.

Counts over the whole unit, per mode (`fcmp`, the integer `isfinite` tests, and the `maxnum` and
`minnum` calls fast math forms out of compares):

| Unit | Mode | fcmp | of which fast | isfinite tests | maxnum | minnum |
|---|---|---|---|---|---|---|
| `rm_rtsun_lo` | fast | 28 | 28 | 5 | 4 | 6 |
| | relaxed | 38 | 0 | 5 | 0 | 0 |
| | safe | 40 | 0 | 5 | 0 | 0 |
| `rm_rtshadow_lo` | fast | 65 | 65 | 1 | 1 | 14 |
| | relaxed | 80 | 0 | 1 | 0 | 0 |
| | safe | 96 | 0 | 1 | 0 | 0 |
| `rm_rtwater_lo` | fast | 121 | 121 | 10 | 18 | 3 |
| | relaxed | 139 | 0 | 10 | 0 | 0 |
| | safe | 154 | 0 | 13 | 0 | 0 |
| `rm_rtdenoise` | fast | 9 | 9 | 4 | 1 | 4 |
| | relaxed | 14 | 0 | 4 | 0 | 0 |
| | safe | 15 | 0 | 4 | 0 | 0 |

Fast math removes a fifth to two fifths of the compares (folded, or merged into `maxnum`/`minnum`).

## Option (a) prepared: `METAL_FAST_MATH`

`make ref_metal METAL_FAST_MATH=<yes|relaxed|no>` (Makefile, documented there and in
`doc/020_installation.md`; `make config` prints it). `yes`, the default, passes no option, so the
shader commands are the ones the build always ran; `relaxed` passes `-fmetal-math-mode=relaxed`,
`no` `-fmetal-math-mode=safe`. A stamp per mode (`build/<release|debug>/ref_metal.math-<mode>.mode`,
as `ref_gl1`'s mode stamp) rebuilds `ref_metal.metallib` whenever the mode changes, and `make -q`
stays true for a build in its own mode. Any other value stops the build with an error. The default
is unchanged; changing it is the owner's choice.

## Pins

Recorded on the build host from commit d56ef7500 (this branch's switch), 640 x 480, demo1,
every 30th frame (23 frames a scenario), `PINS_SEED=12345` for every scenario, `vid_renderer
metal`. The three builds are one engine: `quake2` and `ref_metal.dylib` are byte-identical across
them, only `ref_metal.metallib` differs. The default build's metallib is byte-identical to one
built by main's own commands (no math option), so the default is unchanged. Each mode records into
its own pin store; the default was recorded twice for the noise floor. The scenarios are the card's
(`world`, `rt-all-metalfx2`, `rt-shadows`, `rt-ao`, `rt-water`, `rt-sun`) and the three that trace
below the drawn size and so run `mtl_rtup_math.h` (`rt-shadows-half`, `rt-sun-half`,
`rt-water-half`).

Frame by frame: frames byte-identical, frames that differ, and the worst frame's largest channel
difference (levels of 255), differing pixels (of 307200) and pixels over 8 levels (the comparator's
"bad"):

| Scenario | default run 2 | relaxed: identical / differ, worst | no (safe): identical / differ, worst |
|---|---|---|---|
| `world` | 23 identical | 22 / 1, 1 level, 90 px, 0 bad | 21 / 2, 4 levels, 91 px, 0 bad |
| `rt-all-metalfx2` | 23 identical | 1 / 22, 3 levels, 24843 px (8.1%), 0 bad | 0 / 23, 20 levels, 26246 px (8.5%), 6 bad |
| `rt-shadows` | 23 identical | 19 / 4, 1 level, 99 px, 0 bad | 11 / 12, 4 levels, 107 px, 0 bad |
| `rt-ao` | 23 identical | 22 / 1, 1 level, 79 px, 0 bad | 1 / 22, 19 levels, 176 px, 2 bad |
| `rt-water` | 23 identical | 22 / 1, 1 level, 3 px, 0 bad | 20 / 3, 13 levels, 72 px, 3 bad |
| `rt-sun` | 23 identical | 22 / 1, 1 level, 95 px, 0 bad | 20 / 3, 13 levels, 97 px, 1 bad |
| `rt-shadows-half` | 23 identical | 19 / 4, 1 level, 99 px, 0 bad | 11 / 12, 4 levels, 110 px, 0 bad |
| `rt-sun-half` | 23 identical | 22 / 1, 1 level, 95 px, 0 bad | 20 / 3, 4 levels, 96 px, 0 bad |
| `rt-water-half` | 23 identical | 22 / 1, 1 level, 5 px, 0 bad | 20 / 3, 13 levels, 263 px, 2 bad |

The pins' comparator (`scripts/pins/framediff.c`, default thresholds 0.02 and 0.005) passes every
frame of both modes against the default: the worst mean difference is 0.000204 and the worst bad
fraction 0.000020 (`rt-all-metalfx2`, safe); relaxed's worst is 0.000136 and 0.

**Reading.** Every difference is small and passes the comparator; none is the size a NaN reaching
the picture would leave. The IR's flags say how the two modes differ: `safe` drops FMA contraction
(`contract`) and the approximate functions (`afn`) as well as the NaN and infinity assumptions, and
moves up to 20 levels; `relaxed` keeps `contract` and `afn` and moves at most 3. Why
`rt-all-metalfx2` differs on nearly every frame in both modes, while the single effects differ on a
few, was not traced here (it runs every effect, the temporal history and MetalFX upscaling). Either
mode changes some frame, so option (a) re-pins.

## Option (b) sketched, not applied

**The file set, derived.** Every file reachable by `#include` from a `.metal` file, from the
compiler's own dependency output:

```
for f in src/client/refresh/metal/*.metal; do xcrun -sdk macosx metal -MM "$f"; done |
    tr ' \\' '\n\n' | grep -E '\.(h|metal)$' | sort -u
```

39 files: the 20 `.metal` files, `rm_rtshadow_rs_count.h`, and 18 headers under `common/`:
`mtl_gbuf_math.h`, `mtl_hdr_math.h`, `mtl_iq_math.h`, `mtl_retro_math.h`, `mtl_rtao_math.h`,
`mtl_rtd_math.h`, `mtl_rtdir_math.h`, `mtl_rtm_math.h`, `mtl_rtmt_math.h`, `mtl_rtp_math.h`,
`mtl_rtpd_math.h`, `mtl_rts_math.h`, `mtl_rtsky_math.h`, `mtl_rtsun_math.h`, `mtl_rtt_math.h`,
`mtl_rtup_math.h`, `mtl_rtw_math.h`, `mtl_shader_math.h`. A text walk of the quoted includes (each
resolved against the including file's directory, then `src/client/refresh/metal/`) gives the same
39. `mtl_iq_math.h` (included by `rm_gbuf.metal`) is in the set but not among the Makefile's
`ref_metal.metallib` prerequisites, so an edit to it does not rebuild the library: AR-22's
hand-kept list, one header short (TASK263).

**The guard forms in that set**, comments left out (`grep -nE '\bisfinite\b|\bisnan\b|NaN fails'`,
then the negated-compare form `!(x op c)`):

- `isfinite`: `common/mtl_rtd_math.h:187` (twice), `:216`, `:221`; `common/mtl_rtup_math.h:62`, `:205`.
- `isnan`: `common/mtl_rtao_math.h:94` (`#define MTL_RTAO_ISNAN isnan`), used at
  `common/mtl_rtao_math.h:455` and `common/mtl_rtsun_math.h:92` (three calls).
- "written so that a NaN fails": `common/mtl_rtd_math.h:123`, `:134`, `:162`, `:280`;
  `common/mtl_rtup_math.h:61`, `:151`, `:335`.
- The negated compare `!(x > c)` and kin, which reads as a NaN guard whether or not it is commented:
  `common/mtl_hdr_math.h:132`, `:137`, `:168`, `:173`, `:178`; `common/mtl_rtd_math.h:135`, `:187`,
  `:209`; `common/mtl_shader_math.h:274`; `common/mtl_gbuf_math.h:103`; `common/mtl_rtm_math.h:340`;
  `common/mtl_rtao_math.h:247`; `common/mtl_rts_math.h:197`, `:241`, `:272`, `:299`, `:324`, `:620`,
  `:675`, `:778`; `common/mtl_rtsky_math.h:105`, `:138`; `common/mtl_rtup_math.h:62`, `:69`, `:144`,
  `:336`; `common/mtl_rtw_math.h:238`, `:326`, `:357`, `:399`, `:587`, `:679`, `:810`, `:868`;
  `common/mtl_rtdir_math.h:243`, `:267`, `:292`, `:383`, `:428`; `rm_gbuf.metal:329`;
  `rm_rtmodel.metal:113`, `:146`; `rm_rtdir.metal:176`, `:242`, `:307`, `:389`, `:477`, `:640`;
  `rm_rtshadow.metal:192`, `:242`, `:490`, `:800`; `rm_rtwater.metal:223`, `:728`, `:1015`;
  `rm_rtsun.metal:134`, `:210`, `:673`; `rm_rtao.metal:140`; `rm_shaders.metal:113`, `:232`.
  Not all of these meet a NaN (a ray's `min_distance < max_distance` is the host's numbers); the
  list is what a text rule over the derived set would have to judge.
- Two copies of the bit-pattern helper: `MTL_RTT_BITS` (`common/mtl_rtt_math.h`) and `MTL_RTM_BITS`
  (`common/mtl_rtm_math.h:174`, `:189`).

What option (b) would still not settle: the compiler lowers `isfinite` to the very integer test the
helper writes (above), so banning `isfinite` in favour of the helper changes the text, not the IR;
both rest on a value fast math may already have made poison.

## Reproduce

The probe (one kernel per guard; save as `t261_probe.metal` outside the repository):

```
#include <metal_stdlib>
using namespace metal;
#include "common/mtl_shader_math.h"
#include "common/mtl_rtd_math.h"
#include "common/mtl_rtup_math.h"

kernel void p_g1_div(device const float *in [[buffer(0)]], device uint *out [[buffer(1)]], uint i [[thread_position_in_grid]])
{ out[i] = mtl_rtup_div(in[i]); }
kernel void p_g2_tap_w(device const mtl_rtup_in_t *in [[buffer(0)]], device float *out [[buffer(1)]], uint i [[thread_position_in_grid]])
{ out[i] = mtl_rtup_tap_w(in[i], 0); }
kernel void p_g3_weights(device const mtl_rtup_in_t *in [[buffer(0)]], device mtl_rtup_out_t *out [[buffer(1)]], uint i [[thread_position_in_grid]])
{ out[i] = mtl_rtup_weights(in[i], 2u); }
kernel void p_g4_light(device const mtl_rtup_out_t *in [[buffer(0)]], device const float4 *v [[buffer(1)]],
		device mtl_rtup_light_t *out [[buffer(2)]], uint i [[thread_position_in_grid]])
{ out[i] = mtl_rtup_light(in[i], 1, 1, 1, 1, v[i].x, v[i].y, v[i].z, v[i].w); }
kernel void p_d1_add(device const float2 *in [[buffer(0)]], device mtl_rtd_acc_t *out [[buffer(1)]], uint i [[thread_position_in_grid]])
{ out[i] = mtl_rtd_add(out[i], in[i].x, in[i].y); }
kernel void p_d23_result(device const mtl_rtd_acc_t *a [[buffer(0)]], device const float2 *in [[buffer(1)]], device float *out [[buffer(2)]],
		uint i [[thread_position_in_grid]])
{ out[i] = mtl_rtd_result(a[i], in[i].x, in[i].y); }
kernel void p_c_isnan(device const float *in [[buffer(0)]], device uint *out [[buffer(1)]], uint i [[thread_position_in_grid]])
{ out[i] = isnan(in[i]) ? 1u : 0u; }
kernel void p_c_selfne(device const float *in [[buffer(0)]], device uint *out [[buffer(1)]], uint i [[thread_position_in_grid]])
{ out[i] = (in[i] != in[i]) ? 1u : 0u; }
kernel void p_c_bits(device const float2 *in [[buffer(0)]], device uint2 *out [[buffer(1)]], uint i [[thread_position_in_grid]])
{ const float x = in[i].x * in[i].y; out[i] = uint2(mtl_rtt_positive(x) ? 1u : 0u, isfinite(x) ? 1u : 0u); }
```

```
R=src/client/refresh/metal          # from the top of the checkout
for m in fast relaxed safe; do
    xcrun -sdk macosx metal -S -emit-llvm -fmetal-math-mode=$m -I $R "$OUT/t261_probe.metal" -o "$OUT/probe.$m.ll"
    for k in rm_rtsun_lo rm_rtshadow_lo rm_rtwater_lo rm_rtdenoise; do
        xcrun -sdk macosx metal -S -emit-llvm -fmetal-math-mode=$m $R/$k.metal -o "$OUT/$k.$m.ll"
        xcrun -sdk macosx metal -S -emit-llvm -gline-tables-only -fmetal-math-mode=$m $R/$k.metal -o "$OUT/$k.$m.g.ll"
    done
done
xcrun -sdk macosx metal -S -emit-llvm -I $R "$OUT/t261_probe.metal" -o "$OUT/probe.default.ll"
cmp "$OUT/probe.default.ll" "$OUT/probe.fast.ll"     # the default is fast
grep -c 'fcmp fast' "$OUT/rm_rtshadow_lo.fast.ll"
grep -c 'and i32 %[0-9]*, 2139095040' "$OUT/rm_rtshadow_lo.fast.ll"
```

`$OUT` is any directory outside the repository. In a `.g.ll` file an instruction's `!dbg !N` names
a `DILocation` whose `line:` and scope's `DIFile` give its source line.

The pins, one build at a time (`$T` a directory outside every repository, `$Q2DATA` the directory
holding `baseq2/`):

```
for m in yes relaxed no; do
    scripts/bench/bench.sh lock run build -- make client game ref_metal METAL_FAST_MATH=$m
    mkdir -p "$T/rel-$m/baseq2"
    cp release/quake2 release/ref_metal.dylib release/ref_metal.metallib "$T/rel-$m/"
    cp release/baseq2/game.dylib "$T/rel-$m/baseq2/"
    for s in world rt-all-metalfx2 rt-shadows rt-ao rt-water rt-sun rt-shadows-half rt-sun-half rt-water-half; do
        PINS_STORE="$T/store-$m" PINS_BASEDIR="$Q2DATA" PINS_BIN="$T/rel-$m/quake2" PINS_SEED=12345 \
            BENCH_LOCK=0 scripts/pins.sh record metal $s --replace
    done
done
# the default's second record, for the noise floor, into its own store
for s in world rt-all-metalfx2 rt-shadows rt-ao rt-water rt-sun rt-shadows-half rt-sun-half rt-water-half; do
    PINS_STORE="$T/store-yes2" PINS_BASEDIR="$Q2DATA" PINS_BIN="$T/rel-yes/quake2" PINS_SEED=12345 \
        BENCH_LOCK=0 scripts/pins.sh record metal $s --replace
done
```

The two default stores and the two other modes' stores were compared frame by frame against
`store-yes`. The byte and per-pixel comparison (the count of differing pixels and the largest
channel difference) was a local script that is not in this repository; the comparator result is
`scripts/pins/framediff.c` at its default thresholds. All of it was recorded from d56ef7500, whose
Makefile and sources equal this slice's head for the metallib (the later commits change only
documentation).

The engine is copied out (`PINS_BIN`) because `record` asks `make -q` about `release/`, which is
current only for the mode it was last built in. Each frame pair is then compared byte for byte and
per pixel (the largest channel difference), and with `scripts/pins/framediff.c` at its default
thresholds. Delete the copied `release/` products before the gate.

## Open decision

The owner chooses; this slice changes no default.

- **(a) Fast math off for `ref_metal.metallib`**, pinned once: `METAL_FAST_MATH=no`
  (`-fmetal-math-mode=safe`), or `relaxed`, which the compiler documents as keeping NaNs and
  infinities while keeping the other fast optimizations. Either makes every guard in the shaders
  mean what its comment says, the four fixes' bit helpers included, with no list to keep. Measured
  so far: every pin passes the comparator; safe changes up to 20 levels on up to 8.5% of a frame,
  relaxed up to 3 levels (1 outside `rt-all-metalfx2`); safe keeps 27% to 67% more compares in
  the IR than fast (relaxed 15% to 56%), the compares fast math folds away. The pins would be
  re-recorded once, with this reason.
- **(b) Keep fast math**, merge `MTL_RTT_BITS` and `MTL_RTM_BITS` into one header, derive the guard's
  file set from the `.metal` files' includes (the `-MM` command above: 39 files today), and ban
  `isfinite`, `isnan` and the "a NaN fails" form there. Measured so far: no pin change (nothing is
  applied). The IR above shows the limit: `isfinite` already is the integer test the helper writes,
  and under fast math both test a value that is undefined when it is a NaN.

What the timing window must still measure (decision 0014, information only): the RT cells' GPU
time, from the bench's RT cases, with the default metallib, `METAL_FAST_MATH=relaxed` and
`METAL_FAST_MATH=no`, swapped beside the same `quake2` and `ref_metal.dylib`.
