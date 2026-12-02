# Build dependencies and the optimizer defaults (TASK263, slice A)

Card: TASK263 (#908), findings 1 (AR-21) and 4 (AR-24). Slice B (findings 2
and 3) is on a separate branch and is not covered here.

## Finding 1: build dependencies

[`tests/check-build-deps.sh`](../../tests/check-build-deps.sh) held `-include`
for four of the Makefile's seven `*_DEPS` sets, so deleting
`-include $(REFMETAL_DEPS)`, `$(REFGL1_DEPS)` or `$(REFGL3_DEPS)` passed.

- The check now reads every `*_DEPS` variable the Makefile defines and proves
  each is `-include`d; a new set is held to it with no edit to the check.
- The `ref_metal.metallib` rule lists its `.metal` files and headers by hand.
  The check walks the quoted `#include`s of every `.metal` file in
  `src/client/refresh/metal/`, transitively, and fails when a file reached is
  not a prerequisite of the rule. The shaders stay off `-MMD`: that would
  mean one `metal` invocation per file with a depfile and a rewrite of the
  single metallib step; the check works without it.
- Mutants, on scratch copies of the Makefile inside the check: each of the
  seven `-include` lines deleted in turn, and `mtl_rtup_math.h` dropped from
  the metallib prerequisites. Each fails its check.

## Finding 4: the optimizer defaults

`OptMenu_Init` (`videomenu.c`) repeated the default and flags of
`optimize_rank`, `optimize_target` and `optimize_state` beside
`Optimize_Init` (`optimize.c`). They are now `OPT_RANK_DEFAULT`,
`OPT_RANK_FLAGS`, `OPT_TARGET_DEFAULT`, `OPT_TARGET_FLAGS`,
`OPT_STATE_DEFAULT` and `OPT_STATE_FLAGS` in
[`src/client/menu/header/optimize.h`](../../src/client/menu/header/optimize.h),
used by both files. The strings and flags are the ones as before
(`"rt resolution hdr upscale denoise presentation"` and `CVAR_ARCHIVE`, `"60"`
and `CVAR_ARCHIVE`, `"0"` and `CVAR_NOSET`), so nothing changes in behaviour;
`doc/040_cvarlist.md` already states these defaults and needs no edit.

## Review round 1

Finding I1: the include walk of the metallib check (`metal_reach` in
[`tests/check-build-deps.sh`](../../tests/check-build-deps.sh)) matched
`^[ \t]*#include "..."`. On macOS BSD sed `\t` inside a bracket is not a tab,
so a tab-indented `#include` and the `# include` spelling were skipped, and a
header reached only that way could miss the metallib prerequisites with the
check green. Reproduced: `printf '\t#include "tab.h"\n# include "sp.h"\n#include "ok.h"\n'`
through the old sed printed only `ok.h`.

Change (`tests/check-build-deps.sh`, the `sed` in `metal_reach`): POSIX classes,
`^[[:space:]]*#[[:space:]]*include[[:space:]]*"\([^"]*\)"`. `metal_missing`
takes an optional second argument, the shader directory (default the real one).

Proof: two new mutants at the end of the check build a scratch directory with
a `.metal` that includes `tab.h` through a tab-indented `#include` and another
that includes `sp.h` through `# include`, and a scratch rule naming neither
header; each must be reported missing. With the old sed both print
`FAIL mutant: ... passed the check`; with the new one both are `ok`. The real
tree still passes.
