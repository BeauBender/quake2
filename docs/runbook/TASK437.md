# TASK437: the railgun in the hand has fine detail up close (`r_skin_detail`, off by default)

The owner's picture showed the railgun in the hand as blurred stairs. This is a trial on that one weapon, with the model of
1997 and with the re-release's, in the looks that `R_BloomLook()` names (Enhanced, also as the menu writes it, and Ray traced).
Off, the default, is the picture as before. It is built on TASK424's branch (its commit 3291172b3), whose glow pictures it reads.

## What the blur and the stairs come from

- The skin is small: `models/weapons/v_rail/skin.pcx` of 1997 is 308x181 texels in 8 bits, the re-release's `md5/skin.png`
  256x256, a palette PNG of 256 colours with the same painting, and its glow picture `md5/skin_glow.png` 256x256 with alpha.
- In the hand one texel of the coil fills about 40 pixels across at 5120x2880 (20 at 2560x1440), read off the stairs in the frames.
- The skin is read with the linear filter of `gl_texturemode`: between two texels the colour is a straight ramp, so a texel
  shows as a soft square and a slanted border as a stair of them. More anisotropy or another mip changes nothing: it is magnified.

## What is drawn, and what was weighed

1. **The read.** Each pixel reads the skin through a cubic B-spline over four by four texels (four linear taps). No square and
   no stair is left; alone it is softer than before.
2. **Borders.** Beside the skin the program keeps two pictures of its size, made when the skin loads: the darkest and the
   lightest colour among each texel's eight neighbours. Where the two differ, the change from the one to the other is made up
   to three times steeper at `r_skin_detail 1` (five times at 2), never under a pixel and a half wide. What a colour holds
   beside the line between the two fades as it is moved to either end (`mtl_skin_keep`).
3. **Material.** Grey, light texels count as bare metal: a fine grain (six grains to a texel) and a highlight. Coloured or
   dark texels (paint, rust, grip) get a coarser grain (three to a texel) and no highlight. The grain is the program's noise.
4. **Slopes.** The painting's brightness, smoothed, and the grain are a height. Its slope tilts the model's normal under a light
   fixed in the world, above and leaning by 37 degrees, and the texel is multiplied by what the tilt makes of that light.
5. **Lit parts.** With `r_md5_glow` the glow picture is read by rule 1 and its borders made 1.3 times steeper, not 3: at 3 the
   coil's thin lit lines melted into blobs with black rims (`coil.png`: off, none, 1.3, 1.7, 3). It keeps no colour beside the
   line between its two pictures: under no alpha the picture holds colours that a smooth read would let through.
6. **Seams.** The atlas's ground is the first texel's colour joined to the first texel. The colours beside it are spread three
   texels into it before the two pictures are made, and a pixel's colour is kept between them, so the ground bleeds into no
   island. The grain has no pattern, and is laid in the skin's own texels, so it crosses no seam as a shape.

Enhanced draws the weapon in the hand in the forward pass with the motion (`rm_gb_entity_split`), Ray traced in the G-buffer's
raster, since its models are traced (`rm_rtm_entity_split`). So the detail is four pipelines: the skin's in the forward pass
(`rm_fragment_mv`), the glow picture's, and the raster's without and with the surface attachment (`rm_fragment_gbuf`).

Tried and dropped:

- **Borders redrawn as hard lines**, a pixel and a half wide wherever the two colours differ (the first version, and the card's
  "distance field"). The painting is airbrushed and dithered in 256 colours, it has no flat regions: in a flat preview the
  metal turned into blots and the coil into ink. Bounded steepening keeps the painter's ramps.
- **The steeper change as a shift along the line alone**: a brown between black and orange kept its green and lost its red,
  which drew green blots into the coil in the first frames. Hence the fading of rule 2.
- **The detail in one pass alone**: in the raster the first frames showed it on the glow picture alone, and in the forward
  pass not in Ray traced. Pictures in both looks found both.
- **The light's side sampled at four places beside the model** (it steps with the lightmap's samples), and **TASK432's
  pattern maker** (it draws by the rows of a wall texture that it knows; the grain is 20 lines of value noise of its own).

## Which pictures get it

`rm_skin_rows` (rm_skinpure.c) names three pictures with size and sum (`rm_md5_sum` of the decoded texels, so a PNG written
again by another program still counts, and a copy of `upscale_textures`, a mod's repaint or another palette does not):
`skin.pcx` 308x181 `65effd2a3d63b19f`, `md5/skin.png` 256x256 `f179d9790cace20f`, `md5/skin_glow.png` 256x256
`ceffd5341e8cb6a9`. Anything else under these names is drawn as ever, and `developer 1` prints its size and sum when it
loads: the 1232x724 copy that `upscale_textures` had made of the skin of 1997 was refused so in the picture runs. The other
glow pictures and the other weapons have no row.

## Cost

- Memory: two RGBA pictures with mipmaps for a skin: 2 x 256 x 256 x 4 x 4/3 = 699,051 bytes for the re-release's skin, as
  much for its glow picture, and 594,645 bytes for the skin of 1997.
- Load: one pass for the sum, a few for the ground, three to spread, one of nine reads for the two pictures, about 3 million
  steps for 65,536 texels, and two uploads. Nothing when `r_skin_detail` is 0 or the name has no row.
- A pixel of the weapon reads 13 texture samples where it read 1, takes 8 noise values and the screen derivatives of place,
  height and normal; a pixel of its glow picture reads 12 samples where it read 1. Nothing else in the frame changes.
- Frames a second at 5120x2880 on an M6: not measured here (no timing in this lane), open below; it will not be free.

## Checks and pictures

- `tests/metal/rm_skin_test.c`, run by `tests/check-ref-metal.sh` with 15 mutants: each rule above that is arithmetic.
- `rm_skin.c` must ask `R_BloomLook()` and name no look (a look asked by name misses the menu's Enhanced); the check fails otherwise.
- `equal.sh` builds the commit the lane started from and this one, plays the glow ticket's recording with the railgun in the
  hand in the four looks and compares every 30th frame as bytes: the base against `r_skin_detail 0`, which must be equal, and
  0 against 1, which must be equal in Stock and Retro and differ in the other two. Its lines go into the pull request.
- The pictures are made from game data and stay on the machine: `pictures.sh`, `equal.sh` and `sheet.py` in the artifact folder
  of the ticket. `owner.png` there is the owner's sheet: off beside on, at 5120x2880, in a light place,
  a dark place and while it fires.

## Open, and what the next weapon needs

- The owner has not yet said that it looks right; it stays off by default until then. The cost in frames is not measured.
- The slopes are taken from pixel to pixel (screen derivatives), so a grain near two pixels wide shows its pixels; the grain
  lies in texels, so it is drawn out where a texel is: both are visible on the skin of 1997, whose texels are longer.
- A next weapon needs a row for each picture (the `developer 1` line prints size and sum), a look at its ground (an atlas whose
  ground is not one joined colour needs another rule), and pictures: a skin with flat paint may take a higher `MTL_SKIN_GAIN`.
- `gl_texturemode GL_NEAREST` makes the four taps of the read single texels; the detail is made for the linear filters.
