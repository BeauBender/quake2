# TASK446: the Ray traced look has a mood: cold shadows in a hostile world

Card #1845. One setting, `r_rt_mood`, 0 or 1, for the Ray traced look (`r_presentation 3`) alone, off by default and in
no preset; its text is in [the list of settings](../../doc/040_cvarlist.md). The numbers behind it are the constants of
`common/mtl_mood_math.h`. The owner has not judged the look yet.

## The rule

Lamps, fires and the sky may stay warm, and small. What they do not reach is cold, low in colour and dark, and is still
read: a monster in the dark is a shape.

- **A pass over the view** (`rm_fragment_mood`, `mtl_mood_grade`), after the bloom and before the Retro finish, the HDR
  tone map and the 2D layer, through a copy of the view as the ripple has it. A view without a world (a menu's model)
  and a development view are left alone.
  - A pixel keeps its colour by how strong that colour is (`mtl_mood_keep`): a lamp's face, lava, blood, a red warning
    lamp, a display and the sky come out as they went in. A wall's browns and oranges count as colour only where they
    are as bright as a lamp's face (`mtl_mood_brown`), because an orange wall in orange light is as strongly coloured as
    lava is.
  - What does not keep its colour loses 60 % of it in the light and 85 % in the dark, toward a grey. In the dark that
    grey is weighed as the eye weighs it at night (red counts little, blue-green much) and tinted cold
    (0.74, 1.055, 1.06), so the dark is blue-green and not brown.
  - The foot of the dark is lifted (`mtl_mood_lift`): black stays black, no grey gets darker, and a shape of 6 in 255
    before a wall of 12 is more than a third further from it than it was.
- **Light loses warmth and not brightness** (`mtl_mood_light`, toward a cold white of the same luma): the sky's by 0.8
  of the way, the sun's by 0.7, the sun's in the air by 0.8 (a lamp's glow in the air is not cooled), and what walls
  give back by 0.6.
- **A model's light from its room** (`mtl_mood_model`, called in `rm_mesh.c`) is cooled by 0.7, a quarter stronger, and
  never under a floor of 0.2: the walls of a dark room are darker with the mood, and a monster before them is still
  seen. `r_lightlevel`, which the game reads, is not changed. A shell and a model that gives light keep theirs.
- **With `r_rt_live`** the light that walls give back has 0.12 of its strength, and a moving light (an explosion, a
  muzzle flash) is half as strong and takes 0.3 of the reach that `r_rt_live_reach` adds to it.
- **With `r_rt_adapt`** the brightness follows the view by the mood's numbers and not by the setting's: it aims at a
  mean of 0.32 (the setting: 0.6), goes 0.35 of the way, within 0.8 and 1.6, so a dark room is lifted by two thirds of
  a stop at most; the contrast is 1.2.

`scripts/rt/sun-angles.txt` is not changed: a sun that is moved there moves with the mood off too.

## Three moods were drawn, and one chosen

All three on the same five views, side by side (the sheet is private, with the other pictures of this card).

| mood | what it is | what it looked like |
| --- | --- | --- |
| a, steel | nearly all colour out, a blue-grey dark | a grey picture with a blue filter over it; rust and detail are gone |
| **b, verdigris** | the rule above | the dark is blue-green, a lit wall keeps a rest of its own colour, lamps are the warm things |
| c, ember | less colour out in the light, more contrast | lit rooms stay orange, and it is the darkest of the three |

Mood b was chosen: it is the only one in which the cold reads as the place's own and not as a filter, and in which the
warm things are few. Three changes were made to it afterwards, each because of a picture: the wall family of browns
(an explosion's light made a vault of orange rock glow like lava), the weaker and shorter moving lights (the same
vault), and the lift of the dark's foot with the model's floor (a soldier in the dark hall was nearly black).

## What differs, place by place

Ray traced as the menu writes it, with `r_rt_air`, `r_rt_adapt`, `r_rt_live` and `r_bloom` on, and `r_detail 0`
(with `r_detail 1` and one of the two on, a mirror on a detailed metal wall was too bright at the time, and a picture
of such a wall says nothing about the mood).

| place | without the mood | with it |
| --- | --- | --- |
| the window room of `base1` (`-1464 1272 121`, yaw 60) | orange-brown walls and floor in a warm haze | cold steel that keeps its light and dark; the shaft from the windows is pale; the small lamp is the warm thing |
| the dim hall of `base1` (`92 -424 25`, yaw 105), a soldier in it | the whole hall orange-brown, lit like a day | a dark hall, blue-green where it is dark; the lamps and their pools on the floor are warm; the soldier is a grey shape |
| the yard of `base1` (`80 584 -103`, yaw 120), under the sky | red-brown everywhere, the crate orange | cold grey stone; the sky, the grilles and the lamp at the door keep their red and orange; the crate is nearly black |
| a corridor of `base2` (`816 2576 25`, yaw 180), an infantry soldier in it | yellow walls in yellow air | grey steel with a rest of rust; the lamps and their glow are yellow; the soldier is seen |
| `demo1`, frame 388: the displays | two red displays, the wall around them red from their light | both displays keep their red, dimmer; the wall is cold |
| `demo1`, frame 536: a hall, a lamp, a soldier | a hall in yellow and rust | cold, and dark at the left; the lamp and the wall beside it are warm; the lava below keeps its red |
| `demo1`, frame 632: outdoors, two soldiers | everything red under the sky | the sky as it was; the stone is grey; the soldiers and the weapon are still red |
| `demo2`, frame 248: the vault, while an explosion lights it | a cave of glowing orange rock | a dark, cold vault with a faint warm haze low at the right; the weapon is dark |
| `demo2`, frame 308: a monster among explosions | orange rock, a green boulder, a warm floor | grey rock and floor; the explosions and sparks keep their fire; the monster is about as bright as the wall behind it |

## What was measured

- **Off is the picture as it was, in all four looks; on changes the Ray traced look alone.** `demo1` drawn by the pin
  harness at 1280x720 with `r_metalfx 0` and every switch named, by a build of the commit this card started from and by
  this one; the sha256 of the raw pictures of frames 100, 388, 536 and 632. The last row is not decided by bytes: with
  `r_rt_adapt`, `r_rt_live` and the denoiser on, two runs of one build differ from each other (seen in this run), since the
  brightness that follows the view moves by the clock. There, that the mood off changes nothing is read from the code
  and not measured: the two new fields are 0, and each new branch then takes the value that was there.

| look | mood 0: this build against the base | mood 1 against mood 0 in this build |
| --- | --- | --- |
| the stock look (`r_presentation 0`, every switch off) | the same four frames | the same four frames; the pass was drawn: no |
| Enhanced as the menu writes it (`r_presentation 0` with `r_rt_shadows`, `r_rt_sun`, `r_rt_ao`, `r_rt_water`, and `r_rt_air` and `r_bloom` too) | the same four frames | the same four frames; the pass was drawn: no |
| `r_presentation 1` | the same four frames | the same four frames; the pass was drawn: no |
| Retro (`r_presentation 2`) | the same four frames | the same four frames; the pass was drawn: no |
| Ray traced (`r_presentation 3`), every switch off | the same four frames | all four frames differ, as they must; the pass was drawn: yes |
| Ray traced with `r_bloom`, `r_rt_live`, `r_rt_air`, `r_rt_adapt`, `r_detail` and the denoiser on | not decided: two runs of this build differ from each other too | all four frames differ, as they must; the pass was drawn: yes |

- **The status bar is not tinted.** In the nine pictures of the table above, the 840 pixels inside the health icon are
  the same with and without the mood (0 differ in each), while 765,252 to 768,000 of the 768,000 pixels of the view
  above it differ. The menus and the console are drawn in the same 2D layer after the pass and were not drawn
  separately; a view without a world, as a menu's model is, is left out by `R_Mood`.
- **A monster against its background: lower with the mood, not the same or higher.** Michelson contrast of the mean
  luma of a box on the body and of a box of the wall beside it, in the pictures' own values:

  | view | without | with |
  | --- | --- | --- |
  | the soldier in the dim hall (alive, so its pose differs from run to run) | 0.232 | 0.189 in one run, 0.017 in the next |
  | `demo1` frame 536, a soldier before a lamp-lit wall | 0.361 | 0.272 |
  | `demo2` frame 308, a monster before rock | 0.178 | 0.055 |

  The deviation of the luma over its mean in the box that holds both rises in the hall (0.515 to 0.659 and 0.759) and
  falls in the other two (0.361 to 0.293, 0.202 to 0.155). The cause: the walls lose the light that walls give back
  (`r_rt_live` at 0.12) and half of a moving light, and a model in a lamp's or an explosion's light keeps what it had,
  so a monster that was darker than its wall comes close to it. The card's line on this is not met.
- **The arithmetic** has `tests/metal/rm_mood_test.c` (18,073 checks) and twenty mutants of the header in
  `tests/check-ref-metal.sh`, each refused.

## What is open

- The monsters' contrast, above. A way that was not tried: the light a traced model takes from its room scaled with the
  mood as the walls' returned light is, so that a monster before a lit wall is the darker shape again.
- The shadowed side of the crate in the yard is nearly black, and its emblem is hardly read: what only returned light
  reached has little left.
- The hand and the weapon are grey; skin has lost its tone.
- Outdoors (`demo1`, frame 632) the soldiers are still red: the light of a traced model is not cooled, only the light
  a model takes from its room in `rm_mesh.c`.
- With `r_detail 1` nothing was judged, for the reason above the table.
- Speed was not measured. The pass copies the view and draws it once more.
- `r_hdr 1` was not drawn. The pass runs before the HDR tone map, on the wide target, and a value over 1 keeps its
  colour or fades as one under 1 does; nothing checks the look there.
- With the mood, `r_rt_adapt_goal`, `r_rt_adapt_amount`, `r_rt_adapt_min`, `r_rt_adapt_max` and `r_rt_adapt_contrast`
  are not read; a player who set them sees no effect until the mood is off.

## How the pictures were made

A window of 1280x720, no sound, one game at a time, `r_presentation 3`, `r_metalfx 2`, `r_metalfx_scale 0.5`,
`r_bloom 0.6`, `r_rt_live 1`, `r_rt_air 1` (density 1.5, strength 2), `r_rt_adapt 1`, `r_rt_denoiser 2`, `r_detail 0`,
and `r_rt_mood` 0 or 1. The places: the map, `setviewpos`, a monster put there by an entity file of the run's own, 250
frames of waiting, `screenshot`. The demo frames: the pin harness (`pins_dir`, `pins_capture 4`, `pins_record`,
`pins_seed 1`, `+demomap`), which reads no configuration. The byte comparison: the same harness with `r_metalfx 0` and
every switch named on the command line, against a build of the commit this card started from.
