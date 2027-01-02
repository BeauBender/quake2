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
- **However many.** Worn by about 75 a dent's rest was 0 to the computer, and 0 is how the fragment knows a mark that is
  no dent: from about 100 bullets in one place the oldest were drawn as a blaster's burn, and the black spots were back.
  The rest is now a millionth at the least (`RM_MARK_WORN_MIN`), which shows no form and stays a dent. The test's 200
  hits within 0, 1 and 4 units keep the darkest limits of the 30 (`rm_marks_a_worn_out_dent_is_no_burn`), and
  `tests/check-ref-metal.sh` holds that it refuses the rule without the floor. Looked at: 200 shots of the machine gun at one spot from 56 units, in
  *Enhanced*: two black blots before, worn metal now.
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
| with detail, now | 4.5 | 3.2 | 0.88 |

The fine relief is each changed pixel less the mean of the 5 by 5 around it, root mean square; the last column is its
correlation with and without the marks, over every pixel the marks change. So a dent was as strong as on the plain
wall, in a wall that is eight times as busy. The last row does not show what the look is after now: the plate keeps its
rust and its brushing on purpose, and a dent is read from the light and dark of its bowl, which a measure of fine
relief does not count (the look that was dropped had 5.8 and 0.86; the pictures decided). With the detail's settings taken off one by one (real shots, another
view): all of it 5.0, `r_detail_shine 0` 1.4, bumps and shapes off too 0.5, the colour off too 0.34, which is the plain
wall's. In Ray traced 2.6, 2.1, 0.7, 0.4.

- **The cause.** In Enhanced the wall's albedo holds the rust, the light of the bumps and the highlights, and a dent's
  bare metal took its brightness from the pixel (`mtl_mark_bare`): the dent was the wall's own picture, a little greyer,
  times a shade. In Ray traced the bumps' tilt and the polish are in the alphas of the albedo and of the light
  (`mtl_detail_pack`), which no mark wrote, so the trace lit the dent's pixels as the bumps and gave them the highlight.
- **Tried and dropped: the plate's colour under the whole dent.** One colour, 1.5 times the wall's plate, over all that
  the picture has as bare metal, level and dull for the trace. It measured well (0.86 left of the wall's relief) and
  looked like grey clay stuck on the wall. A dent in armour plate is the plate bent: its rust and its paint stay on it.
- **The plate bends.** What stands out is the light and dark of the bowl's slope, 2.2 times as strong as on a plain
  wall, from 0.3 to 2 times the wall there (`mtl_mark_bend`; 1.5, 2.2 and 3 were drawn side by side, and 3 made the dark
  side a black blot). The wall's own colour goes on through the bowl. No burnt edge, no paint flaked off and no splash
  on such a wall: a ring of another colour round a dent is what made it a disc.
- **The wall's own relief is calmed in the bowl.** A highlight, a clean scratch and a bump's shadow keep a third of what
  they are lighter or darker than 1.3 times, or a 1.3rd of, the plate's brightness (`mtl_mark_calm`); within that band
  nothing changes, so a panel that is a little lighter or darker than the plate gets no disc. Rust is dark by its
  colour (`mtl_mark_rusty`: redder than the plate) and a hole by having no metal: neither is made lighter.
- **Bare plate only where the bullet scraped.** The deepest part of the bowl, from 0.78 of its depth, with an edge that
  a grain breaks (`mtl_mark_scraped`, `mtl_mark_ragged`): about a quarter of the bowl by area and never more than a
  third, on each of the picture's eight bowls. A short scratch or two lead out of it, and the light meets it in a
  narrow highlight (`mtl_mark_glint`).
- **The scraped metal is the wall's own, brushed.** At first it was one colour, 1.5 times the plate's: close up a flat
  light patch with a cut edge, like paper. Now it has the plate's colour and the wall's own brightness there
  (`mtl_mark_brushed`): a scratch and the light on the brushing show as they are, the dark film half as dark, rust
  not at all. So it is as bright as the plate (`MTL_MARK_FRESH` 1, a third darker than it was). Its edge breaks up:
  across 2.6 texels of the wall's detail a grain of one texel's size decides which place is bare
  (`mtl_mark_broken`); from so far that a texel is smaller than a pixel the grain fades and the edge is a pixel wide.
- **A graze** is a narrow scratch of bare plate, 0.2 to 0.5 of a map unit wide for a bullet, thin where the bullet
  touched down, with a thin dark edge (`mtl_mark_scratch`); its groove bends the plate a third as much as a dent. Its
  bare metal is brushed as a dent's; it is one and a half to four texels wide, and its edge breaks up over one.
- **Neither black nor white.** The place is held between 0.2 and 2.1 times the plate's brightness, unless the wall there
  was darker or lighter itself (`mtl_mark_held`): 30 dents on one place, each at its darkest or at its lightest, stay
  within that.
- **Ray traced: the bowl's tilt goes to the trace.** The two alphas allow it: they hold a tilt along two axes of the
  world (`mtl_detail_axis`), and each vertex has the first of them in the picture's own axes (`turn`). The second draw
  (`rm_fragment_mark_level`) reads the wall's tilt there, keeps a third of it in the bowl and adds the bowl's own
  (`mtl_mark_tilt`, twice the painted slope; `mtl_mark_tilted`), so the lamp's light and its highlight bend over the
  dent. The polish stays the wall's. Half of the painted light is left there, since the trace gives the rest, and no
  painted highlight. The scraped middle is 1.125 times the plate (`MTL_MARK_TRACED`) and the wall's brushing makes it
  no lighter there (`MTL_MARK_BRUSH_TRACED`): at 1.5 times the trace's lamp made it a white patch. The film's dark and
  the broken edge are Enhanced's.
- **Which vertex.** The cut gives each vertex the wall of its face (`rm_mark_hit_t`'s `wall`, one of `RM_MARK_WALLS`
  pictures a map), and each view asks which of them it draws with detail (`RM_Detail_Metal`). So a dent over the edge
  of two pictures bends the plate on one side only, `r_detail` can be switched in the level, and Stock, a wall without
  detail, `r_detail 0` and every blast run the code they ran: a vertex without a plate takes the old branch.

## What it costs

Nothing was timed. Counted: the fragment reads the picture three times, as before. On a wall without detail a bullet's
pixel runs what it ran. The fragment's LLVM text has 721 instructions with what it shares with the second draw (367,
and 79, 225 and 50 shared), was 263 and before TASK436 179 (relaxed math, as built); the branch for a wall with detail
works the grain out four times, with four sines each. The second draw's fragment has 478 with the shared
ones; it runs only in a view that packs a tilt, Ray traced with `r_detail 1`, then for every mark, and it reads the
two alphas through framebuffer fetch. A vertex is 80 bytes, was 52; the picture has four more tiles in the room it
had; two pipelines were added, no pass, texture or buffer.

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
- On a wall with detail the dark side of a bowl on dark rust is 0.3 of that rust: close up it is nearly black.
- The scraped middle's highlight is narrow and weak. In Ray traced no scratch of the wall's shows lighter than the
  plate in it, by the rule above.
- The texel of the broken edge is `r_detail_scale 1`'s on a wall whose picture has a texel a map unit. With a finer
  detail or a stretched picture the edge is as wide on the wall, and not 2.6 of those texels.
- 30 dents in one place scrape one large patch bare.
- A rivet under a bowl is bent with the plate and stays a rivet; it is not torn off.
- The shader's use of the rules (`rm_mark_at`) is proven by pictures; the host tests hold the arithmetic it calls, and
  `tests/check-ref-metal.sh` pins no line of it.
- The pictures' scene and tools are not in the tree: they place the marks by `r_mark` on a map of the game's, at
  standing places written from its data. With the shadows as the only ray-traced layer two runs give the same bytes:
  so drawn, three views with `r_marks 0`, and the same with the marks on the wall without detail (dents, grazes,
  pellets, a blaster's, a railgun's, a rocket's and a grenade's mark), are equal byte for byte before TASK436's rule
  for the wall with detail and after. A fourth view, with the sky in it, differs from run to run also with
  `r_marks 0`. With every layer of Enhanced on, the layers' noise differs from run to run in a tenth of the bytes, by
  1 of 255.
