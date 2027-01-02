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
  (`rmb_rtdir_glass`). It writes pixels of the glass and no other, and its
  two numbers are buffer 22; 20 and 21 are the gloss's (TASK430).
- **One walk** of the mirror's ray, `rm_rtdir_mirror_walk`, for polished
  metal, for the gloss's rays and for the glass. The glass's call has two
  more numbers: what the face at the ray's end is times, and a record of the
  first model on the way. The other two call it as before, and their
  pictures are the same to the byte (below).
- **One ray**, in the mirror's direction, not spread and with no noise. What
  it finds is a colour as the picture shows it: a model's skin in its light
  from the frame's table (TASK442; the player's own body with `r_rt_body`,
  TASK448), a wall's mean colour in the lightmap's light, twice as bright as
  its file as the picture draws it, a lamp, the sky.
- **The head room once.** With `r_rt_adapt` or `r_rt_live` the view traces
  at a sixteenth (TASK433) and the walk's colours have that, with the adapted
  brightness in it. The tone pass brings a world pixel back; the glass is no
  world pixel, so the glass's pass multiplies by the sixteen itself, once.
  The first version had the adapted brightness on a lamp twice.
- **The resolve** (`mtl_gb_glass`) adds that to the glass's own colour as
  light adds: the root of the sum of the squares. A lit pixel of the display
  lets less of the mirror through, by the square of one less its largest
  channel (`mtl_gb_glass_through`): all of it where the glass is black, a
  quarter at half, nothing where a sign is at its full brightness.

## How much the glass gives back

**The room.** From the front a twentieth of the light, as a pane of glass
does, and more as the view leans, by the fifth power of one less the cosine
(`mtl_rtdir_glass`): 0.052 at 45 degrees, 0.08 at 60, 0.17 at 70, 0.42 at 80,
all of it along the glass. The setting multiplies it; it is never more than a
full mirror. The mirrored colour is the root of that part times the light
(`mtl_rtdir_glass_light`). A white thing from the front comes back as 0.22 of
itself; a dim wall at 0.16 as 0.09, over half of itself; what is darker than
the part comes back whole; nothing comes back brighter than it is.

**A model.** A monster or the player comes back with twenty times the room's
part, never more than all (`mtl_rtdir_glass_model`): whole from the front at
the setting `1`, as bright as it is. The room behind it keeps the room's
part.

**Why not a larger part for everything.** The owner wants monitors in which
the player and the monsters are seen at first glance. The settings `2`, `3`
and `4` of the first version were tried at the terminal of `base2`, 1280x720,
a soldier 110 units behind. A patch of the player's arm and gun, black
(7 8 10 of 255) without the mirror, was 25 17 14 at `1` and 34 23 17, 40 27
19, 44 29 20 at `2`, `3`, `4`; a patch of the soldier's shoulder stopped at
55 39 20 from `3` on. A dim thing comes back whole from a fifth on, and these
figures are dim themselves: more of the glass made them next to no clearer,
and at 70 degrees it laid a stronger flat cast of the wall over the glass. So
the room's factor stays 1, a model has its own part, and it stands in at
least half light (below). The same two patches are now 51 42 33 and
77 58 34 at `1`.

**A shot glass.** A mark on a screen's glass (TASK449) writes into the alpha
of the pixel's light what the glass has left of its mirror, and the glass's
pass takes its mirror times it. A crack mirrors nothing and so cuts the
mirror's picture, the dead spot keeps three tenths (`MTL_GB_GLASS_DEAD`), a
mark that fades gives the mirror back, and two marks multiply
(`mtl_gb_glass_broken`, `mtl_gb_glass_whole`). On a glass that alpha is no
wall's tilt (the raster writes 1 there), and the marks' level pass leaves a
glass alone.

## The light of a model in the glass

A model's row in the table has the stock light under its feet. The first
model that the ray meets is lit anew (`mtl_rtdir_glass_relit`): the direct
light that the trace finds 8 units before it, towards the glass, with its
shadow rays, and three tenths of the stock light's grey for what the room
returns. So the player before a lit display is lit by the display (TASK455's
glow is one of the trace's lights), and a shot's flash is on both figures. A
model with a light of its own (a blast) is left as it is.

The two together are never less than a half (`MTL_RTDIR_GLASS_LEAST`). This
is no light of the room's: the monitors stand in dark corners, a soldier
there is next to black when looked at, and the same soldier in the glass was
a shape that only a magnified picture showed. With the least light it is a
grey figure with its helmet, arms and legs. It is the glass's own rule, and
the one thing here that a mirror does not do.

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
edges in the frames that were looked at.

**The MetalFX denoiser** (`r_rt_denoiser 2`). Its scaler takes a pixel's
colour apart by the albedo it is told, and for the glass that was the
display's own colour. What the mirror added came out as a light many times
the display's in the channels that a sign lacks, and the scaler spread it
over the signs beside it: a violet tint on the small orange signs. A view
whose glass mirrors now writes the scaler's inputs by a second kernel
(`rm_fx_dn_inputs_glass`): a pixel of the glass tells the scaler its whole
colour as its albedo, the frame's own pixel, so the light taken out of it is
1 whatever stands in the glass. Every other view uses the kernel of before,
untouched. The glass's pass hands the G-buffer's materials to the scaler
(`rmb_fx_set_glass`); the G-buffer's own file names no effect. Looked at
after it: the terminal from the front, two frames in the middle of the turn
and two in the middle of the walk before the map, with the small orange
signs orange, the figures sharp and no trail. The other frames were filmed
and not looked at one by one.

## The pictures

*Ray traced* as the menu writes it, 1280x720, `r_screens 1`,
`r_screens_sharp 1`, `r_rt_screens 1`, with `r_rt_body 1` and
`r_rt_mirror_models 1` on both sides; `r_rt_glass 0` on the left and `1` on
the right. The sheets are kept outside the repository.

- **The terminal of `base2` from the front**, a soldier 110 units behind: the
  soldier stands in the glass to the left of the middle, helmet, shoulders,
  arms and legs, and the player to the right, with an arm, the gun and the
  legs. Both are seen at the frame's own size. The player's head lies behind
  the pink sign in the middle of the display, which hides it. The signs are
  as before: a patch of an orange one is 104 66 24 without the mirror and
  105 67 24 with it.
- **At 45 degrees** the glass mirrors as from the front; **at 70** the wall
  beside the terminal lies over the black as a dim cast with the wall's edge
  in it, as in the first version.
- **The large map** shows the corridor behind, its lamps as dim patches, the
  floor and the pillars, and the two figures behind the red lines.
- **With `r_rt_mood`, `r_rt_live`, `r_rt_adapt` and `r_rt_air`** the terminal
  looks as without them: the head room is in the glass once.
- **With `r_rt_denoiser 2`** the terminal shows the same two figures and the
  signs keep their colours.
- **The consoles' leaning panes** (`base3`, beside the ship's display) show
  the beams of the ceiling, not the player.

## What differs from the ticket's words

- From the front the glass gives back a twentieth of the room's light, but
  the mirrored colour is the root of it, and dim things keep more (above).
- A monster and the player do not come back at a twentieth: they come back
  whole, and in at least half light. The ticket's twentieth left them
  ghosts; the owner takes visible before subtle.
- A lit sign hides the mirror behind it, which a real pane does not do: it
  adds the two. Added, a figure behind a sign made the sign paler.
- No pane that is black all over, upright and at the eye's height was found
  in `base1` to `base3`; the black pane beside the ship's display leans back.

## Off is off

Every 30th frame of `demo1`, 640x480, with the screens on (`r_screens 1`,
`r_screens_sharp 1`, `r_rt_screens 1`), against a build of the commit that
the lane stands on (the branch with TASK430's gloss and TASK442's table); the
base twice as the control; on is `r_rt_glass 1` with `r_rt_body 2`:

| look | base against base | base against off | off against on |
| --- | --- | --- | --- |
| *Stock* | 23 the same | 23 the same | 23 the same |
| *Enhanced* | 23 the same | 23 the same | 23 the same |
| *Retro* | 23 the same | 23 the same | 23 the same |
| *Ray traced* | 23 the same | 23 the same | 19 differ |
| *Ray traced* as the menu writes it, `r_rt_denoiser 1` | 23 the same | 23 the same | 22 differ |
| *Ray traced* with `r_rt_gloss 1`, `r_rt_mirror_models 1`, `r_detail 1` | 23 the same | 23 the same | 23 differ |
| *Ray traced* as the menu writes it, `r_rt_denoiser 2` | 14 differ | 14 differ | 22 differ |

The row with the gloss holds the one walk: the gloss's rays and the mirror on
polished metal draw what they drew; those three settings change all 23 frames
of the base, so the row compares pictures that have them.

Under the MetalFX denoiser two runs of one build differ, here in 14 of the
23 frames and in a run before in all of them, so that row proves nothing by
the byte. By how much they differ, as the mean over all frames in steps of
255: the base against itself 0.0164 (0.0562 in its worst frame), the base
against off 0.0164 (0.0563), off against on 0.2012 (2.2252). With the
setting at `0` the glass's pass is not encoded, and the scaler's inputs come
from the kernel of before.

## The tests

- `tests/metal/rm_rtglass_test.c`: the part from the front, at every angle
  and for every setting, the mirrored colour over a grid of colours and parts
  (never brighter than the thing, the hue kept), a model's part, the glass's
  pixel without a mirror bit for bit at each of the 256 values, what a lit
  pixel lets through, and the model's new light with its least.
  `tests/check-ref-metal.sh` runs it with 20 mutants of the two headers and
  holds 28 lines that put the rules to use, each refused when it is gone.
- `tests/metal/rm_rtdirscene_test.c`: what the glass's pass is handed for a
  view: the setting's strength, the brightness of the view when the view
  follows it and 1 when not, and nothing in a view that is lent; three
  mutants of the scene's line.
- `tests/metal/rm_rtdir_test.c` counts the reads of the wall detail's unit,
  the glass's three among them.

## Left as it is

- A wall in the glass has its face's mean colour in the lightmap's light, not
  its picture: the glass shows shapes and light, no texture. At a slant that
  is a flat, dim cast with the wall's edges.
- Only the first model that the ray meets is lit anew and has the model's
  part; one behind a see-through model keeps the stock light and the room's
  part.
- The light of a model in the glass is the direct light, a share of the
  stock light and the least light; the sky's and the returned light are not
  traced for it.
- A figure's part behind a lit sign is hidden, the player's head at the
  terminal of `base2` among them.
- The glass is flat: no unevenness was added.

## Measured again with the other tickets

Made on the branch that holds all of these tickets, *Ray traced*. A step is the mean change of a picture to the next, in
levels of 255. Where a run with the setting off was made twice, the two were the same to the byte.

- **A walk past the glass** (base2, 1280x720, 1/60 s a picture, 409 pictures), `r_rt_glass` from 0 to 1: with MetalFX's
  temporal scaler the mean step goes from 2.696 to 2.628 and with its denoiser from 2.680 to 2.600. No single step grows
  by more than 0.03. Figures, lamps and edges stay sharp; nothing smears.
- **At a slant** of 52 and 62 degrees before the large map a soldier stands grey behind the red lines, and the corridor's
  lamps are seen. The room itself is faint, in a lit and in a dark place.
