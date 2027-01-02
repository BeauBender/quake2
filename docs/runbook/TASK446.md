# TASK446: the Ray traced look has a mood: cold shadows in a hostile world

Card #1845. Two settings for the Ray traced look (`r_presentation 3`) alone: `r_rt_mood`, 0 or 1, off by default and in
no preset, and `r_rt_mood_strength`, 0 to 1, 0.75 by default. Their texts are in
[the list of settings](../../doc/040_cvarlist.md). The numbers behind them are the constants of
`common/mtl_mood_math.h`, each the value at full strength. The ticket names one setting.
The code has the strength too. It came with the second round: every part of the mood goes up and down with it, so how
much of the mood there is can be chosen in the game without a new build, and the window room was drawn at 0.5, 0.75 and
1 that way. The numbers behind the two are constants, as the ticket asks.

The direction was approved on the first round's pictures. The second round, which this page describes, was approved by
the orchestrator on 2027-01-01. The owner has not answered yet.

## The rule

Lamps, fires and the sky may stay warm, and small. What they do not reach is cold, lower in colour and dark, and is
still read. The cold comes from the light more than from colour taken away: rust stays rust beside grey steel.

- **A pass over the view** (`rm_fragment_mood`, `mtl_mood_grade`), after the bloom and before the Retro finish, the HDR
  tone map and the 2D layer, through a copy of the view as the ripple has it. A view without a world (a menu's model)
  and a development view are left alone.
  - A pixel keeps its colour by how strong that colour is (`mtl_mood_keep`): a lamp's face, lava, blood, a red warning
    lamp, a display and the sky come out as they went in. A wall's browns and oranges count as colour only where they
    are as bright as a lamp's face (`mtl_mood_brown`), because an orange wall in orange light is as strongly coloured as
    lava is.
  - What does not keep its colour loses 30 % of it in the light and 60 % in the dark, toward a grey. The dark is what
    is under a quarter of full brightness. There the grey is weighed as the eye weighs it at night (red counts little,
    blue-green much), and the pixel is tinted as by a cold light (times 0.72, 1.064, 1.2), so the colour that is left
    stays under the tint.
  - The foot of the dark is lifted (`mtl_mood_lift`): up to three times at black, a tenth at 45 in 255, nothing to
    speak of from 60 on. Black stays black and no grey gets darker than a darker one.
  - The strength is a straight line between the pixel as it came and all of this.
- **Light loses warmth and not brightness** (`mtl_mood_light`, toward a cold white of the same luma): the sky's by 0.8
  of the way, the sun's by 0.7, the sun's in the air by 0.8 (a lamp's glow in the air is not cooled), and what walls
  give back by 0.85. The warmth goes early with the strength (`mtl_mood_cool`): 0.94 of these shares at 0.75.
- **With `r_rt_live` the sun on the walls loses less than that**, about two fifths of its warmth and not two thirds.
  `RM_RTDir_View` cools the sun first, and `rm_rtdir_live_sun` then mixes it half and half with a warm white of its own
  (1, 0.88, 0.66), which the mood does not cool. For a sun of (1, 0.55, 0.30), red over blue:

  | the sun at the strength 0.75 | without `r_rt_live` | with it |
  | --- | --- | --- |
  | without the mood | 3.33 | 2.08 |
  | with the mood | 1.19 | 1.33 |
  | the share of the warmth that goes | 0.66 | 0.41 |

  The suns (1, 0.8, 0.6) and (0.2, 0.1, 0.1) lose 0.36 and 0.38; a white one, whose only warmth is the warm white's,
  0.19. The warmth here is red less blue over the luma, counted from the cold white. In the other order the sun would
  lose 0.66 and be next to white (1.03). The pictures below were drawn and judged with this order, so it stays.
- **A model is dimmer**: 0.45 of its brightness at full strength, 0.59 at the default. A traced model is dimmed in its
  colour table, after its light and that light's limit (`mtl_mood_dim`, in `rm_rtmodelscene.c`); a model drawn with
  the stock light in that light (`mtl_mood_model`, in `rm_mesh.c`), which also loses 0.35 of its warmth and is never
  under 0.1. The reason is the walls: they lose the light that walls give back, and a monster that was the darker
  shape before a lit wall would come close to it. `r_lightlevel`, which the game reads, is not changed. A shell and a
  model that gives light keep theirs.
- **With `r_rt_live`** the light that walls give back is cut where it is strong and kept where it is weak
  (`mtl_mood_back`): of light with the luma y, `share + (1 - share) * knee / (y + knee)` is left, with a share of 0.12
  and a knee of 0.25, after `r_rt_live_scale`. So it is never more than without the mood, an explosion does not make a
  vault glow, and a corner that only such light reaches keeps walls that can be read. A moving light (an explosion, a
  shot, a laser) is half as strong, and an explosion and a shot take 0.3 of the reach that `r_rt_live_reach` adds to
  them; a laser's reach is its own (`MTL_RTBEAM_REACH`). The two numbers are worked out once for a view, in
  `RM_RTDir_View`, and all three kinds of light get them: an explosion and a laser have functions of their own
  (TASK453, TASK454), and for a while the mood did not reach them.
- **With `r_rt_adapt`** the brightness follows the view by numbers between the settings' own and the mood's: a mean of
  0.32 (the setting: 0.6), 0.35 of the way, within 0.8 and 1.6, a contrast of 1.2. At full strength a dark room is
  lifted by two thirds of a stop at most.
- **The strength** (`mtl_mood_strength`, 0 outside the look and with `r_rt_mood 0`): the colour, the cold, a model's
  brightness and the numbers of `r_rt_adapt` go in a straight line (`mtl_mood_mix`), the strengths of the returned and
  the moving light by stops (`mtl_mood_share`). At 0 no pass is drawn and each number is the one without the mood.

`scripts/rt/sun-angles.txt` is not changed: a sun that is moved there moves with the mood off too.

## Three moods were drawn, and one chosen

All three on the same five views, side by side (the sheet is private, with the other pictures of this card).

| mood | what it is | what it looked like |
| --- | --- | --- |
| a, steel | nearly all colour out, a blue-grey dark | a grey picture with a blue filter over it; rust and detail are gone |
| **b, verdigris** | the rule above, in its first form | the dark is blue-green, a lit wall keeps a rest of its own colour, lamps are the warm things |
| c, ember | less colour out in the light, more contrast | lit rooms stay orange, and it is the darkest of the three |

Mood b was chosen: it is the only one in which the cold reads as the place's own and not as a filter, and in which the
warm things are few.

## What the second round changed, each because of a picture

| what was seen | what was changed |
| --- | --- |
| The rust and the moss of the window room and of `demo1` frame 536 were gone, and skin was grey | A wall lost 60 % of its colour in the light and 85 % in the dark; now 30 % and 60 %. Half of full brightness counted as dark; now a quarter. The cold tint was mixed in; now it multiplies. The returned light is cooled more instead (0.6 to 0.85) |
| The boulder of `demo2` frame 308 was white-grey | It is a model drawn with the stock light, in yellow light, and that light lost 0.7 of its warmth; now 0.35 |
| The crate's shadow side in the yard and the vault of `demo2` frame 248 were nearly black | All returned light had 0.12 of its strength; now the strong has, and the weak stays (`mtl_mood_back`). The foot's lift is three times at black, and ends earlier |
| A monster came close to the wall behind it | Models are dimmed. Two ways were tried first and are gone. The room light of a traced model at the walls' 0.12: the boulder and the weapon lost their colour, and the hall's soldier was as bright as its wall. Then all light of the models' view scaled: a model in strong light did not get dimmer, because the light's limit comes after the scale |

## What differs, place by place

Ray traced as the menu writes it, with `r_rt_air`, `r_rt_adapt`, `r_rt_live` and `r_bloom` on, `r_detail 0`, and the
mood at its default strength. (With `r_detail 1` and one of the two on, a mirror on a detailed metal wall was too
bright at the time, and a picture of such a wall says nothing about the mood.)

| place | without the mood | with it |
| --- | --- | --- |
| the window room of `base1` (`-1464 1272 121`, yaw 60) | orange-brown walls and floor in a warm haze | cooler and darker; the walls keep their brown and their rust; the shaft from the windows is pale grey; the hand is a dull flesh tone; the small lamp is the warm thing |
| the dim hall of `base1` (`92 -424 25`, yaw 105), a soldier in it | the whole hall orange-brown, lit like a day | a dark hall, grey-blue where it is dark; the lamp, its pool on the floor and the wall beside it are warm; the soldier is a dark shape before the wall |
| the yard of `base1` (`80 584 -103`, yaw 120), under the sky | red-brown everywhere, the crate orange | cold blue-grey stone; the sky and the grilles keep their red; the crate is a dark olive-brown and its emblem is read |
| a corridor of `base2` (`816 2576 25`, yaw 180), an infantry soldier in it | yellow walls in yellow air | much as without and duller; the far wall at the right is cold grey; the lamps are yellow; the soldier is a dark shape |
| `demo1`, frame 388: the displays | two red displays, the wall around them warm | both displays keep their red; the wall around them is cold and darker |
| `demo1`, frame 536: a hall, a lamp, a soldier | a hall in yellow and rust | cold and dark at the left; the column keeps its rust on grey steel and the panels their green; the lamp and the wall beside it are warm; the soldier before it is darker; the lava keeps its red |
| `demo1`, frame 632: outdoors, two soldiers | everything red under the sky | nearly as without: the stone keeps the red-brown of the sky's light; the soldiers and the weapon are dimmer |
| `demo2`, frame 248: the vault, while an explosion lights it | a cave of glowing orange rock | a dark vault of olive-brown rock whose edges are read; the weapon is a dark shape with its red marks |
| `demo2`, frame 308: a monster among explosions | orange rock, a green boulder, a warm floor | grey-brown rock and floor; the explosions and sparks keep their fire; the boulder is olive and not white; the monster is darker, in a haze about as bright as it is |

The window room at the strengths 0.5, 0.75 and 1: the left wall is 67/58/51, 64/60/55 and 68/65/61 (92/55/32
without the mood), as bright at each and greyer with each step; the hand is 96/64/52, 78/57/50 and 63/51/49 (131/73/48
without). Without the switches named above, Ray traced as the menu writes it and no more, that room is nearly black
with and without the mood; with it the dark is grey where it was brown, and the hand is dimmer (131/76/44 to
79/59/47).

## What was measured

- **Off is the picture as it was, in all four looks; on changes the Ray traced look alone; the strength 0 is off.**
  `demo1` drawn by the pin harness at 1280x720 with `r_metalfx 0` and every switch named, by a build of the look
  line's commit that this branch merged and by this one; the sha256 of the raw pictures of frames 100, 388, 536 and
  632.

  | look | mood 0: this build against the base | `r_rt_mood 1` against mood 0 in this build |
  | --- | --- | --- |
  | the stock look (`r_presentation 0`, every switch off) | the same four frames | the same four frames; the pass was drawn: no |
  | Enhanced as the menu writes it (`r_presentation 0` with `r_rt_shadows`, `r_rt_sun`, `r_rt_ao`, `r_rt_water`, and `r_rt_air` and `r_bloom` too) | the same four frames | the same four frames; the pass was drawn: no |
  | `r_presentation 1` | the same four frames | the same four frames; the pass was drawn: no |
  | Retro (`r_presentation 2`) | the same four frames | the same four frames; the pass was drawn: no |
  | Ray traced (`r_presentation 3`), every switch off | the same four frames | with `r_rt_mood_strength 0` the same four frames, the pass was drawn: no; at the default strength all four differ, as they must, the pass was drawn: yes |

- **Ray traced with `r_bloom`, `r_rt_live`, `r_rt_air`, `r_rt_adapt` and the denoiser on, mood 0, against the base.**
  Two runs of one build differ there, since the brightness that follows the view moves by the clock, so bytes decide
  nothing. Three runs of each build over the same four frames; the mean of the absolute difference of the pictures'
  values (0 to 255, all three channels) and the largest difference:

  | what is compared | frame pairs | mean of the means (least to most) | largest |
  | --- | --- | --- | --- |
  | two runs of the base | 12 | 0.0304 (0.0054 to 0.0537) | 9 |
  | a run of this build against a run of the base | 36 | 0.0305 (0.0052 to 0.0537) | 10 |
  | two runs of this build | 12 | 0.0306 (0.0054 to 0.0533) | 9 |

  The difference between the builds is as large as the difference between two runs of the base: the same mean, and a
  largest value one step above it, 10 against 9 of 255. That is not a statement that the pictures are equal byte for
  byte, and none is made.

- **The status bar is not tinted.** In the nine pictures of the table above, the 840 pixels inside the health icon are
  the same with and without the mood (0 differ in each), while 765,305 to 768,000 of the 768,000 pixels of the view
  above it differ. The menus and the console are drawn in the same 2D layer after the pass and
  were not drawn separately; a view without a world, as a menu's model is, is left out by `R_Mood`.
- **A monster against its background.** Michelson contrast of the mean luma of a box on the body and of a box of the
  wall beside it, in the pictures' own values; the same pose in every run (the hall's soldier with the game paused
  before the picture, the other two the same demo frame); the mean of three runs, with the least and the most:

  | view | without | with | |
  | --- | --- | --- | --- |
  | the soldier in the dim hall | 0.095 (0.041 to 0.201) | 0.227 (0.191 to 0.300) | not lower in the mean; the body goes from 23.9 to 15.0, the wall from 28.6 to 23.5 |
  | `demo1` frame 536, a soldier before a lamp-lit wall | 0.366 (all three runs) | 0.370 (0.368 to 0.371) | not lower; the body from 58.3 to 49.6, the wall from 125.6 to 107.8 |
  | `demo2` frame 308, a monster before rock | 0.179 (all three runs) | 0.046 (all three runs) | lower by 0.133; the body from 68.6 to 60.4, the wall from 98.4 to 66.3 |

  The hall's runs differ although the game is paused: the pause comes after ten frames, and the soldier has moved a
  little by then in some runs. In `demo2` frame 308 the monster stands among explosions in lit air (`r_rt_air` at
  density 1.5 and strength 2) that is about as bright as it is. Its box did not get darker when the model was dimmed
  further (60.5, 60.3 and 60.4 at three different dims), so what the box holds is mostly that haze, which the mood does
  not dim, while the wall behind it lost a third of its brightness, the explosion's returned light. With a black model
  the number would be near 0.07 (an estimate from those values). To reach 0.179 there the wall would have to keep that
  light, which is the glowing vault again, or the lit air would have to be thinner, which is not this card's.

- **A monster in three dark places, with the mood, `r_rt_live` and `r_rt_adapt` all on against all three off.** The
  places and the measure are those of [TASK433](TASK433.md): one picture with a soldier and one without; the pixels that
  differ by more than 6 of 255 are the soldier; over them the mean difference between the two pictures, and the same as a
  share of the light there (the difference over the sum). Ray traced at 1280x720, no scaler, the mean of three runs:

  | place | share, off | share, on | difference, off | difference, on | behind the soldier, off to on |
  | --- | --- | --- | --- | --- | --- |
  | the hall of `base1` (`92 -424 25`, yaw 105) | 0.63 | 0.55 | 14.6 | 22.4 | 16 to 32 |
  | `base1`, before lamps (`1184 416 -31`, yaw 210) | 0.56 | 0.53 | 16.7 | 31.6 | 20 to 48 |
  | a corridor of `jail1` (`-2928 -560 49`, yaw 0) | 0.63 | 0.57 | 11.5 | 16.2 | 12 to 22 |

  The share is lower by 0.08, 0.03 and 0.07. The cause is that the dark is lifted for the soldier too, by about half.
  The difference in the picture's own values grows by half, by nine tenths and by two fifths, since the wall behind the
  soldier gets about twice as bright. On the pictures the soldier is a dark shape in both, and with all three on the
  outline is easier to read, most of all in the corridor of `jail1`. That is why it is left so; the owner has not
  judged it.

- **`r_hdr 1`.** Drawn once: the window room with the switches above, on a display that reports a headroom of 2
  (`r_hdr_headroom`; `r_hdr_peak` 4). The picture that `screenshot` writes is the same room: against the one without
  `r_hdr` the mean difference is 2.3 of 255, where two drawings with `r_hdr 1` differ by 0.9. The walls are the same to
  the digit (64/60/55 and 60/44/30); the hand is greyer (76/64/62 against 78/57/50), and why was not looked into. What
  the display shows above white cannot be read from a file and was not judged.
- **The arithmetic** has `tests/metal/rm_mood_test.c` (18,973 checks) and thirty-two mutants of the header in
  `tests/check-ref-metal.sh`, each refused.
- **The moving lights**: `tests/metal/rm_rtdirscene_test.c` sends an explosion, a shot and a laser through
  `RM_RTDir_View` without the mood and at 0.75, and holds the strength and the reach of each; eight mutants of
  `rm_rtdirscene.c` in the same check.

## What is open

- The monster of `demo2` frame 308, above: lower by 0.133, and a model's brightness does not mend it.
- The hall's measure moves from run to run (0.041 to 0.201 without the mood); the table gives the mean.
- With `r_hdr 1` the hand is greyer than without; the cause is not known.
- The hall's soldier reads because it is darker than its wall, at about 12 in 255: a dark shape, with little of its
  own detail. Whether monsters should be the darker shapes is the owner's to say; the number is `MTL_MOOD_MODEL_DIM`.
- Models are dimmed without `r_rt_live` too, where the walls lose nothing. Items, the weapon and a traced model's
  glowing parts are dimmed with the monsters: all go through the one table.
- The vault of `demo2` frame 248 is dark, and olive-brown more than cold: it is the colour of its rock under a light
  without warmth.
- Outdoors (`demo1`, frame 632) little changes, and the stone is still red-brown: the sky is not the one warm thing
  there.
- The knee of the returned light is a number in the light's own units, after `r_rt_live_scale`: a player who raises
  that setting moves more light over the knee.
- With `r_detail 1` nothing was judged, for the reason above the table.
- Speed was not measured. The pass copies the view and draws it once more.
- There is no line in the menu for the strength; it is a setting of the console.

## How the pictures were made

A window of 1280x720, no sound, one game at a time, `r_presentation 3`, `r_metalfx 2`, `r_metalfx_scale 0.5`,
`r_bloom 0.6`, `r_rt_live 1`, `r_rt_air 1` (density 1.5, strength 2), `r_rt_adapt 1`, `r_rt_denoiser 2`, `r_detail 0`,
`r_rt_mood` 0 or 1 and `r_rt_mood_strength` named. The places: the map, `setviewpos`, a monster put there by an entity
file of the run's own, 250 frames of waiting, `screenshot`; for the contrast the game is paused after ten frames, so
the soldier stands as it was put. The demo frames: the pin harness (`pins_dir`, `pins_capture 4`, `pins_record`,
`pins_seed 1`, `+demomap`), which reads no configuration. The byte comparison: the same harness with `r_metalfx 0` and
every switch named on the command line.
