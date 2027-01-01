# TASK436: a bullet dents and scars an armoured wall

Card: TASK436 (#1832). The marks themselves, and how a hit gets to the renderer: [TASK427](TASK427.md).

## Why

The owner on TASK427's marks (2027-01-01): the walls are metal, thicker than a car door, so a bullet dents and scars them.
The marks looked like "little black dots that just shot through something thin". The look before them showed the denting
but a burst in one place grew into a white patch. Both came from one rule: a mark's colour was the wall's, lighter or
darker, and a mark took the ones under it for the wall. Lighter piled up to white; when only the first mark of a place
might lighten, all the others could only darken, and the dark middle of the picture was left.

## What light does to a dent

A bowl a few millimetres deep in a plate that is lit from one side: the side of the bowl towards the light is turned away
from it and is in shadow, the far side faces it and is brighter than the plate, and the floor is lit as the plate. A raised
lip does the opposite outside the bowl. A shadow in a room is not black: part of the wall's light comes from all sides.
`MTL_MARK_AMBIENT` is that part, a half. So the form alone makes no place darker than half the wall, nor brighter than 1.5
times it (`mtl_mark_dent`). The bowl of the picture is 0.34 of the depth's unit deep at a rim of 0.4, which is a depth of a
fifth of its radius; on a wall, where the one light of the marks grazes (TASK427), its upper side is in full shadow.

## The rules

- **Colour.** The picture of a bullet's and a pellet's mark (`mark_dent`) is grey, the brightness of bare steel, and
  nowhere dark. Where it covers, the wall becomes bare metal (`mtl_mark_bare`): as bright as the paint or up to 1.35 times
  it for the first mark of a place, and grey but for a third of the paint's colour. No place of it is darker than the paint
  by more than a seventh.
- **Form.** The fragment multiplies all of the pixel, paint and metal, by the form's shade. Darkness comes from it and
  from the burnt edge alone: a ring between bowl and lip, less than a sixth of the mark, that takes 0.45 away
  (`MTL_MARK_BURNT`). The darkest place of one dent is 0.275 of the wall, on the burnt edge in the bowl's own shadow.
- **A cluster.** A new dent wears the dents it lies on (`rm_marks_wear`), each by how near the middles are; a dent worn by 1
  keeps a quarter of its form and burnt edge (`RM_MARK_WORN`), and all of its bare metal. So a burst in one place is a few
  fresh dents in worn bare metal. Measured by the test on 30 hits within 0, 1, 4 and 9 units of one place, on a wall of
  albedo 0.12 and of 0.6: no patch of two units by two is darker than 0.64 of the wall or lighter than 1.62, and no
  point is outside 0.25 to 2.35. The lightening does not add up (TASK427's rule stays: only the first mark of a place).
- **A slant.** The message of a hit carries no direction. The client takes a bullet's or a pellet's hit within 16 degrees
  of the middle of the view for the player's own (`CL_MarkOwn`; the super shotgun's widest pellet is at 14.6), and gives
  the renderer the way from the eye to the hit as three more arguments of `r_mark`. A shot that meets the wall at less
  than 53 degrees to it is a graze (`rm_mark_slant`): its mark is as much longer as 1 over the sine of that angle, up to
  2.5 times, lies along the way, and has a picture of its own, a groove that starts thin and shallow and ends wide and
  deep with the lip piled up ahead. A soldier's shot, and any hit away from the middle of the view, leaves a straight
  shot's mark.
- **Sizes.** The player's machine gun 1, the chaingun 0.8, a pellet 0.72 (its kind), a soldier's bullet 0.6 and a
  soldier's pellet 0.58 of the machine gun's (`CL_MarkSize`, by the model in the player's hand). The size by the place
  is now 0.85 to 1 of that, so that the guns stay apart.
- **Holes stay holes** (`mtl_mark_solid`), and a blaster's, a railgun's, a rocket's and a grenade's mark are drawn by
  the rule they had: their tiles' bytes and their branch of the fragment are as before.
- **The picture's level.** A dent is read from a level with at most 2.5 texels a map unit (1.5 for the other kinds): at
  1.5 the lip, a fifth of a unit wide, was lost. A dent's fragment writes its whole square, so nothing of it shows in the
  outer sixteenth of its tile (`mtl_mark_inside`), where a coarser level mixes the next tile in.

## Stone, wood, glass

Glass takes no mark (TASK427). A map of the game does not say what a wall is made of: a face has a texture's name and
flags for sky, water and glass, no material. So every wall gets the armour's dent, stone and wood too.

## What it costs

Nothing was timed here. Counted: the fragment reads the picture three times, as before. Its text in LLVM form has
FRAG_NEW instructions where it had FRAG_OLD; a bullet's pixel runs the new branch, every other kind one comparison more. A
vertex is 56 bytes, was 52; an entry of the ring 1040 bytes, was 1032. The picture has four more tiles in the room it
had. The client: one dot product and one string search a hit. No pass, texture or buffer was added.

## Tried and dropped

- The newest dent alone at each pixel (true "the deepest wins"): the stencil's eight bits are taken by the forward
  codes and the shadows, and the albedo's alpha is read by the resolve and the ray-traced stages. Wear by the mark, on
  the CPU, costs the GPU nothing.
- An absolute grey for bare metal: a light grey patch on a dark wall after a few hits.
- Keeping TASK427's cap of the shaded colour: it cut every dent after the first down to its shadows, the black dots.
- The graze as the round picture stretched: a symmetric ellipse, with no end where the bullet dug in.

## Pictures

PICTURES

## What is left

- The cost at 5120x2880 on an M6, and the owner's look (#1805 had both for TASK427).
- A soldier's shot at a slant leaves a round dent, and so does the player's when the hit is more than 16 degrees off the
  middle of the view; a monster's shot that lands in the middle of the player's view is taken for the player's.
- Wear goes by the distance of two marks' middles, not by the pixel: a dent that another only touches is worn a little
  all over.
- On a floor the one light comes from nearly straight above, and a dent there is seen by its bare metal and burnt edge
  more than by its shade.
