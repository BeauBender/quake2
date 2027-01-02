# TASK460: every weapon in the hand has fine detail, as the railgun has (`r_skin_detail`, off by default)

[TASK437](TASK437.md) gave the railgun in the hand its detail up close. This page is the other ten weapons: which
pictures they are drawn from, what the railgun's rule gets wrong on them, the rule that replaces it, and what was
looked at. Two pictures were left out: the rocket launcher's skin of 1997 and the shotgun's glow picture (below).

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

## What the railgun's rule lacks on them

The railgun's rule reads the material off a texel's colour: grey and light is bare metal (a fine grain, a highlight),
anything coloured or dark is paint or grip (a coarser grain, no highlight). The railgun has no hand and no wood. Looked
at texel by texel, with a grid over each picture, the other ten have:

- **Hands and arms**, bare skin, in every picture but the chaingun's and the rocket launcher's: islands of their own,
  light brown, the largest things in the picture (a third of the hand grenade's). The rule would give them the paint's
  coarse grain, which reads as sandstone on skin, and the slopes of hard metal. The hand grenade also has a sleeve
  of olive cloth beside the skin.
- **Browns that are no skin**, of the same colours as the skin in its shade: the wood of both shotguns, the brass
  drum of the HyperBlaster, the railgun's and the grenade launcher's brown and red paint. So the colour cannot say
  what is skin: a row must.
- **Lit parts painted into the skin**: the blaster's orange window, the machinegun's and the shotgun's muzzle flame
  (an island of its own, drawn when it fires), the red signs of the rocket launcher, the HyperBlaster and the hand
  grenade, the BFG's blue. With the models of 1997, and for the three of the re-release's weapons with no glow
  picture, nothing else draws them: a grain or a slope over them dims a light.
- **Dark steel**: most of the chaingun, the super shotgun's barrels, the machinegun. Under the rule what is dark is
  grip, so the grain is the coarse one and there is no highlight; in a dark colour neither shows much.

## The rule

A row of `rm_skin_rows` (`rm_skinpure.c`) still names a picture by its name, its size and the sum of its texels. Two
things are new in it, and both are there so that a monster's skin can take them later (TASK423).

1. **Where the skin is.** A row has a list of boxes in the picture's own texels (`rm_skin_box_t`), each with what lies
   in it: `RM_SKIN_SOFT` (skin, cloth), `RM_SKIN_DULL` (leather, rubber: the grain of paint, never a highlight) or
   `RM_SKIN_BARE` (the colour decides, as outside every box). A box marked `RM_SKIN_WARM` counts only its texels of
   skin's colours (red at least green at least blue, red at least 40, blue between 44 and 80 hundredths of red), so a
   hand's box may hold the steel it grips: wood and brass have less blue than skin, steel more. When the skin loads,
   `rm_skin_make` writes that into the alpha of the darkest-neighbour picture, which held 255 everywhere: a texel has
   the least of its nine neighbours, and the atlas's ground the least beside it, so a hand has no rim of metal. It
   costs no memory.
2. **A row's own numbers**, passed with the strength (`rm_skin_u.k`, and the share of the relief in `light.w`):
   - its share of the grain. The railgun's is 1; the ten have 0.35, the chaingun 0.2 and the skins of 1997 0.2, since
     their texels are larger on the screen and the railgun's grain read as bark or sand on them;
   - `even`: the grain fades where a texel is drawn out on the screen (from 2 to 1 up to about 4 to 1), where it was
     streaks, and the steeper borders and the relief fade where a triangle is seen from the side, by the triangle's
     own normal: a rim whose smoothed normal still faces the eye has its texels on edge, and showed stairs and
     hairlines;
   - its share of the highlight: 0.25 for the ten, since the super shotgun's flat face of bare metal, as large as a
     hand, became one bright sheet at 1;
   - its share of the slopes of the painting's relief: 1, or 0 for a skin of 1997.

In the shader (`rm_skin_texel`, `rm_skin_colour`) skin is read smoothed like everything else, so no texel shows as a
square, and has a fifth of the row's grain, no steeper borders, no relief and no highlight. The railgun's three rows
have the numbers 1, 0, 1, 1 and no box: its picture is computed as before.

## Which pictures have it, and which have none

With the detail: the ten skins of the re-release, six of their seven glow pictures, and nine skins of 1997 (25 rows
beside the railgun's three).

None, and why:

- **The rocket launcher's skin of 1997** (252x194). Its top face has so few texels that the rust's dots, a texel
  each, ran into blots and the grain read as ripples: worse than drawn as it is. Left out; the re-release's has it.
- **The shotgun's glow picture.** Its display is stripes of one texel; read smoothed they lost a quarter of their
  light (the brightest tenth of the display 172 of 255 as it is, 130 with a row, 168 without). Left out: the
  shotgun's lit parts are drawn as they are, on a skin that has the detail.
- **Glow pictures of the super shotgun, the machinegun and the chaingun**: the re-release has none for them.
- **Every other picture under these names**: a mod's repaint, a copy that `upscale_textures` made (seen in the runs:
  `v_shotg2/skin.pcx` at 1184x776, "not the size of the game's picture: drawn as it is"), the picture under another
  palette. The size and the sum must both match, as for the railgun.

With the models of 1997 the detail is the smaller half of the rule: the smooth reading, the steeper borders and a
weak grain. The slopes of the painting and the highlight are off for them (below).

## Tried and dropped

- The railgun's grain at full share: bark on the chaingun, streaks on the machinegun's long faces. Hence the share
  and `even`.
- `even` on the relief as well: dotted lines on slivers. The relief fades by the side a triangle is seen from.
- That side taken from the smoothed normal: hairlines of single bright pixels along rims (HyperBlaster's drum, the
  grenade launcher's drum, the chaingun). Taken from the triangle itself.
- With the models of 1997, lines of single dark pixels along the borders of the faces, on all ten, at every
  strength but near nothing. A test for needle triangles and slopes laid in the triangle's own plane did not remove
  them and drew dotted lines on the re-release's models, so both were taken back. They went when the slopes of the
  painting's relief and the highlight were off for those rows.
- Skin with steeper borders and half the relief: dotted dark lines across the BFG10K's arm, whose pieces lie side
  by side in the picture, so that a pixel on the edge of one took the colour of the next. Skin has neither now.
- A layer of wear of its own (scratches, rust, oil in the corners) was not added: the paintings hold their wear,
  and the borders and the relief bring it out. Lit parts painted into a skin have no rule of their own either.

## What was looked at

Each weapon in the hand, paused, `r_skin_detail 0` and then `1` of the same pose, in a window of 2560x1440 points
(5120x2880 pixels), cut at 1:1: in Enhanced and in Ray traced, at the start of `power1` (light) and of `mine2`
(dark), with the re-release's models and with those of 1997. 160 pictures; the owner's sheets are the Enhanced ones
in the light place. From game data, so none is in the repository.

| Weapon | With the re-release's model: what differs | What still looks wrong |
|---|---|---|
| Blaster | plates and slots crisp, a fine grain on the yellow body, the lit window as bright with its stripes | nothing seen |
| Shotgun | zigzag, ovals and pump crisp; its lit parts as off (its glow picture has no row) | nothing seen |
| Super shotgun | lines crisp, a weak grain on the barrels | a faint dotted line along a barrel |
| Machinegun | bevels crisp and lit | nothing seen |
| Chaingun | nearly as off, a little crisper | little gained |
| Grenade launcher | the red paint has a grain, its chips are crisp, worn patches on the drum | the small red lamp is rounder and dimmer at its core |
| Rocket launcher | rust spots with sharp outlines, lit bevels | the spots read larger than off; a faint dotted line at the left edge |
| HyperBlaster | edges crisp | a few dark pixels at one corner of the block, a faint line on the drum |
| BFG10K | the arm as off without squares; the blue parts smoother and as bright, also while it fires | the arm's painted veins are a little flatter |
| Hand grenade | the hand is skin, the grenade's body crisper | nothing seen |

The faint dotted lines are borders between two pieces of a skin that lie side by side in the picture: a pixel on the
edge of one piece reads the next piece's colour, and the steeper border makes a dot of what is a soft crease with the
detail off. They are a pixel wide and show at 1:1.

With the models of 1997: crisper borders on all nine, a weak grain on the super shotgun's barrels and the
machinegun; hands and arms as off; the hand grenade's dark patch has a hard outline. In the dark place the two
pictures differ little: borders, and the grenade launcher's grain. In Ray traced the whole picture is softer (the
look draws smaller and scales), the detail shows as crisper borders and hardly any grain, and nothing wrong was seen.

**Hands.** In every pair the hand or arm has no grain that shows, no highlight and no hard border.

**Lit parts.** In the dark place, the lit pixels of a weapon that change at all (160 of 255 and more with the detail
off) are as bright with it to within a hundredth on the blaster, the rocket launcher, the HyperBlaster, the BFG10K
(also while it fires) and the hand grenade. The grenade launcher's small lamp is rounder and 4.5 % dimmer (197 to
188).

**In motion.** The glow ticket's recording (`mine2`: the BFG10K, the railgun and the HyperBlaster in the hand, turns
and shots, 506 frames, the same motion in every run) was played in Enhanced at 1280x720 with every frame kept, and
the part of the picture that holds the weapon (480x270) compared from each frame to the next: the mean change of
255, and the part of it that goes back and forth.

| | `r_skin_detail 0` | `1` |
|---|---|---|
| no scaler | 2.501, back and forth 1.930 | 2.471, 1.902 |
| `r_metalfx 2`, `r_metalfx_scale 0.5` | 2.464, 1.877 | 2.440, 1.854 |

So no more change with the detail than without, with and without the scaler, for those three. The other eight were
not measured this way: a scripted turn with the machinegun and the super shotgun (the film) is not the same motion
twice, and its numbers said nothing either way.

## Cost

- Memory, as for the railgun: two RGBA pictures with mipmaps for a picture with a row. With the re-release's models
  and `r_md5_glow`, when every one of the ten is loaded: 16 pictures, 2 x 1,245,184 texels x 4 x 4/3 = 13,281,963
  bytes. With the models of 1997: nine pictures, 2 x 462,700 x 4 x 4/3 = 4,935,467 bytes. The map of what is skin
  is in an alpha that was there.
- At level load, for a picture under a listed name: its sum, then the railgun's steps for each texel and, in a row
  with boxes, a test of each texel against a handful of boxes. 1,245,184 texels for the re-release's sixteen,
  462,700 for the nine of 1997. The time was not measured in this work, which took no timing. Nothing when
  `r_skin_detail` is 0 or the name has no row.
- A frame: the same reads as the railgun's. Not measured (TASK431).

## Checks and pictures

- `tests/metal/rm_skin_test.c` (in `tests/check-ref-metal.sh`): the boxes (a hand with its hole and the ground
  beside it is skin, steel and wood inside its box are not), the shared arithmetic (`mtl_skin_soft`, `_bare`,
  `_even`, `_facing`), and the table: every box inside its picture, no box on a glow picture, 28 rows, the
  railgun's numbers, a skin of 1997 without slopes and highlight, no row for the rocket launcher's of 1997 nor for the shotgun's glow picture. Eleven
  mutants of its own.
- Every 30th frame of `demo1` as bytes, 1280x720, in the four looks: the commit this started from against
  `r_skin_detail 0` (23 frames, none differs, in each look), and `0` against `1` (none differs in Stock and Retro;
  22 of 23 differ in Enhanced and in Ray traced).

## Open, and what a monster's row needs

- **Borders between pieces of a skin.** The darkest and lightest neighbours are taken across the whole picture, so
  a piece's last texel sees the next piece. On the weapons this is the faint lines above and the reason a skin of
  1997, which has a seam at every face, has no slopes. The cure is to take the neighbours within a piece, from the
  model's own triangles, when the skin loads. A monster's skin is made of many small pieces and needs this first.
- **A monster's row** is a row like these: boxes for its skin and cloth, `RM_SKIN_DULL` for leather, `even` at 1, a
  small share of the grain, and no slopes while its model is one of 1997. What is drawn is today the weapon in the
  hand alone.
- The rocket launcher's skin of 1997, the lit parts painted into a skin, and the shotgun's glow picture: lit
  features of one texel need a reading that keeps them.
- The hand grenade's sleeve of cloth is in the hand's box, which counts only skin's colours: where its olive is not
  one of them it is treated as paint. It was not judged on its own.
