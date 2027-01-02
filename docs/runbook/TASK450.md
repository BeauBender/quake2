# TASK450: the glass of a monitor mirrors

`r_rt_glass 1` makes the black glass over a monitor's display (TASK449) a
mirror in *Ray traced*: the room, the lamps, the monsters and the player who
stands before it. It is off by default, it counts in no other look, and off is
the picture as it was, to the byte.

## How a pixel of the glass gets its mirror

- **The raster** (`rm_fragment_gbuf`) leaves the light of a pixel of the glass
  at nothing. No pass read that light: the resolve drew the glass's own colour
  alone.
- **A pass of its own** (`rm_rtdir_glass_trace`, in the unit of the wall
  detail) runs on the trace's encoder right after the trace, with the trace's
  own bindings, and only while the setting is above `0`
  (`rmb_rtdir_glass`). It writes pixels of the glass and no other. The trace's
  kernels are the ones they were; the walk of the mirror's ray is one function
  for polished metal and for the glass (`rm_rtdir_mirror_way`).
- **One ray**, in the mirror's direction, not spread and with no noise. What
  it finds is a colour as the picture shows it: a model's skin in its light
  from the frame's table (TASK442; the player's own body with `r_rt_body`,
  TASK448), a wall's mean colour in the lightmap's light, twice as bright as
  its file as the picture draws it, a lamp at the brightness the view shows
  light at, the sky. With `r_rt_adapt` all of it takes the adapted brightness.
- **The resolve** (`mtl_gb_glass`) adds that to the glass's own colour as
  light adds: the root of the sum of the squares. A lit display hides what is
  mirrored behind it; the black glass beside it shows it.

## How much the glass gives back

From the front a twentieth of the light, as a pane of glass does, and more as
the view leans, by the fifth power of one less the cosine
(`mtl_rtdir_glass`): 0.052 at 45 degrees, 0.08 at 60, 0.17 at 70, 0.42 at 80,
all of it along the glass. The setting multiplies it; it is never more than a
full mirror.

The mirrored colour is the root of that part times the light
(`mtl_rtdir_glass_light`). A white thing from the front comes back as 0.22 of
itself; a dim wall at 0.16 as 0.09, over half of itself; what is darker than
the part comes back whole; nothing comes back brighter than it is. A twentieth
of each colour, which is what the number says for a picture, left the glass
black in every room that was tried: the rooms are dark, and a picture cannot
do what the eye does before a black pane.

## The light of a model in the glass

A model's row in the table has the stock light under its feet. The first
model that the ray meets is lit anew (`mtl_rtdir_glass_relit`): the direct
light that the trace finds 8 units before it, towards the glass, with its
shadow rays, and three tenths of the stock light's grey for what the room
returns. So the player before a lit display is lit by the display (TASK455's
glow is one of the trace's lights), a soldier in a dark corner is dark, and a
shot's flash is on both. A model with a light of its own (a blast) is left as
it is.

## Which panes can show the player

The eye is 46 units above the floor. A pane shows the player's head where the
pane is at that height and upright. The consoles' large panes lean back by 18
to 24 degrees (16 to 20 units over 44 to 48): from 60 units before them the
mirrored ray of the pane's middle goes up by about 30 to 44 degrees and passes
over the head; they show the ceiling and the beams, and the player's chest
only in their lowest rows. The charts above a console are above the eye and
show what is above the player. In `base2` the terminal's front at
`484 1856 -152` and the large map at `352 1160 -112` are upright and at the
eye's height: there the player and a soldier behind are in the glass.

## Nothing smears

A pixel of the glass is this frame's one ray. The trace's history
(`rm_rtp_temporal`) copies a pixel that is no world pixel bit for bit, and
the tone pass leaves it as it is, so there is no earlier frame in it that
could trail. Filmed at half the frame's size with the temporal scaler, as the
menu writes *Ray traced*: eight frames of a turn and eight of a walk past the
large map of `base2`, with the glass at `0` and at `1`. With the menu's first
denoiser (`r_rt_denoiser 1`) the lamps and the walls in the glass keep their
edges in every frame of both.

With the MetalFX denoiser (`r_rt_denoiser 2`) the glass mirrors nothing. A
still pair with `0` and `1` before the terminal differs in 347,271 of 921,600
pixels and two frames with `0` in 343,618, which is the scaler's own change
from frame to frame; the glass's mean colour is 48.3 29.6 21.6 in both, where
the first denoiser goes from 49.5 30.3 22.1 to 54.5 32.7 23.0. Its scaler takes a pixel's
colour apart by the albedo it is told, which for the glass is the display's
own colour, and what the mirror added came back as a violet tint on the
display's small orange signs. Telling the scaler the glass's whole colour for
such a pixel (`rm_fx_dn_inputs`) is the mend; it is not made here.

## The pictures

*Ray traced* as the menu writes it, 1280x720, `r_screens 1`,
`r_screens_sharp 1`, `r_rt_screens 1`, with `r_rt_body 1` and
`r_rt_mirror_models 1` on both sides; `r_rt_glass 0` on the left and `1` on
the right. The sheets are kept outside the repository.

- **The terminal of `base2` from the front**, a soldier 110 units behind: the
  black of the display gets a dim, sharp picture of the player (lit by the
  display, to the right of the middle) and of the soldier (to the left, as
  dark as the soldier is when looked at: the place is dark). The lit signs
  hide what is behind them and are as bright as before.
- **At 45 degrees** the glass mirrors as from the front, as glass does; **at
  70** it gives back three times as much, and the wall beside the terminal
  lies over the black as a dim, flat cast with the wall's edges in it.
- **The large map** shows the corridor behind, its lamps as dim patches, the
  floor and the pillars, and the two figures behind the red lines.
- **A shot fired before the glass**: the flash lights the wall and the
  soldier, and both stand clearly in the glass for that frame.
- **With `r_rt_mood`, `r_rt_live`, `r_rt_adapt` and `r_rt_air`** the glass
  follows the room's brightness.
- **The consoles' leaning panes** (`base3`, beside the ship's display) show
  the beams of the ceiling, not the player.

## What differs from the ticket's words

- From the front the glass gives back a twentieth of the light, but the
  mirrored colour is the root of it, and dim things keep more (above).
- The player and a soldier are made out in the terminal's and the map's
  glass, faintly where the room is dark; clearly only with light on them (a
  shot, a lamp). A larger setting (`2`, `4`) mirrors more.
- No pane that is black all over, upright and at the eye's height was found
  in `base1` to `base3`; the black pane beside the ship's display leans back.

## Off is off

Every 30th frame of `demo1`, 640x480, with the screens on (`r_screens 1`,
`r_screens_sharp 1`, `r_rt_screens 1`), against a build of the commit that
both tickets stand on; the base twice as the control; on is `r_rt_glass 1`
with `r_rt_body 2`:

| look | base against base | base against off | off against on |
| --- | --- | --- | --- |
| *Stock* | 23 the same | 23 the same | 23 the same |
| *Enhanced* | 23 the same | 23 the same | 23 the same |
| *Retro* | 23 the same | 23 the same | 23 the same |
| *Ray traced* | 23 the same | 23 the same | 19 differ |
| *Ray traced* as the menu writes it, `r_rt_denoiser 1` | 23 the same | 23 the same | 22 differ |

The run with `r_rt_denoiser 2` was not made.

## The tests

- `tests/metal/rm_rtglass_test.c`: the part from the front, at every angle
  and for every setting, the mirrored colour over a grid of colours and parts
  (never brighter than the thing, the hue kept), the glass's pixel without a
  mirror bit for bit at each of the 256 values, and the model's new light.
  `tests/check-ref-metal.sh` runs it with 12 mutants of the two headers and
  holds 14 lines that put the rule to use, each refused when it is gone.
- `tests/metal/rm_rtdir_test.c` counts the reads of the wall detail's unit,
  the glass's three among them.

## Left as it is

- A wall in the glass has its face's mean colour in the lightmap's light, not
  its picture: the glass shows shapes and light, no texture.
- Only the first model that the ray meets is lit anew; one behind a
  see-through model keeps the stock light.
- The light of a model in the glass is the direct light and a share of the
  stock light; the sky's and the returned light are not traced for it.
- Under the MetalFX denoiser the glass mirrors nothing (above).
- The glass is flat: no unevenness was added.
