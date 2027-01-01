# TASK425: what gives light bleeds light, the bloom of the Metal renderer

Card: TASK425 (#1799). What was built, where it sits in the frame, what was measured and what is left.

## What it is

`r_bloom 1` lets what gives light spread a halo of its own colour over what is round it: a lamp, a lit panel, lava, a
blaster's bolt, a rocket, an explosion, the bright parts of a sky. It is **off by default**; no look and no graphics
preset turns it on, and the video menu has no row for it (the plan's change of 2026-12-31). The cvar is the only switch.

With the cvar on, the pass runs only in the looks that are to have it:

| Look | Runs |
|---|---|
| *Enhanced* (`r_presentation 1`) | yes |
| *Enhanced* as the graphics presets write it: `r_presentation 0` with a ray-traced layer wanted (`r_rt_shadows`, `r_rt_sun`, `r_rt_ao`, `r_rt_water`) | yes |
| *Ray traced* (`r_presentation 3`) | yes |
| *Stock* with no ray-traced layer | no |
| *Retro* (`r_presentation 2`) | no |

Never for the menu's player model (`RDF_NOWORLDMODEL`) and never under an effect's development view
(`r_rt_*_show`). The rule is `mtl_bloom_look` and `mtl_bloom_runs` in `common/mtl_bloom_math.h`; `R_BloomStrength` in
`rm_main.c` reads it.

`r_bloom` is also the strength: `2` is twice the halo before its limit, up to `4`.

## What changed after the first version

The ticket's goal is "what is much brighter than its surroundings has a soft halo", and the first version took that at its
word: a threshold on the brightness of the frame. Its pictures were looked at, and the owner could not tell the side with
the bloom from the one without. A stronger one of the same kind does not help: in the bytes of the frame a hand lit by a
shot or a crate under a lamp is as bright as the lamp, so a threshold low enough for the lamps of `base1` hazes hands,
crates and walls, and one that spares them gives the lamps no halo. So the pass changed its input, and with it the
meaning of these words of the ticket:

- **"what is much brighter than its surroundings"** is now **what gives light**: the renderer knows it (next section), so
  it is drawn once more by itself and only that picture feeds the halo;
- **"a room without a bright thing"**, whose picture is not to change, is now **a view without a source**: not one byte
  changes, at every strength. A brightly lit wall adds nothing, which the old rule could not promise. The pin scenario
  `bloom` cannot tell such a view from another and holds that nothing is darker or lifted past the halo's limit; a second
  one, `bloom-dark`, is a fixed view with no source, held to "no pixel by more than 1/255 and the mean not at all";
- the halo has two parts, a tight bright one and a wide soft one, is limited where it is strongest, and takes only the
  room a pixel has below white;
- new cost: the sources' draws a second time and one more picture of the size the view is drawn at (*Memory and
  cost*).

What did not change: off by default and then no byte differs, the looks that have it, its place in the frame, no history.

## What gives light

`mtl_glow_surface`, `mtl_glow_entity` and `mtl_glow_particle` in `common/mtl_bloom_math.h` say it, and the host test
holds each line:

| Drawn into the sources' picture | Not drawn there |
|---|---|
| Surfaces of the world and of doors, lifts and buttons that the map marks `SURF_LIGHT` (lamps, lit panels, lava) | every other wall, however bright its light is; water; translucent surfaces (`SURF_TRANS33`, `SURF_TRANS66`), marked or not |
| The sky (`SURF_SKY`), its colours times 0.7, so its brightest parts alone spread and a day does not haze | |
| Beams (`RF_BEAM`), sprites (the BFG's ball and blast) | the discs of `gl1_flashblend 1` |
| Models the client draws fullbright (`RF_FULLBRIGHT`): explosions, the flash of a monster's machine gun and of a bullet's impact | the player's own weapon and hand (`RF_WEAPONMODEL`), the crosshair (`RF_DEPTHHACK`), monsters, items |
| The shots that burn and the burst of a bolt that hits, by the name of their model: `objects/laser`, `objects/blaser`, `objects/rocket`, `objects/explode` (the client draws them with no flag) | grenades |
| Every other particle: sparks, the trail of the blaster, the flame of a rocket, the railgun's spiral | the 16 greys (palette 0 to 0x0f): smoke, dust, the puff of a bullet, the railgun's core; the eight reds of blood (0xe8 to 0xef) |

A rocket's flame is a skin of the rocket's own model, so the whole model is drawn; its body is dark and falls under the
foot of the share, but for the paint's brightest pixels.

**The muzzle flash.** Quake II has no picture for the flash of the player's own weapon: a shot is one frame of dynamic
light (`CL_AddMuzzleFlash`), which lights the walls and the hand, and neither is a source, so the player's own shot
has no halo at the barrel. The bolt that leaves it has. A monster's machine gun and a bullet's impact do have a
picture (`CL_SmokeAndFlash`, the model `objects/flash`, fullbright, about two frames), and that has a halo.

## How it works

All of the arithmetic is in `src/client/refresh/metal/common/mtl_bloom_math.h`, which the shaders
(`rm_fragment_bloom_*` in `rm_shaders.metal`), the backend (`rmb_glow_begin`, `rmb_glow_end` and `rmb_bloom_pass` in
`rmb_encode.m`) and the host test include.

1. **The sources' picture** (`R_GlowKeep` and `R_DrawGlow` in `rm_effects.c`). When all that is opaque in the view is
   drawn and nothing translucent is, the view's pass is closed, its depth copied and the pass opened again with all it
   had (`rmb_glow_keep`). With every draw of the view made, a second pass opens on a black picture of the same size and
   format, over that copy. The sources are drawn there by the same code that drew them in the view. So a source behind
   a wall, a crate or the player's gun is not there, and one that is half hidden is there by half. A view with no source
   closes nothing and opens no pass, and then nothing below runs either.
   **Covers**: what is translucent and no source (smoke, glass, water, a shell, the screen's blend, grey and red
   particles) is drawn there as well, black and with its own alpha (`rmb_glow_cover`), in the order the view has it, with
   the depth writes the view had. So a lamp behind a pane is there as dim as it is seen through it, and a flash behind
   smoke as weak as what shows through. See *What is seen through something*, below.
2. **The share.** A pixel is decoded to linear light. The share of it that spreads is nothing for a pixel whose largest
   component is 0.10 or less (the byte 89 of 255), all of it from 0.50 on (the byte 188), smooth between
   (`mtl_bloom_keep`): the frame of a lamp and the smoke of an explosion spread nothing. A component counts as 16 at
   most (`mtl_bloom_cap`), so a pixel that is huge or not a number floods nothing. The share is taken of each pixel by
   itself and only then averaged (*Small things*, below).
3. **The pyramid.** The first picture is a quarter of the sources' picture each way, each next one half of the one
   before, as many as have 8 pixels on their shorter side, seven at most (`mtl_bloom_levels`, `mtl_bloom_side`). A pixel
   of the first is the average of the shares of its 4 x 4 pixels. That picture is then smoothed once over its neighbours
   (1/4, 1/2, 1/4 on each axis); each pass down is four taps of the picture above. The pictures are `RG11B10Float`, 4
   bytes a pixel.
4. **Back up.** From the smallest, each picture is added into the one above it (four taps, a one-to-one blend) with its
   weight, together 1 (`mtl_bloom_weight`, `mtl_bloom_step`). The weights are counted from the smallest picture, whose
   pixels are a share of the view's height, so the halo has the same look at 1280x720 and at 5120x2880: the three
   smallest are the wide part, those above the tight one.
   A yellow spreads as an orange (`mtl_bloom_warm`): over a dark wall a yellow halo fades to olive, and the one round an
   explosion looked green. White, blue, cyan, red and green light is as it was.
5. **The mix.** The sum, sampled bilinearly, times the strength, is limited: its largest component comes near to 0.6 of
   white and never reaches it, all three alike, so a halo keeps its colour (`mtl_bloom_part`). It is added in linear
   light and only to the room the pixel has below white, so a lamp itself, a white wall and white text in the world keep
   their look. A pixel that gets no light keeps its very value, not a decoded and encoded copy of it. Where the device
   reads its framebuffer (every Apple GPU) this is one pass in place; elsewhere (the simulator) the view's rectangle is
   copied first and the same shader code reads the copy.

Nothing of an earlier frame is read, so nothing can trail.

With a MetalFX scaler the sources are drawn at the size and with the jitter of the view, and the mix takes both back
(`RM_GB_JitterOut`), so the halo stands still and stands where its source is in the scaled picture. The GPU probe holds
it with a view of half the size and with a shifted one.

A source at the edge of the picture loses its halo by the pixel as it leaves, as fast as it leaves itself. What is
outside the picture gives nothing, as it is not drawn.

### What is seen through something

The first two versions drew the sources against the depth of the finished view and drew nothing else. Glass and water
write depth, so a lamp behind a pane had no halo at all, and it came and went whole as the pane's edge crossed it. Smoke
writes none, so what it hid had its full halo: in `demo2` a bright blob stood on the smoke of a machine gun for one
frame. Both reviews found one half of it. The order is the same in the three looks that have the bloom, because what is
translucent is never in the G-buffer: the world and the opaque entities, then the translucent entities in the list's
order, the particles, the translucent surfaces, the screen's blend. *Enhanced* and *Ray traced* draw all from the
translucent entities on in the forward pass after the resolve (`R_DrawEntitiesSplit(0)` in `R_RenderViewGB`), *Stock* in
`R_RenderViewDraw`; `R_GlowKeep` stands in both right before the translucent entities.

- **Depth writes**: a translucent entity writes none until a beam was drawn, then the later ones do (gl1's state, kept).
  The sources' pass has a depth of its own, so it repeats that, and what the view rejects is rejected there.
- **Additive blends** hide nothing: the blobs of `gl1_flashblend` are left out.
- **The reflection on translucent water** (`r_rt_water`) has a pipeline of its own in the view. A cover never takes it:
  the reflection would be light in the sources' picture.
- A translucent light surface is a cover, no source, as it was none before.
- **How much is left** (`mtl_bloom_cover`): the view blends encoded values, so behind a pane of alpha 0.66 (`SURF_TRANS66`)
  a white lamp is the byte 87, just under the foot of the share, and would have no halo though it is seen. So a cover with
  less than 0.735 left to see takes a little less than its alpha: what spreads of a white lamp is then about the light that
  is seen of it, 0.43 of it behind 0.33 (0.41 is seen), 0.06 behind 0.66 (0.09 is seen) and nothing behind an opaque one.
  Of a darker source less is left.

### Memory and cost

At 5120x2880: 8,601,440 bytes for the eight small pictures (`mtl_bloom_bytes`, held by the host test), and the sources'
picture, 4 bytes a pixel of the size the view is drawn at and 8 with `r_hdr 1`: 59 MB with no scaler, 15 MB with one at
1/2; and the copy of the view's depth, 4 bytes a pixel of the same size (in *Stock*'s way to draw, 5 or 8, with its stencil). All of it is made at the first frame that runs the pass and given back in the frame after `r_bloom` is set to 0. The
log says the pass's line once for each way to the frame (in place, through a copy), not once for each size or switch: a
server can change both every frame.

What it draws again: each visible light surface and sky face, each source entity, each particle, once
more, with no texture that the view did not have, and each cover; the view's pass is closed and opened once more for the copy of its depth;
then 1 + 1 + 6 + 6 passes over small pictures and one over the view.
A view full of particles (4096 at most, `MAX_PARTICLES`) draws them twice; they are one draw call in both passes. Their
second copy takes 0.8 MB of the frame's ring of 8 MB. The sources' pass leaves the last 1 MB (`RMB_RING_2D`) alone: where
the view has used the rest, its particles are left out, and the status bar, the menu and the console drawn after it have room.
**Not timed**: this lane was to take no time measurement. The cost at 5120x2880, and in a view with many particles, is
#1805.

### Small things: a halo that stays as they move

The first version took the threshold of averages of 2 x 2 frame pixels, on a fixed grid. A white dot of 2 x 2 pixels
then had a halo of 39 levels where it filled one of them and none a pixel further, a line of 2 one of 68 and none, and
a line of 1 never had one: a far bolt or a spark had a halo that came and went from frame to frame. The review of the
branch found it (the correctness and the spec pass). Now:

- each pixel's share counts for one pixel of the first picture, whole, wherever the pixel stands, so the light that a
  thing gives to its halo is the same at every place;
- the first picture is smoothed once before it is used, because the 4 x 4 blocks themselves are a grid;
- the first picture has the smallest weight: its pixels are the ones a halo is seen to jump by.

`test_moves` in `tests/metal/rm_bloom_test.c` moves white dots of 1 to 16 pixels and lines of 1 and 2 through the four
places in a block and on to the next one, right, down and both. The bound that holds, seen from the thing, at
`r_bloom 1`: no pixel of the halo changes by more than **16 levels of 255** from one place to the next (a line of 1
pixel, whose halo is about 105 levels at its brightest; 9 for a dot of 1, 7 for a dot of 2, 9 for a line of 2, 4 and less from
a dot of 4 on), the light as a whole stays within 3 %, and there is a halo at each place. In linear light, before the
limit, the change is at most 0.39 of the halo's own brightest pixel for a single pixel, 0.27 for a line of 1 and 0.22
and less for the others; that holds for every `r_bloom` and every brightness, since all that follows the share multiplies
and adds, and the limit only takes from it. It cannot be 0 with a first picture of a quarter of the view: the middle of
the narrowest part of a small halo moves by 4 pixels every fourth frame. With the first version's first pass 74 of the
checks of this test, as it then was, were red. `bloom_moves` in the GPU probe holds the same for the shader, with dots of
1 and 2 pixels (22 checks red with the old shader).

## Where it sits in the frame, and why

`RI_RenderFrame` (`rm_main.c`), after the view is drawn:

1. the view, at its internal size; a MetalFX scaler writes it into the frame at the output size (`RM_GB_End`);
2. the ripple under water (`r_water_ripple`);
3. **the bloom**, over the view's rectangle at the output size;
4. the tone map under `r_hdr 1` (or Retro's pass, with which the bloom never runs);
5. the kept picture of an open menu is taken (`R_HoldEnd`);
6. the 2D layer: status bar, console, menu, text.

- The sources are drawn inside step 1, while the view's depth is there; the halo is made and added here.
- After the scaler: the halo goes over the picture the player sees, at its size; the scaler never has to resolve a halo,
  and the halo's width does not change with `r_metalfx_scale`.
- After the ripple: the halo ripples with what casts it.
- Before the tone map: the sum goes through the shoulder, so a halo on an HDR display rolls off to the peak as
  everything else does. On the 8-bit target the store clamps at white.
- Before the 2D layer: the menu, the status bar, the console and text are drawn after it and are not touched. A
  halo can show *behind* a status bar picture's transparent parts; the picture's own pixels are as they were.

### Frame generation (TASK416, not on `main` yet)

Read from the branch `task416-frame-generation` at 444e6e735, not merged here. There, `rmb_fg_view` copies the
world's picture at the view's end, in `rmb_gbuf.m` (inside `RM_GB_End`, step 1 above), so **before** the bloom; at
the frame's end `rmb_fg_join` takes every pixel that differs from that copy as 2D and shows the frame's own pixel
there in the generated picture. With both branches merged as they are, a pixel with a halo would be taken for 2D:
the generated picture would show this frame's halo, half a frame early, over the interpolated world. It would not
smear or trail, but a halo around something that moves fast would step at the frame rate and not at the doubled
rate. The remedy is small and belongs to whichever of the two lands second: take the world's copy after `R_Bloom`
(or run the bloom before `rmb_fg_view`), so the halo is part of the world's picture and is interpolated with it.
**Nothing was run with frame generation**: `r_metalfx_interp` reads 0 on every device on this head. This is from the
code alone.

What holds the order: rows of `tests/check-call-sites.sh`. `R_Bloom` stands in `RI_RenderFrame` right after the ripple and
right before Retro's pass, the tone map and the kept picture of a menu; `R_DrawGlow` is the last draw of the view on both
ways to draw it, before the scaler's pass is closed; and `R_GlowKeep` stands between the opaque and the translucent entities on both. The 2D layer
is drawn by calls of the client that come after `RI_RenderFrame` has returned, so a bloom in that function is before it.

## What was run, and what was not

No timing was taken.

### Tests without a window

- `tests/metal/rm_bloom_test.c` (run by `tests/check-ref-metal.sh`): the share of a source's pixel, the sizes for every
  view up to 16384 pixels, the weights, the memory, the limit and the room below white, the mix, the looks, each rule of
  *What gives light*, and a model of the whole chain in C: small things that move (above); a picture of random bytes with
  no source, or with one as dark as the byte 89, comes out byte for byte at the largest strength; a lamp of 16 x 48
  pixels in 640 x 360 has a halo of 171 levels beside it, 81 a tenth of the picture's height away and none at the
  picture's edge. 412 checks.
- `tests/metal/rmb_look_probe.m` (the same check) draws the real passes on the GPU, 64 x 64, no window: a white wall
  that is no source leaves the frame byte for byte as it was; so does a source behind a crate; one in front of it has
  its halo; a halo fades with the distance and is the same on all four sides; a pass over the left half changes nothing
  in the right half; a 2D fill drawn after the pass has no halo; dots that move keep theirs; a view of half the size and
  a jittered one have the halo where the source is. All of it runs twice: in place, and with the framebuffer-fetch
  pipeline refused (`rmb_bloom_fetch_refuse`, a test seam), so the frame goes through the copy, the only way on the iOS
  simulator, and gives the same bytes; the check wants the line `through a copy` in the log. 518 checks.
- Broken on purpose and seen red: the jitter's sign, the scale of a smaller view, the view's depth dropped before the
  sources are drawn (the probe), the room below white (the host test), the places of the calls and the depth write
  (`tests/check-call-sites.sh`).

### Pictures of the game

Small windows of 1280x720, *Enhanced*, no scaler, no HDR, `r_bloom 0` against `1`: `demo1` and `demo2` each 5th frame,
and eight short demos recorded for it, each frame: the blaster fired in `base1`, `bunk1`, `jail1` and `mine1` and at a
soldier, an infantry's and the player's machine gun, the rocket launcher. The demos come from console scripts: `map`,
some `wait`s, `record <name>`, `+attack`, a turn with `+left`, `stop`; the first shot down the room of `base1` is in view
for about 20 frames at 60 frames a second and ends at the wall. The sources' picture was kept too, from a build with a
line for it that is not in the tree. That build came before three later changes: the first picture's weight was 1.0 and
not 0.3, the burst of a bolt was no source, and grey particles were. **The code as it is now has not drawn a frame of the
game.** A sheet of three strengths (3, 6, 14, with a limit of 0.6, 0.6, 0.8) was made from the frame and its sources'
picture with the header's arithmetic and today's weights; the same way with the weights of that build came out within 4
levels of the game's own frame for 99 % of the channels and more. What was seen, off beside on, at 1:1:

- **Lamps**: a lit panel close by colours the wall beside it, and its own dots are softer; four small lamps in the dark
  (`demo2`) each have a round halo of their colour. At 14 the panel hazes the wall.
- **Bolt in flight**: the bolt and its trail stand in an orange glow. The gun and the hand, lit by the shot, have none.
- **Bolt that hits**: the yellow burst had no halo; it was missing from the sources, and is one now. In the sheet it was
  added to the sources' picture by hand.
- **Explosion**: a bright rim that turns into a wide glow, the fire itself unchanged. At 14 the room behind it is gone.
- **Rocket**: its trail and its explosion glow. The grey smoke of the trail glowed as well, like snow; it is no source now.
- **Flash**: the white flash of a machine gun's bullet where it hits has a halo. A monster's flash at its barrel, the same
  model, was in the recorded demos and was not looked at by itself.
- **Sky**: the bright streak spreads a little over the pillar beside it, the red parts hardly.
- **A wall lit by gunfire** with no source near it: no difference at any of the three.

Strength 6 was chosen: seen at once, and the wall behind a lamp or an explosion can still be read.

Of the 1,249 pairs of frames 154 had nothing above the byte 89 in the upper 70 % of the sources' picture. 146 of those
are the same file with the bloom; six of the other eight were looked at, and each has a source lower down.

### The pin scenario

`scripts/pins/scenarios/bloom.cfg` is `rt-ao-entities` with `r_bloom 1`; its log must hold the pass's line
(`// log-line ref_metal: bloom:`), so a record where the pass did not run fails. A pipeline of the bloom that does not
build prints `r_bloom is off: its pipeline ...`, which has its row in `scripts/pins.sh` (`fallback_lines`): a record of
any other scenario that holds it fails. `scripts/pins/bloom-limit.sh` records both scenarios and holds, for each pixel,
that no channel is darker with the bloom and none is lifted past the halo's limit. It was tried on made-up frames alone.

### "optimize speed"

`optimize speed` holds every cvar that costs frame time at one value while it measures, and a unit test reads every
`Cvar_Get` of the renderer to see that none is forgotten (`optimize_speed_holds_all_that_the_frame_costs`). `r_bloom` is
held at `0` there (`Optimize_SpeedCvar`, `src/client/menu/optimize.c`), as the presets leave it.

## What is open

The numbers of the first version (its pairs in each look, its flicker table) say nothing about this one and are gone
from this page. Before the branch lands:

- **The build and the suite on the final commit**: `make`, `make test`, `tests/check-ref-metal.sh`. The last full build was
  of an earlier state (above). Since then each changed file was compiled alone, and the host test and the GPU probe ran.
- **Pictures of the final code**, a bolt that hits and a rocket's trail first.
- **The pairs** of every look, with no scaler, the spatial and the temporal one, and with `r_hdr 1`, off against on:
  *Stock* and *Retro* byte for byte the same, no pixel darker anywhere.
- **Flicker** by region: the largest change of any 32 x 32 block from one frame to the next, on against off, with each
  scaler. It is also what is to confirm the jitter's sign with a real scaler; the probe has it with a made-up one.
- **The pin record** of `bloom` and `rt-ao-entities`, with `scripts/pins/bloom-limit.sh`.
- **The cost** in *Enhanced* at 5120x2880, and in a view with many particles (#1805).
- **An HDR display**, and **frame generation** with the bloom (above): neither was run. `r_metalfx_interp` reads 0 on
  every device on this head.
- **A device without framebuffer fetch**: the path through a copy ran in the probe alone, on a GPU that has it.
- Left out of the sources on purpose, to be judged by eye: translucent light surfaces, the discs of `gl1_flashblend`.
