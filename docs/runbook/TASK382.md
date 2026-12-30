# TASK382: Metal takes over from the other renderers, which are removed

Four parts, in the order of the work: what Metal took over (step 1), the removal of the OpenGL renderers (step 4), Metal
beside the stored frames and on the maps of the game, and the removal of the software renderer (the second half of step 4).
An earlier part says what was true when it was written.

# Step 1: what the OpenGL and software renderers do that Metal does not

Card: TASK382 (#1654). Decided by the owner on 2026-12-25: Metal is to be the only renderer. This file holds the
first of its five steps. No renderer is removed here.

## Was the move complete?

Nearly. Metal has every entry point of the renderer interface and draws every kind of thing the game has. The
comparison found 10 entries that were missing. 9 are here now; the last one, anti-aliasing, is left out (below).
Nothing of this list stands in the way of the removal.

What a player sees who comes from the OpenGL 3.2 renderer, the default until now: Metal has the look of the OpenGL 1.4
renderer with three effects of OpenGL 3.2 on by default, each a setting, below. What the player had changed for the particles
and the brightness in OpenGL 3.2 is taken over once, the first time the game is started with Metal (below).

## The list

Paths are under `src/client/refresh/`; the lines are those of the commit that adds this file, and a name in
place of a line came later. Verdicts: 30 the same, 5 better in Metal, 9 brought over, 10 left out.

### Entry points

| What | In the old renderer | In Metal | Verdict |
|---|---|---|---|
| Start, end, the window, the drawable size, vsync read back | `gl1/gl1_main.c:1477`, `gl3/gl3_main.c:542`, `soft/sw_main.c:467` | `metal/rm_main.c:705`, `metal/rm_sdl.c:51` | the same |
| Registration of maps, models, skins and the sky | `gl1/gl1_model.c:735`, `gl3/gl3_model.c:731`, `soft/sw_model.c:703` | `metal/rm_model.c:1158`, `metal/rm_warp.c:57` | the same |
| Pictures, characters, tiles, fills, the faded screen, a coloured picture | `gl1/gl1_draw.c:102`, `gl3/gl3_draw.c:229`, `soft/sw_draw.c:68` | `metal/rm_draw.c:218` | the same |
| Cinematics, 8 and 32 bit, with their own palette | `gl1/gl1_draw.c:439`, `gl1/gl1_main.c:1920` | `metal/rm_draw.c:435`, `metal/rm_draw.c:497` | the same |
| The end of the 3D view, the end of the frame | `gl1/gl1_main.c:2060`, `gl1/gl1_sdl.c:44` | `metal/rm_main.c:1704`, `metal/rm_main.c:1711` | the same |
| The light level the server is told | `gl1/gl1_main.c:1174` | `metal/rm_light.c:584` | the same |

### Drawing

| What | In the old renderer | In Metal | Verdict |
|---|---|---|---|
| World: visibility, culling, texture chains, animated textures, flowing surfaces | `gl1/gl1_surf.c:1205`, `gl3/gl3_surf.c:697` | `metal/rm_surf.c:905` | the same |
| Lightmaps, lightstyles, `r_modulate`, `gl1_overbrightbits`, `gl1_minlight` | `gl1/gl1_light.c:444` | `metal/rm_light.c:191` | the same |
| Light without colour, `gl3_colorlight 0` (the software renderer's only light until `sw_colorlight`) | `gl3/gl3_shaders.c:693`, `gl3/gl3_mesh.c:164`, `soft/sw_surf.c:43` | `metal/rm_light.c:105`, and each use of `gl3_colorlight` in that file | **brought over** |
| Dynamic lights on walls, in the lightmap | `gl1/gl1_light.c:335` | `metal/rm_light.c:162` | the same |
| Dynamic lights on walls, worked out for each pixel: a round spot in place of one with the lightmap's coarse steps | `gl3/gl3_shaders.c:589` | `r_pixel_dlights 1`: `R_PixelLights` in `metal/rm_light.c`, `metal/common/mtl_pixel_lights.h`; with ray tracing on, `r_rt_shadows 1` | **brought over** |
| Flash blobs, `gl1_flashblend` | `gl1/gl1_light.c:72` | `metal/rm_light.c:358` | the same |
| Water, slime, translucent surfaces | `gl1/gl1_warp.c:292`, `gl1/gl1_surf.c:477` | `metal/rm_warp.c:469`, `metal/rm_surf.c:562` | the same |
| The view under water: the squeeze of the picture, `gl1_waterwarp` | `gl1/gl1_main.c:735` | `metal/rm_main.c:1210` | the same |
| The view under water: the ripple of the picture, `gl3_usefbo`, `sw_waterwarp` | `gl3/gl3_main.c:1658`, `soft/sw_scan.c:47` | `r_water_ripple 1`: `R_WaterRipple` in `metal/rm_main.c`, `rm_fragment_ripple` in `metal/rm_shaders.metal` | **brought over** |
| Sky box, turning skies, `r_farsee`, `r_fixsurfsky` | `gl1/gl1_warp.c:655` | `metal/rm_warp.c:185` | the same |
| Doors, lifts and other brush entities | `gl1/gl1_surf.c:900`, `gl3/gl3_surf.c:488` | `metal/rm_surf.c:857` | the same |
| A translucent brush entity: no stock map has one, a mod can | `gl1/gl1_surf.c:842`, `gl3/gl3_surf.c:446` | `metal/rm_surf.c:699`; it was not drawn at all | **brought over** |
| Models, shells, the infrared goggles, the weapon, `hand`, `r_gunfov`, `r_lerpmodels` | `gl1/gl1_mesh.c:460`, `gl3/gl3_mesh.c:650`, `soft/sw_alias.c:740` | `metal/rm_mesh.c:245` | the same |
| MD5 models of the 2023 release | none of the three draws them | `metal/rm_md5.c:302` | better in Metal |
| Shadows, `r_shadows`, `gl1_stencilshadow` | `gl1/gl1_mesh.c:236` | `metal/rm_mesh.c:104` | the same |
| Sprites, beams, models that are missing | `gl1/gl1_main.c:164`, `gl1/gl1_main.c:1956`, `gl1/gl1_main.c:264` | `metal/rm_effects.c:54`, `metal/rm_effects.c:134`, `metal/rm_effects.c:186` | the same |
| Particles, round or square, by size and distance | `gl1/gl1_main.c:424` | `metal/rm_effects.c:350` | the same |
| Particles with a soft edge, `gl3_particle_fade_factor` | `gl3/gl3_shaders.c:878` | `r_particle_fade`: `rm_point_fade` in `metal/rm_pure.c`, `mtl_point_soft` | **brought over** |
| Shapes of particles, `sw_custom_particles` | `soft/sw_part.c:43` | `gl1_particle_square` | left out: an experiment of the software renderer, off by default |
| The flash of the screen, `gl_polyblend` | `gl1/gl1_main.c:593` | `metal/rm_main.c:1306` | the same |
| Fog | none of the three has it | none | the same |
| Flicker of surfaces that lie on each other, `gl_zfix` | `gl1/gl1_surf.c:935`, `gl3/gl3_surf.c:526` | `metal/rmb_encode.m:1665` | **brought over** |
| Anti-aliasing, `r_msaa_samples` | `gl1/gl1_sdl.c:97`, `gl3/gl3_sdl.c` | none in the classic view; MetalFX (`r_metalfx 2`) smooths edges over time | left out: `r_msaa_samples` was the multisampling of OpenGL and goes with those renderers. MetalFX is what smooths edges in Metal, but only on a GPU with its temporal scaler: a device without that has no anti-aliasing at all. Ticket #1471 stays open for it |
| Two pictures for 3D glasses, `gl1_stereo` and its three settings | `gl1/gl1_main.c:1156` | `metal/rm_main.c:859` | left out: made for glasses and displays that no Apple device drives; red and cyan glasses would work, about 300 lines, if somebody asks |

### Brightness, textures and pictures

| What | In the old renderer | In Metal | Verdict |
|---|---|---|---|
| `vid_gamma`, `gl1_intensity` | `gl1/gl1_image.c:1201` | `metal/rm_image.c:708`; the menu restarts the renderer when its page is left | the same |
| `gl3_intensity`, `gl3_overbrightbits`, `sw_overbrightbits`: any number, at once | `gl3/gl3_main.c:2116`, `soft/sw_main.c:441` | `gl1_intensity`, `gl1_overbrightbits` (0, 1, 2 or 4) | left out: the same purpose under the OpenGL 1.4 name |
| Brightness of the menu, the status bar and videos apart, `gl3_intensity_2D` | `gl3/gl3_shaders.c:216` | `r_2d_brightness`: `rm_2d_bright` in `metal/rm_pure.c` | **brought over** |
| What a saved `gl3_particle_size`, `gl3_particle_square` or `gl3_intensity` said, `gl3_particle_fade_factor`, `gl3_intensity_2D` and `gl3_usefbo` | `gl3/gl3_main.c:256` | `gl1_particle_size`, `gl1_particle_square`, `gl1_intensity`, `r_particle_fade`, `r_2d_brightness`, `r_water_ripple`: taken over once, `VID_TakeOverGL3` in `src/client/vid/vid.c` | **brought over** |
| Filters: `gl_texturemode`, `r_anisotropic`, `r_nolerp_list`, `r_lerp_list`, `r_2D_unfiltered`, `r_videos_unfiltered` | `gl1/gl1_image.c:222`, `gl3/gl3_image.c:131` | `metal/rm_image.c:103` | the same |
| `sw_texture_filtering`, a dither pattern | `soft/sw_scan.c:563` | `gl_texturemode` | left out: a way round the missing filter of a renderer without a GPU |
| Replaced textures (TGA, PNG, JPEG), `r_retexturing`, `r_validation`, `r_scale8bittextures` | `gl1/gl1_image.c:1069`, `gl3/gl3_image.c:592`, `soft/sw_image.c:505` | `metal/rm_image.c:576`: the loaders in `files/` are shared | the same |
| Paletted textures, `gl1_texturealphamode`, `gl1_texturesolidmode`, `gl1_picmip`, `gl1_round_down` | `gl1/gl1_image.c:583` | every image is stored whole, 32 bit | left out: they saved the memory of cards of 1999 |
| The look of 8 bit colour and few lines | the software renderer | `r_presentation 2` (Retro) | better in Metal |
| Screenshots | `gl1/gl1_misc.c:121`, `gl3/gl3_misc.c:114`, `soft/sw_main.c:2796` | `metal/rm_misc.c:160` | the same |

### Commands and measuring

| What | In the old renderer | In Metal | Verdict |
|---|---|---|---|
| `imagelist`, `modellist` | `gl1/gl1_image.c:380`, `gl1/gl1_model.c:82` | `metal/rm_image.c:138`, `metal/rm_model.c:222` | the same |
| `gl_strings` | `gl1/gl1_misc.c:165`, `gl3/gl3_main.c:233` | the start prints the GPU and what it has | left out: a list of OpenGL extensions |
| `r_speeds`, `r_dspeeds`, `gl3_show_draw_stats`, `sw_polymodelstats`, `sw_surfcacheoverride` | `gl1/gl1_main.c:1098`, `gl3/gl3_draw.c:615` | `metal_stats`, `metal_hud` | better in Metal |
| `gl_showtris`, `gl_showbbox`, `sw_drawflat`, `sw_draworder`, `sw_clearcolor`, `sw_mipcap`, `sw_mipscale` | `gl1/gl1_surf.c:86`, `gl1/gl1_mesh.c:696` | the frame capture of Xcode | left out: pictures for the renderer's programmer, never saved |
| `r_fullbright`, `r_lightmap`, `r_novis`, `r_lockpvs`, `r_cull`, `r_clear`, `r_drawworld`, `r_drawentities`, `r_norefresh`, `gl1_dynamic`, `gl_znear` | `gl1/gl1_main.c:1230` | `metal/rm_main.c:428` | the same |
| `gl_finish`, `gl_nobind`, `gl_drawbuffer`, `gl1_ztrick`, `gl1_multitexture`, `gl1_saturatelighting`, `gl1_tilerendering`, `gl3_debugcontext`, `gl3_libgl`, `sw_partialrefresh` | `gl1/gl1_main.c:1106`, `gl3/gl3_sdl.c:163`, `soft/sw_main.c:407` | nothing to set | left out: they work round an OpenGL driver or the copy of a frame by the processor |
| `sw_gunzposition`, `sw_stipplealpha` | `soft/sw_alias.c:386`, `soft/sw_main.c:392` | `r_gunfov`; true blending | left out: they correct the software renderer's own picture |

### When something is refused or changes

| What | In the old renderer | In Metal | Verdict |
|---|---|---|---|
| A video mode that cannot be set: back to the one before, in a window | `gl1/gl1_main.c:1415`, `gl3/gl3_main.c:473`, `soft/sw_main.c:1628` | `metal/rm_main.c:559` | the same |
| A picture that cannot be read: the pattern for a missing one | `gl1/gl1_image.c:1069` | `metal/rm_image.c:576` | the same |
| A damaged map or model: the level ends with a message, the game goes on | `gl1/gl1_model.c:136` | `metal/rm_model.c:281`, with more checks before the loader runs ([TASK90](TASK90.md)) | better in Metal |
| No start: the next renderer, or a message | `src/client/vid/vid.c`, `VID_CheckChanges` | the same place; the message now says why, for each | **brought over** |
| A lost GPU | an OpenGL context is not made again; the software renderer has none | a failed command buffer is counted and said (`metal/rmb_device.m:680`); the GPU of an Apple computer cannot be taken out | the same |
| A second display, a window that moves there | `src/client/vid/glimp_sdl3.c` for all | the same file; the HDR headroom is read again for each frame | the same |
| Another size of the window | `vid_restart` for all | the same on a Mac; on iPhone and iPad the frame follows the window (`metal/rm_main.c:950`) | better in Metal |

## The four settings

The first three are on by default. They are not in
the menu yet. The cost is the time of a command buffer on the GPU at 1280 x 960, two runs off and two on, on one Mac
(a virtual one, so the numbers say little about others); two equal runs differ by up to 0.05 ms in the median.

| Setting | What a player gains | What a frame costs |
|---|---|---|
| `r_pixel_dlights 1` | the light of a shot is a round, even spot, also on doors and lifts, and walls that the lightmap's steps left dark are lit | nothing without a light; with lights the slowest tenth of the frames goes from 0.49 to 0.55 and 0.60 ms; the median does not move (0.24, 0.25). The processor no longer writes lightmaps for the lights |
| `r_water_ripple 1` | the picture moves in waves under water; it does not squeeze | one pass over the view, under water only: the slowest tenth from 0.49 to 0.56 and 0.61 ms, the median inside the difference of equal runs |
| `r_particle_fade 1.2` | blood, smoke and sparks have a soft edge | none that could be measured (0.24 and 0.25 ms off, 0.24 and 0.26 on) |
| `r_2d_brightness 1.5` | menu, status bar and videos as bright as the player wants, apart from the game | none that could be measured |

### Which are on

The owner decided on 2026-12-25 that `r_pixel_dlights` (1), `r_particle_fade` (1.2) and `r_water_ripple` (1) are on by
default. `r_2d_brightness` stays at 1, which changes nothing. What they cost on an iPhone or iPad has not been measured.

- With the three at 0 the frames are the ones from before this change, byte for byte.
- A value that the player has saved stays, 0 too. `gl1_waterwarp 0` turns off the ripple with the squeeze.
- **Stock** promises to draw each setting as it is set, so it has the effects. **Enhanced** and **Ray traced** too.
- **Retro** promises the look of a 16-bit board of 1998, which had none of them: its table (`rm_pres_table.h`) reads
  the three as 0, as it does with ray tracing. So the ripple never meets a picture that was quantized before it.
- **The render pins and the bench** compare with stored runs, so `scripts/pins.sh` and the bench's `quake2` adapter
  start Metal with the three at 0. A scenario or a case that sets them wins. The pin ids are as they were. The adapter does
  it only for a commit that has them on by default. The three take 9 words of the engine's command line, so its limit
  (`MAX_NUM_ARGVS`) went from 128 to 144: the largest scenario needs 135.
- **The menu's speed measurement** (`Opt_SpeedCvar`) keeps them at 0, as before: its limits were found with that look.

## What is taken over, and when

`VID_TakeOverGL3` runs at each start of the engine and does its work once, at the first one with Metal. `vid_gl3_taken`
is `1` from then on, also when there was nothing to take. The mark and the values
under Metal's names are registered as saved at every start, so they stay in the same `config.cfg` also where Metal does
not start and another renderer runs (`old_renderers_settings_are_saved_where_metal_does_not_start`).

- Until this mark was there, a visit to OpenGL 3.2 had its settings saved again, and an `autoexec.cfg` set them again,
  so the next start undid what the player had set for Metal.
- The mark belongs to the `config.cfg` that the game started with. A game directory with a `config.cfg` of its own has
  it done once for that file, when the game starts there. A change of `game` in a running game goes on with the settings
  that run and with their mark, where the new directory's file has no line of its own for it: what that file had for
  OpenGL 3.2 is not taken then, and is gone once that file is written ([TASK379](TASK379.md) has the experiment).
- A setting at OpenGL 3.2's own default is no choice. One that was off stays off: `gl3_usefbo 0` gives
  `r_water_ripple 0`, `gl3_particle_fade_factor 0` gives `r_particle_fade 0`. That renderer had no switch for its lights.
- "Reset defaults" and `resetall` leave the mark, or the next start could put the old renderer's values in the place of
  the defaults. `vid_gl3_taken 0` asks for it to be done again.
- A server cannot set it (player-only).

## Metal is the default

- A new player starts in Metal (`VID_DEFAULT_RENDERER`). A configuration that names another renderer keeps it until
  that renderer is removed; the removal sends it to Metal with one line of text. The order in which others are tried
  is the one of TASK366.
- `make` on macOS builds `ref_metal` too. It needs the Metal compiler; without it, `METAL_SHADERS=no` builds the rest,
  and the CI build uses that.
- When no renderer starts, the message names each one and its reason. For a renderer that was loaded this is the last
  line it printed in its start; Metal keeps the first cause for that line (`RM_Why`).
  The list has room for 1023 characters, far more than today's reasons need; what is longer is cut at its end.
- A renderer that takes over because Metal did not start is saved in `vid_renderer`, as before this change. After the
  cause is gone, the player chooses Metal again in the video menu.
- The test build that CI packs (`macos.yml`) has `ref_metal.dylib` without its shader library, since the public runners
  have no Metal shader compiler. A new player who starts it gets OpenGL 1.4: Metal is tried, says that it has no shader
  library, and `gl1` is the next in the order. Before this change it was OpenGL 3.2. `gl1` is then saved as the renderer
  in that configuration, so a full build that shares it starts in OpenGL 1.4 until the player chooses Metal in the menu.
  This is left as it is: to save another renderer than the one that runs, the menu, the restart and the console would
  each have to tell the engine's choice from the player's, for a package that is only for tests. Traced in the code, not
  run on the package.

## Tests

- `why_no_renderer_starts` (`tests/unit/test_gfx_saved.c`): the message.
- `vidrules_renderer_specific_settings`, `vidrules_cvar_names`, `vidapply_each_item_under_each_renderer`: "color light"
  is live under Metal.
- `tests/metal/rm_lightload_test.c`: with `gl3_colorlight 0` the light under a model and the lightmap have no colour.
- `tests/metal/rm_host_test.c`: `rm_light_grey` and `rm_trans_bmodel_color`; `test_look_settings` has the arithmetic of
  the four settings with values that are no number, too large or negative.
- `tests/metal/rm_door_test.c`: the renderer's own `rm_surf.c` and `rm_warp.c` draw a door, and the back end counts what
  comes: a translucent one is drawn, once for each face that is seen, and `gl_zfix` is on for the entity alone. Four
  mutants of `rm_surf.c` fail it, one of them the renderer as it was, which left the door out.
- `tests/metal/rmb_look_probe.m`: what the four settings and `gl_zfix` draw, on the GPU without a window, read back and
  compared with the arithmetic. It needs a Metal device and no ray tracing. With the shader library from before each
  setting its cases fail; without the depth bias the case of `gl_zfix` does.
- `tests/metal/rm_lightload_test.c`, `test_pixel_lights`: the lights in the space of a turned door, at most 32 of them,
  and none where a resolve lights the walls.
- `old_renderers_settings_are_taken_over` (`tests/unit/test_gfx_saved.c`), and `old_renderers_settings_are_taken_over_once`:
  each start is a process of its own that loads a real `config.cfg` from the disk and writes it at its end, with visits to
  the other renderers, `resetall` and an `autoexec.cfg` in between. It fails without the mark, with one that is not saved,
  with one that is saved only under Metal, and where `resetall` resets it.
- `tests/metal/rm_host_test.c` holds the light per pixel to three values worked out by hand off the light's axis;
  without the angle, with 64 units in place of 32 and with a squared fall it fails.
- `tests/metal/rm_lightload_test.c`, `test_pixel_marks`: no surface of the world or of a door is marked for a light with
  `r_pixel_dlights 1`, and with `gl3_colorlight 0` a dynamic light has no colour.
- `a_new_player_starts_in_metal` (`tests/unit/test_gfx_saved.c`): with an empty `config.cfg` the renderer that is tried,
  runs and is saved is Metal, and one that names another renderer that is there keeps it. `vid.c` is not linked, so that `VID_Init` registers
  the setting with the same line is read from the source. With `gl3` as the default in the header (`vid.h`) or in `VID_Init` it fails.
- `old_renderers_effects_are_on_by_default` (`tests/unit/test_gfx_saved.c`): the three defaults in the source and in the
  manual, and that Retro alone reads them as 0.
- `tests/metal/rmb_look_probe.m` also has a hard particle whose mark is a little more than 1, as a GPU may interpolate it.

## Seen in the game

Small window, the game's own maps, on one Mac; no picture is kept here.

- A new player: Metal runs. OpenGL 1.4 chosen after that stays.
- Without the shader library and the other renderers: the game ends, and the message has a reason for each.
- `gl3_colorlight 0` with `r_lightmap 1`: from 97% to 7% of the pixels have a colour, the weapon and the status bar;
  back at 1 the frame is the one from before, byte for byte.
- A scratch build of the game module with translucent doors, in front of a door: it is drawn see-through, and leaving
  the entities out changes the frame. `metal_stats` counts none as left out. It is not the same picture as OpenGL
  1.4, which has the door darker or brighter by what was drawn before it (section 22 of the plan).
- `gl_zfix 1`: the game runs with it, and the frame changes a little. No map with flicker was looked for.
- `r_pixel_dlights 1`: 29 of 89 frames of `demo2.dm2` differ, those with a light, and a frame of `demo1.dm2` beside the
  one of the OpenGL 3.2 renderer has the same spot. Through the motion vectors' pipeline (`r_rt_motion 1`) 23 frames are
  the same but for 5 pixels, by one step. MetalFX itself was not run: this Mac does not have it.
- `r_water_ripple 1`: the two frames under water differ, the two above it do not, and the status bar stays still.
- `r_particle_fade 1.2`: 16 of 23 frames of `demo1.dm2` differ, those with particles.
- `r_2d_brightness 1.5`: the status bar is brighter. The menu and a video were not looked at apart; they are drawn by the
  same function.

# Step 4: the OpenGL renderers are removed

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
its coverage list, and the stereo modes. The menu's "color light" stays: it is a setting of Metal now (part one).

One thing that the old tests of the anisotropy held has no test now: a picture without smaller copies keeps the value 1. On
Metal that is `rmb_samplers_set` in `src/client/refresh/metal/rmb_resource.m`, which sets the anisotropy only for textures
with smaller copies. `test_rm_image.c` has a function of its own in its place.

## An old configuration

`VID_CheckChanges` turns `gl1` and `gl3` into the default renderer before it
looks for a library, so an old library beside the program is not loaded. It
does not do so in a pin run, where a renderer that is not there ends the run
(`renderer_a_removed_one_ends_a_pin_run`).
Settings only the removed renderers read stay in `config.cfg` only as
unused cvars that nothing registers, so they are not saved again. What a player
had set there comes over to Metal first: the old name is turned into `metal`
before the take-over of part one, which is for Metal alone
(`a_player_from_the_removed_renderer_keeps_their_settings`). The stereo settings were read by the engine
too, which drew every frame twice under any renderer; that code is gone.

28 settings were registered by the removed renderers alone. The list is in the test `every_old_setting_does_no_harm`
(`tests/unit/test_gfx_saved.c`), taken from the sources of the tag `last-four-renderers`. It starts the game twice with a
`config.cfg` that has all of them, none at its default, and `gl1` or `gl3` as the renderer, and compares both with two starts
without them: the second start prints the same text, no old name is saved again, and of the other saved settings only the
six that Metal takes over differ.

A static build (`STATIC_MODULES=1`, and the iOS app) leaves `vid_renderer` as it is, `gl1` and `gl3` too, and says that this
renderer is not in the build. The configuration may be shared with the normal build, which then finds the old name and
starts Metal. The take-over of the settings needs no new name: it asks for the renderer that is linked in. With Metal linked
in, as on iOS, the old values are taken at the first start. With the software renderer linked in nothing is taken and the mark
stays `0`; the old lines are not saved again, as with any start of the software renderer, so the normal build finds none after
it (`a_static_build_leaves_the_saved_renderer`).

## Comments in `refresh/metal/`

The sources of the Metal renderer say of many functions which file of the
OpenGL 1.4 renderer they follow ("from gl1_main.c"), or what the layer that
ran it on Metal did ("the shim"). Those files are in the commit with the tag
`last-four-renderers`.

## One change to what Metal draws

A light that takes light away (some effects of the game have one, with a colour below 0) on a wall that is darker than that:
with `r_pixel_dlights 1`, the default, and a `vid_gamma` other than 1 the shader took a power of a number below 0, which is
no number. It ends at black now (`mtl_pixel_light_add`, `tests/metal/rm_host_test.c`). This is an exception to "the same
frames as before", and the stored frames cannot show it, because the driver records them with `r_pixel_dlights 0`.

## After the merge with the work of 2026-12-25

- Without the Metal compiler (`make METAL_SHADERS=no`, and so in the test build that CI packs) the software renderer
  runs and is saved as the choice. Until this step that was OpenGL 1.4.
- The view that stands still behind a menu ([FIX533](FIX533.md)) asked for the stereo setting; that setting is gone, and
  so is the question. Its test takes the software renderer for "another renderer than Metal".
- "multisampling" is out of the video menu. No renderer here reads `r_msaa_samples`; only a renderer library of the
  player's own can. The setting stays for the console and `config.cfg`. With it went the only item that waited for the
  end of the page under such a library, so the tests of a change that the renderer refuses, or does not start with, use
  the brightness under Metal.
- A server's name for the renderer, a removed one or one that does not start, ends in another renderer. The engine
  writes that name outside every line, so the value stays the server's and is not saved as the player's
  (`renderer_in_place_of_a_servers_is_not_the_players`).
- A render trace keeps `gl3_colorlight` and a replay sets it, since Metal draws by it. The removal had taken every `gl3_`
  name off that list (`REFREC_CVAR_PREFIXES`), so a trace made with `gl3_colorlight 0` would have been replayed in
  colour without a word. `TestCvarRules` in `tests/refrecord/refrecord-test.c` holds it.

# Metal beside the stored frames, and the maps of the game

Run on 2026-12-25 with commit 50f62ca04, tree 42ad88eb7, on one Mac, a virtual one; the maps with the build of the commit
before it, 0203c5eb4, from which it differs in this file and its line of the index alone. 50f62ca04 is not in this history:
the change that came to main joins it with the work of four other tickets (FIX536, FIX537, PERF17, TASK357) and with the
repairs after its own review. In `src`, compared line by line, the tickets changed `vidrules.c` and its header (FIX536: what a
graphics preset sets), and `cl_download.c`, `filesystem.c`, `common.h` and `sv_user.c` (FIX537: which files a server gives
out). The repairs touched eight more files there: seven in comments alone, among them three headers in
`src/client/refresh/metal/common/`, and `vid.c`, so that a static build leaves a saved renderer's name alone. None of these
changes draws anything.

The commit with the tag `last-four-renderers` (4a702ec51, tree d324dcf70) was run before the removal, with seed 1: each
of its four renderers drew `demo1.dm2`, 23 frames, in the scenes `world` and `particles`, compared with a limit of 0 with
the recordings of a248112ce and of an earlier state of the tagged commit. `soft` and `metal`, with the three effects at 0, are equal
to the byte. So are `gl1` and `gl3`, but for frame 0, which comes out in more than one form from run to run: each form that it
drew is also in an earlier recording.

## The stored frames

```sh
PINS_BASEDIR=<game data> scripts/pins.sh references <set> --record
```

The set was recorded before the work of this card, at a248112ce, the head of the pull request that main has as
1c824bfcf (the engine's source is the same in both): 67 recordings, 1396 frames, of `gl1`, `gl1-metal` (the OpenGL 1.4
renderer over the Metal layer), `gl3`, `soft` and `metal`, in 12 scenes from 5 demos and a video. How the command works is
in [the manual](../../doc/100_renderpins.md), "Comparing with a stored set".

Result: `references=67 failed=0`, in 58 seconds. The worst score and the worst share of differing pixels of each
recording are the ones of a248112ce, to the last digit. No limit was changed.

| Metal beside | Worst score | Worst share of differing pixels |
|---|---|---|
| its own frames of a248112ce, 261 frames | 0 | 0 |
| `gl1-metal` | 0.00004 | 0.0006 |
| `gl1` | 0.235 | 0.940 |
| `gl3` | 0.265 | 1.000 |
| `soft` | 0.465 | 0.998 |

What this does not show:

- The Mac has no GPU of its own for OpenGL, so a software driver drew the frames of `gl1` and `gl3`. It loses large
  triangles near the eye. Those two rows hold the driver's faults, and a fault of Metal of the same size would not stand
  out in them. `gl1-metal` is the row to go by.
- `soft` has the 256 colours of the palette and no filter, so its row only says that nothing changed since a248112ce.
- The driver starts Metal with `r_pixel_dlights`, `r_particle_fade` and `r_water_ripple` at 0, so the three effects of step
  1 are not in these frames.
- Menus, the console, the loading screen, player skins, the shells round models, MD5 models, HDR, Retro, MetalFX and
  ray tracing are not in the set, nor are the mission packs.
- The limits of 0 for Metal hold on the GPU that made the set.
- The pictures show the game and are not in this repository.

## The maps

The engine's `listmaps` names 47 maps in the game's data. Each was loaded in Metal with the default
settings, the three effects on, in a window of 640 x 480 without sound:

```sh
release/quake2 -datadir <game data> -portable +set vid_renderer metal +set vid_fullscreen 0 +set r_mode -1 \
	+set r_customwidth 640 +set r_customheight 480 +set s_initsound 0 +set metal_stats 1 \
	+set pins_dir <dir> +set pins_scenario <map> +set pins_capture 1000000 +exec <script>
```

The script is `map <map>`, 60 times `wait`, `screenshot tga`, 60 times `wait`, `screenshot tga`, `quit`. `pins_capture` makes
it a pin run: a game that is dropped ends the engine with an error, and no other renderer takes over.

| Run | Maps | Failed | Time |
|---|---|---|---|
| an engine for each map | 47 | 0 | 114 s |
| one engine through all of them | 47 | 0 | 106 s |
| main before this card (c3f8870f6), an engine for each map | 47 | 0 | 115 s |

How we know that a map was drawn: Metal says which map's world it loaded (`metal_stats`), and that is the map asked for.
Between the two pictures it drew at least 73 frames, with 1095 draws or more, no failed command buffer, no skipped
frame and nothing left out. The 94 pictures of a run all differ. Above the status bar each has more than 1300 colours,
and the most frequent one covers 10.2% at most. A sheet of 47 of them was looked at: each shows a place of a map, the weapon and the
status bar. A map that is not there ends the engine with status 0, so the status alone was not taken as proof.

The log has the same lines as main's, apart from numbers. Two things in it sound like a warning, in both: there is no
`yq2.cfg`, and in 17 maps two skins of the tank with `..` in their path are not asked for. That second line is harmless, but the
two are the tank commander's own skins, and neither build could load them from the pak: [FIX565](FIX565.md). After the run through all maps
Metal had freed what it made: 4296 of 4296 textures, 146 of 146 buffers.

What this does not show: only the view from the start of each map was drawn, for about two seconds, and nobody moved. The
mission packs and CTF were not run, and no iPhone or iPad.

# Step 4, second half: the software renderer is removed

Decision: [record 0020](../decisions/0020-metal-only.md). Metal is the only renderer. The commit with the tag
`last-four-renderers` still builds the others.

## What used the software renderer, and what became of it

| What | Where it was | What became of it |
|---|---|---|
| The renderer | `src/client/refresh/soft/` | gone |
| The record of a load in progress, which took a refused map back | `files/models.c`: `Mod_LoadBegin`, `Mod_LoadEnd`, `Mod_LoadHunk`, `Mod_LoadAbandon`, `Mod_ReclaimUnfinished` | gone. Metal takes such a load back with `RM_FreeUnfinished`, which `tests/check-bsp-loader.sh` and two tests of `tests/unit/test_rm_model.c` now hold |
| One row of a map's visibility | `files/pvs.c`: `Mod_ClusterPVSRow`, `Mod_DecompressVis` | gone. Metal has `Mod_ClusterPVS` in `rm_model.c` and `rm_decompress_vis` in `rm_pure.c` |
| The resampler for a replaced texture | `files/image.c`: `ResizeSTB`; the vendored `files/stb_image_resize.h`; `IMGSIZE_ResizeBytes`, `IMGSIZE_Scale2xBytes` | gone. Metal uploads a replaced texture at its own size |
| A product of two matrices | `src/common/shared/shared.c`: `R_ConcatTransforms` | stays for now, though nobody calls it: a change of this size leaves the shared file alone |
| The words of a text, counted | `src/common/shared/shared.c`: `Word_Count` | stays with its test, for the same reason: GitHub's code scan lists the old alerts of each scanned file that a change of this size touches as new. The OpenGL 1.4 renderer was its last caller |
| The palette and the table of light levels, `pics/colormap.pcx` | the software renderer read both, Metal reads the palette | the palette stays |
| The marks of what was drawn over the border of a small view | `cl_screen.c`: `SCR_DirtyRect`, `SCR_AddDirtyPoint`, `SCR_DirtyScreen` | gone. The border is drawn whole in every frame |
| The colour of the edges beside a video | `cl_cin.c`: `SCR_MinimalColor` | gone. The edges are black |
| The console's picture, always stretched under this renderer | `cl_conback.c`: `Con_BackKeep43` | `con_backaspect` alone decides |
| The renderer that ran when Metal did not start | `vid.c`: `VID_CheckChanges` | nothing runs: the game ends with a message (below) |
| "renderer" in the video menu | `videomenu.c` | gone: there is nothing to choose. `vid_renderer` stays for the console, and for a library of the player's own |
| "texture filter" as a pattern of dots, `sw_texture_filtering` | `vidrules.c` | gone; the item sets `gl_texturemode` |
| 18 settings that nothing else registers, 15 of them `sw_*` | `sw_main.c`; `sw_draworder` also in the list of `cl_main.c`, the prefix `sw_` in the list of a render trace | gone (below) |
| `STATIC_RENDERER` | `Makefile`, the static build, the iOS build | the word goes, since there is one renderer: `STATIC_MODULES=1` links Metal in. `make` stops where it is set to anything else, because older instructions name `soft`, and the build would otherwise link something else than it was told |
| The build | `ref_soft` in `make all` and in the CI's analysis | gone. `make` builds the client on macOS alone |
| Pin scenarios | `set sw_waterwarp 1` in ten of them, the name `soft` in the harness's checks | the line is gone, Metal never read it. `tests/check-bounded-run.sh` uses `mylib` now; the selftests of `scripts/pins.sh` and `scripts/pins/evidence.py` keep `soft` as the name of a second renderer, in records that they make up |
| The renderer that two tools ran | `scripts/pins.sh make-demo`; the default of `scripts/upscale-report/report.py` | `metal`; `make-demo` also looks at the age of its library, and no longer at that of `ref_soft` |
| The bench's list of build settings to clear | `scripts/bench/adapters/quake2.sh` | `STATIC_RENDERER` stays in it, so that a value in the environment stops no build |
| The grant and the host builds of the tests | nothing of this renderer | no change |

What a player of the software renderer had and Metal lacks is in the list of step 1, each with its verdict. Every setting and
command that this renderer registered was compared with that list again; it names each one but `r_palettedtexture`, which
is `r_palettedtextures` misspelt.

## When Metal cannot start

The game ends with a message, in the terminal, in the log and, where the game was opened as an app and on iPhone and iPad,
in a box (`VID_NoRenderer` in `vid.c`):

    Quake II cannot start its graphics and has to end.
    metal: <why>

Each way in, and what holds it:

| Way in | What happens | Test |
|---|---|---|
| No Metal device, no shader library, a GPU below the floor, no window: `Init` of `ref_metal` fails | the message with Metal's own reason | `vid_start_without_metal_ends_with_the_reason` with a renderer that fails; a run without `ref_metal.metallib` (below) |
| No `ref_metal.dylib`, or one of another API version | the message names the file or the versions | the same place, `VID_LoadRenderer`, whose reason is passed on; a run without the library (below) |
| `vid_renderer` names a library of the player's own that does not start | Metal, once, and its name is saved; when Metal does not start either, the message has a line for each | `vid_start_mylib_gives_way_to_metal_once` |
| A failed `vid_restart` in a running game | the message. The settings are written as with any end of the game; a mode that "apply" was trying is not among them, the old three are | `try_the_engine_ends_while_it_asks`; a run (below) |
| A pin run | ends at once, no box, no other renderer | `vid_start_a_pin_run_shows_no_box` |

There is no loop: `VID_CheckChanges` tries the named library, then Metal, and ends. A failed first start writes neither
`config.cfg` (`CL_ConfigMayBeWritten`) nor the console's history, which it would have written empty (`CL_Shutdown`;
`vid_start_a_failed_first_one_keeps_the_console_history`). No savegame is touched.

A run of the game showed one thing more. Metal, when it cannot start with a mode, tries the mode that ran before and writes
that one to `r_mode`; so a missing file at a `vid_restart` saved the old mode in place of the one the player had just asked
for. `VID_CheckChanges` puts back `r_mode`, `vid_fullscreen` and `vid_rate` as they were asked for, and Metal after a library
that did not start is given them too. A setting that nobody had registered before the attempt is not put back: `r_mode` at the
first start of all, which then has Metal's own default (`vid_start_the_first_one_after_mylib_has_the_default_mode`). One that
a server set stays the server's, so `config.cfg` does not get it (`vid_start_a_servers_mode_stays_the_servers`).

A graphics preset that was chosen just before is not taken back when Metal does not start: the game ends, and the
configuration keeps it, with the player's own values in `vid_preset_saved` (`gfxleave_a_preset_stays_where_metal_does_not_start`).
No preset is known that stops Metal from starting.

The text of the message is ASCII: a name or a reason may be cut inside a character, and macOS ends a program that shows a box
with a text that is no UTF-8 (`vid_start_the_text_of_the_box_is_ascii`).

Until this change the software renderer ran in these cases. So a Mac whose GPU is below the floor of `ref_metal` starts no
game now. The package that CI makes for tests has its shader library, `ref_metal.metallib`: the job builds the shaders, and
its packaging step fails when the file is missing. That the package starts a game was not shown on a runner.

## Where the software renderer's tests went

| Was | What holds the behaviour now |
|---|---|
| `tests/unit/test_sw_model.c`: the room behind the light lump, a light coordinate on the face or on none | the same cases in `tests/unit/test_rm_model.c` |
| the rest of `test_sw_model.c`: the slot's name, sky, narrow, unlit and turned faces, the light point | the cases of `tests/unit/facebounds.h`, which `test_rm_model.c` already ran on Metal's loader |
| `test_sw_model.c`: how a face is cut into spans, the sky of a brush entity, more edges than its table holds | only code that is gone |
| `tests/unit/test_pvs.c`: a cluster outside the map | `rm_model_cluster_out_of_range_sees_everything` in `test_rm_model.c`; the row decoder has its cases in `tests/metal/rm_host_test.c` |
| `tests/unit/test_bspgraph.c`: five `slot_*` tests | `rm_model_a_refused_load_leaves_no_slot`, `rm_model_a_refused_map_is_read_again` and `tests/check-bsp-loader.sh` with 12 mutants of Metal's own rules. That a skin or a sprite's picture which ends the load leaves no memory: the first of the two looks, where the picture is asked for, that the slot has the model's hunk, for an MD2 and a sprite |
| `tests/unit/test_soft_border.c`: a view size that is no number; a map name that is refused before the renderer | `viewsize_that_is_no_number_gives_a_view` in `test_cl_screen.c`; `bad_map_name_never_reaches_the_renderer` in `test_menu_hold.c` |
| `test_soft_border.c`: what stays of the picture under the border, and what is drawn over it | only code that is gone: Metal draws every frame from the start, and `border_of_each_renderer` in `test_cl_screen.c` counts the four parts of the border in every frame |
| `tests/unit/test_sw_draw.c`, `test_sw_view.c`, `test_soft_buffer.c` | only code that is gone: its characters, its view, its tables and its depth buffer |
| `test_imgsize.c`: the two sizes for the resampler | only code that is gone |
| `border_`, `cinematic_` and `console_background_follows_the_renderer_that_runs`: this renderer was drawn for in another way | the border, a video's edges and the console's picture are the same under any renderer: `border_of_each_renderer`, the cases of `test_cl_cinsize.c`, `console_background_keeps_its_shape` |
| the menu tests under `soft` | the same tests under `metal` or `mylib` |
| `try_the_old_renderer_after_the_last_one` and the rule of TASK366 that the renderer that ran before is tried last | dropped by the decision: no other renderer is tried after Metal |

`tests/check-title-fit.sh`, `check-mode-size.sh`, `check-build-deps.sh` and `check-static-modules.sh` read Metal's files now.

## An old configuration that names the software renderer

`soft` is handled as `gl1` and `gl3` are: Metal starts, the game says so once and saves the new name; from a server the name
stays the server's and is not saved as the player's; a pin run ends. `every_old_setting_does_no_harm` has all 46 names that
only the removed renderers registered, and starts the game twice with each of the three old names. A static build still leaves
`vid_renderer` as it is.

## What a player notices

- Nothing, on a Mac that runs Metal: the frames are the same.
- The video menu has no "renderer".
- Where Metal cannot start there is no game, and a message says why.
- A configuration that names `soft` starts Metal, and the game says so once.

## What was run

On an Apple silicon Mac, with the game's data, on the engine sources of this change:

- The frames: `scripts/pins.sh references <set> --record` with the stored set, 67 recordings, `failed=0`. The 12 recordings of
  `metal` (261 frames) differ in nothing (`worst=0 worst_bad=0`).
- All 47 maps that the engine lists load and draw, each in an engine of its own (the start of each map, about two seconds).
- Without `ref_metal.dylib`, and without `ref_metal.metallib`: the game ends with status 1 and "metal: ref_metal.dylib cannot be
  found", or "metal: Metal did not start: cannot load the shader library ref_metal.metallib next to ref_metal: library not
  found". `config.cfg` and the console's history are the same bytes as before.
- `ref_metal.metallib` taken away while `base1` ran, then `set r_mode 5` and `vid_restart`: the same message. `config.cfg` has
  the mode 5, the other settings and the key bindings, and a savegame made just before has its four files. The configuration
  named `soft` and set `sw_waterwarp`; the game said once that `soft` was removed, and neither name was saved.

Not run: a Mac without a Metal device or with a GPU below the floor (a stand-in renderer takes their place in the tests), the box
of an app that was opened from the Finder, an iPhone or iPad, and the mission packs.

## Platforms without Metal

`make` builds the dedicated server and the game module there, and says that there is no client. The sources of the client for
those systems are in the tree and are not built by `all`.
