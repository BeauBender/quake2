# TASK382, step 1: what the OpenGL and software renderers do that Metal does not

Card: TASK382 (#1654). Decided by the owner on 2026-12-25: Metal is to be the only renderer. This file holds the
first of its five steps. No renderer is removed here.

## Was the move complete?

Nearly. Metal has every entry point of the renderer interface and draws every kind of thing the game has. The
comparison found 4 entries that were missing and small, which are here now, and 6 that are larger and wait for a
plan. Step 4, the removal, must not start before those are brought over or left out by the owner's word.

What a player sees who comes from the OpenGL 3.2 renderer, the default until now: Metal has the look of the OpenGL 1.4
renderer. The dynamic lights have coarser edges, particles a harder one, and the picture under water squeezes and does
not ripple. The brightness settings of OpenGL 3.2 have names of their own and are not taken over.

## The list

Paths are under `src/client/refresh/`; the lines are those of the commit that adds this file. Verdicts: 30 the same,
5 better in Metal, 4 brought over, 6 to bring over, 9 left out.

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
| Dynamic lights on walls, worked out for each pixel: a round spot in place of one with the lightmap's coarse steps | `gl3/gl3_shaders.c:589` | only with `r_rt_shadows 1` on a GPU that traces rays | **to bring over**, about 250 lines |
| Flash blobs, `gl1_flashblend` | `gl1/gl1_light.c:72` | `metal/rm_light.c:358` | the same |
| Water, slime, translucent surfaces | `gl1/gl1_warp.c:292`, `gl1/gl1_surf.c:477` | `metal/rm_warp.c:469`, `metal/rm_surf.c:562` | the same |
| The view under water: the squeeze of the picture, `gl1_waterwarp` | `gl1/gl1_main.c:735` | `metal/rm_main.c:1210` | the same |
| The view under water: the ripple of the picture, `gl3_usefbo`, `sw_waterwarp` | `gl3/gl3_main.c:1658`, `soft/sw_scan.c:47` | nothing; the squeeze only | **to bring over**, about 200 lines |
| Sky box, turning skies, `r_farsee`, `r_fixsurfsky` | `gl1/gl1_warp.c:655` | `metal/rm_warp.c:185` | the same |
| Doors, lifts and other brush entities | `gl1/gl1_surf.c:900`, `gl3/gl3_surf.c:488` | `metal/rm_surf.c:857` | the same |
| A translucent brush entity: no stock map has one, a mod can | `gl1/gl1_surf.c:842`, `gl3/gl3_surf.c:446` | `metal/rm_surf.c:699`; it was not drawn at all | **brought over** |
| Models, shells, the infrared goggles, the weapon, `hand`, `r_gunfov`, `r_lerpmodels` | `gl1/gl1_mesh.c:460`, `gl3/gl3_mesh.c:650`, `soft/sw_alias.c:740` | `metal/rm_mesh.c:245` | the same |
| MD5 models of the 2023 release | none of the three draws them | `metal/rm_md5.c:302` | better in Metal |
| Shadows, `r_shadows`, `gl1_stencilshadow` | `gl1/gl1_mesh.c:236` | `metal/rm_mesh.c:104` | the same |
| Sprites, beams, models that are missing | `gl1/gl1_main.c:164`, `gl1/gl1_main.c:1956`, `gl1/gl1_main.c:264` | `metal/rm_effects.c:54`, `metal/rm_effects.c:134`, `metal/rm_effects.c:186` | the same |
| Particles, round or square, by size and distance | `gl1/gl1_main.c:424` | `metal/rm_effects.c:350` | the same |
| Particles with a soft edge, `gl3_particle_fade_factor` | `gl3/gl3_shaders.c:878` | a hard edge, as OpenGL 1.4 | **to bring over**, about 60 lines |
| Shapes of particles, `sw_custom_particles` | `soft/sw_part.c:43` | `gl1_particle_square` | left out: an experiment of the software renderer, off by default |
| The flash of the screen, `gl_polyblend` | `gl1/gl1_main.c:593` | `metal/rm_main.c:1306` | the same |
| Fog | none of the three has it | none | the same |
| Flicker of surfaces that lie on each other, `gl_zfix` | `gl1/gl1_surf.c:935`, `gl3/gl3_surf.c:526` | `metal/rmb_encode.m:1665` | **brought over** |
| Anti-aliasing, `r_msaa_samples` | `gl1/gl1_sdl.c:97`, `gl3/gl3_sdl.c` | none in the classic view; `r_metalfx 2` smooths edges over time | **to bring over**, ticket #1471, about 400 lines |
| Two pictures for 3D glasses, `gl1_stereo` and its three settings | `gl1/gl1_main.c:1156` | `metal/rm_main.c:859` | left out: made for glasses and displays that no Apple device drives; red and cyan glasses would work, about 300 lines, if somebody asks |

### Brightness, textures and pictures

| What | In the old renderer | In Metal | Verdict |
|---|---|---|---|
| `vid_gamma`, `gl1_intensity` | `gl1/gl1_image.c:1201` | `metal/rm_image.c:708`; the menu restarts the renderer when its page is left | the same |
| `gl3_intensity`, `gl3_overbrightbits`, `sw_overbrightbits`: any number, at once | `gl3/gl3_main.c:2116`, `soft/sw_main.c:441` | `gl1_intensity`, `gl1_overbrightbits` (0, 1, 2 or 4) | left out: the same purpose under the OpenGL 1.4 name |
| Brightness of the menu, the status bar and videos apart, `gl3_intensity_2D` | `gl3/gl3_shaders.c:216` | `vid_gamma` changes both | **to bring over**, about 60 lines |
| What a saved `gl3_particle_size`, `gl3_particle_square` or `gl3_intensity` said | `gl3/gl3_main.c:256` | `gl1_particle_size`, `gl1_particle_square`, `gl1_intensity`: the saved numbers are not taken over | **to bring over**, about 40 lines |
| Filters: `gl_texturemode`, `r_anisotropic`, `r_nolerp_list`, `r_lerp_list`, `r_2D_unfiltered`, `r_videos_unfiltered` | `gl1/gl1_image.c:222`, `gl3/gl3_image.c:131` | `metal/rm_image.c:103` | the same |
| `sw_texture_filtering`, a dither pattern | `soft/sw_scan.c:563` | `gl_texturemode` | left out: a way round the missing filter of a renderer without a GPU |
| Replaced textures (TGA, PNG, JPEG), `r_retexturing`, `r_validation`, `r_scale8bittextures` | `gl1/gl1_image.c:1069`, `gl3/gl3_image.c:592`, `soft/sw_image.c:505` | `metal/rm_image.c:576`: the loaders in `files/` are shared | the same |
| Paletted textures, `gl1_texturealphamode`, `gl1_texturesolidmode`, `gl1_picmip`, `gl1_round_down` | `gl1/gl1_image.c:583` | every image is stored whole, 32 bit | left out: they saved the memory of cards of 1999 |
| The look of 8 bit colour and few lines | the software renderer | `r_presentation 1` (Retro) | better in Metal |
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

## Metal is the default

- A new player starts in Metal (`VID_DEFAULT_RENDERER`). After a renderer that does not start the others are
  tried from the top, each once: `metal`, `gl3`, `gl1`, `soft`. So a chosen or saved one that fails leads to Metal.
  After `soft` comes the one that ran before, as TASK366 has it.
- Every old `config.cfg` names a renderer, chosen or not, so the name alone cannot say what the player wants. A new
  file holds `cfg_metal_first 1`. At the end of a `config.cfg` without it, `gl1`, `gl3`, `gl4`, `vk` and `soft` become
  `metal` (`Qcommon_MetalFirst`), once. A choice made after that stays, and so do the command line, `autoexec.cfg` and
  a library of the player's own. A player who had chosen OpenGL 1.4 on purpose has to choose it once more.
- `make` on macOS builds `ref_metal` too. It needs the Metal compiler; without it, `METAL_SHADERS=no` builds the rest,
  and the CI build uses that.
- When no renderer starts, the message names each one and its reason. For a renderer that was loaded this is the last
  line it printed in its start; Metal keeps the first cause for that line (`RM_Why`).
- A renderer that takes over because Metal did not start is saved in `vid_renderer`, as before this change. After the
  cause is gone, the player chooses Metal again in the video menu.

## Tests

- `config_from_before_metal_starts_in_metal_once` (`tests/unit/test_config_kept.c`): each old name, a library of the
  player's own, a newer file, `autoexec.cfg`, and that a later choice is kept.
- `metal_first_and_why_no_renderer_starts` (`tests/unit/test_gfx_saved.c`): the order, and the message.
- `vidrules_renderer_specific_settings`, `vidrules_cvar_names`, `vidapply_each_item_under_each_renderer`: "color light"
  is live under Metal.
- `tests/metal/rm_lightload_test.c`: with `gl3_colorlight 0` the light under a model and the lightmap have no colour.
- `tests/metal/rm_host_test.c`: `rm_light_grey` and `rm_trans_bmodel_color`. The drawing itself has no committed test:
  it was looked at in runs of the game, below.

## Seen in the game

Small window, the game's own maps, on one Mac; no picture is kept here.

- A new player, and a configuration with `vid_renderer "gl3"`: Metal runs. OpenGL 1.4 chosen after that stays.
- Without the shader library and the other renderers: the game ends, and the message has a reason for each.
- `gl3_colorlight 0` with `r_lightmap 1`: from 97% to 7% of the pixels have a colour, the weapon and the status bar;
  back at 1 the frame is the one from before, byte for byte.
- A scratch build of the game module with translucent doors, in front of a door: it is drawn see-through, and leaving
  the entities out changes the frame. `metal_stats` counts none as left out. It is not the same picture as OpenGL
  1.4, which has the door darker or brighter by what was drawn before it (section 22 of the plan).
- `gl_zfix 1`: the game runs with it, and the frame changes a little. No map with flicker was looked for.
