# TASK241: the menu's tuning, slider and status rules read the shared presentation table

TASK237 moved the rows that each presentation decides into `src/client/refresh/metal/common/rm_pres_table.h`, which the
renderer and the menu both read. Three rules of `src/client/menu/vidrules.c` still named a mode's rows by hand:

- `VidRules_TuneOverridden`: Retro's rows of the tuning screen;
- `VidRules_RTRow`: the sliders under Retro, and by a second clause under Ray traced;
- `VidRules_RTStatus`: one fixed text for each mode.

They agreed with the table, but nothing held them to it: a tuning row added to the table would have reached the
renderer, and the tuning screen would have left the row live.

## The rules now

- **One lookup.** `PresRow` is "the presentation is in force (`PresInForce`) and its table has this cvar".
  `PresReadsOff` is "it reads this switch as 0". `VidRules_RTOverridden`, `VidRules_RTEffective` and the A/B reader
  (`EffectValue`) go through `PresRow` too.
- **`VidRules_RTRow`**: a row is the presentation's where the table has its cvar or reads its effect's switch off.
- **`VidRules_TuneOverridden`**: the same for the tuning screen. The accumulation goes by the four effects it acts on,
  and `r_metalfx_scale` by the scaler. The scaler's own row goes by the menu's copy of `rm_pres_fx`
  (`MetalFXDecidedAsked`), asked at the window's own size: Ray traced leaves the scaler to the player there. That copy
  now reads an `r_metalfx` row of any other mode too, as `rm_pres_fx` does. Retro's 0 stays a rule of its own: the
  renderer runs no scaler under Retro whether or not the table has the row (`RM_FX_Begin`, `rm_fxscene.c`), and the
  settings optimizer counts on it. `tests/menu/optsearch_pres_test.c` (FIX474) refused a draft that took it from the row.
- **The device's ray tracing** is a new argument of `VidRules_TuneOverridden`, as `VidRules_RTOverridden` has it.
  Without it the rule cannot say whether Enhanced or Ray traced is in force.
- **`VidRules_RTStatus`** makes its text from the switches that the table reads off and on, and from the scaler.
  `tests/unit/test_vidrules.c` holds the three texts word for word.

The table has not changed. No row kind was missing.

## No change on the screen

A scratch program printed every answer of the menu's presentation rules and of the renderer's readers
(`rm_pres_decide`, `rm_pres_value`, `rm_effect_overlaid`, `rm_pres_fx` and the console lines) before and after this
change: 6 renderer names, ray tracing on and off, 17 values of `r_presentation`, every row, and the values each rule
reads (switches, scaler masks, scales, views, denoiser, `r_rt_ab`, sky). It also printed the rows of the tuning screen as
`TuneMenu_Rules` puts them together, its two HDR rows aside. The 92,523,801 answers and the 36 texts are byte for byte
the same.

One function answers differently when it is asked alone. Under Ray traced in force, `VidRules_TuneOverridden` now says
that the two rows of the sun's angles and the AO rays row are the presentation's. The tuning screen already greyed them
"set by the presentation", by a test of its own (`over` in `TuneMenu_Rules`).

## The parity test

`tests/metal/rm_pres_parity_test.c` (segment 10.25 of `tests/check-ref-metal.sh`) now compares every row of the tuning
screen, every row of the ray-tracing screen with its sliders at 8 switch values, and the names in the status text with
what the renderer's own functions give: 23573 checks. Over the parent's rules it fails 18 of them, for the three
rows above.

The segment also builds the test with an edited table: three tuning rows more under Ray traced (`r_rt_flatlight`,
`r_rt_temporal`, `r_metalfx_scale`), and the sun and the scaler off under Enhanced.

| Build | Table | Result |
| --- | --- | --- |
| `follow`: the rules as they are | edited, both sides | passes |
| `trow`, `mtrow`: the three tuning rows on one side | renderer's or menu's | refused |
| `mown`: no look for the row's own cvar | edited, both sides | refused |
| `mscaler`: no look for the scaler's row | edited, both sides | refused |
| `mslider`: Retro's and Ray traced's sliders by hand | edited, both sides | refused |
| `mstatus`: Enhanced's switches all on in the text | edited, both sides | refused |
| `meffect`, `maccum`, `mscale`: one term of the tuning rule dropped | the tree's | refused |

`mown`, `mscaler`, `mslider` and `mstatus` pass with the tree's table, as the rules did before this card, so it is the
edited table that finds them. The six mutants of TASK237 are still refused.

## Not covered

- `VidRules_MetalFXOverridden` greys the video menu's own scaler and scale items under Retro alone. A row that turns the
  scaler off under another mode would grey the scaler item, by `VidRules_MetalFXDecidedDn`, and not the scale item. It
  is not one of the card's three rules, and no mode has such a row.
- The tuning screen greys its two HDR rows by `VidRules_Hdr` and does not ask `VidRules_TuneOverridden` for them. A table
  row for `r_hdr` or `r_hdr_peak` would reach the renderer and not that screen. No mode has one.
