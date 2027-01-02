# TASK460: every weapon in the hand has fine detail, as the railgun has (`r_skin_detail`, off by default)

[TASK437](TASK437.md) gave the railgun in the hand its detail up close. This page is the other ten weapons: which
pictures they are drawn from, what the railgun's rule gets wrong on them, the rule that replaces it, and what was
looked at. In work: the sections after the list are written as the rows land.

## The pictures

Read by a build that prints every picture under `models/weapons/v_*` as it loads, with `rm_md5_sum` of its decoded
texels (the sum a row holds), once with the re-release's models (`r_md5 1`, `r_md5_glow 1`) and once with those of
1997 (`r_md5 0`, `r_retexturing 0`). Each weapon has one skin in each set; eight of the re-release's have a glow
picture of the skin's size. The skins of 1997 hold every part twice: the right half is the other side, mostly dark.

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
