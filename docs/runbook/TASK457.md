# TASK457: fire and smoke in place of an explosion's model

A trial, with no card yet: the owner asked what can be done about explosions that "look like balloons, like that are
kind of low polygon", now that the textures beside them are detailed. This page says what the game's explosion is made
of, which ways were weighed, what the trial draws and what holds it. Off by default.

## What the game's explosion is

The client (`src/client/cl_tempentities.c`) makes an entity for each explosion and hands it to the renderer as a model:

| The explosion of | Model | Frames of the run | Shown for |
|---|---|---|---|
| a rocket, a barrel's first blast, the plasma, monsters' rockets (`TE_ROCKET_EXPLOSION`, `TE_EXPLOSION1` and their kin) | `models/objects/r_explode/tris.md2`, frames `explode1` to `15` or `explodb1` to `15`, one of the two by chance | 15 | 1.4 s |
| a grenade, a barrel (`TE_GRENADE_EXPLOSION`, `TE_EXPLOSION2`) | the same model, frames `explodc1` to `19`: a column that rises about 100 units | 19 | 1.8 s |
| `TE_EXPLOSION1_BIG` | `models/objects/r_explode2/tris.md2`, which the base game's data does not hold | 15 | 1.4 s |
| the blaster's and the flechette's hit | `models/objects/explode/tris.md2`, 48 faces, 5 frames | 4 | 0.4 s |
| the BFG | the sprite `sprites/s_bfg2.sp2`, blended | 4 | 0.4 s |

The rocket's and the grenade's model has 264 faces on 140 points, four low balls stuck together, and seven skins of
184 by 76 texels, each one large and three small painted discs: near white, yellow, orange, dark red. The client draws it
opaque and at full brightness for its first ten frames of 0.1 s, changes the skin every second frame, then draws it
blended with an alpha of 6/16 that falls by 1/16 a frame (`CL_AddExplosions`, `ex_poly`). So:

- the outline and the facets are the shape: 264 flat faces, seen against a wall of a thousand texels;
- the blotches are the skin: discs of flat colour with a few hundred texels each;
- the hard line where it meets a wall, the jump of colour every 0.2 s and the jump from opaque to 6/16 are the way it is
  drawn: an opaque model in the depth buffer, a new skin, a new alpha.

`r_particle_soft` (TASK428) softens blended sprites and lights particles; it does nothing for this model. The bloom
(TASK425) takes it for a source of light, as it is at full brightness. A sharper skin on the same model leaves the
shape as it is.

## The ways that were weighed

| Way | What a player would see | Cost |
|---|---|---|
| The model kept, its outline dissolved in the fragment function (a noise, and the angle between the face and the view) | the facets go, the ball stays: four soft balls with the old skin's blotches, and the jump between skins | next to none; one function |
| Fire and smoke on squares that face the view, made by arithmetic | reads as fire from afar; near, and from inside, flat cards that cut through each other and through walls | low; an order to sort them in |
| A small volume walked in the fragment function, in the place and the size of the game's frame | fire with depth from any side and from inside, lumps that roll, an outline of its own, smoke that takes the room's light | 40 samples of a noise for each of its pixels, its pixels only; no texture |
| More smoke, sparks and embers that outlive the flash | a longer end to the burst | changes what the game says: more particles, longer life; not done |
| Smoke that takes the room's light | part of the third way here; for the particles it is `r_particle_soft` | one lookup of the light for each burst |

The third is what `r_burst` draws. The light an explosion throws on the room is TASK453's, and is not touched.

## What

`r_burst` (`0` by default, saved with the configuration, read each frame). With `1`, in the looks *Enhanced* and *Ray
traced* only, by the bloom's rule (`R_BloomLook`): `r_presentation 1` and `3`, and `0` with one or more of the ray-traced
layers on, which is how the menu and the presets write *Enhanced*. *Stock* with no such layer and *Retro* never have it
(`rm_burst_on`).

An entity is a burst when its model is one of the two `r_explode` models by name, it is at full brightness, and it is
not the view weapon, a shell, a beam or a model with a skin of its own (`rm_burst_takes`). For it:

- **Place, size, time.** The frame's box in the model file, mixed with the old frame's by the client's `backlerp`, around
  the entity's origin and turned by its angles, is the burst's box; an ellipsoid 1.4 times that box holds the fire, which
  ends inside it, in the mean at the box (`rm_burst_shape`). The age is the frame's place in its run of frame names
  (`explode1` .. `explode15`) in tenths of a second, the life the run's length less one, since the client shows the
  frames of a run but the last (`rm_burst_run`). Nothing is kept from frame to frame: the game says where and when at
  each frame, as it does for the model.
- **Never more than the model.** What is left of the burst (`mtl_burst_left`) is all of it for 0.85 s, then less, and
  at no age more than the model's own alpha; what a pixel covers is held to it (`mtl_burst_keep`). A monster behind a
  burst is seen no later than behind the model.
- **The picture.** Each pixel of the box walks 40 samples through the ellipsoid (`rm_fragment_burst`), to the level's
  depth and no further. At a sample: a noise of integer arithmetic, four sizes of it; an end of the burst that follows a
  few large lobes, so its outline is its own and not the ellipsoid; holes that eat it away at the end of its life; a
  heat that is white in the middle, falls towards a core that shrinks with the age, and falls with the age, so the
  lumps that stand out go to smoke first and the clefts burn longest; a colour from the heat (dull red, orange, yellow,
  white); smoke that takes the light of the room at the burst (`R_LightPoint`, which holds the explosion's own light),
  more on lumps and on top than in clefts. The lumps rise, and a slower noise turns them.
- **Two differ.** The noise's seed is made of the entity's origin and its yaw (`rm_burst_seed`), which the client
  draws by chance for each explosion; it is the same at every frame of one burst.

No picture and no table is read, of this game or of another. The arithmetic is in `common/mtl_burst_math.h`, which the
shader and the host test share.

## Where it is drawn

- `R_EntitySplit` sends a burst to the forward pass (a model at full brightness goes into the G-buffer otherwise), so
  the ray-traced layers never see a ball. `R_DrawAliasModel` asks `R_BurstDraw` first, which draws the faces of the box
  that look away from the eye (`rm_burst_box`; all six from inside, so standing in a burst is drawn too) through
  `rmb_draw_alias` with its own pipeline (`rmb_burst.m`), blended, at the depth where the view weapon's range ends: the
  weapon hides it, and the level hides it by the depth the fragment function reads.
- That depth is TASK428's copy (`rmb_gbuf_set_soft`, asked for by `R_BurstView` in a view that holds a burst). Nothing
  of it is copied a second time.
- The bloom's source pass draws the entity again, so with `r_bloom 1` the fire glows as the model did (seen in both
  looks, also with `r_hdr 1` and with `r_particle_soft`, `r_detail`, `r_skin_detail`, `r_rt_air`, `r_rt_live` and
  `r_rt_adapt` on).
- Where the fire cannot be drawn, the model is: no G-buffer view, no copy of the depth, a pipeline that was refused
  (one line says so, `ref_metal: r_burst is off: its pipeline was not built`, which the pin harness knows as a fallback:
  `scripts/pins.sh`), a frame with no run, a box that is no number or larger than 1024 units a side.
- The pipeline is made at the first burst and freed with the renderer (`R_BurstShutdown`).
- `optimize speed` measures the looks with `r_burst 0` (`Optimize_SpeedCvar`, `src/client/menu/optimize.c`), as it does
  with the other effects that nothing but a setting asks for; `optimize_speed_holds_all_that_the_frame_costs` of the unit
  tests is red without that line.

## What holds it

- `tests/metal/rm_burst_test.c`, run by `tests/check-ref-metal.sh` with 25 mutants of `rm_burstpure.c` and
  `common/mtl_burst_math.h`: the setting by look; which entity is a burst; the runs of the model's frame names; the
  box, what is refused; each pixel of the box covered once, from five places; never more cover than the game's rule,
  written again in the test from `CL_AddExplosions`, at every hundredth of a second; nothing at the rim; an outline
  whose distance from the middle differs by a fifth of the radius and more around it; a picture that changes by less
  than 8 of 100 in 1/60 s over its whole life; heat that only falls; smoke that is black in a black room; two seeds, two
  pictures.
- Frames: with `r_burst 0` every frame of the rocket's and the grenade's run is the base commit's to the byte in
  *Stock*, *Enhanced*, *Retro* and *Ray traced* (65 frames each, eight runs); with `r_burst 1` *Stock* and *Retro* are
  too, and *Enhanced* and *Ray traced* differ from the burst's first frame on.

## Left

- In *Enhanced* the frames after a burst differ a little from the old ones for about two seconds: the old ball was in
  the G-buffer and left a darker stain in the ray-traced shadows' memory; the fire is not in it and leaves none.
- The game's sparks are drawn after the fire and in front of it, also those behind it; on the white flash they show as
  dots.
- Where a burst stands in a niche, the niche's edge cuts it in a straight line, as it cut the model.
- A mirror of water and the ray-traced scene never held the ball and do not hold the fire.
- The fire does not shade itself: a lump has no lit and no dark side but by its height.
- From arm's length the fire is soft: the noise has four sizes and none finer.
- No speed was measured. The cost is 40 noise samples for each pixel of the burst's box; a burst that fills the screen
  is the worst case.
- `TE_EXPLOSION1_BIG`'s model is not in the base game's data and was not seen; the blaster's small burst and the BFG's
  sprite keep their pictures.
