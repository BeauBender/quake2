# TASK452: a monitor's display is sharp up close

The game's monitors are pictures of 64 by 64 texels, and a terminal's line of
text is a bar three texels high. From across a room that reads as a screen;
at arm's length it is a few coloured squares. `r_screens_sharp 1` gives each
screen of TASK449's table a larger picture of its display, made from the
player's own texels when the screen is first seen. It is off by default, it
works only where `r_screens 1` makes the screens glass (the look *Ray
traced*), and off is the picture as it was, to the byte.

## What is drawn

- **A line of text is a line of signs.** Where the game's picture has a run
  of lit texels in a place that stands for text, there is a run of small
  signs of the same colour and the same length. A sign is a few straight
  strokes on a lattice of five by seven points, drawn by us: 30 wide ones and
  4 narrow ones, none of them a letter of an alphabet. Which sign stands in a
  cell follows from the cell's place in the picture and from nothing else, so
  the five frames of the terminal whose text runs have the same signs
  wherever they have text, and a cursor that blinks does not change the word
  beside it. A stroke has a faint light round it, as a tube's has: 0.35 of
  the stroke's own at its edge, none a third of the cell further out and none
  at the cell's border.
- **A bar, a plan, a map or a crest is the same one with a clean outline.**
  What is lit keeps its colours; its edge is hard, the steps of a slope are
  one line, and a corner is cut, as the corners of the base's signs are. The
  last doubling of the outline is plain, so an edge keeps a tooth of one
  sixteenth of a texel and is no smooth curve.
- **The glow stays soft.** The glare that is painted into a tube, and a faint
  line by itself, are drawn as softly as the game draws them.
- **A raster and dead spots.** The display has four lines to a texel, which
  take up to 0.3 of the light between them, and one colour for each cell of
  that raster. One spot in 90 texels of glass is dead, a cell of the raster
  or four of them, in the same places in every frame of a chain.
- **From afar nothing changes.** While a pixel covers up to 0.18 of a texel
  the larger picture is all of the display; from 0.4 of a texel on there is
  none of it in the pixel, which is then TASK449's to the byte. In between
  the two are mixed, so a terminal at three steps is its bars with the signs
  in them. What a pixel covers is the mean of across and down, since the
  sampler takes the long side of a slanted view. The raster is drawn only
  while one of its lines is three pixels of the view high or more, and in
  full from six: it is gone before it could beat with the pixels. The
  picture has its smaller sizes and is read with them, so a walk past a
  screen does not shimmer.
- **Under a scaler it is the frame's pixel that counts.** The menu's *Ray
  traced* draws the view at half the frame's size and lets MetalFX make the
  frame of several views that are drawn a part of a pixel apart. There the
  picture is read as finely as the frame shows it, a size finer than the
  view's own pixels would take; without that a terminal at arm's length was
  half bars. A scaler that has no such jitter, and a view that is only
  enlarged, read it for the view's pixels. The raster always goes by the
  view's pixels.

Nothing is brighter than the game painted it: a sign has the colour of the
brightest texel of its line in its column, and a shape the colours of its own
texels. The glass, the halo and the light of the display are TASK449's and
read the larger picture's colour where it is shown.

## How it is made

- `rm_displays.c` is the C library alone. `rm_display_picture` makes the
  picture of one row of `rm_screens.c`'s table from the texels of its `.wal`
  and the palette: the box round the glass's rectangles, 16 pixels for each
  texel, or 8 for a picture with a side over 64 texels (the map of the
  installation, 128 by 128).
- **Where text is** is a second table there, written by hand from the
  pictures as the glass's rectangles were: for each screen up to eight strips,
  each with the size of a sign's cell in texels and the distance of its
  lines. A texel in a strip is ink when the largest byte of its colour is 48
  or more. Only names and numbers of texels are in the table, no pixel of a
  picture.
- **What is lit** outside the strips is a texel as bright as ink, and a
  dimmer one down to 36 beside such a texel, where the artist smoothed an
  edge; 36 is just over the glare of a tube, which ends at 33. The outline is
  that mask doubled four times (three for the map), all but the last by the rule
  that makes one line of a stair (`rm_display_edges`).
- `rm_detailscene.c` holds the scene's part. A screen's picture is made once,
  in the first view in which `r_screens_sharp` is on and the screens are
  glass: the `.wal` is read again and must be the one of the table (size and
  sum, as TASK449 checks it, and every offset against the file's length
  before that), the picture goes through the same intensity and gamma as the
  light of TASK449, and it is uploaded with its smaller sizes. It is freed
  with the image. A picture that cannot be made is not tried again for that
  image, and the screen is drawn as `r_screens` alone draws it.
- The draw of a screen binds the picture where a wall's detail has its shapes
  and tells the shader its size in four fields of `rm_detail_t` that a
  screen did not use: pixels for each texel in `color` (0: no picture), the
  game picture's size in `tile`, the first texel of the box in `size`, and
  the view's pixels for each of the frame's in `bump` (`RM_GB_PixelScale`
  where `RM_GB_JitterOut` is not zero, else 1). The struct's size and the
  back end did not change.
- `rm_gbuf.metal` has one function, `rm_gb_display_px`, called before
  `rm_gb_screen_px`. The rule for the distance and for the raster is
  `common/mtl_display_math.h`, the same text for the shader and the host
  test.

## What was left out

- The seven signs (`cgrate*`, `cgrbase1_1`) and the map have no strips: their
  lettering is the game's own large script and is only given clean edges.
- A terminal's text that runs is drawn at other places in each frame, so a
  line's signs change as it moves up. Within a frame, and wherever two
  frames have text in the same cell, they agree.
- A sign is as bright as its texels, and it fills a third of its cell. A
  terminal is therefore darker from near than from afar, where the whole bar
  shines: its larger picture holds 0.61 to 0.64 of the light of its texels
  (`comp3_1` 0.76). A plan or a chart holds 0.87 to 0.96, the map and the
  signs 0.97 to 1.01.
- In a slanted view a terminal can be signs at its near side and bars at its
  far side, with the mix between.
- A chart's shaded beam has a lumpy outline: its texels are a soft blot, and
  the outline follows them. Its faint grid is fainter than before.
- Screens outside TASK449's table, and a mod's own picture of one, are as
  before.
- No preset switches it on (#1805).

## Memory and load

A picture is four bytes for each pixel and a third more for its smaller
sizes, uncompressed:

| screen | glass in texels | picture | with its smaller sizes |
| --- | --- | --- | --- |
| a terminal (`+0comp10_1` to `+4comp10_1`, `comp3_1`) | 64 by 34 | 1024 by 544 | 3.0 MB |
| a plan or chart (`comp3_3`, `comp3_8`, `comp5_2`, `comp5_3`) | 60 by 47 | 960 by 752 | 3.7 MB |
| a plan (`comp3_4`, `comp3_7`, `comp5_4`) | 60 by 23 | 960 by 368 | 1.8 MB |
| the map (`basemap`) | 188 by 117 | 1504 by 936 | 7.2 MB |
| a sign (`cgrate*`, `cgrbase1_1`) | 43 by 13 | 688 by 208 | 0.7 MB |

All 21 together are 49.3 MB. A map holds the pictures of the screens it
names, counted from the texture names of the maps of the original game: 19
of its 47 maps name one, the most is `base3` with 16 screens and 39.3 MB,
then `hangar2` with 27.0 MB, `lab` with 25.2 MB and `base2` with 24.0 MB;
`base1` has 3.6 MB. With the setting off nothing is read, made or held.

The pictures of a map are made in the first frame that shows the setting on:
for each screen one read of its `.wal`, its sum, and the picture, which for
`base3` is 7.7 million pixels. How long that frame takes was not measured:
the machine was shared on the day, and no timing was taken. It is one
frame, once a map; the setting is a trial and does not move the work to the
map's load yet.

## What the pictures showed

Before and after were taken in the same places with `r_screens 1`, in *Ray
traced* as the menu writes it and in *Ray traced* alone, at arm's length
(about 45 units), at three steps (about 100) and further: a terminal of
`ware2`, a plan, a chart, the crest and a sign of `base3`, and the map, a
plan and the charts of `base2`.

- A terminal's bars are lines of signs that one would take for a script, in
  the terminal's own orange and red. As the menu writes *Ray traced* the
  whole view is soft, and the signs with it; in *Ray traced* alone they are
  thin and harsh.
- A plan's ships and a chart's lines have a crisp outline with cut corners
  in place of a blur; their shading is the game's. The crest and the map's
  corridors are the same drawings with clean edges.
- At three steps a terminal's signs are still there, dimmer than its bars
  were; at ten steps the screen is TASK449's picture.
- A sign that blinks is the same sign with cleaner edges; its dark frame
  stays dark.
- In four steps of a walk past a terminal nothing jumps: the signs stay the
  same signs in the same places.

## Tests

- `tests/unit/test_rm_displays.c`, with `make test` and built alone by
  `tests/check-ref-metal.sh`, which refuses 17 mutants of the rule by their
  own checks: a screen still sharp from afar, a scaler's frame not counted,
  a raster that could beat, a sign chosen by what the texels hold, a word
  drawn as a bar, a stair left a stair, an edge that moves, the glare taken
  for a shape, a faint line made hard, a dim edge left soft, dead spots that
  differ between two frames, no dead spot, signs that touch, no light round
  a stroke, a draw told the wrong place, the frame round the glass bleeding
  into it, and a sign brighter than the game's texel.
- `tests/unit/test_rm_detailscene.c` has the scene: nothing is read, made or
  told until the setting is on where the screens are glass; the picture is
  made once, freed with its image, and not tried again when it cannot be
  made; the frame's pixels count only under a scaler that takes the jitter
  out.
- Drawn frames, every 30th of `demo1` with a fixed seed and `r_screens 1`:
  the build before this change against this one with the setting off, and
  off against on, in each of the four looks and in *Ray traced* as the menu
  writes it. The counts are in the pull request.
