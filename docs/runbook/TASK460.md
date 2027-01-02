# TASK460: every weapon in the hand has a finer skin, baked from its painting and its model (`r_skin_detail`, off by default)

[TASK437](TASK437.md) gave the railgun in the hand its detail up close, from its painting alone. A first round of this
ticket did the same for the other ten weapons, with shares of grain and highlight in each row. Beside the game's
picture it was hard to tell from it, and where it differed the weapon had often lost something: fine dark specks were
gone, rust had run into blots, and dotted lines of one pixel ran along the seams. This page is the second round,
which replaces the first: for the ten weapons a finer pair of pictures is baked when the model loads, from the
painting and from the model's own triangles. The railgun keeps TASK437's way, and its three rows.

## The pictures

Read by a build that prints every picture under `models/weapons/v_*` as it loads, with `rm_md5_sum` of its decoded
texels (the sum a row holds), once with the re-release's models (`r_md5 1`, `r_md5_glow 1`) and once with those of
1997 (`r_md5 0`, `r_retexturing 0`). Each weapon has one skin in each set; seven of the ten re-release skins have a glow
picture of the skin's size (and the railgun's, which makes eight). The skins of 1997 hold every part twice: the right half is the other side, mostly dark.

| Weapon | Picture of 1997 (`skin.pcx`, 8 bits) | The re-release's (`md5/skin.png`) | Its glow picture (`md5/skin_glow.png`) |
|---|---|---|---|
| Blaster, `v_blast` | 296x164 `a2cdf8e92d99b32f` | 256x256 `93acdd57b07a57b6` | 256x256 `ab32bb12dc759435` |
| Shotgun, `v_shotg` | 264x180 `a928d59a9aef1be2` | 256x256 `2377fb4985fe45ec` | 256x256 `997f24f698a98021` |
| Super shotgun, `v_shotg2` | 296x194 `9434e526ea62392a` | 256x512 `1863e3c911c4766c` | none |
| Machinegun, `v_machn` | 300x194 `f8746bc3785c733e` | 256x256 `6d40247c0acc3985` | none |
| Chaingun, `v_chain` | 264x164 `c54f9ecac56cddd3` | 256x256 `1cd1021f67769198` | none |
| Grenade launcher, `v_launch` | 248x194 `4b10715b9f3799d4` | 256x256 `f1f17ec27d38f0ee` | 256x256 `ff36037b7b36d6f1` |
| Rocket launcher, `v_rocket` | 252x194 `1edfd5db030ab91e` | 256x256 `67bd147bb78d7e33` | 256x256 `ff05b3d5670b9645` |
| HyperBlaster, `v_hyperb` | 296x194 `9f2d649fa172f0ca` | 256x256 `7344ec74c73fe64b` | 256x256 `3a8fbad2ba8384c3` |
| BFG10K, `v_bfg` | 216x195 `8318577a7b21a173` | 256x256 `1391e35911b19f76` | 256x256 `85913116d79d12a6` |
| Hand grenade, `v_handgr` | 308x195 `0c8d2d1941bce4a5` | 256x512 `0f43e68fd09591e5` | 256x512 `7c8a0d799b560ec5` |
| Railgun, `v_rail` (TASK437) | 308x181 `65effd2a3d63b19f` | 256x256 `f179d9790cace20f` | 256x256 `ceffd5341e8cb6a9` |

In the data of the picture runs each `skin.pcx` also has a copy four times as large that `upscale_textures` made
(1184x656 for the blaster, say). It has another size, so it gets nothing, as TASK437 found.


## What the model adds

The painting says what colour a texel is. The model's triangles say what the painting cannot:

- **Which texels belong together.** A piece is the triangles that share a side whose two ends are at one place of
  the model and at one place of the painting. All that follows is done inside a piece, and no texel of another piece
  is read: that is what ends the dotted lines along the seams.
- **Where the metal has an edge.** Two faces that meet at an angle are an edge from 0.55 radians, fully at 1.2; a
  fold of a sheet with two sides (over 2.9) is none. The sign says which kind: an edge that stands out, which wears,
  or a corner, which gathers dirt. Outside is where the enclosed volume says it is, so the way a model's triangles
  are wound does not matter.
- **Which way a piece runs** (its long axis, from its triangles' places) and how round it is (a barrel).
- **How large a texel is on the model**, so the grain is of one size on every piece of a skin.

The re-release's model is read in its rest pose (the MD5's weights), the model of 1997 from its first frame (the
MD2's triangles, whose indices are checked against the file's counts before they are followed).

## The bake

`rm_skin_bake` (`rm_skinbake.c`, plain C with no renderer in it, so the test runs it on the host) takes the painting,
the triangles with their places in the painting and the row's boxes, and writes two pictures of four times the
painting's size (`RM_SKIN_FINE`):

- **The colour.** The painting read with a cubic within its piece: its specks, stains, letters and colours are all
  there, none smoother than drawn between four texels. Then, by what a texel is:
  - along an edge that stands out the coat is chipped to the metal below, with a ragged border, and bare metal is
    rubbed lighter. Wear comes in patches, not as a line along every edge (the first try was such a line, and read as
    a cartoon's outline);
  - in a corner it is darker;
  - bare metal has a brushed grain and a few fine scratches along the piece, rings round a round one; a coat has a
    cast grain and a rare pit.

  Where the wear, the grain and the scratches fall is decided by a noise read at the texel's place on the model, in
  texels of the painting, not at its place in the painting: so nothing repeats, and two pieces that meet on the
  model agree. Last, each piece is given back its mean colour: what its changed texels gained together, they give
  back, in four passes, since a texel that is black already has nothing to give.
- **The slopes.** Heights (a chip's depth, the painting's own specks against the mean about them, the grain) are
  turned into slopes along the painting's two directions, in red and green (128 is flat, 255 a slope of 1.5,
  `RM_SKIN_SLOPE`, the shader's `MTL_SKIN_SLOPE`); blue is the highlight's share: high on bare steel
  and brass, low on a coat, none on skin.

A piece is carried eight fine texels past its border in both pictures, so neither a filter nor a small mipmap reads
the ground beside it.

**What a texel is** comes from the colour about it within its piece: steel (grey), brass (warm, the green near the
red), a dull warm (rust, wood, leather) and a coat (the rest). The rows add what colour cannot say:

- A **hand's box** (`HAND`): skin's colours in it are skin. Skin is the painting alone, flat, with no highlight. A
  piece most of whose texels are skin is skin all over, the dark between two fingers too.
- A **cloth's box** (`CLOTH`): every colour in it stays as painted. The sleeves of the hand grenade and of the
  BFG10K's arm have one; without it an olive sleeve was taken for brass and a blue one for paint.

So the code holds nothing about a weapon: names, sizes, sums and rectangles are in the rows of `rm_skinpure.c`.

## How it is drawn

The two pictures are loaded as `<skin>#lo` (the colour) and `<skin>#hi` (the slopes), with mipmaps; the slopes skip
the light scale that colours get (`R_Upload32`). For the weapon in the hand, in the Enhanced and Ray traced looks,
`rm_skin_texel` (`rm_gbuf.metal`) reads both with a linear filter, between mipmaps, and up to eight samples along the
slant; it tilts the face's own direction by the slopes, times the cvar's value, and adds the highlight. The mipmaps
are the answer in motion: a texel smaller than a pixel is read from a picture in which its slopes and chips are
already averaged. Stock and Retro never draw it, and with `0` the game's picture is drawn, to the byte.

## Which pictures have it

Twenty rows are baked: the ten skins of the re-release and the ten of 1997 (the rocket launcher's of 1997, which the
first round left out, is back: its rust dots stay dots). The railgun's three rows are TASK437's.

- **A glow picture of a baked skin** has no row: it is drawn as it is, over the baked skin.
- **With the re-release's models**, the skin of 1997 under the same weapon is not baked: it waits for a model, none
  takes it, and it is freed. A frame the re-release's model has no room for is drawn from the model of 1997 with
  the game's picture.
- **Every other picture under these names**: a mod's repaint, a copy that `upscale_textures` made, the picture under
  another palette. Size and sum must both match; the console says "drawn as it is" with `developer 1`.

## Tried and dropped

- **The first round**: the painting alone, with a rule for each row. See the top of this page.
- **A bright line along every edge**, and scratches that curled: a cartoon. Wear is patchy now, and a scratch is
  the crest of a noise drawn out 45 times along the piece.
- **Many pits**: they read as a pattern of dots. They are rare now, and only where the patch noise is high.
- **Slopes of 5 and 3.5 fine texels** for the painting's specks: the shotgun looked melted. They are 2.
- **A strong highlight**: flat faces went white under a white light. The shares are 0.4 for steel and 0.5 for brass.
- **One box over the whole hand grenade's skin**: its olive body counted as skin and got nothing.

## What was looked at

Pictures were taken in a window of 2560x1440 points (5120x2880 pixels), in Enhanced as the menu writes it, in two
places: the start of `ware1`, whose light is white (found by looking at the starts of fourteen maps), and the start of
`power1`, whose light is orange. Each weapon was cut out at 1:1, with the detail off and on.

- **The ten weapons with the re-release's models.** Off and on are told apart at once on nine: chipped edges on
  the blaster, the shotgun, the super shotgun's brace, the machinegun, the HyperBlaster and the BFG10K; a cast grain on the grenade launcher's red
  paint, with the painting's chips kept; the rocket launcher's specks and rust kept and drawn sharper; worn ridges
  on the hand grenade. The chaingun gains the least, and the shotgun's flat faces look a little wet.
- **With the models of 1997**, the same ten at 1:1: the wear is coarser, since a texel of these skins is larger on
  the model; the HyperBlaster's dark tube has highlights that are too bright.
- **The hands and the sleeves** are as the game draws them in every picture.
- **Each piece's mean colour**, measured on the ten skins of the re-release and six of 1997 (blaster, shotgun,
  super shotgun, machinegun, chaingun, hand grenade), over the fine texels its triangles hold: 359 pieces of 64
  fine texels and more. The worst is 0.7 of 255 from the painting's, but for one piece of 224 fine texels in the
  super shotgun's skin of 1997, which is 6 off. The other four skins of 1997 were not measured.
- **In motion.** The glow ticket's recording (`mine2`: the BFG10K, the railgun and the HyperBlaster in the hand,
  turns and shots, 506 frames, the same motion in every run) was played in Enhanced at 1280x720 with every frame
  kept, and the lower right part of the picture that holds the weapon (480x270) compared from each frame to the
  next: the mean change of 255, and the part of it that goes back and forth.

| | `r_skin_detail 0` | `1` |
|---|---|---|
| no scaler | 2.404, back and forth 1.860 | 2.470, 1.911 |
| `r_metalfx 2`, `r_metalfx_scale 0.5` | 2.383, 1.825 | 2.439, 1.864 |

So a little more change with the detail: 3 % of it over the whole recording, with and without the scaler. In the
hundred frames that move least (the HyperBlaster held nearly still) the part that goes back and forth rises from 0.48
to 0.61 of 255. With the detail off every frame of the recording is the same bytes as before this ticket.

## Cost

- **Memory.** Two RGBA pictures of sixteen times the painting's texels, with mipmaps: 11,184,811 bytes for a skin of
  256x256 and 22,369,621 for one of 256x512. All ten of the re-release, which a level loads together: 134,217,730
  bytes (128 MiB). The ten of 1997 (511,588 texels): 87,311,019 bytes. While one skin is baked, 40 bytes for each
  fine texel more (42 MB at 256x256), freed when it is done. Nothing with `0`, in Stock or in Retro.
- **Time, at level load.** The bake runs its rows on all cores. Read once with a timer line that is not in the code
  any more, on a machine with twelve cores: 23 to 47 ms a skin, 385 ms for the ten of the re-release together. That
  was read before the pass that keeps a piece's mean was made four; a driver that bakes one skin alone on the host
  says 28 ms for a skin of 256x256 and 52 ms for one of 256x512 with it, and 87 and 147 ms on one core. So a skin
  is baked when its model loads, not when the weapon is first held.
- **A frame.** One read of each of the two pictures, with up to eight samples along the slant; not timed (TASK431).

Four times the size is what these numbers buy. At 1:1 on a screen of 5120x2880 a fine texel of the weapon close to
the eye is still wider than a pixel and reads as soft; eight times the size would cost four times the memory.

## Checks and pictures

- `tests/metal/rm_skin_test.c` (in `tests/check-ref-metal.sh`): the table (23 rows, 20 of them baked, every box in
  its picture) and the bake on a block made there, with a quarter cut out: a hand and a dark patch of its piece stay
  the painting, flat; a piece is carried past its border; a dark coat keeps out the brass that touches it in the
  painting; two parts that are flat together have no edge between them; the edges that stand out are lighter and
  the corner is darker; each piece keeps its mean colour; a black speck of one texel stays darker than drawn
  between four; the rows in any order give the same bytes; the block wound the other way round gives the same
  picture. Fourteen mutants of the bake beside the fifteen of TASK437's.
- Every 30th frame of `demo1` as bytes, 1280x720, in the four looks: the commit this round started from against
  `r_skin_detail 0` (23 frames, none differs, in each look), and `0` against `1` (none differs in Stock and Retro;
  22 of 23 differ in Enhanced and in Ray traced).

## Open, and what a monster's row needs

- **Covered places.** Dirt gathers where two faces of one part meet in a corner. Where two separate parts touch
  (a barrel in its clamp) nothing says so yet: that needs rays between the parts when the skin is baked.
- **An open edge** of a sheet (a side with one triangle) gets no wear.
- **Lamps painted into a skin** are treated as paint about them; a glow picture covers most of them.
- **The chaingun** gains little, the **shotgun's** flat faces are a little wet, and the skins of 1997 are coarse.
- **One piece** of the super shotgun's skin of 1997 is 6 of 255 from its mean, and four skins of 1997 were not
  measured for it.
- **A sleeve** is known by a box in its row. A rule from the model (cloth is the part joined to the skin) would
  need no box.
- **A monster's row** is a name, a size and a sum, with `baked` set, and boxes for its skin and cloth; the bake
  takes any model's triangles. What is drawn with the detail is today the weapon in the hand alone, and a monster
  far away needs the fade that the mipmaps give here to be looked at again.
