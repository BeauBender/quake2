# TASK457: fire and smoke in place of an explosion's model

A trial: the owner asked what can be done about explosions that "look like balloons, like that are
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
- **Never more than the model.** What is left of the burst (`mtl_burst_left`) is all of it for 0.87 s, then less, and
  at no age more than the model's own alpha; what a pixel covers is held to it (`mtl_burst_keep`). A monster behind a
  burst is seen no later than behind the model. So the smoke after the first second is thin: the model's alpha is
  6/16 there and falls.
- **The picture.** Each pixel of the box walks through the ellipsoid (`rm_fragment_burst`), to the level's depth and
  no further, and stops where nothing behind is left to see: 40 samples for a burst whose radius is a fifth of its
  distance or more, 16 for one under 0.06 of it, all 40 for its first 0.3 s (`mtl_burst_steps`). At a sample: a noise
  of integer arithmetic, four sizes of it; an end of the burst that follows a few large lobes, so its outline is its
  own and not the ellipsoid; a colour from the heat (dull red, orange, yellow, white); smoke that takes the light of
  the room at the burst (`R_LightPoint`, which holds the explosion's own light), more on lumps than in clefts. The
  lumps rise, and a slower noise turns them.
- **The flash.** For its first tenth of a second the burst is smaller (`mtl_burst_young`) and 1.8 times as bright
  as its colours (`mtl_burst_flash`; with `r_bloom 1` that glows). White is in its middle only: while it is young its
  skin is thin and never hotter than orange at its face, yellow under it (`mtl_burst_skin`, `mtl_burst_thin`), and from
  0.35 s on nothing is hotter than yellow.
- **The fire.** It burns to the end of the game's opaque second: nothing is eaten away before six tenths of the life
  (`mtl_burst_eaten`), the core reaches past the rim for 0.7 s and shrinks after (`mtl_burst_core`), and what burns
  keeps its heat for 0.7 s (`mtl_burst_cool`). The lumps that stand out go to smoke first and the clefts glow until
  about 0.9 s; after a second it is smoke with a dull core.
- **The smoke.** The side that faces the burst's middle has the light of what still burns there, warm and weak, and
  none once that is cold; the lower side is darker than the top (`mtl_burst_smoke`). In a dark room it is dark.
- **A column.** A burst whose box is taller than wide (`mtl_burst_column`: from 1.05 times as tall as wide, in full
  from 1.38 times; in the frames that were looked at, a grenade's about half a second after it starts) is a column: its foot thins to a stem, the more the older it is, and its top stands out as a cap (`mtl_burst_reach`).
  The top rises as the game's box does.
- **At a wall.** Over the last ten units before the level the burst thins (`mtl_burst_touch`), so it meets a floor or
  a wall without a line. An edge that stands in front of the burst still hides it with a line, as it must.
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
- After the fire a second draw of the same faces writes no colour and gives the burst's opaque part a depth
  (`rm_fragment_burst_depth`, `mtl_burst_solid`: inside the burst's end by 0.14 of the radius, while all of it is
  left). The depth is that of the place where the ray enters the ellipsoid (`mtl_burst_front`), never nearer than the
  box is drawn: the game's sparks, which are drawn after the fire, are hidden behind that part and inside the burst in
  front of it, as the model hid them, and those that have left the burst towards the eye show. The depth test keeps the
  level, a monster and the view weapon in front as they are.
- The bloom's source pass draws the entity again, so with `r_bloom 1` the fire glows as the model did.
- Where the fire cannot be drawn, the model is, never nothing: no G-buffer view, no copy of the depth, a pipeline that
  was refused (one line says so, `ref_metal: r_burst is off: its pipeline was not built`, which the pin harness knows
  as a fallback: `scripts/pins.sh`), a pipeline that cannot be bound in the pass that is open (`rmb_draw_alias` gives
  0 and `R_BurstDraw` hands the entity back), a frame with no run, a box that is no number or larger than 1024 units a
  side. Without the depth's pipeline the fire is drawn and the sparks are not hidden.
- The pipeline is made at the first burst and freed with the renderer (`R_BurstShutdown`).
- `optimize speed` measures the looks with `r_burst 0` (`Optimize_SpeedCvar`, `src/client/menu/optimize.c`), as it does
  with the other effects that nothing but a setting asks for; `optimize_speed_holds_all_that_the_frame_costs` of the unit
  tests is red without that line.

## What holds it

- `tests/metal/rm_burst_test.c`, run by `tests/check-ref-metal.sh` with 44 mutants of `rm_burstpure.c` and
  `common/mtl_burst_math.h`: the setting by look; which entity is a burst; the runs of the model's frame names; the
  box, what is refused; each pixel of the box covered once, from five places; never more cover than the game's rule,
  written again in the test from `CL_AddExplosions`, at every hundredth of a second; nothing at the rim; an outline
  whose distance from the middle differs by a fifth of the radius and more around it; a picture that changes by less
  than 8 of 100 in 1/60 s over its whole life; heat under the skin that only falls; smoke that is black in a black
  room once the burst is cold; two seeds, two pictures; a flash that is white in its middle and has little blue at its
  edge; fire at 0.8 s and dark smoke at 1.2 s; the samples by size; the thinning before the level; what is a column,
  its stem and its cap; the depth as `mtl_soft_dist` the other way round; and that a ray through the part that has a
  depth covers 85 of 100 and more of what is behind it.
- Frames: with `r_burst 0` every frame of the rocket's and the grenade's run is the base commit's to the byte in
  *Stock*, *Enhanced*, *Retro* and *Ray traced* (65 frames each, eight runs); with `r_burst 1` *Stock* and *Retro* are
  too, and *Enhanced* and *Ray traced* differ from the burst's first frame on.
- The draws are not under a test: that the model is drawn where the fire's pipeline cannot be bound, and the depth's
  draw, are read in `rm_burst.c` and seen in frames only.

## Left

- In *Enhanced* the frames after a burst differ a little from the old ones for about two seconds: the old ball was in
  the G-buffer and left a darker stain in the ray-traced shadows' memory; the fire is not in it and leaves none.
- The sparks that have left the burst towards the eye show on it, as they showed on the model, and those before its
  thin edge do too. The depth of that part is
  written into the view's depth, as the model's was; what is drawn later in the forward pass behind it (glass, water)
  is hidden there, where the fire covers it anyway.
- A mirror of water and the ray-traced scene never held the ball and do not hold the fire.
- The smoke's lit side is by its distance from the middle and by its height; no lump throws a shadow on another.
- From arm's length the fire is soft: the noise has four sizes and none finer.
- The flash's first tenth of a second is over before a frame of 0.1 s shows it: a capture that draws one picture
  for each of the game's frames begins after it, and it was not looked at in play.
- No speed was measured. The cost is 16 to 40 noise samples for each pixel of the burst's box, fewer where it is
  opaque early; a burst that fills the screen is the worst case.
- The upscalers that read the view's motion (`r_metalfx`) were not tried with it: the fire writes no motion.
- `TE_EXPLOSION1_BIG`'s model is not in the base game's data and was not seen; the blaster's small burst and the BFG's
  sprite keep their pictures.
