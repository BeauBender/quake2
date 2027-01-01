# TASK424: the lit parts of the detailed models glow

Card: TASK424 (#1798). The switch is `r_md5_glow` ([`doc/040_cvarlist.md`](../../doc/040_cvarlist.md)), off by
default: no look, preset or menu item sets it. Timing and the owner's look at the pictures are #1805.

## What it does

The re-release has, beside 141 of its MD5 skins, a picture `<skin>_glow.png` whose alpha marks the texels that give
light and whose colour is that light. With `r_md5 1` and `r_md5_glow` above 0, in the Enhanced and Ray traced looks,
a model that is drawn from its MD5 is drawn a second time with that picture: the same vertices, the picture's colour
times the strength, added to the colour that is there by the picture's alpha (`GL_SRC_ALPHA, GL_ONE`; the alpha of
the target stays). So the marked parts keep their colour in a dark room and are a little brighter in a bright one.
Nothing around the model is lit by it: the ray-traced scene does not know the glow.

- **The picture of a skin** (`rm_md5_glow_file`, `rm_md5pure.c`): `<x>_glow<ext>` for the image `<x><ext>`, with the
  image's own extension first, then `.png`, then `.tga`. It is looked for once, when a map
  first has the model with the switch above 0 (`RM_MD5_LoadGlows`, `rm_md5.c`), for every skin that has an image, and loaded as a skin is (`R_FindImage`).
- **When it is refused** (`rm_md5_glow_why`): no file, a file that did not load, or a picture that is not the size of
  its skin's image (the model's texture coordinates are the skin's). The model is then drawn as without, and one
  line says so when it loads: `r_md5: <model>: skin <image>: no glow: <why>`. A skin with no picture gets the line
  too, so the log of a map names every skin that shows none.
- **Which entity shows it** (`rm_alias_glow`, `rm_pure.c`): the look is Enhanced or Ray traced, by the
  bloom's rule (`R_BloomLook`): Enhanced is also what the menu and the presets write for it, `r_presentation 0` with a
  ray-traced layer's switch on. The first version asked for `r_presentation 1` and showed nothing there; its pictures
  of Enhanced were all taken with that value. The switch is above 0, and the entity is not a shell, not full-bright (it is as
  bright as its picture already), not see-through, and not one that the goggles draw red. The value of the switch is
  the strength, at most 1. The client draws a shell as a second entity round the body (`cl_entities.c`), so the body
  inside, a monster that a medic revives say, keeps its glow.
  Measured on 2027-01-01 in the demo `glowdark`, 9 frames: in the Enhanced that the menu writes, all 9 differ between
  `r_md5_glow` 0 and 1, only by brighter pixels, and with 1 they are equal to the byte to those of `r_presentation 1`.
  With the layers' switches at 0 (Stock) none of the 9 differs.
- **The skin decides** (`RM_MD5_Glow`): the picture is the one of the image that `RM_MD5_Pick` gave the draw. A
  monster whose skin number changes when it is hurt is drawn with that skin's picture from the same frame on, and a
  dead one keeps what its last skin has. A player's own skin draws the MD2 and shows none.
- **The draw** (`R_DrawAliasModel`, `rm_mesh.c`; `RM_PIPE_ALIAS_GLOW`, `rmb_resource.m`, `rmb_gbuf.m`,
  `rmb_encode.m`): in the pass after the model's. On a view with a G-buffer (both looks) that is the forward pass
  over the resolved image, where the shadows of the rastered models were drawn already: `R_DrawEntitiesSplit` calls
  the entity there when `R_AliasGlows` says its model has a picture. So the ray-traced shadows, the ambient
  occlusion and the Ray traced look's light of the model are under the glow and do not darken it. It tests the depth
  (`LEQUAL`) without writing it, and is drawn 8 of the depth's smallest steps nearer (`setDepthBias`), because the
  model under it was drawn by another vertex function (the G-buffer's), whose depth may differ in the last bit.
- **Room in the frame ring**: the model's and the shadow's draws hold their room from `RM_MD5_Pick` on (FIX357).
  The glow's draw holds none. It asks the ring for its bytes right before it draws (`rmb_ring_hold`, then
  `rmb_ring_release`), so it never takes what is held for another draw; in a frame without room the model is drawn
  without its glow. `tests/check-ref-metal.sh` holds that order in `rm_mesh.c`.
- **Off**: with `r_md5_glow 0` when a map starts no picture is looked for or loaded; with 0 at a draw, or in the
  Stock and Retro looks, no draw is made and `R_DrawEntitiesSplit` calls nothing more than before. The shaders did
  not change: the glow's pipeline uses the functions of the alias pipeline. The 1997 models (MD2) have no pictures.
  Turning the switch on from 0 applies on the next map. The first version read the pictures at a model's load alone, so a
  model that "measure speed" had loaded, which draws with 0, stayed dark until a `vid_restart`.

## The 141 pictures

Counted with the engine's own decoder (`IMGDEC_Decode`) by a local probe over the import. The question of the
ticket, what marks the glow in the 101 pictures with a palette: **the alpha, as in the 40 RGBA pictures.** Each of
the 101 has a `tRNS` chunk of one entry, which makes palette index 0 see-through; their alpha is 0 or 255 and never
between. The colour alone cannot be the mark: in 25 of the 101, and in 38 of the 40 RGBA pictures, more than half of
the texels outside the mark have a colour too. In 14 of the RGBA pictures some alpha is between 0 and 255 (the BFG in
the hand: all of its mark), so the alpha is a strength, not only a mask. Every picture is the size of its skin, and
every one marks at least one texel (the flyer's `pain`: one).

126 of them belong to a skin that a model of the 1997 game, its two mission packs or Threewave CTF names, and are
drawn. 15 do not, and are not drawn with those games' data: `boss1/skin2` and `pain2`, `gladiatr/skin2` and `pain2`,
`gunner/cskin` and `cpain`, the six `soldier/sold0*`, and `weapons/v_beamer/skin` are skins that only the re-release's
own models name; `objects/grenade3` and `objects/pointer` are models of the re-release alone. Nothing refuses them:
with a model file that names the skin they are drawn like the rest. The unit test
`rm_md5_glow_files_of_the_game` (`tests/unit/test_rm_md5.c`) holds the 141 names and the split of 126 and 15.

`objects/pointer` covers its whole skin with one colour (43, 255, 43) at an alpha of 128 of 255, over a skin that
is green already: the whole arrow would get half of that green added (22, 128, 22 of 255), a model that is never dark and whose
shading is flatter. It was not seen in a picture, since no model of these games names it.

| Picture (`models/…/md5/…_glow.png`) | Size | Kind | Texels marked | Share | Alpha between 0 and 255 | Drawn |
|---|---|---|---|---|---|---|
| `ammo/am_disr/skin` | 265x265 | palette | 1593 | 2.27 % | 0 | yes |
| `ammo/am_tesl/skin3` | 512x256 | palette | 169 | 0.13 % | 0 | yes |
| `items/adrenal/skin` | 256x256 | RGBA | 383 | 0.58 % | 0 | yes |
| `items/ammo/cells/medium/skin` | 256x128 | palette | 4415 | 13.47 % | 0 | yes |
| `items/armor/screen/skin` | 512x256 | palette | 1983 | 1.51 % | 0 | yes |
| `items/armor/shield/skin` | 256x128 | palette | 478 | 1.46 % | 0 | yes |
| `items/goggles/skin` | 256x256 | palette | 520 | 0.79 % | 0 | yes |
| `items/healing/large/skin` | 512x256 | palette | 1110 | 0.85 % | 0 | yes |
| `items/healing/medium/skin` | 512x256 | palette | 560 | 0.43 % | 0 | yes |
| `items/healing/stimpack/skin` | 256x256 | palette | 328 | 0.50 % | 0 | yes |
| `items/keys/green_key/k_skin` | 512x256 | palette | 3700 | 2.82 % | 0 | yes |
| `items/keys/key/skin` | 256x256 | palette | 3225 | 4.92 % | 0 | yes |
| `items/keys/pass/skin` | 256x256 | palette | 424 | 0.65 % | 0 | yes |
| `items/keys/power/skin` | 256x256 | palette | 2913 | 4.44 % | 0 | yes |
| `items/keys/pyramid/skin` | 256x256 | palette | 333 | 0.51 % | 0 | yes |
| `items/keys/red_key/red_skin` | 256x256 | palette | 3048 | 4.65 % | 0 | yes |
| `items/keys/spinner/skin` | 256x256 | palette | 56 | 0.09 % | 0 | yes |
| `items/keys/target/skin` | 256x256 | palette | 2435 | 3.72 % | 0 | yes |
| `items/mega_h/skin` | 256x256 | palette | 107 | 0.16 % | 0 | yes |
| `monsters/berserk/pain` | 256x512 | palette | 105 | 0.08 % | 0 | yes |
| `monsters/berserk/skin` | 256x512 | palette | 105 | 0.08 % | 0 | yes |
| `monsters/bitch/bi_pain` | 256x256 | palette | 163 | 0.25 % | 0 | yes |
| `monsters/bitch/bi_sk3` | 256x256 | palette | 163 | 0.25 % | 0 | yes |
| `monsters/bitch/pain` | 256x256 | palette | 270 | 0.41 % | 0 | yes |
| `monsters/bitch/skin` | 256x256 | palette | 270 | 0.41 % | 0 | yes |
| `monsters/blackwidow/pain` | 512x512 | palette | 1195 | 0.46 % | 0 | yes |
| `monsters/blackwidow/skin` | 512x512 | palette | 1201 | 0.46 % | 0 | yes |
| `monsters/blackwidow2/pain` | 512x1024 | palette | 8300 | 1.58 % | 0 | yes |
| `monsters/blackwidow2/skin` | 512x1024 | palette | 8294 | 1.58 % | 0 | yes |
| `monsters/boss1/pain` | 512x1024 | RGBA | 10299 | 1.96 % | 10276 | yes |
| `monsters/boss1/pain2` | 512x1024 | palette | 5898 | 1.12 % | 0 | no: no skin of the games names it |
| `monsters/boss1/skin` | 512x1024 | RGBA | 10299 | 1.96 % | 10276 | yes |
| `monsters/boss1/skin2` | 512x1024 | palette | 5898 | 1.12 % | 0 | no: no skin of the games names it |
| `monsters/boss2/pain` | 512x512 | palette | 3522 | 1.34 % | 0 | yes |
| `monsters/boss2/skin` | 512x512 | palette | 3556 | 1.36 % | 0 | yes |
| `monsters/boss3/jorg/pain` | 512x512 | palette | 334 | 0.13 % | 0 | yes |
| `monsters/boss3/jorg/skin` | 512x512 | palette | 334 | 0.13 % | 0 | yes |
| `monsters/boss3/rider/pain` | 512x512 | palette | 1896 | 0.72 % | 0 | yes |
| `monsters/boss3/rider/skin` | 512x512 | palette | 2269 | 0.87 % | 0 | yes |
| `monsters/brain/pain` | 256x256 | RGBA | 18 | 0.03 % | 0 | yes |
| `monsters/brain/skin` | 256x256 | RGBA | 18 | 0.03 % | 0 | yes |
| `monsters/carrier/pain2` | 512x512 | palette | 4040 | 1.54 % | 0 | yes |
| `monsters/carrier/skin` | 512x512 | palette | 5303 | 2.02 % | 0 | yes |
| `monsters/commandr/head/skin` | 128x256 | palette | 139 | 0.42 % | 0 | yes |
| `monsters/commandr/skin` | 512x512 | palette | 140 | 0.05 % | 0 | yes |
| `monsters/float/pain` | 256x512 | palette | 2963 | 2.26 % | 0 | yes |
| `monsters/float/skin` | 256x512 | palette | 3837 | 2.93 % | 0 | yes |
| `monsters/flyer/pain` | 512x512 | palette | 1 | 0.00 % | 0 | yes |
| `monsters/flyer/skin` | 512x512 | palette | 2 | 0.00 % | 0 | yes |
| `monsters/gekk/gekpain1` | 512x256 | palette | 1653 | 1.26 % | 0 | yes |
| `monsters/gekk/gekpain2` | 512x256 | palette | 3639 | 2.78 % | 0 | yes |
| `monsters/gladiatr/pain` | 256x512 | palette | 2927 | 2.23 % | 0 | yes |
| `monsters/gladiatr/pain2` | 256x512 | palette | 2222 | 1.70 % | 0 | no: no skin of the games names it |
| `monsters/gladiatr/skin` | 256x512 | palette | 2927 | 2.23 % | 0 | yes |
| `monsters/gladiatr/skin2` | 256x512 | palette | 2222 | 1.70 % | 0 | no: no skin of the games names it |
| `monsters/gunner/cpain` | 256x256 | RGBA | 598 | 0.91 % | 596 | no: no skin of the games names it |
| `monsters/gunner/cskin` | 256x256 | RGBA | 606 | 0.92 % | 603 | no: no skin of the games names it |
| `monsters/gunner/pain` | 256x256 | palette | 710 | 1.08 % | 0 | yes |
| `monsters/gunner/skin` | 256x256 | palette | 712 | 1.09 % | 0 | yes |
| `monsters/hover/pain` | 256x512 | palette | 31270 | 23.86 % | 0 | yes |
| `monsters/hover/rpain` | 256x512 | palette | 37074 | 28.29 % | 0 | yes |
| `monsters/hover/rskin` | 256x512 | palette | 37278 | 28.44 % | 0 | yes |
| `monsters/hover/skin` | 256x512 | palette | 29934 | 22.84 % | 0 | yes |
| `monsters/infantry/pain` | 256x512 | palette | 2 | 0.00 % | 0 | yes |
| `monsters/infantry/skin` | 256x512 | palette | 2 | 0.00 % | 0 | yes |
| `monsters/medic/pain` | 256x512 | palette | 1922 | 1.47 % | 0 | yes |
| `monsters/medic/rpain` | 256x512 | palette | 2855 | 2.18 % | 0 | yes |
| `monsters/medic/rskin` | 256x512 | palette | 2848 | 2.17 % | 0 | yes |
| `monsters/medic/skin` | 256x512 | palette | 1922 | 1.47 % | 0 | yes |
| `monsters/parasite/pain` | 256x512 | RGBA | 4 | 0.00 % | 0 | yes |
| `monsters/parasite/skin` | 256x512 | RGBA | 304 | 0.23 % | 0 | yes |
| `monsters/soldier/pain` | 256x256 | RGBA | 6 | 0.01 % | 0 | yes |
| `monsters/soldier/skin` | 256x256 | RGBA | 292 | 0.45 % | 0 | yes |
| `monsters/soldier/skin_lt` | 256x256 | RGBA | 732 | 1.12 % | 0 | yes |
| `monsters/soldier/skin_ltp` | 256x256 | RGBA | 624 | 0.95 % | 0 | yes |
| `monsters/soldier/skin_ss` | 256x256 | RGBA | 180 | 0.27 % | 0 | yes |
| `monsters/soldier/skin_ssp` | 256x256 | palette | 3 | 0.00 % | 0 | yes |
| `monsters/soldier/sold01` | 256x256 | palette | 300 | 0.46 % | 0 | no: no skin of the games names it |
| `monsters/soldier/sold01_p` | 256x256 | palette | 56 | 0.09 % | 0 | no: no skin of the games names it |
| `monsters/soldier/sold02` | 256x256 | palette | 452 | 0.69 % | 0 | no: no skin of the games names it |
| `monsters/soldier/sold02_p` | 256x256 | palette | 152 | 0.23 % | 0 | no: no skin of the games names it |
| `monsters/soldier/sold03` | 256x256 | palette | 99 | 0.15 % | 0 | no: no skin of the games names it |
| `monsters/soldier/sold03_p` | 256x256 | palette | 12 | 0.02 % | 0 | no: no skin of the games names it |
| `monsters/stalker/pain` | 512x512 | palette | 48 | 0.02 % | 0 | yes |
| `monsters/stalker/skin` | 512x512 | palette | 56 | 0.02 % | 0 | yes |
| `monsters/tank/cpain` | 512x512 | palette | 270 | 0.10 % | 0 | yes |
| `monsters/tank/cskin` | 512x512 | palette | 606 | 0.23 % | 0 | yes |
| `monsters/tank/pain` | 512x512 | palette | 129 | 0.05 % | 0 | yes |
| `monsters/tank/skin` | 512x512 | palette | 440 | 0.17 % | 0 | yes |
| `monsters/turret/skin` | 256x256 | palette | 4773 | 7.28 % | 0 | yes |
| `monsters/turret/skin1` | 256x256 | palette | 4839 | 7.38 % | 0 | yes |
| `monsters/turret/skin2` | 256x256 | palette | 4935 | 7.53 % | 0 | yes |
| `monsters/turretbase/skin` | 256x128 | palette | 69 | 0.21 % | 0 | yes |
| `objects/barrels/skin` | 512x256 | palette | 314 | 0.24 % | 0 | yes |
| `objects/dmspot/skin` | 256x256 | palette | 4142 | 6.32 % | 0 | yes |
| `objects/dmspot/skin2` | 256x256 | palette | 5653 | 8.63 % | 0 | yes |
| `objects/dmspot/skin3` | 256x256 | palette | 4154 | 6.34 % | 0 | yes |
| `objects/grenade/skin` | 64x64 | palette | 429 | 10.47 % | 0 | yes |
| `objects/grenade3/skin` | 256x256 | palette | 8377 | 12.78 % | 0 | no: no skin of the games names it |
| `objects/pointer/skin` | 128x128 | RGBA | 16384 | 100.00 % | 16384 | no: no skin of the games names it |
| `objects/rocket/skin` | 256x256 | palette | 6556 | 10.00 % | 0 | yes |
| `objects/trapfx/f_skin` | 128x128 | RGBA | 456 | 2.78 % | 0 | yes |
| `weapons/g_beamer/skin` | 512x512 | RGBA | 2995 | 1.14 % | 0 | yes |
| `weapons/g_bfg/skin` | 256x256 | palette | 22094 | 33.71 % | 0 | yes |
| `weapons/g_blast/base` | 256x256 | palette | 1895 | 2.89 % | 0 | yes |
| `weapons/g_boom/ripper` | 512x512 | RGBA | 50 | 0.02 % | 0 | yes |
| `weapons/g_chain/skin` | 256x256 | palette | 50 | 0.08 % | 0 | yes |
| `weapons/g_dist/skin` | 512x512 | RGBA | 9326 | 3.56 % | 7681 | yes |
| `weapons/g_etf_rifle/skin` | 256x256 | RGBA | 171 | 0.26 % | 0 | yes |
| `weapons/g_hyperb/skin` | 256x256 | RGBA | 41 | 0.06 % | 0 | yes |
| `weapons/g_launch/skin` | 512x512 | RGBA | 18 | 0.01 % | 0 | yes |
| `weapons/g_machn/skin` | 256x256 | RGBA | 48 | 0.07 % | 0 | yes |
| `weapons/g_nuke/skin` | 256x256 | palette | 1707 | 2.60 % | 0 | yes |
| `weapons/g_plaunch/proxskin` | 512x512 | RGBA | 12 | 0.00 % | 0 | yes |
| `weapons/g_rail/skin` | 256x256 | palette | 2760 | 4.21 % | 0 | yes |
| `weapons/g_rocket/skin` | 512x512 | RGBA | 711 | 0.27 % | 0 | yes |
| `weapons/g_shotg/skin` | 256x256 | RGBA | 57 | 0.09 % | 0 | yes |
| `weapons/g_shotg2/skin` | 256x256 | RGBA | 9 | 0.01 % | 0 | yes |
| `weapons/g_shotx/skin` | 512x512 | palette | 138 | 0.05 % | 0 | yes |
| `weapons/g_tesla/skin` | 128x256 | palette | 56 | 0.17 % | 0 | yes |
| `weapons/g_tesla/skin1` | 128x256 | palette | 247 | 0.75 % | 0 | yes |
| `weapons/g_tesla/skin2` | 128x256 | palette | 761 | 2.32 % | 0 | yes |
| `weapons/g_tesla/skin3` | 128x256 | palette | 1873 | 5.72 % | 0 | yes |
| `weapons/g_trap/skin_pu` | 256x256 | palette | 6512 | 9.94 % | 0 | yes |
| `weapons/grapple/skin` | 256x256 | RGBA | 23 | 0.04 % | 13 | yes |
| `weapons/v_beamer/skin` | 256x256 | RGBA | 14950 | 22.81 % | 10532 | no: no skin of the games names it |
| `weapons/v_beamer/skin1` | 256x256 | RGBA | 10369 | 15.82 % | 10368 | yes |
| `weapons/v_bfg/skin` | 256x256 | RGBA | 11101 | 16.94 % | 11101 | yes |
| `weapons/v_blast/skin` | 256x256 | RGBA | 691 | 1.05 % | 0 | yes |
| `weapons/v_boomer/r_skin` | 512x512 | RGBA | 24 | 0.01 % | 0 | yes |
| `weapons/v_dist/skin` | 256x256 | RGBA | 9371 | 14.30 % | 4568 | yes |
| `weapons/v_etf_rifle/skin` | 256x256 | palette | 174 | 0.27 % | 0 | yes |
| `weapons/v_handgr/skin` | 256x512 | RGBA | 8370 | 6.39 % | 0 | yes |
| `weapons/v_hyperb/skin` | 256x256 | RGBA | 80 | 0.12 % | 0 | yes |
| `weapons/v_launch/skin` | 256x256 | palette | 9 | 0.01 % | 0 | yes |
| `weapons/v_plaunch/proxskin` | 256x256 | palette | 5 | 0.01 % | 0 | yes |
| `weapons/v_rail/skin` | 256x256 | RGBA | 7005 | 10.69 % | 6947 | yes |
| `weapons/v_rocket/skin` | 256x256 | RGBA | 606 | 0.92 % | 603 | yes |
| `weapons/v_shotg/skin` | 256x256 | RGBA | 99 | 0.15 % | 0 | yes |
| `weapons/v_shotx/post_drk` | 256x512 | RGBA | 116 | 0.09 % | 52 | yes |
| `weapons/v_trap/t_skin2` | 512x512 | palette | 589 | 0.22 % | 0 | yes |

## Memory

A picture is loaded like a skin: RGBA8 with its smaller levels, 4/3 of width x height x 4 bytes. All 141 are
19.05 million texels, 101.6 MB; the 126 that are drawn are 17.06 million, 86.8 MiB (91.0 MB) if every model of the
games were loaded at once. A map loads only its own. About 2 % of those texels are marked; cutting each picture to
the box of its mark would need other texture coordinates and was not done.

## What was looked at

All of it in windows of 1280x720 pixels on the M6, `r_md5 1`, HDR off, frames captured by `pins_capture` from a demo
played with `timedemo 1`, once with `r_md5_glow 0` and once with `1`, compared pixel by pixel. Two demos were recorded
for it by console scripts: a light soldier, a gladiator, a box of cells, a large health box and a power shield in
front of a camera that does not move, where `mine2` starts the player (dark) and where `power1` does (bright); the
player holds the blaster, the BFG, the railgun and the hyperblaster in turn and then shoots the soldier. The scripts,
the demos, the frames and the composites (off beside on, 1:1) are local, not in the repository.

In every pair of both looks, in both places (17 moments each), a pixel either is equal or has become brighter: none
is darker, and the changed pixels are the same ones in Enhanced and in Ray traced (2524 in the first moment, 63520
with the railgun up). What is different:

- **The soldier, dark**: the lamp on its belt shows in orange; without, it is as dark as the cloth. Nothing else on
  it changes (1.1 % of its skin is marked).
- **The gladiator, dark**: the ring of its lens and the strip beside it shine red-orange; the body stays dark.
- **The BFG in the hand**: the cell at its side goes from a dull to a bright blue-green and the row of lights on top
  turns white. **The railgun**: the whole coil glows orange; with it the picture has 63520 pixels changed, 7 % of
  the frame, and it is by far the brightest thing in a dark room. **The blaster**: its red cell. With **the
  hyperblaster** up about as few pixels change as with the blaster.
- **Items on the floor**: the cross of the health box turns green, the cells of the ammunition box yellow-green.
- **In bright light**: the same parts are brighter than before (the lens, the lamp, the cells, the ammunition box),
  since the glow is added to a model that is lit already. Nothing looks burnt out in the window; the largest rise of
  a channel is 242 of 255 in Enhanced and 254 in Ray traced, on parts that were dark in the skin.
- **Hurt and dead**: after the first hits the soldier is drawn with its pain skin, and the lamp on its belt no
  longer shows: that skin's picture marks less. The gladiator beside it keeps its own. The soldier was then shot to
  pieces, so a whole dead body was not in the pictures; the rule is the skin's image alone (above).
- **Stock and Retro** (9 moments each): off and on are the same files, byte for byte.

**Faulty pictures**, one run: with six files of 13 bytes in place of the soldier's pictures and an 8x8 picture for
the gladiator's `skin`, lying beside the binary, the log has one `no glow: the glow picture did not load` line for
each of the soldier's six skins (the image loader prints a line of its own before each) and
`no glow: the glow picture is not the size of the skin` for the gladiator, and in the frames neither monster
differs from off; the items and the weapon still do.

**Steady or not**: on the still scene, every 4th frame, the gladiator's part of the picture (30 frames after the
first):

| | pixels that rose by more than 8 | summed rise, least to most | largest step between two frames | pixels that fell |
|---|---|---|---|---|
| Enhanced | 736 to 751 | 104545 to 106369 | 1.4 % | 0 |
| Ray traced | 736 to 751 | 104586 to 106374 | 1.4 % | 0 |
| Enhanced, MetalFX temporal at 0.67 | 807 to 823 | 94608 to 95492 | 0.6 % | 0 |
| Ray traced, MetalFX temporal at 0.67 | 807 to 825 | 94981 to 95961 | 0.7 % | 0 |

The gladiator breathes in its stand, which is the 1.4 %. Under the scaler the glow covers a tenth more pixels and is
a tenth weaker in sum, as a thing drawn at two thirds of the size and scaled up is; it does not grow from frame to
frame. Over demo1 and demo2, every 40th frame (18 and 16 pairs a variant): without a scaler no pixel fell in either
look; with the temporal scaler at most 5 pixels of a frame fell by more than 8 in demo1 and at most 379 in demo2
(Enhanced; 258 in Ray traced), beside 95000 that rose, in the frame where the railgun fills the corner. The pairs
are 40 frames apart, but a trail is in every single frame: with the scaler's history the mark would cover more pixels than without the
scaler, by as much as the model moved. In the same 34 frames of both demos, with the view and the models moving, it covers at most a third
more (1447 pixels for 1103, a lens far away), and at most 2 % more where the weapon in the hand fills the corner. That is the edge of a
small mark scaled up, and no trail.

## Left

- Timing at 5120x2880 and the owner's look at the pictures: #1805.
- "Off is the present picture" was held by construction and by the equal files in Stock and Retro, not by frames of
  a build without the change. No check of the gate compares a picture of the game.
- The frames on this page were taken on 2026-12-31, before main with FIX571, TASK420, TASK425 and TASK427 was merged in.
- The railgun and the plasma beam in the hand are large and bright at strength 1. The owner saw the railgun in a dark room on 2027-01-01 and
  leaves it so: a weapon in the hand has the strength of everything else.
- In bright light the glow is added, so a marked part is brighter than its skin. Taking the larger of the lit skin
  and the glow instead would leave a bright room as it is; it needs another blend.
- The 15 pictures that no skin of the games names, `objects/pointer` among them, were not seen drawn.
- A whole dead monster in a picture.
- The pictures take 4/3 x 4 bytes a texel of the whole skin for a mark of about 2 % of it.
- A mod that repaints a model's 1997 skin gets its MD2 ([FIX577](FIX577.md)) and so no glow. A mod that puts its own image in the *md5* folder
  beside the re-release's model keeps the MD5, and the re-release's marks shine over its paint, unless it brings a `_glow` picture too.
- With `r_bloom 1` the lit parts of monsters, items and the weapon in the hand get no halo: [TASK425](TASK425.md) does not
  count them among its sources. A rocket is one, so its lit parts do.
- The glow lights nothing: light from the marked parts in the Ray traced look would be a ticket of its own.
