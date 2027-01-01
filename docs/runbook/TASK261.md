# The Metal shaders are not built with fast math (TASK261, FIX571)

`METAL_FAST_MATH=relaxed` is the Makefile's default: each shader of `ref_metal.metallib` is compiled with
`-fmetal-math-mode=relaxed`, in every build that makes the library. Relaxed math keeps NaNs and infinities, so
a float compare of a value, written so that a NaN fails, means that, and so do `isfinite` and `isnan`. A test made
with arithmetic does not: relaxed math may reorder and cancel (`reassoc`, `nsz`), so it takes `x - x` for 0 and
folds `x - x == 0.0f` to true. A new kernel asks "is it finite" with `isfinite` or `mtl_rtt_finite`
(`common/mtl_rtt_math.h`), and the check counts the tests (see "A guard made with arithmetic").

## Safe first, relaxed since FIX571

TASK261 took fast math away and built with `-fmetal-math-mode=safe`. FIX571 (#1790) changed that to `relaxed`. What
TASK261 wanted holds in both for the guards it listed: the tables of the lowering below show the same compares and
the same integer tests in `relaxed` and in `safe`, and no `maxnum` in place of a compare. One guard that those tables
do not hold was lost in relaxed math and is written anew (next section but one). What differs is the speed, and the cost given under
"The decision" was far too low. Its two cells draw at the 60 frames a second of the display, where the GPU lowers its
clock (about 800 MHz in the first of them today, 1,380 to 1,470 in the case below), so their GPU times say little about
the work; that is the likely reason, not a traced one. Measured on 2026-12-30 on the bare-metal M6 at 5120x2880,
macOS 27.3.1, c86d8eac7, in one evening, one case after the other:

| Case | safe | relaxed | fast |
|---|---|---|---|
| `rtcost-5k-e-all-s0`, every effect at full size, GPU ms a frame, median, 3 runs | 18.61, 18.63, 18.68 | 15.72, 15.83, 15.87 | 15.65, 15.67, 15.80 |
| the same, frames a second | 51.2 in each | 56.5, 57.2, 57.8 | 57.0, 58.1, 58.5 |
| the same, the water pass's trace with no water in view, ms | 3.79 | 2.43 | 2.43 |
| Enhanced without a scaler, a frame's own GPU ms, median, 3 runs | 31.13, 31.20, 31.27 | 29.63, 29.82, 31.73 | 29.69, 29.80, 29.85 |
| Ray traced from half the size, the same, 1 run | 103.8 | 102.5 | not measured |
| `rtcost-5k-a-all-default`, held at 60 a second, GPU ms, 3 runs | 12.12, 12.12, 12.17 | not measured | 12.06 to 12.40 (November) |

38eb66a51, from before the change, drew 55.2 to 57.7 frames a second in six runs of the first case on that evening, with
the same 2.43 (the bench stored none of them: the GPU was over its bound just before or after four of the six). So the
mode was the whole of what the case had lost, and neither the system nor another change had a part. One of the three
relaxed runs of Enhanced was no faster than the safe ones; the cause is not known.

The compiler marks some products as `fast` in the relaxed mode too: where it takes a common constant out of a sum
itself, the new product carries the flag, so a NaN would be undefined there. Six instructions of the library had it,
two `fmul fast` in each of three functions (`rm_gb_lm_sample`, `rm_lm_sample_cubic`, `rm_fragment_ripple`), from two
formulas, the middle weight of the bicubic lightmap filter (`mtl_bspline_weights`) and the ripple of the water
(`mtl_water_ripple`). Both now have the constant multiplied out by hand, which moves a weight by at most 1.2e-7 and the
ripple by at most 9.3e-10 of the picture (the old and the new formula on the host, a grid of 2001 x 2001 values,
`-ffp-contract=off`). `tests/check-ref-metal.sh` refuses such an instruction in the built library,
so a new formula of this kind is found there; the cure is the same.

Pins, safe against relaxed, both built from 9d971bebe, so both with the two formulas as they are now: 18 of the 76
scenarios, 23 frames each, `PINS_SEED=12345`, 640x480, all passed. 9 have no difference
(`world`, `dlights`, `world-lmcubic`, `skywater`, `rt-shadows`, `rt-shadows-half`, `rt-sun-half`, `retro`, `hdr`); the
largest mean difference of the others is 0.0002 against the limit of 0.02 (`rt-all-metalfx2`, `rtprimary-metalfx2`), and
0.000005 or less in the rest; the largest share of bad pixels is 0.000052 (`rtprimary-world`), then 0.000016
(`rt-all-metalfx2`), against the limit of 0.005. That run compares the modes, not this change with `main`, and no
scenario draws the ripple (`r_water_ripple` is 0 in every pin). The two builds differ only in `ref_metal.metallib`,
which is not part of a pin's name:
record one of them without `PINS_BIN`, or the second record takes the place of the first.

Pins, `main` against this change (the rework after the review): `main` at 40975c151, built from a `git archive`
extract (safe math, the two formulas as they were), given through `PINS_BIN`; the change at 23de11f9c, the worktree's
own build (relaxed math, the formulas multiplied out, `mtl_rtt_finite` in the warp index), without `PINS_BIN`. The two
`quake2` executables are the same bytes and the two libraries are not, and each pair of records has two names.
`PINS_SEED=12345`, 640x480, the comparator's limits of 0.02 (mean) and 0.005 (bad pixels):

| Scenario | Demo, frames | `main` against the change | `main` against `main` again |
|---|---|---|---|
| `world-lmcubic` | `demo1.dm2`, 23 | passes: mean 0.000000 and no bad pixel in every frame; no frame is the same bytes, the largest difference of a channel is 4 of 255 | not recorded |
| `dlights-lmcubic` | `demo1.dm2`, 23 | passes: mean 0.000004 at most (frame 8), no bad pixel; no frame the same bytes, largest difference 4 | not recorded |
| `skywater` | `water.dm2` (the pool of base1, `scripts/pins.sh make-demo water`), 4, the last 2 under water | passes: all 4 frames the same bytes | the same bytes |
| `skywater` with one more line, `set r_water_ripple 1` | the same | passes: mean 0.000000, no bad pixel; the 2 frames above the water the same bytes, the 2 under it differ by 1 of 255 at most | the same bytes |

The last row is not a scenario of the repository: every pin runs with `r_water_ripple 0`, so none reaches
`mtl_water_ripple`, and the file was made for this run and deleted. That it draws the ripple is seen from its own
frames: the two under water differ from `skywater`'s in 14 % and 5 % of the pixels, the two above it in none.

Then all 76 scenarios of the repository, TASK414's head (239171366, safe math) against this change merged onto it
(466027b2b, relaxed math), on 2026-12-31 on an Apple M6, `PINS_SEED=12345`, 640x480: all pass at their present
tolerances. 75 with `demo1.dm2`, 23 frames each, those with `md5` in their name with data that has the detailed models,
and `cinematic` with `idlog.cin` and `PINS_EVERY=7`, 12 frames. 19 have no difference that the comparator counts,
`cinematic` among them. The largest mean difference is 0.000519 against the limit of 0.02 (`iq-mask-depth`), the largest
share of bad pixels 0.000879 against 0.005 (`rtprimary-vis`). Not compared: a size other than 640x480, a GPU other than
the Apple M6.

## A guard made with arithmetic (FIX571)

`mtl_rtw_warp_index` (`common/mtl_rtw_math.h`, the index into the water's turbulence table) gave 0 for a value that
is not finite through `if (!(x - x == 0.0f))`. In safe math that is `fsub x, x` and `fcmp oeq`; in relaxed math
neither is left, and a NaN or an infinity went into `trunc` and the conversion to an integer (the index is masked
with 255, so nothing was read out of bounds; the index was undefined where the header says 0). The instructions that
replace it carry `reassoc nsz arcp contract afn` and none of `fast`, `nnan`, `ninf`, so the library leg of the check,
which looks for those three, saw nothing: that list of flags says that no instruction assumes a NaN away, and it does
not say that every guard is still there. The guard is `mtl_rtt_finite` now, an integer test of the bit pattern
(`and` with 0x7f800000, `icmp`), which a probe kernel shows unchanged in safe, relaxed and fast math, as `isfinite`
is. It was the only test of this form: no other line of a `.metal` file or of a header one includes subtracts,
divides or compares a value with itself (searched by a script over the sources, and by the counts below).

Every compare that differs between the two modes, all 22 shaders compiled to LLVM text with
`-fmetal-math-mode=safe` and `=relaxed` (compiler 32023.928, before the rewrite: 1665 `fcmp` in safe, 1527 in relaxed,
138 fewer):

| What | Compares | Why it is no lost guard |
|---|---|---|
| `x < 0 ? -x : x` is `llvm.fabs` in relaxed | 129 fewer | `fabs` of a NaN is a NaN; the compare that follows is the same |
| the compare of such an `abs` that something else reads too stays beside the `fabs` | 15 more (6 in `rm_shaders`, 3 in each water shader) | the same compare, kept once |
| `mtl_rtw_normal` is inlined into both trace kernels in safe, and one function called twice in relaxed | 12 fewer (4 `fcmp ogt` in each of `rm_rtwater`, `rm_rtwater_lo`, `rm_rtwater_rs`) | the four compares are in the one function |
| `x - x == 0.0f` of `mtl_rtw_warp_index` | 12 fewer (4 `fcmp oeq` in each water shader) | **it was one**: rewritten, above |
| `a >= b` written as `b <= a` | 12 `oge` fewer, 12 `ole` more | the same compare |

129 + 12 + 12 - 15 = 138. The integer tests differ too: `icmp ugt x, 0x7f800000` is `icmp ult x, 0x7f800001` with
the branches exchanged in places, which is the same test, and six are gone, three in each of `rm_rtwdenoise` and
`rm_rtwater_lo`. Those are `isfinite(v)` in `mtl_rtd_result` where `mtl_rtd_rresult` asks it at the strength 1: a `v`
that is not finite gives the mean, and so does `v + 1 * (mean - v)` once relaxed math may reassociate it, so both
outcomes are one value and no test is left to make. The NaN case still gives the mean; for a finite `v` the result is
the mean itself and not `v + (mean - v)`, a difference of rounding. No way of writing the test keeps it.

The check holds this from now on (block (n), "the count"): each shader's NaN tests are counted in safe math and in
the build's mode (an integer test of the exponent bits, an ordered or unordered compare, a compare of a value with
itself, a compare of `x - x` with 0), and fewer in the build's mode is red but for those six, listed with their
reason (`guard_known`). After the rewrite the shaders hold 149 such tests in relaxed math and 155 in safe.
What it does not see: a guard that some other transformation removes together with an equal number of new tests in
the same file, and a guard that is wrong in safe math already (Limits).

The sections below are TASK261's. Where they say "safe" for what is built now, read "relaxed"; the check and the build
are described as they are now.

## The decision

The architecture review's AR-17 (window 62) found that FIX212, FIX213, FIX219 and FIX222 fixed one
cause four times: the Metal shaders were built with fast math, so a float compare "written so that a NaN
fails" became a compare that assumes no NaN. Each fix was pinned in `tests/check-ref-metal.sh` over a
hand-kept list of files and names, and `common/mtl_rtup_math.h` (TASK126) was in none of them. Two ways
were open:

- **(a) Fast math off for the library.** Taken: #925, applied as its stated default (record 0019). It
  makes a guard that is a compare, `isfinite` or `isnan` mean what it says, those of `mtl_rtup_math.h` and
  `mtl_rtd_math.h` included, which are unchanged (the table of the lowering below).
- **(b) Fast math kept**, one bit helper, a guard over the files that the `.metal` files include, and a ban
  of `isfinite`, `isnan` and the "a NaN fails" form there. Not taken. The helper and `isfinite` are both integer
  tests of the pattern, though not the same one (below), and under fast math each tests a value that is undefined
  when it is a NaN: the ban would leave that as it is, and each new kernel would have to keep to it. It would change
  the code too: `mtl_rtup_tap_w` is a `maxnum` call under fast math and would be a compare and a select. (b) keeps
  fast math, so its numbers are the fast column of the cost and the frames of the compiler's default; its
  rewritten guards were never built or timed.

`make METAL_FAST_MATH=yes` or `no` builds the other two modes (fast, and safe, which was TASK261's default);
one line of the Makefile changes the default.

**The cost**, measured for #905 on 2026-11-30 on the bare-metal M6 (5120x2880 full screen, `demo1.dm2`, 3
runs a cell, information only, record 0014):

| Cell | fast: GPU ms | relaxed | off |
|---|---|---|---|
| `rtcost-5k-a-all-default` | 12.06 / 12.15 / 12.40 stored, 12.36 in that window | 12.30 / 12.41 / 12.42 | 12.38 / 12.44 / 12.53 |
| `rtcost-5k-h-all` | 13.85 / 13.90 / 13.91 stored, 13.96 in that window | 13.73 / 13.92 / 14.06 | 13.93 / 13.95 / 14.02 |

That is at most about 0.3 ms, about 2 percent, inside the cells' stored drift bands, at an unchanged frame
rate (58.8 to 59.2). The three modes were timed again on 2026-12-30, where the frame rate is not held (the table
at the top): there the cost of safe is up to a sixth.

## Where a shader is compiled

| Place | Mode before TASK261 | Mode now |
|---|---|---|
| The Makefile's one recipe for a `.air` file, which serves `make ref_metal`, `DEBUG=1`, `macos-app`, `STATIC_MODULES=1 client`, and `make ios` with each `IOS_SDK` the Makefile takes (`iphoneos`, `iphonesimulator`, `appletvsimulator`, `xrsimulator`) | fast | relaxed |
| CI's build, `scripts/ios-sim.sh`, `ios-device.sh`, `release-mac.sh`, the bench and the pins | that recipe, through `make` | the same |
| CI's CodeQL job | no shader (`METAL_SHADERS=no`) | the same |
| The seven compiles in `tests/check-ref-metal.sh` that ask whether a kernel or a mutant of it compiles; the object is thrown away | fast | relaxed |
| `scripts/setup.sh`: one kernel of its own, to see whether the compiler is there; the object is thrown away | fast | fast |
| The renderer at run time | none: it loads the library (`rmb_resource.m`, `newLibraryWithURL:`) and compiles no source | the same |

There is no build for the Apple TV or Vision Pro device: the Makefile refuses those SDKs.

## The check

Block (n) of `tests/check-ref-metal.sh` (segment 24.5 of its line) reads the mode in three places, one clamp, and
counts the NaN tests.

- **The commands.** The dry run of each of the eight builds above must compile each `.metal` file under `src/`,
  found by `find`. A command is judged by a list of what it may hold: after `xcrun -sdk <sdk> metal`, without
  `-MMD`, `-MP` and the files of `-MF`, `-c` and `-o`, what is left must be `-fmetal-math-mode=relaxed`, and for the
  app bundle its `-mmacosx-version-min=` too. A list of what is refused would not do: `-ffp-model=fast`,
  `-ffp-contract=fast`, `-fno-signed-zeros` and `-Xclang -mreassociate` each make the compiler flag a division
  beside the safe mode (tried there), and a response file (`@file`) hides what it holds. A command with no option is refused,
  since fast is what the compiler does then. The four builds of `make ios` are read out of the Makefile: a line that
  starts with `ifeq` or `else ifeq` and names `$(IOS_SDK)` is one more build, and one that cannot be read is red.
  One recipe line of the Makefile may call `metal` with an option or a variable after it; a call that is itself in
  a variable is not counted. No SDK and no Metal compiler is needed: with an `xcrun` that knows only the macOS SDK
  the result was the same.
- **The text.** No file under `src/client/refresh/metal/` may hold a pragma, but a clang diagnostic's, or the
  words `_Pragma`, `float_control` or `FP_CONTRACT`. A pragma beats the command line, and the library does not show
  each one: with `MTL_RTAO_ISNAN` as a function that returns `f != f` under `#pragma METAL fp math_mode(fast)` the
  test folds to a constant and leaves no flagged instruction (tried on `rm_rtsun` and `rm_rtao`), and a pragma under
  `#if __is_target_os(ios)` is not in the macOS library. The shaders include no file of the repository from outside
  that folder.
- **The product.** `metal-objdump -d` of the library that the check has built: no instruction carries `fast`,
  `nnan` or `ninf`, the flags that assume no NaN or no infinity. Relaxed math's own (`reassoc nsz arcp contract
  afn`) are there and allowed. This is needed beside the commands: with `#pragma METAL fp math_mode(fast)` in a
  file or in a header it includes, the compiler emits `fdiv fast` whatever the command says, and the library
  still says `air.compile.fast_math_disable`.
- **The clamp.** `mtl_clamp_range` (`common/mtl_shader_math.h`, the taps of the bicubic lightmap filter) gives its
  low bound for a NaN. A kernel of one call to it, compiled in the build's mode, must hold two float compares and
  call no function. The host test holds the values (a NaN, the infinities, below, at and above each bound) and
  cannot hold this: `fminf(fmaxf(v, lo), hi)` passes it, since the host's `fmaxf` gives that bound too.
- **The count** (FIX571). Every `.metal` file of the renderer is compiled to LLVM text in safe math and in the
  build's mode, and its tests for a NaN or an infinity are counted in both, as "A guard made with arithmetic" says.
  The product leg cannot do this: a folded guard leaves no flagged instruction. A shader that does not compile in
  either mode is red, and so is a known shortfall that is no longer there, so the list only shrinks. It costs 44
  compiles, about 13 s at four jobs.

On 13d7c2a62 the library with fast math holds 12119 flagged instructions in 170 functions; with it off, none
in 164 (safe, TASK261). Eighteen mutants, each refused by exactly the lines it earns:

- the commands: the default put back to fast; the default put to safe; the app bundle's shaders losing the mode as they get their system
  version;
  the iOS device build with flags of its own; one file with `-ffast-math`; `-ffp-model=fast` in the app bundle, and in
  the four iOS builds; options in a response file; one file left out of the library; a second recipe, with `-sdk` and
  without; a fifth SDK, its condition written without the space, with flags of its own;
- the text: the folded NaN test, and a pragma for iOS alone;
- the product: the whole library relinked with `rm_rtwdenoise` fast, by the pragma in a header it includes and by its
  option;
- the clamp written with `fmin` and `fmax`;
- the count: `mtl_rtw_warp_index` with `x - x == 0.0f` again, four tests fewer in `rm_rtwater`, beside a control
  that is clean without it.

### What went, and what holds it now

| Text pin that went | It refused | Held now by |
|---|---|---|
| FIX212's (segment 7.7) | a float compare in the history's guards (`mtl_rtt_math.h`, `mtl_rtp_math.h`) | block (n); the guards' answers, NaN included, by `rm_rttemporal_test.c` and `rm_rtptemporal_test.c` |
| FIX213's (7.7) | a float compare in `mtl_rtp_world` | block (n); `rm_rtptemporal_test.c` |
| FIX219's (7.97) | a float compare of a G-buffer depth or normal alpha with a number, in a list of files and names; another test in `mtl_rtw_alpha_level` | for the headers, block (n) and `rm_rtwater_test.c`; a compare written the wrong way round in a `.metal` file, by nothing (Limits) |
| FIX222's (7.98) | a float compare of a history weight, in a list of files and names; another test in six functions of `mtl_rtd_math.h` and `mtl_rtpd_math.h` | for the headers, block (n), `rm_rtdenoise_test.c` and `rm_rtpdenoise_test.c`; a compare written the wrong way round in a `.metal` file, by nothing (Limits) |
| TASK191's, in part | another test than the bit pattern in `mtl_rtm_index1` | block (n); `rm_rtmodel_test.c` with its mutant `nan-guard` |

One thing in them is not the math mode's and stays pinned, with a mutant for each header: under Metal
`MTL_RTT_BITS` and `MTL_RTM_BITS` are `as_type<uint>(f)`. The host tests run the other branch, and `(uint)(f)`
compiles too.

To see that the host tests hold the rest, 29 wrong guards were written into the headers one at a time (a
NaN of either sign let through, a test dropped, a bound one step off). The tests refuse 28. The 29th, the
reprojection without its test for a negative position, answers the same, since `mtl_rtt_below` refuses a negative
too. One of the 28, `mtl_rtd_result` without its test of the count, was held by the text pin alone, and is a
case of `rm_rtdenoise_test.c` now. So is its test of a mean that is not finite, which had none.

## The compiler and its math modes

From here to the switch, and in the table of the ray-traced frames, "default" is the compiler's own default, fast,
which was the build's at d56ef7500.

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

## The switch

`METAL_FAST_MATH=<yes|relaxed|no>` (Makefile, `doc/020_installation.md`; `make config` prints it). `yes` passes no
option, `relaxed` `-fmetal-math-mode=relaxed`, `no` `-fmetal-math-mode=safe`; another value stops the build with
an error. A stamp for each mode (`build/<release|debug>/ref_metal.math-<mode>.mode`) rebuilds the library when
the mode changes, so a checkout that was built with fast math builds its library anew at the next `make`.

## The frames

### Without ray tracing: 13d7c2a62 against the new default

On a virtual machine without ray tracing, 640 x 480, `PINS_SEED=12345`. `quake2`, `ref_metal.dylib` and
`game.dylib` of the two builds are byte-identical; only the library differs. The old build was recorded twice,
and the second record is byte-identical in each scenario. Each frame passes the comparator
(`scripts/pins/framediff.c`, limits 0.02 and 0.005). `demo1.dm2` with 23 frames a scenario, but `skywater`
(`water.dm2`, 4 frames). The two bicubic scenarios were recorded again with `mtl_clamp_range` as two compares, and
their frames are byte-identical to the ones before that change. The others were recorded before it; it changes two
functions of the library, `rm_lm_sample_cubic` and its copy for the G-buffer, `rm_gb_lm_sample`:

| Scenario | Frames that differ | Most pixels in a frame (of 307200) | Largest channel difference | Worst score, worst share of bad pixels |
|---|---|---|---|---|
| `hud2d`, `hud2d-scale8`, `hud2d-sharp`, `iq-mask-region` | 0 | 0 | 0 | 0, 0 |
| `world`, `dlights` | 2 | 91 | 4 | 0, 0 |
| `world-scale8` | 2 | 89 | 4 | 0, 0 |
| `world-fullbright` | 2 | 57 | 19, on one pixel | 0, 0.000003 |
| `world-lmcubic` | 23 | 114 | 4 | 0.000001, 0 |
| `dlights-lmcubic` | 23 | 985 | 4 | 0.000004, 0 |
| `world-metalfx1` | 1 | 99 | 6 | 0.000001, 0 |
| `models` | 3 | 91 | 170, on one pixel | 0.000002, 0.000003 |
| `particles`, `particles-cap` | 3 | 91 | 14, on one pixel | 0, 0.000003 |
| `retro` | 1 | 4 | 8 | 0, 0 |
| `retro-filter` | 1 | 16 | 2 | 0, 0 |
| `hdr` | 2 | 1 | 4 | 0, 0 |
| `skywater` | 3 | 6 | 1 | 0, 0 |
| `iq-mask-mat` | 1 | 1 | 40, on one pixel | 0.000001, 0.000003 |
| `iq-mask-depth` | 23 | 47238 | a code of its distance, see below | 0.000519, 0.000866 |

`iq-mask-depth` writes a distance as a 24-bit number over the three channels, so its channel differences say
little: read as numbers, the codes differ by at most 3 (1 on 107057 of the 113639 pixels that differ), in units of
1/16. Why one pixel of `models` differs by 170 levels was not traced. The GPU refuses the temporal and the
denoised scaler and the frame interpolator, and the replacement models are not in the game data here, so
`world-metalfx2`, `world-metalfx3`, `world-metalfx-interp`, `hdr-metalfx2` and the `-md5` scenarios say nothing.

### With ray tracing: d56ef7500, the three modes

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
few, was not traced here (it runs every effect, the temporal history and MetalFX upscaling).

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
`scripts/pins/framediff.c` at its default thresholds. All of it was recorded from d56ef7500, when the
compiler's default was the build's. The Makefile and the shaders have changed since, so these stores show
the three modes of that commit's library and not this one's.

The engine is copied out (`PINS_BIN`) because `record` asks `make -q` about `release/`, which is
current only for the mode it was last built in. Each frame pair is then compared byte for byte and
per pixel (the largest channel difference), and with `scripts/pins/framediff.c` at its default
thresholds. Delete the copied `release/` products before the gate.

## Limits, and what is left

- **The library's `min`, `max`, `clamp` and `saturate` are not covered.** They compile to its fast functions
  (`air.fast_fmax`, `air.fast_clamp`) in every math mode: that is the other option, `-fmetal-math-fp32-functions`,
  which stays at its default. So a guard is a compare, `isfinite` or `isnan`, not a `max`. One place counted on
  `fmax` for a NaN, `mtl_clamp_range`, and is two compares now. The calls that are left were read with the code
  around them, and none was found that counts on the function for a NaN: `saturate` of a vertex colour, of the lit
  texel (`mtl_pixel_light` and `mtl_pixel_light_add` end in compares), of the motion view, of the AO's light and of
  the Retro pass's 8-bit target; `min` of the 2D brightness; `max` of the sky's and the sun's colour, which the C
  side makes finite, and of the shadow ray's tolerance, whose next line is a compare that a NaN fails; `clamp` of
  the ripple's position. No check refuses a new one. On the GPU of the Mac this was written on the fast `fmax`,
  `fmin` and `saturate` gave the low bound for a NaN too (tried by hand on nine values): one GPU, not a rule.
- **A guard written the wrong way round in a `.metal` file is held by nothing.** A guard is the compare that a NaN
  fails: `d < 1.0f`, and not `!(d >= 1.0f)`, which a NaN passes in the safe mode too. The host tests hold that for the
  headers, which they compile. A `.metal` file they do not: `rm_rtdenoise.metal` with
  `(hc.w < 1.0f) || (hc.w >= 16.0f)` in place of `!mtl_rtd_counted(hc.w)`, or `rm_rtdir.metal` with
  `((d >= 1.0f) || (nn.a <= 0.5f)) ? 0u : 1u` for its world test, lets a NaN through, and no check here reads it. The
  pins of FIX219 and FIX222 refused both, as they refused each float compare of those names with a number, right or
  wrong.
- **What is read is the compiler's front end.** The library is compiled again, to the GPU's code, when it is
  loaded, and no test here sees that step.
- **The product is read for the macOS release build**, the others by their commands and the text they share.
- **The ray-traced scenarios were not recorded for this commit.** The table for d56ef7500 is the last
  measurement of them, and the engine has changed since; the M6 records them again.
- **References.** No recorded frame is stored in this repository, and no text pin in `tests/pins/` holds a renderer's
  output, so none changes. Frames recorded with an older commit, in the stores outside the repository, differ from
  new ones as the tables show; a comparison that asks for identical bytes across this commit fails.
- **May be simplified later.** With fast math off the integer guards are correct and not needed: `mtl_rtp_below1`,
  `mtl_rtp_above_half`, `mtl_rtd_counted` and the `mtl_rtt_*` tests can become the float compares that their host tests
  already hold them to, and then `MTL_RTT_BITS` and `MTL_RTM_BITS`, two copies of one macro, go with their pin.
  Nothing depends on it, and each such change alters the compiled kernel, so it needs the ray-traced pins.
