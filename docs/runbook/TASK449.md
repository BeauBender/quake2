# TASK449: a monitor is dark glass with a bright display

`r_screens 1` makes the monitors of the first two units, in the look *Ray traced*,
what they are: a pane of dark glass with a display that shines by itself. It is
off by default, and off is the picture as it was, to the byte.

## What is drawn

- **The display** is the texel's own colour and does not take the room's light:
  a text is as bright in a dark corner as under a lamp. It keeps a range: a
  texel as bright as a terminal's text is 1.2 times as bright as it was
  painted, a dimmer one less than that and a brighter one more (the power 0.6
  of how much dimmer or brighter), and what would pass white is held there in
  its own colour. So dim rows stay dim and the display is no flat sticker.
- **The glass** round it, where the picture is dark, is nearly black and cool,
  (0.012, 0.014, 0.018) of 1, never quite black. A fifth of the brightness of
  the game's own picture stays in it as a trace, so the glare that the artist
  painted into a tube is still faintly there and the pane is no hole. What it
  mirrors is TASK450's (`r_rt_glass`).
- **The frame** is the wall it was and is lit by the room.
- **A shot** (`r_marks`) cracks the glass. A mark's bare metal or a burn's glow
  would shine by itself there, since the pixel is the display's own light, and
  on black glass a dent was taken for a hole and not drawn. So on the glass a
  bullet leaves a small star: fine cracks from where it hit, and between them
  the dead spot, where the display is out. A blast leaves longer cracks, which
  run on over the glass as far as its mark reaches, a second, shorter set
  between them, and its soot dims the display. The display only loses light.
  A crack is its pale broken edge, 6.5 times the unlit glass (0.09 of 1 at the
  most): a dark line on a lit sign, and just seen on black glass, where a
  darker place could not be. It is not lit by the room. The frame takes the
  mark of a wall, as it did, and with `r_screens 0` nothing is changed. The
  rule is `mtl_mark_glass` of `common/mtl_marks_math.h`; the shape is judged
  by eye.
- **The halo** (`r_bloom`) takes the display: the screen is drawn into the
  halo's picture with its display alone, black where the glass is dark and
  round the glass.

Between glass and display there is no step: a texel whose brightest colour is
under 0.26 of 1 as it is uploaded is glass, one over 0.42 is display, and
between the two they are mixed. The rule is `mtl_gb_screen` of
`common/mtl_gbuf_math.h`, the same text for the shader and for the host test.
Its numbers are for textures as the renderer uploads them, with
`gl1_intensity 2` and the gamma table: a texel is about twice its palette
value there.

## How it is made

- `rm_screens.c` holds the table: a row for each picture, with its name, the
  size and the sum of its `.wal`, and the rectangles of the glass in texels,
  written by hand from the picture. A frame of an animated chain is a picture
  of its own with a row of its own, so a screen that changes its picture or
  blinks is right in every frame, and a broken one without a row keeps today's
  look.
- When a wall's picture is loaded, `RM_Screens_Its` (`rm_detailscene.c`) reads
  the `.wal` of that name. It is a screen only when the file has the row's
  size and sum and the picture that is drawn is that file's own, or one made
  from it (`upscale_textures`, `r_retexturing`): the mean difference of their
  colours is at most 12 of 255, as for a wall's detail. A mod's picture of the
  same name is left alone.
- A sum can be forged. So after the sum has matched, the header is still read
  as any file's: it must say the row's width and height, and all of the first
  picture must be inside the file (`IMGSIZE_BodyFits`, as `wal.c` has it), or
  nothing of the file is read. The corners of the glass are held inside the
  picture.
- A draw of a screen takes the pipeline of a wall's detail (TASK432), which
  has the draw's own block of numbers: the rectangles go where the rivets of
  a wall go, as pairs of corners, and the block's `on` is 2
  (`MTL_GB_SCREEN`). Without `r_detail` a picture of one texel stands for the
  detail's pictures. The struct `rm_detail_t` is as it was.
- Inside a rectangle the pixel's colour is the rule's and its material is
  `MTL_GB_MAT_GLASS` (6). The resolve returns the colour alone for a material
  it does not know, and the traced passes test for `MTL_GB_MAT_WORLD`, so
  nothing lights the glass and no shadow or ambient occlusion falls on it.
  The number is the mark that a later pass can test.
- For the halo the screen's surface joins the chain of what gives light, and
  is drawn there with a picture of its display alone, made from the `.wal`
  the first time (`RM_Screens_Light`).

Only *Ray traced* has it (`RM_RTDir_Active`), in a view that draws the G-buffer,
and not with `r_fullbright`. A face that the map draws see-through
(`SURF_TRANS33`, `SURF_TRANS66`) is not in the G-buffer and stays as it is: in
`base3` some faces of `comp10_1`, `comp5_2` and `comp3_8` are such.

## The screens with a row

Found by drawing every wall texture that `base1`, `base2`, `base3`, `train`,
`bunk1`, `ware1` and `ware2` use, 528 of them, and looking at each. The
rectangle is the glass, in texels from the top left; the second corner is the
first texel outside it.

| texture | picture | glass |
| --- | --- | --- |
| `e1u1/+0comp10_1` to `+4comp10_1` | 64x64, five frames | (0,3) to (64,37) |
| `e1u1/comp3_1` | 64x64 | (0,3) to (64,37) |
| `e1u1/comp3_3`, `comp3_8`, `comp5_2`, `comp5_3` | 64x64 | (2,8) to (62,55) |
| `e1u1/comp3_4`, `comp3_7`, `comp5_4` | 64x64 | (2,8) to (62,31) |
| `e1u1/basemap` | 256x128 | (2,5) to (190,122) |
| `e1u1/+0cgrate1_1`, `+1cgrate1_1`, `+0cgrate2_1`, `+1cgrate2_1`, `+0cgrate3_1`, `+1cgrate3_1` | 64x32, two frames each | (11,9) to (54,22) |
| `e1u1/cgrbase1_1` | 64x64 | (11,9) to (54,22) |

21 rows. The second unit's maps use the same pictures. Outside the glass the
frames of a chain do not differ by one texel, so one rectangle holds for all of
them.

**Left out, and why.** They keep today's look.

- `e1u1/comp1_1`, `comp1_2`, `comp2_1` and `e1u2/comp1_1`: grey read-outs
  with a glare streak painted across them; as glass the streak is what would
  shine.
- `e1u1/comp3_5`: a console of keys; `comp3_2`, `comp4_*`, `comp2_3`,
  `comp2_5`, `comp1_4`, `comp1_5`, `comp1_7`: machinery with small lamps, no
  screen.
- `e1u1/+0comp11_1` and its frames: a strip of lamps.
- The painted signs (`endsign*`, `exit1`, `fusedr2`, `kcsign4`, `metal11_3`,
  `metal11_4`, `keysign1`, `train1_8`) and the buttons (`btactmach*`,
  `doorswt*`, `laserbut*`): no glass.
- `broken*` and `damage*`: a broken screen has no row on purpose.
- The grid at the right of `basemap`: it is part of the frame.

## What was seen and measured

On an M6, 2027-01-01. Nothing was timed.

**Off is the picture as it was, and on changes *Ray traced* alone.** Every
30th frame of `demo1` at 640x480 (23 frames), with guns, models, lights and
particles and a fixed seed, the renderer before this change against this one:

| look | the old one twice | old against `r_screens 0` | `r_screens 0` against `1` |
| --- | --- | --- | --- |
| *Stock* | 23 equal | 23 equal | 23 equal |
| *Enhanced* | 23 equal | 23 equal | 23 equal |
| *Retro* | 23 equal | 23 equal | 23 equal |
| *Ray traced* | 23 equal | 23 equal | 14 equal, 9 differ |
| *Ray traced* with the scaler at half size, the denoiser and the five traced effects | 23 equal | 23 equal | 7 equal, 16 differ |

The nine frames that differ are those with a screen in view, which is the
control: the demo does show screens. With the scaler every frame from the
first screen on differs, since the scaler keeps what it saw.

**As bright in the dark as in the light.** The plan `comp3_4` stands in a lit
room of `base2` and in a corner without light. The mean colour of the
brightest fiftieth of the picture's middle, from 100 units, of 255:

| | before | after |
| --- | --- | --- |
| the lit room | 113, 58, 31 | 144, 77, 42 |
| the dark corner | 77, 59, 43 (the wall beside it; the plan is not to be seen) | 146, 79, 42 |

The two places differ by 2 of 255 after, which is the two views' own
difference. With the scaler at half size and the denoiser they are 142, 76, 41
and 142, 78, 42. The host test has the rule itself: the resolve gives the
glass's colour back for every light of the room.

**The pictures,** before and after from the same place, in `base2`, `base3`
and `ware2`, in *Ray traced* alone and as the menu writes it:

- A terminal's text, a chart, the ship's plan and the map of the base shine by
  themselves; in a corner with no light the plan was not to be seen and is
  read now.
- The glass is nearly black and slightly blue against the warm rooms. Its
  edge is a straight line of the texture's own texels, as hard as the
  texture is coarse.
- In a room without any light the display stands on a console that stays
  black: nothing of the room is lit by it (`r_rt_screens` does that, TASK455).
- Up close the display is as coarse as the game's picture (TASK452).

## The tests

`tests/unit/test_rm_screens.c`: the table is sound and every frame of a chain
has a row; a mod's file and a mod's picture are told from the game's; a header
that names a picture outside its file, or of another size, reads nothing, also
when the sum is the game's; what a draw is told; the glass is dark, cool and
never a hole and the display bright with its range; the glass takes no light
of the room; the halo's picture is the display alone.
`tests/unit/test_rm_detailscene.c` has the scene: nothing is told and nothing
made until `r_screens` is on in *Ray traced*, a mod's picture is left alone,
and a wall's detail and a screen beside each other.
`tests/check-ref-metal.sh` builds the first of them alone and refuses 16
mutants of the rule, each by the check that is its own.

## Measured again with the other tickets

Made on the branch that holds all of these tickets, *Ray traced*. A step is the mean change of a picture to the next, in
levels of 255. Where a run with the setting off was made twice, the two were the same to the byte.

- **The halo takes the display** (base2, a terminal), `r_bloom` from 0 to 1. With `r_screens 1` the display's mean goes from
  60 36 26 to 120 60 43 (red, green, blue) and the ring above it from 7 5 3 to 54 22 15. With `r_screens 0` neither
  changes. The glow is strong: it veils the signs.
