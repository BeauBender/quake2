# TASK455: a monitor lights what stands before it

`r_rt_screens 1`, with `r_screens 1`, gives each monitor of the game a weak
light in the look *Ray traced*: its own frame, the floor at its foot and
whoever stands there are seen in the colour of its display. Before, the display
shone (TASK449) and the console round it was black. It is off by default, and
off is the picture as it was, to the byte.

## What gives light, and how much

- **Which screens.** A wall of the world whose picture has a row in
  `rm_screens.c` and is the original game's (TASK449's test). A wall that the
  map marks as a light itself (`SURF_LIGHT`) is one already and is left out, so
  nothing is counted twice; so is a see-through one, which is not drawn as
  glass. A broken screen has no row and a dark picture has no display: neither
  gives any light.
- **The colour** is the mean of the glass, with the display as bright as it is
  drawn and the dark glass at nothing (`rm_screenlight_glow`). A page of text
  gives more than a chart with four lines.
- **Where from.** Each pane has two kinds of light, points before the glass
  with the falloff of the map's own lights, so the trace has one rule for both:

  | for | before the glass | reaches | bright |
  | --- | --- | --- | --- |
  | its frame | 6 units | 44 units | 4.0 |
  | the floor and who stands there | 12 units | 104 units | 2.3 |

  A larger pane is cut in parts, three a side at most, and is brighter as its
  side and not as its area, or the map of the base would be a lamp.
- **A weak light stays weak.** The room's exposure and its adapted brightness
  (`r_rt_adapt`) are taken out of it, so it is as bright as its display in every
  room. Without that a dark hall, which is shown brighter, would have had an
  orange glow.
- **A screen that changes** lights as its picture does: two pictures a second,
  each reached in a quarter of a second, so a sign that blinks fades and the
  room does not jump. It is a function of the time alone.

`r_rt_screens` is the strength, `0` to `4`; `1` is the light as it is judged
here.

## What was tried first

- The light of a true glowing surface, one over the square of the distance. It
  burnt an orange spot into the wall beside the plan in `base2` and into the
  ledge over the terminals of `base3`, while floor and soldier stayed black.
- One point a pane: the frame or the floor, never both.

## How it is made

- `rm_screenlight.c` is the arithmetic, plain C: the mean of a display, the
  pane cut out of the face's polygon with its lights, a style that is free, the
  fade. What a map says is checked before it is used: vectors that are no
  numbers, a picture that repeats more than 32 times along a face and a face
  with more than 64 corners give no light.
- `rm_screenlightscene.c` goes through the world's faces the first time a view
  shows the effect, and puts the lights after the map's own in the same buffer,
  at most 512. The view then counts them in (`nlights`).
- **What does not read them:** the exposure's fit, which ran before; the light
  in the air (`r_rt_air`) and the returned light (`r_rt_live`), which are given
  the map's own count (`rmb_rtdir_set_room`); and *Enhanced* when it borrows the
  trace.
- The colour goes through the table of the lightstyles, in a style that no
  light of the map has (`rm_screenlight_style`), written for each view. So a
  light that the server switches moves no screen, and a screen moves no light.
  A map that uses all 255 gives its screens none.

## What was seen and measured

On an M6, 2027-01-01. Nothing was timed.

**Off is the picture as it was, and on changes *Ray traced* alone.** Every
30th frame of `demo1` at 640x480 (23 frames) with a fixed seed and
`r_screens 1` in every run, the renderer before this change against this one:

| look | the old one twice | old against `r_rt_screens 0` | `r_rt_screens 0` against `1` |
| --- | --- | --- | --- |
| *Stock* | 23 equal | 23 equal | 23 equal |
| *Enhanced* | 23 equal | 23 equal | 23 equal |
| *Retro* | 23 equal | 23 equal | 23 equal |
| *Ray traced* | 23 equal | 23 equal | 8 equal, 15 differ |
| with `r_rt_live`, `r_detail`, `r_marks`, `r_md5` | 23 equal | 23 equal | 8 equal, 15 differ |
| with `r_rt_air`, `r_bloom`, `r_detail`, `r_marks`, `r_md5` | 23 equal | 23 equal | 8 equal, 15 differ |
| with the scaler at half size | 23 equal | 23 equal | 2 equal, 21 differ |
| with all of these, the denoiser and `r_rt_adapt` | 0 equal | 0 equal | 1 equal, 22 differ |

- Eight frames are equal with the light on: a view that no screen's light
  reaches does not change by a byte. With the scaler every frame after the first screen
  differs, since the scaler keeps what it saw.
- **The last row proves nothing about off.** With all of it on, the old
  renderer does not draw the same picture twice. Four runs of each, compared in
  pairs: the old one against itself differs by up to 28 of 255 in a value and
  moves the mean of a frame by up to 5.5; old against off by up to 40 and 5.4,
  and off against itself by up to 36 and 4.1. One of the four off runs stands
  out in all its pairs, also those with the other off runs. The rows above it
  have every effect of the last one but the denoiser and `r_rt_adapt`, and
  there off is equal.

**The map that was measured, base2, is not brighter as a whole.** In *Ray traced* the mean of a frame rose by
0.05 of 255 over the 15 frames that differ but one, by at most 0.16, and by
0.73 in that one, where a dark floor right before the player is lit. With
`r_rt_adapt`, which follows the brightness of the view, the pictures vary too
much from run to run to say.

**The pictures,** before and after from the same place, in *Ray traced* alone
and with all effects on:

- The plan in the corner of `base2` that has no light: the console was a black
  hole round its display. Its red frame is seen now, and the
  floor at its foot and the wall beside it have a little of the plan's orange.
- A soldier before it has a little of the light on his arms and his gun, and his
  back stays black.
- The terminals of `base3` light the ledge over them and the desk under them.
  The room from its door is as dark as it was.
- The chart is weak on purpose: four lines on a dark pane light the edge of
  their frame and hardly the floor.
- With all effects on the rooms are brighter, and the light is then seen on the
  frame and little elsewhere.

**What is still wrong.**

- The wall right beside a console gets more of the light than the floor, and a
  ridged wall shows it as an orange edge. The pipes behind the ship's plan in
  `base3` have such an edge at their foot.
- On a soldier the light is so weak that it is easily missed.
- The light is made of points, so it has no soft shadow: a soldier's shadow on
  the floor has a hard edge.
- A screen on a moving part of the map (two on `train`) gives none, since the
  lights are the world's.

## The tests

`tests/unit/test_rm_screenlight.c` has the arithmetic: dark glass gives
nothing; every light stands before its glass; the frame, the near floor and a
soldier are lit, each between two bounds, and his back, the other side of the
wall, the far wall and the floor down the corridor by exactly nothing; a large
pane is no lamp; a picture that repeats, is scaled or cut; what any map can hold;
a style that no light has; a fade without a jump.
`tests/unit/test_rm_screenlightscene.c` has the scene: a wall that the map
marks as a light, a see-through and a dark one give none; the map's own lights
stay as they are; the exposure is taken out; the bounds; the switch.
`tests/check-ref-metal.sh` builds the two alone and refuses 14 mutants, each by
the check that is its own.

## Measured again with the other tickets

Made on the branch that holds all of these tickets, *Ray traced*. A step is the mean change of a picture to the next, in
levels of 255. Where a run with the setting off was made twice, the two were the same to the byte.

- **base3, 16 places with a turning view** (379 pictures, `r_screens 1`), `r_rt_screens` from 0 to 1: 290 pictures are the
  same to the byte. The mean light of all goes from 23.98 to 24.09 of 255, and the most that one picture changes is 0.87.
