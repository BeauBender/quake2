# TASK382: the OpenGL renderers are removed

Decision: [record 0020](../decisions/0020-metal-only.md).

## Where the tests went

| Was | Is |
|---|---|
| `tests/unit/test_gl1_model.c`, `test_gl3_model.c`: the cases of `facebounds.h`, the slot's name, the light point, the light map of a turned wall | `tests/unit/test_rm_model.c`, on `rm_model.c`, `rm_warp.c` and `rm_light.c`. The Metal loader refuses a face without a finite range, where the others gave it no size; the two cases that reach such a face expect the refusal |
| `tests/unit/test_gl1_image.c`, `test_gl3_image.c`: every anisotropy reaches the loaded textures | `tests/unit/test_rm_image.c`, on `rm_image.c` |
| `tests/metal/mgl_host_test.c`: the matrices, the perspective, the ring | `tests/metal/rm_host_test.c` |
| the comparison of `ref_metal`'s viewport, texture units and points with the layer's code | the same comparison, with that arithmetic kept in `tests/metal/rm_host_ref.c` |
| the menu tests under `gl1` and `gl3` | the same tests under `metal`, `soft` or `mylib`, a library of the player's own |
| the `gl1` run of `tests/check-sdl-dynapi.sh` | a small renderer library that the check builds, which asks for the same window |

What tested only code that is gone went with it: the layer's own calls and
its coverage list, "color light", and the stereo modes.

## An old configuration

`VID_CheckChanges` turns `gl1` and `gl3` into the default renderer before it
looks for a library, so an old library beside the program is not loaded. It
does not do so in a pin run, where a renderer that is not there ends the run.
Settings only the removed renderers read stay in `config.cfg` only as
unused cvars that nothing registers, so they are not saved again. The stereo settings were read by the engine
too, which drew every frame twice under any renderer; that code is gone.

## Comments in `refresh/metal/`

The sources of the Metal renderer say of many functions which file of the
OpenGL 1.4 renderer they follow ("from gl1_main.c"). Those files are in the
tagged commit.

## After the merge with the work of 2026-12-25

- The view that stands still behind a menu ([FIX533](FIX533.md)) asked for the stereo setting; that setting is gone, and
  so is the question. Its test takes the software renderer for "another renderer than Metal".
- "multisampling" is out of the video menu. No renderer here reads `r_msaa_samples`; only a renderer library of the
  player's own can. The setting stays for the console and `config.cfg`. With it went the only item that waited for the
  end of the page under such a library, so the tests of a change that the renderer refuses, or does not start with, use
  the brightness under Metal.
- A server's name for the renderer, a removed one or one that does not start, ends in another renderer. The engine
  writes that name outside every line, so the value stays the server's and is not saved as the player's
  (`renderer_in_place_of_a_servers_is_not_the_players`).
