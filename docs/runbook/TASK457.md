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

An entity is a burst when its model is one of the two `r_explode` models by name and the file is the game's own (its
size and the 64-bit FNV-1a sum of its bytes are in `rm_burst_files`, asked once when the model is read: `R_BurstFile`; a
mod's model under that name keeps its picture, as the screens of TASK449 leave a mod's file alone), it is at full
brightness, and it is
not the view weapon, a shell, a beam or a model with a skin of its own (`rm_burst_takes`). For it:

- **Place, size, time.** The frame's box in the model file, mixed with the old frame's by the client's `backlerp`, around
  the entity's origin and turned by its angles, is the burst's box; an ellipsoid 1.4 times that box holds the fire, which
  ends inside it, in the mean at the box (`rm_burst_shape`). The age is the frame's place in its run of frame names
  (`explode1` .. `explode15`) in tenths of a second, the life the run's length less one, since the client shows the
  frames of a run but the last (`rm_burst_run`). Nothing is kept from frame to frame: the game says where and when at
  each frame, as it does for the model.
- **Never denser than the model, but wider.** What is left of the burst (`mtl_burst_left`) is all of it for 0.87 s, then
  less, and at no age more than the model's own alpha; what a pixel hides of the picture behind it is held to that
  (`mtl_burst_keep`). So at no place is the burst denser than the ball was at that age, and the smoke after the first
  second is thin: the model's alpha is 6/16 there and falls. Since [TASK461](TASK461.md)
  that smoke has a share of its own, above the model's alpha at that age ("The end of a burst is smoke" there). The density falls to nothing at the outline. But the
  outline is not the ball's ("How wide it is"): beside the ball the fire hides something that the ball left free, and a
  monster that stands there is seen later than with `r_burst 0`.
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
  about 0.9 s; after a second it is smoke with a dull core. Since [TASK461](TASK461.md) the fire is out by 1.2 s
  (`mtl_burst_out`).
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
- **Their turn.** The bursts of a view are not drawn at their places in the list of entities. `R_BurstDraw` keeps them
  (64 at the most; one more is drawn at its place, as before), and `R_BurstFlush` draws them in two turns around the
  view's see-through faces, water and glass, which are drawn after every model and after the particles and write no
  depth. A burst whose middle stands behind such a face, seen from the eye, is drawn before those faces, after the other
  entities: the face is painted over it as over everything behind it. Every other burst is drawn after them, so that a
  face behind it is not painted over its thin rim; before this the water and the glass took the fire outside its opaque
  core, with a hard line round the core. The rule is on the processor, one test for a burst and a face: whether the
  straight way from the eye to the burst's middle goes through the face's flat polygon (`rm_burst_crossed`, over the
  faces `R_DrawAlphaSurfaces` draws next: `R_BurstCrossed`, `R_AlphaSurfaceAfter`; `rm_burst_side`). It is the same for water and glass,
  from above the water and from under it. The fire still stops softly at the level's own depth in either turn.
- **Half in the water.** The rule goes by the middle. A burst whose middle is on the eye's side of the face is drawn
  whole after it: the part of it that is under the water is not tinted and not bent by the water. One whose middle is
  behind the face is drawn whole before it: the water is painted over all of it but its opaque core, also over the
  part that stands out of the water, so there the old fault stays, a film over the rim. A burst that sinks through the
  face changes from the one to the other between two frames.
- **From far to near.** Each turn draws its bursts from the farthest to the nearest by the distance of their middles
  from the eye (`rm_burst_order`), the opaque and the fading ones in one order, so a nearer burst is painted over a
  farther one; before this the order was the client's list. Two at one distance keep the list's order.
- **The sparks.** The particles are drawn before the see-through faces, so before every burst that is not behind one:
  the fire is painted over the game's sparks as far as it covers them. A spark inside the burst's outline is seen
  through its thin parts only, whether it is before the burst or behind it; one outside the outline shows. Before this
  a spark before the burst showed on it.
- That depth is TASK428's copy (`rmb_gbuf_set_soft`, asked for by `R_BurstView` in a view that holds a burst). Nothing
  of it is copied a second time.
- After the fire a second draw of the same faces writes no colour and gives the burst's opaque part a depth
  (`rm_fragment_burst_depth`, `mtl_burst_solid`: inside the burst's end by 0.14 of the radius, while all of it is
  left). The depth is that of the place where the ray enters the ellipsoid (`mtl_burst_front`), never nearer than the
  box is drawn: for a burst behind a see-through face, whose sparks are drawn after it, they are hidden behind that
  part and inside the burst in front of it, as the model hid them, and those that have left the burst towards the eye
  show. The depth test keeps the level, a monster and the view weapon in front as they are.
- The bloom's source pass draws the entity again, so with `r_bloom 1` the fire glows as the model did.
- **Under MetalFX's denoiser** (`r_metalfx 3` with `r_rt_denoiser 2`). That scaler is given the view's colour together
  with the G-buffer's albedo, normal and depth, and the fire is in no G-buffer: at a burst's pixels it was told of the wall
  behind. The fire came out with the wall's lines in it, as dark lines and grey blocks, and its smoke was smeared and
  stayed. So under this scaler a burst on the eye's side of the see-through faces is not drawn into the small view
  (`rm_burst_when`): `R_BurstFlush` hands it on in its turn, and the scaler draws it once its output is in the frame
  (`rmb_burst_fx_late`, which `rmb_fx_upscale` calls after TASK443's specks), over the picture at its own size, as
  without a scaler. The other scalers, no scaler and `r_burst 0` take none of this path.
  - **What hides it.** After the scaler there is no pass with a depth test, and the only depth is the small view's. The
    fragment (`rm_fragment_burst_late`) reads that depth at the four places around its pixel (`mtl_burst_late_at`, the
    scaler's jitter taken out), walks its ray once and keeps a sum for each place (`rm_burst_walk`). A place nearer than
    the burst's box was drawn, which is the view weapon's range, lets nothing through; any other lets the burst through as
    far as the level, with the thinning before it (`mtl_burst_wall`). The pixel is the four sums by their shares
    (`mtl_burst_share`). So the fire ends at the edge of a wall, of a monster and of the view weapon over one pixel of the
    small view, without that view's stairs. The depth is the view's at its end: it holds the models of the forward pass,
    which the copy that the fire reads in the view does not, so under this scaler such a model hides a burst behind it.
  - **Its order.** The specks first, then the bursts from far to near, as in the view. All else of the view is under
    them, as it is where the bursts have the view's last turn.
  - **The screen's blend** (`R_PolyBlend`: the red of a hit, a tint under water) is laid over the view after the bursts,
    so it is under a fire that is drawn later. The fire takes it itself (`mtl_burst_under`), and the sum is what the blend
    over the fire was.
  - **The bloom** is as it was: its source pass draws the burst into a picture of its own, which no scaler reads.
  - **Behind water or glass** a burst keeps its turn in the small view, and the fault with it: after the scaler the face
    could no longer be painted over it.
  - Where the late pipeline cannot be built (one line says so: `ref_metal: r_burst is off after the scaler, the fire
    stays in the small view: its pipeline was not built`, which the pin harness takes for a fallback by the words it
    knows already, `r_burst is off`), and for a burst past the 64 that wait, the fire is drawn in the view as before.
- **What Apple's scaler has for such things, and why none of it was taken.** `MTLFXTemporalDenoisedScaler` takes three
  textures that speak of see-through things. The SDK's header (`MetalFX.framework/Headers/MTLFXTemporalDenoisedScaler.h`)
  and Apple's documentation of the three properties say, word for word:
  - `transparencyOverlayTexture`: "Use this RGBA texture to provide to the denoiser an overlay with your transparent
    pixels, such as the output of your particle systems. MetalFX interprets this to be a texture in linear color space,
    with the RGB channels ranging between `0` and infinity, and the alpha channel in the range `[0,1]`, representing the
    opacity of the pixel."
  - `reactiveMaskTexture`: "This texture helps guide the denoiser when objects move quickly in a scene with inaccurate
    motion information, such as when they involve alpha blending. In these situations, you can get better results by
    guiding MetalFX whether to favor the current frame on a per-pixel basis with a reactive mask texture." A value
    "Equal to `1.0` tells MetalFX to ignore temporal history for the corresponding pixel".
  - `denoiseStrengthMaskTexture`: "Use this single-channel texture to mark, at a per-pixel level, areas that this
    denoiser ignores. To configure a pixel that the denoiser ignores, provide `1.0` as the value at that pixel's
    corresponding location on this texture."

  That is all the text says. It does not say whether the overlay's colours are to be multiplied by its alpha, how the
  overlay is enlarged, nor what the picture is at a pixel that the denoiser ignores. None of the three was built or run
  here, so how a burst would look through them is not known. What is known without a run: the overlay is one layer over
  the whole view, so it puts a burst behind glass no more than the late draw does; it wants the fire drawn into a second
  picture of the view's size in a pass of its own, in linear colour where the view's is not; and the fire would be drawn
  at the small size and enlarged. The two masks would leave the fire in the view, in its order and behind glass too, but
  each wants the fire's cover at every pixel in a texture of its own: the fire walked a second time, or one more
  attachment on every pipeline of the forward pass. The header marks `reactiveMaskTextureUsage` of this scaler as of
  macOS 27.0, and the renderer makes the scaler from macOS 26.0 on. The late draw is the way TASK443's specks already
  go, and all of it is the renderer's own arithmetic, which the host test holds.
- Where the fire cannot be drawn, the model is, never nothing: no G-buffer view, no copy of the depth, a pipeline that
  was refused (one line says so, `ref_metal: r_burst is off: its pipeline was not built`, which the pin harness knows
  as a fallback: `scripts/pins.sh`), a pipeline that cannot be bound in the pass that is open (`rmb_draw_alias` gives
  0 and `R_BurstDraw` hands the entity back), a frame with no run, a box that is no number or larger than 1024 units a
  side. Without the depth's pipeline the fire is drawn and the sparks are not hidden.
- The pipeline is made at the first burst and freed with the renderer (`R_BurstShutdown`).
- `optimize speed` measures the looks with `r_burst 0` (`Optimize_SpeedCvar`, `src/client/menu/optimize.c`), as it does
  with the other effects that nothing but a setting asks for; `optimize_speed_holds_all_that_the_frame_costs` of the unit
  tests is red without that line.

## How wide it is

The lobes of the burst reach past the ball in most directions. Worked out with the renderer's own arithmetic against
the triangles of the model's frames: parallel rays from four sides, three seeds, the middle of each tenth of a second,
nothing in the way. "Fire" is where the burst hides at least half of what the model's alpha at that age would.

| run | age | fire beside the ball, as a share of the ball's own area | its farthest point past the ball's |
|---|---|---|---|
| a rocket's (`explode`, `explodb`) | the first tenth | a fifth | 1 to 2 units |
| | up to 1.2 s | 26 to 69 in 100 | 2 to 14 units |
| a grenade's (`explodc`) | up to 0.8 s | 14 to 60 in 100 | 2 to 12 units |
| | 0.8 to 1.3 s | 1.0 to 2.6 times the ball: the model narrows to a stem and the fire does not | 9 to 13 units |

After 1.2 s (a rocket's) and 1.3 s (a grenade's) less than half of the model's alpha is left anywhere. On the sheet of a
recorded explosion the same is seen: the fire reaches past the ball's outline at the sides and at the top. At the very
start it is the other way round: in the first sixtieths of a second it is smaller than the ball.

## What holds it

- `tests/metal/rm_burst_test.c`, run by `tests/check-ref-metal.sh` with 68 mutants of `rm_burstpure.c` and
  `common/mtl_burst_math.h`: the setting by look; which entity is a burst; the runs of the model's frame names; the
  box, what is refused; each pixel of the box covered once, from five places; never denser than the game's rule,
  written again in the test from `CL_AddExplosions`, at every hundredth of a second; nothing at the rim; an outline
  whose distance from the middle differs by a fifth of the radius and more around it; a picture that changes by less
  than 8 of 100 in 1/60 s over its whole life; heat under the skin that only falls; smoke that is black in a black
  room once the burst is cold; two seeds, two pictures; a flash that is white in its middle and has little blue at its
  edge; fire at 0.8 s and dark smoke at 1.2 s; the samples by size; the thinning before the level; what is a column,
  its stem and its cap; the depth as `mtl_soft_dist` the other way round; and that a ray through the part that has a
  depth covers 85 of 100 and more of what is behind it; the game's own file of
  each model by size and sum, and a mod's file of that name left alone; the order of 2 to 64 bursts from far to near,
  two at one distance in the list's order; the way from the eye to a burst through a pool's face and a pane, from
  either side, beside the face, with an end in its plane, and a burst that sinks through the face and changes its turn
  once.
- `tests/check-ref-metal.sh` reads two things in the source, since no host test draws: `rm_rtscene.c` leaves a model
  that the fire stands in for out of the traced scene, and `rm_main.c` calls `R_BurstFlush` before the see-through
  faces of a G-buffer view and after them.
- Under MetalFX's denoiser, in the same host test (`test_late`): who is drawn when, a burst before the see-through
  faces after the scaler and only under the denoiser, one behind them never; the depth's place under a pixel of the
  picture, for five jitters and a view that does not begin at the picture's corner, against a place of the world put
  through the view's matrix and through the late one; the matrix without the jitter, the jitter laid on as
  `rm_gb_jitter` does, written again in the test; no draw for a rectangle without an area; the four shares; the level
  as the fire in the view has it, and nothing behind the view weapon's range; an edge of the small view's depth, where
  each pixel of the picture shows at most half more of the burst than the one before and the half-way place is within
  half a pixel of the small view of the edge; the screen's blend under the fire against the blend over it. And read in
  the source: `R_BurstFlush` asks `rm_burst_when` with the scaler that the specks ask for, the glow's burst is never
  handed on, `R_BurstView` forgets the bursts that waited, `rmb_fx_upscale` draws them after its blit and after the
  specks under the denoiser alone, and the fire in the view reads one place of the depth where the late one reads four.
- Frames: with `r_burst 0` every frame of the rocket's and the grenade's run is the base commit's to the byte in
  *Stock*, *Enhanced*, *Retro* and *Ray traced* (65 frames each, eight runs); with `r_burst 1` *Stock* and *Retro* are
  too, and *Enhanced* and *Ray traced* differ from the burst's first frame on.
- The draws are not under a test: that the model is drawn where the fire's pipeline cannot be bound, and the depth's
  draw, are read in `rm_burst.c` and seen in frames only.
- Frames of the late fire, the base commit's renderer beside this one, 1280 by 720 with the view at half size, steps of
  1/30 s: a barrel, a rocket close and far, a burst half behind a pillar, one before a pane, one behind it, one behind
  the view weapon. With `r_metalfx 2` every kept frame of five of them is the base's to the byte (98 to 219 frames each). A
  burst before and behind a pane, each fourth frame (110): to the byte in *Stock*, *Enhanced* as the menu writes it,
  *Retro* and *Ray traced* with no scaler, with `r_metalfx` 1 and 2, and with `r_burst 0` and no scaler; in *Stock*
  and *Retro* also with `r_metalfx 3`, `r_rt_denoiser 2` and `r_burst 0`. In *Enhanced* and *Ray traced* the frames of
  that last setting differ between two runs of one and the same build, the base's too (97 of 110, by 7 of 255 at the
  most): under this scaler no frame can be held to the byte, and that `r_burst 0` draws nothing new there is read in
  the source. With `r_metalfx 3` and `r_burst 1` the wall's lines are gone from the fire and the smoke ends when it
  does with `r_metalfx 2`, in each scene but the burst behind the pane, which is as it was.
- The repairs after the first review, on frames of recorded explosions, each demo drawn once by the commit before
  them and once with them: with `r_burst 0` no frame differs in *Stock*, *Enhanced* as the menu writes it, *Retro* and
  *Ray traced*, and with `r_burst 1` none in *Stock* and *Retro* (a rocket's and a grenade's run, 65 frames each; a
  burst before a pool and two bursts, 50 each; a burst before a pane and one behind it, 49). The last frame of the
  pool's and the two bursts' runs is left out of the count: it differs from run to run with one and the same build,
  also with the one before the repairs (seven rounds of the pool's run in *Retro*). With `r_burst 1`, in *Enhanced*
  and *Ray traced*, with `r_refract` 0 and 1: the fire before the pool and before the pane is whole where the water and
  the glass cut it; of two bursts the nearer is over the farther; with `r_rt_mirror_models 1` the water shows no ball
  under the fire.

## Left

- In *Enhanced* the frames after a burst differ a little from the old ones for about two seconds: the old ball was in
  the G-buffer and left a darker stain in the ray-traced shadows' memory; the fire is not in it and leaves none.
- The sparks inside a burst's outline are under the fire now, also those that have left it towards the eye, which
  showed on the model and on the fire before ("Where it is drawn"). The depth of the opaque part is written into the
  view's depth, as the model's was; for a burst behind water or glass, what is drawn later behind it is hidden there,
  where the fire covers it anyway.
- **No mirror shows the fire, and the ball is gone from them.** In *Enhanced* the water's mirror showed the ball: the
  model was in the G-buffer picture that the water reads, and the fire is the forward pass's, drawn after it. With
  `r_burst 1` an explosion over water has no image in it: a loss against `r_burst 0`. In *Ray traced* with
  `r_rt_mirror_models 1` ([TASK442](TASK442.md)) the mirrors of water and of polished metal showed the ball under
  the new fire; a model the fire stands in for is now in no ray's scene (`RM_RT_Frame` asks `R_BurstTakes`), so they
  show neither ball nor fire, and no black shape, and the ball throws no traced shadow either. Where the fire cannot
  be drawn and the model is drawn in its place, the mirrors still leave it out.
- A mirrored fire was not built. What it would take: the view's bursts (each `rm_burst_u_t`, a few at the most) handed
  to the two passes that walk a mirrored ray (`rm_rtdir_mirror_walk` for metal, the water's path in `rm_rtwater.metal`);
  there the ray's stretch inside each ellipsoid, and the same function of the noise along it
  (`common/mtl_burst_math.h`, which those shaders can include as `rm_burst.metal` does) with some eight samples, laid
  over what the ray meets behind it. The arithmetic is there; the work is the plumbing of the bursts into two compute
  passes and a host test that holds the mirrored walk to the view's. *Enhanced*'s water, which reads the picture
  before the forward pass, would need the fire in that picture: another way, not this one.
- **A burst in the water's face** is whole on one side of it ("Half in the water").
- **A pane that is a model of its own.** The rule reads the level's see-through faces and those of the inline models
  as the world's buffers hold them, where `R_DrawAlphaSurfaces` draws them; a pane that has moved from there is judged
  where it was built.
- **A model drawn forward before a burst** (one at full brightness; every monster while the goggles are on) is not in
  the depth the fire reads, so a burst behind it is painted over it (the first review's N1). The order does not mend
  it: such a model is sometimes before the burst and sometimes behind it. The depth would: the fire's fragment giving
  the depth of the place where its ray enters the ellipsoid, as `rm_fragment_burst_depth` does for the core, so that
  the pass's own depth test holds the fire behind what the forward pass drew nearer. Not built: no scene of it was
  drawn here.
- **The game's files.** The list holds the original game's `r_explode` (37464 bytes) and Ground Zero's `r_explode2`
  (37464 bytes). The re-release's files were not read; if they differ, its explosions keep the model.
- The smoke's lit side is by its distance from the middle and by its height; no lump throws a shadow on another.
- From arm's length the fire is soft: the noise has four sizes and none finer.
- **The flash** is over before a frame of 0.1 s shows it. It was looked at since in steps of 1/60 s: a small white core
  with a yellow edge, smaller than the game's ball, which grows into orange fire within the first tenth of a second.
  In that bright core, without a scaler, a fine pattern of dots can be seen at the picture's own size: the grain of
  the rays' start.
- **The end.** On a film of 30 pictures a second the dark smoke after the fire is hardly seen: an orange haze thins and
  is gone, while the game's model still stands there as a pale disc. Since [TASK461](TASK461.md) the end is dark smoke.
- No speed was measured. The cost is 16 to 40 noise samples for each pixel of the burst's box, fewer where it is
  opaque early; a burst that fills the screen is the worst case.
- **The scalers.** A barrel's explosion was drawn with each (`r_metalfx` at half size). With 1 and 2 it is whole, only
  softer. With 3 and `r_rt_denoiser 2` the wall's lines showed through the fire and the smoke was smeared; a burst before
  the see-through faces is drawn after that scaler now ("Where it is drawn"). What is left under it:
  - A burst behind water or glass is drawn in the small view as before, and has the fault as before.
  - The fire is as sharp as without a scaler, in a picture that is enlarged around it, and has the grain of the rays'
    start, which the scalers 1 and 2 smooth away.
  - Its edge at a wall, a monster and the view weapon goes by the small view's depth, which is drawn with another jitter
    at each frame: the edge can stand up to half a pixel of the small view from where the wall's is (the host test's
    bound). At the upright corner of a pillar it was straight, two pixels of the picture wide, and stayed within a pixel
    over the frames that were looked at. At a slanted edge of the view weapon, enlarged six times, steps of the small
    view's pixel are still seen in it, each softened by a half tone: the scaler draws the weapon's own outline finer than
    the depth has it. No monster stood before a burst in the frames that were drawn.
  - The sparks, the beams, the particles with `r_particle_soft 1` and the water are in the small view and are the
    denoiser's as they were: the sparks of a burst are smeared there. The same late pass could draw them; it was not done.
  - A view whose scaler gives nothing at its end (its inputs do not fit, which is told once for each mode and size; its
    format changed; no command buffer) has handed its bursts on already. The fire and the specks are drawn over the
    stretched view in that frame (`rmb_fx_unscaled`), with no jitter taken out. Seen in a window with the scaler made
    to give nothing in every frame, by a line that is not in the code: 200,808 fire-coloured pixels over the two
    explosions of a recorded game, 201,627 without a scaler, and 13,564 (the rocket's own flame) before this.
  - The 65th burst of a view is drawn at once in the small view, in the list's order, under the denoiser too: it is the
    one burst the denoiser still smears.
  - The fire costs what it costs without a scaler: its pixels at the picture's size, four times those of a half-size
    view. Not measured.
  - With `r_hdr 1` the late pipeline takes the frame's format as every pipeline does (`rmb_fmt_bind`). The late fire
    is not paler than the fire in the view: a recorded game of two explosions was played with a fixed step, so that a
    frame is the same moment in each run (two runs of one setting differ by nothing), at half size with `r_metalfx 3`.
    Over the 188,000 pixels of 30 frames that are fire-coloured with `r_rt_denoiser 0` (the fire in the view) and with
    2 (the late fire), the late fire is lighter by 0.07 of 255 in the mean with `r_hdr 0` (red 0.04, green 0.12, blue
    0.03) and by 0.27 with `r_hdr 1` (0.42, 0.33, 0.05). The box round the fire, with the wall and the smoke, differs
    by 1.0 and by 0.1. Against a view without a scaler that box is lighter by 2.3 and, with `r_hdr 1`, by 5.8, with
    the denoiser and without it: that is the half-size view under a scaler, not the late fire.
- `TE_EXPLOSION1_BIG`'s model is not in the base game's data and was not seen; the BFG's sprite keeps its picture;
  the blaster's small burst is hot light on the face it hit since [TASK461](TASK461.md).

Since [TASK459](TASK459.md) the water mirrors the fire: a still pool as a clean picture, moving water as streaks.

## Measured again with the other tickets

Made on the branch that holds all of these tickets, *Ray traced*. A step is the mean change of a picture to the next, in
levels of 255. Where a run with the setting off was made twice, the two were the same to the byte.

- **The end of a burst has no dark smoke.** A rocket in *Ray traced*, a barrel in that look and in *Enhanced*, at 1/60 s a
  picture: the fire gets a darker orange and thins without a jump, and ends as a faint orange haze. Against the same place
  without a burst no pixel is darker by more than 9 levels. By reading: the burst may never be denser than the ball is at
  that age (`mtl_burst_keep`), and the ball is see-through by then. The largest step is smaller than the ball's: 17.1
  against 34.8 for the rocket, 22.2 against 26.1 for the barrel. [TASK461](TASK461.md) gives the smoke a share of its own:
  the fire goes out and dark smoke is left, to the model's end.
- **From 300 and 750 units** the outline is torn in every picture, with no straight edge.
- **Behind a soldier, a barrel and the weapon** the fire is hidden along the same outline as the ball.
