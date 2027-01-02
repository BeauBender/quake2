# TASK428: explosion sprites fade where they meet the level, smoke and blood take its light

Card: TASK428 (#1802), with its changes of 2026-12-31: a soft edge for sprites only, not for the point-sized particles;
off in every preset, the setting is the only switch and no menu has it; the timing and the owner's look at the pictures
are #1805.

## What

`r_particle_soft` (`0` by default, saved with the configuration, read each frame). With `1`, in the looks *Enhanced* and
*Ray traced* only. *Enhanced* is `r_presentation 1`, and also what the menu and the presets write for it: `0` with one or
more of the ray-traced layers on (`r_rt_shadows`, `r_rt_sun`, `r_rt_ao`, `r_rt_water`). It is the rule of the bloom,
`R_BloomLook`. A first version asked for `r_presentation 1` by name, and did nothing for a player who chose *Enhanced* in
the menu.

- A blended sprite (the BFG's explosion, a sprite of an add-on) fades to nothing where it meets a wall or a floor, over
  a quarter of its smaller side, at least 2 and at most 16 units (`rm_sprite_soft`). Without it the sprite ends in a
  hard line where the level cuts it.
- A particle of smoke, dust or blood is multiplied by the light of the place it is in, the light a white model would
  have there (`R_LightPoint`, each part held to 0..1, with the dynamic lights). In a dark room it is dark, and the flash
  of an explosion lights the smoke beside it.

*Stock* with no such layer and *Retro* never have it, whatever is set (`rm_soft_on`). With `0`, and in those two looks, no
draw differs: no pipeline of it is made and no texture. The stock picture's own functions have the new branches
(`R_DrawParticlesOf`, `R_DrawSpriteModel`, `rmb_draw_alias`), and each asks the switch first.

Nothing of the count, the size, the colour index or the life of a particle changes: the client's list is read as before,
and only the colour that is drawn is darker for the particles that take light.

## Which particles take light

The client hands the renderer a place, a palette index and an alpha for each particle, and no kind (`particle_t` in
`src/client/vid/header/ref.h`, which is not changed). So the rule goes by the index (`rm_particle_lit` in `rm_pure.c`):

| Index | What the client uses it for | |
|---|---|---|
| 0 to 15, the greys | smoke of rockets and grenades (4 to 11), the dust of a shot (0 to 7), bubbles (4 to 11), flies (0), the core of the railgun's trail (0 to 15), the glitter of a teleport (7 to 14) | takes light |
| 232 to 239, the blood reds | blood (`0xe8`) | takes light |
| every other index | sparks, the blaster and explosions (`0xe0`), fire (`0xdc`), the BFG and teleporters (`0xd0`, `0xdb`), the railgun's spiral (`0x74`), splashes of water, slime and lava | as it comes |

Known and left so:

- The core of the railgun's trail is grey and takes light, its blue spiral does not. From the index alone the core
  cannot be told from smoke.
- The glitter where somebody is teleported (7 to 14, `CL_TeleportParticles`) lies in the same greys as smoke and dust, and takes light:
  in a dark place it is dark, where it glowed before. The renderer gets the index and the alpha alone, and both
  overlap with the smoke's; to tell it apart the client would have to hand over more than `particle_t` holds.
- Splashes (`0xb0`, `0x50`, `0xd0`) are left as they come: the slime's green is the BFG's.
- A particle over a place with no lit floor below it (the void outside a map) is black, as a model there is.

## In Ray traced with a brightness that follows

`r_rt_adapt` ([TASK433](TASK433.md)) lifts or lowers the world and the models by 0.5 to 4. The particles had the stock light
alone: in a hall lifted 4 times the smoke had a quarter of the wall's light, in a bright yard up to twice as much.

- The light of a particle's place is now multiplied by the brightness of the same view (`RM_RTDir_Bright`), then held at
  1 by its strongest channel, as the world's is, so that orange light past the most stays orange.
- The order holds: the view is handed over, with its brightness, before its raster, and the particles are drawn after the
  resolve. It is this frame's value, and 0 (the stock light alone) before this frame's view, with `r_rt_adapt 0`, where
  the tone pass is refused, and in a view that *Enhanced* lends to the air.
- What glows does not follow: sparks, bolts, fire, and a blended sprite, which is drawn at its own full brightness.
- Not followed: the contrast of `r_rt_adapt_contrast`, and the light that `r_rt_live` adds.
- The traced light of a wall can be far above 1 (beside a gun's flash), the stock light of a place is not by as much.
  Lowered to 0.7 there, such a wall stays at its most and the smoke before it gets an eighth darker.
- Translucent models (the puff where a bullet hits) are drawn over the traced picture in the stock light too, and do not
  follow: open.

The dust of a machine gun in base1, the game paused, so that off and on show the same dust. The mean of the dust's pixels
in red, of 255, and of the wall beside them:

| Place, brightness | | off | on |
|---|---|---|---|
| a dark wall, before, 3.5 | dust, wall | 10, 10 | 28, 28 |
| the same, now, 3.7 | dust, wall | 10, 9 | 33, 26 |
| a lit wall with `r_rt_adapt_goal 0.1`, before, 0.59 | dust, wall | 55, 45 | 42, 24 |
| the same, now, 0.58 | dust, wall | 58, 49 | 34, 26 |

A particle lets the wall through, so its pixels move with the wall without the rule too. Seen, the dust before the lifted
wall was black dots, and is dust now; before the lowered wall it shone, and no longer does.

Every 20th frame of demo1 with one seed, 35 a run, the build before this rule and after it: 0 differ in *Ray traced* with
`r_rt_adapt 0`, `r_particle_soft` 0 and 1, and in *Enhanced* (`r_presentation 1`), *Stock* and *Retro* with both on. With
`r_rt_adapt 1` two runs of one build differ, since a measure is read some frames later; held at 1 by its two limits they
do not, and then 0 differ with `r_particle_soft 0`.

## The light's cost is bounded

4,096 particles would be 4,096 walks of the map's tree. The light is looked up once for each cell of 32 units a view
(`rm_plight_cell`, 1,024 slots), and at most 256 times a view; a particle past that takes the last light found. The
host test walks 4,096 particles in 4,096 cells and counts 256 lookups. A particle that glows asks for none. The alias
shadows' light point is kept across the lookups (`R_LightPointAt`).

## What the depth read costs

The forward pass of a G-buffer view tests against the raster's depth texture, so a draw of that pass cannot read it.
The fading sprite reads a copy:

- Passes: none more. The copy is one blit between the resolve's passes and the forward pass, which were two passes
  before. It is made only in a view that has a blended sprite and the setting on; a view of particles alone copies
  nothing.
- Memory: one `Depth32Float` texture of the view's size, 4 bytes a pixel: 3.7 MB at 1280x720, 59.0 MB at 5120x2880
  (the size the view is drawn at, so less under a MetalFX scale). It is made at the first view that wants it, and
  freed with the G-buffer's attachments. The engine's log has its line, "r_particle_soft's depth copy".
- Pipelines: one, the blended alias pipeline with the fading fragment function (and its float16 variant under `r_hdr`),
  made at that first view.
- The blit is a copy between two textures of one format; Apple's documentation of `copy(from:to:)` asks for "the same
  pixel format and sample count" (`MTLBlitCommandEncoder`), and `Depth32Float` is no combined depth and stencil format.

The copy holds the level and the models of the raster. The view weapon is drawn in the forward pass and is not in it:
a sprite does not fade against the gun, and is hidden behind it by the depth test as before.

Not softened: the point-sized particles (the card's change); the explosions of rockets and grenades, which are models
in the game's own data, opaque for their first frames; beams; a sprite that is not blended (alpha 1, alpha-tested); and
any view that is not on the G-buffer path.

## Measured

The time is not measured here (#1805).

## What holds it

- `tests/metal/rm_glow_test.c`, on the host: `soft_rules` holds the rule over every index, the cache, the fade and the
  sprite's range; `soft_view` draws a spark, smoke and blood through the renderer's own code in a dark room, beside a
  light and with the setting off, in every look and in *Enhanced* as the presets write it, and at a brightness of 0.5, 1.5
  and 4. `tests/metal/rm_rtdirscene_test.c` holds which views have a brightness. Five mutants of this part are refused.
- `soft_at` in `tests/metal/rmb_look_probe.m`, on the GPU: a sprite at three distances from a wall through the real
  resolve, copy and pipeline, and the draws that must not fade.

## Pictures

Made in a window of 2600x1464 pixels, off and on from one demo with one seed, compared pixel for pixel and looked at
at 1:1. They stay outside the repository. *Enhanced* is run as the menu and the presets write it: `r_presentation 0`
with `r_rt_shadows`, `r_rt_sun`, `r_rt_ao` and `r_rt_water` on. Three demos: `demo1.dm2`; the BFG fired at the floor
and at a wall in `waste1`; and rockets and a blaster there, for their smoke.

| Pair | Look | What differs |
|---|---|---|
| BFG explosion, near the floor and a pillar | Enhanced, Ray traced | off: the sprite ends in straight lines where the level cuts it. On: no line is left. 532,948 pixels differ in Enhanced |
| BFG explosion at a wall | Enhanced | off: green flames with a cut edge between the pillars. On: they fade out towards the wall |
| smoke of a rocket in a dark cave | Enhanced | off: light grey discs. On: the dark gold of the gun and the walls beside them |
| smoke at a blaster's bolt | Enhanced | the smoke takes the light of the place; the bolt and the yellow sparks look as before |
| blood in a dark room (demo1) | Enhanced | off: bright red discs in a room that is nearly black. On: dark red, as dark as the room |
| blood in a red-lit view (demo1) | Enhanced | a little darker, still clearly red |

In *Enhanced* 4 of 32 frames of the BFG demo differ, 16 of 47 of the smoke demo and 33 of 58 of demo1; the others are
the same to the byte. The same demos of the BFG and the smoke in *Stock* and in *Retro*, with the setting 0 and 1:
0 differing pixels in 8 and 16 frames each.

*Ray traced* turns MetalFX's temporal scaler on below full size. That builds each picture from the ones before, so
after the first sprite its later frames differ all over, nearly all by 1 of 255. Two runs with the setting off were the
same to the byte, and with `r_metalfx 0` and full size the differences are those of *Enhanced*: 4 of 32 frames, at the
sprites.

Not run: `r_hdr 1`, MetalFX in *Enhanced*, and `gl1_pointparameters 0`. That off is the earlier picture follows from
the code: with 0 no new branch is taken. The gate does not compare pictures.

In a dark room the blood of a hit is hard to see with the setting on. That is what the card asks for. The owner's word
of 2027-01-01: blood takes its room's light with no lower limit, "Leave on".

## With the bloom

The bloom (TASK425) draws what gives light a second time, on black. Smoke, dust and blood are black covers there before
this rule is asked, so their light does not reach the halo. A fading sprite fades in that picture too, so its halo has no
hard line either.

## Left

- The time at 5120x2880 on an M6 in demo1 and demo2, and the owner's look at the pairs: #1805.
- Whether a preset or a menu row turns it on: not asked.
