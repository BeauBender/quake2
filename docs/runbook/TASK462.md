# TASK462: a window mirrors the room

`r_rt_windows`, off by default and not saved. In *Ray traced* with `1` the glass
of a window mirrors the room on the viewer's side: faintly from the front and
nearly all of it along the glass. It is one more still mirror in the pass that
draws the water's reflections (`r_rt_water 1`, its world-space kernel,
`r_rt_water_hits 1`, both as the look has them), so it shows what still water
shows: the room and the sky, monsters with `r_rt_mirror_models 1`
([TASK442](TASK442.md), [TASK459](TASK459.md)), the player with `r_rt_body`
([TASK448](TASK448.md)) and the fire of `r_burst 1` ([TASK457](TASK457.md)).
Off is the picture of before to the byte, and *Stock*, *Enhanced* and *Retro*
are the same at any value.

## Which faces are glass

The maps of the game were read for faces that are see-through (33 or 66 in
100) and no liquid. There are 38 pictures on such faces in 37 maps. The
pictures were looked at one by one: 24 are the glass of a window, and the
table `rtw_glass` of `rm_rtwater.c` holds their names, nothing else:

`e1u1/wndow0_1`, `e1u1/wndow0_3`, `e1u1/wndow1_2`, `e1u2/brwind5_2`,
`e1u2/window4_2`, `e1u2/wndow1_2`, `e1u3/wndow0_3`, `e1u3/wndow1_2`,
`e2u2/window4_2`, `e2u2/wndow0_1`, `e2u2/wndow1_1`, `e2u2/wndow1_2`,
`e2u2/wndow1_8`, `e2u3/window1`, `e2u3/window5_1`, `e3u1/window1`,
`e3u1/window4_1`, `e3u1/wndow0_3`, `e3u2/window4_1`, `e3u2/window4_2`,
`e3u2/window6_1`, `e3u2/wndow1_2`, `e3u3/windowc1_7`, `e3u3/wndow1_2`.

The other 14 are not glass and stay out: the screens `e1u1/+0comp10_1`,
`e1u1/comp3_6`, `e1u1/comp3_8`, `e1u1/comp5_2`, `e3u1/citycomp1`,
`e2u3/mont1_3`, `e2u3/mont1_4` and `e2u3/mont1_4tr`; the laser light
`e2u1/lsrlt1`; `e3u1/black`; the crystal `e3u1/glocrys_1`; `e3u2/block1_7`;
and the coloured fields `e3u3/color1_2` and `e3u3/color1_5`.

A face is glass when it is see-through, neither a liquid (no warp) nor sky, and
its picture's name is in the table (`rm_rtw_glass`, any letter case, with or
without the file's kind). A see-through model is no face of the map and is
never asked. Twenty maps have such faces, 1254 in all: `base1`, `base3`,
`biggun`, `boss1`, `boss2`, `city3`, `command`, `fact1`, `fact2`, `fact3`,
`hangar1`, `hangar2`, `jail1`, `jail5`, `lab`, `mine1`, `q2dm3`, `space`,
`ware1` and `ware2`. `base2` has no window.

## How a pixel of glass gets its mirror

- **The scene** (`rm_rtwaterscene.c`). `RM_RTW_Windows` is true with the
  setting on in *Ray traced*. Then, when the shading records of the map are
  built, each triangle of a glass face gets a word in its record
  (`MTL_RTW_SF_GLASS`) and the list of those triangles goes to the back end.
  With the setting off, in another look, or when the pipeline cannot be made
  (the log says `ref_metal: r_rt_windows is off: ...` once), no record has the
  word and nothing is handed over: the pass is the one of before. A map with
  glass and no water runs the pass for the glass.
- **The marks** (`rmb_rtwater.m`). The glass triangles are drawn as marks after
  the water's, so the pass looks at their pixels.
- **The kernel** (`rm_rtw_ws_px`). The eye's ray asks `mtl_rtw_eye_step_at`
  with the record of the face it met: the first glass face stops it and is the
  pixel's mirror, as the first water does. A pane is still: no ripple, no
  second round for figures or fire. The ray that it mirrors is the water's
  own. The class of the pixel says glass (`MTL_RTW_CLASS_GLASS`).
- **The face** (`rm_fragment_rtw_trans_glass`, and
  `rm_fragment_rtw_trans_refract` with `r_refract 1`). Where the class says
  glass and the fragment is the face that the kernel found (by its distance, as
  for water), the fragment's colour and alpha are the pane's
  (`mtl_rtw_glass_mix`); every other fragment is the stock colour. The
  pipeline with that function is used only while glass is handed over.

One pixel has one mirror: the eye's ray stops at the first pane, and a face
farther away (the pane's own far side 8 units behind, a second pane) fails the
test of the distance and is drawn as before. So two panes in a row do not
double the picture. No place with two panes in a row was found in the maps
that were judged; the rule is held by its test (`mtl_rtw_is_trans_water` with
the glass's class, 1 unit apart yes, 8 units apart no).

## How much the pane gives back

One face of glass gives back F of the light by Schlick's rule,
F = F0 + (1 - F0) (1 - cos)^5, and a pane has two faces, which together give
back 2 F / (1 + F) (`mtl_rtw_glass_part`). F0 is 1/39, the number with which
the pane gives back exactly a twentieth from the front, as the ticket asks
(window glass has 1/25 a face and 1/13 a pane).

| angle from the pane's normal | one face | the pane, part of the light | the mirror's number is times | what is behind is times |
|---|---|---|---|---|
| 0 (from the front) | 0.0256 | 0.0500 | 0.224 | 0.975 |
| 45 | 0.0277 | 0.0540 | 0.232 | 0.973 |
| 60 | 0.0561 | 0.1062 | 0.326 | 0.945 |
| 70 | 0.1458 | 0.2545 | 0.504 | 0.863 |
| 80 | 0.4011 | 0.5725 | 0.757 | 0.654 |
| 85 | 0.6432 | 0.7829 | 0.885 | 0.466 |
| 90 (along the glass) | 1 | 1 | 1 | 0 |

The part is a part of light, and a number of the picture is the root of its
light, as the glass of a monitor has it ([TASK450](TASK450.md)). So the
mirror's number is times the root of the part (`mtl_rtw_glass_mirror`) and
what is behind the glass, the face's own tint included, is times the root of
what is left (`mtl_rtw_glass_through`). The two are added. A first build
rooted the sum of the squares instead: over a dark room that lays a flat veil
and takes the contrast of what stands behind the glass, so it was dropped.

**The dirt.** The pictures of the game's windows are streaked. Where a texel
of the face's own picture is lighter or darker than the picture's mean (its
smallest mip), the mirror is dulled: by nothing at the mean, by half
(`MTL_RTW_GLASS_DIRT`) from 0.12 of the range away (`MTL_RTW_GLASS_STREAK`),
`mtl_rtw_glass_clean`. It dulls the mirror alone, never what is behind, and it
is the face's picture, so it stands still on the pane.

## Measured

All in *Ray traced*, 1280x720, with `r_rt_body 2` and `r_rt_mirror_models 1`,
from recorded scenes played with a fixed step.

- **From the front** (`base1`, the pane beside the start, seen from its other
  side with a lamp on the wall behind the eye). The lamp reads 240 red and 125
  green where it is looked at. Its image in the pane adds 38.8 red and 20.7
  green over 0.975 of the picture without it: 0.16 of the lamp's number in both
  channels, 2.6 in 100 of its light, under the twentieth; the rest of the 0.224
  is the dirt of that place. At 80 degrees no lamp was in a pane to be
  measured: the 0.57 there is held by the rule's test and the shader's line.
- **Behind the glass.** A flyer behind the pane, from the front, in three
  maps: `base1` (the pane beside the start), `base3` (the pane at -312 -685
  -187) and `jail1` (the pane at -704 -1016 80). What the flyer adds to the
  picture (the mean difference to the same picture without it, over the
  middle of the view, where the pane is) with the setting on, as a part of that with it off: 0.976, 0.996 and 0.978.
- **The body, the monsters.** On against on with `r_rt_body 0`: the pane
  differs where the player's image stands, from the front and at 45 degrees.
  On against on with `r_rt_mirror_models 0`: it differs where the soldier's
  image stands, from the front and at 60 degrees.
- **A burst** (`r_burst 1`) before the pane: its fire is in the glass in the
  frames while it burns, and the player's image, lit by it, stands out.
- **Both sides.** From the room behind `base1`'s pane the lamp of that room
  is in the glass, over the soldier who stands on the other side.
- **A walk past the pane and a turn before it**, 371 frames at 1/60 s, off,
  off again and on. Step is the mean change of a pixel's three colours from
  one frame to the next, in levels of 255; blink counts the pixels that leave
  by more than 24 levels of lightness and are back within 8 in the next
  frame, in a million. Off and off again are equal in all 371 frames of every
  row.

| | step, off | step, on | largest step, off | on | blink, off | on | largest blink, off | on |
|---|---|---|---|---|---|---|---|---|
| default denoiser | 1.744 | 1.773 | 2.887 | 2.938 | 122 | 116 | 1038 | 1023 |
| MetalFX's denoiser, half size | 1.583 | 1.619 | 2.803 | 2.871 | 94 | 91 | 623 | 630 |
| temporal scaler, half size | 1.447 | 1.465 | 2.557 | 2.592 | 70 | 66 | 654 | 652 |
| default denoiser, `r_refract 1` | 1.712 | 1.741 | 2.843 | 2.892 | 108 | 102 | 954 | 943 |
| MetalFX's denoiser, `r_refract 1` | 1.522 | 1.560 | 2.673 | 2.748 | 71 | 69 | 620 | 614 |

  The largest gain of one step from off to on is 0.086. The steps are a little
  larger because the pane now holds a second picture that moves with the eye;
  nothing blinks more, and no trail or band was seen in the frames.
- **Not glass.** Four scenes before faces that are not glass, in maps without
  a window, on against off: `mine2` (laser light), `city1` and `jail2`
  (screens), `base2` (water): 38 frames, none differs. The places were chosen
  by a tool from the maps' faces and not looked at.

## Off is off

Every 30th frame of `demo1` (23 frames) and `demo2` (21), 640x360, byte by
byte against the build of the branch this one was last merged with:

| | `r_rt_windows 0` | `r_rt_windows 1` |
|---|---|---|
| *Stock* | 23 and 21 the same | 23 and 21 the same |
| *Enhanced* | 23 and 21 the same | 23 and 21 the same |
| *Retro* | 23 and 21 the same | 23 and 21 the same |
| *Ray traced* | 23 and 21 the same | (the look that changes) |

The two demos run in `base2` and `waste2`, which have no window, so *Ray
traced* with `1` is the same there too: 23 and 21 frames.

Before a window, two recorded scenes at `base1`'s pane (from the front and at
60 degrees, 1280x720, every 8th frame, 4 frames each), against the same build:

| | `r_rt_windows 0` | `r_rt_windows 1` |
|---|---|---|
| *Stock* | 4 and 4 the same | 4 and 4 the same |
| *Retro* | 4 and 4 the same | 4 and 4 the same |
| *Enhanced*, at 60 degrees | 4 the same | 4 the same |
| *Enhanced*, from the front | 4 the same, or 2 (see below) | 4 the same, or 2 |
| *Ray traced* | 4 and 4 the same | all 8 differ (the look that changes) |

*Enhanced* from the front has two pictures of its own in this scene, in the
build that this one started from too: of 8 runs of that build 6 differ from
its first in two frames (by 5 levels of 255 at most, a mean of 0.02), and so
do runs of this build with `0` and with `1`; a run with `1` was also equal to
the first. The setting does not choose between the two. Where they come from
was not traced.

## The pictures

They are made from game data and are not in the repository. The sheet
(`owner.png`) has seven pairs at 1:1, off left and on right: `base1`'s pane
from the front, at 60, 70 and 80 degrees, from its other side, with a burst
before it, and `base3`'s pane from the front with a flyer behind it. The film
(`film.mp4`, 6 seconds) is the walk and the turn of the table above, off left
and on right.

## What differs from the ticket's words

- The ticket names a window of `base2`. That map has none; `base1`, `base3`
  and `jail1` were used.
- Dirt "toward the frame" is not built: the shader does not know where on its
  face a fragment lies. The dirt is the streaks of the face's picture alone.
- `tests/unit/test_optimize.c` and `rm_surf.c` did not need a change: the
  test reads the settings out of the source and fails on one that the speed
  measurement does not hold, and the faces are drawn where they were.

## The tests

- `tests/metal/rm_rtglass_test.c`, `test_window`: the eye's step, the record's
  word, the part by the angle (a twentieth from the front, at least half at 80
  degrees, never more toward the front), the dirt, the two roots, the mix
  against the stock blend for three alphas, three pictures behind and every
  pair of weights, the class, the distance.
- `tests/metal/rm_rtwater_test.c`, `test_glass`: the table's 24 rows, the 14
  pictures that are not glass and names that nearly match, the flags, and the
  list of glass triangles from the surface records.
- `tests/check-ref-metal.sh`: 16 mutants of the rules, each refused by its own
  check, and 18 lines that put the rules to use, held by text and count.
- `scripts/pins.sh`: the message `r_rt_windows is off` fails a render pin.

## Left as it is

- Glass on a part that moves (a door, a lift) is marked where the part
  rests, so it mirrors only while it stands there. The panes of the judged
  maps do not move.
- A pane that breaks was not run. By the code its faces leave the traced
  scene with its entity and the marks then find no glass.
- The mirror has the size and the blur of the water's pass.
- With `r_rt_water 0` or `r_rt_water_hits 0` there is no mirror in the glass.

## What still looks wrong

- From the front the mirror is weak, as the ticket's number makes it: in a
  dim room a soldier's image is two levels of 255 and only the sky, a lamp and
  a burst read. At a slant it is plain.
- A burst's fire from the front is a dull olive patch: a twentieth of the
  light of a flame that the picture holds at its brightest number.
- At 60 to 70 degrees the pane over a dark room looks milky: the image of a
  dim wall is an even veil, and the face's own grey stays under it.
- The image of the sky through the hole in `base1`'s wall has a yellow band at
  its top where the sky itself has it at the bottom. It was not traced whether
  that is the lower sky as the pane sees it or an error of the mirror.
