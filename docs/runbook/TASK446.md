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
| the window room of `base1` (`-1464 1272 121`, yaw 60) | @@WINDOW_OFF@@ | @@WINDOW_ON@@ |
| the dim hall of `base1` (`92 -424 25`, yaw 105), a soldier in it | @@HALL_OFF@@ | @@HALL_ON@@ |
| the yard of `base1` (`80 584 -103`, yaw 120), under the sky | @@YARD_OFF@@ | @@YARD_ON@@ |
| a corridor of `base2` (`816 2576 25`, yaw 180), an infantry soldier in it | @@CORR_OFF@@ | @@CORR_ON@@ |
| `demo1`, frame 388: the displays | @@D388_OFF@@ | @@D388_ON@@ |
| `demo1`, frame 536: a hall, a lamp, a soldier | @@D536_OFF@@ | @@D536_ON@@ |
| `demo1`, frame 632: outdoors, two soldiers | @@D632_OFF@@ | @@D632_ON@@ |
| `demo2`, frame 248: the vault, while an explosion lights it | @@V248_OFF@@ | @@V248_ON@@ |
| `demo2`, frame 308: a monster among explosions | @@V308_OFF@@ | @@V308_ON@@ |

## What was measured

@@MEASURED@@

## What is open

@@OPEN@@

## How the pictures were made

A window of 1280x720, no sound, one game at a time, `r_presentation 3`, `r_metalfx 2`, `r_metalfx_scale 0.5`,
`r_bloom 0.6`, `r_rt_live 1`, `r_rt_air 1` (density 1.5, strength 2), `r_rt_adapt 1`, `r_rt_denoiser 2`, `r_detail 0`,
and `r_rt_mood` 0 or 1. The places: the map, `setviewpos`, a monster put there by an entity file of the run's own, 250
frames of waiting, `screenshot`. The demo frames: the pin harness (`pins_dir`, `pins_capture 4`, `pins_record`,
`pins_seed 1`, `+demomap`), which reads no configuration. The byte comparison: the same harness with `r_metalfx 0` and
every switch named on the command line, against a build of the commit this card started from.
