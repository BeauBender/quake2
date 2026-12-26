# Menu audit: each menu item, its setting, and when it applies

TASK335 (#1273), slice B. One row for each item that the menu code builds (`src/client/menu/menu.c` and
`src/client/menu/videomenu.c`, with the tables of `src/client/menu/vidrules.c`), as the code stood at the head of
slice A (79b89be6e); a slice that changes how an item applies updates its row (slice C: "touch controls"; slice D: the video, renderer options and tuning pages;
slice E: the question after "apply"; slice F: the graphics preset; slice G: the readers of the deathmatch flags).
`tests/check-menu-audit.sh` compares the **key** column with the items in the code and fails, naming the item, on an
item without a row or a row without an item, and on a cvar of the "cvar or command" column whose entry in
`doc/040_cvarlist.md` does not say when the menu's change applies; its header says what it can and cannot see.
Slice B changed no menu behaviour: the "should" column is the card's goal, for the slices that follow.

The columns:

- **page**: the page as the player sees it, with the C name of its `menuframework_s` in the key.
- **key**: `<page>/<item>`, the item's C name; `<page>/<table>:<label>` for an item a loop builds from one entry of
  a table; `<page>/<expression>` for a loop that builds slots (saves, servers, addresses), one row for the loop.
- **cvar or command**: what the item writes or runs. A dash: it writes nothing (a heading, a page link).
- **read**: where the engine reads it, as `file:function` under `src/` (several readers: the one that decides when
  the change shows, then the others). "each frame" means the reader runs every frame or every input event and
  takes the new value there; "on `vid_restart`" means the renderer or the window reads it when it starts; "on
  change" means a `modified` flag or a callback picks it up at the next frame. "not traced": the reader was not
  found in this repository; nothing is guessed.
- **applied today**: "at once" (the item writes the cvar or runs the command when it is changed or chosen);
  "on leaving the page (renderers)" (the item writes the cvar at once; the named renderers read it only as they
  start, so the renderer restarts by itself, once, when the page is left; slice D; the graphics preset writes its cvars
  only then, slice F); "apply" (the video page's
  "apply" writes it, `ApplyChanges` in `videomenu.c`, and restarts the renderer; after another renderer, mode or
  fullscreen it asks whether to keep it, and without a yes the old one is back; slice E); "read at start" (the engine reads it once, when the app
  starts; no item is left that way after slice C); "at the next map" (a server or game rule read when a map starts).
- **should**: what the card asks for: "at once"; "restart by itself" (the renderer restarts on the choice or on
  leaving the page, keeps the game and returns to the page); "apply, old back unless confirmed" (a display mode
  or a renderer); "no change" (already at once, or not a setting).

## Main, game and multiplayer pages

| page | item label | key | cvar or command | read | applied today | should |
|---|---|---|---|---|---|---|
| Main | (plaque picture) | `s_main/s_plaque` | - | - | not a setting | no change |
| Main | (logo picture) | `s_main/s_logo` | - | - | not a setting | no change |
| Main | game | `s_main/s_game` | opens Game | - | at once | no change |
| Main | multiplayer | `s_main/s_multiplayer` | opens Multiplayer | - | at once | no change |
| Main | options | `s_main/s_options` | opens Options | - | at once | no change |
| Main | video | `s_main/s_video` | opens Video | - | at once | no change |
| Main | quit | `s_main/s_quit` | opens the quit page | - | at once | no change |
| Game | easy | `s_game_menu/s_easy_game_action` | `skill 0`, `deathmatch 0`, `coop 0`, then `loading ; killserver ; wait ; newgame` | `skill`: `game/g_ai.c:M_CheckAttack` and the game module's other readers; `newgame`: not traced | at once (a new game) | no change |
| Game | medium | `s_game_menu/s_medium_game_action` | `skill 1`, `deathmatch 0`, `coop 0`, then `loading ; killserver ; wait ; newgame` | `skill`: `game/g_ai.c:M_CheckAttack` and the game module's other readers; `newgame`: not traced | at once (a new game) | no change |
| Game | hard | `s_game_menu/s_hard_game_action` | `skill 2`, `deathmatch 0`, `coop 0`, then `loading ; killserver ; wait ; newgame` | `skill`: `game/g_ai.c:M_CheckAttack` and the game module's other readers; `newgame`: not traced | at once (a new game) | no change |
| Game | hard+ | `s_game_menu/s_hardp_game_action` | `skill 3`, `deathmatch 0`, `coop 0`, then `loading ; killserver ; wait ; newgame` | `skill`: `game/g_ai.c:M_CheckAttack` and the game module's other readers; `newgame`: not traced | at once (a new game) | no change |
| Game | (blank line) | `s_game_menu/s_blankline` | - | - | not a setting | no change |
| Game | load game | `s_game_menu/s_load_game_action` | opens Load game | - | at once | no change |
| Game | save game | `s_game_menu/s_save_game_action` | opens Save game | - | at once | no change |
| Game | credits | `s_game_menu/s_credits_action` | opens the credits | - | at once | no change |
| Game | mods | `s_game_menu/s_mods_action` | opens Mods | - | at once | no change |
| Load game | (quick save slot) | `s_loadgame_menu/s_loadgame_actions[0]` | `load quick`; `<damaged>` and greyed when `load` would refuse its `server.ssv` (FIX434) | `server/sv_cmd.c:SV_Loadgame_f` | at once | no change |
| Load game | (save slots) | `s_loadgame_menu/s_loadgame_actions[i + 1]` | `load save<n>`; `<damaged>` and greyed as the quick save slot (FIX434) | `server/sv_cmd.c:SV_Loadgame_f` | at once | no change |
| Save game | (quick save slot) | `s_savegame_menu/s_savegame_actions[0]` | - (refuses: `SaveGameCallback` shows a popup, the slot is reserved for quicksaves, and writes nothing) | - | not a setting | no change |
| Save game | (save slots) | `s_savegame_menu/s_savegame_actions[i + 1]` | `save save<n>`, over a `<damaged>` save too (FIX434); the autosave slot on the first page refuses as the quick save slot does | `server/sv_cmd.c:SV_Savegame_f` | at once | no change |
| Mods | mod | `s_mods_menu/s_mods_list` | (choice held for apply) | - | apply | no change |
| Mods | apply | `s_mods_menu/s_mods_apply_action` | `game <mod>` | `common/filesystem.c:FS_BuildGameSpecificSearchPath` | at once (the server stops, the demo loop starts) | no change |
| Multiplayer | join network server | `s_multiplayer_menu/s_join_network_server_action` | opens Join server | - | at once | no change |
| Multiplayer | start network server | `s_multiplayer_menu/s_start_network_server_action` | opens Start server | - | at once | no change |
| Multiplayer | player setup | `s_multiplayer_menu/s_player_setup_action` | opens Player setup | - | at once | no change |
| Multiplayer | customize controls | `s_multiplayer_menu/s_customize_options_action` | opens Multiplayer controls | - | at once | no change |
| Join server | address book | `s_joinserver_menu/s_joinserver_address_book_action` | opens Address book | - | at once | no change |
| Join server | connect to... | `s_joinserver_menu/s_joinserver_server_title` | - | - | not a setting (heading) | no change |
| Join server | refresh server list | `s_joinserver_menu/s_joinserver_search_action` | `CL_PingServers_f` (the local network and the address book) | `client/cl_network.c:CL_PingServers_f` | at once | no change |
| Join server | (server slots) | `s_joinserver_menu/s_joinserver_server_actions[i]` | `connect <address>` | `client/cl_main.c:CL_Connect_f` | at once | no change |
| Address book | (address fields) | `s_addressbook_menu/f` | `adr0`, `adr1`, `adr2`, `adr3`, `adr4`, `adr5`, `adr6`, `adr7`, `adr8` | `client/cl_network.c:CL_PingServers_f` (refresh server list) | on leaving the page | no change |
| Start server | initial map | `s_startserver_menu/s_startmap_list` | (map for begin) | - | at begin | no change |
| Start server | capture limit | `s_startserver_menu/s_capturelimit_field` | `capturelimit` | not traced (the CTF game module is not in this repository) | at begin, read at the next map | no change |
| Start server | rules | `s_startserver_menu/s_rules_box` | `deathmatch`, `coop`, and `singleplayer` to 0, at begin | `server/sv_init.c:SV_InitGame` (latched), then the game module | at begin, read at the next map | no change |
| Start server | time limit | `s_startserver_menu/s_timelimit_field` | `timelimit` | `game/g_main.c:CheckDMRules` | at begin, each frame of the game | no change |
| Start server | frag limit | `s_startserver_menu/s_fraglimit_field` | `fraglimit` | `game/g_main.c:CheckDMRules` | at begin, each frame of the game | no change |
| Start server | max players | `s_startserver_menu/s_maxclients_field` | `maxclients` | `server/sv_init.c:SV_InitGame` | at begin, read at the next map | no change |
| Start server | hostname | `s_startserver_menu/s_hostname_field` | `hostname` | `server/sv_conless.c:SVC_Info` | at begin | no change |
| Start server | deathmatch flags | `s_startserver_menu/s_startserver_dmoptions_action` | opens Deathmatch flags | - | at once | no change |
| Start server | begin | `s_startserver_menu/s_startserver_start_action` | `map <map>` | `server/sv_cmd.c:SV_Map_f` | at once | no change |
| Deathmatch flags | falling damage | `s_dmoptions_menu/s_falls_box` | `dmflags` | `game/player/view.c:P_FallingDamage` (each fall) | at once | no change |
| Deathmatch flags | weapons stay | `s_dmoptions_menu/s_weapons_stay_box` | `dmflags` | `game/player/weapon.c:Pickup_Weapon`, `Drop_Weapon` | at once | no change |
| Deathmatch flags | instant powerups | `s_dmoptions_menu/s_instant_powerups_box` | `dmflags` | `game/g_items.c:Touch_Item` | at once | no change |
| Deathmatch flags | allow powerups | `s_dmoptions_menu/s_powerups_box` | `dmflags` | `game/g_items.c:SpawnItem` | at the next map | no change |
| Deathmatch flags | allow health | `s_dmoptions_menu/s_health_box` | `dmflags` | `game/g_items.c:SpawnItem`, `SP_item_health` | at the next map | no change |
| Deathmatch flags | allow armor | `s_dmoptions_menu/s_armor_box` | `dmflags` | `game/g_items.c:SpawnItem` | at the next map | no change |
| Deathmatch flags | spawn farthest | `s_dmoptions_menu/s_spawn_farthest_box` | `dmflags` | `game/player/client.c:SelectDeathmatchSpawnPoint` | at once | no change |
| Deathmatch flags | same map | `s_dmoptions_menu/s_samelevel_box` | `dmflags` | `game/g_main.c:EndDMLevel` | at once | no change |
| Deathmatch flags | force respawn | `s_dmoptions_menu/s_force_respawn_box` | `dmflags` | `game/player/client.c:ClientBeginServerFrame` | at once | no change |
| Deathmatch flags | teamplay | `s_dmoptions_menu/s_teamplay_box` | `dmflags` | `game/g_cmds.c:OnSameTeam`, `ClientTeam` | at once | no change |
| Deathmatch flags | allow exit | `s_dmoptions_menu/s_allow_exit_box` | `dmflags` | `game/g_target.c:use_target_changelevel` | at once | no change |
| Deathmatch flags | infinite ammo | `s_dmoptions_menu/s_infinite_ammo_box` | `dmflags` | `game/player/weapon.c:Pickup_Weapon` and each weapon's fire; `game/g_items.c:SpawnItem` | at once (the ammunition in the map: next map) | no change |
| Deathmatch flags | fixed FOV | `s_dmoptions_menu/s_fixed_fov_box` | `dmflags` | `game/player/client.c:PutClientInServer`, `ClientUserinfoChanged` | at each player's next spawn or change of a userinfo setting | no change |
| Deathmatch flags | quad drop | `s_dmoptions_menu/s_quad_drop_box` | `dmflags` | `game/player/client.c:TossClientWeapon` | at once | no change |
| Deathmatch flags | friendly fire | `s_dmoptions_menu/s_friendlyfire_box` | `dmflags` | `game/g_combat.c:T_Damage` (the item is shown with rogue, whose module is not in this repository) | at once | no change |
| Deathmatch flags | remove mines | `s_dmoptions_menu/s_no_mines_box` | `dmflags` | not traced (the rogue and xatrix game modules are not in this repository) | at once | no change |
| Deathmatch flags | remove nukes | `s_dmoptions_menu/s_no_nukes_box` | `dmflags` | not traced (the rogue and xatrix game modules are not in this repository) | at once | no change |
| Deathmatch flags | 2x/4x stacking off | `s_dmoptions_menu/s_stack_double_box` | `dmflags` | not traced (the rogue and xatrix game modules are not in this repository) | at once | no change |
| Deathmatch flags | remove spheres | `s_dmoptions_menu/s_no_spheres_box` | `dmflags` | not traced (the rogue game module is not in this repository) | at once | no change |
| Player setup | name | `s_player_config_menu/s_player_name_field` | `name` | `game/player/client.c:ClientUserinfoChanged` (userinfo, sent by `client/cl_input.c:CL_SendCmd`) | on leaving the page | no change |
| Player setup | (player icon) | `s_player_config_menu/s_player_icon_bitmap` | - | - | not a setting | no change |
| Player setup | model | `s_player_config_menu/s_player_model_title` | - | - | not a setting (heading) | no change |
| Player setup | (model list) | `s_player_config_menu/s_player_model_box` | `skin` (with the skin) | `game/player/client.c:ClientUserinfoChanged` | on leaving the page | no change |
| Player setup | skin | `s_player_config_menu/s_player_skin_title` | - | - | not a setting (heading) | no change |
| Player setup | (skin list) | `s_player_config_menu/s_player_skin_box` | `skin` | `game/player/client.c:ClientUserinfoChanged` | on leaving the page | no change |
| Player setup | handedness | `s_player_config_menu/s_player_hand_title` | - | - | not a setting (heading) | no change |
| Player setup | (handedness list) | `s_player_config_menu/s_player_handedness_box` | `hand` | `game/player/client.c:ClientUserinfoChanged`; the renderers' `R_DrawAliasModel` each frame | at once | no change |
| Player setup | connect speed | `s_player_config_menu/s_player_rate_title` | - | - | not a setting (heading) | no change |
| Player setup | (connect speed list) | `s_player_config_menu/s_player_rate_box` | `rate` | `server/sv_main.c:SV_UserinfoChanged` | at once | no change |
| Player setup | download options | `s_player_config_menu/s_player_download_action` | opens Download options | - | at once | no change |
| Download options | Download Options | `s_downloadoptions_menu/s_download_title` | - | - | not a setting (heading) | no change |
| Download options | allow downloading | `s_downloadoptions_menu/s_allow_download_box` | `allow_download` | `client/cl_download.c:CL_RequestNextDownload`; `server/sv_user.c:SV_BeginDownload_f` | at once | no change |
| Download options | maps | `s_downloadoptions_menu/s_allow_download_maps_box` | `allow_download_maps` | `client/cl_download.c:CL_RequestNextDownload` | at once | no change |
| Download options | player models/skins | `s_downloadoptions_menu/s_allow_download_players_box` | `allow_download_players` | `client/cl_download.c:CL_RequestNextDownload` | at once | no change |
| Download options | models | `s_downloadoptions_menu/s_allow_download_models_box` | `allow_download_models` | `client/cl_download.c:CL_RequestNextDownload` | at once | no change |
| Download options | sounds | `s_downloadoptions_menu/s_allow_download_sounds_box` | `allow_download_sounds` | `client/cl_download.c:CL_RequestNextDownload` | at once | no change |

## Options and input pages

| page | item label | key | cvar or command | read | applied today | should |
|---|---|---|---|---|---|---|
| Options | effects volume | `s_options_menu/s_options_sfxvolume_slider` | `s_volume` | `client/sound/sdl.c:SDL_Update` (each frame) | at once | no change |
| Options | OGG volume | `s_options_menu/s_options_oggvolume_slider` | `ogg_volume` | `client/sound/ogg.c:OGG_Read` (each streamed block) | at once | no change |
| Options | OGG music | `s_options_menu/s_options_oggenable_box` | `ogg_enable` | `client/sound/ogg.c:OGG_Init` (the item calls it, or `OGG_Shutdown`) | at once | no change |
| Options | OGG playback mode | `s_options_menu/s_options_oggshuffle_box` | `ogg_shuffle` | `client/sound/ogg.c:OGG_Stream` (each frame), `OGG_PlayTrack` | at once | no change |
| Options | mouse speed | `s_options_menu/s_options_sensitivity_slider` | `sensitivity` | `client/input/sdl3.c:IN_Move` (each frame) | at once | no change |
| Options | always run | `s_options_menu/s_options_alwaysrun_box` | `cl_run` | `client/cl_input.c:CL_BaseMove` (each frame) | at once | no change |
| Options | invert mouse | `s_options_menu/s_options_invertmouse_box` | `m_pitch` | `client/input/sdl3.c:IN_Move` (each frame) | at once | no change |
| Options | lookstrafe | `s_options_menu/s_options_lookstrafe_box` | `lookstrafe` | `client/input/sdl3.c:IN_Move` (each frame) | at once | no change |
| Options | free look | `s_options_menu/s_options_freelook_box` | `freelook` | `client/input/sdl3.c:IN_Move` (each frame) | at once | no change |
| Options | crosshair | `s_options_menu/s_options_crosshair_box` | `crosshair` | `client/cl_screen.c:SCR_DrawCrosshair` (each frame), `SCR_TouchPics` | at once | no change |
| Options | crosshair color | `s_options_menu/s_options_crosshair_color_box` | `crosshair_color_r`, `crosshair_color_g`, `crosshair_color_b` | `client/cl_screen.c:SCR_DrawCrosshair` (each frame) | at once | no change |
| Options | customize gamepad | `s_options_menu/s_options_customize_joy_action` | opens Gamepad | - | at once | no change |
| Options | customize controls | `s_options_menu/s_options_customize_options_action` | opens Customize controls | - | at once | no change |
| Options | presets & defaults | `s_options_menu/s_options_presets_action` | opens Binding presets | - | at once | no change |
| Options | reset defaults | `s_options_menu/s_options_defaults_action` | `exec default.cfg`, `exec yq2.cfg` | not traced (the exec of a file) | at once | no change |
| Options | go to console | `s_options_menu/s_options_console_action` | opens the console | - | at once | no change |
| Options | upscale textures | `s_options_menu/s_options_upscale_action` | opens Upscale textures | - | at once | no change |
| Gamepad | look sensitivity (slider) | `s_joy_menu/s_joy_preset_slider` | `joy_sensitivity` | `client/input/sdl3.c:IN_ApplyJoyPreset` (the item calls it), `IN_Update` | at once | no change |
| Gamepad | look sensitivity (list) | `s_joy_menu/s_joy_preset_box` | `joy_sensitivity` | `client/input/sdl3.c:IN_ApplyJoyPreset` (the item calls it) | at once | no change |
| Gamepad | show advanced | `s_joy_menu/s_joy_advanced_box` | `joy_advanced` | `client/menu/menu.c` alone (shows or hides the rows below) | at once | no change |
| Gamepad | yaw speed | `s_joy_menu/s_joy_yawspeed_slider` | `joy_yawspeed` | `client/input/sdl3.c:IN_GamepadMove` (each frame) | at once | no change |
| Gamepad | pitch speed | `s_joy_menu/s_joy_pitchspeed_slider` | `joy_pitchspeed` | `client/input/sdl3.c:IN_GamepadMove` (each frame) | at once | no change |
| Gamepad | extra yaw speed | `s_joy_menu/s_joy_extra_yawspeed_slider` | `joy_extra_yawspeed` | `client/input/sdl3.c:IN_GamepadMove` (each frame) | at once | no change |
| Gamepad | extra pitch speed | `s_joy_menu/s_joy_extra_pitchspeed_slider` | `joy_extra_pitchspeed` | `client/input/sdl3.c:IN_GamepadMove` (each frame) | at once | no change |
| Gamepad | ramp time | `s_joy_menu/s_joy_ramp_time_slider` | `joy_ramp_time` | `client/input/sdl3.c:IN_UpdateExtraSpeed` (each frame) | at once | no change |
| Gamepad | invert pitch | `s_joy_menu/s_joy_invertpitch_box` | `joy_pitchspeed` (its sign) | `client/input/sdl3.c:IN_GamepadMove` (each frame) | at once | no change |
| Gamepad | rumble intensity | `s_joy_menu/s_joy_haptic_slider` | `joy_haptic_magnitude` | `client/input/sdl3.c:Haptic_Feedback`, `Controller_Rumble` (each effect) | at once | no change |
| Gamepad | sticks config | `s_joy_menu/s_joy_stickcfg_action` | opens Sticks | - | at once | no change |
| Gamepad | gyro options | `s_joy_menu/s_joy_gyro_action` | opens Gyro | - | at once | no change |
| Gamepad | customize buttons | `s_joy_menu/s_joy_customize_buttons_action` | opens Gamepad buttons | - | at once | no change |
| Gamepad | custom. alt buttons | `s_joy_menu/s_joy_customize_alt_buttons_action` | opens Gamepad alt buttons | - | at once | no change |
| Gamepad | touch controls | `s_joy_menu/s_joy_touch_box` | `in_touch` | `client/input/sdl3.c:IN_TouchShown` (each frame and each touch event) | at once | no change |
| Gamepad | touch size | `s_joy_menu/s_joy_touch_scale_slider` | `in_touch_scale` | `client/input/sdl3.c:IN_TouchSync` (each touch event) | at once | no change |
| Gamepad | left-handed | `s_joy_menu/s_joy_touch_swap_box` | `in_touch_swap` | `client/input/sdl3.c:IN_TouchSync` (each touch event) | at once | no change |
| Sticks | layout | `s_sticks_config_menu/s_stk_layout_box` | `joy_layout` | `client/input/sdl3.c:IN_GamepadMove` (each frame) | at once | no change |
| Sticks | left stick | `s_sticks_config_menu/s_stk_title_text[0]` | - | - | not a setting (heading) | no change |
| Sticks | expo (left) | `s_sticks_config_menu/s_stk_expo_slider[0]` | `joy_left_expo` | `client/input/sdl3.c:IN_GamepadMove` (each frame) | at once | no change |
| Sticks | snap to axis (left) | `s_sticks_config_menu/s_stk_deadzone_slider[0]` | `joy_left_snapaxis` | `client/input/sdl3.c:IN_GamepadMove` (each frame) | at once | no change |
| Sticks | deadzone (left) | `s_sticks_config_menu/s_stk_deadzone_slider[1]` | `joy_left_deadzone` | `client/input/sdl3.c:IN_GamepadMove` (each frame) | at once | no change |
| Sticks | right stick | `s_sticks_config_menu/s_stk_title_text[1]` | - | - | not a setting (heading) | no change |
| Sticks | expo (right) | `s_sticks_config_menu/s_stk_expo_slider[1]` | `joy_right_expo` | `client/input/sdl3.c:IN_GamepadMove` (each frame) | at once | no change |
| Sticks | snap to axis (right) | `s_sticks_config_menu/s_stk_deadzone_slider[2]` | `joy_right_snapaxis` | `client/input/sdl3.c:IN_GamepadMove` (each frame) | at once | no change |
| Sticks | deadzone (right) | `s_sticks_config_menu/s_stk_deadzone_slider[3]` | `joy_right_deadzone` | `client/input/sdl3.c:IN_GamepadMove` (each frame) | at once | no change |
| Sticks | both sticks | `s_sticks_config_menu/s_stk_title_text[2]` | - | - | not a setting (heading) | no change |
| Sticks | outer thresh | `s_sticks_config_menu/s_stk_threshold_slider` | `joy_outer_threshold` | `client/input/sdl3.c:IN_GamepadMove` (each frame) | at once | no change |
| Gyro | gyro mode | `s_gyro_menu/s_gyro_mode_box` | `gyro_mode` | `client/input/sdl3.c:IN_CheckGyroModified` (on change) | at once | no change |
| Gyro | gyro space | `s_gyro_menu/s_gyro_space_box` | `gyro_space` | `client/input/sdl3.c:IN_CheckGyroModified` (on change) | at once | no change |
| Gyro | local roll | `s_gyro_menu/s_gyro_local_roll_box` | `gyro_local_roll` | `client/input/sdl3.c:IN_CheckGyroModified` (on change) | at once | no change |
| Gyro | yaw sensitivity | `s_gyro_menu/s_gyro_yawsensitivity_slider` | `gyro_yawsensitivity` | `client/input/sdl3.c:IN_CheckGyroModified` (on change) | at once | no change |
| Gyro | pitch sensitivity | `s_gyro_menu/s_gyro_pitchsensitivity_slider` | `gyro_pitchsensitivity` | `client/input/sdl3.c:IN_CheckGyroModified` (on change) | at once | no change |
| Gyro | tightening | `s_gyro_menu/s_gyro_tightening_slider` | `gyro_tightening` | `client/input/sdl3.c:IN_CheckGyroModified` (on change) | at once | no change |
| Gyro | smoothing | `s_gyro_menu/s_gyro_smoothing_slider` | `gyro_smoothing` | `client/input/sdl3.c:IN_CheckGyroModified` (on change) | at once | no change |
| Gyro | acceleration | `s_gyro_menu/s_gyro_acceleration_box` | `gyro_acceleration` | `client/input/sdl3.c:IN_CheckGyroModified` (on change) | at once | no change |
| Gyro | multiplier | `s_gyro_menu/s_gyro_accel_mult_slider` | `gyro_accel_multiplier` | `client/input/sdl3.c:IN_CheckGyroModified` (on change) | at once | no change |
| Gyro | lower thresh | `s_gyro_menu/s_gyro_accel_lower_thresh_slider` | `gyro_accel_lower_thresh` | `client/input/sdl3.c:IN_CheckGyroModified` (on change) | at once | no change |
| Gyro | upper thresh | `s_gyro_menu/s_gyro_accel_upper_thresh_slider` | `gyro_accel_upper_thresh` | `client/input/sdl3.c:IN_CheckGyroModified` (on change) | at once | no change |
| Gyro | place the gamepad on a flat, | `s_gyro_menu/s_calibrating_text[0]` | - | - | not a setting (text) | no change |
| Gyro | stable surface to... | `s_gyro_menu/s_calibrating_text[1]` | - | - | not a setting (text) | no change |
| Gyro | calibrate | `s_gyro_menu/s_calibrate_gyro` | `StartCalibration` (a popup while it runs) | `client/input/sdl3.c:StartCalibration` | at once | no change |
| Upscale textures | factor | `s_upscale_menu/s_upscale_factor_list` | (the factor of `upscale_textures`) | - | at start of the run | no change |
| Upscale textures | write again | `s_upscale_menu/s_upscale_force_box` | (the `force` of `upscale_textures`) | - | at start of the run | no change |
| Upscale textures | scale2x | `s_upscale_menu/s_upscale_scale2x_action` | opens the confirm page (scale2x) | - | at once | no change |
| Upscale textures | MetalFX spatial | `s_upscale_menu/s_upscale_metalfx_action` | opens the confirm page (MetalFX) | - | at once | no change |
| Upscale textures | VideoToolbox ML | `s_upscale_menu/s_upscale_vt_action` | opens the confirm page (VideoToolbox) | - | at once | no change |
| Upscale confirm | start | `s_upscale_confirm_menu/s_upscale_start_action` | `upscale_textures <factor> <backend> [force]` | `CL_UpscaleTextures_f` (registered in `client/cl_main.c`) | at once | no change |
| Upscale confirm | back | `s_upscale_confirm_menu/s_upscale_back_action` | - | - | at once | no change |
| Binding presets | WASD with mouse look, classic Quake II, the controller's defaults | `s_keypresets_menu/s_keypresets_actions[i]` | opens the confirm page with the preset's plan (`KeyPreset_Plan`); writes nothing | - | at once | no change |
| Binding presets | undo the last preset | `s_keypresets_menu/s_keypresets_undo_action` | `KeyPreset_Undo`: the bindings as before the apply | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Preset confirm | earlier | `s_keypreset_confirm_menu/s_keypreset_earlier_action` | - (scrolls the list) | - | not a setting | no change |
| Preset confirm | later | `s_keypreset_confirm_menu/s_keypreset_later_action` | - (scrolls the list) | - | not a setting | no change |
| Preset confirm | apply | `s_keypreset_confirm_menu/s_keypreset_apply_action` | `KeyPreset_Apply`: the listed bindings, after planning again | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Preset confirm | back | `s_keypreset_confirm_menu/s_keypreset_back_action` | - | - | at once | no change |
| Upscale progress | cancel | `s_upscale_progress_menu/s_upscale_cancel_action` | `CL_UpscaleCancel_f` | `CL_UpscaleCancel_f` (client) | at once | no change |

## Video pages

`VidRules_Applies` (`vidrules.c`) decides for each cvar and renderer whether a change applies at once, on leaving
the page or on "apply"; the test `vidapply_the_documents_say_the_rule` compares the "applied today" cells with it.
An "apply" with none of them changed restarts nothing, except for a preset whose restart values the renderer does not
run, or one chosen after an `r_mode` typed in the console (FIX444). A preset written as the page is left restarts the
renderer, too, only when it changes one of them, or when one was written since the renderer started. Metal reads gl1's cvars by gl1's names (`VidRules_Cvar`).

| page | item label | key | cvar or command | read | applied today | should |
|---|---|---|---|---|---|---|
| Video | graphics preset | `s_opengl_menu/s_gfx_list` | the look that fits the preset's frame rate: `r_presentation`, `r_metalfx`, `r_metalfx_scale`, `r_rt_denoiser`, `r_anisotropic`, `r_md5`, `r_retexturing`, `r_hdr` (TASK354, TASK374; the scaler as this GPU runs it, FIX439; `vid_preset_saved` first), also as a page is opened from Video | `client/refresh/metal/rm_main.c:RI_Init` (on `vid_restart`, for the presentation, `r_md5` and `r_retexturing`); the others as their own items | on leaving the page (Metal) | no change |
| Video | preset actions... | `s_opengl_menu/s_gfx_action` | opens Preset actions | - | at once | no change |
| Video | renderer | `s_opengl_menu/s_renderer_list` | `vid_renderer` | `client/vid/vid.c:VID_CheckChanges`, `VID_LoadRenderer` | apply | no change |
| Video | video mode | `s_opengl_menu/s_mode_list` | `r_mode` | `client/refresh/metal/rm_main.c:R_SetMode` (and gl1, gl3, soft's) on `vid_restart` | apply | no change |
| Video | brightness | `s_opengl_menu/s_brightness_slider` | `vid_gamma` | `client/refresh/gl1/gl1_main.c:RI_BeginFrame` and `client/refresh/metal/rm_main.c:RI_BeginFrame` (on `vid_restart`, through `R_InitImages`); gl3's `GL3_BeginFrame`, soft's `RE_BeginFrame` (on change) | on leaving the page (gl1, Metal); at once (gl3, soft) | no change |
| Video | field of view | `s_opengl_menu/s_fov_slider` | `fov` | `game/player/client.c:ClientUserinfoChanged` (userinfo, sent by `client/cl_input.c:CL_SendCmd`) | at once | no change |
| Video | ui scale | `s_opengl_menu/s_uiscale_list` | `r_hudscale`, `r_consolescale`, `r_menuscale`, `crosshair_scale` | `client/cl_screen.c:SCR_GetHUDScale`, `SCR_GetConsoleScale`, `SCR_GetMenuScale` (each frame) | at once | no change |
| Video | fullscreen | `s_opengl_menu/s_fs_box` | `vid_fullscreen` | `client/vid/vid.c:VID_CheckChanges` (on change: `vid_restart`) | apply | no change |
| Video | display (iOS only, greyed) | `s_opengl_menu/s_display_list` | - (`vid_displayindex` on the desktop, not a menu item there) | `client/vid/glimp_sdl3.c:CreateSDLWindow` | not a setting (greyed: one screen) | no change |
| Video | vertical sync | `s_opengl_menu/s_vsync_list` | `r_vsync` | `client/refresh/metal/rm_main.c:RI_BeginFrame` (on change; gl1, gl3 and soft's too) | at once | no change |
| Video | aniso filtering | `s_opengl_menu/s_af_list` | `r_anisotropic` | `client/refresh/metal/rm_main.c:RI_BeginFrame` (on change; gl1, gl3 and soft's too) | at once | no change |
| Video | multisampling | `s_opengl_menu/s_msaa_list` | `r_msaa_samples` | `client/vid/glimp_sdl3.c:GLimp_InitGraphics`; gl1's `R_SetMode`, gl3's `GL3_SetMode` (on `vid_restart`; soft and Metal have none: greyed) | on leaving the page (gl1, gl3) | no change |
| Video | texture filter | `s_opengl_menu/s_filter_list` | `gl_texturemode` (gl1, gl3, Metal); `sw_texture_filtering` (soft) | `client/refresh/metal/rm_main.c:RI_BeginFrame` (on change); soft's `client/refresh/soft/sw_scan.c:D_DrawSpansPow2` (each frame) | at once | no change |
| Video | renderer options... | `s_opengl_menu/s_ropts_action` | opens Renderer options | - | at once | no change |
| Video | ray tracing... | `s_opengl_menu/s_rt_action` | opens Ray tracing | - | at once | no change |
| Video | presentation | `s_opengl_menu/s_pres_list` | `r_presentation`; a mode that does not apply is shown with its reason and not written | `client/refresh/metal/rm_main.c:RI_Init` (on `vid_restart`) | on leaving the page (Metal) | no change |
| Video | performance display | `s_opengl_menu/s_perf_list` | `cl_showfps`, `metal_hud` | `client/cl_screen.c:SCR_Framecounter` (each frame); `client/refresh/metal/rm_main.c:RI_BeginFrame` (on change) | at once | no change |
| Video | reset to default | `s_opengl_menu/s_defaults_action` | - (rebuilds the page from the cvars) | - | at once | no change |
| Video | apply | `s_opengl_menu/s_apply_action` | `ApplyChanges` (the renderer, the mode and fullscreen, where the player changed them), then a restart and the question; the preset as by any way out | `client/vid/vid.c:VID_Restart_f` | at once | no change |
| Video question | no, go back | `s_ask_menu/s_ask_no` | the `vid_renderer`, `r_mode` and `vid_fullscreen` that ran before, then a restart; closing the page or 15 s without an answer do the same | `client/vid/vid.c:VID_Restart_f` | at once | no change |
| Video question | yes, keep it | `s_ask_menu/s_ask_yes` | - (what "apply" wrote stays, and is saved from now on) | - | at once | no change |
| Preset actions | restore my settings | `s_gfx_menu/s_gfx_restore` | the values in `vid_preset_saved` (the table's cvars only), then `vid_preset_saved` emptied, then `vid_restart` when needed | as the graphics preset | at once | no change |
| Preset actions | fit to this Mac | `s_gfx_menu/s_gfx_fit` | `optimize_rank resolution`, then `optimize run fitted` (asked twice, as the optimizer's run) | `client/menu/optimize.c:Optimize_f`; its result screen keeps the scale or not | at once | no change |
| Preset actions | measure this device | `s_gfx_menu/s_gfx_speed` | `optimize speed` (asked twice); its end opens this page again, with a speed in `vid_gpu_speed` or none (TASK374) | `client/menu/optimize.c:Optimize_f`, `client/menu/videomenu.c:GfxMeasured` | at once | no change |
| Preset actions | upscale textures... | `s_gfx_menu/s_gfx_upscale` | opens Upscale textures | - | at once | no change |
| Preset actions | re-release pak0.pak | `s_gfx_menu/s_gfx_pak` | (the path for import) | - | at once | no change |
| Preset actions | import MD5 models | `s_gfx_menu/s_gfx_import` | `import_md5 "<path>"` | `client/cl_md5import.c:CL_MD5Import_f` | at once | no change |
| Renderer options | color intensity | `s_ropts_menu/s_intensity_slider` | `gl1_intensity` (gl1, Metal), `gl3_intensity` (gl3) | `client/refresh/metal/rm_image.c:R_InitImages` and gl1's (on `vid_restart`); gl3's `GL3_BeginFrame` (on change) | on leaving the page (gl1, Metal); at once (gl3) | no change |
| Renderer options | overbrights | `s_ropts_menu/s_overbrightbits_slider` | `gl1_overbrightbits` (gl1, Metal), `gl3_overbrightbits` (gl3) | `client/refresh/metal/rm_main.c:RI_BeginFrame` (on change; gl1's and gl3's too) | at once | no change |
| Renderer options | min. light level | `s_ropts_menu/s_minlight_slider` | `gl1_minlight` (gl1, Metal) | `client/refresh/metal/rm_light.c:R_InitLight`, gl1's `R_InitImages` (on `vid_restart`) | on leaving the page (gl1, Metal) | no change |
| Renderer options | color light | `s_ropts_menu/s_colorlight_list` | `gl3_colorlight` (gl3 and metal) | `client/refresh/gl3/gl3_main.c:GL3_BeginFrame`, `client/refresh/metal/rm_main.c:RI_BeginFrame` (on change) | at once | no change |
| Renderer options | MetalFX scaler | `s_ropts_menu/s_mfx_scaler_list` | `r_metalfx` | `client/refresh/metal/rm_fxscene.c:RM_FX_Begin` (each frame, through `RM_FX_Read`) | at once | no change |
| Renderer options | MetalFX scale | `s_ropts_menu/s_mfx_scale_list` | `r_metalfx_scale` | `client/refresh/metal/rm_fxscene.c:RM_FX_Begin` (each frame) | at once | no change |
| Renderer options | drawn at ..., shown at ... | `s_ropts_menu/s_size_line` | - | `client/menu/videomenu.c:SizeLine` (each frame: `metal_view_size` with Metal, else the client's view) | not a setting (a line to read) | no change |
| Renderer options | frame generation | `s_ropts_menu/s_mfx_interp_list` | `r_metalfx_interp` | `client/refresh/metal/rm_fxscene.c:RM_FX_Begin` (each frame, through `RM_FX_Read`) | at once | no change |
| Renderer options | denoiser | `s_ropts_menu/s_denoiser_list` | `r_rt_denoiser` | `client/refresh/metal/rm_fxscene.c:RM_FX_Denoiser` (each frame) | at once | no change |
| Renderer options | water reflections | `s_ropts_menu/s_rtw_hits_list` | `r_rt_water_hits` | `client/refresh/metal/rm_rtwaterscene.c:RM_RTW_View` (each frame) | at once | no change |
| Renderer options | AO trace size | `s_ropts_menu/s_ao_scale_list` | `r_rt_ao_scale` | `client/refresh/metal/rm_rtaoscene.c:RM_RTAO_View` (each frame) | at once | no change |
| Renderer options | AO rays | `s_ropts_menu/s_ao_rays_list` | `r_rt_ao_rays` | `client/refresh/metal/rm_rtaoscene.c:RM_RTAO_View` (each frame) | at once | no change |
| Renderer options | colour space | `s_ropts_menu/s_colorspace_list` | `metal_colorspace` | `client/refresh/metal/rm_main.c:RI_BeginFrame` (on change) | at once | no change |
| Renderer options | HDR | `s_ropts_menu/s_hdr_list` | `r_hdr` | `client/refresh/metal/rm_main.c:R_HdrFrame` (each frame) | at once | no change |
| Renderer options | HDR peak | `s_ropts_menu/s_hdr_peak_slider` | `r_hdr_peak` | `client/refresh/metal/rm_main.c:R_HdrFrame` (each frame) | at once | no change |

## Ray tracing, tuning and optimizer pages (Metal)

| page | item label | key | cvar or command | read | applied today | should |
|---|---|---|---|---|---|---|
| Ray tracing | shadows | `s_rt_menu/rt_controls:shadows` | `r_rt_shadows` | `client/refresh/metal/rm_rtshadowscene.c:RM_RTS_Frame` (each frame) | at once | no change |
| Ray tracing | sun | `s_rt_menu/rt_controls:sun` | `r_rt_sun` | `client/refresh/metal/rm_rtsunscene.c:RM_RTSun_Frame` (each frame) | at once | no change |
| Ray tracing | ambient occlusion | `s_rt_menu/rt_controls:ambient occlusion` | `r_rt_ao` | `client/refresh/metal/rm_rtaoscene.c:RM_RTAO_Frame` (each frame) | at once | no change |
| Ray tracing | water reflections | `s_rt_menu/rt_controls:water reflections` | `r_rt_water` | `client/refresh/metal/rm_rtwaterscene.c:RM_RTW_Frame` (each frame) | at once | no change |
| Ray tracing | gun shadow | `s_rt_menu/rt_controls:gun shadow` | `r_rt_gunshadow` | `client/refresh/metal/rm_rtscene.c:RM_RT_Frame` (each frame) | at once | no change |
| Ray tracing | sun floor | `s_rt_menu/rt_controls:sun floor` | `r_rt_sunfloor` | `client/refresh/metal/rm_rtsunscene.c:RM_RTSun_View` (each frame) | at once | no change |
| Ray tracing | sun scale | `s_rt_menu/rt_controls:sun scale` | `r_rt_sunscale` | `client/refresh/metal/rm_rtsunscene.c:RM_RTSun_View` (each frame) | at once | no change |
| Ray tracing | AO range | `s_rt_menu/rt_controls:AO range` | `r_rt_ao_range` | `client/refresh/metal/rm_rtaoscene.c:RM_RTAO_View` (each frame) | at once | no change |
| Ray tracing | AO minimum | `s_rt_menu/rt_controls:AO minimum` | `r_rt_ao_min` | `client/refresh/metal/rm_rtaoscene.c:RM_RTAO_View` (each frame) | at once | no change |
| Ray tracing | AO scale | `s_rt_menu/rt_controls:AO scale` | `r_rt_ao_scale` | `client/refresh/metal/rm_rtaoscene.c:RM_RTAO_View` (each frame) | at once | no change |
| Ray tracing | water reflect | `s_rt_menu/rt_controls:water reflect` | `r_rt_water_reflect` | `client/refresh/metal/rm_rtwaterscene.c:RM_RTW_View` (each frame) | at once | no change |
| Ray tracing | water ripple | `s_rt_menu/rt_controls:water ripple` | `r_rt_water_normal` | `client/refresh/metal/rm_rtwaterscene.c:RM_RTW_View` (each frame) | at once | no change |
| Ray tracing | reset to defaults | `s_rt_menu/s_rt_defaults_action` | every `rt_controls` cvar to its default | as each row above | at once | no change |
| Ray tracing | tuning... | `s_rt_menu/s_rt_tune_action` | opens Tuning | - | at once | no change |
| Ray tracing | optimizer... | `s_rt_menu/s_rt_opt_action` | opens Optimizer | - | at once | no change |
| Tuning | sun elevation | `s_tune_menu/rt_tune:sun elevation` | `r_rt_sun_angles` (first number) | `client/refresh/metal/rm_rtsunscene.c:RM_RTSun_AnglesOf` (each frame) | at once | no change |
| Tuning | sun azimuth | `s_tune_menu/rt_tune:sun azimuth` | `r_rt_sun_angles` (second number) | `client/refresh/metal/rm_rtsunscene.c:RM_RTSun_AnglesOf` (each frame) | at once | no change |
| Tuning | AO rays | `s_tune_menu/rt_tune:AO rays` | `r_rt_ao_rays` | `client/refresh/metal/rm_rtaoscene.c:RM_RTAO_View` (each frame) | at once | no change |
| Tuning | water hits | `s_tune_menu/rt_tune:water hits` | `r_rt_water_hits` | `client/refresh/metal/rm_rtwaterscene.c:RM_RTW_View` (each frame) | at once | no change |
| Tuning | accumulate | `s_tune_menu/rt_tune:accumulate` | `r_rt_temporal` | `client/refresh/metal/rm_rtaoscene.c:RM_RTT_On`, `RM_RTT_ViewFor` (each frame) | at once | no change |
| Tuning | flat light | `s_tune_menu/rt_tune:flat light` | `r_rt_flatlight` | `client/refresh/metal/rm_gbufscene.c:RM_GB_Begin` (each frame) | at once | no change |
| Tuning | scaler | `s_tune_menu/rt_tune:scaler` | `r_metalfx` | `client/refresh/metal/rm_fxscene.c:RM_FX_Begin` (each frame, through `RM_FX_Read`) | at once | no change |
| Tuning | debug view | `s_tune_menu/rt_tune:debug view` | `r_rt_shadows_show`, `r_rt_sun_show`, `r_rt_ao_show`, `r_rt_water_show`, `r_rt_gbuffer_show` | `client/refresh/metal/rm_rtshadowscene.c:RM_RTS_View` and the other effects' views (each frame) | at once | no change |
| Tuning | presentation | `s_tune_menu/rt_tune:presentation` | `r_presentation`; a mode that does not apply is stepped over (TASK193) | `client/refresh/metal/rm_main.c:RI_Init` (on `vid_restart`) | on leaving the page (Metal) | no change |
| Tuning | HDR | `s_tune_menu/rt_tune:HDR` | `r_hdr` | `client/refresh/metal/rm_main.c:R_HdrFrame` (each frame) | at once | no change |
| Tuning | HDR peak | `s_tune_menu/rt_tune:HDR peak` | `r_hdr_peak` | `client/refresh/metal/rm_main.c:R_HdrFrame` (each frame) | at once | no change |
| Tuning | MetalFX scale | `s_tune_menu/rt_tune:MetalFX scale` | `r_metalfx_scale` | `client/refresh/metal/rm_fxscene.c:RM_FX_Begin` (each frame) | at once | no change |
| Tuning | (A/B flip) | `s_tune_menu/s_tune_ab` | `rt_ab` | `client/menu/rtpreset.c:RTAB_f` | at once | no change |
| Tuning | B: stock | `s_tune_menu/s_tune_stock` | `rt_ab stock` | `client/menu/rtpreset.c:RTAB_f` | at once | no change |
| Tuning | preset name | `s_tune_menu/s_tune_name` | (the name for the three below) | - | at once | no change |
| Tuning | save preset | `s_tune_menu/s_tune_save` | `rt_preset save <name>` | `client/menu/rtpreset.c:RTPreset_f` | at once | no change |
| Tuning | load preset | `s_tune_menu/s_tune_load` | `rt_preset load <name>` | `client/menu/rtpreset.c:RTPreset_f` | at once | no change |
| Tuning | preset as B | `s_tune_menu/s_tune_asb` | `rt_preset ab <name>` | `client/menu/rtpreset.c:RTPreset_f` | at once | no change |
| Optimizer | resolution | `s_opt_menu/opt_labels:resolution` | `optimize_rank` | `client/menu/optimize.c:Opt_Inputs` (at run) | at once (read at the next run) | no change |
| Optimizer | ray tracing | `s_opt_menu/opt_labels:ray tracing` | `optimize_rank` | `client/menu/optimize.c:Opt_Inputs` (at run) | at once (read at the next run) | no change |
| Optimizer | HDR | `s_opt_menu/opt_labels:HDR` | `optimize_rank` | `client/menu/optimize.c:Opt_Inputs` (at run) | at once (read at the next run) | no change |
| Optimizer | AI upscaling | `s_opt_menu/opt_labels:AI upscaling` | `optimize_rank` | `client/menu/optimize.c:Opt_Inputs` (at run) | at once (read at the next run) | no change |
| Optimizer | denoising | `s_opt_menu/opt_labels:denoising` | `optimize_rank` | `client/menu/optimize.c:Opt_Inputs` (at run) | at once (read at the next run) | no change |
| Optimizer | presentation | `s_opt_menu/opt_labels:presentation` | `optimize_rank` | `client/menu/optimize.c:Opt_Inputs` (at run) | at once (read at the next run) | no change |
| Optimizer | target | `s_opt_menu/s_opt_target` | `optimize_target` | `client/menu/optimize.c:Opt_Inputs` (at run) | at run | no change |
| Optimizer | preset name | `s_opt_menu/s_opt_name` | (the name for save and accept) | - | at once | no change |
| Optimizer | run | `s_opt_menu/s_opt_run` | `optimize_target`, then `optimize run <name>` (asked twice: `OptRun` arms, then sets the cvar, runs the command and closes the menu) | `client/menu/optimize.c:Optimize_f` (`Opt_Run`, which reads `optimize_target` in `Opt_Inputs`) | at once | no change |
| Optimizer | cancel | `s_opt_menu/s_opt_cancel` | `optimize cancel` | `client/menu/optimize.c:Optimize_f` | at once | no change |
| Optimizer | review | `s_opt_menu/s_opt_review` | opens Optimizer result | - | at once | no change |
| Optimizer | flip A and B | `s_opt_menu/s_opt_flip` | `rt_ab` | `client/menu/rtpreset.c:RTAB_f` | at once | no change |
| Optimizer | save result | `s_opt_menu/s_opt_save` | saves B as a preset | `client/menu/rtpreset.c:RTPreset_SaveSet` | at once | no change |
| Optimizer | accept | `s_opt_menu/s_opt_accept` | `rt_preset load <result>` | `client/menu/rtpreset.c:RTPreset_f` | at once | no change |
| Optimizer result | keep the result | `s_optres_menu/optres_labels:keep the result` | keeps B (`Optimize_Choose`) | `client/menu/optimize.c:Optimize_Choose` | at once | no change |
| Optimizer result | flip before / after | `s_optres_menu/optres_labels:flip before / after` | `rt_ab` | `client/menu/rtpreset.c:RTAB_f` | at once | no change |
| Optimizer result | cancel the run | `s_optres_menu/optres_labels:cancel the run` | `optimize cancel` | `client/menu/optimize.c:Optimize_f` | at once | no change |
| Optimizer result | go back | `s_optres_menu/optres_labels:go back` | closes the page | - | at once | no change |

## Key and button bindings

Each row binds a command to a key or a button: the menu calls `Key_SetBinding` (`client/cl_keyboard.c`) at once, and
`Key_Event` reads the binding at each key press. Every row: applied at once; should: no change.

| page | item label | key | cvar or command | read | applied today | should |
|---|---|---|---|---|---|---|
| Customize controls | attack | `s_keys_menu/bindnames:attack` | `+attack` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Customize controls | next weapon | `s_keys_menu/bindnames:next weapon` | `weapnext` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Customize controls | previous weapon | `s_keys_menu/bindnames:previous weapon` | `weapprev` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Customize controls | walk forward | `s_keys_menu/bindnames:walk forward` | `+forward` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Customize controls | backpedal | `s_keys_menu/bindnames:backpedal` | `+back` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Customize controls | turn left | `s_keys_menu/bindnames:turn left` | `+left` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Customize controls | turn right | `s_keys_menu/bindnames:turn right` | `+right` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Customize controls | run | `s_keys_menu/bindnames:run` | `+speed` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Customize controls | step left | `s_keys_menu/bindnames:step left` | `+moveleft` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Customize controls | step right | `s_keys_menu/bindnames:step right` | `+moveright` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Customize controls | sidestep | `s_keys_menu/bindnames:sidestep` | `+strafe` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Customize controls | look up | `s_keys_menu/bindnames:look up` | `+lookup` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Customize controls | look down | `s_keys_menu/bindnames:look down` | `+lookdown` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Customize controls | center view | `s_keys_menu/bindnames:center view` | `centerview` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Customize controls | mouse look | `s_keys_menu/bindnames:mouse look` | `+mlook` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Customize controls | keyboard look | `s_keys_menu/bindnames:keyboard look` | `+klook` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Customize controls | up / jump | `s_keys_menu/bindnames:up / jump` | `+moveup` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Customize controls | down / crouch | `s_keys_menu/bindnames:down / crouch` | `+movedown` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Customize controls | inventory | `s_keys_menu/bindnames:inventory` | `inven` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Customize controls | use item | `s_keys_menu/bindnames:use item` | `invuse` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Customize controls | drop item | `s_keys_menu/bindnames:drop item` | `invdrop` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Customize controls | prev item | `s_keys_menu/bindnames:prev item` | `invprev` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Customize controls | next item | `s_keys_menu/bindnames:next item` | `invnext` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Customize controls | help computer | `s_keys_menu/bindnames:help computer` | `cmd help` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Multiplayer controls | score | `s_multiplayer_keys_menu/multiplayer_key_bindnames:score` | `score` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Multiplayer controls | chat | `s_multiplayer_keys_menu/multiplayer_key_bindnames:chat` | `messagemode` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Multiplayer controls | team chat | `s_multiplayer_keys_menu/multiplayer_key_bindnames:team chat` | `messagemode2` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Multiplayer controls | wave 1 | `s_multiplayer_keys_menu/multiplayer_key_bindnames:wave 1` | `wave 1` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Multiplayer controls | wave 2 | `s_multiplayer_keys_menu/multiplayer_key_bindnames:wave 2` | `wave 2` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Multiplayer controls | wave 3 | `s_multiplayer_keys_menu/multiplayer_key_bindnames:wave 3` | `wave 3` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Multiplayer controls | wave 4 | `s_multiplayer_keys_menu/multiplayer_key_bindnames:wave 4` | `wave 4` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Gamepad buttons | attack | `s_controller_buttons_menu/controller_bindnames:attack` | `+attack` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Gamepad buttons | up / jump | `s_controller_buttons_menu/controller_bindnames:up / jump` | `+moveup` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Gamepad buttons | down / crouch | `s_controller_buttons_menu/controller_bindnames:down / crouch` | `+movedown` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Gamepad buttons | next weapon | `s_controller_buttons_menu/controller_bindnames:next weapon` | `weapnext` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Gamepad buttons | previous weapon | `s_controller_buttons_menu/controller_bindnames:previous weapon` | `weapprev` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Gamepad buttons | long range: quickswitch 1 | `s_controller_buttons_menu/controller_bindnames:long range: quickswitch 1` | `cycleweap weapon_plasmabeam weapon_boomer weapon_chaingun weapon_etf_rifle weapon_machinegun weapon_blaster` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Gamepad buttons | close range: quickswitch 2 | `s_controller_buttons_menu/controller_bindnames:close range: quickswitch 2` | `cycleweap weapon_supershotgun weapon_shotgun weapon_chainfist` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Gamepad buttons | explosives: quickswitch 3 | `s_controller_buttons_menu/controller_bindnames:explosives: quickswitch 3` | `cycleweap weapon_phalanx weapon_rocketlauncher weapon_proxlauncher weapon_grenadelauncher ammo_grenades` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Gamepad buttons | special: quickswitch 4 | `s_controller_buttons_menu/controller_bindnames:special: quickswitch 4` | `cycleweap weapon_bfg weapon_disintegrator weapon_railgun weapon_hyperblaster ammo_tesla ammo_trap` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Gamepad buttons | best safe weapon | `s_controller_buttons_menu/controller_bindnames:best safe weapon` | `prefweap weapon_railgun weapon_plasmabeam weapon_boomer weapon_hyperblaster weapon_chaingun weapon_supershotgun weapon_etf_rifle weapon_machinegun weapon_shotgun weapon_blaster` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Gamepad buttons | best unsafe weapon | `s_controller_buttons_menu/controller_bindnames:best unsafe weapon` | `prefweap weapon_bfg weapon_disintegrator weapon_phalanx weapon_railgun weapon_rocketlauncher weapon_plasmabeam weapon_boomer weapon_hyperblaster weapon_grenadelauncher weapon_chaingun weapon_proxlauncher ammo_grenades weapon_supershotgun` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Gamepad buttons | center view | `s_controller_buttons_menu/controller_bindnames:center view` | `centerview` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Gamepad buttons | inventory | `s_controller_buttons_menu/controller_bindnames:inventory` | `inven` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Gamepad buttons | use item | `s_controller_buttons_menu/controller_bindnames:use item` | `invuse` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Gamepad buttons | drop item | `s_controller_buttons_menu/controller_bindnames:drop item` | `invdrop` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Gamepad buttons | prev item | `s_controller_buttons_menu/controller_bindnames:prev item` | `invprev` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Gamepad buttons | next item | `s_controller_buttons_menu/controller_bindnames:next item` | `invnext` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Gamepad buttons | help computer | `s_controller_buttons_menu/controller_bindnames:help computer` | `cmd help` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Gamepad buttons | gyro off / on | `s_controller_buttons_menu/controller_bindnames:gyro off / on` | `+gyroaction` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Gamepad buttons | alt buttons modifier | `s_controller_buttons_menu/controller_bindnames:alt buttons modifier` | `+joyaltselector` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Gamepad alt buttons | next weapon | `s_controller_alt_buttons_menu/controller_alt_bindnames:next weapon` | `weapnext` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Gamepad alt buttons | previous weapon | `s_controller_alt_buttons_menu/controller_alt_bindnames:previous weapon` | `weapprev` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Gamepad alt buttons | long range: quickswitch 1 | `s_controller_alt_buttons_menu/controller_alt_bindnames:long range: quickswitch 1` | `cycleweap weapon_plasmabeam weapon_boomer weapon_chaingun weapon_etf_rifle weapon_machinegun weapon_blaster` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Gamepad alt buttons | close range: quickswitch 2 | `s_controller_alt_buttons_menu/controller_alt_bindnames:close range: quickswitch 2` | `cycleweap weapon_supershotgun weapon_shotgun weapon_chainfist` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Gamepad alt buttons | explosives: quickswitch 3 | `s_controller_alt_buttons_menu/controller_alt_bindnames:explosives: quickswitch 3` | `cycleweap weapon_phalanx weapon_rocketlauncher weapon_proxlauncher weapon_grenadelauncher ammo_grenades` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Gamepad alt buttons | special: quickswitch 4 | `s_controller_alt_buttons_menu/controller_alt_bindnames:special: quickswitch 4` | `cycleweap weapon_bfg weapon_disintegrator weapon_railgun weapon_hyperblaster ammo_tesla ammo_trap` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Gamepad alt buttons | best safe weapon | `s_controller_alt_buttons_menu/controller_alt_bindnames:best safe weapon` | `prefweap weapon_railgun weapon_plasmabeam weapon_boomer weapon_hyperblaster weapon_chaingun weapon_supershotgun weapon_etf_rifle weapon_machinegun weapon_shotgun weapon_blaster` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Gamepad alt buttons | best unsafe weapon | `s_controller_alt_buttons_menu/controller_alt_bindnames:best unsafe weapon` | `prefweap weapon_bfg weapon_disintegrator weapon_phalanx weapon_railgun weapon_rocketlauncher weapon_plasmabeam weapon_boomer weapon_hyperblaster weapon_grenadelauncher weapon_chaingun weapon_proxlauncher ammo_grenades weapon_supershotgun` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Gamepad alt buttons | center view | `s_controller_alt_buttons_menu/controller_alt_bindnames:center view` | `centerview` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Gamepad alt buttons | inventory | `s_controller_alt_buttons_menu/controller_alt_bindnames:inventory` | `inven` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Gamepad alt buttons | use item | `s_controller_alt_buttons_menu/controller_alt_bindnames:use item` | `invuse` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Gamepad alt buttons | drop item | `s_controller_alt_buttons_menu/controller_alt_bindnames:drop item` | `invdrop` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Gamepad alt buttons | prev item | `s_controller_alt_buttons_menu/controller_alt_bindnames:prev item` | `invprev` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Gamepad alt buttons | next item | `s_controller_alt_buttons_menu/controller_alt_bindnames:next item` | `invnext` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Gamepad alt buttons | use invulnerability | `s_controller_alt_buttons_menu/controller_alt_bindnames:use invulnerability` | `use invulnerability` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Gamepad alt buttons | use rebreather | `s_controller_alt_buttons_menu/controller_alt_bindnames:use rebreather` | `use rebreather` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Gamepad alt buttons | use environment suit | `s_controller_alt_buttons_menu/controller_alt_bindnames:use environment suit` | `use environment suit` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Gamepad alt buttons | use power shield | `s_controller_alt_buttons_menu/controller_alt_bindnames:use power shield` | `use power shield` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Gamepad alt buttons | use quad damage | `s_controller_alt_buttons_menu/controller_alt_bindnames:use quad damage` | `use quad damage` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Gamepad alt buttons | help computer | `s_controller_alt_buttons_menu/controller_alt_bindnames:help computer` | `cmd help` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
