# FIX59: `cl_blend 0` clears the whole screen blend

## Decision

`cl_blend 0` clears the blend's alpha as well as its colour (`V_RenderView`, `src/client/cl_view.c`).
Before, `VectorClear(cl.refdef.blend)` zeroed red, green and blue and left the alpha, so every
renderer still drew a black full-screen overlay at that alpha (`blend_a 0.247` on a frame of
`demo1.dm2`). Reasons:

- the cvar's meaning is "no screen blend";
- `cl_blend` defaults to 1, so the default look is unchanged (the project's "look stays the same" rule);
- it is four stores in one place, and reversible.

`VectorClear` itself is untouched. `cl_blend` is now documented in `doc/040_cvarlist.md`, and so
leaves `tests/baselines/undocumented-cvars.txt` (`tests/check-cvar-docs.sh` requires that).

## What each renderer does with zero colour and a non-zero alpha

Each draws a black overlay at that alpha, so they agreed already; after the fix none receives one
under `cl_blend 0` (alpha 0 is skipped by all five):

- `ref_gl1` (and the Metal-backed gl1): `gl1_main.c`, `if (!v_blend[3])` returns; otherwise `glColor4f` draws it.
- `ref_gl3`: `gl3_main.c`, `else if(v_blend[3] != 0.0f)` draws `GL3_Draw_Flash`.
- `ref_soft`: `sw_main.c`, `if (alpha <= 0)` resets the palette and returns; otherwise it darkens the palette.
- `ref_metal`: `rm_pure.c`, `rm_polyblend` returns 0 when `!blend[3]`.

## Pins

Same tree, two engines: the engine before the fix and after it, each recorded with `PINS_BIN` into the
per-card `PINS_STORE`, then compared with `--threshold 0 --bad-threshold 0` (23 frames, every 30th).
The shared reference store was not touched.

Every scenario that plays `demo1.dm2` with `cl_blend 0` is affected, since the blend comes from the
demo's player state and not from the scenario. 62 scenario files set `cl_blend 0` (`grep -l 'cl_blend 0'`
in `scripts/pins/scenarios/` also lists the README): the `world*`, `models`, `dlights*`, `hdr*`, `iq-*`,
`rt-*`, `rtprimary-*`, `retro*` and `skywater` families and the rest. Two kinds do not change: `cinematic`
plays a `.cin` and has no blend, and `hud2d`, `hud2d-sharp` and `hud2d-scale8` also set `gl_polyblend 0`, which
the GL and Metal renderers read (`ref_soft` does not read it). Frames changed:

| Scenario | Renderer | Changed frames |
|---|---|---|
| `world` | metal | 5 of 23 (3, 5, 8, 11, 16) |
| `world` | soft | 5 of 23 (same) |
| `models` (seeded) | metal | 5 of 23 (same) |
| `models` | soft | 6 of 23 (the same and 7, 0.0003 of the pixels) |
| `dlights` (seeded) | metal | 11 of 23 (3, 5, 8, 10, 11, 14, 16, 18, 19, 20, 21) |
| `dlights` | soft | 11 of 23 |
| `hdr` | metal | 5 of 23 (same as `world`) |
| `iq-ref` (seeded, all content on) | metal | 5 of 23 (same as `world`) |
| `cinematic` (`idlog.cin`, zero blend alpha) | metal, soft | 0 of 12 |
| `particles` (`cl_blend 1`, default look) | metal, soft | 0 of 23 |

The `dlights` frames beyond the `world` set were not traced to an alpha. Two seeded records of the
engine before the fix agree on all 23 frames, so the difference is not noise; a small blend alpha
lifts nothing on a dark `world` frame but shows on one lit by dynamic lights is the likely cause.

`ref_gl1` could not be recorded: with the screen locked its engine never reached the first frame and
the record timed out after 500 s (the Metal and software renderers record on a locked screen). `ref_gl3` and the
Metal-backed gl1 were not recorded. Their code reads alpha as above, so they follow by
construction.

## Shared references to re-record after the merge

Every scenario that plays `demo1.dm2` with `cl_blend 0` and every renderer it is pinned for: the
`world`, `models`, `dlights`, `hdr`, `iq-*`, `rt-*` and `rtprimary-*` families, wherever the
shared store holds a reference of them. `cinematic` and every `cl_blend 1` scenario (`particles`) keep theirs.
