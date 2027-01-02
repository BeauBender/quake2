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

