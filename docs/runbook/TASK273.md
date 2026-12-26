# Repeated shader code and the menu's renderer cvar reads, found by structure (TASK273)

Card: TASK273 (#953), from the architecture review's AR-43 (`docs/reviews/2026-11-30-window-10.md`). TASK262's
guard ([TASK262](TASK262.md)) refuses a copied shader helper only by its "as rm_<fn>" or "copied here" marker, so
an unmarked copy passes. FIX247's mirror rule ([FIX247](FIX247.md)) reads only the `VidRules_*` functions that take
a float, so a mirror of another type, or a raw read in the menu itself, skips the parity test. Both are "a second
copy of a renderer rule", guarded by spelling. This card adds two checks that go by structure. It changes no
shader and no menu source.

## Where the checks live

Segments 10.28 and 10.29 of `tests/check-ref-metal.sh`, after FIX247's mirror check (10.27), and item (m) of its
header. `check-ref-metal` already runs on every gate and in CI's `fast` group. A new `tests/check-*.sh` would also
be in the `fast` group, so it would run just as often, but it would add a process and its start-up, a line in
`tests/ci-checks.txt` and in `tests/ci-map.txt`, and its own mutants switch. The two segments add about 10 seconds of CPU to a
check that already takes minutes, and nothing to the selector.

Both checks are one Python 3 program from the system (`python3 -I`), written by the script to its scratch
directory as `rs.py`. Nothing is installed or built. With no `python3` the check fails; it does not skip.

## The duplicate-body detector (segment 10.28)

- **Sources:** every `.metal` file under `src/client/refresh/metal/`, each header one includes (its own includes
  followed) and every `common/*.h`, so a header no shader reaches yet is read: 22 shader files and 31 headers today.
  An `#include` whose path, normalized, starts with `..` or `/` leaves the metal directory: it is refused by its own
  line (`dup: an #include leaves the metal directory, not followed: <file>: "<path>"`) and not followed (FIX260).
- **Functions:** a definition's head is a function's by its shape, a `(` (outside `__attribute__((...))`) before
  its `{`, which a struct's, an enum's or a union's definition has not. So a function of a `struct`, `enum` or
  `union` return type is a function, its body hashed, and the next function is read from its own head (FIX260:
  before, a tag keyword before the `(` made the head a type's, its body was not hashed, and the search for a
  typedef's name after its `}` ran into the next function, which was skipped as well).
- **Normalization:** comments and preprocessor lines are dropped. Both branches of an `#if` stay. Each function
  body is cut into statements: after a `;`, `{` or `}` outside brackets, with a lone `}` joining the statement after
  it. Every local name becomes `$0`, `$1`, ... in the order it first appears. A local name is a parameter or a
  variable. These are kept:
  - a called name (followed by `(`);
  - a member after `.`, `->` or `::`;
  - a keyword or a built-in type, Metal's raytracing types too (`intersector`, `triangle_data`, `instancing`, `ray`,
    `intersection_result`), so a variable named as one of these is kept as well;
  - an upper-case constant;
  - a name the sources declare at file scope: functions, structs, typedefs, enumerators, globals and macros.

  So a copy with renamed locals hashes the same, and a copy that calls another function or uses another constant
  does not.
- **Hashes:** a body of 4 or more statements is hashed whole (247 today). Every run of 8 consecutive statements of
  any body is hashed too (1770 today), so a block copied into a larger function is found.
- **Parameters:** two equal hashes count only when every parameter they use has the same place in both
  signatures. So `f(a, b)` and the same text with `a` and `b` swapped in the signature are no pair, while a copy
  with renamed parameters is. The places are compared only when the two parameter lists are the same but for the
  names. Under a list that differs in its types or by an added parameter, the texts count whatever the places are:
  a block copied into another function finds its names at other places, or as locals. Comparing every place always
  would drop 18 of the 44 listed pairs (measured when the check came in). With the rule as it is, 41 pairs are found
  today (44 when the check came in, the same ones, none gone and none added by the rule).
- **Pairs:** such a hash met in two places is a pair `<file>:<function> = <file>:<function>`. A pair inside one
  function is possible too: the same run twice. Every pair must be on `dup_known` with its reason, and every listed
  pair must still be found. `dup_known` must hold exactly `dup_cap` lines. `dup_cap` is lowered with each line
  struck off and never raised, as TASK262's `cm_cap`. A key listed twice, here or in `menu_exempt`, is refused.
- **Cost:** about 0.4 s for the tree (measured). Each of the 13 mutants and 3 controls copies the shader
  directory and runs it again.

What it misses, by design:

- a copy with one statement changed in every run of 8 (a body below 4 statements is not hashed whole);
- a copy whose calls or constants differ;
- a function inside a struct;
- a copy that writes a struct's member where the other writes a local (`s.cls = ...` against `cls = ...`);
- a copy of a body, or of a run, between two functions of one parameter list with the places reordered, where
  the text is the same: the places are compared, so it is no pair (the swapped-parameter controls hold this);
- a second copied block between two functions already listed as a pair: the list is per pair, not per hash, so
  that an edit to both copies of a listed pair does not fail the check.

What it refuses although it is no copy: a run of 8 or more equal statements that use no parameter, or that two
functions with different parameter lists use at swapped places.

### Mutants

Each mutant is refused by its own line alone, and each control passes (`RM_CHECK_VERBOSE=1`):

```
  duplicate-body mutant copy: dup: a repeated function body: common/rm_rts_stages.h:rm_rts_px_term = rm_rtshadow_rs.metal:rm_rts_fresh_term (lines 95 and 177, 1 hash)
  duplicate-body mutant renamed: dup: a repeated function body: common/rm_rts_stages.h:rm_rts_px_term = rm_rtshadow_rs.metal:rm_rts_fresh_term (lines 95 and 177, 1 hash)
  duplicate-body mutant run: dup: a repeated run of 8 statements: common/rm_rtao_stages.h:rm_rtao_px = rm_rtshadow_rs.metal:rm_rtao_fresh_run (lines 87 and 181, 4 hashes)
  duplicate-body mutant gone: dup: a listed pair is gone, strike it off dup_known: common/mtl_rtm_math.h:mtl_rtm_bits = common/mtl_rtt_math.h:mtl_rtt_bits
  duplicate-body mutant grown: dup: dup_known holds 42 lines, not dup_cap's 41: the list never grows, and dup_cap is lowered with each line struck off
  duplicate-body control swapped: passes
  duplicate-body control swaprun: passes
  duplicate-body mutant addparam: dup: a repeated function body: common/rm_rts_stages.h:rm_rts_px_term = rm_rtshadow_rs.metal:rm_rts_added_term (lines 95 and 177, 1 hash)
  duplicate-body mutant header: dup: a repeated function body: common/rm_fresh_unused.h:rm_rts_fresh_term = common/rm_rts_stages.h:rm_rts_px_term (lines 4 and 95, 1 hash)
  duplicate-body mutant rtdirrun: dup: a repeated run of 8 statements: rm_rtdir.metal:rm_rtdir_direct = rm_rtshadow_rs.metal:rm_rtdir_fresh_run (lines 410 and 178, 2 hashes)
  duplicate-body mutant dupkey: dup: a dup_known key is listed twice: common/rm_rts_stages.h:rm_rts_px_term = rm_rtshadow_rs.metal:rm_rts_fresh_term | twice
  duplicate-body mutant structret: dup: a repeated function body: common/rm_rts_stages.h:rm_rts_px_term = rm_rtshadow_rs.metal:rm_rts_fresh_term (lines 95 and 177, 1 hash)
  duplicate-body mutant swallow: dup: a repeated function body: common/rm_rts_stages.h:rm_rts_px_term = rm_rtshadow_rs.metal:rm_rts_fresh_term (lines 95 and 185, 1 hash)
  duplicate-body mutant enumret: dup: a repeated function body: common/rm_rts_stages.h:rm_rts_px_term = rm_rtshadow_rs.metal:rm_rts_fresh_term (lines 95 and 177, 1 hash)
  duplicate-body mutant structdef: dup: a repeated function body: common/rm_rts_stages.h:rm_rts_px_term = rm_rtshadow_rs.metal:rm_rts_fresh_term (lines 95 and 179, 1 hash)
  duplicate-body mutant include: dup: an #include leaves the metal directory, not followed: rm_rtshadow_rs.metal: "../rm_fresh_outside.h"
```

(`structdef` is the third control; it is refused by the `copy`'s line, as it must be, and counted with the
controls.)

- `copy`: `rm_rts_px_term`'s body, unmarked, under a new name in a scratch copy of `rm_rtshadow_rs.metal`.
- `renamed`: the same, with every local (`pidx`, `pvis`, `t` and `i`) and every parameter (`s`, `w` and `lights`)
  renamed. The check greps that each of the seven names is in the copy and in none of the renamed text.
- `run`: `rm_rtao_px`'s body with one statement before it. The body's hash differs, and 4 of its runs of 8 match.
- `gone`: a listed pair's body changed in `common/mtl_rtm_math.h`.
- `grown`: the `copy` mutant with its pair added to the list, so only the length line refuses it.
- `addparam`: the `copy` under a head with one parameter added in front (`float extra`), so every place shifts. It
  fails (passes the mutant) with the rule that always compares a body's places.
- `header`: the copy in a new `common/rm_fresh_unused.h`, which no `.metal` file includes. It fails without
  the `common/*.h` sources.
- `rtdirrun`: the 9 statements after `lights[k.i[j]]` in `rm_rtdir_direct`, in a new function. The `]]` of that
  index was read as an attribute's end, so every statement after it was one; the tokenizer no longer has `[[` or `]]`
  as tokens (an attribute `[[buffer(13)]]` is two brackets each side, balanced). It fails with the old tokenizer.
- `dupkey`: the `copy` with its pair on the list twice and `dup_cap` raised by 2, so only the repeated key refuses it.
- `swapped` and `swaprun` (the controls): a function of 4 statements, and one of 10, beside the same text with two
  float parameters swapped in the signature. Unswapped, each must be refused (1 and 4 hashes), so the control is live.
- `structret` and `enumret` (FIX260): the `copy` under a `static inline struct rm_fresh_s` and a `static inline enum
  rm_fresh_e` return type. Before the shape rule, each was read as a type's definition and passed.
- `swallow` (FIX260): a 3-statement `static inline struct rm_fresh_s rm_fresh_mk(float v)` helper, then the `copy`
  under its own `float3` head. Before the shape rule, the helper was a type's definition and the search for its
  typedef's name ran into the `copy`, which was not read either.
- `structdef` (FIX260, a control): `struct rm_fresh_s { float v; };`, then the `copy`. A tag's definition is still
  no function, and the `copy` after it is still refused by its own line.
- `include` (FIX260): `#include "../rm_fresh_outside.h"` appended to `rm_rtshadow_rs.metal`, a header beside the
  scratch shader directory that holds the `copy`. Refused by the include's line alone; before, the header was
  followed and the `copy` in it was refused as `../rm_fresh_outside.h:rm_rts_fresh_term`, another line.

The targets the mutants edit, counted on this commit: `^rm_rts_px_term(` 1, `^rm_rtao_px(` 1 and its `^{$` 1,
`mtl_rtm_math.h`'s `return b.u;` 1, and for `rtdirrun` `lights\[k\.i\[j\]\];` 1 in `rm_rtdir.metal`;
`addparam`'s `^rm_rts_fresh_term(` 1 in the `copy`'s text; a mutant that changes nothing fails the check. Against the rule before the place
comparison both controls fail:

```
check-ref-metal: the duplicate-body check refuses the same text with its parameters swapped (swapped)
check-ref-metal: the duplicate-body check refuses the same text with its parameters swapped (swaprun)
```

Against `rs.py` before FIX260 (commit 248ab8619), with these mutants, the four FIX260 mutants fail and the
`structdef` control still passes:

```
check-ref-metal: the duplicate-body check passes the mutant (structret)
check-ref-metal: the duplicate-body check passes the mutant (swallow)
check-ref-metal: the duplicate-body check passes the mutant (enumret)
  duplicate-body mutant structdef: dup: a repeated function body: common/rm_rts_stages.h:rm_rts_px_term = rm_rtshadow_rs.metal:rm_rts_fresh_term (lines 93 and 179, 1 hash)
dup: a repeated function body: ../rm_fresh_outside.h:rm_rts_fresh_term = common/rm_rts_stages.h:rm_rts_px_term (lines 4 and 93, 1 hash)
check-ref-metal: the duplicate-body mutant (include) is refused by another line than its own
check-ref-metal: the duplicate-body check refused 9 of its 13 mutants
```

On the tree the shape rule changes nothing: both `rs.py`s count 22 shader files and 31 headers, 247 bodies and
1770 runs of 8, 41 repeated pairs (measured at the merge of FIX260 into TASK266; 20 and 30, 233 and 1835, 44 when
FIX260 came in).

### The allowlist: 39 pairs, `dup_cap` 39

The pairs found when the check came in were 44. Main's TASK25 then folded the sun's lightmap gate into the shared
`rm_rtsun_px_trace`, which struck its three pairs (for `rm_rtsun_trace` and `rm_rtsun_trace_lo`; `rm_rtsun_up` still
keeps its own copy of the gate, at about :641-652 of `rm_rtsun.metal`, which matches `rm_rtsun_px_trace`'s at about
:195-206 except that the latter writes `s.cls = ...` where `up` writes `cls = ...`, which breaks the only matching run
of 8, so it is not found) (`dup_cap` 44 to 41), and moved the water's two trace loops out
of `rm_rtw_trace` and `rm_rtw_trace_ws` into `rm_rtw_ss_px` and `rm_rtw_ws_px`, where its three pairs are listed
now under the new names with the same reasons. TASK196 (HD6) put the term and the resolve of the two render-stage
shadow resolves into one shared call, `mtl_rts_resolve`, which struck their pair (41 to 40). TASK382 gave the stock world vertex functions one body of
their own, `rm_world_vary`, which struck row 7 below (40 to 39); `world` and `particles` kept every byte. In
`dup_known` today:

- 10 are the five render-stage position helpers that AR-16 and AR-21 own. AR-46 counts six: the water's
  position helper takes the pixel coordinates as an argument, so its body differs and it is not detected.
- 6 are the four float4-to-`mtl_rgba_t` adapters.
- 3 are the stock shadow trace and its two copies, kept apart on purpose by TASK59 slice 1b.
- 20 are other copies: kernels at the drawn and the traced size, upsample taps, and helpers whose comment names
  the function they follow.

Folding any of them into a `common/` header changes what the compiler inlines, and TASK262 found that this can
change frames. So each one moves only with a pin run, under a card of its own.

| # | One side | The other | Why it is allowed |
| --- | --- | --- | --- |
| 1 | `common/mtl_rtm_math.h:mtl_rtm_bits` | `common/mtl_rtt_math.h:mtl_rtt_bits` | a float's bit pattern through a union, in each header's branch for C only; a shader takes the as_type macro of the other branch, so no shader holds either copy |
| 2 | `rm_gbuf.metal:rm_gb_lm_sample` | `rm_shaders.metal:rm_lm_sample_cubic` | the G-buffer pass's lightmap texel, the stock fragment's by design (its comment names it); separate units, a common/ header would change what the compiler inlines (TASK262), so it moves with a pin run |
| 3 | `rm_gbuf.metal:rm_gb_rgba` | `rm_rtshadow.metal:rm_rts_rgba` | a float4 to mtl_rgba_t field copy, the adapter each unit defines for the shared C math headers; four assignments, no rule |
| 4 | `rm_gbuf.metal:rm_gb_rgba` | `rm_rtwater.metal:rm_rtw_rgba` | the float4 to mtl_rgba_t adapter of two units (as rm_gb_rgba = rm_rts_rgba) |
| 5 | `rm_gbuf.metal:rm_gb_rgba` | `rm_shaders.metal:rm_rgba` | the float4 to mtl_rgba_t adapter of two units (as rm_gb_rgba = rm_rts_rgba) |
| 6 | `rm_gbuf.metal:rm_vertex_alias_gb` | `rm_shaders.metal:rm_vertex_alias` | the G-buffer pass's alias vertex function starts with the stock one's position and varyings (its comment names rm_vertex_alias), then adds the motion vectors' positions; the two passes must place a vertex alike |
| 7 | `rm_gbuf.metal:rm_vertex_world_gb` | `rm_shaders.metal:rm_vertex_world` | the G-buffer pass's world vertex function starts with the stock one's position and varyings (its comment names rm_vertex_world), then adds the motion vectors' positions |
| 8 | `rm_rtao.metal:rm_rtao_count` | `rm_rtao.metal:rm_rtao_trace` | the AO's frame counts: the stock kernel rm_rtao_trace keeps its own text, while the kernels added later call rm_rtao_count; folding it changes the stock kernel's compiled code, so it moves with a pin run (TASK262) |
| 9 | `rm_rtao.metal:rm_rtao_position` | `rm_rtdir.metal:rm_rtdir_position` | a render stage's position helper, copied from rm_rts_unproject under its marker (cm_known): AR-16 and AR-21 own the six |
| 10 | `rm_rtao.metal:rm_rtao_position` | `rm_rtptemporal.metal:rm_rtp_position` | a render stage's position helper (cm_known): AR-16 and AR-21 own the six |
| 11 | `rm_rtao.metal:rm_rtao_position` | `rm_rtshadow.metal:rm_rts_position` | a render stage's position helper (cm_known): AR-16 and AR-21 own the six |
| 12 | `rm_rtao.metal:rm_rtao_position` | `rm_rtsun.metal:rm_rtsun_position` | a render stage's position helper (cm_known): AR-16 and AR-21 own the six |
| 13 | `rm_rtao.metal:rm_rtao_store` | `rm_rtao.metal:rm_rtao_trace` | the AO and light a pixel's AO gives: the stock kernel rm_rtao_trace keeps its own text, the later kernels call rm_rtao_store (as rm_rtao_count) |
| 14 | `rm_rtdenoise.metal:rm_rtd_filter` | `rm_rtsun.metal:rm_rtsun_denoise_lo` | RT7's 5 x 5 neighbour loop (mtl_rtd_weight's) at the drawn size and the sun's at the traced size; the weights are one header's, the loops are each kernel's |
| 15 | `rm_rtdir.metal:rm_rtdir_position` | `rm_rtptemporal.metal:rm_rtp_position` | a render stage's position helper (cm_known): AR-16 and AR-21 own the six |
| 16 | `rm_rtdir.metal:rm_rtdir_position` | `rm_rtshadow.metal:rm_rts_position` | a render stage's position helper (cm_known): AR-16 and AR-21 own the six |
| 17 | `rm_rtdir.metal:rm_rtdir_position` | `rm_rtsun.metal:rm_rtsun_position` | a render stage's position helper (cm_known): AR-16 and AR-21 own the six |
| 18 | `rm_rtdir.metal:rm_rtdir_sky_hit` | `rm_rtsun.metal:rm_rtsun_hit` | RT-primary's sky test with RT2's layered loop; its comment says RT2's rm_rtsun_hit is left as it is, the stock sun's frames unchanged |
| 19 | `rm_rtdir.metal:rm_rtdir_trace` | `rm_rtmodel.metal:rm_rtm_trace` | RT-primary's world and model kernels open alike (the pixel's bounds, material and tally); the preamble of two kernels in two units |
| 20 | `rm_rtdir.metal:rm_rtdir_tri_lm` | `rm_rtwater.metal:rm_rtw_tri_uv` | a map triangle's vertex fetch at a hit; its comment names rm_rtw_tri_uv (TASK189 slice 2), in another unit |
| 21 | `rm_rtmodel.metal:rm_rtm_trace` | `rm_rtmtemporal.metal:rm_rtm_temporal` | the model pixels' trace and accumulation open alike (bounds, material, tally); the preamble of two kernels in two units |
| 22 | `rm_rtptemporal.metal:rm_rtp_position` | `rm_rtshadow.metal:rm_rts_position` | a render stage's position helper (cm_known): AR-16 and AR-21 own the six |
| 23 | `rm_rtptemporal.metal:rm_rtp_position` | `rm_rtsun.metal:rm_rtsun_position` | a render stage's position helper (cm_known): AR-16 and AR-21 own the six |
| 24 | `rm_rtshadow.metal:rm_rts_finish` | `rm_rtshadow.metal:rm_rts_lo_finish` | the shadows' frame counts; rm_rts_lo_finish is rm_rts_finish without the term (its comment), at the traced size |
| 25 | `rm_rtshadow.metal:rm_rts_lit` | `rm_rtshadow.metal:rm_rts_shade` | rm_rts_lit is the trace's light set without its shadow rays, copied line for line (its comment) so a drawn pixel's lights are the stock trace's |
| 26 | `rm_rtshadow.metal:rm_rts_lit` | `rm_rtshadow.metal:rm_rts_trace` | rm_rts_lit is the stock trace's light set without its shadow rays (as rm_rts_lit = rm_rts_shade) |
| 27 | `rm_rtshadow.metal:rm_rts_position` | `rm_rtsun.metal:rm_rtsun_position` | a render stage's position helper (cm_known): AR-16 and AR-21 own the six |
| 28 | `rm_rtshadow.metal:rm_rts_rgba` | `rm_rtwater.metal:rm_rtw_rgba` | the float4 to mtl_rgba_t adapter of two units (as rm_gb_rgba = rm_rts_rgba) |
| 29 | `rm_rtshadow.metal:rm_rts_rgba` | `rm_shaders.metal:rm_rgba` | the float4 to mtl_rgba_t adapter of two units (as rm_gb_rgba = rm_rts_rgba) |
| 30 | `rm_rtshadow.metal:rm_rts_shade` | `rm_rtshadow.metal:rm_rts_trace` | the stock trace keeps its own text and unit: shared, the helpers changed the stock frames (TASK59 slice 1b); the stock-trace pin holds the two alike |
| 31 | `rm_rtshadow.metal:rm_rts_temporal` | `rm_rtshadow.metal:rm_rts_temporal_lo` | RT7's history read and reject at the drawn and the traced size, two kernels |
| 32 | `rm_rtshadow.metal:rm_rts_up` | `rm_rtsun.metal:rm_rtsun_up` | the joint bilateral upsample's four taps (mtl_rtup_*), set up in each effect's upsample kernel; the rule is common/mtl_rtup_math.h's |
| 33 | `rm_rtshadow.metal:rm_rts_up` | `rm_rtwater.metal:rm_rtw_up` | the upsample's four taps in two effects' kernels (as rm_rts_up = rm_rtsun_up) |
| 34 | `rm_rtsun.metal:rm_rtsun_temporal` | `rm_rtsun.metal:rm_rtsun_temporal_lo` | the sun's history read at the drawn and the traced size, two kernels |
| 35 | `rm_rtsun.metal:rm_rtsun_up` | `rm_rtwater.metal:rm_rtw_up` | the upsample's four taps in two effects' kernels (as rm_rts_up = rm_rtsun_up) |
| 36 | `rm_rtwater.metal:rm_rtw_denoise_lo` | `rm_rtwdenoise.metal:rm_rtw_denoise` | the water's 3 x 3 blur (mtl_rtd_rweight's) at the traced and the drawn size, two kernels in two units |
| 37 | `rm_rtwater.metal:rm_rtw_rgba` | `rm_shaders.metal:rm_rgba` | the float4 to mtl_rgba_t adapter of two units (as rm_gb_rgba = rm_rts_rgba) |
| 38 | `rm_rtwater.metal:rm_rtw_ss_at` | `rm_rtwater.metal:rm_rtw_ss_px` | the screen position of a hit and its viewport test; rm_rtw_ss_at is the first hit's, the pixel helpers keep their loops' own (segment (e) pins the loops' helpers); TASK25 moved it out of rm_rtw_trace |
| 39 | `rm_rtwater.metal:rm_rtw_ss_at` | `rm_rtwater.metal:rm_rtw_ws_px` | the screen position of a hit (as rm_rtw_ss_at = rm_rtw_ss_px); TASK25 moved it out of rm_rtw_trace_ws |
| 40 | `rm_rtwater.metal:rm_rtw_ss_px` | `rm_rtwater.metal:rm_rtw_ws_px` | r_rt_water_hits 0 and 1: rm_rtw_ws_px is rm_rtw_ss_px's loop with world-space shading of a hit the picture does not show; segment (e) pins each loop's helpers; TASK25 moved both loops out of rm_rtw_trace and rm_rtw_trace_ws |

## Menu reads of renderer cvars (segment 10.29)

- **Reads counted:** under `src/client/menu/` (10 files), with comments dropped, the check counts:
  - every `Cvar_VariableValue(...)` and `Cvar_VariableString(...)`;
  - every `Cvar_Get(...)` and `Cvar_FindVar(...)` whose result is read: `->value` or `->string`, and the same fields
    through `(*Cvar_Get(...)).value` and `Cvar_Get(...)[0].value`;
  - every read, in the same forms, of a `cvar_t *` that the same file sets from `Cvar_Get("r_...")` or
    `Cvar_FindVar("r_...")`: `r_mode`, `r_hudscale`, `r_consolescale`, `r_menuscale`, `r_vsync`, `gl_anisotropic`
    and `gl_msaa_samples` in `videomenu.c`. A struct's member counts too (`s.cv->value`, `s->cv->value`), by the
    member's name;
  - every call of `Opt_RowValue` (`optimize.c`, [FIX510](FIX510.md)), which takes a cvar's name and returns its value
    (`VALUEOF` in `rs.py`).

  The first two and the last count a name `"r_..."` under that cvar, and any first argument that is not a literal as `(by-name)`.
  These are the menu's table rows (`c->cvar`, `VidRules_RTControl(k)->cvar`, `VidRules_Cvar`'s), which a grep for
  `"r_` misses. A literal of another prefix is not counted.
- **Reads that pass:** a read that is the whole argument of its own cvar's reader, defined in a
  `common/rm_*_reader.h` (`rm_fx_read` for `r_metalfx`, `rm_dn_read` for `r_rt_denoiser`, `rm_ao_read` for
  `r_rt_ao`), is the renderer's own reader and passes. The check fails if those headers define a reader it has no
  cvar for, or lack one it names. None passes today: FIX260 read `videomenu.c`'s `r_rt_ao` through `rm_ao_read`,
  and FIX270 moved that read into `VidRules_AOOn` (`vidrules.c`), whose `rm_ao_read` takes the value after the A/B
  side and the presentation, not a cvar read. The menu reaches the readers through `VidRules_ScalerIndex`,
  `VidRules_DenoiserIndex`, `VidRules_AOOn` and `OptSearch_PlayerScaler`.
- **The rule:** every other read is counted per cvar and file. The count must equal `menu_exempt`'s count for that
  cvar and file, and every line of the list gives a reason. A new read is refused, even of a cvar already on the
  list. So is a count left above the reads, which must be lowered or struck off. 118 reads today, 17 of
  them `(by-name)` in `videomenu.c`: 16 table rows (TASK266's debug views and TASK175's scaler step among them), and
  the color light row, which reads `Cvar_Get(cv, ...)->value` of `VidRules_Cvar`'s name (TASK335 took out the
  bloom and dynamic light rows).

### What it misses

- a chained assignment: `a = b = Cvar_Get("r_...", ...)` sets `b`, but only the name next to the `=` is kept
  (`a` is read unseen);
- a copy of the pointer: `cvar_t *p = r_vsync; p->value`, or a `cvar_t *` passed to a function;
- a pointer set from a name that is not a literal (`adr = Cvar_Get(buffer, ...)` in `menu.c`, the address book), from
  a cast or a ternary, from an array's element (`cv[0] = Cvar_Get(...)`), or from the `Cvar_Set`, `Cvar_ForceSet` or
  `Cvar_FullSet` that also return one, and a read of those three calls' own result;
- a pointer set in another file than the one that reads it (the names are kept per file), and an index other than 0;
- the fields other than `value` and `string` (`latched_string`, `modified`);
- a call with an `"r_..."` name of another function that takes the name and returns the value: only the ones in `VALUEOF`
  are known;
- a preset row read by its index (`RTPreset_RowValue(3)`) in `optimize.c`;
- a read behind a macro or a function pointer, or in a function outside `src/client/menu/`.

### Mutants

```
  menu-reader mutant newcvar: menu: videomenu.c reads r_rt_sunscale 1 time (line 2934), 0 exempt: a read of a renderer cvar not through a common/rm_*_reader.h reader
  menu-reader mutant again: menu: videomenu.c reads r_presentation 14 times (lines 408, 427, 817, 937, 1051, 1209, 1242, 1435, 1854, 1918, 1928, 2046, 2736, 2934), 13 exempt: a read of a renderer cvar not through a common/rm_*_reader.h reader
  menu-reader mutant getval: menu: optimize.c reads r_rt_sun 1 time (line 1074), 0 exempt: a read of a renderer cvar not through a common/rm_*_reader.h reader
  menu-reader mutant getname: menu: videomenu.c reads (by-name) 18 times (lines 345, 380, 395, 396, 570, 974, 1027, 1061, 1149, 1173, 1862, 1913, 1919, 1938, 2104, 2166, 2446, 2934), 17 exempt: a read of a renderer cvar not through a common/rm_*_reader.h reader
  menu-reader mutant findval: menu: videomenu.c reads r_rt_sun 1 time (line 2934), 0 exempt: a read of a renderer cvar not through a common/rm_*_reader.h reader
  menu-reader mutant derefget: menu: videomenu.c reads r_rt_sun 1 time (line 2934), 0 exempt: a read of a renderer cvar not through a common/rm_*_reader.h reader
  menu-reader mutant indexget: menu: videomenu.c reads r_rt_sun 1 time (line 2934), 0 exempt: a read of a renderer cvar not through a common/rm_*_reader.h reader
  menu-reader mutant cached: menu: videomenu.c reads r_vsync 3 times (lines 652, 2518, 2934), 2 exempt: a read of a renderer cvar not through a common/rm_*_reader.h reader
  menu-reader mutant deref: menu: videomenu.c reads r_vsync 3 times (lines 652, 2518, 2934), 2 exempt: a read of a renderer cvar not through a common/rm_*_reader.h reader
  menu-reader mutant member: menu: videomenu.c reads r_rt_sun 1 time (line 2934), 0 exempt: a read of a renderer cvar not through a common/rm_*_reader.h reader
  menu-reader mutant byname: menu: videomenu.c reads (by-name) 18 times (lines 345, 380, 395, 396, 570, 974, 1027, 1061, 1149, 1173, 1862, 1913, 1919, 1938, 2104, 2166, 2446, 2934), 17 exempt: a read of a renderer cvar not through a common/rm_*_reader.h reader
  menu-reader mutant wrongreader: menu: vidrules.c reads r_rt_denoiser 1 time (line 1938), 0 exempt: a read of a renderer cvar not through a common/rm_*_reader.h reader
  menu-reader mutant stale: menu: videomenu.c reads r_metalfx_interp 0 times, menu_exempt says 1: lower its count or strike it off
  menu-reader mutant dupkey: menu: a menu_exempt key is listed twice: r_rt_sunscale videomenu.c 1 | twice
  menu-reader control reader: passes, 1 read through a reader
  menu-reader control otherfile: passes, 0 read through a reader
```

Each mutant is refused by its own line alone (its file and cvar), and two controls pass. Each adds a
function that reads, except `stale`, and `dupkey` also lists its key twice:

- `newcvar`: a new cvar read.
- `again`: one more read of an exempt cvar, spaced `Cvar_VariableValue ( "r_presentation" )`.
- `getval`: `Cvar_Get(...)->value`. `getname`: the same with a name that is not a literal and a `)` in a string.
- `findval`: `Cvar_FindVar(...)->string`. `derefget`: `(*Cvar_Get(...)).value`. `indexget`: `Cvar_Get(...)[0].value`.
- `cached`: one more `r_vsync->value`. `deref`: `(*r_vsync).value`. `member`: `s.cv` set and `s.cv->value` read.
- `byname`: a new by-name read.
- `wrongreader`: `rm_fx_read(Cvar_VariableValue("r_rt_denoiser"))`, the reader of another cvar.
- `valueof`: `Opt_RowValue("r_rt_temporal")`. `valueofname`: the same with a name that is not a literal (FIX510).
- `stale`: a read removed, with its count left on the list (its `grep` target is on 1 line of `videomenu.c`).
- `dupkey`: a new read of `r_rt_sunscale` with its line on `menu_exempt` twice (count 1 each), so only the repeated
  key refuses it.
- `reader` (a control): `rm_fx_read(Cvar_VariableValue("r_metalfx"))` in `vidrules.c` must pass, counted as a
  read through a reader.
- `otherfile` (a control): `r_vsync->value` in `vidrules.c`, which sets no `r_vsync`, must not be counted.

Against the program before this rework, with its count of 14, `getname`, `findval`, `derefget`, `indexget`, `deref`,
`member`, `wrongreader` and `otherfile` each fail the check. With an existing count off by one, or the program
failing or writing no counts, the check fails too.

### The exempt list: 34 lines, 118 reads

| Cvar | File | Reads | Why it is allowed |
| --- | --- | --- | --- |
| `(by-name)` | `menu.c` | 2 | the generic slider's value text, any cvar a slider names |
| `(by-name)` | `optimize.c` | 1 | TASK332's result screen shows each preset cvar's string (VidRules_PresetCvar) as the player's side; no rule is applied |
| `(by-name)` | `qmenu.c` | 3 | the generic slider's value, any cvar a slider names (the menu framework; TASK175's press on a slider) |
| `(by-name)` | `rtpreset.c` | 7 | the RT presets save, compare and print each preset cvar as a string (VidRules_PresetCvar, and TASK332's overrides); no rule is applied |
| `(by-name)` | `videomenu.c` | 17 | 16 are the RT and tuning tables' rows (VidRules_RTControl, c->cvar, e->cvar, p->cvar, the debug views, TASK266's VidRules_ViewSwitch and VidRules_ViewCvar into VidRules_ViewAsked, and TASK175's scaler step through VidRules_ScalerIndex): each goes into a VidRules_* function, mirrored ones held by the parity tests (segments 10.25 to 10.27), or is the row's shown value; 1 is the color light row (VidRules_Cvar, a gl3 cvar; TASK335 took out the gl4 and vk bloom and dynamic light rows), the item's shown value, with no ref_metal reader |
| `r_anisotropic` | `videomenu.c` | 4 | gl_anisotropic: the item's shown value and Apply's compare with it; a gl renderer's cvar, no ref_metal reader |
| `r_consolescale` | `videomenu.c` | 1 | the UI scale item compares the scales with each other; no renderer rule |
| `r_hdr` | `optimize.c` | 1 | into VidRules_Hdr (mirror_exempt's reason: its PEAK branch tests hdr != 1.0f itself, the rule of the tagged HdrInForce) |
| `r_hdr` | `videomenu.c` | 3 | the HDR item's shown value (== 1), VidRules_HdrInForce (tagged mirror of rm_hdr_mode) and VidRules_Hdr |
| `r_hdr_headroom` | `optimize.c` | 1 | written by the renderer (rm_main.c), read back as the display's headroom for VidRules_Hdr |
| `r_hdr_headroom` | `videomenu.c` | 1 | written by the renderer (rm_main.c), read back as the display's headroom (HdrHeadroom) |
| `r_hudscale` | `videomenu.c` | 12 | the UI scale item's shown value, copied into the other scales by Apply; no renderer rule |
| `r_menuscale` | `videomenu.c` | 1 | the UI scale item compares the scales with each other; no renderer rule |
| `r_metalfx` | `optimize.c` | 1 | the settings optimizer's input, through OptSearch_PlayerScaler (optsearch.c), which returns rm_fx_read (FIX254) |
| `r_metalfx` | `videomenu.c` | 2 | through VidRules_ScalerIndex, tagged mirror of rm_fx_mode_of, both returning rm_fx_read (FIX247) |
| `r_metalfx_interp` | `videomenu.c` | 1 | the on/off item's shown value (!= 0) |
| `r_metalfx_modes` | `optimize.c` | 1 | written by the renderer (rm_fxscene.c), read back as the device's scalers |
| `r_metalfx_modes` | `videomenu.c` | 2 | written by the renderer (rm_fxscene.c), read back through VidRules_ModeMask (mirror_exempt) |
| `r_metalfx_scale` | `optimize.c` | 1 | the settings optimizer's raw input, the scale preset it starts from |
| `r_metalfx_scale` | `videomenu.c` | 3 | VidRules_ScaleIndex (the menu's own presets, mirror_exempt) and MetalFXDecided (rm_pres_fx's copy, held by rm_pres_menu_test.c) |
| `r_mode` | `videomenu.c` | 3 | the mode item's shown value (GetModePos); no renderer rule |
| `r_msaa_samples` | `videomenu.c` | 4 | gl_msaa_samples: the item's shown value and Apply's compare with it; a gl renderer's cvar, no ref_metal reader |
| `r_presentation` | `optimize.c` | 1 | into the optimizer's search and VidRules_Hdr; the presentation's overlay is held by rm_pres_parity_test.c (segment 10.25) |
| `r_presentation` | `videomenu.c` | 13 | into VidRules_* functions over the presentation, held by rm_pres_parity_test.c (segment 10.25), VidRules_AOOn (tagged mirror of rm_rtao_on, FIX270), and the tuning page's open value |
| `r_rt_ab` | `videomenu.c` | 4 | the A/B harness's spec string, shown as which side the tuning page edits, and into VidRules_AOOn (tagged mirror of rm_rtao_on, FIX270), which parses it with the renderer's common/rm_ab_value.h; TASK266: into VidRules_EffectsWanted and VidRules_ViewAsked (the scaler and the accumulation row), which read it as VidRules_AOOn does |
| `r_rt_ao` | `videomenu.c` | 1 | into VidRules_AOOn (FIX270), tagged mirror of rm_rtao_on over RM_Effect's overlays (the A/B side, then the presentation), which reads the result through rm_ao_read |
| `r_rt_ao_rays` | `videomenu.c` | 2 | through VidRules_AORaysIndex, tagged mirror of rm_rtao_rays |
| `r_rt_ao_scale` | `videomenu.c` | 2 | through VidRules_AOScaleIndex, tagged mirror of rm_rtao_div |
| `r_rt_available` | `optimize.c` | 1 | written by the renderer's gate (rm_main.c, "1" or "0"), read back |
| `r_rt_available` | `videomenu.c` | 13 | written by the renderer's gate (rm_main.c, "1" or "0"), read back to grey the RT items |
| `r_rt_denoiser` | `videomenu.c` | 4 | through VidRules_DenoiserIndex, tagged mirror of rm_dn_of (rm_dn_read), and DenoiserValue's empty-string default |
| `r_rt_water` | `videomenu.c` | 1 | through VidRules_WaterOn, tagged mirror of rm_rtw_on |
| `r_rt_water_hits` | `videomenu.c` | 2 | through VidRules_WaterHitsIndex, tagged mirror of rm_rtw_hits |
| `r_vsync` | `videomenu.c` | 2 | the vsync item's shown value and Apply's compare with it; no ref_metal rule |

The classes:

- **Menu-only.** The item's shown value, or Apply's compare with it: the UI scales, the mode, vsync, anisotropy,
  MSAA, the interpolation switch and the A/B spec's shown side. No `ref_metal` reader applies to these.
- **Written by the renderer and read back.** `r_rt_available`, `r_metalfx_modes` and `r_hdr_headroom`.
- **Through a tagged mirror held by the parity test.** The `VidRules_*` index functions of segment 10.27,
  `VidRules_AOOn` (FIX270), and the presentation of segment 10.25. `r_rt_ab`'s other reads go into `VidRules_AOOn`,
  `VidRules_EffectsWanted` and `VidRules_ViewAsked` (TASK266), held against the renderer's readers by
  `rm_reader_parity_test.c` (segment 10.26).
- **Read through the renderer's reader in another function.** `optimize.c`'s `r_metalfx`, a raw read when the check
  came in, goes through `OptSearch_PlayerScaler` since FIX254, which returns `rm_fx_read`.
- **One known split when the check came in**, closed by FIX260:
  - `videomenu.c`'s `r_rt_ao != 0`, which greyed the AO trace size and rays lists. It read a NaN or infinite
    switch as on, while the renderer's `rm_rt_wanted` reads it as off. This card found it and reported it; FIX260
    reads it through `rm_ao_read` (`common/rm_ao_reader.h`), as `rm_rtao_on` does, and struck its exempt line.
    FIX270 then moved the read into `VidRules_AOOn`, the tagged mirror of `rm_rtao_on` (the A/B side, then the
    presentation, then `rm_ao_read`), so `r_rt_ao videomenu.c 1` is back on the list with that reason.

## Results

`tests/check-ref-metal.sh` on this branch when the check came in:

```
10.28	; 20 shader files and 28 headers, 230 bodies and 1818 runs of 8 hashed, 44 repeated pairs, 44 on dup_known (dup_cap 44), 9 mutants refused, 2 swapped-parameter controls passed
10.29	; 10 menu files, 109 reads of an r_* cvar or of a name not a literal, 0 through a reader, all on menu_exempt's 33 lines, 14 mutants refused, 2 controls passed
```

And after FIX260, FIX270, TASK266 and the merges of main (TASK25's water and sun, TASK175's, TASK332's and
TASK335's menu changes), with the lists above, at the merge of FIX260 into TASK266:

```
10.28	; 22 shader files and 31 headers, 247 bodies and 1770 runs of 8 hashed, 41 repeated pairs, 41 on dup_known (dup_cap 41), 13 mutants refused, 3 controls passed
10.29	; 10 menu files, 118 reads of an r_* cvar or of a name not a literal, 0 through a reader, all on menu_exempt's 34 lines, 14 mutants refused, 2 controls passed
```
