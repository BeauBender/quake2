# TASK309: architecture-review slices

## TASK309 slice a: the mutant-file extractors of check-ci-map fail on a mutant line no rule names

Slice a of the card (#1078), the AR-10 note of the architecture review: `mutfiles` in
`tests/check-ci-map.sh` read the files a check's mutants change, and for `check-gate-parallel.sh`
and `check-bench-entry.sh` a mutant line that no rule matched printed nothing. A bench-entry mutant
on a path with a `/` (the rule took only `^[a-z.-]+\.sh$`) or a new gate-parallel keyword was
never mapped to a "mutants" glob, so a change to its file would not have turned the mutants on.

### What changed (slice a)

- Both extractors end with a rule for any call of a function whose name holds `mut` (a line that
  starts with such a word and a blank, not a comment) that no earlier rule took: it prints
  `unknown-shape-<line>`, and `mutfiles_reached` reports `tests/<check> line <N>: unknown-shape`
  and fails the check. The rules take `next`, so a recognised line is never also flagged.
- Two lines of the current checks had no rule and now have one: `intmut mutant ...` of
  check-gate-parallel (the gate-checks.sh mutant it wraps) and the indented `mutant "pins-$_c-no-lock"
  pins.sh` loops of check-bench-entry (scripts/pins.sh).
- Two mutants, each required to fail: `ar10-bench-entry-slash` (a bench-entry mutant line on
  `scripts/lib/zz.sh`) and `ar10-gate-parallel-keyword` (a `zmut` call with no rule).

### Observed (slice a)

Against origin/main's `mutfiles`, the two appended lines print nothing; against this change
`mutfiles` prints `missing:unknown-shape-<line>` for each, and the unchanged tree passes.

## TASK309 slice b: the safe-area parity test takes each side's inputs in its call site's form, with two required-refused mutants

Card: TASK309 (#1078), slice b, item AR-11 of the architecture review of the window `91d99dcc1..2dc37f48f`
(AR-10 and AR-12 are other slices). The parity test (`tests/metal/rm_safe_area_parity_test.c`, `check-ref-metal` block
10.265) had no mutant proving it fails, and fed both sides one set of floats while the call sites take theirs
differently.

### Call sites traced

- Renderer: `RI_GetSafeInsets` (`src/client/refresh/metal/rm_sdl.c`) calls `rm_safe_insets` with SDL's integer
  `SDL_Rect` cast to float, `SDL_GetWindowPixelDensity` and the size in pixels; with no window or no rectangle the
  insets stay zero (`memset`).
- Overlay: `IN_TouchSync` (`src/client/input/sdl3.c`) handed `Touch_SetLayout` the same integer rectangle, but, until
  FIX399, the whole window in points (`SDL_GetWindowSize`) if the call failed or the rectangle was empty, which the
  vendored SDL does not do: with no safe rectangle it answers the whole window in points, to both sides
  (`third_party/SDL3/src/video/SDL_video.c:4364-4380`). `Touch_SafeRect` (FIX399's guard) now gives `pw / density` by
  `ph / density` there, and the whole points only with no density or no size in pixels. `Touch_ToViddef` then gets
  that rectangle, the same density and `SDL_GetWindowSizeInPixels`.
- `rmb_encode.m` (`rmb_target_size`) only reports the frame size the present is given; it adds no input of its own.

### What changed (slice b)

Chosen: real per-site inputs, not a comment. The table's safe rectangle is now whole points with a `has_safe` flag
(the old fractional rows, `11.333`, `20.25`, `3.3`, `270.1`, cannot come out of an `SDL_Rect`); in slice b the overlay
side took the window in points when there was no usable rectangle (until FIX399; it now calls `Touch_SafeRect`), and
the renderer side takes no inset. Two rows without a rectangle held the fallback. The two sides coincided only where
the window in points times the density is the size in pixels, which those rows' sizes satisfied (the test's header
comment said so, until FIX399).

Block 10.265 builds through `rsap_build` and, unless `CHECK_REF_METAL_MUTANTS=0`, builds the test over two scratch
`touch.c` and requires each to be refused: `prefix93` (the `Touch_ToViddef` of the commit before FIX293, `fdbe30c66`,
pasted over the current one) and `offbyone` (the overlay's copy of `rm_safe_area.h` rounds `px + 1.5f`; the
renderer's copy is untouched). The tree is not edited. The summary line gains `, 2 mutants refused`.

## TASK309 slice c: the headers state that the overlay's placement rule holds only over ref_metal's picture

AR-12 of the card (#1078), and the two review notes of #1459. Comments and documents only.

- `touch.h` (`Touch_ToViddef`) and `rm_safe_area.h` state the precondition: iOS and visionOS, the builds that call
  `Touch_ToViddef`, come from the Makefile's iOS block, which sets `override STATIC_RENDERER := metal`.
- Words, not `#error`: `touch.c` is also compiled by the macOS client and the unit suite, which name no static
  renderer, the renderer name reaches C only as a string, and the override leaves no iOS build to refuse.
- `sdl3.c`, the comment of `IN_TouchOverlay`: `viddef` is presented on the safe rectangle's bottom-left corner
  (FIX293), not at its origin.
- The parity test's comments name `rm_safe_window`, which both call sites use; the index row separates the slices.
