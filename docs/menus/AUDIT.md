# Menu audit: each menu item, its setting, and when it applies

TASK335 (#1273), slice B. One row for each item that the menu code builds (`src/client/menu/menu.c` and
`src/client/menu/videomenu.c`, with the tables of `src/client/menu/vidrules.c`), as the code stood at the head of
slice A (79b89be6e); a slice that changes how an item applies updates its row (slice C: "touch controls"; slice D: the video, render options and tuning pages;
slice E: the question after "apply"; slice F: the graphics preset; slice G: the readers of the deathmatch flags; and of
TASK384's new order, [`STRUCTURE.md`](STRUCTURE.md), slice 1: shorter names, and the items that a platform
does not have; slice 2: Options, Mouse and keys, Touch controls, and three dots on each item that opens a page; TASK386,
slice 3: Gamepad, its buttons, Stick tuning and Gyro; TASK385, slice 4: what a graphics preset sets, and "go back to"; TASK387,
slice 6: Textures and models; TASK388, slice 5: "ray tracing...", its page and its amounts).
`tests/check-menu-audit.sh` compares the **key** column with the items in the code and fails, naming the item, on an
item without a row or a row without an item, on a setting with two rows (its list of exceptions gives the reason for each), and on a cvar of the "cvar or command" column whose entry in
`doc/040_cvarlist.md` does not say when the menu's change applies; its header says what it can and cannot see.
Slice B changed no menu behaviour: the "should" column is the card's goal, for the slices that follow.

The columns:

- **page**: the page as the player sees it, with the C name of its `menuframework_s` in the key.
- **item label**: the item's name; in brackets, the platforms that have it where not all four do (a Mac; an iPhone or
  iPad; an Apple TV; a Vision Pro). Elsewhere it is not there; `VidRules_PlatformHas` is the table, and
  `tests/menu/menuwalk.h` opens every page as each of the four. An item that the device or the renderer cannot do is there,
  greyed, with the reason as its help line. Where a slider or a list has a name with three dots, the name opens a page and
  the value is the setting.
- **key**: `<page>/<item>`, the item's C name; `<page>/<table>:<label>` for an item a loop builds from one entry of
  a table; `<page>/<expression>` for a loop that builds slots (saves, servers, addresses), one row for the loop.
- **cvar or command**: what the item writes or runs. A dash: it writes nothing (a heading, a page link).
- **read**: where the engine reads it, as `file:function` under `src/` (several readers: the one that decides when
  the change shows, then the others). "each frame" means the reader runs every frame or every input event and
  takes the new value there; "on `vid_restart`" means the renderer or the window reads it when it starts; "on
  change" means a `modified` flag or a callback picks it up at the next frame. "not traced": the reader was not
  found in this repository; nothing is guessed.
- **applied today**: "at once" (the item writes the cvar or runs the command when it is changed or chosen);
  "on leaving the page (Metal)" (the item writes the cvar at once; Metal reads it only as it
  starts, so the renderer restarts by itself, once, when the page is left; slice D; the graphics preset writes its cvars
  only then, slice F); "apply" (the video page's
  "apply" writes it, `ApplyChanges` in `videomenu.c`, and restarts the renderer; after another mode or
  fullscreen it asks whether to keep it, and without a yes the old one is back; slice E); "read at start" (the engine reads it once, when the app
  starts; no item is left that way after slice C); "at the next map" (a server or game rule read when a map starts).
- **should**: what the card asks for: "at once"; "restart by itself" (the renderer restarts on the choice or on
  leaving the page, keeps the game and returns to the page); "apply, old back unless confirmed" (a display mode); "no change" (already at once, or not a setting).

## Main, game and multiplayer pages

| page | item label | key | cvar or command | read | applied today | should |
|---|---|---|---|---|---|---|
| Main | (plaque picture) | `s_main/s_plaque` | - | - | not a setting | no change |
| Main | (logo picture) | `s_main/s_logo` | - | - | not a setting | no change |
| Main | game | `s_main/s_game` | opens Game | - | at once | no change |
| Main | multiplayer | `s_main/s_multiplayer` | opens Multiplayer | - | at once | no change |
| Main | options | `s_main/s_options` | opens Options | - | at once | no change |
| Main | video | `s_main/s_video` | opens Video | - | at once | no change |
| Main | quit (a Mac only) | `s_main/s_quit` | opens the quit page | - | at once | no change |
| Game | easy | `s_game_menu/s_easy_game_action` | `skill 0`, `deathmatch 0`, `coop 0`, then `loading ; killserver ; wait ; newgame` | `skill`: `game/g_ai.c:M_CheckAttack` and the game module's other readers; `newgame`: not traced | at once (a new game) | no change |
| Game | medium | `s_game_menu/s_medium_game_action` | `skill 1`, `deathmatch 0`, `coop 0`, then `loading ; killserver ; wait ; newgame` | `skill`: `game/g_ai.c:M_CheckAttack` and the game module's other readers; `newgame`: not traced | at once (a new game) | no change |
| Game | hard | `s_game_menu/s_hard_game_action` | `skill 2`, `deathmatch 0`, `coop 0`, then `loading ; killserver ; wait ; newgame` | `skill`: `game/g_ai.c:M_CheckAttack` and the game module's other readers; `newgame`: not traced | at once (a new game) | no change |
| Game | hard+ | `s_game_menu/s_hardp_game_action` | `skill 3`, `deathmatch 0`, `coop 0`, then `loading ; killserver ; wait ; newgame` | `skill`: `game/g_ai.c:M_CheckAttack` and the game module's other readers; `newgame`: not traced | at once (a new game) | no change |
| Game | (blank line) | `s_game_menu/s_blankline` | - | - | not a setting | no change |
| Game | load game... | `s_game_menu/s_load_game_action` | opens Load game | - | at once | no change |
| Game | save game... | `s_game_menu/s_save_game_action` | opens Save game | - | at once | no change |
| Game | credits... | `s_game_menu/s_credits_action` | opens the credits | - | at once | no change |
| Game | mods... | `s_game_menu/s_mods_action` | opens Mods | - | at once | no change |
| Load game | (quick save slot) | `s_loadgame_menu/s_loadgame_actions[0]` | `load quick`; `<damaged>` and greyed when `load` would refuse its `server.ssv` (FIX434) | `server/sv_cmd.c:SV_Loadgame_f` | at once | no change |
| Load game | (save slots) | `s_loadgame_menu/s_loadgame_actions[i + 1]` | `load save<n>`; `<damaged>` and greyed as the quick save slot (FIX434) | `server/sv_cmd.c:SV_Loadgame_f` | at once | no change |
| Save game | (quick save slot) | `s_savegame_menu/s_savegame_actions[0]` | - (refuses: `SaveGameCallback` shows a popup, the slot is reserved for quicksaves, and writes nothing) | - | not a setting | no change |
| Save game | (save slots) | `s_savegame_menu/s_savegame_actions[i + 1]` | `save save<n>`, over a `<damaged>` save too (FIX434); the autosave slot on the first page refuses as the quick save slot does | `server/sv_cmd.c:SV_Savegame_f` | at once | no change |
| Mods | mod | `s_mods_menu/s_mods_list` | (choice held for apply) | - | apply | no change |
| Mods | apply | `s_mods_menu/s_mods_apply_action` | `game <mod>` | `common/filesystem.c:FS_BuildGameSpecificSearchPath` | at once (the server stops, the demo loop starts) | no change |
| Multiplayer | join network server... | `s_multiplayer_menu/s_join_network_server_action` | opens Join server | - | at once | no change |
| Multiplayer | start network server... | `s_multiplayer_menu/s_start_network_server_action` | opens Start server | - | at once | no change |
| Multiplayer | player setup... | `s_multiplayer_menu/s_player_setup_action` | opens Player setup | - | at once | no change |
| Multiplayer | chat and wave keys... | `s_multiplayer_menu/s_customize_options_action` | opens Chat and wave keys | - | at once | no change |
| Join server | address book... (not on an Apple TV) | `s_joinserver_menu/s_joinserver_address_book_action` | opens Address book | - | at once | no change |
| Join server | connect to | `s_joinserver_menu/s_joinserver_server_title` | - | - | not a setting (heading) | no change |
| Join server | refresh server list | `s_joinserver_menu/s_joinserver_search_action` | `CL_PingServers_f` (the local network and the address book) | `client/cl_network.c:CL_PingServers_f` | at once | no change |
| Join server | (server slots) | `s_joinserver_menu/s_joinserver_server_actions[i]` | `connect <address>` | `client/cl_main.c:CL_Connect_f` | at once | no change |
| Address book | (address fields) (not on an Apple TV) | `s_addressbook_menu/f` | `adr0`, `adr1`, `adr2`, `adr3`, `adr4`, `adr5`, `adr6`, `adr7`, `adr8` | `client/cl_network.c:CL_PingServers_f` (refresh server list) | on leaving the page | no change |
| Start server | initial map | `s_startserver_menu/s_startmap_list` | (map for begin) | - | at begin | no change |
| Start server | capture limit | `s_startserver_menu/s_capturelimit_field` | `capturelimit` | not traced (the CTF game module is not in this repository) | at begin, read at the next map | no change |
| Start server | rules | `s_startserver_menu/s_rules_box` | `deathmatch`, `coop`, and `singleplayer` to 0, at begin | `server/sv_init.c:SV_InitGame` (latched), then the game module | at begin, read at the next map | no change |
| Start server | time limit | `s_startserver_menu/s_timelimit_field` | `timelimit` | `game/g_main.c:CheckDMRules` | at begin, each frame of the game | no change |
| Start server | frag limit | `s_startserver_menu/s_fraglimit_field` | `fraglimit` | `game/g_main.c:CheckDMRules` | at begin, each frame of the game | no change |
| Start server | max players | `s_startserver_menu/s_maxclients_field` | `maxclients` | `server/sv_init.c:SV_InitGame` | at begin, read at the next map | no change |
| Start server | hostname | `s_startserver_menu/s_hostname_field` | `hostname` | `server/sv_conless.c:SVC_Info` | at begin | no change |
| Start server | deathmatch flags... | `s_startserver_menu/s_startserver_dmoptions_action` | opens Deathmatch flags | - | at once | no change |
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
| Player setup | (handedness list) | `s_player_config_menu/s_player_handedness_box` | `hand` | `game/player/client.c:ClientUserinfoChanged`; the renderer's `R_DrawAliasModel` each frame | at once | no change |
| Player setup | connect speed | `s_player_config_menu/s_player_rate_title` | - | - | not a setting (heading) | no change |
| Player setup | (connect speed list) | `s_player_config_menu/s_player_rate_box` | `rate` | `server/sv_main.c:SV_UserinfoChanged` | at once | no change |
| Player setup | download options... | `s_player_config_menu/s_player_download_action` | opens Download options | - | at once | no change |
| Download options | allow downloading | `s_downloadoptions_menu/s_allow_download_box` | `allow_download` | `client/cl_download.c:CL_RequestNextDownload`; `server/sv_user.c:SV_BeginDownload_f` | at once | no change |
| Download options | maps | `s_downloadoptions_menu/s_allow_download_maps_box` | `allow_download_maps` | `client/cl_download.c:CL_RequestNextDownload` | at once | no change |
| Download options | players and skins | `s_downloadoptions_menu/s_allow_download_players_box` | `allow_download_players` | `client/cl_download.c:CL_RequestNextDownload` | at once | no change |
| Download options | models | `s_downloadoptions_menu/s_allow_download_models_box` | `allow_download_models` | `client/cl_download.c:CL_RequestNextDownload` | at once | no change |
| Download options | sounds | `s_downloadoptions_menu/s_allow_download_sounds_box` | `allow_download_sounds` | `client/cl_download.c:CL_RequestNextDownload` | at once | no change |

## Options and input pages

| page | item label | key | cvar or command | read | applied today | should |
|---|---|---|---|---|---|---|
| Options | effects volume | `s_options_menu/s_options_sfxvolume_slider` | `s_volume` | `client/sound/sdl.c:SDL_Update` (each frame) | at once | no change |
| Options | music volume | `s_options_menu/s_options_oggvolume_slider` | `ogg_volume` | `client/sound/ogg.c:OGG_Read` (each streamed block) | at once | no change |
| Options | music | `s_options_menu/s_options_music_box` | `ogg_enable`, `ogg_shuffle` ("off" keeps the player's own order, which stands next to it in the list) | `client/sound/ogg.c:OGG_Init` (the item calls it when the music comes on, or `OGG_Shutdown`), `OGG_Stream` (each frame), `OGG_PlayTrack` | at once | no change |
| Options | key bindings... | `s_options_menu/s_options_keys_action` | opens Key bindings; greyed with neither a keyboard nor a mouse, never on an Apple TV, whose remote sends keys | - | at once | no change |
| Options | mouse speed... | `s_options_menu/s_options_sensitivity_slider` | `sensitivity`; its name opens Mouse and keys, also where no mouse is there and the value is greyed | `client/input/sdl3.c:IN_Move` (each frame) | at once | no change |
| Options | gamepad... (slider) | `s_options_menu/s_options_joy_slider` | `joy_sensitivity`; its name opens Gamepad; both greyed with no gamepad (the touch sticks of an iPhone or iPad count as one) | `client/input/sdl3.c:IN_ApplyJoyPreset` (the item calls it), `IN_Update` | at once | no change |
| Options | gamepad... (list) | `s_options_menu/s_options_joy_box` | `joy_sensitivity` (in place of the slider when the player's own stick speeds match no preset, also while a server's preset is in force, or when those that a server named do not: "custom"; the second step puts the speeds of the player's number back) | `client/input/sdl3.c:IN_ApplyJoyPreset` | at once | no change |
| Options | touch controls... (iPhone, iPad) | `s_options_menu/s_options_touch_box` | `in_touch`; its name opens Touch controls | `client/input/sdl3.c:IN_TouchShown` (each frame and each touch event; off keeps the menu's buttons, slice C) | at once | no change |
| Options | crosshair | `s_options_menu/s_options_crosshair_box` | `crosshair` | `client/cl_screen.c:SCR_DrawCrosshair` (each frame), `SCR_TouchPics` | at once | no change |
| Options | crosshair color | `s_options_menu/s_options_crosshair_color_box` | `crosshair_color_r`, `crosshair_color_g`, `crosshair_color_b` | `client/cl_screen.c:SCR_DrawCrosshair` (each frame) | at once | no change |
| Options | reset to defaults | `s_options_menu/s_options_defaults_action` | the gamepad's default buttons (`KeyPreset_Apply`), then `exec default.cfg; exec yq2.cfg; bind_gamepad` as one text of three lines, at the second select; nothing of it where the command buffer has no room for all, and the row says so | not traced (the exec of a file) | at once | no change |
| Options | go to console | `s_options_menu/s_options_console_action` | opens the console | - | at once | no change |
| Mouse and keys | always run | `s_mousekeys_menu/s_mousekeys_run_box` | `cl_run` | `client/cl_input.c:CL_BaseMove` (each frame) | at once | no change |
| Mouse and keys | invert look | `s_mousekeys_menu/s_mousekeys_invert_box` | `m_pitch` | `client/input/sdl3.c:IN_Move` (each frame) | at once | no change |
| Mouse and keys | free look | `s_mousekeys_menu/s_mousekeys_freelook_box` | `freelook` | `client/input/sdl3.c:IN_Move` (each frame) | at once | no change |
| Mouse and keys | lookstrafe | `s_mousekeys_menu/s_mousekeys_lookstrafe_box` | `lookstrafe` | `client/input/sdl3.c:IN_Move` (each frame) | at once | no change |
| Mouse and keys | WASD and mouse, classic Quake II, gamepad's own | `s_mousekeys_menu/s_keypresets_actions[i]` | opens the confirm page with the layout's plan (`KeyPreset_Plan`); writes nothing | - | at once | no change |
| Mouse and keys | undo the layout | `s_mousekeys_menu/s_keypresets_undo_action` | `KeyPreset_Undo`: the bindings as before the apply | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Touch controls | touch size (iPhone, iPad) | `s_touch_menu/s_touch_scale_slider` | `in_touch_scale` | `client/input/sdl3.c:IN_TouchSync` (each touch event) | at once | no change |
| Touch controls | left-handed (iPhone, iPad) | `s_touch_menu/s_touch_swap_box` | `in_touch_swap` | `client/input/sdl3.c:IN_TouchSync` (each touch event) | at once | no change |
| Gamepad | invert look | `s_joy_menu/s_joy_invertpitch_box` | `joy_pitchspeed` (its sign) | `client/input/sdl3.c:IN_GamepadMove` (each frame) | at once | no change |
| Gamepad | stick layout | `s_joy_menu/s_joy_layout_box` | `joy_layout` | `client/input/sdl3.c:IN_GamepadMove` (each frame) | at once | no change |
| Gamepad | rumble | `s_joy_menu/s_joy_haptic_slider` | `joy_haptic_magnitude` | `client/input/sdl3.c:Haptic_Feedback`, `Controller_Rumble` (each effect) | at once | no change |
| Gamepad | buttons... | `s_joy_menu/s_joy_customize_buttons_action` | opens Buttons | - | at once | no change |
| Gamepad | stick tuning... | `s_joy_menu/s_joy_stickcfg_action` | opens Stick tuning | - | at once | no change |
| Gamepad | gyro... | `s_joy_menu/s_joy_gyro_action` | opens Gyro | - | at once | no change |
| Stick tuning | turn speed | `s_sticks_config_menu/s_joy_yawspeed_slider` | `joy_yawspeed` | `client/input/sdl3.c:IN_GamepadMove` (each frame) | at once | no change |
| Stick tuning | pitch speed | `s_sticks_config_menu/s_joy_pitchspeed_slider` | `joy_pitchspeed` | `client/input/sdl3.c:IN_GamepadMove` (each frame) | at once | no change |
| Stick tuning | extra turn speed | `s_sticks_config_menu/s_joy_extra_yawspeed_slider` | `joy_extra_yawspeed` | `client/input/sdl3.c:IN_GamepadMove` (each frame) | at once | no change |
| Stick tuning | extra pitch speed | `s_sticks_config_menu/s_joy_extra_pitchspeed_slider` | `joy_extra_pitchspeed` | `client/input/sdl3.c:IN_GamepadMove` (each frame) | at once | no change |
| Stick tuning | ramp time | `s_sticks_config_menu/s_joy_ramp_time_slider` | `joy_ramp_time` | `client/input/sdl3.c:IN_UpdateExtraSpeed` (each frame) | at once | no change |
| Stick tuning | left stick | `s_sticks_config_menu/s_stk_title_text[0]` | - | - | not a setting (heading) | no change |
| Stick tuning | expo (left) | `s_sticks_config_menu/s_stk_expo_slider[0]` | `joy_left_expo` | `client/input/sdl3.c:IN_GamepadMove` (each frame) | at once | no change |
| Stick tuning | snap to axis (left) | `s_sticks_config_menu/s_stk_deadzone_slider[0]` | `joy_left_snapaxis` | `client/input/sdl3.c:IN_GamepadMove` (each frame) | at once | no change |
| Stick tuning | deadzone (left) | `s_sticks_config_menu/s_stk_deadzone_slider[1]` | `joy_left_deadzone` | `client/input/sdl3.c:IN_GamepadMove` (each frame) | at once | no change |
| Stick tuning | right stick | `s_sticks_config_menu/s_stk_title_text[1]` | - | - | not a setting (heading) | no change |
| Stick tuning | expo (right) | `s_sticks_config_menu/s_stk_expo_slider[1]` | `joy_right_expo` | `client/input/sdl3.c:IN_GamepadMove` (each frame) | at once | no change |
| Stick tuning | snap to axis (right) | `s_sticks_config_menu/s_stk_deadzone_slider[2]` | `joy_right_snapaxis` | `client/input/sdl3.c:IN_GamepadMove` (each frame) | at once | no change |
| Stick tuning | deadzone (right) | `s_sticks_config_menu/s_stk_deadzone_slider[3]` | `joy_right_deadzone` | `client/input/sdl3.c:IN_GamepadMove` (each frame) | at once | no change |
| Stick tuning | both sticks | `s_sticks_config_menu/s_stk_title_text[2]` | - | - | not a setting (heading) | no change |
| Stick tuning | outer threshold | `s_sticks_config_menu/s_stk_threshold_slider` | `joy_outer_threshold` | `client/input/sdl3.c:IN_GamepadMove` (each frame) | at once | no change |
| Gyro | gyro mode | `s_gyro_menu/s_gyro_mode_box` | `gyro_mode` | `client/input/sdl3.c:IN_CheckGyroModified` (on change) | at once | no change |
| Gyro | gyro space | `s_gyro_menu/s_gyro_space_box` | `gyro_space` | `client/input/sdl3.c:IN_CheckGyroModified` (on change) | at once | no change |
| Gyro | local roll | `s_gyro_menu/s_gyro_local_roll_box` | `gyro_local_roll` | `client/input/sdl3.c:IN_CheckGyroModified` (on change) | at once | no change |
| Gyro | turn speed | `s_gyro_menu/s_gyro_yawsensitivity_slider` | `gyro_yawsensitivity` | `client/input/sdl3.c:IN_CheckGyroModified` (on change) | at once | no change |
| Gyro | pitch speed | `s_gyro_menu/s_gyro_pitchsensitivity_slider` | `gyro_pitchsensitivity` | `client/input/sdl3.c:IN_CheckGyroModified` (on change) | at once | no change |
| Gyro | tightening | `s_gyro_menu/s_gyro_tightening_slider` | `gyro_tightening` | `client/input/sdl3.c:IN_CheckGyroModified` (on change) | at once | no change |
| Gyro | smoothing | `s_gyro_menu/s_gyro_smoothing_slider` | `gyro_smoothing` | `client/input/sdl3.c:IN_CheckGyroModified` (on change) | at once | no change |
| Gyro | acceleration | `s_gyro_menu/s_gyro_acceleration_box` | `gyro_acceleration` | `client/input/sdl3.c:IN_CheckGyroModified` (on change) | at once | no change |
| Gyro | multiplier | `s_gyro_menu/s_gyro_accel_mult_slider` | `gyro_accel_multiplier` | `client/input/sdl3.c:IN_CheckGyroModified` (on change) | at once | no change |
| Gyro | lower threshold | `s_gyro_menu/s_gyro_accel_lower_thresh_slider` | `gyro_accel_lower_thresh` | `client/input/sdl3.c:IN_CheckGyroModified` (on change) | at once | no change |
| Gyro | upper threshold | `s_gyro_menu/s_gyro_accel_upper_thresh_slider` | `gyro_accel_upper_thresh` | `client/input/sdl3.c:IN_CheckGyroModified` (on change) | at once | no change |
| Gyro | place the gamepad on a flat, | `s_gyro_menu/s_calibrating_text[0]` | - | - | not a setting (text) | no change |
| Gyro | stable surface, then | `s_gyro_menu/s_calibrating_text[1]` | - | - | not a setting (text) | no change |
| Gyro | calibrate | `s_gyro_menu/s_calibrate_gyro` | `StartCalibration` (a popup while it runs) | `client/input/sdl3.c:StartCalibration` | at once | no change |
| Upscale confirm | start | `s_upscale_confirm_menu/s_upscale_start_action` | `upscale_textures <factor> <backend> [force]` | `CL_UpscaleTextures_f` (registered in `client/cl_main.c`) | at once | no change |
| Upscale confirm | back | `s_upscale_confirm_menu/s_upscale_back_action` | - | - | at once | no change |
| Key layout | earlier | `s_keypreset_confirm_menu/s_keypreset_earlier_action` | - (scrolls the list) | - | not a setting | no change |
| Key layout | later | `s_keypreset_confirm_menu/s_keypreset_later_action` | - (scrolls the list) | - | not a setting | no change |
| Key layout | apply | `s_keypreset_confirm_menu/s_keypreset_apply_action` | `KeyPreset_Apply`: the listed bindings, after planning again | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Key layout | back | `s_keypreset_confirm_menu/s_keypreset_back_action` | - | - | at once | no change |
| Upscale progress | cancel | `s_upscale_progress_menu/s_upscale_cancel_action` | `CL_UpscaleCancel_f` | `CL_UpscaleCancel_f` (client) | at once | no change |

## Video pages

`VidRules_Applies` (`vidrules.c`) decides for each cvar and renderer whether a change applies at once, on leaving
the page or on "apply"; the test `vidapply_the_documents_say_the_rule` compares the "applied today" cells with it.
An "apply" with none of them changed restarts nothing, except for a preset whose restart values the renderer does not
run, or one chosen after an `r_mode` typed in the console (FIX444). It also makes the values of the preset in force that
a server wrote again the player's; where there is no "apply", leaving the video page does, and restarts nothing (TASK384).
A preset written as the page is left restarts the
renderer, too, only when it changes one of them, or when one was written since the renderer started. The `gl1_` names are Metal's, kept from a renderer that was removed (`VidRules_Cvar`).

| page | item label | key | cvar or command | read | applied today | should |
|---|---|---|---|---|---|---|
| Video | graphics preset | `s_video_menu/s_gfx_list` | the look that fits the preset's frame rate: `r_presentation`, `r_metalfx`, `r_metalfx_scale`, `r_rt_denoiser`, `r_anisotropic`, `r_md5`, `r_retexturing`, `r_hdr`, `r_rt_shadows`, `r_rt_sun`, `r_rt_ao`, `r_rt_water`, `r_rt_gunshadow` (TASK354, TASK374, TASK385; the scaler as this GPU runs it, FIX439; `vid_preset_saved` first), also as a page is opened from Video | `client/refresh/metal/rm_main.c:RI_Init` (on `vid_restart`, for the presentation, `r_md5` and `r_retexturing`); the others as their own items | on leaving the page (Metal) | no change |
| Video | go back to | `s_video_menu/s_gfx_restore` | the preset that was changed by hand: the graphics preset's cvars; else "my own settings": the values in `vid_preset_saved` (the table's cvars only), then `vid_preset_saved` emptied, then `vid_restart` when needed | as the graphics preset | at once | no change |
| Video | measure speed | `s_video_menu/s_gfx_speed` | `optimize speed` (asked twice); its end opens the page again, with the cursor on the row, with a speed in `vid_gpu_speed` or none (TASK374) | `client/menu/optimize.c:Optimize_f`, `client/menu/videomenu.c:GfxMeasured` | at once | no change |
| Video | ray tracing... | `s_video_menu/s_rt_list` | `r_presentation` and the five switches `r_rt_shadows`, `r_rt_sun`, `r_rt_ao`, `r_rt_water`, `r_rt_gunshadow`: "off" and "effects" write all six, "some effects" the player's own mix again, once they had one, "all light" `r_presentation` and the switches as they were before the row wrote them; Retro is shown and not chosen; opens Ray tracing | the switches: as the rows of Ray tracing; `client/refresh/metal/rm_main.c:RI_Init` (on `vid_restart`) | on leaving the page (Metal) | no change |
| Video | HDR... (not on an Apple TV or a Vision Pro) | `s_video_menu/s_hdr_list` | `r_hdr`; its name opens HDR | `client/refresh/metal/rm_main.c:R_HdrFrame` (each frame) | at once | no change |
| Video | MetalFX... | `s_video_menu/s_mfx_list` | `r_metalfx`: "on" writes the best scaler of this GPU, "off" 0; its name opens MetalFX | `client/refresh/metal/rm_fxscene.c:RM_FX_Begin` (each frame, through `RM_FX_Read`) | at once | no change |
| Video | fine textures... | `s_video_menu/s_tex_switch` | `r_retexturing`; its name opens Textures and models | `client/refresh/metal/rm_image.c:R_FindImage` (as a texture loads) | on leaving the page (another renderer, Metal) | no change |
| Video | brightness | `s_video_menu/s_brightness_slider` | `vid_gamma` | `client/refresh/metal/rm_main.c:RI_BeginFrame` (on `vid_restart`, through `R_InitImages`) | on leaving the page (Metal); at once (another renderer) | no change |
| Video | field of view | `s_video_menu/s_fov_slider` | `fov` | `game/player/client.c:ClientUserinfoChanged` (userinfo, sent by `client/cl_input.c:CL_SendCmd`) | at once | no change |
| Video | interface size | `s_video_menu/s_uiscale_list` | `r_hudscale`, `r_consolescale`, `r_menuscale`, `crosshair_scale` | `client/cl_screen.c:SCR_GetHUDScale`, `SCR_GetConsoleScale`, `SCR_GetMenuScale` (each frame) | at once | no change |
| Video | resolution (a Mac only) | `s_video_menu/s_mode_list` | `r_mode` | `client/refresh/metal/rm_main.c:R_SetMode` on `vid_restart` | apply | no change |
| Video | fullscreen (a Mac only) | `s_video_menu/s_fs_box` | `vid_fullscreen` | `client/vid/vid.c:VID_CheckChanges` (on change: `vid_restart`) | apply | no change |
| Video | apply (a Mac only) | `s_video_menu/s_apply_action` | `ApplyChanges` (the mode and fullscreen, where the player changed them), then a restart and the question; the preset as by any way out; grey where nothing waits | `client/vid/vid.c:VID_Restart_f` | at once | no change |
| Video | vertical sync (a Mac only) | `s_video_menu/s_vsync_list` | `r_vsync` | `client/refresh/metal/rm_main.c:RI_BeginFrame` (on change) | at once | no change |
| Video | advanced... | `s_video_menu/s_adv_action` | opens Video: advanced | - | at once | no change |
| Video question | no, go back (a Mac only) | `s_ask_menu/s_ask_no` | the `vid_renderer`, `r_mode` and `vid_fullscreen` that ran before, then a restart; closing the page or 15 s without an answer do the same | `client/vid/vid.c:VID_Restart_f` | at once | no change |
| Video question | yes, keep it (a Mac only) | `s_ask_menu/s_ask_yes` | - (what "apply" wrote stays, and is saved from now on) | - | at once | no change |
| HDR (not on an Apple TV or a Vision Pro) | HDR peak | `s_hdr_menu/s_hdr_peak_slider` | `r_hdr_peak` | `client/refresh/metal/rm_main.c:R_HdrFrame` (each frame) | at once | no change |
| HDR (not on an Apple TV or a Vision Pro) | color space | `s_hdr_menu/s_colorspace_list` | `metal_colorspace` | `client/refresh/metal/rm_main.c:RI_BeginFrame` (on change) | at once | no change |
| MetalFX | scaler | `s_mfx_menu/s_mfx_scaler_list` | `r_metalfx` | `client/refresh/metal/rm_fxscene.c:RM_FX_Begin` (each frame, through `RM_FX_Read`) | at once | no change |
| MetalFX | 3D resolution | `s_mfx_menu/s_mfx_scale_list` | `r_metalfx_scale` | `client/refresh/metal/rm_fxscene.c:RM_FX_Begin` (each frame) | at once | no change |
| MetalFX | drawn at ..., shown at ... | `s_mfx_menu/s_size_line` | - | `client/menu/videomenu.c:SizeLine` (each frame: `metal_view_size` with Metal, else the client's view) | not a setting (a line to read) | no change |
| MetalFX | fit 3D resolution | `s_mfx_menu/s_gfx_fit` | `optimize_rank resolution`, then `optimize run fitted` (asked twice, as the optimizer's run) | `client/menu/optimize.c:Optimize_f`; its result screen keeps the scale or not | at once | no change |
| Video: advanced | performance info | `s_adv_menu/s_perf_list` | `cl_showfps`, `metal_hud` | `client/cl_screen.c:SCR_Framecounter` (each frame); `client/refresh/metal/rm_main.c:RI_BeginFrame` (on change) | at once | no change |
| Video: advanced | color intensity | `s_adv_menu/s_intensity_slider` | `gl1_intensity` (Metal) | `client/refresh/metal/rm_image.c:R_InitImages` (on `vid_restart`) | on leaving the page (Metal) | no change |
| Video: advanced | overbrights | `s_adv_menu/s_overbrightbits_slider` | `gl1_overbrightbits` (Metal) | `client/refresh/metal/rm_main.c:RI_BeginFrame` (on change) | at once | no change |
| Video: advanced | minimum light | `s_adv_menu/s_minlight_slider` | `gl1_minlight` (Metal) | `client/refresh/metal/rm_light.c:R_InitLight` (on `vid_restart`) | on leaving the page (Metal) | no change |
| Video: advanced | color light | `s_adv_menu/s_colorlight_list` | `gl3_colorlight` (Metal) | `client/refresh/metal/rm_main.c:RI_BeginFrame` (on change) | at once | no change |
| Video: advanced (an Apple TV or a Vision Pro) | color space | `s_adv_menu/s_colorspace_list` | `metal_colorspace` | `client/refresh/metal/rm_main.c:RI_BeginFrame` (on change) | at once | no change |
| Textures and models | fine models | `s_tex_menu/s_tex_models_list` | `r_md5` | `client/refresh/metal/rm_md5.c:RM_MD5_Load` (as a model loads) | on leaving the page (Metal) | no change |
| Textures and models | texture filter | `s_tex_menu/s_filter_list` | `gl_texturemode` (Metal) | `client/refresh/metal/rm_main.c:RI_BeginFrame` (on change) | at once | no change |
| Textures and models | anisotropy | `s_tex_menu/s_af_list` | `r_anisotropic` | `client/refresh/metal/rm_main.c:RI_BeginFrame` (on change) | at once | no change |
| Textures and models | copy size | `s_tex_menu/s_upscale_factor_list` | (the factor of `upscale_textures`) | - | at start of the run | no change |
| Textures and models | write again | `s_tex_menu/s_upscale_force_box` | (the `force` of `upscale_textures`) | - | at start of the run | no change |
| Textures and models | scale2x | `s_tex_menu/s_upscale_scale2x_action` | opens the confirm page (scale2x) | - | at once | no change |
| Textures and models | MetalFX spatial (a Mac only) | `s_tex_menu/s_upscale_metalfx_action` | opens the confirm page (MetalFX) | - | at once | no change |
| Textures and models | VideoToolbox ML (a Mac only) | `s_tex_menu/s_upscale_vt_action` | opens the confirm page (VideoToolbox) | - | at once | no change |
| Textures and models | re-release pak0 | `s_tex_menu/s_tex_pak` | (the path for import) | - | at once | no change |
| Textures and models | import models | `s_tex_menu/s_tex_import` | `import_md5 "<path>"` | `client/cl_md5import.c:CL_MD5Import_f` | at once | no change |

## Ray tracing, tuning and optimizer pages (Metal)

| page | item label | key | cvar or command | read | applied today | should |
|---|---|---|---|---|---|---|
| Ray tracing | shadows | `s_rt_menu/rt_controls:shadows` | `r_rt_shadows` | `client/refresh/metal/rm_rtshadowscene.c:RM_RTS_Frame` (each frame) | at once | no change |
| Ray tracing | sun | `s_rt_menu/rt_controls:sun` | `r_rt_sun` | `client/refresh/metal/rm_rtsunscene.c:RM_RTSun_Frame` (each frame) | at once | no change |
| Ray tracing | ambient occlusion | `s_rt_menu/rt_controls:ambient occlusion` | `r_rt_ao` | `client/refresh/metal/rm_rtaoscene.c:RM_RTAO_Frame` (each frame) | at once | no change |
| Ray tracing | water reflections | `s_rt_menu/rt_controls:water reflections` | `r_rt_water` | `client/refresh/metal/rm_rtwaterscene.c:RM_RTW_Frame` (each frame) | at once | no change |
| Ray tracing | gun shadow | `s_rt_menu/rt_controls:gun shadow` | `r_rt_gunshadow` | `client/refresh/metal/rm_rtscene.c:RM_RT_Frame` (each frame) | at once | no change |
| Ray tracing | denoiser | `s_rt_menu/s_denoiser_list` | `r_rt_denoiser` | `client/refresh/metal/rm_fxscene.c:RM_FX_Denoiser` (each frame) | at once | no change |
| Ray tracing | AO rays | `s_rt_menu/rt_tune:AO rays` | `r_rt_ao_rays` | `client/refresh/metal/rm_rtaoscene.c:RM_RTAO_View` (each frame) | at once | no change |
| Ray tracing | AO size | `s_rt_menu/rt_controls:AO size` | `r_rt_ao_scale` | `client/refresh/metal/rm_rtaoscene.c:RM_RTAO_View` (each frame) | at once | no change |
| Ray tracing | reflection source | `s_rt_menu/rt_tune:reflection source` | `r_rt_water_hits` | `client/refresh/metal/rm_rtwaterscene.c:RM_RTW_View` (each frame) | at once | no change |
| Ray tracing | accumulate | `s_rt_menu/rt_tune:accumulate` | `r_rt_temporal` | `client/refresh/metal/rm_rtaoscene.c:RM_RTT_On`, `RM_RTT_ViewFor` (each frame) | at once | no change |
| Ray tracing | amounts... | `s_rt_menu/s_rt_amounts_action` | opens Ray tracing: amounts | - | at once | no change |
| Ray tracing | tuning... | `s_rt_menu/s_rt_tune_action` | opens Tuning | - | at once | no change |
| Ray tracing | optimizer... | `s_rt_menu/s_rt_opt_action` | opens Optimizer | - | at once | no change |
| Ray tracing | reset ray tracing | `s_rt_menu/s_rt_defaults_action` | the cvar of every row of Ray tracing and of its amounts to its default; asks first | as each row | at once | no change |
| Ray tracing: amounts | sun height | `s_amounts_menu/rt_tune:sun height` | `r_rt_sun_angles` (first number) | `client/refresh/metal/rm_rtsunscene.c:RM_RTSun_AnglesOf` (each frame) | at once | no change |
| Ray tracing: amounts | sun direction | `s_amounts_menu/rt_tune:sun direction` | `r_rt_sun_angles` (second number) | `client/refresh/metal/rm_rtsunscene.c:RM_RTSun_AnglesOf` (each frame) | at once | no change |
| Ray tracing: amounts | sun floor | `s_amounts_menu/rt_controls:sun floor` | `r_rt_sunfloor` | `client/refresh/metal/rm_rtsunscene.c:RM_RTSun_View` (each frame) | at once | no change |
| Ray tracing: amounts | sun scale | `s_amounts_menu/rt_controls:sun scale` | `r_rt_sunscale` | `client/refresh/metal/rm_rtsunscene.c:RM_RTSun_View` (each frame) | at once | no change |
| Ray tracing: amounts | AO range | `s_amounts_menu/rt_controls:AO range` | `r_rt_ao_range` | `client/refresh/metal/rm_rtaoscene.c:RM_RTAO_View` (each frame) | at once | no change |
| Ray tracing: amounts | AO minimum | `s_amounts_menu/rt_controls:AO minimum` | `r_rt_ao_min` | `client/refresh/metal/rm_rtaoscene.c:RM_RTAO_View` (each frame) | at once | no change |
| Ray tracing: amounts | reflection amount | `s_amounts_menu/rt_controls:reflection amount` | `r_rt_water_reflect` | `client/refresh/metal/rm_rtwaterscene.c:RM_RTW_View` (each frame) | at once | no change |
| Ray tracing: amounts | water ripple | `s_amounts_menu/rt_controls:water ripple` | `r_rt_water_normal` | `client/refresh/metal/rm_rtwaterscene.c:RM_RTW_View` (each frame) | at once | no change |
| Tuning | flat light | `s_tune_menu/rt_tune:flat light` | `r_rt_flatlight` | `client/refresh/metal/rm_gbufscene.c:RM_GB_Begin` (each frame) | at once | no change |
| Tuning | debug view | `s_tune_menu/rt_tune:debug view` | `r_rt_shadows_show`, `r_rt_sun_show`, `r_rt_ao_show`, `r_rt_water_show`, `r_rt_gbuffer_show` | `client/refresh/metal/rm_rtshadowscene.c:RM_RTS_View` and the other effects' views (each frame) | at once | no change |
| Tuning | (A/B flip) | `s_tune_menu/s_tune_ab` | `rt_ab` | `client/menu/rtpreset.c:RTAB_f` | at once | no change |
| Tuning | B: stock | `s_tune_menu/s_tune_stock` | `rt_ab stock` | `client/menu/rtpreset.c:RTAB_f` | at once | no change |
| Tuning | preset name | `s_tune_menu/s_tune_name` | (the name for the three below) | - | at once | no change |
| Tuning | save preset | `s_tune_menu/s_tune_save` | `rt_preset save <name>` | `client/menu/rtpreset.c:RTPreset_f` | at once | no change |
| Tuning | load preset | `s_tune_menu/s_tune_load` | `rt_preset load <name>` | `client/menu/rtpreset.c:RTPreset_f` | at once | no change |
| Tuning | preset as B | `s_tune_menu/s_tune_asb` | `rt_preset ab <name>` | `client/menu/rtpreset.c:RTPreset_f` | at once | no change |
| Optimizer | resolution | `s_opt_menu/opt_labels:resolution` | `optimize_rank` | `client/menu/optimize.c:Opt_Inputs` (at run) | at once (read at the next run) | no change |
| Optimizer | ray tracing | `s_opt_menu/opt_labels:ray tracing` | `optimize_rank` | `client/menu/optimize.c:Opt_Inputs` (at run) | at once (read at the next run) | no change |
| Optimizer | HDR (not on an Apple TV or a Vision Pro) | `s_opt_menu/opt_labels:HDR` | `optimize_rank` | `client/menu/optimize.c:Opt_Inputs` (at run) | at once (read at the next run) | no change |
| Optimizer | AI upscaling | `s_opt_menu/opt_labels:AI upscaling` | `optimize_rank` | `client/menu/optimize.c:Opt_Inputs` (at run) | at once (read at the next run) | no change |
| Optimizer | denoising (not on a Vision Pro) | `s_opt_menu/opt_labels:denoising` | `optimize_rank` | `client/menu/optimize.c:Opt_Inputs` (at run) | at once (read at the next run) | no change |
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
| Key bindings | attack | `s_keys_menu/bindnames:attack` | `+attack` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Key bindings | next weapon | `s_keys_menu/bindnames:next weapon` | `weapnext` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Key bindings | previous weapon | `s_keys_menu/bindnames:previous weapon` | `weapprev` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Key bindings | walk forward | `s_keys_menu/bindnames:walk forward` | `+forward` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Key bindings | backpedal | `s_keys_menu/bindnames:backpedal` | `+back` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Key bindings | turn left | `s_keys_menu/bindnames:turn left` | `+left` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Key bindings | turn right | `s_keys_menu/bindnames:turn right` | `+right` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Key bindings | run | `s_keys_menu/bindnames:run` | `+speed` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Key bindings | step left | `s_keys_menu/bindnames:step left` | `+moveleft` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Key bindings | step right | `s_keys_menu/bindnames:step right` | `+moveright` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Key bindings | sidestep | `s_keys_menu/bindnames:sidestep` | `+strafe` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Key bindings | look up | `s_keys_menu/bindnames:look up` | `+lookup` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Key bindings | look down | `s_keys_menu/bindnames:look down` | `+lookdown` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Key bindings | center view | `s_keys_menu/bindnames:center view` | `centerview` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Key bindings | mouse look | `s_keys_menu/bindnames:mouse look` | `+mlook` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Key bindings | keyboard look | `s_keys_menu/bindnames:keyboard look` | `+klook` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Key bindings | up / jump | `s_keys_menu/bindnames:up / jump` | `+moveup` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Key bindings | down / crouch | `s_keys_menu/bindnames:down / crouch` | `+movedown` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Key bindings | inventory | `s_keys_menu/bindnames:inventory` | `inven` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Key bindings | use item | `s_keys_menu/bindnames:use item` | `invuse` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Key bindings | drop item | `s_keys_menu/bindnames:drop item` | `invdrop` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Key bindings | prev item | `s_keys_menu/bindnames:prev item` | `invprev` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Key bindings | next item | `s_keys_menu/bindnames:next item` | `invnext` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Key bindings | help computer | `s_keys_menu/bindnames:help computer` | `cmd help` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Chat and wave keys | score | `s_multiplayer_keys_menu/multiplayer_key_bindnames:score` | `score` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Chat and wave keys | chat | `s_multiplayer_keys_menu/multiplayer_key_bindnames:chat` | `messagemode` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Chat and wave keys | team chat | `s_multiplayer_keys_menu/multiplayer_key_bindnames:team chat` | `messagemode2` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Chat and wave keys | wave 1 | `s_multiplayer_keys_menu/multiplayer_key_bindnames:wave 1` | `wave 1` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Chat and wave keys | wave 2 | `s_multiplayer_keys_menu/multiplayer_key_bindnames:wave 2` | `wave 2` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Chat and wave keys | wave 3 | `s_multiplayer_keys_menu/multiplayer_key_bindnames:wave 3` | `wave 3` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Chat and wave keys | wave 4 | `s_multiplayer_keys_menu/multiplayer_key_bindnames:wave 4` | `wave 4` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Buttons | showing | `s_controller_buttons_menu/s_controller_set_box` | - (which of the two sets the rows are) | - | not a setting | no change |
| Buttons, main set | attack | `s_controller_buttons_menu/controller_bindnames:attack` | `+attack` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Buttons, main set | up / jump | `s_controller_buttons_menu/controller_bindnames:up / jump` | `+moveup` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Buttons, main set | down / crouch | `s_controller_buttons_menu/controller_bindnames:down / crouch` | `+movedown` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Buttons, main set | next weapon | `s_controller_buttons_menu/controller_bindnames:next weapon` | `weapnext` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Buttons, main set | previous weapon | `s_controller_buttons_menu/controller_bindnames:previous weapon` | `weapprev` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Buttons, main set | long range weapon | `s_controller_buttons_menu/controller_bindnames:long range weapon` | `cycleweap weapon_plasmabeam weapon_boomer weapon_chaingun weapon_etf_rifle weapon_machinegun weapon_blaster` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Buttons, main set | close range weapon | `s_controller_buttons_menu/controller_bindnames:close range weapon` | `cycleweap weapon_supershotgun weapon_shotgun weapon_chainfist` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Buttons, main set | explosive weapon | `s_controller_buttons_menu/controller_bindnames:explosive weapon` | `cycleweap weapon_phalanx weapon_rocketlauncher weapon_proxlauncher weapon_grenadelauncher ammo_grenades` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Buttons, main set | special weapon | `s_controller_buttons_menu/controller_bindnames:special weapon` | `cycleweap weapon_bfg weapon_disintegrator weapon_railgun weapon_hyperblaster ammo_tesla ammo_trap` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Buttons, main set | best safe weapon | `s_controller_buttons_menu/controller_bindnames:best safe weapon` | `prefweap weapon_railgun weapon_plasmabeam weapon_boomer weapon_hyperblaster weapon_chaingun weapon_supershotgun weapon_etf_rifle weapon_machinegun weapon_shotgun weapon_blaster` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Buttons, main set | best unsafe weapon | `s_controller_buttons_menu/controller_bindnames:best unsafe weapon` | `prefweap weapon_bfg weapon_disintegrator weapon_phalanx weapon_railgun weapon_rocketlauncher weapon_plasmabeam weapon_boomer weapon_hyperblaster weapon_grenadelauncher weapon_chaingun weapon_proxlauncher ammo_grenades weapon_supershotgun` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Buttons, main set | center view | `s_controller_buttons_menu/controller_bindnames:center view` | `centerview` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Buttons, main set | inventory | `s_controller_buttons_menu/controller_bindnames:inventory` | `inven` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Buttons, main set | use item | `s_controller_buttons_menu/controller_bindnames:use item` | `invuse` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Buttons, main set | drop item | `s_controller_buttons_menu/controller_bindnames:drop item` | `invdrop` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Buttons, main set | prev item | `s_controller_buttons_menu/controller_bindnames:prev item` | `invprev` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Buttons, main set | next item | `s_controller_buttons_menu/controller_bindnames:next item` | `invnext` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Buttons, main set | help computer | `s_controller_buttons_menu/controller_bindnames:help computer` | `cmd help` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Buttons, main set | gyro off / on | `s_controller_buttons_menu/controller_bindnames:gyro off / on` | `+gyroaction` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Buttons, main set | hold for alt set | `s_controller_buttons_menu/controller_bindnames:hold for alt set` | `+joyaltselector` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Buttons, alt set | next weapon | `s_controller_buttons_menu/controller_alt_bindnames:next weapon` | `weapnext` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Buttons, alt set | previous weapon | `s_controller_buttons_menu/controller_alt_bindnames:previous weapon` | `weapprev` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Buttons, alt set | long range weapon | `s_controller_buttons_menu/controller_alt_bindnames:long range weapon` | `cycleweap weapon_plasmabeam weapon_boomer weapon_chaingun weapon_etf_rifle weapon_machinegun weapon_blaster` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Buttons, alt set | close range weapon | `s_controller_buttons_menu/controller_alt_bindnames:close range weapon` | `cycleweap weapon_supershotgun weapon_shotgun weapon_chainfist` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Buttons, alt set | explosive weapon | `s_controller_buttons_menu/controller_alt_bindnames:explosive weapon` | `cycleweap weapon_phalanx weapon_rocketlauncher weapon_proxlauncher weapon_grenadelauncher ammo_grenades` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Buttons, alt set | special weapon | `s_controller_buttons_menu/controller_alt_bindnames:special weapon` | `cycleweap weapon_bfg weapon_disintegrator weapon_railgun weapon_hyperblaster ammo_tesla ammo_trap` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Buttons, alt set | best safe weapon | `s_controller_buttons_menu/controller_alt_bindnames:best safe weapon` | `prefweap weapon_railgun weapon_plasmabeam weapon_boomer weapon_hyperblaster weapon_chaingun weapon_supershotgun weapon_etf_rifle weapon_machinegun weapon_shotgun weapon_blaster` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Buttons, alt set | best unsafe weapon | `s_controller_buttons_menu/controller_alt_bindnames:best unsafe weapon` | `prefweap weapon_bfg weapon_disintegrator weapon_phalanx weapon_railgun weapon_rocketlauncher weapon_plasmabeam weapon_boomer weapon_hyperblaster weapon_grenadelauncher weapon_chaingun weapon_proxlauncher ammo_grenades weapon_supershotgun` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Buttons, alt set | center view | `s_controller_buttons_menu/controller_alt_bindnames:center view` | `centerview` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Buttons, alt set | inventory | `s_controller_buttons_menu/controller_alt_bindnames:inventory` | `inven` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Buttons, alt set | use item | `s_controller_buttons_menu/controller_alt_bindnames:use item` | `invuse` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Buttons, alt set | drop item | `s_controller_buttons_menu/controller_alt_bindnames:drop item` | `invdrop` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Buttons, alt set | prev item | `s_controller_buttons_menu/controller_alt_bindnames:prev item` | `invprev` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Buttons, alt set | next item | `s_controller_buttons_menu/controller_alt_bindnames:next item` | `invnext` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Buttons, alt set | invulnerability | `s_controller_buttons_menu/controller_alt_bindnames:invulnerability` | `use invulnerability` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Buttons, alt set | rebreather | `s_controller_buttons_menu/controller_alt_bindnames:rebreather` | `use rebreather` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Buttons, alt set | environment suit | `s_controller_buttons_menu/controller_alt_bindnames:environment suit` | `use environment suit` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Buttons, alt set | power shield | `s_controller_buttons_menu/controller_alt_bindnames:power shield` | `use power shield` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Buttons, alt set | quad damage | `s_controller_buttons_menu/controller_alt_bindnames:quad damage` | `use quad damage` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |
| Buttons, alt set | help computer | `s_controller_buttons_menu/controller_alt_bindnames:help computer` | `cmd help` | `client/cl_keyboard.c:Key_Event` (each key press) | at once | no change |

## Every setting that the pages could change before slice 5

No setting is lost: each of these is still in the "cvar or command" column of a row above, or `tests/check-menu-audit.sh` fails.
A slice that takes one away, as the plan has it, takes it off this list. The nine `adr` are the address book's.

```text
adr0 adr1 adr2 adr3 adr4 adr5 adr6 adr7 adr8 allow_download allow_download_maps allow_download_models
allow_download_players allow_download_sounds capturelimit cl_run cl_showfps coop crosshair crosshair_color_b
crosshair_color_g crosshair_color_r crosshair_scale deathmatch dmflags fov fraglimit freelook game gl_texturemode
gl1_intensity gl1_minlight gl1_overbrightbits gl3_colorlight gyro_accel_lower_thresh gyro_accel_multiplier
gyro_accel_upper_thresh gyro_acceleration gyro_local_roll gyro_mode gyro_pitchsensitivity gyro_smoothing gyro_space
gyro_tightening gyro_yawsensitivity hand hostname in_touch in_touch_scale in_touch_swap joy_extra_pitchspeed
joy_extra_yawspeed joy_haptic_magnitude joy_layout joy_left_deadzone joy_left_expo joy_left_snapaxis
joy_outer_threshold joy_pitchspeed joy_ramp_time joy_right_deadzone joy_right_expo joy_right_snapaxis
joy_sensitivity joy_yawspeed lookstrafe m_pitch maxclients metal_colorspace metal_hud name ogg_enable ogg_shuffle
ogg_volume optimize_rank optimize_target r_anisotropic r_consolescale r_hdr r_hdr_peak r_hudscale r_md5 r_menuscale
r_metalfx r_metalfx_scale r_mode r_presentation r_retexturing r_rt_ao r_rt_ao_min r_rt_ao_range
r_rt_ao_rays r_rt_ao_scale r_rt_ao_show r_rt_denoiser r_rt_flatlight r_rt_gbuffer_show r_rt_gunshadow r_rt_shadows
r_rt_shadows_show r_rt_sun r_rt_sun_angles r_rt_sun_show r_rt_sunfloor r_rt_sunscale r_rt_temporal r_rt_water
r_rt_water_hits r_rt_water_normal r_rt_water_reflect r_rt_water_show r_vsync rate s_volume sensitivity singleplayer
skill skin timelimit vid_fullscreen vid_gamma vid_gpu_speed vid_preset_saved vid_renderer
```
