# TASK241: the menu's tuning, slider and status rules read the shared presentation table

Card #820, from TASK237's review (correctness N2). Three rules in `src/client/menu/vidrules.c` re-derived each
presentation mode's rows by hand after TASK237 moved the overlay into `src/client/refresh/metal/common/rm_pres_table.h`:

- `VidRules_TuneOverridden` named Retro's tuning rows (`r_metalfx`, `r_metalfx_scale`, every effect row, the
  accumulation) under `RTRetroInForce`;
- `VidRules_RTRow` greyed sliders under Retro and under RT-primary by two clauses of its own;
- `VidRules_RTStatus` returned one fixed string per mode, naming RT-primary's rows ("shadows, sun and AO as off,
  the water on").

A new tuning row in the table would have passed TASK237's parity test with the tuning screen left live. Stacked on
TASK266 (`2b22b41f`), which edits the same files; its helpers (`EffectValue`, `VidRules_EffectsWanted`,
`VidRules_ViewAsked`, `MetalFXDecidedAsked`) are used as they are.

## The change

All in `src/client/menu/vidrules.c`, with the declarations in `header/vidrules.h`. The table is unchanged: no
row kind was needed.

- **The in-force rule.** `PresRun` is the mode the renderer runs (`PresInForce`, TASK237's rule, which is
  `rm_pres_decide`'s), else Stock, which has no rows. `PresReadsOff(mode, cvar)` is "a row of the mode's table at
  0".
- **`VidRules_RTRow`.** A row is "set by the presentation" when it is a switch of the mode's table
  (`VidRules_RTOverridden`, as before) or a slider whose switch the table reads 0 (`PresReadsOff`). The Retro clause
  and the RT-primary `!on` clause are gone; under the tree's table they are the same rows.
- **`VidRules_TuneDecided`** (new, with the device's ray tracing). A tuning row is the mode's when:
  - its cvar is a row of the table;
  - it is a row of a switch the table reads 0;
  - it is the accumulation (`VIDTUNE_EFFECT_ACCUM`) and the table reads all four effect switches 0;
  - it is the scaler and the scaler's rule (`ScalerDecided`: `MetalFXDecidedAsked`, the menu's copy of
    `rm_pres_fx`, over no GPU scaler and every one, scale 0 and 1, with and without a view) decides it everywhere;
  - it is `r_metalfx_scale` and that rule reads the scaler 0 everywhere.
- **`VidRules_TuneOverridden`** is `TuneDecided` with no ray tracing: the modes that run on every device. Its
  answers are unchanged (Retro's scaler, scale, accumulation and effect rows).
- **The tuning screen** (`videomenu.c`, `TuneMenu_Rules`) asks `TuneDecided` with `r_rt_available`, so a row the
  table adds to Enhanced or RT-primary is greyed too. Its `over` term stays; under the tree's table it covers the
  same rows `TuneDecided` now does.
- **`MetalFXDecidedAsked`.** Its Retro test is now `rm_pres_fx`'s own shape: any mode but RT-primary reads its
  table's `r_metalfx` row. RT-primary keeps its rule, which is `rm_pres_fx`'s.
- **`VidRules_RTStatus`** names the switches the mode's table decides, off and on, and the scaler where
  `ScalerDecided` reads it 0, through the new `VidRules_RTStatusFormat(mode, off, on, scaler_off, buf, len)`. The
  switch names ("shadows", "sun", "AO", "the water", "the gun shadow") and the mode names are arrays, with a
  compile-time size check against `RT_GUNSHADOW` and `VIDPRES_COUNT`. The text takes one of four forms:
  - nothing decided: the plain hint;
  - only switches read on: "overrides the switches";
  - every switch off and nothing on: "reads the effects (and the scaler) as off";
  - otherwise the list.

  Each mode has its own static buffer, because `test_vidrules.c` holds two modes' strings at once. A mode's text
  never changes, so the pointers stay valid.
- **`VidRules_MetalFXOverridden` and `VidRules_MetalFXDecidedDn`** still ask `RTRetroInForce`. They are outside the
  card's three functions.

## No change to what any mode does

The dump program (`t241-dump.c`, scratch) printed 755220 lines over both sides:

- renderer: `rm_pres_decide`, `rm_effect_overlaid` and `rm_pres_value` for every switch, `rm_effect_overlaid` for
  every tuning row, and `rm_pres_fx`;
- menu: `VidRules_RTStatus`, `MetalFXOverridden`, `RTOverridden`, `RTRow`, `RTEffective`, `TuneOverridden`,
  `MetalFXDecided` and `MetalFXDecidedDn`;
- the tuning screen's composed rule, `TuneMenu_Rules`' order with the HDR rows and the denoiser's accumulation
  aside. It ran with `TuneOverridden` at the parent and `TuneDecided` here.

The sweep covers 5 renderers, ray tracing 0 and 1, 12 presentation values, 6 user values, 4 mode masks, 4 scales
and 4 `r_rt_ab` strings. The output at TASK266's head and at this branch's is byte-identical: `cmp` printed nothing,
and both have sha1 `e452c7b9fac4a5d0a2400b99f7000b7aa739a972`. No file under `src/client/refresh/` changed, so no
pin can move.

## The parity test

`tests/metal/rm_pres_parity_test.c` (segment 10.25) gains a block for every presentation value and gate path:

- every tuning row: `VidRules_TuneDecided` against `renderer_tune` of the mode `rm_pres_decide` runs, and
  `VidRules_TuneOverridden` against the mode it runs without ray tracing. The renderer side uses
  `rm_effect_overlaid` for the row's cvar, `rm_pres_value` for its switch or the four the accumulation acts on, and
  `rm_pres_fx` over every user value, GPU, view and size for the scaler and its scale;
- every row of the ray-tracing screen at 8 switch values: `VidRules_RTRow` reads "set by the presentation" exactly
  where the renderer's table decides the switch or reads the slider's switch 0;
- the status text: `VidRules_RTStatus` against `VidRules_RTStatusFormat` of the renderer's table (the switches
  `rm_effect_overlaid` decides, split by `rm_pres_value`, and the scaler by `rm_pres_fx`);
- off ref_metal: no tuning row decided, and the status text is Stock's.

The result is 18066 checks (TASK237's 6742 before). The test also prints a "decided" line (70 switches, 60 tuning
rows, 944 ray-tracing rows), which the check compares.

## Guards in tests/check-ref-metal.sh

Segment 10.25 refuses 11 mutants (6 before) and needs 2 controls to pass.

- `trow`, `mtrow`: a tuning row, `r_rt_flatlight` read 0, added to RT-primary's table in the renderer's file only,
  then in the menu's only.
- `thand`: the same row in both files, under a menu whose tuning rule has no "the row's own cvar" term. This is a
  hand-written rule that forgets the table's rows. It passes the tree's table and is refused once a row is added,
  which is the card's one-sided case.
- `mslider`: the slider term dropped from `VidRules_RTRow`.
- `mstatus`: the status's row list without the gun shadow.
- The controls, each a table edit both files read, must pass and must change the "decided" line:
  - `tfollow`: the `trow` row in both files; the tuning screen follows with no rule to add;
  - `sfollow`: Enhanced reading the sun off; the sun's sliders and the status text follow.

Segment 10.27: `VidRules_TuneDecided` takes the presentation float and is on `mirror_exempt` beside
`VidRules_TuneOverridden`, with the same reason.

## Runs (this host, a VM; Apple clang)

- The dump: written and run at TASK266's head before any change, then again after it. The two outputs are
  byte-identical (above).
- The first `make test` after the change failed one test:
  `vidrules_rt_status_names_the_presentation (test_vidrules.c:1111): strstr(stock, "Enhanced") == NULL`. The first
  draft of `RTStatus` returned one static buffer, and the test holds Stock's and Enhanced's strings at once. Since
  the fix (one buffer per mode), `make test` gives `yq2test: 651 tests, 0 failed`.
- `make ASAN=1 UBSAN=1 test` (bench lock): `yq2test: 651 tests, 0 failed`, with no sanitizer report.
- `tests/check-ref-metal.sh`: `ok`. Segment 10.25 reports `18066 checks, 0 failed, 11 one-sided mutants refused, 2
  table controls followed`, 10.27 `6 mutants refused`, and 10.29 is unchanged (115 reads on menu_exempt's 33
  lines). The colour-space probe's one case was skipped here (no temporal scaler on this VM's GPU), as on the
  base.
- `tests/check-video-menu.sh`: `videomenu_test: 3823 checks, 0 failed`, ok.
- `make client ref_metal`: built, with no warning in `vidrules.c` or the changed line of `videomenu.c`.
- `tests/check-runbook-index.sh`: ok.
- Pins: `git diff 2b22b41f -- src/client/refresh tests/pins` is empty.
- `scripts/test.sh`: left to the orchestrator.
