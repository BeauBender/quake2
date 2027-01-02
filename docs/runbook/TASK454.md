# TASK454: a laser beam lights what stands beside it

Card #1853. Part of `r_rt_live` ([the list of settings](../../doc/040_cvarlist.md)), so for the Ray traced look alone
(`r_presentation 3`), off by default, without a setting of its own. The owner has not judged the look yet.

## What was there

A beam is a flat strip that the renderer draws over the picture. It is left out of the ray scene, and the game gives it
no light. A gate of three red lines stood before a grey floor.

## What there is now

- **A light with two ends.** `rm_rtdir_live_beam` makes one of each beam of the picture: start, end, colour. The list of
  moving lights holds it with the rockets and the muzzle flashes, and the kernels ask one function for each of them
  (`mtl_rtmove_add`), on the walls, on the models and for the returned light.
- **The whole line at once.** `mtl_rtbeam_add` is the sum over every point of the line, angle by the square of the
  distance, which has a closed form. There is no row of bulbs in it, and no grain. Beyond its end the light falls off.
- **A glow of 16 units.** Without it the floor right under a low beam was pure red and a soldier a step beside it dark.
- **200 units far**, and `r_rt_live_reach` does not change it. `r_rt_live_dlights` does change how strong it is.
- **The mean of four colours.** The game gives a beam four palette colours and the client takes one of them by chance for
  each picture. Blue is two that are far apart. The light has the mean, so it does not tremble.
- **The shadow ray** goes to the nearest place on the line, and never closer than 6 units to an end: the ends stand in the
  wall. A start inside the box that sends the beam is moved out, by up to 64 units.
- **No light gives its place to a beam.** The list holds 32. Beams come last, the nearest to the eye first.
- **A welding spark** is a beam of no length and gives no light.

## The gates of the first two units

Counted from the maps, by a script that reads every `target_laser` and every change of level (a `*` in one ends a unit).

- The first unit (base1, base2, base3, train): **base3**, 2 beams, red.
- The second unit (bunk1, ware1, ware2): **bunk1**, 2 beams, red, and **ware1**, 8 beams, red.

After that come jail1, jail2, jail3 and security; the full game has 18 maps with a laser.

## What holds it

- `tests/metal/rm_rtmove_test.c`, on the host: the closed form against the line cut in 200,000 pieces, for six places of
  a beam and two faces; no step and no bright end along a floor; nothing behind the face, past the reach or from a beam
  of no length; the place the shadow ray goes to. Ten mutants of `common/mtl_rtmove_math.h` are refused.
- `tests/metal/rm_rtdir_test.c`: colour, strength, the beams that give no light, and 40 beams on 29 lights. Five mutants
  of `rm_rtdir.c` are refused. The kernel's term is held by its text.

## Pictures

Made in a window of 1280x720, *Ray traced*, `r_rt_live 1` and `r_rt_adapt 1`, and looked at. They stay outside the
repository.

- **base3, two red beams across the hall**: the platform below them is red along its whole length, the wall panels at both
  ends are red and fade upwards, and a soldier behind the beams is red from the front.
- **fact1, three red beams in a doorway**: the door frame and the floor were red before, in the map's own light. They
  are a little stronger now, and the corridor's wall takes some.
- **jail2, three orange beams**: the grey brick and the floor are amber near them, and the edge of the sun's patch on the
  floor is fainter, since the beams light the shade beside it.
- **power2, two blue beams in a dark shaft**: both walls are blue near the beams, which were black before.
- **bunk1**: next to no difference. That room is red already.

Twelve pictures of base3 in a row, nothing moving but a soldier: the mean step from one picture to the next is 0.91 levels
of 255 with the light and 1.10 without, so the room does not shimmer.

The same hall with `r_rt_air`, `r_bloom` and MetalFX at half size has the same red platform and the same red soldier.

The other looks and `r_rt_live 0` are as they were: [TASK453](TASK453.md) has the count for both cards.

## Open

- The shadow of a beam has a hard edge, as from the one place on it that is nearest. From a long line it would be soft.
- The strip that is drawn still trembles in its colour, as before. Only its light does not.
- The beams of a BFG shot are beams like the others and give light too. They were not looked at in a picture.
- The cost was not measured.

## Measured again with the other tickets

Made on the branch that holds all of these tickets, *Ray traced*. A step is the mean change of a picture to the next, in
levels of 255. Where a run with the setting off was made twice, the two were the same to the byte.

- **A laser that moves** (base3, one beam that follows a slow target, `r_rt_live 1`, 1/60 s a picture). The red on the floor
  goes with the beam. In one place the floor's mean red rises from 68 to 81 while the beam is over it. When the beam goes
  out it falls back to 68 in about half a second, without a step; it lags that much behind. With `r_rt_live 0` it stays at
  34.
