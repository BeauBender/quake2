# TASK448: the player's own body in the mirrors, and its shadow

`r_rt_body` puts the player's own body, which the first person never draws,
into the world that the rays of *Ray traced* see. With `1` the mirrors meet it;
with `2` the rays to the lights meet it as well, so it throws a shadow. It is
off by default, it counts in no other look, and off is the picture as it was.

## How the body gets there

- **The client** (`cl_entities.c`). Where it dropped the player's own entity it
  now keeps a copy aside, and only in *Ray traced* with the setting on
  (`CL_ViewerBodyLevel`, which reads the look's table as the renderer does): the
  body at the place under this frame's eye (the view's origin less the view
  offset, so the predicted place: `CL_ViewerBodyOrigin`), turned as this
  frame's view (the predicted yaw, a third of the pitch, as the game turns a
  player's model), and the weapon model that other players see
  (`CL_LinkedModel2`). A dead player keeps the server's turn. There is no body
  for a see-through player, a beam or the sphere states, and no copy of a
  shell. Everything the code did before its `continue` (the lights of a flag,
  the trails) it does as before.
- **Behind the list.** `V_RenderView` sorts the entities; the body is appended
  after the sort (`CL_AddViewerBody`), and only into places that are free: with
  128 entities there is no body, and no entity loses its place.
- **The renderer** takes that tail off its own copy of the list first
  (`RM_RT_BodyTake` in `RI_RenderFrame`), so nothing that draws or reads the
  list ever sees it: not the raster, not the light level that the game reads
  from the last entity. Only the ray-traced scene puts it back, and
  `R_DrawAliasModel` refuses an entity with the flag besides. No struct of the
  renderer's API, the network or a savegame changes.
- **Two bits.** The body's instances carry two mask bits of their own (`0x40`
  for mirrors, `0x80` for shadows) and none of the five that rays had, so no
  ray of before meets it, and while the setting is `0` no instance has either
  bit. The mirror's ray of polished metal and one more ray of the water ask for
  the first; the rays to lamps, to the sun and to moving lights ask for the
  second. The eye's rays ask for neither, nor do the sky's light and the
  returned light, nor any ray that starts on the weapon in the hand (`t.own`).
- **The player's own shot.** The body's box is grown by 40 units for the rule
  of carried lights (`rm_rts_carried`), so the flash at the muzzle is a light
  the body carries and its rays pass the body.
- **One table for every model.** The mirrors take the body's colour where
  they take a monster's: from the frame's table of models (TASK442,
  `rm_rthit_color`), its skin at the hit times its light. `RM_RT_Hits` gives
  the body and its weapon their rows whenever there is a body, also while
  `r_rt_mirror_models` is `0`; the other models get theirs only with that
  setting. So the body has its skin and its light in polished metal, in the
  water and in a monitor's glass (TASK450), from an MD2 and from an MD5 model
  alike. The first round's own way of colouring the body in the water (a
  record, two skins and the texture coordinates read from the model's file) is
  gone.
- **The water** (`rm_rtwater.metal`, the world-space path, `r_rt_water_hits 1`).
  Its mirrored ray and the rays that follow it ask for the mirror bit
  (`RM_RTW_WS_MASK`), in the compute kernel alone; the render stage's copy of
  the trace asks for what it asked. The older path (`r_rt_water_hits 0`)
  mirrors what the screen shows, and the body never is on the screen.

## The pool's edge

A player cannot lean. The eye is 46 units above the feet and in the middle of
a body that is 32 units wide. A ray from the eye to still water leaves the
water going on in the same direction, forward and up; it never comes back. So
it can only meet what is farther forward than the place where it left the
water. Standing on the rim, with the water beginning 16 units before the eye
(the body's front), nothing of the chest and the head is before that line:
they are not in the pool, whatever the light. Only what reaches out over the
water is, the weapon and the hands, and only in the strip of water under
them, seen almost straight down (more than 60 degrees below the horizon for
water 40 units below the eye and 20 units out). Who stands in the water, or
on a ledge with water under the feet, sees the body from below.

## The pictures

`base1`, 1280x720, *Ray traced* with `r_detail 1` and `r_rt_sun_low 1`,
`r_rt_body 0` on the left and `2` on the right; the sheets are kept outside
the repository. Two runs do not stand at the same frame of the weapon's sway,
so outside the still yard nearly every pixel differs a little and the eye has
to find the effect.

- **Standing in shallow liquid** (the pit at `-152 1232 -236`, 9 units deep),
  looking down, with the blaster, the rocket launcher and crouched: in the
  first round a dim, angular shape showed in the surface beside the weapon,
  and its skin could not be told. Since the body has its row in the frame's
  table of models the same place shows the soldier in its skin, brown and
  olive, broken by the ripples, beside the weapon (taken as the menu writes
  *Ray traced*, with `r_rt_mirror_models 1`, `r_detail 1`, `r_rt_gloss 1`,
  and `r_rt_body 0` against `1`; the two pictures below it as well).
- **A pool from its edge** (`-580 1134 -187`, looking down 78 degrees): no
  chest and no head in the water, as the geometry above says; a small piece
  of the hand and the weapon shows over the water's first strip. The body's
  shadow lies on the rim before the feet.
- **Polished metal** (the wall at `-106 -616 -79`): no shape could be told
  apart from the picture of before, in the first round, in the second, where
  the body has its row in the table of models, and with `r_rt_gloss 1`, whose
  rays go the mirror's one walk and meet the body too: the sheen is faint
  and blurred there.
- **A lamp behind, and the player's own shot**: with the flash the floor is
  lit all over at `2` as at `0`; the body throws no shadow of the flash. The
  lamp's own shadow at the feet is hard to see in that corridor.
- **The yard with the low sun**: the two pictures differ in about 70,000
  pixels, all in the right part where the shadow falls.

## Off is off

Every frame of `demo1`, 640x360, by its sum, against a build of the commit
before the ticket (689 frames):

| look | `r_rt_body` at its default | `r_rt_body 2` |
| --- | --- | --- |
| *Stock* | 688 the same | 688 the same |
| *Retro* | 688 the same | 688 the same |
| *Enhanced* | 689 the same | 688 the same |
| *Ray traced* | 688 the same | 118 the same: the body's shadow is in the demo |

The one frame is the last in four of the six, frame 55 in *Stock* and frame
383 in *Ray traced*. The build of before, run twice in *Stock*, differs from
itself in one or two frames as well (55 and the last), and the new build's
frame 55 is the second run's. The *Ray traced* frame 383 had no such second
run. The comparison was made before the merge of the mood (TASK446) and before
the instance rule at level 0 was put back to `rm_rt_instances` as it was.

## The tests

- `tests/metal/rm_rtbody_test.c`: the level in each look, the two bits against
  every bit of before, which ray meets which level, the list's tail up to the
  largest list, the carried light's box, and the instances with the level,
  where every other instance is as without the body. `tests/check-ref-metal.sh`
  runs it with 21 mutants of its three files, and holds 17 lines that put the
  rule to use (the rays' masks, the water's mask, the body's rows in the
  table), each refused when it is gone.
- `tests/unit/test_cl_entities.c`, twelve tests `cl_viewer_body_*`: the level by
  look, the place under the eye, behind the list, the pitch, only free places,
  none in the other looks, not kept over a frame, the invisible state and the
  trails as before, a dead player's turn, no shell, a server's flag on another
  entity, one body however often a server's message names the player.

## Left as it is

- A model in polished metal and in the water has the stock light of its
  place, which is warmer and brighter than the traced light on the same model
  looked at (62 46 25 against 46 38 28 at one place). A monitor's glass lights
  the model anew with the traced light where its ray met it (TASK450,
  `mtl_rtdir_glass_relit`); the metal's and the water's mirrors do not yet.
- The water's older path and the render stage's copy of the trace show no
  body.
- The sky's light and the returned light pass the body, so under an open sky
  its shadow is only the sun's.
- Of the player's models the body and the second one (`modelindex2`, the
  weapon in the hand) are taken along: a third or a fourth (a flag carried in
  a mod) is not in the mirror and throws no shadow.
- With 127 entities in the list the weapon is left out, with 128 the body too.

## Measured again with the other tickets

Made on the branch that holds all of these tickets, *Ray traced*. A step is the mean change of a picture to the next, in
levels of 255. Where a run with the setting off was made twice, the two were the same to the byte, but for the end of a unit.

- **The shadow** was looked at in four places with one strong lamp behind the player (power1, mine1, two in base2): legs,
  arm and weapon are plain on the floor.
- **The weapon in the hand** over see-through water (cool1), `r_rt_body` 0 against 2: no pixel of the weapon differs by
  more than 2 levels. What differs is the player's mirror image in the water, at the lower edge of the picture. The pool's
  floor is seen as before.
- **The end of a unit** (base1, the camera of the intermission over the pool): while the player is in the game the two
  runs differ by the body in the water; from the first picture of the intermission on they are the same, in 19 pictures,
  each tenth one. Later both the setting and a second run with 0 differ by up to 10 levels for a while, so that is not the
  body's. The film between two units was not photographed.
