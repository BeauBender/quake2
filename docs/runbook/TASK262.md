# The render stage calls the compute kernels' code instead of copying it (TASK262)
<!-- index: the render stage's fragments call the compute kernels' code (the shadows' term, packed words and source pixel, the AO's rays and 8-bit AO) from two `always_inline` headers in `common/` instead of copying it; the six `_alike` text pins are gone and a check refuses a new "as rm_<function>" or "copied here" marker in a shader; every pin of both `r_rt_stage` values byte-identical -->

Card: TASK262 (#906), from the architecture review's AR-18. TASK61's render stage (`r_rt_stage 1`)
copied compute-kernel code into its fragment shaders, and `tests/check-ref-metal.sh` held the copies
in step with six awk-extract-and-`cmp` pins (`rs_alike`, `ao_alike`, `rs2_alike`, `ao_lines_alike`,
`lo_alike`, `px_alike`) and their mutants. A text pin passes any change that keeps the text's shape,
and every kernel edit meant editing the copy, the extractor and its mutants.

## Change

Each shared piece is one `static inline` function in a header under
`src/client/refresh/metal/common/`, called by the kernel and by the fragment:

- `common/rm_rts_stages.h` (the dlight shadows): `rm_rts_lo` (the traced size's divisor) and
  `rm_rts_lo_src` (the source pixel), moved out of `rm_rtshadow.metal`'s reduced-size section;
  `rm_rts_px_words` (a traced pixel's packed words) and `rm_rts_px_term` (the term from them, the
  loop that was `rm_rts_finish`'s); and `rm_rts_stage_px`, a fragment's pixel. `rm_rtshadow.metal`
  includes it behind `RM_RTS_TEMPORAL_TU`, after `rm_rts_shade`, so the stock trace's unit
  (`rm_rts_trace` and its resolve) holds none of it. `rm_rts_finish`, `rm_rts_lo_finish`,
  `rm_fragment_resolve_rts_rs`, `rm_fragment_rts_lo_rs` and `rm_fragment_resolve_rts_ao_rs` call it.
- `common/rm_rtao_stages.h` (the AO): `rm_rtao_rays2` (TASK57's two-ray loop, which was
  `rm_rtao_trace`'s body and the fragment's copy of it), `rm_rtao_px` (a world pixel's G-buffer
  sample, its surface test, its ray origin and its rays), `rm_rtao_world_ao` and `rm_rtao_lo_ao`
  (the 8-bit AO at the drawn size and at the traced size) and `rm_rtao_q8` (the 8-bit rounding).
  `rm_rtao.metal` includes it after `rm_rtao_rays`, outside `RM_RTAO_RS_TU`, so both of its units
  hold it. `rm_rtao_trace`, `rm_rtao_trace1`, `rm_rtao_trace_lo`, `rm_rtao_rs_light` and
  `rm_fragment_rtao_lo_rs` call it.
- Every function in the two headers is `__attribute__((always_inline))`. The first build had plain
  `static inline`, and the compiler kept `rm_rtao_px` as a function of its own in `rm_rtao.metal`'s
  unit: 269 of 506 recorded frames changed (every AO scenario of the compute path, and the AO at the
  traced size on the render stage), while every shadows frame stayed the same. Each function now
  keeps the arithmetic, and its order, of the code it replaced: fast math is still on, and the
  shaders' frames depend on what the compiler inlines (TASK59 slice 1b found the same for
  `rm_rts_trace`).
- `rm_rts_finish` packs its words once and hands them to the term, as it did before; a version that
  packed them twice compiled to a different `rm_rts_temporal`, so the words are an argument of
  `rm_rts_px_term`.
- `Makefile`: the metallib's prerequisites gain the two headers and `common/mtl_iq_math.h`, which
  `rm_gbuf.metal` includes and the list lacked (noted on TASK263, #908).

The effects' output, the module APIs, the savegame format, the protocol, the math mode and the NaN
guards are unchanged.

## The check

- The six `_alike` checks are removed with the 46 pins they held and their 38 mutants: 3 fragment
  term pins and 17 AO line pins (12 mutants), 21 pass pins (21) and 5 pixel-mapping pins (5). Their helpers `ao_fn_lines` and `fn_sub` stay; the count
  and wiring pins use them.
- A copy comes back with its marker. The new check refuses an `as rm_<function>` or `copied here`
  comment in any `.metal` file under `src/client/refresh/metal/` outside a list of the 23 such lines
  there today, in 10 files outside this card's: descriptions of what another kernel writes ("as
  rm_rtao_trace writes them") and copies other cards own (the position helpers copied from
  `rm_rts_unproject` and `rm_rtdir_position`, AR-16 and AR-21). The list only shrinks: a marker not
  on it fails, and so does a listed line that is gone, so a line is struck off when its copy goes.
  Refusing every marker outright would have meant rewording those 23 lines, which hides the copies
  they name rather than removing them. Three mutants, each refused by its own line alone:

  ```
  copy-marker mutant asfn: cm: a copy marker: rm_rtshadow_rs.metal: /* the term, as rm_rts_finish */
  copy-marker mutant copied: cm: a copy marker: rm_rtao_rs.metal: * so the struct and the source pixel's helper are copied here.
  copy-marker mutant gone: cm: a listed marker is gone, strike it off cm_known: rm_rtsun.metal: /* the world position of a pixel's centre at its depth, as rm_rts_unproject (TASK55) */
  ```

- The stock-trace pin (`rts_alike`, TASK59 slice 1b) held `rm_rts_shade` and `rm_rts_finish` to
  `rm_rts_trace`'s code in its order. It now reads `rm_rts_px_words` and `rm_rts_px_term` from the
  header between the two, with their call lines as copy-only lines, and its pinned difference is
  unchanged: 3 pins, 6 mutants refused (the term's mutant is made in the header now).
- FIX219's sweep for a float compare of a G-buffer depth or normal alpha reads
  `common/rm_rtao_stages.h` too, since the AO kernels' depth and normal test moved there, with a
  17th mutant (`stagedepth`, the depth test written as `d < 1.0f` in the header) refused by its own
  line.

What the removed pins also held, beside the copies: the fragment's choice of rays against the back
end's choice of kernel, its RGBA16Unorm rounding against the back end's light texture, the two pass
fragments' colour formats against their textures, and the divisor's binding. These are not copies.
The first round left them to the stage pins below, but those were recorded once, outside the
repository: `r_rt_stage` defaults to 0 and no committed scenario sets it, so no recurring check draws
a render-stage fragment. Review round 1 pins them again in `tests/check-ref-metal.sh` (below).

## The pins

Recorded with `PINS_SEED=12345`, 640x480, every 30th frame of `demo1.dm2`, `ref_metal`: before on
main 44e843701, after on this branch's shader commit (27de3ae01), each binary copied out of the build and named
by `PINS_BIN`, into two stores. The scenarios: `rt-shadows`, `rt-shadows-half`,
`rt-shadows-entities`, `rt-ao`, `rt-ao-entities`, `rt-all-e`, `iq-a` and `iq-e` (RT7 on, so
`rm_rts_temporal` and its `rm_rts_finish` run), and fourteen copies kept outside the repository, each
at `r_metalfx 0` with `r_rt_stage` 0 and 1: the shadows at scale 1 and 1/2, the AO at scale 1 with 2
rays and with 1, the AO at 1/2, and both effects at 1 and at 1/2. Every `r_rt_stage 1` record's
`engine.log` holds the back end's render-stage line for each effect it draws (`the queries in the
lighting resolve` at scale 1, `in a fragment pass at the effect size` at 1/2).

Frames compared byte for byte (`cmp`), main against 27de3ae01's shaders: 22 scenarios, 23 frames
each, 506 frames, 0 differing, 0 missing; the same 0 for each of the 22, and for both `r_rt_stage`
values of each of the seven copies.

Two `r_rt_stage 0` AO scenarios recorded twice with main's binary were byte-identical, so the
first build's 269 differing frames were the change's, not noise.

## Compiled code

`xcrun metal -S -emit-llvm` over each unit, main against the branch, every defined function's
instructions compared with value numbers dropped: the same multiset of instructions in every
kernel and fragment the change touches, in a different order only. `rm_rts_trace`, its resolve,
`rm_rts_trace_lo`, `rm_rts_up` and `rm_rts_temporal_lo` are the same text.

## Gate

`BENCH_LOCK=0 scripts/test.sh` on the branch's head, with no `release/` build left in the
worktree. `tests/check-ref-metal.sh`'s segments read "3 stock-trace pins with 6 mutants refused",
"no G-buffer depth or normal float compare in 25 files, 17 mutants refused by their own lines" and
"20 shader files with no copy marker outside the 23 known and 3 mutants refused".

## Review round 1

The correctness and spec passes each found the same Important (I1): four host/shader
correspondences the removed pins held are not copies, and nothing recurring checked them.

- **Host/shader pins (I1).** `tests/check-ref-metal.sh` pins each side as one line, once in its
  function (`grep -cxF` over the body, leading whitespace dropped), with no extractor and no `cmp`:
  - the pass textures' colour formats: `MTLPixelFormatRG32Uint` in `rmb_rts_rs_lo_ready` (the
    pipeline's colour attachment) and in `rmb_rts_prepare_lo` (`t_out_lo`), `MTLPixelFormatR8Unorm`
    in `rmb_rtao_rs_lo_ready` and `rmb_rtao_prepare_lo` (`t_ao_lo`);
  - the AO's rays: `v.rays >= 2u` in `rm_rtao_rs_light` and
    `(view.rays < 2) ? one_pipe : trace_pipe` in `rmb_rtao_trace`;
  - the light's rounding: `rm_rtao_rs_u16`'s return, its call on each of the four channels in
    `rm_rtao_rs_light`, and `d.pixelFormat = MTLPixelFormatRGBA16Unorm;` in `rmb_rtao_prepare`;
  - the divisor's binding: `[[buffer(13)]]` in `rm_fragment_rts_lo_rs` against the host's
    `setFragmentBytes:&lov ... atIndex:13` in `rmb_rts_trace_rs_lo`, the index the fragment is
    actually given (the old pin compared it with the kernel's index).

  14 pins, each with its own mutant, made in that function alone, all 14 refused. They are presence
  pins: a mutant edits the pinned line, so it is refused by construction.
- **The list is capped (correctness N1).** `cm_known` must hold exactly `cm_cap` lines. `cm_cap` is
  lowered with each line struck off and never raised, so the list cannot grow by an edit to it
  alone. Mutant `grown`: a marker planted and its line added to the list, refused by the length
  line alone.
- **Headers are scanned (correctness N2).** The check reads every `.metal` file, every
  `common/*.h`, and each other `.h` a `.metal` file includes (`rm_rtshadow_rs_count.h`): 20 shader
  files and 26 headers. The headers' five markers are on the list. Mutant `header`: a marker planted
  in `common/rm_rts_stages.h`. The check's comment says what the heuristic misses: a copy marked
  another way, or not marked, or a marker split over two lines.
- **`rm_rts_up` (security N2, spec N3).** The reviewers named `rm_rts_temporal_lo`, but that kernel
  already reaches the words through `rm_rts_lo_finish`. The copy was in `rm_rts_up`, the upsample,
  under the marker "the pixel's outputs, as rm_rts_finish writes them". It now calls
  `rm_rts_px_words` and `rm_rts_px_term` as `rm_rts_finish` does. Its marker is struck off and
  `cm_cap` is 27. The reduced-size kernels' pin on the upsample's term line (`termvis`) is replaced
  by pins on the two calls (`wordscall`, `termcall`). The term's visibility is held in the header by
  the stock-trace pin. `common/rm_rts_stages.h`'s comment names each function's real callers.
  - Compiled code: `xcrun metal -S -emit-llvm` over the five shadow and render-stage units, the
    reviewed head 14b69c29a against this change, every defined function's instructions compared
    with value numbers dropped. Each unit defines the same functions with the same multisets,
    `rm_rts_up` 1842 among them. The order differs in `rm_rts_up`: the words are built before the
    term's loop.
  - Pins: the 22 scenarios recorded again with this change's binary (`PINS_SEED=12345`, 640x480,
    every 30th frame of `demo1.dm2`, the fourteen copies put back for the run and removed after),
    compared byte for byte with the first round's records of main 44e843701: 22 scenarios, 506
    frames, 0 differing, 0 missing, and 0 differing in each scenario. `rt-shadows-half` and the four
    copies at shadow scale 1/2 run `rm_rts_up`. Each `r_rt_stage 1` copy's `engine.log` again holds
    the back end's render-stage line.
- Gate: `BENCH_LOCK=0 scripts/test.sh` passed on 8e90197ed (605 unit tests, 0 failed), with no
  `release/` build left in the worktree. `tests/check-ref-metal.sh` reads "3 stock-trace pins with 6
  mutants refused", "shadows at their scale 21 kernel pins with 24 kernel mutants compiled and
  refused" (20 and 23 before: `termvis` became `wordscall` and `termcall`), and "20 shader files and
  26 headers with no copy marker outside the 27 known and 5 mutants refused, 14 host/shader pins with
  14 mutants refused".
