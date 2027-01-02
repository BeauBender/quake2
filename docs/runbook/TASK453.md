# TASK453: an explosion lights the room as a fireball

Card #1852. Part of `r_rt_live` ([the list of settings](../../doc/040_cvarlist.md)), so for the Ray traced look alone
(`r_presentation 3`), off by default, without a setting of its own. The owner has not judged the look yet.

## What was there

- The client gives an explosion one colour, one place and a strength of 350 that falls by a sixteenth each tenth of a
  second. Under `r_rt_live` that was turned orange and made to reach 2.5 times as far.
- It was added by gl1's rule: strength less distance, no angle. In a room of 300 units every wall got more than the
  picture can show, so the whole room turned one flat orange at once, and back.
- The explosion's own model stood in the way of its light. It left a dark blot on the wall behind it, and the spot
  stayed for some pictures after the burst.

## What there is now

- **The age.** `mtl_rtfire_age`: the strength is one of sixteen values and the colour is the explosion's own, so the two
  tell which step it is at. Within the step the view's time goes on: a burst starts with a tenth of a second, as the
  server's frames do. No list of bursts is kept, so two at once have nothing to mix up. A plasma ball has the same
  colour and is no burst: its strengths, 100 and 130, are none of the sixteen.
- **The curve.** `mtl_rtfire`: nearly white for a tenth of a second, orange for most of a second, then a red that dies.
  The ball grows from 16 to 52 units and its middle rises by 28. The light ends at step 13 and the model at step 14:
  the accumulation keeps some of it for a few pictures more.
- **The unrest.** The power wavers by 15 % and the middle sways by 6 units, so the shadows move. Another course for each
  place.
- **The rule.** `mtl_rtfire_add`: the square of the distance, softened inside the ball, and the angle. The returned light
  takes the same rule.
- **No light from inside a wall.** `RM_RTDir_Lift` moves the middle only as far as the place is not solid.
- **The walls give back a quarter.** `r_rt_live_scale` is 5. With the whole of a burst's light every shadow was filled,
  and a monster beside it threw none that could be seen.
- **A shot's light has a soft end.** While `r_rt_live` or `r_rt_adapt` is on, the light of a shot is no longer the stock
  one to the bit: it runs out to nothing where the stock rule stops at 64 of 255, and it is round. Near by it is the
  stock one. That came later, with [TASK433](TASK433.md). With both off it is the stock one to the bit.
- **The model shades nothing** (`rm_rtdir_fire_model`, `RM_RT_NOSHADE`): while `r_rt_live` is on, neither its own light
  nor a lamp's nor the corner shade is stopped by an explosion's model. Water still shows it.

## Comparing two pictures

- A scene made by script does not start at the same picture twice: the map's load takes as long as the computer needs.
  Count from the first picture that is brighter than the one before it, not from the start.
- `r_rt_direct_show 4` shows the moving lights alone. That is how the model in its own light was found.

## What holds it

- `tests/metal/rm_rtmove_test.c`, on the host: the age of all sixteen strengths and of seventeen lights that are no burst,
  the curve (never brighter, never less red, no step), the unrest, the rule, and a light that is neither a ball of fire
  nor marked as a shot nor a laser to the bit what gl1's rule gives. The check's mutants of `common/mtl_rtmove_math.h` are refused.
- `tests/metal/rm_rtdir_test.c`: what the host makes of a burst, two bursts of different age at once, a shot left alone,
  and which models shade nothing. Three mutants of `rm_rtdir.c` are refused. The kernel's term is held by its text.

## Pictures

Made in a window of 1280x720, *Ray traced*, `r_rt_live 1` and `r_rt_adapt 1`, and looked at. They stay outside the
repository.

- **jail2, a small room of grey brick**: before, flat orange from the first picture to the last. Now the brick is white
  in the first, warm in the third, orange in the middle, and at the end a red patch is left on the wall beside the ball
  and the far corner is already dark.
- **base1, the hall with the crates, a soldier 120 units away**: before, floor, crates and far wall had the same orange.
  Now the crate at the ball is bright, the wall behind the soldier less, and the soldier's legs throw a shadow along the
  floor. The part of the hall behind the pillar stays as it was.
- **The same hall with `r_rt_air`, `r_bloom` and MetalFX at half size**: the burst and its glow go together, white and then
  orange, and the soldier's shadow on the floor stays.
- **base1, before the lamps, two soldiers**: each is lit on the side that faces the ball.

## The other looks, and off

All 689 pictures of demo1 at 320x180, before both cards ([TASK453](TASK453.md) and [TASK454](TASK454.md)) and after them,
by their sums: the first 688 are equal in *Ray traced* with `r_rt_live 0`, and in *Classic*, *Retro*, `r_presentation 0` and
*Enhanced* as the menu writes it with `r_rt_live 1`. The last picture, where the demo ends, is one of two or three from
run to run, and so it is between two runs of the old build (seen in `r_presentation 0` and *Classic*).

## Open

- In a small bright room the first three tenths of a second are still more light than the picture can show, so the
  walls look even there.
- The shadows have a hard edge, as from a point, at every size of the ball.
- The cost was not measured.
