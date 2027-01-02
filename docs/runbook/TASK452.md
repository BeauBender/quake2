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
  beside it. A word's texel that is left over has a narrow sign. A stroke
  has a faint light round it, as a tube's has: 0.35 of the stroke's own at
  its edge, none a third of the cell further out and none at the cell's
  border.
- **A sign gives the light of the bar it stands for.** The light that a
  cell's texels give through the glass is the light that its sign gives. The
  strokes fill less than half of the cell, so they are brighter than the
  texels were: as bright as that takes, in the colour of the cell's
  brightest texel, up to the glass's white in that colour. The glass holds
  the colour there, so an orange does not turn yellow. What the strokes
  cannot carry is a band under them, at the most half as bright as the
  strokes, as a tube glows round a bright line. A terminal's line, two lit
  rows and a shade, gives 0.97 to 1.07 of its texels' light from right in
  front of it to where it is bars again (the host test, eleven distances).
- **A bar, a plan, a map or a crest is the same one with a clean outline.**
  What is lit keeps its colours; its edge is hard, the steps of a slope are
  one line, and a corner is cut, as the corners of the base's signs are. The
  last doubling of the outline is plain, so an edge keeps a tooth of one
  sixteenth of a texel and is no smooth curve.
- **A shaded blot or beam stays soft.** The two charts (`comp3_8`,
  `comp5_3`) are drawn in blots and a beam that fade into the glass. An
  outline of those follows the texels' steps and made lumps of a straight
  beam, so these two screens get no outline at all: their drawings are as
  soft as the game draws them, and only their labels are signs. The glare
  that is painted into a tube, and a faint line by itself, are soft on every
  screen.
- **A raster and dead spots.** The display has four lines to a texel: a line
  is up to 0.15 darker and what is between two lines as much brighter, so
  the raster takes no light. Each cell of that raster has one colour. One
  spot in 90 texels of glass is dead, a cell of the raster or four of them,
  in the same places in every frame of a chain.
- **A sign while its stroke is seen, the bar from there on.** The larger
  picture says in its alpha how wide the thing is that it draws: a sign's
  stroke (0.4 of a texel in a terminal's line, 0.25 in a caption) and a
  whole texel for an outline. A pixel of the frame is the larger picture
  alone where that width is 1.75 pixels or more, and the game's own texel
  alone under 1.25 pixels. So a terminal's line is signs while a texel is
  4.3 pixels or more and bars from 3.1 pixels down, and a caption's needs 7
  pixels for a texel. The hand-over is that short so that a sign and the bar
  it stands for are not seen in each other. In a slanted view it is decided
  for each pixel, and since a sign gives its bar's light the two sides are
  equally bright. From 0.8 of a texel a pixel on, nothing of the larger
  picture is in a pixel, which is then TASK449's to the byte. What a pixel
  covers is the mean of across and down, since the sampler takes the long
  side of a slanted view. The raster is drawn only while one of its lines is
  three pixels of the view high or more, and in full from six: it is gone
  before it could beat with the pixels. The picture has its smaller sizes
  and is read with them.
- **It is mixed into the glass, not into the texel.** TASK449's glass makes
  much of a bright texel and next to nothing of a dim one. A thin stroke of
  which a pixel holds only a part lost its light there, and a terminal at
  three steps nearly went out. The larger picture is therefore made in the
  colours that the glass shows, and the shader mixes it in after the glass
  is made of the game's texel: a part of a stroke is that part of its light,
  from any distance.
- **Under a scaler it is the frame's pixel that counts.** The menu's *Ray
  traced* draws the view at half the frame's size and lets MetalFX make the
  frame of several views that are drawn a part of a pixel apart. There the
  picture is read as finely as the frame shows it, a size finer than the
  view's own pixels would take; without that a terminal at arm's length was
  half bars. A scaler that has no such jitter, and a view that is only
  enlarged, read it for the view's pixels. The raster always goes by the
  view's pixels.

The light that a monitor gives to the room (TASK455) is the mean of the
game's own picture: `rm_screenlight_glow` reads the texels of the `.wal`, not
the larger picture, so it is the same light with the setting on.

## How it is made

- `rm_displays.c` is the C library alone. `rm_display_picture` makes the
  picture of one row of `rm_screens.c`'s table from the texels of its `.wal`
  and the palette: the box round the glass's rectangles, 16 pixels for each
  texel, or 8 for a picture with a side over 64 texels (the map of the
  installation, 256 by 128). Its colours are the glass's: what
  `mtl_gb_screen` makes of a colour of the palette after the upload's
  intensity and gamma, which the caller gives as a table of 256 bytes.
- **Where text is** is a second table there, written by hand from the
  pictures as the glass's rectangles were: for each screen up to eight strips,
  each with the size of a sign's cell in texels and the distance of its
  lines, and a mark for the two charts that stay soft. A texel in a strip is
  ink when the largest byte of its colour is 48 or more. Only names and
  numbers of texels are in the table, no pixel of a picture.
- **What is lit** outside the strips is a texel as bright as ink, and a
  dimmer one down to 36 beside such a texel, where the artist smoothed an
  edge; 36 is just over the glare of a tube, which ends at 33. The outline is
  that mask doubled four times (three for the map), all but the last by the rule
  that makes one line of a stair (`rm_display_edges`).
- `rm_detailscene.c` holds the scene's part. A screen's picture is made once,
  in the first view in which `r_screens_sharp` is on and the screens are
  glass: the `.wal` is read again and must be the one of the table (size and
  sum, as TASK449 checks it, and every offset against the file's length
  before that), and the picture is uploaded with its smaller sizes. It is
  freed with the image. A picture that cannot be made is not tried again for
  that image, and the screen is drawn as `r_screens` alone draws it.
- The draw of a screen binds the picture where a wall's detail has its shapes
  and tells the shader its size in four fields of `rm_detail_t` that a
  screen did not use: pixels for each texel in `color` (0: no picture), the
  game picture's size in `tile`, the first texel of the box in `size`, and
  the view's pixels for each of the frame's in `bump` (`RM_GB_PixelScale`
  where `RM_GB_JitterOut` is not zero, else 1). The struct's size and the
  back end did not change.
- `rm_gbuf.metal` has one function, `rm_gb_display_px`, called after
  `rm_gb_screen_px`. The rule for the hand-over and for the raster is
  `common/mtl_display_math.h`, the same text for the shader and the host
  test. The raster's fade is written without a division: the shaders are
  built with relaxed math, and the compiler marked the division as one that
  knows no infinity (`docs/runbook/TASK443.md`).

## What was left out

- The seven signs (`cgrate*`, `cgrbase1_1`) and the map have no strips: their
  lettering is the game's own large script and is only given clean edges.
- A terminal's text that runs is drawn at other places in each frame, so a
  line's signs change as it moves up. Within a frame, and wherever two
  frames have text in the same cell, they agree.
- **A caption that is all white gives less light as signs.** A caption or a
  label is one row of texels with no dark row in its cell. Where every texel
  of it is as white as the glass shows anything, signs cannot give all of
  that light and still be signs: the strokes are at white already, and the
  band under them is held at half of that. Such a caption gives 0.73 of its
  texels' light while it is signs (the host test holds it to 0.7 or more),
  and all of it from the hand-over on. A dimmer caption gives all of it.
  Whether such a row should rather stay a bar is the owner's to say.
- **Two frames of running text in each other.** Under the temporal scaler a
  terminal whose text runs shows the old frame's signs in the new one's for
  a moment when its picture changes. The renderer gives the scaler no mask
  of what changed: there is none for the water or for a wall that scrolls
  either (`rmb_metalfx.m` sets no reactive mask). Making one is a new target
  of the G-buffer and a change to the scaler's set-up, which is no small
  change and was left.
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
traced* as the menu writes it, in a window of 1280 by 720: at arm's length
(about 45 units) and at three steps (about 100), the two sides 300 frames
apart in one run, which is a whole number of turns of every chain.

- A terminal of `ware2`: at arm's length its bars are lines of bright signs
  over a dim band, in the terminal's own orange, and the screen is as bright
  as it was. At three steps it is still signs, smaller, and as easy to see
  as the bars were.
- The chart of `base3`: its blots and its beam are as soft as before and the
  beam is straight; its labels are signs. At three steps the picture is the
  one of before.
- A plan of `base2`: its shapes have a crisp outline with cut corners and its
  captions are signs; at three steps the outlines are cleaner and the rest
  is as before. The charts beside it are as before at both distances.
- The ship's plan and the map: the same drawings with clean edges; the ship's
  labels are signs.
- The sign over a door of `base3` goes dark some seconds after the map
  starts and stays dark, with the setting or without: of three pictures 300
  frames apart, off, on and off again, the first is lit and the other two
  are dark, and each of those differs from the first in the same share of
  the pixels (0.07 % at three steps, 0.2 % at arm's length). A pair 300
  frames apart is therefore no pair. The pair was taken in two runs at the
  same frame after the start, the 250th: the sign is lit on both sides at
  both distances, with cleaner edges after.
- Not looked at in round two: *Ray traced* with the scaler off, and a place
  further than three steps. The rule says that from 0.8 of a texel a pixel
  on the picture is TASK449's; no picture of such a place was looked at.

### A walk

A first try walked the player with `+forward` in two runs. The two runs did
not walk the same path, the second went further, so its table compared
nothing and was thrown away. The second try records the walk once as a demo,
30 units a second towards a terminal of `ware2` from 180 units for five
seconds and then sideways past it, and plays it as a timedemo with the
setting off and on: the same path on both sides, a frame for each frame of
the server, every frame kept, 640 by 360, as the menu writes *Ray traced*.
The table is TASK425's flicker table.

Both sides have 188 frames. Over 187 steps from a frame to the next the mean step is 0.796 levels of 255
with the setting off and 0.796 with it on. The step with it on less the step
without is -0.00016 levels in the mean, 0.1030 at the most (step 132) and -0.0515 at the least
(step 122); it is over a level in 0 steps. The sheet of six places of the walk
and the four frames round the largest step are with the owner's pictures.

In this window the terminal is bars on both sides for the whole walk: at its
end a texel is two and a half pixels, and a sign needs 4.3. So the table is
of the far side of the hand-over only. There the setting changes a frame by
0.06 levels in the mean and 0.16 at the most, and no step is larger with it:
from afar nothing flickers that did not. The same walk in a window of 1280 by
720, where the signs are drawn and the hand-over is passed, was measured
later: over 567 frames the mean step from one to the next is 0.600 levels
with the setting and 0.582 without.

### Why frames of demo1 differ as the menu writes it

Every 30th frame of `demo1`, 640 by 480, with a fixed seed and `r_screens 1`,
the setting off twice and on once:

| | off against off | off against on |
| --- | --- | --- |
| the temporal scaler alone (`r_metalfx 2`, `r_metalfx_scale 0.5`) | 23 equal | 16 differ: every frame from the 7th on |
| the denoiser alone (`r_rt_denoiser 1`, its default: *Ray traced* alone) | 23 equal | 1 differs: the 15th |

It is the scaler. Without it one frame differs, the one with a screen close
enough. With it every frame from the first that differs on is another one,
which is what a scaler does that makes each frame of the ones before it; how
large the later differences are was not measured. In the first version of
this change, whose rule reached less far, it was 13 frames as the menu
writes it and none in *Ray traced* alone.

## Tests

- `tests/unit/test_rm_displays.c`, with `make test` and built alone by
  `tests/check-ref-metal.sh`, which refuses 22 mutants of the rule by their
  own checks: a sign still drawn when its stroke is a pixel wide, a scaler's
  frame not counted, a raster that could beat, a sign chosen by what the
  texels hold, a word drawn as a bar, a stair left a stair, an edge that
  moves, the glare taken for a shape, a faint line made hard, a dim edge
  left soft, dead spots that differ between two frames, no dead spot, signs
  that touch, no light round a stroke, a draw told the wrong place, the
  frame round the glass bleeding into it, a cell that gives 0.61 of its
  texels' light, no band under the strokes, strokes as dim as the texels, a
  hand-over so long that a sign and its bar are seen together, a raster that
  takes light, and a soft chart given an outline.
- The light of a strip is tested as the shader mixes it
  (`common/mtl_display_math.h`, the same text): at eleven sizes of a pixel,
  from a quarter of a pixel of the larger picture (the raster is seen) to a
  whole texel, the light with the larger picture is 0.9 to 1.1 of the light
  without, for a white and a dim line of a terminal and for a dim caption;
  for a caption that is all white it is 0.7 or more (see above).
- `tests/unit/test_rm_detailscene.c` has the scene: nothing is read, made or
  told until the setting is on where the screens are glass; the picture is
  made once, freed with its image, and not tried again when it cannot be
  made; the frame's pixels count only under a scaler that takes the jitter
  out.
- Drawn frames, every 30th of `demo1` with a fixed seed and `r_screens 1`:
  the build before this change against this one with the setting off, and
  off against on, in each of the four looks and in *Ray traced* as the menu
  writes it.

The counts on this change, where `3m` is *Ray traced* as the menu writes it,
`d-base` and `d-base2` the build before it twice, `d-off` and `d-on` this
one with the setting off and on:

```
d-base-3m against d-base2-3m: 23 equal, 0 differ
d-base-3m against d-off-3m: 23 equal, 0 differ
d-off-3m against d-on-3m: 7 equal, 16 differ (frames 7 8 9 10 11 12 13 14 15 16 17 18 19 20 21 22)
d-base-3 against d-base2-3: 23 equal, 0 differ
d-base-3 against d-off-3: 23 equal, 0 differ
d-off-3 against d-on-3: 22 equal, 1 differ (frames 15)
```

The looks that are not in this list had not been run when this page was
written: the machine was shared, and a game waits while two others run. On
the first version of this change, against the build before it, off was
equal in 23 of 23 frames in each of the four looks.
