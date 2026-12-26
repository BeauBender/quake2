# TASK385: the settings menus in their new order, slice 4: what a preset sets, and what wins

The plan is [`docs/menus/STRUCTURE.md`](../menus/STRUCTURE.md), in nine slices; "Presets, and what wins" is this one. Slices 1
and 2 are [TASK384](TASK384.md), slice 3 is [TASK386](TASK386.md), and the presets themselves are [TASK374](TASK374.md).

## The switches are the preset's

`gfx_rows` in `src/client/menu/vidrules.c` has 13 rows: the eight it had, then `r_rt_shadows`, `r_rt_sun`, `r_rt_ao`,
`r_rt_water` and `r_rt_gunshadow`. A preset wrote none of the five before, so a shadow that the player had turned on stayed
on under Performance, which the item still called Performance.

| look | `r_presentation` | the four effects | gun shadow |
|---|---|---|---|
| off (Stock) | 0 | 0 | 0 |
| effects (Enhanced) | 0; it was 1 | 1, was left alone | 0, was left alone |
| all light (Ray traced) | 3 | left alone: this light decides them itself | 0 |

The values of a look are not a second list: `VidRules_GfxValue` reads the renderer's own table of what Enhanced and Ray
traced decide (`common/rm_pres_table.h`, through `rm_pres_row`).

- **The same picture and the same work.** The renderer reads `r_presentation` at its start and asks each effect's cvar
  through that table; the only other thing it does with the number 1 is its line in the console, and running as Stock on a
  device without ray tracing. `tests/metal/rm_pres_parity_test.c` goes through every look with effects, every cvar of the
  presets' table and every row of the two ray tracing pages: the value that the renderer uses under Enhanced is the one that
  it uses under Stock with what the preset writes, whatever the player had, and so is the scaler it asks for. So the times
  that were measured for a look (`gfx_looks`) stay true, and `scripts/bench/cases/preset-5k-*.case` keep `r_presentation 1`:
  their settings are part of the key of the stored measurements.
- **The gun shadow is the one difference** from the preset of before: it was the player's, and is off now, as the measured
  looks had it.
- **No restart for the effects.** The switches are read in the next frame. A step between two presets restarts the renderer to
  or from "all light", or for the fine models and textures; before, each step between Stock and Enhanced did.

## Three states

`GfxInForce` says which preset the cvars hold, `GfxByHand` which one was chosen last and has a changed value, and
`GfxNote` writes the line of the list:

| state | the list | its line | "go back to" |
|---|---|---|---|
| in force | the preset | what it aims at, as before | my own settings |
| changed by hand | Custom | "Quality but for: HDR", "Quality but for 3 settings" | the preset, with all its values |
| none | Custom | "your own settings; no preset chosen" | grey, "no preset was chosen yet" |

- The settings are counted as the player sees them: "ray tracing" is `r_presentation` and the five switches, "MetalFX" is the
  scaler and its size.
- "go back to" is in the place of "restore settings" on the page behind "preset actions...", until slice 7 moves it to Video.
  It chooses the preset anew, for the size of the frame as it is now, and the page stays; the second time is the player's own
  settings, and the menu closes as it did. A line of the console's or of a server's can change which of the two the row is
  while the page is open: the row says it at once, and a finger that was down before does neither (`M_SetArmed`).
- An item of the table that is moved on Video shows in the list at once, and a switch on the page "ray tracing..." as that
  page closes. While a preset waits to be written the list shows that one, as before (TASK335).
- `GfxMarks` answers for each value whether it is the preset's, left alone by it, or changed since
  (`VidRules_GfxMark`: 1, 0, -1). The line uses it; slice 7 draws the `*` with it. A switch that the light in force decides
  is the preset's, whatever its cvar holds. On a device without ray tracing a switch shows nothing and is never a change.

## The save

`vid_preset_saved` starts with `preset=1:effects:0.5` where it had `preset=1:1:0.5`: the number of `r_presentation` says no
more which look was chosen. The words are `off`, `effects` and `all`.

- **A save of an older build** is read as it was: the number is the look, and `r_presentation 1` counts as "effects" whatever
  the switches hold, so its preset is in force and nothing is written until the player chooses. That build's presets left the
  five switches alone, so what they hold is the player's still. The first preset chosen now adds them to the save. The word
  tells the two saves apart. That first step costs one restart, for the running renderer has the effects on by the number.
- **A value that a server wrote** as the first preset is chosen is not the player's and is not kept. The player's own is, which
  the server's took the place of (`Cvar_ServerReplaced`), and "go back to: my own settings" brings it back; before, the
  setting stayed at the preset's value. Only where the engine wrote over the server's value is there nothing to keep.
- **Its Performance with a shadow on** reads "Performance but for: ray tracing" now, and "go back to" turns the shadow off.
- **Room.** 13 rows with the longest value that is read back, 15 characters, are 358 characters; `GFX_SAVELEN` has 512 for
  them. `gfxback_the_longest_save_fits` writes them through `config.cfg`.

An older build that gets the new `config.cfg`. The menu code of the build before was run on a new save and did what stands here;
the whole older build was not run:

- It does not know the word, so it finds no preset chosen. It compares by the values: with effects, `r_presentation 0` is not
  its Balanced, and it says Custom, or Performance where the view is drawn at full size, since that is all it looks at.
- It draws the same picture, for the switches are cvars that it has.
- Its "restore my settings" brings back the eight settings that it knows and empties the save. The five switches stay as the
  preset wrote them, and the player's own are gone from the save. Its next preset keeps the text and writes its own word;
  this build reads that again, with the switches in it.
- It writes no wrong value and never stops: a name in the save that it does not know is skipped.

## The optimizer and the speed

- `Opt_SpeedCvar` (`src/client/menu/optimize.c`) held the four switches off by a list of its own, since a preset did not set
  them. They come from the look's own row now, and the frame that is timed is the same.
- The optimizer reads `r_presentation` and the switches as the renderer does (`VidRules_EffectsWanted`), so a preset with
  effects is a player who set them by hand: its rank "rt" may turn them. "fit to this Mac" ranks the size alone and keeps
  them, as before.

## Where the plan and the code differed

- The plan draws the switches under "all light" as chosen by the preset. Writing them would overwrite values that show nothing
  there, so they are left alone, and count as the preset's for the mark while that light is on.
- The row "presentation" is on Video until slice 5, and says what is drawn, not what the cvar holds. With `r_presentation 0` and
  the four switches on, as a preset writes it, it reads "Enhanced"; with some of them on "Stock", and its line is "stock
  light; effects by their switches". A step from there to "Stock" turns the four off, so the preset reads Custom, "Balanced but
  for: ray tracing", and "go back to" turns them on again. It does so only where the player's own four are on
  (`Cvar_PlayersNumber`): where a server turned them on, "Stock" gives the player's own switches back. A step to "Enhanced" writes `r_presentation 1`, which draws the four
  whatever their switches hold: the player's own stay as they are, and under Balanced the preset is in force again. "Stock"
  chosen while a preset waits to be written keeps its effects off, and the player's too: the line says "effects off on leaving".
  The tuning page has the cvar itself, "Stock" for 0.
- Three cases of that row are left as they are, for slice 5 replaces it:
  - a step to "Stock" and on to a mode with "(n/a)" puts `r_presentation` back and leaves the four off; "go back to" has them;
  - "Stock" after a preset that waits: when a server's line changes the light before the page is left, and the page is built
    anew meanwhile, by a step of "ui scale" say, the row shows the server's light, and the preset's effects are written;
  - a step to "Enhanced", where a server turned the four on after the page was drawn, writes nothing, so the player's own
    switches are back without that server.
- "on" of "fine models" and "fine textures" is any number but 0, as the renderer reads it: `r_md5 2` from a console line does not
  make a preset Custom. A server's 2 is taken back as the same number is, the preset's 1 in its place and saved: by "apply" on
  a Mac, by leaving Video elsewhere. The texture loader had `r_retexturing` as a whole number, so 0.5 was off there; it is on.
- "pick it again to fit" is still a move away and back; slice 7 makes it Enter. "go back to" fits it too, once a value was
  changed by hand.

## The tests

`tests/unit/test_gfx_saved.c`, from `gfxback_the_switches_are_the_presets` on, with a server's value under each preset (`gfxback_the_players_own_under_a_servers`): each preset with each switch of the player's on
and off, by hand and back; restarts; an older build's save for each preset, with a server's value, the player's switches and a
full save; each cvar of the table changed under Balanced, with its line and its marks; the longest save.
`tests/unit/test_vidrules.c`: the marks of each look, the line for each set of changed settings, both words. `tests/menu/menurows.h`:
"go back to" by key, gamepad, a pinch and a tap, and a finger that was down before the row changed.
`gfxback_presentation_says_what_is_on`: the row "presentation", its line and the switches, set by hand and under each preset, with
a step to the other light, "go back to" and the player's own after it. Red before: under Balanced and Quality it said "Stock",
"the original look; your own settings", while the four effects were on. `gfxback_presentation_keeps_the_players_switches`: each
of the 16 ways that the player's four can be, under a server that turns all on. Red before: 14 of them were saved as four times 0.
`gfx_apply_reclaims_a_respelled_value` and `gfx_reclaim_without_apply` have a server's `r_md5 2`, which was in no `config.cfg` after
"apply" or after leaving Video on an iPhone.

Red before: with the presets leaving the switches alone, as the build before did, `gfxback_the_switches_are_the_presets`
fails for each preset and each switch: a shadow that was on is on under Performance. The mutant `mpreset` of
`tests/check-ref-metal.sh`, a preset that writes an effect off, fails the comparison with Enhanced.

## Not shown

- A frame of each. This Mac's graphics device has no ray tracing (`supportsRaytracing` is false), so neither Enhanced nor the
  switches draw anything here. On a Mac that has it: `r_presentation 1` and `r_presentation 0` with the four switches, the
  same demo, compared to the byte.
- A real iPhone or iPad, and a whole older build run over the new `config.cfg`: of the build before, the menu code alone was.
