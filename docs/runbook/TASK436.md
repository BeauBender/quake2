# TASK436: a bullet dents and scars an armoured wall

Card: TASK436 (#1832). The marks themselves, and how a hit gets to the renderer: [TASK427](TASK427.md).

## Why

The owner on TASK427's marks: the walls are armour, so a bullet dents and scars them; the marks looked like "little
black dots that just shot through something thin", and the look before them dented but grew white in a burst. Both came
from one rule: a mark's colour was the wall's, lighter or darker, and a mark took the marks under it for the wall.
Lighter piled up to white; when only the first mark of a place might lighten, the rest could only darken.

## The rules

- **Light.** In a bowl a few millimetres deep, lit from one side, the side towards the light is in shadow, the far side
  is brighter than the plate and the floor is lit as the plate; a raised lip does the opposite. A shadow in a room is
  not black: half of a wall's light comes from all sides (`MTL_MARK_AMBIENT`). So the form makes no place darker than
  half the wall or brighter than 1.5 times it (`mtl_mark_dent`), and it shades paint and metal alike.
- **Colour.** The picture of a bullet's and a pellet's mark (`mark_dent`) is grey and nowhere dark. Where it covers, the
  wall is bare metal (`mtl_mark_bare`): as bright as the paint, up to 1.35 times for the first mark of a place, grey but
  for a third of the paint's colour, never darker than the paint by more than a seventh. The only other darkness is the
  burnt edge, a ring between bowl and lip of less than a sixth of the mark, which takes 0.45 away: the darkest place of
  a dent is 0.275 of the wall, on that edge in the bowl's shadow.
- **A cluster.** A new dent wears the dents it lies on (`rm_marks_wear`), each by how near the middles are; a dent worn
  by 1 keeps a quarter of its form and burnt edge and all of its bare metal. A burst in one place is a few fresh dents
  in worn bare metal. The test's 30 hits within 0, 1, 4 and 9 units, on walls of albedo 0.12 and 0.6: no patch of two
  units by two is outside 0.64 to 1.62 of the wall, no point outside 0.25 to 2.35.
- **A slant.** The message of a hit carries no direction. The client takes a bullet's or a pellet's hit within 16
  degrees of the middle of the view for the player's own (`CL_MarkOwn`; the super shotgun's widest pellet is at 14.6)
  and gives the way from the eye to the hit as three more arguments of `r_mark`. A shot at less than 53 degrees to the
  wall is a graze (`rm_mark_slant`): up to 2.5 times as long, along the way, with a picture of its own, a groove that
  starts thin and ends deep with the lip piled up ahead.
- **Sizes.** Machine gun 1, chaingun 0.8, a pellet 0.72, a soldier's bullet 0.6, a soldier's pellet 0.58 of the machine
  gun's (`CL_MarkSize`, by the model in the player's hand); by the place 0.85 to 1 of that, was 0.7 to 1.
- **The rest.** A hole in a texture stays a hole (`mtl_mark_solid`). A blaster's, a railgun's, a rocket's and a
  grenade's mark keep their pictures and their branch of the fragment. A dent is read at 2.5 texels a map unit at the
  most (the others at 1.5, where the lip was lost), and shows nothing in the outer sixteenth of its tile
  (`mtl_mark_inside`), where a coarser level mixes the next tile in.
- **Stone, wood, glass.** Glass takes no mark (TASK427). A map says what a face's texture and flags are, not what it is
  made of, so every other wall gets the armour's dent.

## A wall that shows its material

With `r_detail 1` the wall `e1u1/metal2_1` has rust, scratches, bumps and a shine ([TASK432](TASK432.md)), and a dent on
it nearly disappeared, in both looks. The same marks, set by `r_mark` at the same places of one wall, drawn with and
without the detail and with and without the marks (1280x720, Enhanced as the menu writes it):

| the wall | what the marks change, mean of 255 | the wall's own fine relief there | of it left under the marks |
| --- | --- | --- | --- |
| plain (`r_detail 0`) | 4.1 | 0.4 | 0.14 |
| with detail, before | 4.1 | 3.3 | 0.95 |
| with detail, now | 5.8 | 3.1 | 0.86 |

The fine relief is each changed pixel less the mean of the 5 by 5 around it, root mean square; the last column is its
correlation with and without the marks, over every pixel the marks change: most of a dent's square is wall that only
its shade touches, so the last row counts much that is meant to stay. In Ray traced the same view went from 7.3 and
0.84 to 9.7 and 0.63; the lit wall in Enhanced from 4.3 and 0.96 to 6.5 and 0.82. So a dent was as strong as on the plain wall, in a wall that is eight times as
busy, and it left that wall as busy as it was. With the detail's settings taken off one by one (real shots, another
view): all of it 5.0, `r_detail_shine 0` 1.4, bumps and shapes off too 0.5, the colour off too 0.34, which is the plain
wall's. In Ray traced 2.6, 2.1, 0.7, 0.4.

- **The cause.** In Enhanced the wall's albedo holds the rust, the light of the bumps and the highlights, and a dent's
  bare metal took its brightness from the pixel (`mtl_mark_bare`): the dent was the wall's own picture, a little greyer,
  times a shade. In Ray traced the bumps' tilt and the polish are in the alphas of the albedo and of the light
  (`mtl_detail_pack`), which no mark wrote, so the trace lit the dent's pixels as the bumps and gave them the highlight.
- **The plate.** A dent on a wall that the view draws with detail takes that wall's plate for its bare metal
  (`mtl_mark_metal`): `rm_detail`'s tone for the metal, 1.5 times it for being fresh (the wall's own clean edges have
  1.65), one colour under the whole dent, with the picture's grit. What the wall holds at the pixel is left by a
  thirtieth in the bowl. A dark pixel of such a wall is a bump's shadow and no hole, so `mtl_mark_solid` is not asked.
  The dent's form and burnt edge shade it as before.
- **Level and dull.** In Ray traced the marks are drawn a second time (`rm_fragment_mark_level`), into the two alphas
  alone: where a dent's bare metal covers more than half of a pixel (`mtl_mark_levels`) the tilt becomes level and the
  polish the least (`MTL_MARK_FLAT`), so the wall's bumps and its highlight end at the dent. The dent has no highlight of its own.
- **Which vertex.** The cut gives each vertex the wall of its face (`rm_mark_hit_t`'s `wall`, one of `RM_MARK_WALLS`
  pictures a map), and each view asks which of them it draws with detail (`RM_Detail_Metal`). So a dent over the edge
  of two pictures has the plate on one side only, `r_detail` can be switched in the level, and Stock, a wall without
  detail, `r_detail 0` and every blast run the code they ran: a vertex without a plate takes the old branch.

## What it costs

Nothing was timed. Counted: the fragment reads the picture three times, as before; its LLVM text has 333 instructions
with the read it now shares with the second draw (254 and 79), was 263 and before TASK436 179 (relaxed math, as
built), and only a bullet's pixel runs the dent's branch. The second draw's fragment has 121; it runs only in a view
that packs a tilt, Ray traced with `r_detail 1`, and then for every mark. A vertex is 68 bytes, was 52; the picture has
four more tiles in the room it had; two pipelines were added, no pass, texture or buffer.

## Tried and dropped

- The newest dent alone at each pixel: the stencil's bits are taken, and the albedo's alpha is read by later stages.
- An absolute grey for bare metal: a light patch on a dark wall after a few hits.
- TASK427's cap on the shaded colour: it cut every dent after the first down to its shadows, the black dots.
- The graze as the round picture stretched: an ellipse with no end where the bullet dug in.

## What is left

- The time at 5120x2880 on an M6, and the owner's word on the pictures.
- A soldier's shot, and the player's when the hit is more than 16 degrees off the middle of the view, leaves a round
  dent at any angle; a monster's shot that lands in the middle of the view is taken for the player's.
- Wear goes by the distance of two marks' middles, not by the pixel.
- On a floor the one light comes from nearly straight above: a dent there shows by its metal more than by its shade.
- On a wall with detail the plate is one colour for the whole wall: a dent is lighter than a dark panel's metal and
  darker than a highlight. It breaks the highlight and the bumps; it does not bend them, and has no shine of its own.
- A rivet under a dent's bare metal is gone, and the rest of it stands.
- The shader's use of the rule is proven by pictures; `tests/check-ref-metal.sh` pins no line of it.
- The pictures' scene and tools are not in the tree: they place the marks by `r_mark` on a map of the game's, at
  standing places written from its data. With the shadows as the only ray-traced layer two runs give the same bytes:
  so drawn, three views with `r_marks 0`, and the same with the marks on the wall without detail (dents, grazes,
  pellets, a blaster's, a railgun's, a rocket's and a grenade's mark), are equal byte for byte before and after. A
  fourth view, with the sky in it, differs from run to run also with `r_marks 0`. With every layer of Enhanced on, the
  layers' noise differs from run to run in a tenth of the bytes, by 1 of 255.
