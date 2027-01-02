# Portmanbeau Quake II Console Variables

This lists explains most console variables (cvars) that Portmanbeau
Quake II has beyond those of the original clients. Most of the original clients (Vanilla Quake II) cvars are
still in place, however due to architectural changes some of them
have been renamed. The prefixes are:

* No prefix: General stuff.
* `cl_`: Client.
* `gl_`, `gl1_`: Metal renderer; the names are older than it.
* `metal_`: Metal renderer.
* `ogg_`: Ogg/Vorbis music playback.
* `r_`: Renderer.
* `s_`: Sound system.
* `sv_`: Server 
* `vid_`: Video backend.

All cvars may be given at command line through `+set cvar value` or
typed into the console. The console can be opended with *Left Shift +
Esc*.

Keep in mind that some cvars need quotation marks around the arguments.
When giving such cvars at the command line the argument string must be
surrounded by ticks. For example `+set sv_maplist '"q2dm1 q2dm2"'`.


## Command line arguments

These are not console variables, they cannot be entered into the
console, only be given through the command line at startup. While cvars
are prefixed with a `+`, arguments are starting with a `-`. For example
it's `+set busywait 0` (setting the `busywait` cvar) and `-portable`
(setting the `portable` argument).

* **cfgdir**: The name (not the path) of the configuration directory. It is
  then made in the users home directory itself.

* **datadir**: Directory from which the game data is loaded. Can be used
  in startup scripts, to test binaries, etc. If not set, the directory
  containing the binaries is used. On a Mac a folder that was chosen
  earlier in the app's window is used too, when no other place has the
  game data (see the [Installation Guide](020_installation.md)).

* **portable**: Makes Quake II portable, all runtime data like the
  config, savegames and so on is stored next to the executable and not
  in the users home directory.


## General

* **aimfix**: Fix aiming. When set to to `0` (the default) aiming is
  slightly inaccurate, bullets and the like have a little drift. When
  set to `1` they hit exactly were the crosshair is.
  
* **coop**: Set to `1` to start a cooperative game on the next map
  load. Latched, and advertised in the server info.
  In the menu it applies with the game that "begin" starts; "easy" to
  "hard+" set it to `0` for their new game.

* **crosshair**: The crosshair shape drawn at the center of the screen.
  `0` (the default) draws none, `1` to `3` pick `ch1` to `ch3`, and a
  higher value is clamped to `3`. Archived.
  In the menu it applies at once.

* **dedicated**: Set to `1` by the dedicated server (`q2ded`), which has
  no client, and by the client binary started with `+set dedicated 1`,
  which then returns early from its client initialisation. Cannot be
  changed at runtime.

* **deathmatch**: Set to `1` to start a deathmatch game on the next map
  load. Latched, and advertised in the server info.
  In the menu it applies with the game that "begin" starts; "easy" to
  "hard+" set it to `0` for their new game.

* **dmflags**: The rules of a deathmatch, the sum of the numbers of those
  that are on; the "deathmatch flags" page sets them one by one. Default
  `16`. Advertised in the server info. `1` no health, `2` no powerups, `4`
  weapons stay, `8` no falling damage, `16` instant powerups, `32` same
  map, `64` teams by skin, `128` teams by model, `256` no friendly fire,
  `512` spawn farthest, `1024` force respawn, `2048` no armor, `4096` allow
  exit, `8192` infinite ammo, `16384` quad drop, `32768` fixed field of
  view. A mod can have more.
  In the menu it applies at once, but for two things: which items lie in
  the map (health, powerups, armor and, with infinite ammo, ammunition)
  follows with the next map, and the fixed field of view reaches a player
  when they next spawn or change a setting of their own that is sent to
  the server.

* **fraglimit**: The number of frags that ends a deathmatch level, `0` (the
  default) for none. Advertised in the server info. A running game takes a
  change at once.
  In the menu it applies with the game that "begin" starts.

* **timelimit**: The minutes after which a deathmatch level ends, `0` (the
  default) for no limit. Advertised in the server info. A running game takes
  a change at once.
  In the menu it applies with the game that "begin" starts.

* **capturelimit**: The number of captures that ends a level of the Capture
  the Flag mod, which reads it; the menu shows it with that mod only.
  In the menu it applies with the game that "begin" starts.

* **game**: The game (mod) directory to load, for example `rogue`. The
  empty string (the default) is `baseq2`. It must be a single directory
  name: a value with a path separator (`/` or `\`), `:`, `..`, `$`, a control
  byte, or 64 or more characters is refused with a message and the old
  value stays, whoever writes it (console, `config.cfg`, `+set`, a server).
  So is a change behind too many others in one frame (`alias` in
  `doc/050_commands.md`; for changes by a server's text the message comes once
  in a frame, and one too many by its connect message ends the connection).
  Latched, and advertised in the server info. When a connection ends, the
  client returns to the directory that you chose, whatever a server set. If a
  demo or a game still runs on your computer at that moment, the client returns
  to it when the next one starts there. A server cannot make `game` a setting
  that `config.cfg` keeps.
  In the menu it applies with "apply" on the Mods page, which ends the
  running game.

* **hostname**: The name of the server, as other players see it in their
  list of servers. Default `noname`. Archived, and advertised in the server
  info.
  In the menu it applies with the game that "begin" starts.

* **gamedir**: The game directory in force, empty for `baseq2`. The engine
  sets it when `game` changes; it is read-only from the start, for the
  console, a config file, `rcon` and a server. Do not give it with `+set`:
  without `game` it keeps that value, and a server then sends its clients to
  a directory that it does not use itself. Advertised in the server info when
  it is not empty. To change the directory, set `game`.

* **logfile**: Writes the console output to `qconsole.log` in the game
  directory. `0` writes none, `1` (the default) buffers it, `2` writes
  each line at once, and `3` does so and appends to the file of the
  last run instead of starting it again. Archived. A server cannot set
  it, nor can `rcon` in a game hosted from the client, since the file
  grows without a bound.

* **log_stats**: If set to `1`, the number of entities, lights and
  particles and the time of each frame are written to `stats.log` in the
  working directory. Default `0`. A server cannot set it, as with
  `logfile`.

* **maxclients**: The number of player slots of the server. `1` (the
  default of the engine) is a single-player game. Latched, and advertised
  in the server info. A game that starts uses a whole number: the fraction
  is cut off, and a value below `2`, or one that is no number, becomes `8`
  in a deathmatch and `4` in a coop game. A save that names one client keeps
  the `1`.
  In the menu it applies with the game that "begin" starts.

* **name**: The player name, sent to servers. Default `unnamed`. Archived.
  A name, address or host name that a server wrote is saved once you edit it
  in its menu, unless the text would still do something in a line of commands:
  a `$` or a `;` in it, or a command, an alias or a cvar as its first word.
  Empty the field and type another text to keep such a one; the server's own
  text typed again is not saved.
  A skin of a model whose directory name holds a space is used, but not saved.
  In the menu it applies when the page is left.

* **skin**: The player's model and skin as other players see them, as
  `<model>/<skin>`. Default `male/grunt`. Archived and sent to servers.
  In the menu it applies when the page is left.

* **skill**: How hard a single-player game is: `0` easy, `1` medium (the
  default), `2` hard, `3` hard+. Latched: changed in the console during a
  game, it applies with the next new game, not with the next level.
  In the menu it applies with the new game that the choice starts.

* **paused**: Set to `1` to pause the game in a single-player game,
  `0` to resume.

* **rate**: The network bandwidth in bytes per second that the client
  asks the server to use. Default `8000`. Archived and sent to servers.
  This engine's server takes a value below `100` as `100` and one above
  `15000` as `15000`.
  In the menu it applies at once.

* **allow_download** / **allow_download_maps** / **allow_download_models** /
  **allow_download_players** / **allow_download_sounds**: Which files the
  client asks a server for, and which files a server started here gives out.
  `1` allows it, `0` does not; all are `1` by default but
  `allow_download_players`, which is `0`. Archived.
  In the menu it applies at once, to the next file that is asked for; a
  download that is running goes on to its end.
  `allow_download` is for all files, the others are for one kind each: maps
  with their sky and wall textures, models with sprites, the players' models
  and skins, and sounds. The first directory of a file's name says which kind
  it is, `maps/`, `env/` and `textures/`, `models/` and `sprites/`,
  `players/`, or `sound/`, in any letter case; a file of no such kind, a
  picture say, goes by `allow_download` alone. A first directory whose name
  is not plain ASCII counts as every kind.
  A server gives out no file of a kind that is turned off, wherever it has
  the file from. Whatever the settings say, it gives out no map from a
  numbered pak (`pak0.pak` to `pak99.pak`) and no savegame (`save/`).
  For the client they hold for the files that a level needs and for a file
  that a server tells it to fetch, but not for a `download` that you type.
  One exception: a `players/` model that a server lists among the models of
  its level, a flag that a player carries say, and the `players/` skins that
  a listed model names, go by `allow_download_models` in the client. A server
  gives them out by `allow_download_players`, as every `players/` file.
  A line that a server sends cannot set any of the five, nor can `rcon` in a
  game hosted from the client. But each game directory has saved settings of
  its own: a server that uses another directory brings the ones that you have
  there into force, these five included. A directory without saved settings
  takes those of `baseq2`. So a setting that is to stay off must be off in
  `baseq2` and in every game directory that you use.

* **rcon_address**: The server that `rcon` talks to while the client is not
  connected to one. A server cannot set it, nor can `rcon` in a game hosted
  from the client.

* **rcon_password**: The password that `rcon` sends, and the one that a
  server started here asks for; empty, the default, refuses every `rcon`. A
  server cannot set it, make it part of what the client tells servers, or
  take its value into a line with `$` or `vstr`; nor can `rcon` in a game
  hosted from the client. While your config files run again because a server
  changed the game directory, they cannot take its value or send an `rcon`;
  they can still set it. A copy that you make of it in another cvar has no
  such guard. `password` is not such a secret: it is the password to join a
  game, and the client sends it to every server it connects to.

* **sensitivity**: The mouse sensitivity. Default `3`. Archived.
  In the menu it applies at once.

* **m_pitch**: How far the mouse turns the view up and down; a negative
  value inverts it, which is what "invert look" of the page "Mouse and keys"
  sets. Default `0.022`.
  Archived.
  In the menu it applies at once.

* **freelook**: With `1` (the default) the mouse always looks up and down,
  with `0` only while `+mlook` is held. Archived. A first start and "reset to
  defaults" of the options menu set it to `1` where they give the keys of "WASD
  and mouse" ([020_installation.md](020_installation.md#keyboard)).
  In the menu it applies at once.

* **lookstrafe**: With `1` the mouse steps sideways instead of turning while
  `+mlook` is held. Default `0`. Archived.
  In the menu it applies at once.

* **cl_run**: With `1` the player always runs, and `+speed` walks; with `0`
  (the default) it is the other way round. Archived.
  In the menu it applies at once.

* **busywait**: By default this is set to `1`, causing Quake II to spin
  in a very tight loop until it's time to process the next frame. This
  is a very accurate way to determine the internal timing, but comes with
  a relatively high CPU usage. If set to `0` Quake II lays itself to
  sleep and tells the operating system to send a wakeup signal when it's
  time for the next frame. The latter is more CPU friendly but can be
  rather inaccurate. Use with care.

* **sv_optimize_sp_loadtime** / **sv_optimize_mp_loadtime**: These cvars
  enable/disable optimizations that speed up level load times (or more
  accurately, client connection).  
  sp stands for singleplayer and mp for multiplayer, respectively.  
  The sp version is fully enabled by default (value 31) while
  multiplayer enables a subset (value 7).  
  The cvar value is a bitmask for 5 optimization features:

  - **1: Message utilization**: When the server sends the client
    configstrings and other data during the connection process, the
    message buffer is only used around 50-60%. When this flag is
    enabled, the message is used much better, dramatically reducing the
    amount of messages needed to deliver all the data to the client.
  - **2: Server send rate**: By default, the server sends messages to
    clients once every 0.1 seconds, roughly. This slows down sending
    data to clients, especially in singleplayer. This is normal for
    active clients, but for connecting/inactive clients, this delay is
    unnecessary. When this flag is set, the server will send messages to
    inactive clients ~8x more frequently.
  - **4: Reconnection**: When the server changes maps, like on level
    transitions, the server first sends a "changing" command to all
    clients, and then a "reconnect" command. The delay between these
    commands can be quite long, ~1 second. This flag will avoid this
    delay when set, by sending the two commands within the same message.
  - **8: HUD code send**: HUD code is stored in several configstring
    slots. When the server sends these slots to clients, it sends the
    full code and then increasingly smaller substrings of the code,
    which has a lot of redundancy. With this optimization enabled,
    only the initial, full HUD code string is sent. This is a
    very minor optimization, will in some cases reduce number of
    configstring packets by 1. The saving would be bigger in
    multiplayer due to the added networking latency, and mods with
    longer HUD code would also benefit more from this.
  - **16: Baselines head-start**: When the server is sending the
    last configstrings data packet, it adds the first baselines
    command at the end and leaves any remaining space
    in the packet unused. When this optimization is enabled,
    the server will try to use that space for the first few
    entity baselines. In some levels this can avoid an extra
    roundtrip of client-server packets.

  Simply add these flag values together to get the cvar value you want.
  For example, sendrate + reconnect = 2 + 4 = 6.
  Set to 31 for all optimizations, or 0 to disable them entirely.

* **cl_maxfps**: The approximate framerate for client/server ("packet")
  frames if *cl_async* is `1`. If set to `-1` (the default), the engine
  will choose a packet framerate appropriate for the render framerate.  
  See `cl_async` for more information.

* **cl_async**: Run render frames independently of client/server frames.  
  If set to `0`, client, server (gamecode) and the renderer run synchronous,
  (like Quake2 originally did) which means that for every rendered frame
  a client- and server-frame is executed, which includes the gamecode and
  physics/movement-simulation etc. At higher framerates (above 95 or so)
  this leads to movement bugs, like being able to jump higher than expected
  (kind of like the infamous Quake 3 125Hz bug).  
  For `cl_async 0`, *vid_maxfps* (or, if vsync is enabled, the display
  refresh rate) is used and *cl_maxfps* is ignored.
  
  If *cl_async* is set to `1` (the default) the client is asynchronous,
  which means that there can be multiple render frames between client-
  and server-frames. This makes it possible to renderer as many frames
  as desired without physics and movement problems.  
  The client framerate is controlled by *cl_maxfps*,  
  the renderer framerate is controlled by *vid_maxfps*.  
  
  As client/server frames ("packet frames") are only run together with
  a render frame, the *real* client/server framerate is always rounded to
  a fraction of the renderframerate that's closest to *cl_maxfps*.  
  So if for example *vid_maxfps* is `60` and *cl_maxfps* is `50`, it will
  be rounded to `60` and every renderframe is also a packet frame.  
  If *vid_maxfps* is `60` and *cl_maxfps* is `40`, it will be rounded to
  `30` and every second render frame is also a packet frame.
  
  It seems like the best working packet framerate is `60` (which means that
  the render framerate should be a multiple of that), otherwise values
  between `45` and `90` seem to work ok, lower and higher values can lead
  to buggy movement, jittering and other issues.  
  Setting *cl_maxfps* to `-1` (the default since 8.02) will automatically
  choose a packet framerate that's *both* a fraction of *vid_maxfps*
  (or display refreshrate if vsync is on) *and* between 45 and 90.
  
* **cl_kickangles**: If set to `0` angle kicks (weapon recoil, damage
  hits and the like) are ignored. Cheat-protected. Defaults to `1`.

* **cl_laseralpha**: Controls how see-through laserbeams are.
  The value ranges from 0.0 to 1.0, from completely invisible to
  completely opaque. So higher value means better visibility.
  Defaults to `0.3`.

* **cl_limitsparksounds**: If set to `1` the number of sound generated
  when shooting into power screen and power shields is limited to 16.
  This works around global volume drops
  if too many sounds are played at the same time. Defaults to `0`.

* **cl_loadpaused**: If set to `1` (the default) the client is put into
  pause mode during single player savegame load. This prevents monsters
  and the environment from hurting the player while the client is still
  connecting. If set to `2` the client stays in pause mode after
  loading. If set to `0` pause mode is never entered, this is the
  Vanilla Quake II behaviour.

* **cl_model_preview_start**: Start frame value in multiplayer model
  preview.  `-1` - don't show animation. Defaults to `84` for show
  salute animation.

* **cl_model_preview_end**: End frame value in multiplayer model
  preview.  `-1` - don't show animation. Defaults to `94` for show
  salute animation.

* **cl_nodownload_list**: Whitespace separated list of substrings, files
  having one these strings in their name are never downloaded. Empty by
  default. Note that some substrings are always forbidden, for security
  reasons these cannot be overridden: '.dll', '.dylib', '.lib', '.so' and
  '.a' to prevent downloading of libraries which could be injected into
  the Portmanbeau Quake II process. A name ending in '.cfg' is refused too
  (any case), so that a downloaded script is never run as commands
  at the next start or on every `game` change as `config.cfg` or
  `autoexec.cfg`. A text with another ending is taken: if you run it with
  [exec](050_commands.md#exec-sent), its lines count as the server's until the
  program ends; a file that an earlier start got runs as yours. A name ending
  in '.pak' is refused as well: the
  filesystem mounts such a container ahead of the loose files of its
  directory, so a `config.cfg` or `autoexec.cfg` inside it would be run
  the same way. A name with no '/' (a file at the top of a game
  directory) is refused as well: the filesystem mounts containers only
  from there, and a case-folding volume resolves more than one spelling
  to the same file (the KELVIN SIGN for the 'k' in 'pak0.pak'), which the
  extension rules cannot see. A name under `save/` (any case) is refused,
  so that a server cannot put a savegame into a slot. So is a name whose
  first directory holds a byte outside ASCII, since a case-folding volume
  opens `save` by such a spelling too: a mod that has such a directory at
  its top must be installed by hand. A name with a ';', a quote or a
  control character is refused, since the start-server menu puts a map's
  name into a command. '..' or ':' inside filenames and '/', '\' or '.'
  at the beginning of filenames to prevent downloading files into
  arbitrary directories.

* **cl_r1q2_lightstyle**: The game uses the R1Q2 colors for the
  dynamic lights of rockets. Set to `0` to get
  the Vanilla Quake II colors. Defaults to `1`.

* **cl_showfps**: Shows the framecounter. Set to `2` for more and to
  `3` for even more informations. The video menu's "performance
  info" (off, FPS, FPS with details, Metal HUD) writes `0`, `1`, `3`
  and `0` here, and `metal_hud` `1` for the last.
  In the menu it applies at once.
  
* **cl_showspeed**:  Shows the players speed. Set to `1` to display both
  overall speed and (horizontal speed) in Quake Units (QU) respectfully
  at the top right corner of the screen. Set to `2` to show only the
  horizontal speed under the crosshair.
  
* **cl_unpaused_scvis**: If set to `1` (the default) the client unpause
  when the screen becomes visible.

* **cl_centertime**: Time in ms that takes the `centerview` command to
  finish. `0` is immediate (Vanilla Q2 behaviour). Default `180`.

* **in_grab**: Defines how the mouse is grabbed by Portmanbeau Quake IIs
  window. If set to `0` the mouse is never grabbed and if set to `1`
  it's always grabbed. If set to `2` (the default) the mouse is grabbed
  during gameplay and released otherwise (in menu, videos, console or if
  game is paused). In fullscreen `2` grabs it always, and so does `0`,
  except on iPhone and iPad, where fullscreen does not count. `3` grabs it
  during gameplay only, in fullscreen too.

* **singleplayer**: Only available in the dedicated server. Vanilla
  Quake II enforced that either `coop` or `deathmatch` is set to `1`
  when running the dedicated server. That made it impossible to play
  single player campaigns over the dedicated server. When set to `1`,
  both `coop` and `deathmatch` are forced to `0` and `maxclients` is
  forced to `1`. This can be used to run a dedicated server with an old
  single player mod, where the source code isn't available, inside a
  virtual machine running an old operating system and connect over
  network from another system.
  The menu has no item for it: "begin" sets it to `0`. In the menu it
  applies with the game that "begin" starts.

* **coop_pickup_weapons**: In coop a weapon can be picked up only once.
  For example, if the player already has the shotgun they cannot pickup
  a second shotgun found at a later time, thus not getting the ammo that
  comes with it. This breaks the balancing. If set to `1` a weapon can
  be picked up if a) the player doesn't have it or b) it wasn't already
  picked up by another player. Defaults to `1`.

* **coop_elevator_delay**: In coop it's often hard to get on the same
  elevator together, because they're immediately triggered once the
  first player steps on it. This cvar sets a delay for the elevator to
  wait before moving, so other players have some time to get on it.
  Defaults to `1.0` (seconds).

* **coop_baseq2 (Ground Zero only)**: In Ground Zero, entity spawnflags
  (which difficulty modes / game modes level entities spawn in) are
  interpreted a bit differently. In original Quake 2, if an entity is
  set to not spawn on any difficulty, it is treated as deathmatch-only,
  however, in Ground Zero this same condition is treated as coop-only.
  This causes maps made for original Quake 2, including the entire
  Quake 2 campaign, to not work correctly when played in Ground Zero
  in co-op mode. This cvar, when set to 1, restores the original
  interpretation and enables you to play original Quake 2 maps in
  Ground Zero co-op. Though keep in mind that Ground Zero maps will
  not work correctly when this cvar is enabled so remember to
  disable it again before playing Ground Zero maps in co-op. By
  default this cvar is disabled (set to 0).

* **g_commanderbody_nogod**: If set to `1` the tank commanders body
  entity can be destroyed. If the to `0` (the default) it is
  indestructible.

* **g_footsteps**: If set to `1` (the default) footstep sounds are
  generated when the player is on ground and faster than 255. This is
  the behaviour of Vanilla Quake II. If set to `2` footestep sound
  always generated as long as the player is on ground. If set to `3`
  footsteps are always generated. If set to `0` footstep sounds are
  never generated. Cheat protected to `1`: a multiplayer game uses that,
  and your own value is saved and comes back after it. Note that there
  isn't a reliable way to figure out if the player is on ground. Footsteps
  may not be generated in all circumstances, especially when the player
  is moving over stairs and slopes.

* **g_monsterfootsteps**: If set to `1` monster footstep are generated.
  By default this cvar is disabled (set to 0). Additional footstep
  sounds are required. See the installation guide for details.

* **g_fix_triggered**: This cvar, when set to `1`, forces monsters to
  spawn in normally if they are set to a triggered spawn but do not
  have a targetname. There are a few cases of this in Ground Zero and
  The Reckoning. This cvar is disabled by default to maintain the
  original gameplay experience.

* **g_machinegun_norecoil**: Disable machine gun recoil in single player. 
  By default this is set to `0`, this keeps the original machine gun 
  recoil in single player. When set to `1` the recoil is disabled in
  single player, the same way as in multiplayer. A multiplayer game uses
  `0`, and your own value is saved and comes back after it.  
  This cvar only works if the game library implements this behaviour.

* **g_quick_weap**: If set to `1`, both *weapprev* and *weapnext*
  commands will "count" how many times they have been called, making
  possible to skip weapons by quickly tapping one of these keys.
  By default this cvar is set to `1`, and will only work if
  the game library implements this behaviour.

* **g_swap_speed**: Sets the speed of the "changing weapon" animation.
  Default is `1`. If set to `2`, it will be double the speed, `3` is
  the triple... up until the max of `8`, since there are at least 2
  frames of animation that will be played compulsorily, on every weapon.
  Cheat-protected: a multiplayer game uses `1`, and your own value is
  saved and comes back after it. Has to be a positive integer. As with
  the last one,
  will only work if the game library implements this behaviour.

* **g_disruptor (Ground Zero only)**: This boolean cvar controls the
  availability of the Disruptor weapon to players. The Disruptor is
  a weapon that was cut from Ground Zero during development but all
  of its code and assets were still present in the source code and
  the released game. This is basically a player-held version of the
  2nd Widow boss' tracker weapon - a black-ish ball of energy.
  When this cvar is set to 1 you can use the "give Disruptor" and
  "give rounds X" commands to give yourself the weapon and its ammo,
  and its items, weapon\_disintegrator and ammo\_disruptor, can be
  spawned in maps (in fact, some official Ground Zero maps contain
  these entities). This cvar is set to 0 by default.

* **nextdemo**: Defines the next command to run after maps from the
  `nextserver` list. By default this is set to the empty string.

* **nextserver**: Used for looping the introduction demos.

* **adr0**, **adr1**, **adr2**, **adr3**, **adr4**, **adr5**, **adr6**,
  **adr7**, **adr8**: The nine entries of the server
  address book in the multiplayer menu. Archived; the empty string
  when an entry is unused.
  In the menu it applies when the page is left.

* **gl_drawflat**, **gl_saturatelighting**: Names in the client's
  table of cheat-protected cvars that nothing here reads. In
  multiplayer the client creates them with the value `0`.


## Audio

In the menu each setting of this section that the menu has applies at once.

* **s_volume**: The volume of the sound effects, from `0` to `2`. Default
  `0.7`. Archived.

* **ogg_volume**: The volume of the music. Default `0.7`. Archived. The
  "music volume" of the options menu.

* **ogg_enable**: Enable Ogg/Vorbis music playback. In the console `0` stops
  the music at once; `1` needs `snd_restart` after it, and the music then
  begins the next time a level starts a track. In the options menu "music"
  is `off` for `0`, and any other choice there sets `1` and starts it at once.

* **ogg_ignoretrack0**: Normally Quake II disables the background music
  if a major objective has been archived by setting the music track to
  0.  Setting this cvar to `1` disables this behavior, the music keeps
  playing.

* **ogg_pausewithgame**: When `1` the background is paused when the game
  is paused. Defaults to `0`.

* **ogg_shuffle**: Ogg/Vorbis playback mode. Supported modes are:
  - `0`: Loop the current track (the default).
  - `1`: Play the current track once, then stop.
  - `2`: Play all available tracks in a linear sequence.
  - `3`: Shuffle through the available tracks.

  In the options menu they are the choices of "music": `default`, `play once`,
  `sequential` and `random`. The one that you have stands next to `off`, so
  one step turns the music off and one step turns it on in the same order.

* **s_muteonfocusloss**: If set to `1` (the default) all sounds are
  muted when the game looses focus. Sound are unmuted when the game
  regains focus.

* **s_sdldriver**: Can be set to the name of a SDL audio driver. If set
  to `auto` (the default), SDL chooses the driver. If set to anything
  else the given driver is forced, regardless if supported by SDL or the
  platform or not. A server cannot set it: a line from a server is
  refused, since SDL's `disk` driver writes an unbounded file into the
  working directory. The player can set it from the console or the
  configuration file.

  On iOS the audio session is the ambient category, whatever the
  driver: the game follows the silent switch and mixes with the audio
  of other apps. SDL's own default there is a playback session, which
  does neither.

* **s_underwater**: Dampen sounds if submerged. Enabled by default.

* **s_bsp_soundpos**: Controls the positioning of sounds played by BSP
  entities (doors, elevators, ...). Internally the game treats the
  positioning of BSP entities differently. There are 3 modes to choose
  from. Values 0, 1 and 2.

  - **Mode 0: Original behavior**: Sound events play at the center of
    the bbox, loop sound plays at origin (0, 0, 0). This is how you are
    used to it functioning from before this cvar was added. This is
    considered a bug/code oversight, hence why the default value is 1.
  - **Mode 1: Bbox center**: Both sound events and loop sounds play at
    bbox center. While this works better than mode 0, very long/large
    bboxes, like the elevator at the start of jail4, will play the sound
    too far away for you to hear it.
  - **Mode 2: Bbox edge**: Sound events and loop sounds play at the edge
    of the bbox, closest to the player. Now you hear the bbox itself,
    rather than the point at its center.

  Default mode is 1.

* **cl_audiopaused**: If set to `1` the sounds pause when the game does.


## Graphics

The rows of the menu page "Video", in their order: "graphics preset", "go back to", "measure speed", "ray tracing...",
"HDR...", "MetalFX...", "fine textures...", "brightness", "field of view", "interface size", then on a Mac "resolution",
"fullscreen", "apply" and "vertical sync", and "advanced...". The page "HDR" has "HDR peak" and "color space"; "MetalFX" has
"scaler" and "3D resolution"; "Video: advanced" has "performance info", "color intensity",
"overbrights", "minimum light" and "color light", then "debug view" (the cvars `r_rt_*_show`), "flat light" (`r_rt_flatlight`), and the
rows for a second set of values, side B of `rt_ab`, and for saved sets, `rt_preset`: "showing A" (on the other side "showing
B", or the set's name), "B is the default", "set name", "save set", "load set" and "set as B". On an Apple TV and a Vision Pro there is no page "HDR", and "color space" is
on "Video: advanced". Beside the rows of these pages stands the game's view, not dimmed, with a line that says what it
shows: "The picture beside the rows" in [`030_configuration.md`](030_configuration.md).

* **cin_force43**: If set to `1` (the default) cinematics are displayed
  with an aspect ratio of 4:3, regardless what the actual windows size
  or resolution is.

* **con_backaspect**: If set to `1` the console background picture keeps
  its 4:3 shape instead of being stretched to the window. It is scaled
  to cover the window, centred across and anchored at the console's
  lower edge, and what lies outside the window is cropped: the top of
  the picture on a wide window, its sides on a narrow one. On a 4:3
  window it draws the same as `0`. Defaults to `0`. Saved with the
  configuration.

* **cl_gun**: Decides whether the gun is drawn. If set to `0` the gun
  is omitted. If set to `1` the gun is only drawn if the FOV is equal
  or smaller than 90. This was the default with Vanilla Quake II. If set
  to `2` the gun is drawn regardless of the FOV. This is the default
  in Portmanbeau Quake II.

* **cl_blend**: Decides whether the screen blend is drawn: the tint of
  pickups, damage, powerups and being under water. If set to `0` the
  whole blend is dropped, its colour and its alpha, so no tinted
  or darkened overlay is drawn. Earlier versions cleared only the
  colour, and a black overlay was still drawn at the blend's
  alpha. Defaults to `1`.

* **fov**: Sets the field of view.
  In the menu it applies at once, but in a paused game the view shows it when
  the menu closes.

* **r_gunfov**: The weapons are rendered with a custom field of view,
  independently of the global **fov**, so they are not distorted at high
  FOVs. A value of `75` should look identical to the old code at `fov
  90`, it defaults to `80` because that looks a bit better. Set to `-1`
  for the same value as `fov`.

* **hand**: Which hand the view weapon is held in: `0` right (the
  default), `1` left (the weapon is drawn mirrored), `2` centered (the
  weapon is then not drawn). It is also sent to the server.
  In the menu it applies at once.

* **r_drawentities**: If set to `0`, no entity (model, door, platform)
  is drawn. Defaults to `1`.

* **r_lerpmodels**: If set to `1` (the default), the models are drawn
  interpolated between their last two animation frames; at `0` they
  jump from frame to frame.

* **horplus**: If set to 1 (the default) the horplus algorithm is used
  to calculate an optimal horizontal and vertical field of view,
  independent of the window or screen aspect ratio or resolution.
  On iPhone and iPad the horizontal field of view is never narrower
  than `fov`: a view narrower than 4:3 (a portrait or near-square
  window, as the inner display of a foldable iPhone gives) keeps the
  whole 4:3 view and shows more above and below it. At 4:3 and wider
  it is the same as elsewhere.

* **r_consolescale** / **r_hudscale** / **r_menuscale** and
  **crosshair_scale**: Scale the console, the HUD, the menu and the
  crosshair. The value given is the scale factor, a factor of `1` means
  no scaling. Values greater `1` make the objects bigger, values lower 1
  smaller. The special value `-1` (default) sets the optimal scaling
  factor for the current resolution. A value that is not a finite number
  (`nan`, `inf`, `-inf`) counts as `1`. All four are set by "interface size" in
  the video menu.
  In the menu it applies at once.

* **crosshair_color_r** / **crosshair_color_g** / **crosshair_color_b**:
  Set the red, green and blue color components of the crosshair. Each
  value is a float between `0` and `1`. Defaults to `1` for all three
  components (white / no tint). Can also be set through the crosshair
  color option in the options menu.
  In the menu it applies at once.

* **r_customheight** / **r_customwidth**: Specifies a custom resolution,
  the windows will be *r_customheight* pixels high and *r_customwidth*
  pixels wide. Set *r_mode* to `-1` to use the custom resolution.

* **iOS, iPadOS and the screen's own size**: On iPhone and iPad the
  window is always the whole screen, in portrait or in landscape (either
  way up) as the device is held, at the screen's own pixels. An iPad held
  upright but upside down is not followed. With iOS's portrait orientation
  lock on, iOS keeps the app in portrait. The 3D view
  fills the screen: it goes on
  under the rounded corners, the sensor housing and the home indicator.
  The HUD, the crosshair, the console, the menus and the touch controls
  lie inside the safe area, clear of them, and the part of the view in
  the safe area is what it would be without the rest. From iOS 26 the
  safe area here is the system's, moved in where the system asks for
  room at the sides for the rounded corners. On an iPhone 17 it asks
  for none, since the sensor housing has the sides far enough in, and a
  sliver of 28 pixels at each top corner stays under the curve. Before
  iOS 26 the safe area is the system's alone. At a `viewsize` below
  `100`, and behind a cinematic and the full console, the screen
  outside the safe area is black. Behind the loading plaque it shows
  the last view, as on an ordinary level change, and it is black only
  when the plaque follows a cinematic. A screenshot is the whole
  screen. So `r_mode` (always `-2` there), `vid_fullscreen` (always
  `2`), `vid_displayindex` (one screen), `vid_highdpiaware` (always on)
  and `r_vsync` (a layer is always presented in step with the display)
  have no effect: the engine sets the first two itself when it starts
  the video, and the video menu has no item for the mode, fullscreen
  and vertical sync. A change
  of the window's size or of the safe area, as in a turn of the device,
  is followed on the next frame, with no restart of the video.

* **r_farsee**: Normally Quake II renders only up to 4096 units. If set
  to `1` the limit is increased to 8192 units. This helps with some
  custom maps and is problematic with other custom maps.

* **r_fixsurfsky**: Some maps misuse sky surfaces for interior
  lighting. The original renderer had a bug that made such surfaces
  mess up the lighting of entities near them. If set to `0` (the
  default) the bug is there and maps look like their developers
  intended. If set to `1` the bug is fixed and the lighting correct.

* **r_vsync**: Enables the vsync: frames are synchronized with
  display refresh rate, should (but doesn't always) prevent tearing.
  Set to `1` for normal vsync and `2` for adaptive vsync. The Metal
  renderer turns the display sync of its layer on for any value but `0`
  and takes a change without `vid_restart`.
  In the menu it applies at once.

* **r_anisotropic**: Anisotropic filtering. Possible values are
  dependent on the GPU driver, most of them support `1`, `2`, `4`, `8`
  and `16`. Anisotropic filtering gives a huge improvement to texture
  quality by a negligible performance impact. A change
  needs no `vid_restart`.
  In the menu it applies at once.

* **r_msaa_samples**: How many samples each pixel of the 3D view has,
  which smooths the edges of walls, monsters, items and the weapon. `0`
  (the default) is off, and so is `1`; `2` and `4` are the usual numbers.
  A GPU without the number that is set uses the next lower one that it
  has, and the console says so. More samples cost speed: try a lower
  value, or `0`, if the framerate is too low. Read as the renderer starts,
  so a change needs `vid_restart`. It is not in the menu.
  The value is saved: a `2` or more that an older version saved, where
  Metal did not read it, takes effect at the next start.
  The Metal renderer uses it in the look *Stock*. The status bar, the
  console, the menus and the player model in them are drawn as at `0`,
  and so is a whole view that has any of these on: the look *Ray traced*
  or *Retro* (`r_presentation` `3` or `2`), a ray-traced layer that runs
  (`r_rt_shadows`, `r_rt_sun`, `r_rt_ao` or `r_rt_water`, which is how the
  menu writes *Enhanced*), `r_metalfx`, `r_rt_motion`, `r_rt_gbuffer`,
  `r_hdr`, or an `r_bloom` that draws. The console then says once why.
  The inside of a texture, a picture with holes included, is not
  smoothed.

* **r_videos_unfiltered**: If set to `1`, don't use bilinear texture
  filtering on videos (defaults to `0`).

* **r_2D_unfiltered**: If set to `1`, don't filter textures of 2D
  elements like menus and the HUD (defaults to `0`).

* **r_lerp_list**: List separated by spaces of 2D textures that *should*
  be filtered bilinearly, even if `r_2D_unfiltered` is set to `1`.

* **r_nolerp_list**: List separated by spaces of textures omitted from
  bilinear filtering (mostly relevant if `r_2D_unfiltered` is `0`).
  Used by default to exclude the console and HUD font and crosshairs.
  Make sure to include the default values when extending the list.

* **r_retexturing**: If set to `1` (the default) and a retexturing pack
  is installed, the high resolution textures are used.
  Read as a texture loads. In the menu, "fine textures..." of the video page
  switches it.
  In the menu it applies when the page is left, as with a graphics preset
  that changes it.

* **r_scale8bittextures**: If set to `1`, scale up all 8bit textures.
  In the Metal renderer an 8bit
  image outside the small-picture atlas is scaled by 2, or by 3 when it
  is lerped and the window is at least 720 pixels high, with `scale2x` or
  `scale3x`, and every upload, the atlas of small pictures (the HUD digits
  and icons) included, is smoothed. The pictures in the atlas are not scaled. Applies to images loaded after it
  is set. The smoothing of the atlas follows the cvar at the atlas's next
  upload, so pictures already in the atlas change when a new picture enters
  it.

* **r_shadows**: Enables rendering of shadows. Quake IIs shadows are
  very simple and are prone to render errors.

* **vid_displayrefreshrate**: Sets the displays refresh rate. The
  default `-1` let the game determine the refresh rate automatically.
  Often the default setting is okay, but some graphics drivers report
  wrong refresh rates. For example 59hz are reported while the display
  has 59.95hz.

* **vid_gamma**: The value used for gamma correction. Higher values look
  brighter. The Metal
  renderer computes its tables at its start, so it needs a `vid_restart`.
  The brightness slider in the video menu sets it: the Metal renderer
  restarts by itself when the page is left; under another renderer it applies
  at once. Under the *Retro* presentation (`r_presentation 2`) the 3D view has it
  in the curve of `r_retro_gamma` and not in its textures.

* **r_mode**: The video mode, by its number in `r_listmodes`; `-1` is
  `r_customwidth` x `r_customheight`, `-2` the size of the desktop. Read
  as the renderer starts, so it needs a `vid_restart`. On a Mac a first
  start sets `-2` (see `vid_fullscreen`).
  In the video menu it waits for "apply", which then asks whether to keep
  it: without a yes in 15 seconds the old one is back.

* **vid_fullscreen**: Sets the fullscreen mode. When set to `0` (the
  default) the game runs in window mode. When set to `1` the games
  switches the display to the requested resolution. That resolution
  must be supported by the display, otherwise the game tries several
  steps to recover. When set to `2` a fullscreen window is created.
  It's recommended to use the displays native resolution with the
  fullscreen window, use `r_mode -2` to switch to it.  
  On a Mac the game's first start sets `vid_fullscreen 2` and `r_mode -2`.
  A first start is one with no *config.cfg* in the folder the game saves
  in; one beside the game data does not count. *autoexec.cfg* runs after
  it and can set something else. It does not happen with a *yq2.cfg*, or
  when the command line sets one of the two with `+set`.  
  The cvar always holds the mode the window was actually made with,
  and that value is saved to `config.cfg`: a fraction is cut to its
  whole number (`2.5` is used and saved as `2`), and when the game
  falls back to a window, because the requested `r_mode` is invalid
  or the fullscreen window could not be made, it is set to `0`, so
  the next start opens a window too.
  In the video menu it waits for "apply", which then asks whether to keep
  it: without a yes in 15 seconds the old one is back.

* **vid_highdpiaware**: When set to `1` the client is high DPI aware
  and scales the window (and thus the requested resolution) by the
  scaling factor of the underlying display. Example: The displays
  scaling factor is 1.25 and the user requests 1920x1080. The client
  will render at 1920\*1.25x1080\*1.25=2400x1350.  
  When set to `0` the client leaves the decision if the window should
  be scaled to the underlying compositor. Scaling applied by the
  compositor may introduce blur and sluggishness.  
  High dpi awareness is supported on Apple platforms (macOS, iOS,
  iPadOS, tvOS and visionOS). On a Retina display of
  scaling factor 2 a 640x480 window draws 1280x960 pixels and the
  default 2D scale is 2, so menus, console and HUD keep their size on
  the screen; with `0` it draws 640x480 pixels, which the system
  stretches to the window. Changing it needs a `vid_restart`.  
  Defaults to `1`.

* **vid_maxfps**: The maximum framerate. *Note* that vsync (`r_vsync`) 
  also restricts the framerate to the monitor refresh rate, so if vsync
  is enabled, the game won't render more than frame than the display can
  show. Defaults to `300`.  
  Related to this: *cl_maxfps* and *cl_async*.

* **vid_pauseonfocuslost**: When set to `0` (default) the game is paused
  as soon as its window loses focus. It will only work where the game can
  be paused, e.g. not in multiplayer. If `1`, the game continues to run
  in the background. Setting it as `2` is the same as `0`, but the game
  will unpause right when its window gets back to being on focus.

* **vid_gpu_speed**: How fast this device's GPU is, measured by "measure
  speed" of the video page (`optimize speed`), as
  `<speed> v3 <r_gpu>`: `1` is an Apple M6, `v3` says which measured times the
  speed was worked out from, and the rest is the name of the GPU
  that it was measured on. The graphics presets pick their look by it
  (`vid_preset_saved`). A value of another GPU, one that is no number, or a
  speed under 1/64 or over 64 counts as none, so a configuration copied to
  another device goes by what the game knows of the GPU there, or by the guess. So
  does a value without `v3`, which an older version wrote: it was worked out from other
  times, when the effects took longer to draw. Measure the device again to replace it;
  a preset that you have chosen stays as it is until you pick it again. On a device with an A17 Pro
  (iPhone 15 Pro) a measured speed can make the presets plainer and not
  better: the phone slows down as it gets warm, and the presets go by the speed
  that it has then. An iPad mini with A17 Pro has the same limit, and was not timed. Empty (the default) until it is
  measured; set it to `""` to go back to the guess. Saved with the
  configuration. A server's line may not set it (it is player-only, as
  `nextserver` is).
  In the menu it applies at once: a preset chosen after the measurement
  goes by the new speed.

* **vid_preset_saved**: The player's own values of the graphics
  presets' settings, kept by the video menu just before it first writes
  a preset, as its page is left (TASK354), as `<cvar>=<value>` words. It
  exists from the start of the client and is saved with the configuration;
  it is empty (the default) when nothing is kept. A server's line may not
  set it (it is player-only, as `nextserver` and `nextdemo` are). For a
  setting that a server wrote it has your own value from before that, or
  nothing where that one is not known any more. On the video page
  "go back to: my own settings" writes them back,
  reading only the presets' cvars and only numbers, and empties it. The first
  word, `preset=<number>:...`, is the preset applied last (`0` Performance,
  `1` Balanced, `2` Quality); it is there alone when none of your own values
  is known. When another library than Metal runs after a preset, one
  that `vid_renderer` named meanwhile, the settings and this are as they were before
  that preset. Where Metal itself does not start the game ends, and the
  preset and this stay in the configuration.
  In the menu it applies when the page is left with a preset chosen, and
  "go back to" at once.

  A preset is a frame rate to aim at: 120 frames a second for
  Performance, 60 for Balanced and 30 for Quality. It sets the first look
  of this list that is expected to hold its rate on your GPU (by
  `vid_gpu_speed`, or a guess from `r_gpu` when it is empty), at
  the size in pixels of the frame, for Quality with the time that HDR takes,
  and the last one when none is (the first
  item of the video page, Metal renderer only, see
  [Graphics presets](030_configuration.md#graphics-presets)):

  | The 3D view | `r_presentation` (restart) | `r_metalfx` | `r_metalfx_scale` | The four effects |
  | --- | --- | --- | --- | --- |
  | Ray traced, full size | `3` | `0` | `1` | its own |
  | Ray traced, 3/4 of the width | `3` | `2` | `0.75` | its own |
  | Ray traced, 2/3 | `3` | `2` | `0.6667` | its own |
  | Ray traced, 1/2 | `3` | `2` | `0.5` | its own |
  | Enhanced, full size | `0` | `0` | `1` | `1` |
  | Enhanced, 3/4 | `0` | `2` | `0.75` | `1` |
  | Enhanced, 2/3 | `0` | `2` | `0.6667` | `1` |
  | Enhanced, 1/2 | `0` | `2` | `0.5` | `1` |
  | Stock, full size | `0` | `0` | `1` | `0` |

  "The four effects" are `r_rt_shadows`, `r_rt_sun`, `r_rt_ao` and
  `r_rt_water`. Enhanced is Stock with the four on; `r_presentation 1`,
  which the presets of an older version wrote, draws the same and counts as
  the same. Ray traced decides the four by itself, so they are left as they
  are. With each of the looks:

  | Setting | Every preset |
  | --- | --- |
  | `r_rt_denoiser` | `1` (bilateral; not set with Stock) |
  | `r_anisotropic` | `16` |
  | `r_md5` (restart) | `1` |
  | `r_retexturing` (restart) | `1` |
  | `r_rt_gunshadow` | `0` |

  and HDR goes by the preset:

  | Preset | `r_hdr` where the display can show it | elsewhere |
  | --- | --- | --- |
  | `Performance` | `0` | `0` |
  | `Balanced` | `0` | `0` |
  | `Quality` | `1` | `0` |

  "Can show it": `r_hdr_headroom` is above `1`, on a Mac, an iPhone or an
  iPad. Once Quality is applied, `r_hdr` counts for it only where the
  display can show HDR and Quality had turned it on: with `0` the item reads
  Custom there.
  Balanced and Performance are Custom with `r_hdr 1`, on every display, also
  where Quality is the same look: settings changed by hand are never another
  preset than the one applied last.

  "(restart)": the renderer takes the setting at a `vid_restart`, the
  others in the next frames. "Not set": Stock leaves the denoiser as it is.
  Without ray tracing only Stock is left. Without the MetalFX temporal
  scaler there is no Ray traced, and the smaller sizes of Enhanced use the
  spatial one (`r_metalfx 1`); without that one too they are left out. In
  the video menu a preset is written as the page is left, as a page is
  opened from it, or by "apply" with another resolution or
  fullscreen. The look that was chosen is in the first word of the save,
  `preset=<number>:<ray tracing>:<r_metalfx_scale>`, with `:hdr` after it
  where Quality turned HDR on, so the preset stays
  in force when the size of the frame or the display changes. The ray tracing
  is `off` (Stock), `effects` (Enhanced) or `all` (Ray traced). An older
  version wrote the number of `r_presentation` there, or `preset=<number>`
  alone; both are still read. Its presets did not set the five switches: the
  first preset chosen after it keeps yours in the save with the rest. An older
  version that reads the new word finds no preset in it, and still brings
  your own values of its eight settings back.

* **vid_renderer**: Selects the renderer library: `metal`, the Metal
  renderer, the default and the only one of the game. Any other name
  starts Metal too, unless a renderer library of that name (one of your
  own) lies beside the game's binary. `gl1`, `gl3` and `soft`, three
  renderers that were removed, always start Metal, also
  with an old library of theirs beside the binary: the game says so and
  saves the new name, so it is said once, but at every start where an
  `autoexec.cfg` sets the old one. When a library of your own fails to
  load, Metal is started and its name saved. When Metal does not start the
  game ends with a message that says why, for each that was tried, and
  the settings stay as they were. The video menu has no item for the
  renderer. "Another renderer" in this manual is a library of your own.
  The library
  is always one in the directory of the game's binary: a value with a
  path in it (`/`, `\`, `:` or `..`) names no renderer, whoever writes
  it. The iOS build has `metal` linked in, uses it whatever this cvar
  says and leaves the cvar as it is. The menu's renderer settings are
  those of the renderer that runs, not of the name in this cvar.
  A name typed in the console waits for `vid_restart`.
  In the video menu it waits for the next restart that the menu makes:
  where that is an "apply" with another mode or fullscreen, "no, go back"
  brings the old name back too.


## Graphics (settings of the Metal renderer with older names)

The Metal renderer reads these under the names they had before it.

* **gl_zfix**: Sometimes two or even more surfaces overlap and flicker.
  If this cvar is set to `1` the renderer inserts a small gap between
  the overlapping surfaces to mitigate the flickering. This may make
  things better or worse, depending on the map.

* **gl3_colorlight**: When set to `0`, the lights and lightmaps of the Metal
  renderer are colorless (greyscale-only), like in the original soft renderer.
  Default is `1`. It covers the lightmaps, the dynamic lights and the light on
  the models; the light that ray tracing finds by itself (`r_rt_direct`) keeps
  its color, and with `gl1_dynamic 0` a change waits for the next map. Saved
  with the configuration.
  In the menu it applies at once.

* **gl_polyblend**: Toggles the palette blending effect, a.k.a. the
  "flash" you see when getting injured or picking up an item. It is
  also used for looking underwater. Default is `1` (enabled).

* **gl_znear**: Sets the distance to the *near depth clipping plane* of
  the player view. Default is `4`. Reducing it to `3.2` or similar may
  allow some weapon animations to not get 'clipped' by the player view
  (e.g. railgun recoil), at the risk of heavy glitches with some
  hardware / driver configurations.

* **gl_texturemode**: How textures are filtered.

  - `GL_NEAREST`: No filtering (using value of *nearest* source pixel),
    mipmaps not used
  - `GL_LINEAR`: Bilinear filtering, mipmaps not used
  - `GL_LINEAR_MIPMAP_NEAREST`: The default - Bilinear filtering when
    scaling up, using mipmaps with nearest/no filtering when scaling
    down

  Other supported values: `GL_NEAREST_MIPMAP_NEAREST`,
  `GL_NEAREST_MIPMAP_LINEAR`, `GL_LINEAR_MIPMAP_LINEAR`

  In the menu it applies at once.


* **gl1_intensity**: Sets the color intensity. Must be a floating point
  value, at least `1.0` - default is `2.0`. Applied when textures are
  loaded, so it needs a `vid_restart`.
  After a change in the menu the renderer restarts by itself
  when the page is left.

* **gl1_minlight**: Sets the minimum light level on screen. Increasing
  this illuminates darker scenes, at the expense of the atmosphere.
  Possible values go from `0` (default, show the full spectrum of light
  & dark) to `255` (equal to `r_fullbright 1`). Requires `vid_restart`.
  After a change in the menu the renderer restarts by itself
  when the page is left.

* **gl1_overbrightbits**: Enables overbright bits, brightness scaling of
  lightmaps and models. Higher values make shadows less dark. Possible
  values are `0` (no overbright bits), `1` (more correct lighting for
  liquids), `2` (scale lighting by factor 2), and `4` (scale by factor
  4). Applied in realtime, does not need `vid_restart`.
  In the menu it applies at once.

* **gl1_particle_size**: The size of a particle point at a window
  height of 480; it is scaled with the height. Defaults to `40`.

* **gl1_particle_min_size**, **gl1_particle_max_size**: The smallest
  and the largest size a particle point is given after the distance
  attenuation. Default to `2` and `40`. Taken when the renderer starts,
  with point parameters only.

* **gl1_particle_att_a**, **gl1_particle_att_b**,
  **gl1_particle_att_c**: The distance attenuation of the point size,
  `size / sqrt(a + b d + c d^2)` for a distance `d`. Default to `0.01`,
  `0` and `0.01`. Taken when the renderer starts, with point parameters
  only.

* **gl1_particle_square**: If set to `1` particles are rendered as
  squares.

* **gl1_pointparameters**: If set to `1` (default), particles are drawn as
  points whose size shrinks with distance. If set to `0`, particles are
  drawn as small textured triangles instead. Checked when the renderer
  starts, so it needs a `vid_restart`.

* **gl1_stencilshadow**: If `r_shadows` is set to `1`, this makes them
  look a bit better (no flickering) by using the stencil buffer.

* **gl1_flashblend**: With `1`, each dynamic light is drawn as a glowing
  blob instead of being added to the lightmaps of the surfaces it
  reaches. Defaults to `0`.

* **gl1_dynamic**: With `0`, the lightmaps are no longer updated after
  the map is loaded: the animated lightstyles and the dynamic lights
  leave the world as it was built.
  Defaults to `1`.

* **gl1_waterwarp**: Intensity of the "squeeze/stretch" effect on the
  FOV when diving underwater. Can be any floating point number, `0`
  disables it (Vanilla Quake II look). Default `1.0`.


## Graphics (the Metal renderer's own settings)

The native Metal renderer, `vid_renderer metal`, is built on macOS
by `make` and `make ref_metal`, and is linked into the iOS, iPadOS,
tvOS and visionOS builds. It draws the 2D elements, cinematics,
the screen blend and the world's opaque surfaces with their lightmaps,
animated lightstyles, `gl1_overbrightbits` and dynamic lights, the sky
box, the warped water, the translucent and the flowing surfaces, the
brush entities (doors and platforms), the alias models with their
shells, shadows and the view weapon, sprites, beams, the flash
blobs and the particles (`gl1_particle_*`, `gl1_pointparameters`). It takes `r_drawentities`,
`r_lerpmodels`, `hand`, `r_gunfov`, `r_shadows`, `gl1_stencilshadow`
and `gl1_flashblend`, and `gl1_dynamic` (`0` leaves every lightmap as it
was built: no animated lightstyle and no dynamic light), `gl_zfix` and
`gl3_colorlight`. A brush entity drawn translucent (which no map of the
game has) is blended at a quarter, without its lightmap.

A line that only reports what this renderer does (the ray-traced sun's
for a map, a model's MD5 or that it is drawn from its MD2, HDR turned on) is
in the console, on the terminal and in `qconsole.log`, and is not drawn over
the game. The answer to a command, what a setting such as `metal_stats` prints,
and a line that says that something else you set is not done here are drawn, as
every other line of the console is.

* **metal_stats**: When set to `1`, the Metal renderer prints one line
  per screenshot (so per frame the pin harness captures) and one at
  shutdown: frames ended (those without a drawable included), frames
  without a drawable (not presented,
  for example while the window cannot be shown), frames skipped because
  the GPU still held every frame slot, command buffers that failed,
  readbacks, calls to drawing functions it does not implement yet,
  draws and uploads made and skipped, pipeline states (and those made
  after initialisation), its Metal objects still alive, and the sky,
  warped, translucent and flowing surfaces of the last 3D view whose draw
  it refused (a polygon too large for the sky clip, no room in the frame
  ring, a missing texture), the dynamic lights of the last 3D view it left
  out (a position, colour or intensity that is not a finite number or is
  out of bounds), and the entities of the last 3D view it did not draw:
  sprites, beams, null models and models whose draw it refused (a
  position or angle that is not a finite number, no room in the frame
  ring, a missing texture), the particles of the last 3D view it did not
  draw, and translucent brush models whose draw it refused. At shutdown, when a model was drawn
  from its MD5 (`r_md5`), another line counts the animation frames that
  were skinned, used again, dropped and refused, the most skinning of one
  view and the most memory held, each beside its limit, and the models the
  ray-traced scene took from their MD5 or, for want of room, from their
  MD2, and the entities drawn from their MD2 because the frame ring had no
  room for their MD5. When a
  map is loaded it also prints the vertex, index and surface-record counts
  and bytes of the map's retained buffers, and the number of its lightmap
  slices. The
  teardown line with its object counts (devices, queues, views,
  textures, buffers and states: the shader library, pipeline,
  depth-stencil and sampler states) is printed at every shutdown
  regardless. With a MetalFX scaler on (`r_metalfx`) it also prints a
  line on every 60th scaled view and on each view whose history is
  dropped: the mode, the input and output sizes, the reasons for the drop
  and the GPU time of the scaler's pass (the pass then runs in a command
  buffer of its own); `2` prints that line on every scaled view. With any
  value but `0` it also prints, at shutdown, one line on the frames
  presented a second over a window (see `metal_rate_start`), the frames
  that found every present slot held with display sync off, and the frames
  without a drawable (the frames that found every slot held are among
  these, so the two counts are not added).
  Defaults to `0`.
  At shutdown one more line, `ref_metal: menu: N scenes drawn, M frames
  without one`, counts the 3D views drawn behind an open menu and the menu's
  frames that showed the picture of the last one, when a menu was open.

* **metal_rate_start**: The seconds after the first frame ended at which
  the window of the presented-rate line of `metal_stats` begins, in the
  Metal renderer. The first
  frame to end that long after the first frame is the window's first
  sample and the last frame before shutdown its last. A run shorter than
  this has no window. Read once, when the renderer starts. Does nothing
  while `metal_stats` is `0`. Defaults to `1`.

* **metal_lightmap_filter**: How the Metal renderer filters the lightmaps
  of the world. `0` (the default) is the usual bilinear
  filter, and draws what it drew before this cvar existed. `1` filters each
  lightmap sample with a cubic B-spline (four bilinear taps), which
  smooths light gradients and shadow edges and removes the diamond
  pattern the bilinear filter leaves on them. Every tap stays half a
  luxel inside the lightmap of its own face, so light never bleeds in
  from the neighbouring face stored beside it, and the result is never
  brighter than the brightest or darker than the darkest luxel around the
  sample. A face with no lightmap, and the flowing surfaces, are not
  filtered either way. Only `0` and `1` are values: any other value is
  `0`. Saved with the
  configuration; applies from the next frame.

* **metal_2d_sharp**: How the Metal renderer samples the 2D pictures (HUD,
  menus, the console background) that are filtered. `0` (the default) is
  the bilinear filter, which blurs a picture drawn at a large scale. `1`
  draws each texel of the picture as a block with no blur at an integer
  scale, where the result equals nearest filtering, and at a scale that
  is not an integer keeps the blocks and blends one screen pixel across
  the edge between two texels. Pictures on `r_nolerp_list` or drawn with
  `r_2D_unfiltered 1` are already unfiltered and are not changed, nor are
  the cinematics. Only `0` and `1` are values: any other value is `0`.
  Saved with the configuration; applies
  from the next frame.

* **metal_colorspace**: The colour space the Metal renderer tags its
  layer with. `0` (the default) leaves the layer's own colour space, as
  before: the system gives it `kCGColorSpaceSRGB` for this pixel format
  on macOS, and setting `1` and then `0` again restores that value. `1` tags the layer `kCGColorSpaceSRGB`, so the system
  converts the game's sRGB-era colours to the display's profile. Only `0`
  and `1` are values: any other value is `0`.
  Saved with the configuration; applies from the next frame. The
  readback of the frame (screenshots, the pins) is taken before the
  layer's colour space comes into it and does not change. While `r_hdr 1`
  is in force, which sets the layer's colour space, "color space" on the
  menu's page "HDR" ("Video: advanced" on an Apple TV and a Vision Pro)
  is greyed with "set by HDR".
  In the menu it applies at once.

* **metal_hud**: Apple's Metal performance HUD on the Metal renderer's
  layer (`CAMetalLayer.developerHUDProperties`). `1` shows it, `0` (the
  default) turns off a HUD this setting turned on; any other value is
  `0`. A layer the setting never turned on is left as it is, so the HUD
  of `MTL_HUD_ENABLED=1` still shows. Saved with the configuration; applies from
  the next frame, without a restart. The HUD shows the GPU model, the
  resolution and frame timings, so it appears in screenshots the system
  takes of the window and in streams or recordings of it. The engine's
  `screenshot` command and the pins read the renderer's own colour
  target, and pins taken with it on showed no change. The video menu's "performance info" and the
  `perfdisplay_next` command set it together with `cl_showfps`.

* **metal_particle_cap**: How the Metal renderer limits the size of a
  particle point (`gl1_particle_max_size`, 40 pixels by default). `0`
  (the default) is the usual limit, and draws what it drew
  before this cvar existed. `1` scales the limit with the height of the
  3D view (the window's height when the view fills it) like `gl1_particle_size` is scaled, by `height / 480`, so particles
  close to the camera keep the proportions they have at a height of 480
  (at 1440 lines the limit is 120 pixels, at 2880 lines 240). At a height
  of 480 both values are the same. The size is still never above what
  the point style allows (256 pixels for smooth points, 8191 for
  squares). Without point parameters (`gl1_pointparameters 0`) particles
  are triangles and have no limit. Only `1` and `0` are
  values: any other value is `0`. Saved with the
  configuration; applies from the next frame.

* **r_2d_brightness**: The brightness of the menu, the status bar, the
  console and videos in the Metal renderer, apart from the 3D view. `1`
  (the default) leaves them as `vid_gamma` makes them, `1.5` is what the
  earlier default renderer had, `0` is black, `10` the most. Saved with the
  configuration; applies from the next frame.

* **r_pixel_dlights**: `1` (the default) makes the Metal renderer work out
  the light of rockets, muzzle flashes and explosions on walls for each pixel:
  a round, even spot. `0` puts it into the lightmaps, whose points are 16
  units apart, as the game of 1997 did, so the edge of the light has steps. With ray tracing on,
  walls keep the light that it has (`r_rt_shadows` works it out for each
  pixel too). No effect with `gl1_flashblend 1` or `gl1_dynamic 0`, and
  *Retro* (`r_presentation 2`) reads it as `0`. With `0` here and in
  `r_particle_fade` and `r_water_ripple` the picture is close to that of
  the game of 1997. What the three cost on a phone has not been measured. Saved
  with the configuration; applies from the next frame.

* **r_water_ripple**: `1` (the default) makes the picture ripple under water
  in the Metal renderer, in place of the slow
  squeeze of `gl1_waterwarp`, which `0` brings back. The status bar does not
  move. With `gl1_waterwarp 0` there is neither. *Retro* reads it as `0`. Saved with the configuration; applies from the next frame.

* **r_marks**: `1` lets shots leave marks on the walls, floors and ceilings
  of the level in the Metal renderer: a dent for a bullet, a smaller one for
  each pellet of a shotgun, a scorch for a blaster bolt, a small, clean hole
  for the railgun, and a blast mark for a rocket and for a grenade. A
  bullet's dent is that of armour plate: a shallow bowl of bare metal with
  a raised lip and a thin burnt edge, seen by its shading and not by a dark
  colour, and drawn out into a graze along the shot's way when the player's
  own shot came at a slant. The player's machine gun leaves the largest,
  the chaingun a smaller one and a soldier's gun the smallest. A burst in
  one place wears the older dents down under the new ones. Every wall gets
  this mark, stone and wood too: a map does not say what a wall is made
  of. `0` (the
  default) leaves none, and the picture is the one without the setting; no
  look and no graphics preset turns it on, and the video menu has no row
  for it. The marks are drawn in the *Enhanced* and *Ray traced* looks,
  where they take light and shadow as the wall under them; *Stock* without
  a ray-traced effect and *Retro* draw none. A mark is made from a hit the
  server tells the client of anyway, so it works in a network game and in
  a demo, and nothing of it is sent or saved: a loaded game and a level
  entered again start without marks. A mark is cut to the face it is on.
  The sky, water, glass, doors, lifts and other moving parts, monsters and
  the weapon in the hand take none, and a closed door keeps a mark off
  the wall behind it. There is room for 512, where a blast over many small
  faces takes the room of several; a mark fades after two minutes, and the
  oldest fade first when the room runs out. Setting it to `0` removes the
  marks that are there. The
  pictures of the marks are drawn by the program itself (no file is read
  for them). Saved with the configuration; applies from the next shot.

* **r_bloom**: `1` lets what gives light spread a halo of its own colour
  over what is round it in the Metal renderer: a lamp, a lit panel, lava, a
  blaster bolt, a rocket, an explosion, sparks, the bright parts of a sky.
  `0` (the default) is off, and then the picture is the one without the
  pass, byte for byte; no look and no graphics preset turns it on, and the
  video menu has no row for it. Only the looks *Enhanced* and
  *Ray traced* draw it (`r_presentation 1` and `3`, and `r_presentation 0`
  with one of `r_rt_shadows`, `r_rt_sun`, `r_rt_ao` and `r_rt_water` on,
  which is how the graphics presets write *Enhanced*); *Stock* with none of
  them and *Retro* draw as they did, whatever is set here. A larger value
  is a stronger halo, up to `4`. What is only lit spreads nothing, however
  bright it is: a wall, a monster, the player's hand; a view with no light
  source in it does not change. The menu, the status bar, the console and
  text are drawn after it and stay as sharp as they are. With `r_hdr 1` the
  halo is added before the tone map; with `r_metalfx` it is added to the
  scaled picture. A light behind glass, water or smoke has a halo at
  most as strong as what is seen of it. What gives light is drawn a second time into a
  picture of the size that the view is drawn at, with a depth of its own
  (118 MB of memory at 5120x2880, 177 MB with `r_hdr 1`, a quarter of it
  with a MetalFX scaler at 1/2), and the halo is made of small pictures
  (8.6 MB there). Saved with the
  configuration; applies from the next frame.

* The Metal renderer takes over what a player had set for the renderer
  `gl3` of an earlier version, once (`vid_gl3_taken`), the first time the game
  is started with Metal, not at a `vid_restart`: `gl3_particle_size` and
  `gl3_particle_square` as `gl1_particle_size` and `gl1_particle_square`,
  `gl3_particle_fade_factor` as `r_particle_fade`, `gl3_intensity` as
  `gl1_intensity`, `gl3_intensity_2D` as `r_2d_brightness`, `gl3_usefbo` as
  `r_water_ripple` (so a player who had the effect off keeps it off). Only values that
  the player had changed, and none that is set for Metal already.

* **vid_gl3_taken**: `1` once the Metal renderer has taken over the settings
  of the renderer `gl3` (above), whether there were any or not; `0` (the
  default) before that. With `1` they are never taken again, whatever an
  earlier version that shares the file or an `autoexec.cfg` sets. Set it to `0` to have it
  done again at the next start with Metal. Saved with the configuration, so
  each game directory that has a `config.cfg` of its own has it done once for
  that file, when the game starts there; a file without the line that is
  loaded by a change of `game` in a running game goes on with the settings
  that run, and with their `1`, and its `gl3_` settings are lost when it is
  saved. To keep them, start the game once with `+set game <directory>`. `resetall` and "reset to defaults" leave it as it
  is. A server's line may not set it (it is player-only, as `nextserver` is).

* **r_particle_fade**: Gives the round particles of the Metal renderer a
  soft edge: blood, smoke and sparks look like puffs and not like discs.
  It is how fast a particle fades towards its edge; `1.2` (the default) is the
  look of the earlier default renderer, a higher value a harder edge. `0`
  is a hard edge; above `100` it is `100`. Not with
  `gl1_particle_square 1` or `gl1_pointparameters 0`, and *Retro* reads it as `0`. Saved with the
  configuration; applies from the next frame.

* **r_detail**: A trial: a wall shows its material up close: bare metal with
  fine scratches, crusted rust with a few pits, worn rivets and clean seams,
  which take the light from the side it comes from. `0` (the
  default) is off, `1` on. Twenty-five textures have it: of `e1u1` `metal2_1`,
  `metal2_4`, `metal3_2`, `metal3_3`, `metal3_5`, `ggrat4_1`, `ggrat4_2`, `grate1_1`,
  `grate1_2`, `grate1_4`, `grate2_2`, `grate2_5`, `grate2_7`, `grnx2_7`, `floor3_1` and
  `rocks19_1`, of `e2u3` `metal2_2`, `metl10_2`, `metl5b_1`, `lead1_2`, `blum12_1`,
  `blume6_2`, `green3_3`, `floor1_6` and `floor2_7`. The grates
  have room between their bars, holes are deep, the floor plates have
  grooves, and the rock is broken into faces. A texture has it only with the original game's picture or one that
  `upscale_textures` made from that: a mod's own picture of that name is drawn
  as it is. Only the looks *Enhanced* and *Ray traced* of the Metal
  renderer have it; the others read it as `0`. It is made by the game's own
  code, when it is first on in a level. Each
  panel of the wall and each rivet differs from the next. The detail fades with
  the distance, but how rusty, light and warm a panel is does not. Like the settings below it applies from
  the next frame and is not saved.

* **r_detail_color**: With `r_detail 1`, how strongly the material changes the
  wall's colour, `0` (not at all) to `4`. The default is `1`. The differences from
  panel to panel are not part of it.

* **r_detail_bump**: With `r_detail 1`, how deep the crust, the pits and the
  scratches look, `0` (flat) to `4`. The default is `1`.

* **r_detail_shape**: With `r_detail 1`, how deep the large shapes of the wall
  look, its rivets, its seams and the edges of the rust, `0` (as painted, and
  flat) to `4`. The default is `1`.

* **r_detail_shine**: With `r_detail 1`, how strongly the bare metal shines,
  `0` (not at all) to `4`. The default is `1`. In *Enhanced* lights leave
  highlights on it that move with the view; in *Ray traced* that of
  `e1u1/metal2_1` also mirrors the room, blurred, and the other walls have a
  faint shine alone. Rust hardly shines, and far away nothing of it is left.

* **r_detail_scale**: With `r_detail 1`, how fine the material is: `1` (the
  default) has 8 of its texels for each of the wall's, `2` has 16. Above
  `4` it is `4`; `0` turns the detail off.

* **r_particle_soft**: `0` (the default) is the picture as it was. `1`
  makes the blended sprites of the Metal renderer (an explosion's) fade
  where they meet a wall or a floor, in place of a hard line, and makes
  the particles of smoke, dust and blood as bright as the light of the
  place they are in; sparks, bolts, fire and every other particle that
  glows stay as bright as they are. With `r_rt_adapt` the light of the
  place is as much brighter or darker as the view's. The grey glitter of a teleport has
  the smoke's colours, cannot be told from it and takes the light too. The particles themselves, a few
  pixels each, do not fade at a wall. Only in the looks *Ray traced*
  (`r_presentation 3`) and *Enhanced*: that is `r_presentation 1`, and
  also `0` with one or more of `r_rt_shadows`, `r_rt_sun`, `r_rt_ao` and
  `r_rt_water` on, which is how the menu and the presets write it. `0`
  with none of them, *Stock*, and *Retro* never have it, whatever is set.
  No preset turns it on and no menu has it. The
  count, size, colour and life of the particles are the same either way.
  Saved with the configuration; applies from the next frame.

* **r_refract**: `0` (the default) is the picture as it was. `1` makes
  the water and the glass of the Metal renderer bend what is behind
  them: the floor of a pool is seen where the bent ray meets it and
  moves with the water's own waves, and a pane seen at a slant shifts
  what is behind it a little. Seen from above the rim of a pool is
  clearer than before, and deep water takes light and colour away; at
  a slant the water's own face, its foam and what it mirrors are as
  before, and shallow water bends less. In *Ray traced* the water then
  mirrors by the angle, a little seen from above and nearly all along
  the surface, and what shines, a lamp or a lit sign, is seen in it
  from every angle; in *Enhanced* the mirror is `r_rt_water`'s as
  before. Only in the looks *Ray traced* (`r_presentation 3`) and
  *Enhanced*: that is `r_presentation 1`, and also `0` with one or more
  of `r_rt_shadows`, `r_rt_sun`, `r_rt_ao` and `r_rt_water` on, which is
  how the menu and the presets write it. `0` with none of them, *Stock*,
  and *Retro* never have it, whatever is set. It needs a GPU of Apple's
  own design; on another the engine's log says once that it is off. No
  preset turns it on and no menu has it. Saved with the configuration;
  applies from the next frame.

* **r_burst**: `0` (the default) is the picture as it was: the explosion
  of a rocket, a grenade or a barrel is the game's own model, a ball of
  264 faces with a painted skin. `1` draws fire and smoke in its place
  in the Metal renderer: a flash that is white in its middle, then a
  torn ball of fire with a hot core that burns for about 0.9 seconds,
  then dark smoke with fire in its clefts that thins and is gone, with
  no edge of a polygon and no two alike; a grenade's rises as a column
  with a cap. It stands where the game's model stands and lasts as long,
  frame for frame. At no moment is it denser than the model, and it
  thins to nothing at its outline, but the outline is its own and mostly
  wider than the ball: it hides a little more at the sides. The light an
  explosion throws, its sparks and its sound are the same either way,
  but sparks in front of the fire are under it. Water that mirrors
  (`r_rt_water`) mirrors the fire too, the first four explosions of a
  view: a still pool as a clean picture, moving water as streaks and
  patches of the fire's colour, drawn out toward the eye and broken by
  the ripples, and brighter the flatter the water is seen. Polished
  metal shows an explosion by the gleam of its light, as without the
  setting; the fire's picture is not in it. Only in the looks *Ray traced* (`r_presentation 3`) and
  *Enhanced*: that is `r_presentation 1`, and also `0` with one or more
  of `r_rt_shadows`, `r_rt_sun`, `r_rt_ao` and `r_rt_water` on, which is
  how the menu and the presets write it. `0` with none of them, *Stock*,
  and *Retro* never have it, whatever is set. The blaster's small burst
  and the BFG's keep their own pictures, and so does a mod's own model
  under the game's name: the fire takes the game's own file alone. Two
  explosions in view are drawn from the farther to the nearer, and one
  before water or glass is drawn over it. While the fire stands in for
  the model, no mirror shows the explosion. No preset turns it on and no
  menu has it. Saved with the configuration; applies from the next
  frame.

* **r_screens**: A trial: in the look *Ray traced* a monitor of the first
  two units is dark glass with a display that shines by itself. `0` (the
  default) is off, `1` on. The text or the picture on a screen is as bright
  in a dark room as in a bright one, and `r_bloom` gives it its halo; the
  glass round it is nearly black, with a cool trace of the game's picture
  left in it; the frame is lit by the room as before. Only the screens of a
  list in the renderer have it (`docs/runbook/TASK449.md`), and only the
  original game's picture of one, or one that `upscale_textures` made from
  that: a mod's own picture of that name is drawn as it is. A screen that
  the map draws see-through stays as it is too. The other looks read it as
  `0`. It applies from the next frame and is not saved.

* **r_screens_sharp**: A trial: with `r_screens 1` in the look *Ray traced*,
  the display of such a monitor is sharp when one stands before it. `0`
  (the default) is off, `1` on. Where the game's picture has a row of lit
  texels that stands for a line of text, there is a row of small signs in
  the same colour and of the same length, which give the light that the
  texels gave (a row that is all white gives about three quarters of it); a
  bar, a plan, a map or a crest is the same one with a clean outline, and a
  chart of shaded blots stays as blurred as it was; the display has a fine
  raster of lines and a few dead spots. A sign is drawn while its strokes
  are wider than a pixel and a half, and from there on, and from afar, a
  screen is drawn as `r_screens` alone draws it. The larger pictures are made from the player's own game files
  when the screens are first seen with the setting on, up to 40 MB of them
  in a map (`docs/runbook/TASK452.md`). Without `r_screens` and in the
  other looks it reads as `0`. It applies from the next frame and is not
  saved.
* **r_material**: A trial: in the *Ray traced* look of the Metal renderer
  each wall takes the lamps' light by what it is made of. Bare metal,
  painted metal, pipes, grates and worn floors get highlights that move
  with the view, wide on a rough surface and narrow on a smooth one; the
  worn, lighter places of a wall shine more than its rust, its moss and
  its dirt, and what shines is a little darker beside its highlight.
  On bare metal, pipes and grates a highlight has the metal's own colour:
  a light speck of the picture does not shine towards white.
  Concrete hardly shines; rock, flesh, wood and a texture whose name is in
  no family stay as they are. `0` (the default) is off, `1` is on, and a
  value up to `2` makes it stronger. The class comes from the texture's
  name, by a table of name families in `rm_material.c`; with
  `developer 1` the log has a line `r_material: <texture>: <class>` for
  each wall texture of a level, at the first view with the setting on. The
  wall that `r_detail` gives detail of its own keeps that. `r_detail_shine`
  scales the highlights. The shine fades between 600 and 1200 units from
  the eye, and it sends no ray. The other looks read the setting as `0`.
  It applies from the next frame and is not saved.

The `r_metalfx*` cvars choose the MetalFX upscaler of the Metal
renderer's 3D view (decision 0011), a development option for comparing
the scalers. The 3D view is drawn at a smaller size and MetalFX scales it
to the view's rectangle (the whole window at the full screen size); the status
bar, the menus and the console are drawn after it at the window's size.
With every mode off (the default) nothing of MetalFX is made and the
picture is the same as before these cvars existed.

The video menu has a row for each of them: "MetalFX..." on the video page
turns the best scaler of the GPU on, and off; the page "MetalFX" behind it has
the "scaler" and the "3D resolution", its scale; and
the denoiser is on the page behind "ray tracing...", "Ray tracing". That page
has "amounts..." for the numbers of the effects and "reset ray tracing", which asks first and then puts every row of the page and of
its amounts back to its default. No item is hidden: one
that the renderer that runs or the GPU does not have is greyed out, cannot be
changed, and shows the reason in the status bar when the cursor is on it.
The items write their cvars at once, and the renderer takes them at the next
frame, but for "color intensity" and "minimum light" on "Video: advanced",
for which it restarts when the page is left. A scaler mode that
`r_metalfx_modes` lacks is
marked `(n/a)` and skipped.

With the Metal renderer the 3D view behind an open menu is a still picture,
in a network game too, where the game itself goes on. So the effects that are
turned on are not drawn again for each frame of a menu. The view is drawn anew when a
setting that alters the picture changes, a moment (0.15 seconds) after the last
key or touch, and again when the window changes its size or turns. A scaler
or a denoiser needs several pictures to settle, so with one the view gets
clearer over the next 32, which wait while the menu is used. The picture is of
one moment with all that was on the screen then: a flash of damage or the tint
of being under water stays in it until the view is drawn anew. In a network game
a new `fov` shows when the server has answered. In a paused game a new `fov`,
or the field of view that a new window shape gives, shows when the menu closes. A timed demo and
"measure speed" draw every frame.

Under "3D resolution" the page says the size the 3D view is drawn at and the size
it is shown at, in pixels: "drawn at 1280x720, shown at 2560x1440", or
"drawn and shown at 2560x1440" where nothing is enlarged. The sizes are those of the frame behind the menu, so a change
of the scale or the scaler shows as soon as the view is drawn anew (above), and one that waits for a restart
shows after it. Without a map there is no 3D view, and the line says so.
With the debug cvar `r_norefresh 1` the line keeps the last view's size. On a
Mac with an `r_mode` below the window's pixels the frame itself is enlarged
again on its way to the screen, and the line does not say so.

* **r_hdr**: The Metal renderer's high dynamic range output. `0` (the
  default) draws as before, in 8 bits, byte for byte. `1` draws the
  frame into a 16-bit floating-point target and shows it on a layer in
  extended linear sRGB with extended dynamic range on, so the parts of
  the picture the 8-bit target clipped above white are kept: the sums of
  additive effects and, on surfaces, the light of the ray-traced effects
  (the sun of `r_rt_sun`, the dynamic lights of `r_rt_shadows`, the AO of
  `r_rt_ao` over a bright lightmap, and all of the world's light in the
  *Ray traced* presentation, `r_presentation 3`). Without a ray-traced
  effect a surface is at most white, as at `0`; so are a traced model's
  colour and what the water reflects. Where a ray-traced light on a
  surface passes `1`, the brightest a lightmap gets, the surface is
  brighter than at `0`, also where its colour stays below white: `0` cuts
  the light to `1` before the texture darkens it, and `1` does not, so
  this shows on a display without extended range too. Everything else at
  or below white looks as it does at `0`. What is above white is rolled
  off to the peak in force (`r_hdr_peak`, held to the display's headroom)
  by a tone map at the end of the 3D view, before the HUD and the
  console, which stay at SDR white; the hue of a bright pixel is kept. On
  a display without extended range, or while the renderer has no headroom reading, the
  peak is `1.0` and the frame is shown clamped at SDR white. The
  MetalFX scalers (`r_metalfx`) run on the 16-bit colour as well, before
  the tone map; a scaler the GPU will not make in 16-bit colour is off
  with one line, and the view is stretched as without one. A live change
  prints one line, which is drawn over the game only when it says `shown at
  SDR` or a pipeline failed: `off`; or, on a display with extended range (a
  potential headroom above SDR white), `on` with the peak in force,
  `r_hdr_peak` and the display's headroom now and its potential (macOS
  raises the headroom now from `1` once the layer is on screen, so the
  peak in force at the switch may still be `1.00`); or, without, `on,
  shown at SDR` with the reason (no headroom reading, or no extended
  range) and no peak. Under the *Retro*
  presentation (`r_presentation 2`) it has no effect (the cvar keeps its
  value, and the console says so once when it is set). The readback of the
  frame (screenshots, the pins) is the picture clamped to white, in 8
  bits. Only `0` and `1` are values: any other value is `0`. When the
  device cannot build a pipeline of the 16-bit path it says so with one
  line, the frame that needed it is not shown, and `1` draws as `0`
  until the next renderer start (`vid_restart`), which tries the 16-bit
  path again. Saved with the configuration; applies from
  the next frame. `metal_hdr_info` prints the layer's state.
  In the menu it applies at once, with "HDR..." on the video page, which also opens
  the page "HDR" with the peak and the color space;
  a saved set (`rt_preset`) and the A/B toggle (`rt_ab`) hold it with the
  other tuning settings. An Apple TV and a Vision Pro do not have the
  item: the game reads no headroom there. Elsewhere it is always shown,
  and greyed with its reason where it does not apply: another renderer
  ("HDR is a Metal renderer feature"), the *Retro* presentation ("Retro
  is a 16-bit SDR look"), no headroom reading (`r_hdr_headroom` below
  `0`: "the display's headroom is unavailable") and a display whose
  headroom is `1` or less ("this display has no HDR").
  The console takes `r_hdr 1` where the item is greyed.

* **r_hdr_headroom**: The display's potential headroom as the Metal
  renderer reads it from the screen its window is on (on macOS the
  screen's potential extended dynamic range, on iOS and iPadOS 16 its
  potential EDR headroom), a multiple of SDR white, for the video menu's
  HDR items: `1` is a display without extended range. `-1` while the
  renderer has no reading (no screen found; always on Apple TV and
  visionOS). Set by the renderer
  each frame its reading differs (the window may move to another
  display), so a value set here lasts until the next frame; it changes
  no picture, only which items the menu greys and whether the Quality
  preset turns HDR on. For that a server's line may not write it (it is
  player-only, as `r_gpu` is). Not saved.

* **r_hdr_peak**: The peak brightness of `r_hdr 1`, as a multiple of SDR
  white: `4` (the default) to show highlights up to four times as bright
  as white. Held to `1` to `16` (a value outside is taken as the bound),
  and each frame to the display's current headroom, so the peak in force
  is never above what the display can show; with no headroom (or none
  read) it is `1`, SDR white. A live change while `r_hdr 1` is in force
  prints `r_hdr`'s line: the peak in force on a display with a potential
  headroom above SDR white (the peak may still be `1.00` while the
  headroom now is `1`), else that the frame is shown at SDR and why.
  The Metal renderer only; no effect while `r_hdr` is `0` or under the
  *Retro* presentation. Saved with the configuration; applies from the
  next frame. `metal_hdr_info` prints the peak in force. The
  "HDR peak" slider of the menu's page "HDR" (a Mac, an
  iPhone or an iPad; an Apple TV and a Vision Pro have no such page) sets it live
  from `1` to `16` in steps of `0.5` and shows the display's headroom in
  the status bar; it is greyed with "HDR is off" while `r_hdr` is not
  `1`, and with `r_hdr`'s reasons. Held by a preset and the A/B toggle.

* **r_md5**: When set to `1`, the Metal renderer draws the re-release's
  MD5 models in place of the 1997 MD2 models, from the files
  `import_md5` copies into the write directory. A model
  `models/<x>/tris.md2` is drawn from `models/<x>/md5/tris.md5mesh` and
  `tris.md5anim` when both are there and are accepted, the animation has
  at least the MD2's frames, the model fits one alias draw (16384
  vertices, 16384 triangles) and the md5 directory holds a `.png` or
  `.tga` of the MD2's first skin's name. The tank commander's two skins
  are `cskin` and `cpain` there. A `tris.md5scale` beside them
  hides the parts the MD2 hides in some frames (the flyer's blades, the
  heads and arms shot off); a broken one keeps the MD2.
  Otherwise the model is drawn from its MD2, and the console says why in
  one line per model; a model whose MD5 loads also gets a line, and one
  more when it is first drawn from it.
  The re-release's MD5 is taken only for an MD2 of the original game, its
  demo, its patch and the three official packs with the skins they have
  there, told by the files' sizes and checksums: a mod's or a player's own
  MD2 of the same name is drawn itself, and so is the game's MD2 with a skin
  of somebody's own, a `.pcx` or, with `r_retexturing 1`, a `.tga` or `.jpg`
  in its place. An MD5 that is not the re-release's, by its mesh, its
  animation or an image, is taken for any MD2
  ([Which models](020_installation.md#the-models-of-the-re-release)). A
  player's own skin keeps the MD2 model. The MD2 still gives the model's
  bounding box. The ray-traced effects see the shape that is drawn: an MD5
  casts its own shadow. In a frame with no room for another MD5 (many
  large models at once, far past the game's own) a model is drawn and
  traced from its MD2 for that frame; the console says so once a map, at
  the first, and `metal_stats 1` counts them. The
  `_glow` images that come with the MD5 skins are drawn in the Enhanced
  and Ray traced looks when `r_md5_glow` is set. Each frame is
  drawn in its MD2 frame's pose, where the MD2 has it: poses the re-release
  moved are moved back. A few frames still hold another pose or lack a
  part (four of the parasite's, and the ETF rifle in the hand), and a hit
  is decided by the server's box, which does not change. An import made
  before `import_md5` copied `.md5scale` files draws the hidden parts, and
  the console says once to run it again.
  Defaults to `0`. The first start that finds
  *rerelease/baseq2/pak0.pak* in the game folder sets it to `1`, over a
  saved `0` too, but not over one of the command line; it does so once
  (`cl_md5_given`). With such a folder and any value but `0` each start
  copies the models that are missing; with `0` none does
  ([The models of the re-release](020_installation.md#the-models-of-the-re-release)).
  Read when a model loads, so a change applies after
  `vid_restart` (or on the next map for a model not yet loaded). Saved
  with the configuration.
  In the menu it is "fine models" of "Textures and models".
  In the menu it applies when the page is left, as with a graphics preset
  that changes it.

* **r_md5_glow**: Off (`0`) by default; no look, preset or menu item sets
  it. When it is above `0`, with `r_md5 1`, in the Enhanced and Ray traced
  looks (Enhanced also as the menu writes it: `r_presentation 0` with one
  of `r_rt_shadows`, `r_rt_sun`, `r_rt_ao` and `r_rt_water` on), the
  parts of a detailed model that its artists marked as giving light (a
  visor, a lens, the cells of an energy weapon) keep their colour in the
  dark. The marks are the pictures `<skin>_glow.png` (or `.tga`) that
  `import_md5` copies beside the MD5 skins: a picture's alpha says where,
  its colour what. The colour is added on top of the model's light and
  lights nothing around it. The value is the strength, from `0` (off, the
  picture as without them) to `1`; a larger value is `1`. A
  skin with no such picture, or with one that does not load or is not the
  size of the skin, is drawn as without, and the console says so in one
  line per skin when the model loads. A shell, a full-bright or see-through
  model, and a model the goggles draw red show none; the model inside a
  shell keeps its lit parts. The
  Stock look without such a layer and the Retro look never draw them, nor does a model drawn from its
  MD2. The pictures are read when a map starts, so turning it on from `0`
  applies on the next map, or after `vid_restart`; the strength, and off,
  apply at once. Saved with the configuration.

* **r_skin_detail**: Off (`0`) by default; no look, preset or menu item
  sets it. A trial on the weapon in the hand, whose skin has one texel
  for many pixels of the screen. Above `0`, in the Enhanced and Ray traced
  looks, the ten weapons other than the railgun are drawn from a finer
  pair of pictures, four times the skin's size, made when the model
  loads from the skin's painting and the model's own shape: edges that
  stand out are worn to the bare metal, with chipped paint; corners are
  darker; bare metal has a brushed grain and fine scratches, paint a cast
  grain; and all of it takes the light as slopes, with a highlight on
  bare metal that moves with the view. The painting's own marks and each
  part's colour stay. The hand, the arm and a sleeve are drawn as ever,
  and so are a weapon's lit parts with `r_md5_glow`. The railgun's skin
  is read smoothed, with steeper borders, a grain and slopes from its
  painting alone, its lit parts too. All of it is made on this machine,
  from the player's own picture, the model and the program's own noise.
  The value scales the slopes and the highlight: `1` is the trial's
  look, `2` the most. With the models of the re-release the ten finer
  skins take 128 MiB of graphics memory and about half a second when a
  level loads. Only the game's own pictures get it, that of 1997 and the
  re-release's, known by every texel: a mod's repaint, a copy that
  `upscale_textures` made or the picture under another palette is drawn
  as ever, and with `developer 1` the console says so when it loads. The
  Stock and Retro looks never draw it. The pictures are made when a
  model loads, so turning it on from `0` applies after `vid_restart`;
  the strength, and off, apply at once. Saved with the configuration.

* **cl_md5_given**: `1` once a start has found the models of the re-release
  beside the game and switched `r_md5` on (above); `0` (the default) before
  that. With `1` no start changes `r_md5` again, whatever it is. A start with
  `-portable` or with a mod looks for nothing and leaves it as it is. Set it
  to `0` to have it done again at the next start. Saved with the
  configuration. `resetall` and "reset to defaults" leave it as it is. A
  server's line may not set it (it is player-only, as `nextserver` is).

* **r_metalfx**: The scaler. `0` (the default) is none. `1` is
  `MTLFXSpatialScaler`, which scales the colour of each frame on its own.
  `2` is `MTLFXTemporalScaler`, which also takes the depth, how far each
  pixel moved and a sub-pixel jitter of the view, and keeps a history
  across frames. `3` is `MTLFXTemporalDenoisedScaler`, which also takes
  the G-buffer's normals, a roughness and the diffuse and specular albedo
  (the world, the models and the water are diffuse: roughness `1`,
  specular albedo `0`) and replaces the accumulation and the bilateral
  pass of `r_rt_temporal`; it runs while a ray-traced effect is on, and
  with none it runs as `2` and says so (`r_rt_denoiser 2` reads `3`).
  With `r_rt_sun` alone, on a GPU with ray tracing, it says so once a map
  is loaded, if that map has too little sky for the sun.
  A mode
  the GPU lacks is set back to the best mode below it that the GPU has,
  with a line in the console (`r_metalfx_modes` says which it has). A
  fraction is cut to the whole number below it, a value above `3` counts
  as `3`, and a negative value or one that is not a finite number as
  `0`. The history is dropped on a map load, a `vid_restart`, a frame
  drawn without the world, a change of the mode, of `r_metalfx_scale` or
  of the view's rectangle (the screen size, the window's size), and when the
  view moves more than 256 units at once (a teleport or a camera cut,
  the distance the client itself does not smooth), and when a ray-traced
  effect becomes active (its `r_rt_*` switch is on and the effect can run) after a scaled
  view with none; a
  change of `fov`, the player-setup menu's model, an effect kept on and
  an effect turned off do not drop it. `metal_stats` and `r_rt_stats`
  name these reasons as `first`, `mode`, `size`, `rect`, `cut` and
  `effect`. With a scaled view the
  limit of a smooth particle point (256 pixels) is in the smaller view's
  pixels, so a particle above 256 pixels of the window is drawn smaller
  than without a scaler; this needs `gl1_particle_max_size` above 256.
  Under `r_hdr 1` the scaler takes and gives 16-bit floating-point
  colour (the spatial scaler in its HDR mode), and a change of `r_hdr`
  makes it anew in the new format, without its history; a GPU that will
  not make it in that format leaves the scaler off with one line.
  The Retro and Ray traced presentations read it in place of your value
  without writing it (`r_presentation`): Retro as `0`, Ray traced as `2`
  while the view is scaled down, `0` on a GPU without the temporal scaler.
  Saved with the configuration; applies
  from the next frame.
  In the menu it applies at once.

* **r_metalfx_interp**: Frame generation with `MTLFXFrameInterpolator`,
  a development option. Frame generation is not built yet: on every GPU
  `1` is set back to `0` with a line in the console (on a GPU without the
  interpolator the line says so). Defaults to `0`. Saved with the configuration.
  The menu has no row for it.

* **r_gpu**: Read only, set by the Metal renderer when it starts: the
  number of the highest Apple GPU family that the GPU supports, and its
  name, for example `11 Apple M6`. The graphics presets pick by it how much
  the GPU is expected to draw (`vid_preset_saved`). A value written to it is
  put back, and a server's line may not write it (it is player-only, as
  `nextserver` is). A server you play on can read it, as it can most cvars.
  Under another renderer it is not set. Not saved with the
  configuration.

* **r_metalfx_modes**: Read only, set by the Metal renderer when it
  starts: the modes the GPU supports (MetalFX's `supportsDevice:` for each
  scaler and for the frame interpolator), as the sum of `1` (off, always
  there), `2` (`r_metalfx 1`), `4` (`r_metalfx 2`), `8` (`r_metalfx 3`)
  and `16` (the frame interpolator). The menu uses it to grey out what the
  GPU lacks, and to pick what a graphics preset sets. A value written to it
  is put back, and a server's line may not write it (it is player-only, as
  `nextserver` is). `1` where MetalFX is missing; under another renderer it
  is not set.

* **r_metalfx_scale**: The size the 3D view is drawn at with a scaler, as
  a fraction of the view's rectangle, width and height alike. `0` (the
  default) picks the GPU family's default: 1080 lines on Apple GPU family
  9 and later (M3 and later), 720 lines below, as a fraction of the
  view's height. Any value is kept between `1/3` (the largest ratio the
  scalers take, lower where the GPU reports a smaller one) and `1`, and
  each side is rounded up, so the view is never scaled by more than that
  ratio; at `1` the view is drawn at full size and the scaler still runs. A
  negative value or one that is not a finite number counts as `0`. Saved
  with the configuration; applies from the next frame. A preset
  (`rt_preset`) and the A/B toggle (`rt_ab`) hold it; a preset saved before it
  was held loads with the current value kept.
  In the menu it applies at once.

* **metal_view_size**: Read only, set by the Metal renderer: the size the
  last 3D view was drawn at and the size it was shown at, in pixels, as
  `1280x720 2560x1440`. The second is the view's rectangle in the frame,
  which `r_mode` and `viewsize` set; the two are the same where the view is
  not enlarged, and with a scaler they are the input and the output of its
  `metal_stats` line. On a Mac with an `r_mode` below the window's pixels the
  frame is enlarged again on its way to the screen, which is not in it. The
  line of the menu's page "MetalFX" is made from it. A value written
  to it is replaced as the next view is drawn; `r_norefresh 1` draws none.
  Empty before the first map; not saved. Not set under another renderer.

* **r_presentation**: The Metal renderer's presentation, the look of the
  whole picture, as one number. In the menu it is "ray tracing..." of the
  video menu: "off" and "effects" write `0` and the five switches
  (`r_rt_shadows`, `r_rt_sun`, `r_rt_ao` and `r_rt_water`, on for
  "effects", and `r_rt_gunshadow`, off in both), which show in the next frame unless
  "all light" or "Retro" is what runs; "all light" writes `3`, and the renderer
  restarts by itself when the page is left, as it does on the way back from "all light" or "Retro". With other switches the row
  says "some effects", a choice that then stays in the list until you quit or choose "reset ray tracing", whatever sets the switches
  after it, a graphics preset too, and brings those switches back; "all light" leaves them as you had them.
  With `2` it says "Retro", which cannot be chosen there. An old `1` reads
  "effects", and the first switch that is moved in the menu writes it as
  `0` and the switches that it had on. The console, the log and this
  manual call the numbers *Stock*, *Enhanced*, *Retro* and *Ray traced*; the
  menus say "off" for *Stock*, "effects" for *Enhanced* and for *Stock* with
  the effects switched on, and "all light" for *Ray traced*. `0` (the default) is *Stock*: the
  renderer as it is, each `r_rt_*` effect switch doing what it is set to.
  `1` is *Enhanced*: the stock light and the ray-traced effects,
  `r_rt_shadows`, `r_rt_sun`, `r_rt_ao` and `r_rt_water` read as `1`
  while every other setting (`r_rt_ao_scale`, `vid_gamma` and the rest)
  keeps its own value. A presentation is an overlay: it writes no other
  cvar, so the configuration keeps your own `r_rt_*` values, and `0`
  brings them back. *Stock* and *Enhanced* draw the three effects
  `r_pixel_dlights`, `r_particle_fade` and `r_water_ripple` as they are set,
  and they are on by default. `2` is *Retro*, the look of a 16-bit 3dfx
  Voodoo-class board: after the world and the models, the 3D view is
  quantized to RGB565 (5, 6 and 5 bits) with a 4 x 4 ordered dither,
  through the output filter of a board (`r_retro_filter`) and one gamma
  curve (`r_retro_gamma`); the 2D layer stays stock and
  no fog is drawn. `vid_gamma` is a part of that curve here, not of the
  textures, so the brightness slider acts on the 3D view as in the other
  presentations and the 16-bit colours stay the same at each setting. The textures are uploaded as such a board stored
  them: opaque ones in RGB565, ones with alpha in ARGB4444, both
  dithered, in the usual 8-bit textures. The sides of walls, skins and
  sprites are powers of two, rounded down, and at most 256, resampled as
  id Software's own code did it on such a board, so some skins are softer than
  in the other presentations. The textures are
  sampled with bilinear magnification and the nearest mip level, with no
  anisotropy, in place of `gl_texturemode` and `r_anisotropic`, which keep
  their values. In a window taller than 480 lines the frame's 3D layer
  is drawn as if the window were 480 lines tall, at the window's
  aspect (a view smaller than the window, at `viewsize` below 100, is
  drawn at the same fraction of those 480 lines), quantized there, and
  enlarged to its rectangle with a bilinear blit. Retro reads
  `r_rt_shadows`, `r_rt_sun`, `r_rt_ao`, `r_rt_water`, `r_rt_gunshadow`
  and `r_metalfx`, and `r_pixel_dlights`, `r_particle_fade` and
  `r_water_ripple`, as `0` (no cvar is written, and the menu greys those rows, "Retro does this itself"), so no
  ray-traced layer and no MetalFX scaler runs. The player model of the menu is quantized at the window's size, and the
  filter and the curve act on the grey behind it too. The pictures
  of the 2D layer are not changed. It needs no ray tracing and runs on
  every device. `3` is *Ray traced* (RT-primary), on a device that
  traces rays: the lightmap is off at the visible world surface, and in
  its place each lightmapped world pixel takes the direct light of the
  map's own light entities (`r_rt_direct`), one shadow ray a light,
  scaled by one exposure (`r_rt_direct_exposure`). It reads
  `r_rt_direct` and `r_rt_water` as `1` and `r_rt_shadows`, `r_rt_sun`
  and `r_rt_ao` as `0` (the AO pass does not run: the bounce takes its
  place). Beside the map's lights it adds the sky light
  (`r_rt_direct_sky`, one ray a pixel that returns the sky's colour where
  it reaches a sky face) and the sun (one ray a pixel toward
  `r_rt_sun_angles` or the map's line of `scripts/rt/sun-angles.txt`,
  at `r_rt_sunscale`) and one bounce of indirect light
  (`r_rt_direct_bounce`, one ray a pixel that reads the stock lightmap
  where it lands); the sky light and the bounce are one ray a pixel each, so
  they are noisy raw, and while `r_rt_temporal` is above `0` the light is
  accumulated over frames and smoothed by a 5 x 5 filter on the world's
  pixels (see `r_rt_temporal`; TASK190 and TASK191); the traced model
  pixels are accumulated but not filtered. Ray traced
  also reads `r_metalfx` as `2`, `MTLFXTemporalScaler`, while the 3D
  view's internal size (`r_metalfx_scale`, whose value stays yours) is
  below its own; at the view's own size (a scale of `1`, or the default
  in a 3D view no taller than the GPU's default rows: a small window, or
  `viewsize` below `100` shrinking the view to those rows or fewer) the
  mode runs no scaler of its own and `r_metalfx` is yours. The player
  model of the menu's player setup, drawn over the world, keeps the
  world view's value. On a GPU without the
  temporal scaler it reads `r_metalfx` as `0`, never as the spatial
  scaler, and says so at start-up and at `vid_restart` (`ref_metal:
  presentation: ray traced: r_metalfx reads 0 (off): no MetalFX temporal
  scaler on this device`); while a development view of an effect it
  runs (`r_rt_direct_show` or `r_rt_water_show`) is asked for it reads
  `0` too, so the view is drawn unscaled. The row "scaler" of the
  menu's page "MetalFX" is then greyed with
  the value in use ("all light uses temporal", "off: no
  temporal scaler on this GPU", or, with the water chosen in "debug view" of
  "Video: advanced", "off: the debug view is drawn unscaled"). The menu does
  not see the 3D view's height and counts the default scale as below
  it, so in a small window or at a `viewsize` that shrinks the view to
  the default rows or fewer it says "temporal" while `r_metalfx` is
  yours; nor does it see `r_rt_direct_show`, which has no menu row.
  Models, the sky,
  water, particles and the 2D layer stay stock. In the menu "ray tracing..." is
  greyed "this device traces no rays" on a device without ray tracing, and
  "all light" is marked `(n/a)`, "needs the MetalFX temporal scaler", on a
  GPU without that scaler (`r_metalfx_modes`); a Vision Pro, which never has it, does not list it;
  the console sets each of them everywhere. The
  values are never renumbered. Read at start-up and at
  `vid_restart`, which say which presentation runs in one line
  (`ref_metal: presentation: stock (r_presentation 0)`); a value the
  device cannot run, Enhanced or Ray traced without ray tracing or one
  not in this build, runs stock and says why
  (`ref_metal: presentation: stock; r_presentation 1 (enhanced) reads 0:
  no ray tracing on this device`), and the cvar keeps its value. The video menu and the page "Ray tracing" show the
  cvar's value, so after a console `set` without a `vid_restart` they can
  differ from the mode that runs until the restart. Saved with the
  configuration.

* **r_retro_filter**: The output filter of the Metal renderer's *Retro*
  presentation (`r_presentation 2`), which the 3dfx boards applied on the
  way to the monitor to hide the dither. `0` shows the dithered 16-bit
  pixels as they are. `1` (the default) is the Voodoo3's: each pixel is
  averaged with its right, lower and lower-right neighbours, but where a
  neighbour's red or blue is more than 16 of 255 away, or its green more
  than 8, the pixel's own value is taken in its place, so edges stay
  sharp. `2` is the Voodoo2's, with half those distances and four pixels
  in a row; fine lines from the dither are left in it. Which four pixels
  a real Voodoo2 took is not known: 3dfx's papers do not say, so `2`
  takes the pixel and the three to its right, and that part is a guess.
  Any other value is `1`. In earlier builds each value but `0` was a
  plain average of the four pixels, which blurred edges as no board did,
  and the default was `0`. A configuration that such a build saved keeps
  its `0`: `reset r_retro_filter` gives the new default. Read every frame; has no effect under
  another presentation. Saved with the configuration.

* **r_retro_gamma**: The gamma curve of the Metal renderer's *Retro*
  presentation (`r_presentation 2`), applied to the 3D view after the
  quantize and the filter, together with `vid_gamma`. `0` is
  none; `1` raises each channel to the power `1 / 1.15` and `2` (the
  default) to `1 / 1.3`, brightening the dark tones: a gamma of 1.3 is
  what 3dfx's drivers set on a Voodoo2 and a Voodoo3. Any other value counts as `0` (a
  fraction is truncated). In earlier builds the default was `0`, and a
  configuration that such a build saved keeps it: `reset r_retro_gamma`
  gives the new default. Read every frame; has no effect under another
  presentation. Saved with the configuration.

The `r_rt_*` cvars belong to the Metal renderer's ray tracing, which is
being built: `r_rt_shadows` is its first effect, `r_rt_ao` its second, `r_rt_water` its third and `r_rt_sun` its fourth; with `r_rt_stats` set, the renderer
builds acceleration structures for the world, the doors and platforms
and every model the frame lists (not only those in view, since a model
out of view can still cast into it), which nothing reads. At start-up and
at each `vid_restart` the renderer decides, from what the GPU reports,
which ray-tracing path it takes, and says so in one line: the compute path
(`ref_metal: ray tracing: compute path (apple7, supportsRaytracing)`) from
the apple6 family on with `supportsRaytracing` (the family named is the
highest the device reports, apple10 and apple11 included; the code compares
the number only as "apple6 or later" and "apple9 or later", so apple10 and
apple11 take apple9's path); from apple9 on with
`supportsRaytracingFromRender` as well the render-stage path is available,
but by default the compute path runs there too, and `r_rt_stage 1` moves
the shadows' and the ambient occlusion's queries into the lighting resolve
(below an effect scale of `1`, into a fragment pass at the effect's size),
the sun's into a fragment pass before it and the water reflections' into
one after it
(`ref_metal: ray tracing: compute path (apple9, supportsRaytracing;
render-stage available: r_rt_stage 1 for the shadows, the AO, the sun and the water)`); or none, with the reason (`ref_metal: ray tracing: none (apple5: no supportsRaytracing); the
ray-tracing effects read 0` on the build VM). With none, the effect
switches `r_rt_ao`, `r_rt_shadows`, `r_rt_sun` and `r_rt_water` read `0`, even when the
configuration or the command line set them, and one set at the console
reads `0` again before the next frame is drawn, with one line naming it
(`ref_metal: r_rt_ao reads 0: no ray tracing on this device (no
supportsRaytracing)`), so the configuration saves `0`; the picture is the
one with every effect off. The other `r_rt_*` cvars are settings and keep
their values; with no ray tracing they do nothing (`r_rt_stats` says so
once). The development
switches `r_rt_gbuffer` and `r_rt_motion` and the settings beside them
choose how a view is drawn, on any Metal GPU, and leave the picture as it
is.

* **r_rt_air**: Light is seen in the air. Lamps glow in the air
  about them, and shafts of light fall through openings, cut by their
  edges. `0` (the default) is off, `1` on. Only in the looks *Ray traced*
  (`r_presentation 3`) and *Enhanced* of the Metal renderer, on a device
  with ray tracing. *Enhanced* is `r_presentation 1`, and also `0` with one
  or more of `r_rt_shadows`, `r_rt_sun`, `r_rt_ao` and `r_rt_water` on,
  which is how the menu and the presets write it. `0` with none of them,
  *Stock*, and *Retro* never have it.
  The lights are the map's own and its sun, each with a ray that asks
  whether it is seen; the light of shots and explosions is not in it. Like
  the three settings below it applies from the next frame and is not
  saved.

* **r_rt_air_density**: With `r_rt_air 1`, how thick the air is, `0`
  (clear, nothing is seen) to `8`. The default is `1.5`. Thick air shows
  more light, and that of far lamps less. To see more of the light, raise
  `r_rt_air_strength`.

* **r_rt_air_reach**: With `r_rt_air 1`, how far into the picture the air
  shows its light, in units, `64` to `4096`. The default is `1024`.

* **r_rt_air_strength**: With `r_rt_air 1`, how bright the air's light is,
  `0` to `8`. The default is `2`.

* **r_rt_ao**: When set to `1`, the Metal renderer darkens the world's
  creases and corners with ray-traced ambient occlusion: from the pixels
  of the world (one in four with the default `r_rt_ao_scale`) two rays
  (`r_rt_ao_rays`) look for nearby surfaces in the half-space in front of
  it, and the nearer what they meet, the less of the lightmap's light the
  pixel keeps, never less than `r_rt_ao_min` of it. Only the
  lightmap's light is darkened; the dynamic lights' added by
  `r_rt_shadows` are not (with `r_rt_shadows 0` the dynamic lights are
  part of the lightmap and are darkened with it), and models, water and
  the sky are drawn as before. The rays meet the world, the doors and
  platforms and the models, but not the view weapon or the player's own
  model; the sky is open, and water and translucent surfaces let them
  through. The rays' directions follow a blue-noise pattern that changes
  every frame, so without the accumulation over frames a later version
  adds the darkening is grainy. Needs a GPU with ray tracing and draws the
  view through the G-buffer (see `r_rt_gbuffer`); with `r_fullbright` set
  (any value but `0`) there is no lightmap and it does nothing. With `0`
  (the default) nothing
  is traced or allocated and the picture is as without ray tracing. Saved
  with the configuration; applies from the next frame.
  In the menu it is "ambient occlusion" of "Ray tracing".
  In the menu it applies at once.

* **r_rt_ao_min**: The least of its lightmap's light a pixel keeps under
  `r_rt_ao`, from `0` to `1`: `0.4` (the default) keeps at least 40 % of
  it, `1` turns the darkening off. A value outside the range counts as
  the nearest end, one that is not a finite number as `0.4`. Saved with
  the configuration; applies from the next frame.
  In the menu it is "AO minimum" of "Ray tracing: amounts".
  In the menu it applies at once.

* **r_rt_ao_range**: How far, in world units, the rays of `r_rt_ao` look
  for surfaces (`128` by default, about the height of two players): a
  surface farther away does not darken the pixel, a nearer one darkens it
  more the nearer it is. A value below `1` counts as `1`, one above `8192`
  as `8192`, one that is not a finite number as `128`. Saved with the
  configuration; applies from the next frame.
  In the menu it is "AO range" of "Ray tracing: amounts".
  In the menu it applies at once.

* **r_rt_ao_rays**: How many rays each traced pixel of `r_rt_ao` sends:
  `2` (the default) or `1`, which costs less and makes the darkening
  grainier. A value below `1.5` counts as `1`, one above as `2`, one that
  is not a finite number as `2`. Its menu row is greyed under another renderer and while `r_rt_ao` is `0` as the
  renderer runs it (`r_presentation`'s or the A/B harness's B side's
  value where one decides it, with that as the reason). Saved
  with the configuration; applies from the next frame.
  In the menu it is "AO rays" of "Ray tracing".
  In the menu it applies at once.

* **r_rt_ao_scale**: The share of the 3D view's width and height that
  `r_rt_ao` traces its rays at: `1` traces every pixel, `0.5` (the
  default) one pixel of each 2 x 2 block, a quarter of the rays, and
  `0.33` one of each 3 x 3 block. Below `1` each world pixel takes the
  darkening of the traced pixels next to it that lie on its own surface,
  so an edge between two surfaces stays sharp, and the darkening is a
  little softer than at `1`. It is a share of the size the view is drawn
  at, so with a MetalFX scaler (`r_metalfx`) it applies to the scaler's
  input. A value is taken as the nearest of the three (`1` for `0.67` and
  above, `0.33` below `0.4`); `0`, a negative value or one that is not a
  finite number counts as `0.5`. Its menu row, a choice
  of full, 1/2 or 1/3 (the three sizes the renderer tells apart), follows `r_rt_ao` as the renderer runs it: greyed, with the reason, where
  that, `r_presentation` or the A/B harness's B side (`r_rt_ab`) reads it as `0`, and live where one reads it as `1`.
  Saved with the configuration; applies from the next frame.
  Where the device has no ray tracing it does nothing, and the renderer says so at its start (and again after a `vid_restart`):
  `ref_metal: ray tracing: none on this device: the effect scales do nothing`.
  In the menu it is "AO size" of "Ray tracing".
  In the menu it applies at once.

* **r_rt_ao_seed**: A development setting of the Metal renderer's
  `r_rt_ao`: with `0` (the default) the rays' blue-noise pattern moves on
  every frame; with a whole number from `1` to `65535` it is fixed at that
  step, the same on every frame, so that two runs draw the same frames
  (the pin scenarios set it). A fraction is cut to the whole number below
  it, a value above `65535` counts as `65535`, and one below `1` or not a
  finite number as `0`. Applies from the next frame.

* **r_rt_ao_show**: A development view of the Metal renderer's
  `r_rt_ao`: with it on, `1` replaces the 3D view by the share of its
  lightmap's light each world pixel keeps, as a grey (white keeps all of
  it, black is drawn where the view shows no world), `2` by the pass's
  classes: white not darkened, blue darkened, red darkened to
  `r_rt_ao_min`, black not a world pixel. The view weapon, models drawn
  over the world, particles and translucent surfaces are left out of
  these views. `0` (the default) shows the picture; a value above `2`
  counts as `2`, one that is not a finite number as `0`, and a fraction is
  cut to the whole number below it. Cheat-protected: reset to `0` in
  multiplayer. Applies from the next frame.

* **r_rt_ab**: The B side of the ray-tracing tuning harness's A/B
  toggle, written by the `rt_ab` and `rt_preset ab` commands and not by
  hand: empty (the default, and at every start) for A, the player's own
  settings, else a label and the tuning settings of the B side (every
  default, or a preset; a setting that a server wrote has its default
  there, or the value that the preset holds for it). The Metal renderer reads each tuning setting
  through it, so B shows without any of those settings being written,
  and prints a line each time it changes. Not saved with the
  configuration.

* **r_rt_adapt**: With `1`, the brightness of the Ray traced look
  (`r_presentation 3`) follows the light in view, as an eye does: the
  traced light of the world and of the models is made brighter in a dark
  place and darker in a bright one. It moves by time, not by frame, at
  most three stops a second. It goes up at once, and comes down only when
  the views have been brighter for half a second on end, so a flash does
  not darken its own picture. A new map begins at its own brightness. The
  light is measured before the brightness, on the world's pixels alone,
  two or three frames back. The light in the air (`r_rt_air`) counts too,
  and a dark place that is made brighter keeps its haze as it is. `2` holds the brightness where it is, to
  compare two pictures. `0` (the default) keeps the one exposure of the
  map (`r_rt_direct_exposure`). While it or `r_rt_live` is on, light
  brighter than a lightmap's brightest ends in a gentle shoulder instead of
  a cut, and the light of a shot fades out at its rim instead of stopping. Saved with the configuration. Applies at once.

* **r_rt_adapt_amount**: How far `r_rt_adapt` goes toward the same
  brightness everywhere: `1` all the way, `0` not at all. Default `0.65`,
  so a dark room stays darker than a bright one. A value outside `0` to
  `1` leaves the brightness where it is.

* **r_rt_adapt_contrast**: The contrast of the world's light while
  `r_rt_adapt` is on: `1` none, more makes the dark parts darker and the
  bright ones brighter. Default `1.2`. `0` or less turns `r_rt_adapt` off,
  and `r_rt_live` with it.

* **r_rt_adapt_goal**: The mean light that `r_rt_adapt` aims at, where
  `1` is a lightmap's brightest. Default `0.6`; a larger value makes
  every view brighter. A value not above `0` leaves the brightness where
  it is.

* **r_rt_adapt_max**, **r_rt_adapt_min**: The two limits of
  `r_rt_adapt`'s brightness, as a factor on the light: `1` to `4`, default
  `4`, and `0.5` to `1`, default `0.5`. A value outside its range counts
  as the widest limit.

* **r_rt_available**: A status, set by the Metal renderer when it
  starts: `1` where the device traces rays (its start-up line
  `ref_metal: ray tracing:` names a path), `0` where it does not. The
  video menu's "ray tracing..." and the rows of its pages read it: they are
  greyed, "this device traces no rays", where it is
  `0`. The renderer puts the value back every frame, so a value written
  to it lasts to the next frame only (it is not read only in the sense of
  the cvar flag); a server's line may not write it (it is player-only, as
  `nextserver` is), since the graphics presets go by it too. Under another
  renderer nothing sets it: it keeps its last value, and the menu ignores
  it because the renderer is checked first. Not saved with the configuration.

* **r_rt_body**: In *Ray traced* (`r_presentation 3`) of the Metal
  renderer, the player's own body, which the first person never draws,
  is part of the world that mirrors and lamps see. With `1` mirrors show
  it: the water of `r_rt_water` shows the soldier with the skin and the
  weapon that other players see, where the player stands and as they
  turn, and polished metal (`r_detail 1` or `r_rt_gloss`) and a
  monitor's glass (`r_rt_glass`) show it in its skin. With `2` the
  lamps, the sun and the light of other
  shots throw its shadow as well. The eye never sees the body itself,
  the weapon in the hand takes no shadow from it, and the flash of the
  player's own shot does not throw it. `0` (the default) is the picture
  without it. It counts in no other look. It applies from the next
  frame and is not saved.

* **r_rt_caustics**: `0` (the default) is the picture as it was. With `1`,
  in the look *Ray traced*, the light of the sun and of the map's lamps
  is gathered by the waves of the water that it goes through: thin bright
  lines move over the floor and the walls of a pool, at the pace of the
  water, and the stone between them is darker, in full sun by up to two
  fifths, so that a sunlit floor as a whole is a little darker. They fade
  with the depth. What no water covers, what is in shadow, and what lies in
  slime, lava or mud has none. Another number is their strength, `0.5`
  for half of it, `2` at most. Light that moves (a shot, an explosion, a
  laser) and a monster or a player under water have no lines. The other
  looks read it as `0`. No preset turns it on and no menu has it. Saved
  with the configuration; applies from the next frame.

* **r_rt_denoiser**: The denoiser of the Metal renderer's ray-traced
  effects (TASK113), saved with the configuration, `1` by default. Read
  as `off` below `1`, `bilateral` from `1` and `MetalFX` from `2`; a
  value that is not a finite number counts as `0` (the video menu's item
  reads it the same way). `0` draws the raw traced terms: no temporal
  accumulation and no bilateral pass. `1` is `r_rt_temporal`'s
  accumulation and 5 x 5 bilateral denoiser, as before. `2` is the
  denoised scaler in place of the accumulation, the bilateral pass and
  the upscale: while a ray-traced effect is on, `r_metalfx` reads `3` and
  `r_rt_temporal` reads `0`. A mode overlays the values the renderer
  reads and writes no other cvar, so `r_metalfx` and `r_rt_temporal` keep
  what was set and return to it when the mode is left. Where the device
  lacks the denoised scaler, `2` reads as `1` and one line says so, and
  the menu's row marks "MetalFX" `(n/a)` with that reason and offers the other two (it is greyed
  without ray tracing, under "Retro", and while no effect is on). A Vision Pro has no such scaler at all: there the
  item offers "off" and "bilateral" and can be used. The menu shows what the denoiser overrides: at `2`
  while an effect is on, "MetalFX..." and "scaler" show the denoised scaler
  and are greyed "set by the denoiser", and "accumulate"
  is greyed at `0`, and at `2` where the
  device has the denoised scaler ("off: the denoiser is off" or "off: the
  denoiser is MetalFX"; without the scaler `2` runs the accumulation as
  `1` does, and the row stays the player's). A row greyed for its own
  reason (no ray tracing, its effects off, `r_presentation`) keeps that
  reason. An effect counts as on as the renderer counts it: on a device
  with ray tracing, at a finite value other than `0`, after the A/B
  harness's B side (`r_rt_ab`) and the presentation. The sun counts as on
  only where the map has sky (at least 2 % of its face area), which the
  menu cannot see: on a map without sky and with only the sun on, the menu
  greys the scaler "set by the denoiser" while the renderer keeps the
  player's scaler. Likewise with `r_rt_sun_show` set on such a map: the
  renderer does not count the sun's view (it needs the sun wanted, which
  needs the sky), but the menu counts it, so the menu may show the scaler
  as drawn unscaled while the renderer keeps the denoised scaler. A debug view (`r_rt_shadows_show`, `r_rt_sun_show`,
  `r_rt_ao_show`, `r_rt_water_show`, and `r_rt_direct_show` under *Ray
  traced*) set to a finite value of 1 or more is drawn unscaled only while its effect is
  on: then the denoised scaler does not apply and *Ray traced* reads the
  scaler as off. The menu counts a debug view the same way. With
  `metal_stats`
  on, a `metal_stats: denoiser`
  line names the denoiser that ran, and at `2` the `metalfx` line names
  the `temporal denoised` scaler.
  In the menu it is "denoiser" of "Ray tracing".
  In the menu it applies at once.

* **r_rt_direct**: The switch of the Metal renderer's direct light under
  the *Ray traced* presentation (`r_presentation 3`, TASK188), which reads
  it as `1`: at each lightmapped world pixel the sum over the map's light
  entities in range of qrad3's falloff, `(intensity - distance) x N.L`,
  times the light's colour and lightstyle (and `r_modulate`), each light
  with one shadow ray through the ray-tracing scene (water and glass let
  it through, up to four of them), in the lightmap's units, in place of
  the lightmap. A pixel sums at most 16 lights and traces at most 32
  shadow rays (below), and a light's
  intensity is held to `16384`, which already reaches every point of a
  map. A spotlight lights only inside its cone; one whose target
  is missing lights nothing, as in qrad3. The world's emissive faces
  (`SURF_LIGHT`) are area lights in the same sum, each face as qrad3's
  surface light: `intensity / distance^2` times both cosines, the
  intensity the texinfo value times the texture's reflectivity (qrad3's,
  its mean colour doubled when dim; an unread texture lights nothing)
  times the face's area times `0.4`, out of range where that falls under
  one lightmap step, at most 2048 faces (the first 2048 in the map's
  face order when it has more). The 16 a pixel sums are chosen among the
  visible lights: of the lights and the faces in range together, the 32
  strongest are traced strongest first, and the first 16 whose shadow ray
  reaches the pixel are summed, so an occluded light takes no place. How
  strong a light is counts its colour, its lightstyle and `r_modulate`,
  so a light that is switched off takes no place and no ray. The last
  lights fade out: a pixel sends no more rays once the lights that are
  left, whether a wall hides them or not, add up to less than about half
  of a limit, and a light is dimmed from the limit down to there. The
  limit is 2 steps of 255 and a tenth of the light found so far, and at
  most 7 steps, as the light is written on a white surface; so a pixel is
  darker than with every ray by less than that. A pixel with more than 32
  lights in range of which fewer than 16 are seen is past the bound,
  unless the walk ended by that limit: the weaker lights are not tried,
  and the sum holds the visible ones among the 32 strongest (of equal
  strengths the one kept is by position, not by index). The choice is the
  same for the same view. Under every other presentation
  it does nothing at any value. Forced to `0` on a device without ray
  tracing. `r_rt_stats 1` prints the map's lines of lights and emissive
  faces uploaded and of its exposure fit,
  `r_rt_stats 2` a line a frame (world pixels, lights in range, shadow
  rays, rays that reached their light, the pixels past the bound (as
  above: not those whose walk the limit ended), the
  view's sums of the lightmap and the traced light at every fourth pixel
  a row and a column, which are information only, and the exposure) and
  a second line a frame for the sky light and the sun (`ref_metal: rt
  direct sky:`, their rays and the ones that reached the sky, and the
  most rays a pixel traces, 67: 32 for the map's lights, 32 for the
  dynamic lights, one for a light fixture's own light, one sky ray and
  one sun ray). With `r_rt_adapt` on it adds a line for each view that was
  measured (`ref_metal: rt direct: brightness`: the brightness, its goal and
  the view's mean light).
  Default `0`; not saved with the configuration.

* **r_rt_direct_bounce**: The scale of the Metal renderer's one bounce
  of indirect light under RT-primary (`r_presentation 3`, TASK189):
  each lightmapped world pixel traces one ray, cosine-weighted about its
  normal, to the nearest face (passing up to four water or translucent
  faces, as the shadow rays do). Where it meets a lightmapped world face,
  the pixel takes that face's stock lightmap at the hit (the one the
  stock renderer draws it with, its lightstyles applied) times the
  mean colour of the face's texture, times this value. No second shadow
  ray is traced: the lightmap already holds the map compiler's light at
  the hit. A ray that reaches the sky adds nothing (the sky light,
  `r_rt_direct_sky`, counts that light), and neither does one that meets
  a model or nothing. It is added after the exposure, in the units of
  the light the resolve reads, as the sky light is. The pixel's own
  lightmap is never read. A face the stock renderer has not drawn this
  frame keeps the lightmap it was last drawn with, so a switched light
  outside the view can still show in the bounce. The lightmap is read
  bilinearly, like the water's and the stock default
  `metal_lightmap_filter 0`; with the bicubic option on it reads slightly
  differently from the stock draw. `1` (the default); `0`
  traces no bounce ray; at most `4`; a negative value or one that is not
  a finite number counts as `0`. The ray's noise moves each frame unless
  `r_rt_direct_seed` fixes it. Read each frame. Saved with the
  configuration.

* **r_rt_direct_exposure**: The exposure of the Metal renderer's direct
  light (`r_rt_direct`). `0` (the default) takes the map's fit, made once
  a map, on its first frame under RT-primary, and kept while that map
  stays loaded (switching `r_rt_direct` or the presentation away and back
  does not fit it again): the sum of the stock lightmap at a sample of the
  world's luxels (the centres of about 1024 faces and the points half
  way to their corners, at most 8192, spread over the whole face list
  when there are more, every lightstyle at full), divided
  by the sum of the traced light at the same points (the same choice of
  lights as a pixel's, each shadow ray a line test against the world's
  solid brushes), held between `0.25` and `16`, so the traced map's mean
  light is the stock map's (the lightmap enters this ratio only, never a
  pixel's own light). A luxel enters only when its lightmap, its styles'
  maps summed as the stock renderer sums them, is neither
  near black (every channel under `16` of `255`) nor clipped (a channel of
  the sum at `255` or more), and the faces of light fixtures (`SURF_LIGHT`), translucent
  faces, sky and water take none, so a dark room lit by a bright fixture
  does not darken the rest of the map. `1` when no luxel enters or no
  traced light reaches one, and `1` (with a console line) when the line
  tests pass 2^26 node visits in the map, so a crafted map cannot stall
  the frame. Every development view (`r_rt_direct_show`)
  is drawn at the same exposure. A value above `0` is a fixed exposure,
  at most `64`. Saved with the configuration.

* **r_rt_direct_models**: Whether the Metal renderer's direct light
  (`r_rt_direct`, under the Ray traced presentation only) lights the
  rastered alias models too. `1` (the default): each model pixel takes
  the terms a world pixel takes at its own point and normal (the map's
  lights with their shadow rays, the dynamic lights, the sky, the sun and
  the bounce) under the world's exposure, in place of the stock light
  point and shading table, through the stock model colour (overbright,
  the minlight and gamma tables), with the glow pulse and the minlight
  floor kept. The view weapon is drawn in the same pass, with its own
  projection and depth range, and lit per pixel at its own point and
  normal; where it pokes into a wall it is lit just in front of that
  wall. It casts no shadow: while the models are lit this way it is left
  out of the ray-traced scene whatever `r_rt_gunshadow` says. Fullbright
  and translucent models, shells, models seen through the IR goggles and
  the other depth-hacked models stay stock-lit. `0`: every model and the
  view weapon stock-lit, as before. While `r_rt_temporal` is above `0`
  the traced model pixels and the weapon's are accumulated over the
  frames as the world's light is (see `r_rt_temporal`). With `r_rt_stats 2`
  the model pass prints a line a frame (`ref_metal: rt models: ...`, see
  `r_rt_stats`). It does nothing
  outside the Ray traced presentation or on a device without ray
  tracing. Saved with the configuration.

* **r_rt_direct_seed**: The noise frame of the Metal renderer's sky
  light ray and bounce ray under RT-primary (`r_rt_direct_sky`,
  `r_rt_direct_bounce`), with the rule of
  `r_rt_ao_seed`: `1` or more fixes the noise at that frame (cut to an
  integer, at most `65535`), the same on every frame, so recorded frames
  are repeatable; `0` (the default), a negative value or one that is not
  a finite number moves it on every frame. Not saved with the
  configuration.

* **r_rt_direct_show**: A development view of the Metal renderer's
  direct light, drawn over the 3D view while `r_rt_direct` runs. `0`
  (the default) the picture; `1` the direct term alone (the light, as on
  white walls); `2` the shadow visibility, grey from black (no light in
  range reached) to white (every one reached), dark blue where no light
  is in range; `3` the direct term with no ray traced (every light in
  range counts as reached, and a light fixture's own light, which needs a
  ray to find, is left out), to compare with `1`; `4` the dynamic
  lights' term alone (the muzzle flashes, explosions and other lights of
  the frame, each with its shadow ray), on white walls; `5` the sky
  light's term alone (`r_rt_direct_sky`, with its ray), on white walls;
  `6` the sun's term alone (with its ray), on white walls; `7` the
  bounce's term alone (`r_rt_direct_bounce`, with its ray), on white
  walls. The picture and view `1` leave out the rays for light that
  cannot be seen (see `r_rt_direct`); every other view sends them all, so
  `2` shows the share of all of them. Only the picture (`0`) adds the sky's, the sun's and the
  bounce's terms to the direct term: views `1` to `4` trace none of their
  rays, so `1` is the direct term alone and `3` differs from it by its
  shadows and by the last lights that `1` fades out, and `5`, `6` and `7` each trace only their own. Views `5` and `6` still trace
  the map's and the dynamic lights' shadow rays, and count them on the
  `r_rt_stats 2` line, though they show none of that light, and so does
  view `7`. Every view of the map's lights is at the map's
  exposure (`r_rt_direct_exposure`); the sky's, the sun's and the
  bounce's terms are added after it, as RT4's sun is. The `r_rt_stats 2` line's sums under
  views `3` and `4` are of the term shown. Pixels that are not
  lightmapped world are black. When `r_rt_temporal` is above `0` the
  views show the accumulated term, except view `2` (the visibility),
  which stays the trace's own; changing `r_rt_direct_show` starts the
  history again. Ray traced (`r_presentation 3`) reads `r_metalfx` as
  `0` while a view is asked for, so it is drawn unscaled. Not saved with
  the configuration.

* **r_rt_direct_sky**: The scale of the Metal renderer's sky light under
  RT-primary (`r_presentation 3`, TASK189): each lightmapped world pixel
  traces one ray, cosine-weighted about its normal, and where that ray
  reaches a sky face (passing up to four water or translucent faces, as
  RT4's sun ray does) the pixel takes the sky's colour, the mean of the
  sky box's five faces above the horizon, times this value. It is added
  after the exposure, in the units of the light the resolve reads, so a
  value of `1` on a sky of mean grey `0.4` lights an open floor as a
  lightmap of `0.4` would. `1` (the default); `0` traces no sky ray; at
  most `4`; a negative value or one that is not a finite number counts
  as `0`. The ray's noise moves each frame unless `r_rt_direct_seed`
  fixes it. Read each frame. Saved with the configuration.

* **r_rt_dust**: Dust in the light in the air. With `r_rt_air 1`, small
  specks drift slowly through the air and catch its light: they are seen
  in a shaft of light and near a lamp, and hardly at all in the dark. The
  air itself is a little thicker here and thinner there, in wide mild
  clouds that move slowly. `0` (the default) is off, `1` on. It is a part
  of `r_rt_air` and does nothing without it, so it is in the same looks
  only: *Ray traced*, and *Enhanced* however it is written. A speck is
  between 1/480 and 1/360 of the picture's height wide (6 to 8 pixels at
  5120x2880, 1.5 to 2 at 1280x720), none is drawn nearer to the eye than 14 units or further
  than 440, and a view has at most 6144 of them. There are none in water
  and none for an eye under water, and under the open sky the sun lights
  none, where they would be stars before the sky (a lamp there still
  does). They are the renderer's alone: the game, the network and a
  savegame know nothing of them, and the same place and time show the
  same specks. Like `r_rt_dust_strength` it applies from the next frame
  and is not saved.

* **r_rt_dust_strength**: With `r_rt_dust 1`, how bright the specks are,
  `0` (none, and the air stays uneven) to `8`. The default is `1`.

* **r_rt_flatlight**: A preview and debug setting of the Metal renderer
  (TASK173): with a level from `0` to `1`, every lightmap sample of the
  world is replaced by that uniform grey, while every ray-traced term
  (`r_rt_shadows`, `r_rt_sun`, `r_rt_ao`, `r_rt_water`) still runs on it,
  so a frame shows what the traced terms add without the baked light
  that masks them. It is a preview, not a presentation: there is no
  traced bounce light, so the picture looks harsh (the lightmap-free
  mode is TASK174's). It applies only where the world is drawn through
  the G-buffer (an `r_rt_*` effect on, or `r_rt_gbuffer 1`); the sun adds
  its light only where the level is below `r_rt_sunfloor`. `0` (the
  default) draws the lightmap; a negative value or one that is not a
  finite number counts as `0`, one above `1` as `1`. Cheat-protected:
  reset to `0` in multiplayer. Applies from the next frame. It is a setting
  of the raster path, not a ray-tracing effect, so a device without ray
  tracing leaves it as set.

* **r_rt_gbuffer**: A development switch of the Metal renderer. When
  set to anything but `0`, a view with the world is drawn through the
  G-buffer the ray-traced effects will build on: the world and the opaque
  models are drawn into six images (depth, the surface's direction, a
  material number, how far each pixel moved since the last frame, the
  lightmap and the texture colour), a second pass multiplies them back
  into the picture, and the view weapon, sprites, particles, beams and
  translucent surfaces are drawn over it as before. The picture is the
  same within one level of a colour channel (the images keep 8 bits of the
  texture and of the light where the default path multiplies them
  unrounded). With `0` (the default) nothing of it is made: the default
  path is faster when no ray-traced effect is on (see
  `docs/plans/metal-raytracing-design.md`, section 3). The menu's player
  model is always drawn the default way. Applies from the next frame.

* **r_rt_gbuffer_scale**: A development setting of the Metal renderer:
  with `r_rt_gbuffer` or `r_rt_motion` on, the 3D view is drawn at this
  fraction of the window's size (above `0` and below `1`; any other value
  is `1`, the default) and stretched to it, a stand-in for an upscaler
  that will take its place; the status bar, the menus and the console
  stay at the window's size. Applies from the next frame.

* **r_rt_gbuffer_show**: A development view of the Metal renderer: with
  `r_rt_gbuffer` or `r_rt_motion` on, one of the images replaces the 3D
  view: `1` the texture colour, `2` the surface direction, `3` the
  material number, `4` the motion (red and green are half plus the motion
  in pixels over 16, blue is set where something was drawn), `5` the
  light, `6` the depth; `1` to `3` and `5` only with `r_rt_gbuffer`. Two
  more are the image-quality program's (TASK110 slice 3a,
  `docs/runbook/TASK110.md`). `7`, only with `r_rt_gbuffer` (or an
  effect that takes the G-buffer), is the region view: each pixel is grey
  at a fixed level, its region's number times 40, as `3`'s material
  numbers are: `0` nothing drawn, `40` the world, `80` a model, `120`
  water (an opaque warped surface, or a translucent one drawn over the
  picture: water, slime, lava), `160` the sky, `200` anything else drawn
  over the lit picture (particles, sprites, beams, flash blobs,
  translucent models and the translucent surfaces that are not warped),
  `240` the view weapon. The levels come from what the passes wrote (the
  material number and, for what is drawn over the picture, a mark in the
  stencil), not from the picture; a model's shadow and the screen blend
  mark nothing. In this view each translucent surface is drawn on its
  own. Where forward draws overlap, the last one to pass the depth test
  sets the level; particles and translucent entities write no depth, so
  translucent water drawn after a particle in front of it reads `120`,
  not `200`. `8` is the linear depth: each pixel's distance in front of the eye
  in sixteenths of a unit, a 24-bit number whose high byte is red, middle
  byte green and low byte blue (distance = (red x 65536 + green x 256 +
  blue) / 16), with every channel `255` where nothing was drawn or no
  distance is known and `255, 255, 254` beyond about a million units; it
  uses the view's projection, so the view weapon's pixels, drawn with a
  range of their own, do not give its true distance. The code is made
  from the 32-bit float depth attachment; its rounding is exact below
  2^23 sixteenths (524,288 units), beyond any far plane the views use,
  but no test holds the GPU's division to the host's, so at a rounding
  boundary the code may differ by one from the host function. Both are exact only
  where the view is drawn at the output (`r_metalfx 0`,
  `r_rt_gbuffer_scale 1`) and read back without a curve (`r_hdr 0`):
  scaling resamples the levels and the bytes. `0` (the default) shows the
  picture; a value above `8` counts as `8`, a value that is not a finite
  number counts as `0`, and a fraction is cut to the whole number below
  it. Cheat-protected: reset to `0` in multiplayer. Applies from the next
  frame.

* **r_rt_glass**: In *Ray traced* (`r_presentation 3`) of the Metal
  renderer with `r_screens 1`, the black glass over a monitor's display
  mirrors the room: the walls, the lamps, the monsters (in their skins
  with `r_rt_mirror_models 1`, as dark shapes without) and, with
  `r_rt_body 1`, the player who stands before it. One sharp ray a pixel:
  the picture in the glass is flat and still and has no grain. With `1`
  the glass gives back a twentieth of the room's light from the front
  and more as the view leans, all of it along the glass; what is dim in
  the room keeps more of itself than a lamp does, and nothing is
  brighter in the glass than it is. A monster or the player comes back
  whole, as bright as it is, and stands in at least half light, so that
  it is seen at first glance in a dark corner too. A lit sign of the
  display is as bright as without the mirror and hides what is mirrored
  behind it; the black glass between the signs shows it. Where a shot
  has broken the glass (`r_marks 1`), a crack mirrors nothing and the
  dead spot three tenths. A larger value
  mirrors that many times more of the room, never more than a full
  mirror. `0` (the default) is the picture without it. It counts in no
  other look and not in the development views of the light
  (`r_rt_direct_show`); it works with each denoiser (`r_rt_denoiser`).
  It applies from the next frame and is not saved.

* **r_rt_gloss**: A trial: in the *Ray traced* look of the Metal renderer
  (`r_presentation 3`), metal floors and walls answer the room's lamps.
  Each lamp lays a long streak with no edge in it on a floor, toward the
  player, longer the flatter the floor is looked along, and worn metal
  shows a dim, blurred picture of the room. `0` (the default) is off and draws the
  picture as it was; the value is the strength, at most `2`, and `1` is
  the one it was tuned at. A negative value or one that is no number
  counts as `0`. What answers is decided by a wall's class, which is
  taken from its texture's name as `r_material` takes it, and it needs
  neither `r_material` nor `r_detail`: bare metal, pipes, grates, worn
  floors and painted metal. Rock, wood, flesh and a wall of no class
  send no ray, and concrete sends one only from a damp floor. A stain or rust in the texture makes a place answer
  a little less, and a wall answers about half as much as a floor. Near
  water, under pipes and under gratings a floor may have damp patches, a
  few metres wide with soft edges, darker and a clearer mirror; lava has
  none, and rock and earth stay dry. With `developer 1` the console lists
  the damp places of a level at its first view with it on. Looked at
  straight a face mirrors next to nothing; it loses as much of its dull light as it
  mirrors, so a room is no lighter for it. A monster or a thing is a dark
  shape in the blurred picture, or stands there in its skin with
  `r_rt_mirror_models 1`; water and glass are not its part
  (`r_rt_water`), and the sun and a shot's flash draw no streak. The
  other looks and a device without ray tracing have none of it. It is in
  no graphics preset, the speed measure holds it at `0`, and it is read
  each frame and not saved.

* **r_rt_gunshadow**: When set to `1`, the view weapon is part of the
  ray-traced scene, so that later ray-traced effects shade it and let it
  cast shadows; with `0` (the default) it is left out, since from the
  player's eye it would shadow most of the view. It is not part of the
  scene either way when `hand` is `2` (the weapon is not drawn), nor
  under the Ray traced presentation while `r_rt_direct_models` lights the
  models (the weapon is then lit by traced light and casts no shadow). The
  weapon is left out only on the frames whose models are traced, so not
  under `r_fullbright`, on a view without the world, or once the direct
  light or the model pass failed to start, apart from the one frame on
  which it first fails.
  Saved with the configuration.
  In the menu it is "gun shadow" of "Ray tracing".
  In the menu it applies at once.

* **r_rt_jitter_x**, **r_rt_jitter_y**: A development setting of the
  Metal renderer: with `r_rt_gbuffer` or `r_rt_motion` on, the 3D view is
  drawn moved by this many pixels to the right and down (a fraction of a
  pixel, as an upscaler's sub-pixel jitter); the motion images do not
  include the move. `0` (the default) draws it in place. Applies from the
  next frame.

* **r_rt_live**: With `1`, the light that walls, floors and ceilings
  return in the Ray traced look (`r_presentation 3`) is the light that
  reaches them in this frame: where a returned ray ends, the map's lights
  and glowing faces there (two chosen by their strength, a shadow ray
  each), one moving light (a rocket, an explosion, a muzzle flash), the
  sun, the sky and the face's own glow, times the mean colour of the
  face's texture. The moving lights also reach further and are stronger,
  and the sun has the strength of `r_rt_live_sun`. An explosion's light
  is a ball of fire: nearly white at first, then orange, then a red that
  dies, it rises and sways a little, so its shadows move, and its own
  model casts none. A laser beam lights what is within 200 units of it,
  along its whole length and in its own colour. With `0` (the default) it
  is the stock lightmap's (`r_rt_direct_bounce`, which scales both and at
  `0` turns both off).
  It lights the world; models keep the stock bounce, but take the stronger
  moving lights and the sun. Under `r_rt_direct_show 7` it is shown alone.
  Saved with the configuration. Applies at once.

* **r_rt_live_dlights**: How strong the moving lights are under
  `r_rt_live`, as a factor: `0` to `16`, default `1`.

* **r_rt_live_lightmap**: The share of the stock lightmap that
  `r_rt_live` adds where a returned ray ends, in place of the light that
  took more than one turn: `0` to `1`, default `0.25`. With `0`, a place
  that no light reaches in one turn is black.

* **r_rt_live_rays**: The returned rays a pixel of the world traces under
  `r_rt_live`: `1` to `8`, default `6`. More is calmer and slower.

* **r_rt_live_reach**: How far the moving lights reach under `r_rt_live`,
  as a factor: `1` to `4`, default `2.5`. An explosion's takes all of it,
  a smaller light (a rocket's, a muzzle flash's) less.

* **r_rt_live_scale**: How strong `r_rt_live`'s returned light is: `0` to
  `16` together with `r_rt_direct_bounce`, default `5`; `0` keeps the
  stock bounce.

* **r_rt_live_smooth**: With `1` (the default) `r_rt_live`'s returned
  light is smoothed over the pixels of the same face around each, so that
  it does not crawl; `0` leaves it as its rays found it.

* **r_rt_live_sun**: The sun's strength under `r_rt_live`, where `1` is a
  lightmap's brightest: `0` to `16`, default `2.5`, in a colour half the
  sky's and half a warm white. `0` keeps the strength and the colour of
  `r_rt_sunscale`. A map whose sky has no sun gets none.

* **r_rt_mirror_models**: With `1`, polished metal (`r_detail 1` or
  `r_rt_gloss` in *Ray traced*) and water (`r_rt_water 1`) mirror the
  monsters, the items, the rockets and the explosions too, also those
  outside the view: each in its
  own skin, and in the water of *Ray traced* in the light that it has
  in the room. In moving water a figure keeps its
  outline: it ripples a quarter as much as the room around it. The weapon in
  the hand is not mirrored, the player's own body is `r_rt_body`'s, and a
  see-through
  model is see-through in the mirror. On worn metal a monster is a dark,
  coloured shape, as the room is there. `0`, the default, is the picture
  without it: metal mirrors a model as black, and water mirrors only the
  models that the view shows. A frame has room for 128 different skins;
  a model past that is mirrored as with `0`. Not saved with the
  configuration; applies from the next frame.

* **r_rt_mood**: With `1`, the Ray traced look (`r_presentation 3`) has a
  mood: a cold, hostile world in which lamps, fires and the sky are the
  warm things. What gives light or warns keeps its colour (a lamp's
  face, lava, a red warning lamp, blood, a display, the sky). Walls,
  floors, monsters, items and the weapon lose a part of theirs, more in
  the dark, where they are tinted cold and the darkest is lifted a
  little, so that a shape in the dark is still seen; rust stays rust and
  skin stays skin. The light of the sky, the sun and the sun in the air
  (`r_rt_air`) loses most of its warmth (with `r_rt_live`, the sun's on
  the walls about two fifths). Monsters, items and the weapon
  are dimmer, so that a monster before a lit wall stays the darker
  shape. With `r_rt_live`, the light that walls give back is cooler, and
  weaker where it was strong, and a moving light is weaker and reaches
  less far; with `r_rt_adapt`, a dark room is lifted less, toward a
  darker mean. How much of all this there is, is `r_rt_mood_strength`;
  the other numbers are constants. The status bar, the menus and the
  console are not changed, and the other three looks are not either. `0`
  (the default) is the picture without it. In no preset. Saved with the
  configuration. Applies at once.

* **r_rt_mood_strength**: How much of `r_rt_mood` there is, `0` to `1`,
  default `0.75`. At `0` the picture is the one without the mood. At `1`
  a wall loses three tenths of its colour in the light and six tenths in
  the dark, a model has 0.45 of its brightness, strong returned light of
  `r_rt_live` has about an eighth of its strength, a moving light half,
  and `r_rt_adapt` follows the mood's own numbers (a mean of 0.32,
  limits 0.8 and 1.6). Between them the colour, the cold, a model's
  brightness and `r_rt_adapt`'s numbers go in a straight line, and the
  strengths of the returned and the moving light by stops. A value
  outside `0` to `1` is held to it. Does nothing while `r_rt_mood` is
  `0` or in another look. Saved with the configuration. Applies at once.

* **r_rt_motion**: A development switch of the Metal renderer. When set
  to anything but `0` (and `r_rt_gbuffer` is `0`), a view with the world
  is drawn as by default and also keeps its depth and how far each pixel
  moved since the last frame, which an upscaler needs; the picture is the
  same. With `0` (the default) neither is kept. Applies from the next
  frame.

* **r_rt_motion_test**: A development check of the Metal renderer's
  motion images: when set to an angle in degrees, the last frame is taken
  to be this one turned by that angle about the camera's vertical axis,
  so that every pixel's motion is that of a known turn (shown with
  `r_rt_gbuffer_show 4`). `0` (the default) uses the real last frame.
  Applies from the next frame.

* **r_rt_screens**: With `r_screens 1`, how much light a monitor gives
  what stands right before it, in the look *Ray traced*: its own frame,
  the floor at its foot and whoever stands there get a weak light in the
  colour of its display, and nothing more than 104 units away gets any.
  `0` (the default) is none, `1` the light it is made for, up to `4`. A
  monitor whose picture is dark gives none, a sign that blinks fades with
  its picture, and one that the map itself marks as a light is left as it
  is. The light is as bright as the display, whatever `r_rt_adapt` makes of
  the room's, and is not in the light in the air (`r_rt_air`) or in the
  returned light (`r_rt_live`). The other looks read it as `0`. It applies
  from the next frame and is not saved.

* **r_rt_shadows**: When set to `1`, the Metal renderer gives the dynamic
  lights (muzzle flashes, explosions, rockets in flight) ray-traced shadows
  on the world: instead of adding each light into the lightmaps, it adds
  the same light (the same fall-off with distance) to each pixel the light
  reaches without anything in the way, so a wall or a pillar between the
  light and a surface leaves that surface unlit by it. At a pixel the four
  lights that add the most are traced; any further one adds its light
  unshadowed. Translucent surfaces and translucent water let a third or
  two thirds of the light through, as they let the view through. Models
  are lit as before, by the light at their position without a shadow, but
  they cast shadows, except on a light they carry: a rocket does not
  shadow its own light, nor a monster its muzzle flash. Needs a GPU with
  ray tracing and draws the view
  through the G-buffer (see `r_rt_gbuffer`); with `gl1_dynamic 0`,
  `r_fullbright 1` or `gl1_flashblend 1` there are no dynamic lights on
  the lightmaps and it does nothing. With `0` (the default) nothing is
  traced or allocated and the picture is as without ray tracing. Saved
  with the configuration; applies from the next frame.
  In the menu it is "shadows" of "Ray tracing".
  In the menu it applies at once.

* **r_rt_shadows_scale**: The share of the 3D view's width and height
  that `r_rt_shadows` traces its rays at. `1` (the default) traces every
  pixel, `0.5` one pixel of each 2 x 2 block, a quarter of the rays, and
  `0.33` one of each 3 x 3 block. Below `1` each world pixel still works
  out its own dynamic lights and how much each adds there; only whether a
  light reaches it comes from the traced pixels next to it on its own
  surface (the same distance, normal and material) that traced that
  light, so an edge between two surfaces and the rim of a light's reach
  stay where they are. A pixel no traced pixel next to it matches takes
  the nearest in distance, and a light none of them traced is added
  unshadowed, as with `r_rt_shadows 0`; `r_rt_stats 2` counts the pixels
  where either happened. It is a share of the size the view is drawn at,
  so with a MetalFX scaler (`r_metalfx`) it applies to the scaler's
  input. A value is taken as the nearest of the three (`1` for `0.67` and
  above, `0.33` below `0.4`); `0`, a negative value or one that is not a
  finite number counts as `1`. A change resets the shadows' temporal
  history (`r_rt_temporal`), which `r_rt_stats 1` reports. Saved with the
  configuration; applies from the next frame. Where the device has no ray tracing it does nothing, and the renderer says so at its start (and again after a `vid_restart`):
  `ref_metal: ray tracing: none on this device: the effect scales do nothing`.

* **r_rt_shadows_show**: A development view of the Metal renderer's
  ray-traced shadows: with `r_rt_shadows` on, `1` replaces the 3D view by
  white where no dynamic light is in range and black where one is (the
  mask of the check that no light is counted twice), `2` by the pass's
  classes: black no light in range, blue in range but adding nothing,
  green traced and lit, red shadowed from at least one light. The view
  weapon, models drawn over the world, particles and translucent surfaces
  are left out of these views; on a frame with no dynamic light both are
  the view with none in range. `0` (the default) shows the picture; a
  value above `2` counts as `2`, one that is not a finite number as `0`,
  and a fraction is cut to the whole number below it. Cheat-protected:
  reset to `0` in multiplayer. Applies from the next frame.

* **r_rt_stage**: Development (TASK61, TASK25): where the Metal renderer's
  ray-traced shadows (`r_rt_shadows`), ambient occlusion (`r_rt_ao`), sun
  (`r_rt_sun`) and water reflections (`r_rt_water`) query their rays. `0` (the default) is
  each effect's compute pass, on every device (the shadows', the
  ambient occlusion's and the sun's between the G-buffer raster and the
  lighting resolve, the water's after it).
  `1` (any value from `1` up) moves the shadows' and the ambient
  occlusion's queries into the lighting
  resolve's fragment shader, at the resolve's size, on a device whose
  ray-tracing path is render-stage (apple9 with
  `supportsRaytracingFromRender`, M3 and later). Below an effect scale
  of `1` (`r_rt_shadows_scale` or `r_rt_ao_scale` at `0.5` or `0.33`,
  option E) the queries run instead in a fragment pass of their own at
  the effect's size, and the effect's upsample builds the full-size
  result from it as it does for the compute pass. The shadows go to the
  render stage only while `r_rt_shadows_show` is `0`; there they keep no
  history, so `r_rt_temporal` reads `0` for the shadows (the render line
  then ends `; r_rt_temporal reads 0 for the shadows (no history on the
  render stage)`), and they draw what the compute pass draws at
  `r_rt_temporal 0`. The ambient occlusion
  goes there only while `r_rt_temporal` is `0` (so neither its
  accumulation nor its denoiser runs) and `r_rt_ao_show` is `0`; at
  `r_rt_ao_scale 1` also only while the sun (`r_rt_sun`) does not trace
  (its pass, on either path, adds its term to the light the AO makes
  before the lighting resolve) and the shadows are
  either not traced in the view or in the lighting resolve too (the
  shadows' compute resolve, which also draws them at a scale below `1`,
  reads the AO's light); with both in the lighting resolve one resolve
  draws both. The water reflections go there whatever the other effects
  do, at every `r_rt_water_scale` and at every value of `r_rt_temporal`
  and `r_rt_water_show`: their queries run in a fragment pass of their
  own after the lighting resolve, at the traced size, since a reflection
  takes its colour from the resolved picture; what follows the trace (the
  reduced sizes' blur and upsample, the blend) is the same on both paths.
  The sun's queries run in a fragment pass of their own before the
  lighting resolve, at every `r_rt_sun_scale`, over the same two textures
  the compute pass writes; below a scale of `1` the sun's upsample
  follows as it does there. The sun goes there only while `r_rt_temporal`
  is `0` (its accumulation and denoiser run in the compute pass),
  whatever the other effects do and at every value of `r_rt_sun_show`.
  Otherwise each effect's compute pass runs as before. Both
  paths draw the same picture (the card's pins compare them
  within 0.005; TASK61's runbook, `docs/runbook/TASK61.md`, records the
  comparison). The shadows on the render stage take their ray counts
  from the fragment shader, so `r_rt_stats 2` prints their line as for
  the compute pass; its time is the pass at the effect size and its
  upsample below a scale of `1`, and `-` in the lighting resolve, whose
  time is not the shadows' alone. The ambient occlusion on the render
  stage takes no ray counts and no GPU time (`r_rt_stats 2` prints no AO
  line for it). The sun's line counts the same rays on both paths, and its
  time on the render stage is the fragment pass's with the upsample. The
  water's line counts the same rays on both paths; on
  the render stage its time is the fragment pass's, and the three parts
  of it (compact, trace, span) are `-`. The renderer says which
  path each effect took whenever that changes, once the view is drawn, and
  names the render stage only when its pass drew there:
  `ref_metal: rt shadows: render stage (r_rt_stage 1): the queries in the lighting resolve`
  (`... the queries in a fragment pass at the effect size` below a scale
  of `1`), or `ref_metal: rt shadows: compute dispatch (r_rt_stage 1: <reason>)`
  with the condition that sent it there (or that the render stage's pass
  was refused, or that the pass is not open), and
  `ref_metal: rt shadows: compute dispatch (r_rt_stage 0)` when it is set
  back; the same three for the AO with `rt ao`, for the sun with `rt sun`
  and for the water with `rt water`, and the render-stage line of the last
  two always names the pass at the effect size. Where an effect's
  render-stage pass cannot be made, bound or encoded, its compute pass
  draws that same frame, stderr says why once, the effect stays on its
  compute pass, whose line comes with the next frame, and the render
  stage is tried again once the effect was off (`0`), after a
  `vid_restart` and, for the sun, after a map whose sky is under 2 %. A
  value that is not a
  finite number counts as `0`. Not saved; applies from the next frame.

* **r_rt_stats**: When set to `1`, the Metal renderer builds its
  ray-tracing acceleration structures and prints what they hold: when a
  map is loaded, the world's triangles by material (world, sky, water,
  translucent), the doors and platforms with their triangles, the bytes
  of each structure kind and the GPU time of the build; and when the map
  is left, `r_rt_stats` is set back to `0` or the renderer shuts down, a
  summary of the frames since the map was loaded, with the GPU time of the
  per-frame work (the models' updates and the rebuild of the scene's
  instance structure: least, median, 95th percentile and most) and the
  busiest frame's models and triangles. `2` also prints one line per
  frame: the instances, the models' triangles, how many model structures
  were built and updated, what was left out (beams, entities without a
  model, sprites, the view weapon, shells, models it cannot build) and the
  bytes held, and with `r_rt_shadows` on a line for the shadow pass: the
  pixels it ran on, those with a dynamic light in range, those that traced
  a ray and those shadowed, the rays and the pass's GPU time (below
  `r_rt_shadows_scale 1` those three counts are of the traced pixels, and
  the line ends with the traced size and the drawn pixels the upsample
  fell back on, `, traced at WxH, F upsample fallbacks`); with
  `r_rt_ao` on a line for the occlusion pass: the pixels it ran on, the
  world pixels that took a darkening, those darkened and those darkened to
  `r_rt_ao_min`, the pixels facing up (floors) and of them those darkened,
  the rays (at the size `r_rt_ao_scale` traces at), those that met a
  surface and the pass's GPU time (below `r_rt_ao_scale 1`, its default
  `0.5` among them, the line ends with the traced size and the drawn
  pixels the upsample fell back to the world pixels' mean or to no
  darkening on, `, traced at WxH, F upsample fallbacks`, counted only
  where the four traced pixels about a pixel hold different values; there,
  with `r_rt_temporal` above `0`, the darkened pixels and the fallbacks are
  counted on the accumulated darkening, not on the frame's own rays); with
  `r_rt_water` on a line for the reflections: the pixels of the view, those
  it traced (with `r_rt_water_hits 1`, the default, the water and the
  pixels next to it; at `0` every pixel), those of opaque and of translucent water, the rays
  from the eye that looked for translucent water, the water pixels whose
  reflection came from the picture, from a surface drawn on its own, from
  the sky in the picture, from the sky box and from nowhere, and the
  pass's GPU time; at `r_rt_water_hits 1`, the default, also each of its two parts
  (the list of its pixels, the trace) and the time from the first's start
  to the last's end, the pass's time being their sum (the water's marks
  are a draw of the G-buffer raster, timed with it, so there are no
  raster figures; below `r_rt_water_scale 1` the counts from the pixels
  traced to those from nowhere are of the traced pixels, and the line ends
  with the traced size and the drawn pixels the upsample fell back on,
  `, traced at WxH, F upsample fallbacks`); and under the Ray traced presentation with
  `r_rt_temporal` above `0` a line for its accumulation and its 5 x 5
  filter, timed together,
  `ref_metal: rt direct temporal: frame N: X ms` (`- ms` when no time was
  measured); and under the Ray traced presentation the direct light's own
  line, whose fields `r_rt_direct` lists (a pixel whose walk over its lights
  ended because the rest cannot be seen sends fewer shadow rays and is not
  counted as past the bound); and there, with
  `r_rt_direct_models` on, a line for the model pass,
  `ref_metal: rt models: frame N: P model pixels, R shadow rays, O sky, sun and bounce rays, T ms`:
  the model pixels it traced, their shadow rays, their sky, sun and bounce
  rays, and the pass's GPU time (`- ms` when no time was measured),
  followed, on a frame whose model pixels were accumulated
  (`r_rt_temporal` above `0`), by `, accumulated: K kept their history`,
  the model pixels whose history was kept. With `r_rt_temporal` above `0`,
  `2` and above also counts the pixels whose history the accumulation
  threw away (its reject rule: a reset, a pixel that comes into view, a
  change of distance, material or light set), and each of those lines of a
  pass that keeps a history ends with them, after every other field,
  `, rejected N of M (S %)`: N the pixels rejected, M the pixels the
  accumulation judged and S N's share of M to three places (no share when
  M is `0`). M is the shadows' pixels and the occlusion's (of each of the
  two its traced size below a scale of `1`), the world pixels for the
  direct light's `rt direct temporal` line and the model pixels for the
  model pass's; a frame that accumulated nothing, and the reflections and
  the sun, print no such field. Below `2` nothing is counted. At
  `1` and above, with a MetalFX scaler on
  (`r_metalfx`), a 3D view that drops the scaler's history or that of
  `r_rt_temporal` (the history RT-primary's accumulation shares with the
  other effects) prints one line naming both sets of reasons,
  `ref_metal: r_rt_stats: reset: scaler <reasons>, temporal <reasons>`:
  the scaler's as `r_metalfx` lists them, the temporal history's as
  `first` (a map load, a `vid_restart`, a frame that accumulated no view),
  `size`, `rect` and `cut`, and `none` for a history that is kept; with no
  scaler it prints nothing. At any `r_metalfx`, a 3D view that resets
  the sun's history because `r_rt_sun_scale` changed prints the line
  `ref_metal: r_rt_stats: reset: sun scale`, and one that resets the
  shadows' because `r_rt_shadows_scale` changed
  `ref_metal: r_rt_stats: reset: shadows scale` (the water keeps no
  history and prints none). At any `r_metalfx`, a frame of an effect
  traced below the size it is drawn at (`r_rt_shadows_scale`,
  `r_rt_sun_scale`, `r_rt_ao_scale` or `r_rt_water_scale` below `1`)
  whose traced size is not that effect's last one prints
  `ref_metal: r_rt_stats: upsample: <effect> TWxTH of WxH, F fallbacks`:
  the effect (`shadows`, `sun`, `ao` or `water`), its traced size, the
  drawn size and that frame's fallbacks; and the map's summary is followed
  by one line for each such effect,
  `ref_metal: rt: <map>: upsample: <effect> F fallbacks of P upsampled pixels (S %)`:
  P the pixels of the frames it drew below that size since the map
  loaded, every drawn pixel of each such frame (the sky's and the pixels
  the effect does not apply to among them, so the share is of the
  frame), F the pixels the upsample fell back on, and S their share.
  AO's F is a lower bound: it is counted only where the four traced
  pixels about a pixel hold different values. Under `r_rt_stats 2`, P
  and F are the sums of the pixels and the upsample fallbacks of that
  effect's frame lines with a traced size: every frame counted has its
  line, and the only such lines left out are those of the previous
  map's last frames, still in flight when the map loaded. Nothing
  is drawn differently. The objects it makes are
  counted as `rt` in the teardown line. With `0` (the default) nothing is
  built and nothing is allocated for ray tracing. Applies from the next
  frame.

* **r_rt_sun**: When set to `1`, the Metal renderer lights the world's
  dim outdoor surfaces with a ray-traced sun: from each pixel of the
  world whose lightmap is below `r_rt_sunfloor` and which faces the sun,
  one ray goes toward the sun, and a pixel whose ray reaches the sky gets
  new light, the sky's colour times `r_rt_sunscale` times how squarely it
  faces the sun; a ray that meets anything else first (the world, a door
  or platform, a model) or nothing at all leaves the pixel in shadow.
  Water and translucent surfaces let the ray through, up to four of them
  on one ray (a fifth shadows it); the view weapon and
  the player's own model cast no sun shadow. The light is added after
  `r_rt_ao`'s darkening and replaces none of the stock light, so nothing
  is counted twice. The sky's colour is the mean of the sky box's five
  upper faces, scaled so its brightest channel is full. The sun's
  direction is the map's line of `scripts/rt/sun-angles.txt`, which the
  renderer is built with (its low one with `r_rt_sun_low`), or else `r_rt_sun_angles`. A map whose sky
  faces are under 2 % of its face area is drawn as with the setting off,
  and nothing is traced, built or kept for the sun on it (the renderer
  prints the map's share once). Needs a GPU with ray
  tracing and draws the view through the G-buffer (see `r_rt_gbuffer`);
  with `r_fullbright` set (any value but `0`) there is no lightmap and it
  does nothing. With `0`
  (the default) nothing is traced or allocated and the picture is as
  without ray tracing. Saved with the configuration; applies from the
  next frame.
  Its rays run in a compute pass, or, for development, in a fragment
  pass (`r_rt_stage`), with the same picture.
  In the menu it is "sun" of "Ray tracing".
  In the menu it applies at once.

* **r_rt_sun_angles**: The direction of `r_rt_sun`'s sun on a map that
  `scripts/rt/sun-angles.txt` does not list, as `pitch yaw` in degrees:
  the pitch its height above the horizon, `0` to `90`, the yaw its compass
  angle counter-clockwise from the map's x axis, `0` up to `360` (`55 45`
  by default). A value that is not two such numbers counts as `55 45`
  (the renderer says so once). Saved with the configuration; applies from
  the next frame.
  In the menu it is "sun height" and "sun direction" of "Ray tracing: amounts".
  In the menu it applies at once.

* **r_rt_sun_low**: With `1` a map that has a row with the word `low` in
  `scripts/rt/sun-angles.txt` takes that row's direction for the sun: a
  sun that stands low, where the sky of the map shows one, so that light
  falls in flat through the openings and the shadows are long. It counts
  for the sun of *Ray traced* and for `r_rt_sun`, and for the shafts of
  `r_rt_air`. Five maps have such a row: `base1`, `base2`, `base3`,
  `ware1` and `ware2`; every other map stays as it is. `0` (the default)
  reads no such row. It applies from the next frame and is not saved.

* **r_rt_sun_soft**: In *Ray traced* (`r_presentation 3`) of the Metal
  renderer, how wide the sun is, in degrees across, `0` to `12`. A wide
  sun makes a shadow that is sharp where the thing stands and softer the
  farther it falls: with `3` the edge is half a unit wide after 10 units
  and 26 after 500. `0` (the default) is a sun without a width, whose
  shadows are sharp everywhere. A pixel that faces the sun traces four
  rays to it in place of one, to other points each frame, and the accumulation
  (`r_rt_temporal`, or the denoised scaler, `r_rt_denoiser`) makes the
  soft edge of them; with `r_rt_denoiser 0` the edge is grain. The sun of
  the other looks (`r_rt_sun`) does not read it. It applies from the next
  frame and is not saved.

* **r_rt_sun_sky**: Read only, set by the Metal renderer: `1` when the map
  in view has enough sky for `r_rt_sun` (at least 2 % of the world's
  faces, the test that leaves the sun off on a map under it), `0` when it
  has not. The renderer measures each map once, at its first world frame,
  whatever `r_rt_sun` and the presentation in force say, and writes the
  answer then. `1` before any map has been measured; after a disconnect it keeps the last
  map's value until the next world frame. The video menu reads it to know
  whether a switched-on sun runs an effect (for the scaler's and the
  accumulation's greying). A value written to it is put back at the next
  world frame. Not set under another renderer.

* **r_rt_sun_scale**: The share of the 3D view's width and height that
  `r_rt_sun` traces its rays at; not its strength, which is
  `r_rt_sunscale`. `1` (the default) traces every pixel, `0.5` one pixel
  of each 2 x 2 block, a quarter of the rays, and `0.33` one of each
  3 x 3 block. Below `1` each lit world pixel takes whether the sun
  reaches it from the traced pixels next to it on its own surface (the
  same distance, normal and material), and its own angle to the sun, so
  an edge between two surfaces and a shadow's outline on a wall stay
  where they are; a pixel no traced pixel next to it matches takes the
  nearest in distance, and `r_rt_stats 2` counts those. It is a share of
  the size the view is drawn at, so with a MetalFX scaler (`r_metalfx`)
  it applies to the scaler's input. A value is taken as the nearest of
  the three (`1` for `0.67` and above, `0.33` below `0.4`); `0`, a
  negative value or one that is not a finite number counts as `1`. A
  change resets the sun's temporal history (`r_rt_temporal`), which
  `r_rt_stats 1` reports. Saved with the configuration; applies from the
  next frame. Where the device has no ray tracing it does nothing, and the renderer says so at its start (and again after a `vid_restart`):
  `ref_metal: ray tracing: none on this device: the effect scales do nothing`.

* **r_rt_sun_show**: A development view of the Metal renderer's
  `r_rt_sun`: with it on, `1` replaces the 3D view by a mask, black where
  the sun's light was added and white everywhere else, `2` by the pass's
  classes: white lit, red in shadow, blue facing away from the sun, grey
  with a lightmap at or above `r_rt_sunfloor`, black not a world pixel.
  The view weapon, models drawn over the world, particles and translucent
  surfaces are left out of these views. `0` (the default) shows the
  picture; a value above `2` counts as `2`, one that is not a finite
  number as `0`, and a fraction is cut to the whole number below it.
  Cheat-protected: reset to `0` in multiplayer. Applies from the next
  frame.

* **r_rt_sunfloor**: The lightmap level under which `r_rt_sun` adds its
  light, from `0` to `1` in the lightmap's brightest channel: `0.5` (the
  default) lights the surfaces whose lightmap is below half, so bright
  indoor lighting is not blown out; `0` adds nothing, `1` lights almost
  every pixel the sun reaches. A value outside the range counts as the
  nearest end, one that is not a finite number as `0.5`. Saved with the
  configuration; applies from the next frame.
  In the menu it is "sun floor" of "Ray tracing: amounts".
  In the menu it applies at once.

* **r_rt_sunscale**: How strong `r_rt_sun`'s light is: the share of the
  sky's colour a pixel facing the sun squarely gets, `0.35` by default. A
  value below `0` counts as `0`, one above `4` as `4`, one that is not a
  finite number as `0.35`. Not the size the sun is traced at, which is
  `r_rt_sun_scale`. Saved with the configuration; applies from the next
  frame.
  In the menu it is "sun scale" of "Ray tracing: amounts".
  In the menu it applies at once.

* **r_rt_temporal**: The Metal renderer's temporal accumulation of the
  ray-traced effects (RT7): the weight of a pixel's history in the
  exponential blend with the frame's own value, so that the effects are
  steady at low ray counts, `0.9` by default. `r_rt_denoiser` `0` and `2`
  read it as `0` (the denoised scaler does the accumulating). `0` turns it off: no
  history is made, written or read, no denoiser runs, and every frame is
  the same as without it. A value above `0` blends; one above `0.98`
  counts as `0.98`, and a
  negative one or one that is not a finite number as `0`. A young history
  is the plain mean of its samples. The history is read where the
  G-buffer's motion vectors say the point was, and dropped where that is
  off the screen, where the distance from the eye differs by more than the
  eye's move plus 2 units plus 2 % of the distance, where the material id
  differs, or where the set of dynamic lights reaching the pixel changed.
  It starts again on a map load, a `vid_restart`, a camera cut or a
  teleport (a move of more than 256 units on an axis), a change of the
  render size or of the view's rectangle, and on the first frame after
  one that accumulated nothing (every effect off); one effect's history
  also starts again after a frame whose pass it skipped. It accumulates
  `r_rt_shadows` (each light's visibility, before the light is added),
  `r_rt_sun` and `r_rt_ao` (the shadows not on the render stage,
  `r_rt_stage`, where they keep no history), each with its own history and one reset for
  the three. While it is above `0`, the accumulated AO and sun are also
  denoised before the resolve: a 5 x 5 blur guided by the distance from
  the eye and the normal, full on a pixel with one sample in its history
  and fading to none at 16, so a history that has just started again is
  smoothed and a settled one is left sharp; the history keeps the
  accumulation alone. Under the Ray traced presentation
  (`r_presentation 3`) it also accumulates that presentation's light
  (TASK190): the direct light, the sky light, the sun and the bounce,
  summed and before the albedo, with a history of its own, made only under
  that presentation and one reset shared with the others; the same
  rejections apply but the dynamic-light set's, since that light sums every
  light. That light is then denoised by the same 5 x 5 filter, the sum
  rather than each term, each of red, green and blue with its own
  neighbours, by the same guides and the same strength by the sample
  count (TASK190 slice 2); the history keeps the accumulation alone. With
  `r_rt_direct_models` on, the traced model pixels, the view weapon's
  among them, are accumulated in the same history (TASK191 slice 4): each
  model pixel's traced light, before the stock model colour, is read where
  the G-buffer's motion vector says it was (the weapon's is its own
  projection's), by the same rejections, under a key of its own, so a
  model's history never blends with the world's, nor the weapon's with
  another model's; the glow pulse, the minlight floor, overbright and
  gamma are applied to each frame's blend, not averaged. The 5 x 5 filter
  does not run on model pixels. The
  presentation does not set `r_rt_temporal`: the value is the
  user's, and at `0` the presentation's frames are the same as without it.
  `r_rt_ao_show`, `r_rt_shadows_show` and `r_rt_sun_show` show the
  frame's own trace, before the accumulation; `r_rt_direct_show`'s
  terms are shown accumulated, as the picture reads them, except view 2,
  its history starting again when `r_rt_direct_show` changes. The default
  moved from `0` to the design's `0.9` (TASK59 slice 2) once the denoiser
  landed: until then `0` kept every frame as before while the
  accumulation was built; the committed `rt-*` pin scenarios set it to
  `0` so that their frames stay those of the passes alone. While it is
  above `0`, the water reflections of `r_rt_water`, which have no history
  (the warp moves every frame), get a 3 x 3 blur guided by the distance
  from the eye, over the neighbours that hold a reflection on the same
  water (TASK59 slice 2b); at `0` they are the trace's alone, as before.
  The blur runs under RT-primary (`r_presentation 3`) too, which turns
  the water on (TASK190 slice 2). The AO's and the sun's denoiser do not
  run there, since RT-primary reads `r_rt_ao` and `r_rt_sun` as `0`.
  The accumulation's memory, per pixel of the render size, is 112 bytes
  for the three effects (the AO 32, the sun 32, the shadows 48), made
  only for an effect that is on: at 1920 x 1080 that is 232,243,200 bytes
  with all three on, at 3840 x 2160 928,972,800 (about 0.9 GB); the
  reflections' blur adds 4 bytes a pixel while the water is on. A failed
  allocation is logged once and the frames are then the trace's alone;
  for the reflections' blur, once per render size, since a new size tries
  it again.
  Saved with the configuration; applies from the next frame. The page
  "Ray tracing" has it as "accumulate" (0 to 0.98, the
  renderer's own maximum, in steps of 0.02): live when shadows, sun, AO
  or water runs, so also under RT-primary, whose water is on and whose
  light it accumulates; greyed "turn on
  shadows, sun, AO or water first" while none of them runs, and "Retro
  does this itself" under Retro; the
  saved sets and the A/B hold it. Nothing on that page is greyed or
  hidden by device class: the row is the same on every device, and so is
  this cvar's default. Shipped defaults may differ by device class (the
  owner's answer to decision 0014's question, 2026-11-24), as
  `r_metalfx_scale`'s does.
  In the menu it is "accumulate" of "Ray tracing".
  In the menu it applies at once.

* **r_rt_temporal_reference**: A development setting of the Metal
  renderer, the image-quality program's converged reference (TASK110
  slice 3a, `docs/runbook/TASK110.md`). When set to a number above `0`,
  RT7's history (`r_rt_temporal`) is the plain running mean of its
  samples instead of the blend, up to 255 samples, after which each new
  one weighs 1/256, and no denoiser runs: neither the AO's and the sun's
  5 x 5 filter, nor RT-primary's, nor the water reflections' blur. It
  takes effect only where `r_rt_temporal` is above `0` (at `0` no history
  is made, so the denoisers alone are off). Every rejection and reset
  of `r_rt_temporal` still applies, so the mean converges only while the
  same view is drawn again and again. The water reflections keep no
  history, so with the reference on the water is a single frame's trace,
  not converged. It does not change `r_metalfx`: a run that uses the
  reference sets `r_metalfx 0`. `0` (the default) changes nothing;
  a negative value or one that is not a finite number counts as `0`.
  Applies from the next frame. Not saved.

* **r_rt_water**: When set to `1`, the Metal renderer gives water a
  ray-traced reflection, one bounce: from each pixel of water (the
  opaque water and the translucent water in front of the rest of the
  view) one ray goes off the surface in the mirror direction, the flat
  surface's direction tilted with the water's own warp (see
  `r_rt_water_normal`), so the reflection ripples as the texture does.
  What it meets is shown as the picture shows it, lightmaps, dynamic
  lights and the other ray-traced effects included; where it meets the
  sky, the sky in that direction. A surface of the world the view does
  not show (off the screen, or hidden behind something nearer) is drawn on
  its own at the default, `r_rt_water_hits 1`; at `0` it gives no
  reflection, and the water there is drawn as before. A model (a player, a monster, an item, a weapon),
  and at `r_rt_water_hits 0` also a door, a platform or a lift, that the
  view does not show is passed over: the reflection shows what lies
  behind it, as without it, so it does not show its outline. This works
  per face, and up to four hidden faces: past four (one hidden player
  with its weapon is four, a closed door two) the ray is traced against
  the map alone, so a model the view shows behind them is passed too,
  and the reflection there shows what lies behind it (at `0`, nothing of a surface the
  view does not show),
  while a door or a platform there is met (at `0` it is passed over where
  the view does not show it). The reflection is mixed into
  the water's colour by `r_rt_water_reflect`; translucent water keeps
  its transparency. The rays meet the world, the doors and platforms and
  the models, but not the view weapon or the player's own model. Needs a
  GPU with ray tracing and draws the view through the G-buffer (see
  `r_rt_gbuffer`) on a map with water, so every pixel that is not water is
  drawn as with `r_rt_gbuffer 1`: within one level of a colour channel of
  the picture without the effect. On a map without water it does nothing.
  With `r_rt_shadows_show` or `r_rt_ao_show` on, that view is shown without
  the reflections. `r_rt_stage 1` moves its rays from the compute pass into
  a fragment pass that draws the same picture. With `0`
  (the default) nothing is traced or allocated and the picture is as
  without ray tracing. Saved with the configuration; applies from the
  next frame.
  In the menu it is "water reflections" of "Ray tracing".
  In the menu it applies at once.

* **r_rt_water_normal**: How far `r_rt_water`'s reflections ripple: the
  water's warp tilts the surface's direction by up to this much
  (`0.08`, the default, is about 6 degrees, `0` a still mirror). The
  water's surface itself stays flat. A value below `0` counts as `0`, one
  above `1` as `1`, one that is not a finite number as `0.08`. Saved with
  the configuration; applies from the next frame.
  In the menu it is "water ripple" of "Ray tracing: amounts".
  In the menu it applies at once.

* **r_rt_water_reflect**: How much of `r_rt_water`'s reflection is mixed
  into the water's colour, from `0` (none) to `1` (the reflection
  alone); `0.5` by default. Translucent water keeps its transparency
  either way. A value outside the range counts as the nearest end, one
  that is not a finite number as `0.5`. Saved with the configuration;
  applies from the next frame.
  In the menu it is "reflection amount" of "Ray tracing: amounts".
  In the menu it applies at once.

* **r_rt_water_hits**: How `r_rt_water` shades what a reflection meets.
  `1` (the default since TASK168, the owner having approved its look
  under decision 0014): a surface of the map the view does not show (off the screen, or
  hidden behind something nearer) is drawn on its own, its texture and
  lightmap, with the dynamic lights but without their shadows or the
  ambient occlusion; the sky the view does not show comes from the sky
  box.
  `0`: from the picture alone, as described under `r_rt_water`; a
  surface of the world the view does not show gives no reflection.
  At both settings a model (a
  player, a monster, an item, a weapon) the view does not show is passed over, so the
  reflection shows what lies behind it, and neither the model nor its
  outline. This works per face (a shown model's unseen far side is
  passed too) and up to four hidden model faces: past four the ray is
  traced against the map alone, so a model the view shows behind them is
  passed too, and the reflection there shows what lies behind it (at
  `0`, nothing of a surface the view does not show). A brush
  model the view does not show (a door, a platform, a lift) is part of
  the map: at `1` it is drawn on its own like any other surface, so the
  reflection can show where it stands; at `0` it is passed over as a
  model is, within the same four faces (a closed door is two), so it
  leaves no hole in its outline either. Over the
  pool of the test map that fills the 2 to 9 % of the water that had no
  reflection, and changes no pixel outside the water. It costs more GPU
  time: the water's marks, one more draw of the G-buffer raster, and a list
  of the marked pixels before the rays, which only those pixels trace. The
  marks are written into the alpha of the G-buffer's normal attachment, so
  `1` finds the water pixels without a raster pass, depth reload or target
  of its own. The figures below were measured with the separate raster
  that setting used before, and are to be measured again. Measured on an Apple M6 over the
  test map's pool (about 41 % of the pixels water), the pass takes
  4.66 ms of GPU time at 1920 x 1080 against 3.40 ms at `0` with the
  frame rate held to a 60 Hz display, and 1.20 against 0.99 ms not held;
  12.24 against 9.44 ms at 5120 x 2880 held; with `r_metalfx 2`, 3.82
  against 3.46 ms held. A view without water in it costs 2.06 against
  1.33 ms at 1920 x 1080 held. At `0` the pass and its pictures are
  those before this setting existed but for the hidden models it passes
  over, and `0` needs nothing `1` needs:
  where the renderer cannot build what `1` needs, the console says so
  once and `1` draws as `0`.
  A value of `1` or more counts as `1`, a value below `1` or not a
  finite number as `0`. Its menu row is greyed while `r_rt_water` is off.
  Saved with the configuration; applies from the next frame.
  In the menu it is "reflection source" of "Ray tracing".
  In the menu it applies at once.

* **r_rt_water_scale**: The share of the 3D view's width and height
  that `r_rt_water` traces its reflections at. `1` (the default) traces
  every pixel, `0.5` one pixel of each 2 x 2 block, a quarter of the
  rays, and `0.33` one of each 3 x 3 block. Below `1` each water pixel
  takes its reflection from the traced pixels next to it that found
  water of its own kind (opaque water, or translucent water in front of
  the surface behind) with a reflection and lie on the same surface (the
  same distance, normal and material); one that none of them matches
  takes the nearest in distance of those of its own material, and
  `r_rt_stats 2` counts those; one with none of its own material is
  given no reflection and is not counted. A pixel none of them gave a
  reflection keeps the stock water. The blend over the water and the
  translucent faces then read the reflection as at `1`. It is a share of
  the size the view is drawn at, so with a MetalFX scaler (`r_metalfx`)
  it applies to the scaler's input. A value is taken as the nearest of
  the three (`1` above 2/3, `0.33` below `0.4`); `0`, a negative value
  or one that is not a finite number counts as `1`. The reflections keep no history, so a change resets nothing.
  Saved with the configuration; applies from the next frame. Where the device has no ray tracing it does nothing, and the renderer says so at its start (and again after a `vid_restart`):
  `ref_metal: ray tracing: none on this device: the effect scales do nothing`.

* **r_rt_water_show**: A development view of the Metal renderer's
  `r_rt_water`: with it on, `1` replaces the picture by a mask, black
  on every pixel of water the pass found and white elsewhere (the pixels
  that must look as without the reflections), `2` by the pass's classes:
  black not water, green a reflection from the picture, yellow from a
  surface drawn on its own and cyan from the sky box (both with
  `r_rt_water_hits 1`), blue from the sky in the picture, red none. The view weapon, models drawn over the world, particles
  and translucent surfaces are left out of these views. `0` (the
  default) shows the picture; a value above `2` counts as `2`, one that
  is not a finite number as `0`, and a fraction is cut to the whole
  number below it. Ray traced (`r_presentation 3`) reads `r_metalfx` as
  `0` while a view is asked for, so it is drawn unscaled; it goes by the
  value alone, so the scaler stays off on a map without water too, where
  no view is drawn. Cheat-protected: reset to `0` in multiplayer. Applies
  from the next frame.

* **r_rt_windows**: In *Ray traced* (`r_presentation 3`) of the Metal
  renderer with `r_rt_water 1` and `r_rt_water_hits 1`, as that look has
  them, the glass of a window mirrors the room before it: faintly from
  the front, a twentieth of the light, and more at a slant by Schlick's
  rule for a pane, a tenth at 60 degrees, more than half at 80 and all
  along the glass; what is behind the glass fades by the same part. The
  mirror is the one of still water: the room and the sky, monsters with
  `r_rt_mirror_models 1`, the player with `r_rt_body`, a burst's fire
  with `r_burst 1`. Streaks in the window's own picture dull it. Which
  faces are glass is a list of picture names in the renderer
  (`docs/runbook/TASK462.md`); water, slime, lava, screens, laser light
  and force fields are not. `0` (the default) is the window of before,
  and *Stock*, *Enhanced* and *Retro* are the same at any value. If its
  pipeline cannot be built the log says `ref_metal: r_rt_windows is
  off: ...` once and the windows stay as they were. Not saved. Applies
  from the next frame.


### The speed measurement

"measure speed" on the page "Video", the command `optimize speed`
([doc/050_commands.md](050_commands.md#optimize)), writes `vid_gpu_speed` and uses these.

* **metal_gpu_busy**: `<frames> <milliseconds>`: the frames that the GPU has
  drawn since `optimize speed` began and the time that it worked on them,
  written by the Metal renderer at the end of each frame only while
  `optimize_state` is `3`. The time is Metal's own (`GPUStartTime` and
  `GPUEndTime` of the command buffers), without the copy to the display's
  drawable, which may wait for the display. Not saved, and it means nothing
  outside a measurement. A server's line that changes it ends the measurement
  with no result.

* **metal_presented**: The frames the Metal renderer has presented since
  it started (those without a drawable left out), written by the
  renderer at the end of each frame only while `optimize_state` is not
  `0`. A count that falls after the first frame of the demo was drawn says
  that the renderer started again in the middle of the measurement, which
  then ends with no result. Not saved, and it means nothing outside a
  measurement.

* **optimize_demo**: The demo that `optimize speed` plays, a file under
  `demos/`. `demo1.dm2` (the default) is the stock demo. Of a demo recorded
  across a level change only the first level is timed. The name is refused when it holds `..`, a
  colon or a backslash, starts with a dot or a slash, holds a character
  other than a letter, a digit, `_`, `-`, `.` or `/`, or does not end in
  `.dm2`; it is handed to the demo playback as a name, never put into a
  console line. Saved with the configuration.

* **optimize_state**: Read only: `3` while `optimize speed` measures, `0`
  otherwise. The console cannot set it. The Metal renderer reads it and
  changes nothing while it is `0`. Not saved.

## Gamepad

In the menu each setting of this section that the menu has applies at once.

* **in_initjoy**: Chooses the preferred gamepad to initialize, starting
  with `1` (default); `0` disables gamepad usage. Can only be set from
  command line.

* **joy_labels**: Defines style of button labels in binding menus. Note
  that binding through console only uses the SDL nomenclature (`0`).
  Default is `-1`, which is autodetected.
  - `-1`: *Autodetect*: an Xbox, PlayStation or Switch controller gets
    its own names, any other controller the Xbox ones (`1`); with no
    controller, or with the iOS touch controls, `0`
  - `0`: *SDL*, face buttons appear as cardinal points
  - `1`: *Xbox*, with One / Series X / S labels
  - `2`: *Playstation*, 4 & 5 format
  - `3`: *Switch*, traditional Nintendo button format

* **joy_autobind**: When `1` (default), the first physical controller
  opened while no controller button is bound by the person (each one is
  unbound or holds its own default, in the person's own bindings, the
  ones `config.cfg` saves) gets the default mapping of
  [doc/020_installation.md](020_installation.md#controllers) on the
  buttons the person left unbound; a button a server bound keeps the
  server's binding. Either way this cvar turns to `0` once that first
  controller is opened. So it happens once: a button unbound later
  stays unbound, a binding of the person's is never replaced, and a
  server's `unbindall` does not count as unbinding. Nor does a value
  that a server gives this cvar count here: the person's own one
  decides, and the `0` is saved as theirs when a controller is opened.
  If a server changes this cvar and no controller is opened before the
  person quits, it is not saved, and the next start may fill the
  buttons again. Setting it to `1`
  again fills the defaults at the next connect only while no
  controller button holds a binding of the person's; with one, nothing
  is filled. To get the defaults back,
  unbind the controller buttons (`unbind` each, or delete their `bind`
  lines from `config.cfg`), set `joy_autobind 1` and connect the
  controller again. Where a server has set it to `1` already, type
  `set joy_autobind 0` first: the same `1` typed over the server's does
  not become the person's. Or choose "mouse and keys..." in the options menu,
  then "gamepad's own", then "apply". The iOS touch controls do not count as a
  controller.

* **joy_confirm**: Style of a controller's *confirm* and *cancel* buttons
  in menus. As with the previous one, `-1` autodetects. The touch controls
  of an iPhone or iPad do not follow it: there the button named "OK"
  confirms and the one named "Back" cancels.
  - `-1`: *Autodetect*, sets to `1` if Nintendo gamepad, `0` otherwise
  - `0`: *Standard style* - SOUTH to confirm, EAST to cancel
  - `1`: *Japanese style* - EAST to confirm, SOUTH to cancel

* **joy_sensitivity**: Simple sensitivity adjustment for yaw and pitch.
  Changing this applies a preset that adjusts the advanced cvars listed
  below. When a server changes it, its preset is in force for the session,
  and `config.cfg` keeps your own values of those cvars. Default `3`.
  In the options menu it is "gamepad...", which is also the look speed of the
  touch controls. Where you set the cvars below one by one it says "custom",
  also while a server's preset is in force, and asks before a step puts a
  preset in their place. The menu has them on the page "Stick tuning"
  ("gamepad...", "stick tuning..."), by the names in quotes:
  - **joy_yawspeed**: "turn speed". How quickly the view turns left or right
    in degrees per second. Default `160`.
  - **joy_pitchspeed**: "pitch speed". How quickly the view looks up or down in
    degrees per second. Default `120`. A value below 0 turns up and down
    round: "invert look" of the page "Gamepad".
  - **joy_extra_yawspeed**: "extra turn speed". Additional yaw speed that
    is applied when the stick is fully deflected. Default `220`.
  - **joy_extra_pitchspeed**: "extra pitch speed". Additional pitch speed
    that is applied when the stick is fully deflected. Default `0`.
  - **joy_ramp_time**: "ramp time". Ramp-up time required for any extra yaw
    or pitch speed to be fully applied. Default `0.35` (350 milliseconds).

* **joy_advanced**: Has no effect. It showed the five cvars above in the
  menu, which has them on a page of their own now; a `config.cfg` keeps its
  line. Default `0`.

* **joy_layout**: Allows to select the stick layout of the gamepad.
  - `0`: *Default*, left stick moves, right aims
  - `1`: *Southpaw*, left stick aims, right moves
  - `2`: *Legacy*, left moves forward/backward and turns, right strafes
         and looks up/down
  - `3`: *Legacy Southpaw*, swapped sticks version of previous one
  - `4`: *Flick Stick*, left stick moves, right checks your surroundings
         in 360º, gyro required for looking up/down
  - `5`: *Flick Stick Southpaw*, swapped sticks version of last one

  In the menu it is "stick layout" of the page "Gamepad". Without a gyro in
  the gamepad it lists Flick Stick as "(n/a)", which cannot be chosen, unless
  one of the two is in force already.

* **joy_forwardsensitivity**: Ramp-up proportion for moving forward and
  backward; affected axis depends on `joy_layout` value. Default `1.0`.

* **joy_sidesensitivity**: Ramp-up proportion for moving side to side;
  affected axis depends on `joy_layout` value. Default `1.0`.

* **joy_left_deadzone** / **joy_right_deadzone**: Inner, circular
  deadzone for each stick, where inputs below this radius will be
  ignored. Default is `0.16` (16% of possible stick travel).

* **joy_left_snapaxis** / **joy_right_snapaxis**: Ratio on the value of
  one axis (X or Y) to snap you to the other. It creates an axial
  deadzone with the shape of a "bowtie", which will help you to do
  perfectly horizontal or vertical movements the more you mark a
  direction with the stick. Increasing this too much will reduce speed
  for the diagonals, but will help you to mark 90º/180º turns with Flick
  Stick. Default `0.15`.

* **joy_left_expo** / **joy_right_expo**: Exponents on the response
  curve on each stick. Increasing this will make small movements to
  represent much smaller inputs, which helps precision with the sticks.
  `1.0` is linear. Default `2.0` (quadratic curve).

* **joy_outer_threshold**: Defines the outer boundary where stick input
  is considered to be at maximum. A small amount may be needed for some
  controllers. Additionally, this cvar defines the boundary where any
  extra yaw or pitch speed is applied. Default `0.02` (outer 2% of
  stick range).

* **joy_trigger**: Trigger pressure required to register it as a
  button press. Default `0.2` (20% of total trigger displacement).

* **joy_flick_threshold**: Used only with Flick Stick, specifies the
  distance from the center of the stick that will make the player flick
  or rotate. Default `0.65` (65%).

* **joy_flick_smoothed**: Flick Stick only, rotations below this angle
  (in degrees per frame) will be smoothed. Reducing this will increase
  responsiveness at the cost of jittery movement. Most gamepads will
  work nicely with a value between `4` and `16`. Default `16`.

* **gyro_mode**: Operation mode for the gyroscope sensor of the game
  controller. The game takes a gyroscope only with an acceleration sensor in
  the same controller; without the two "gyro..." is grey in the menu, with the
  reason. Options are `0` = always off, `1` = off with the
  `+gyroaction` bind to enable, `2` = on with `+gyroaction` to
  disable (default), `3` = always on.

* **gyro_space**: How motion input is converted into yaw and pitch
  rotations. `0` = local space, `1` = player space (default),
  `2` = world space.

* **gyro_local_roll**: How gyro roll contributes to turning when using
  local space. `0` = off, `1` = on (default), `2` = inverted. In the menu it
  is grey in the other two spaces.

* **gyro_yawsensitivity**: How quickly the view turns left or right. A
  value of 1.0 means one full rotation of the controller rotates the
  in-game view by 360 degrees. Default `2.5`.

* **gyro_pitchsensitivity**: How quickly the view looks up or down.
  Default `2.5`.

* **gyro_tightening**: Threshold of rotation, in degrees per second,
  below which gyro input is reduced to stabilize aiming. Default `3.5`.

* **gyro_smoothing**: Threshold of rotation, in degrees per second,
  below which gyro input is averaged to reduce jitter. Default `2.5`.

* **gyro_smoothing_window**: The smoothing window size, in seconds.
  Default `0.125`.

* **gyro_acceleration**: Toggles the use of gyro acceleration.
  `0` = off (default), `1` = on. In the menu the multiplier and the two
  thresholds below are grey while it is off.

* **gyro_accel_multiplier**: Multiplier that increases gyro sensitivity
  when rotating the controller quickly. Applied linearly, ramping up
  from the lower to upper threshold. Default `2.0`.

* **gyro_accel_lower_thresh**: The lower input threshold, in degrees per
  second, from which acceleration starts ramping up towards the upper
  threshold. Default `0`.

* **gyro_accel_upper_thresh**: The upper input threshold, in degrees per
  second, at which full acceleration is applied. Default `75`.

* **gyro_calibration_(a/x/y/z)**: Offset values on each axis of the gyro
  which helps it reach true "zero movement", complete stillness. These
  values are wrong if you see your in-game view "drift" when leaving
  the controller alone. As these vary by device, it's better to use
  "calibrate" of the options menu's "gamepad...", "gyro..." to set them.

* **joy_haptic_magnitude**: Haptic magnitude value, By default this cvar
  is `0.0` or disabled. Valid values are positive, e.g. 0..2.0. In the menu
  it is "rumble" of the page "Gamepad", grey where the gamepad has no motor.

* **joy_haptic_filter**: List of sound file names produced haptic
  feedback separated by space. `*` could be used for replace part of
  file name as regular expression. `!` at the beginning of value could
  be used for skip file name equal to value.

* **joy_haptic_distance**: Haptic maximum effect distance value, By
  default this cvar is `100.0`. Any positive value is valid. E.g. effect
  of shoot to a barrel has 58 points when player stay near the barrel.

* **s_feedback_kind**: Select kind of controller feedback to use. By
  default this cvar is `0`. Possible values:
  - `0`: Rumble feedback,
  - `1`: Haptic feedback.

### Touch controls

In the menu each setting of this section that the menu has applies at once.

The touch controls drive a virtual gamepad named "Touch controls" with
the fingers, so the gamepad cvars above (sticks, deadzones, the
bindings of the gamepad keys) apply to them as to a physical
controller. `in_initjoy 0` also turns them off. They are shown and
pressed only while touch is the only input, see `in_touch`.

The layout is made inside the screen's safe area, clear of the rounded
corners from iOS 26. The left half is the move stick and the right half
the look stick, both floating: the origin is where the finger lands. In a
landscape or square safe area buttons are in the lower right (fire, jump,
use item, crouch, next weapon, previous weapon) and at the top (inventory,
menu, console, help computer). In a safe area taller than it is wide the
sticks are at the bottom, in the lower two fifths at most; on top of them
fire, jump and use item are at the right edge and crouch, next weapon and
previous weapon at the left; the four others stay at the top.

Each button but the menu button presses a key of the virtual gamepad and
does what that key is bound to: inventory is `BTN_BACK`, help computer
`DP_UP` and previous weapon `SHOULDR_LEFT`. With the default bindings a
second tap on inventory or help computer closes it.

While the inventory is open, the previous weapon and the next weapon
button are labelled `^` and `v` and move the selection in its list up and
down: they press `DP_LEFT` (`invprev`) and `DP_RIGHT` (`invnext`). Use item
uses the selected item, and every other button and both sticks do what they
always do. The labels change when the server's answer to the tap on
inventory arrives; until then the two still change the weapon, as they say.
A finger that is on one of the two at that moment has to lift before it
presses again.

The controls are drawn with outlines inside the safe area, nothing else
is added to the frame: in the game a ring for each stick (where a finger
is down, the ring is under it with a knob) and the buttons; in a menu,
the console or a chat message a d-pad, OK and Back (the d-pad buttons,
`BTN_SOUTH` and `BTN_EAST` of the virtual gamepad) and the console
button. A button that is held is filled. With `in_touch` `0` the game has
the menu button alone. Nothing is drawn while a keyboard or a physical
gamepad hides the controls (`in_touch`).

* **in_touch**: Turns the touch controls on. Default `1` on iOS and `0`
  elsewhere. It applies at once, whether the menu, the console or a loaded
  configuration changes it. `0` lets go of every button and stick that is
  held, and leaves only what the menus need while touch is the only input:
  the menu button in the game, and the d-pad, OK, Back and the console
  button in a menu, the console or a chat message, where a menu's items can
  still be tapped, so that a person with no keyboard or gamepad can turn the
  controls on again. While a scoreboard,
  the help computer or the inventory is up, the menu button's first press
  puts it away and counts as any key, which ends a deathmatch intermission
  after its five seconds; if it is still up, the next press opens the menu.
  A connected keyboard
  or gamepad hides those too. With `1` the controls are shown while touch is
  the only input: a connected hardware keyboard hides them in the game, the console
  and a chat message but not in a menu, a connected physical gamepad, which
  is used instead, hides them everywhere, and they come back when it is
  disconnected. Hidden controls take no touch. On iOS touches are never mouse
  clicks, whatever its value. Where there is no touch screen (everywhere but iOS) it does
  nothing: a `1` is said once in the console and the controls stay off.
  The row "touch controls..." of the options menu is there on an iPhone
  and iPad only, with or without a gamepad, so that touch controls turned off
  can be turned on again. Its name opens the page with the two settings below.

* **in_touch_scale**: Size of the buttons and the stick radius, from
  `0.5` to `2`; a value outside is held to the range. Default `1`. The
  "touch size" of the page "Touch controls". On a phone held upright the
  buttons are never smaller than 44 points, so there only the stick radius
  changes below about `0.9`, and only the buttons grow above about `1.1`.

* **in_touch_swap**: `1` mirrors the layout, the move stick on the right
  and the buttons on the left. Default `0`. "left-handed" of the page
  "Touch controls".

On iOS, tvOS and visionOS, a first start (no `config.cfg` yet) binds the
gamepad keys that are not bound, once per start (a change of the game
directory does not bind again): `TRIG_RIGHT` to `+attack`, `BTN_SOUTH`
to `+moveup`, `BTN_EAST` to `+movedown`, `BTN_NORTH` to `weapnext`,
`BTN_WEST` to `invuse`, `SHOULDR_LEFT` to `weapprev`, `SHOULDR_RIGHT` to
`weapnext`, `BTN_BACK` to `inven`, `DP_LEFT` to `invprev`, `DP_RIGHT` to
`invnext`, `DP_UP` to `cmd help` and `BTN_MISC1` (the console button) to
`toggleconsole`. A binding that is already there is kept, and `START` is
the menu key. A `config.cfg` written before `DP_UP` was in this list
leaves it unbound, unless the player or the first connected controller
bound it, and the help computer's button then only prints that the key
is unbound ("DP_UP (258) is unbound, hit F4 to set."): bind it with
`bind DP_UP "cmd help"` in the console, or by touch on the gamepad
page's "buttons..." ("help computer", OK, then the d-pad's up).
The same goes for `DP_LEFT` and `DP_RIGHT`, which move the selection in
the open inventory, by touch and on a controller: bind them with `bind
DP_LEFT "invprev"` and `bind DP_RIGHT "invnext"`, or on that page ("prev
item", OK, the d-pad's left; "next item", OK, the d-pad's right). Other
platforms bind none of them. The on-screen keyboard of iOS shows only
while the console, a chat message or a menu's text field takes text. It
is plain text: no autocorrect, no prediction and no capital for the
first letter. If the system hides it (the hide key of an iPad) while
text is still wanted, it is shown again, a few times in a row at most,
so a keyboard that cannot be shown (a hardware keyboard) is not asked
for on every frame. If the system's text input cannot be set up as plain
text, the keyboard stays off.


## cvar operations

cvar operations are special commands that allow the programmatic
manipulation of cvar values. They can be used for scripting and the
like.

* **dec <cvar> [val]**: Decrements the given cvar by `1` or the optional
  value `val`.

* **inc <cvar> [val]**: Increments the given cvar by `1` or the optional
  value `val`.

* **reset <cvar>**: Reset the given cvar to its default value.

* **resetall**: Reset all known cvar to their default values, but for `game`,
  `vid_gl3_taken` and `cl_md5_given`.

* **toggle <cvar> [val0] [val1]**: Toggle the given cvar between `0` and
  `1`. If the optional arguments `val0` and `val1` are given, the cvar
  is toggled between them.

## Pin harness

These are set by `scripts/pins.sh`, never by a player. They look like
cvars on the command line but are not cvars: the engine reads them once
from its own command line, in exactly the form `+set <name> <value>`,
before any config file runs, and keeps the values where nothing else can
change them. A `set` of the same name in a config file, on the console
or from a server's stufftext (with or without flags such as `a`) only
creates an unrelated cvar that the engine never reads. Their values name
files, which is why. When one is given more than once the last occurrence is used, but any
refused occurrence switches the harness off for the whole run, even if a
later one is valid. If any of them holds a refused value (see below),
the harness is off and no screenshot is written at all. With none of
them given the engine behaves exactly as before.

* **pins_dir**: When given, every screenshot is written into this
  directory as an uncompressed 24-bit TGA named
  `<pins_scenario>-<frame>.tga` plus a line in `manifest.txt` (file
  name, renderer, size), and `scrnshot/` is not touched. Refused when
  empty, when it contains `..`, or when it does not fit the engine's
  path buffer; a frame path that would not fit is never opened. An
  absolute path is accepted. Default: not given.

* **pins_scenario**: The file-name prefix for frames written into
  `pins_dir`. Must match `[a-z0-9_][a-z0-9_-]*`. Default: `pin`.

* **pins_capture**: While a demo plays, capture every Nth rendered frame,
  after the frame is complete and before it is presented (while a
  cinematic started with `demomap <name>.cin` plays, every Nth cinematic
  frame instead, and a cinematic that cannot be opened ends the engine
  with a non-zero exit status); when playback ends, quit so a scenario
  run is unattended; and if the renderer named
  by `vid_renderer` fails to load, stop with an error instead of falling
  back to Metal. While it is on, `config.cfg` and
  `autoexec.cfg` are neither executed nor written, and an error that
  would drop to the console (a demo that cannot be opened, for example)
  ends the engine with a non-zero exit status, as does a demo file that
  ends before its end marker. Needs `pins_dir`. Must be a non-negative
  integer of digits only (no sign, no spaces). `0` (the default)
  disables all of this.

* **pins_record**: When given, every call the client makes into the
  renderer during the first renderer session of the run is recorded to
  a trace file of this name inside `pins_dir` (`scripts/pins.sh record`
  passes `trace.q2r`): registrations with stable ids in place of the
  renderer's pointers, each `refdef_t` copied in full, every 2D draw,
  the point of each captured frame, a string table naming the models,
  skins and pics registered, a frame index, and the values of the
  renderer cvars a replay may restore (names starting with `gl1_`,
  `gl_`, `r_` or `vid_`, and `gl3_colorlight`, that are not
  write-protected, latched, userinfo or serverinfo; no other cvar, so never the player's
  name or the server address book). A renderer restart is not
  recorded again. The file is streamed to disk; a failed write or a
  recorder limit (1 GiB of records) ends the recording with one message
  and the game carries on. The trace embeds data derived from the game
  data: it stays in the pin store and is never committed or uploaded.
  Must be a plain file name matching `[A-Za-z0-9_][A-Za-z0-9_.-]*` and
  ending in `.q2r` (so it never names a pin frame or the manifest), at
  most 63 characters, without `..` or a directory part. Needs
  `pins_dir`. Default: not given, nothing is recorded and no file is
  opened.

* **pins_replay**: The path of a trace written by `pins_record`. Once the
  renderer named by `vid_renderer` is loaded, the engine feeds the
  trace to it frame by frame instead of running the game: no server,
  no demo, no sound and no input run, and no `+` command after the
  `+set` arguments is executed. Where the live run captured a frame,
  the replay takes a screenshot at the same point of the frame, so the
  frames land in `pins_dir` with the same names and numbers; after the
  last frame of the trace the engine quits. The trace is untrusted:
  the renderer is handed only values the live client could have handed
  it. Every name is shorter than 64 bytes and every registration names
  what the trace's string table holds, or the trace is refused; a 2D
  draw outside the frame is skipped; every other value is bounded. A
  replay is a pin run like a capture: it never reads or writes
  `config.cfg` or `autoexec.cfg`, and an error that would drop to the
  console stops the engine. The engine stops with
  an error (non-zero exit status) when the trace cannot be opened, was
  recorded at another size (`r_customwidth`, `r_customheight`) or for
  another renderer API version, was never finished, is damaged, or
  when the renderer fails to load (there is no fallback). Must be a
  path of `A-Z a-z 0-9 _ . / -` without `..`, whose file name starts
  with a letter, digit or `_` and ends in `.q2r`. Needs `pins_dir`;
  refused together with `pins_record`. Default: not given.
  At the start of the trace the replay restores the renderer cvars the
  live run had (the trace's cvar snapshot), so the replay needs none of
  the scenario's settings on its command line. It sets a cvar only when
  it exists in this engine, its name starts with `gl1_`, `gl_`,
  `r_` or `vid_` or is `gl3_colorlight`, it is not write-protected, latched, userinfo
  or serverinfo, it does not choose the renderer, the window, the
  display mode or a library (`vid_renderer`, `vid_fullscreen`, `r_mode`
  and the like), and its value is printable text; everything else in
  the snapshot is skipped and counted in the line the replay prints at
  the end. The restored values are never saved.

* **pins_seed**: A fixed seed for the engine's random numbers, for a
  record or a replay: with it, `pins_record` and `pins_replay` reseed the
  engine's generator from this number whenever a map's models are
  registered, so particles and explosions draw the same random numbers
  in every run. Without it (every normal game) the generator is seeded
  from the operating system as before. It never reaches the game
  module's own generator, the dedicated server, or the server's
  connection challenge, which is drawn from the operating system
  directly. Must be 1 to 9 digits without a leading zero (`0` itself
  is accepted). Refused without `pins_record` or
  `pins_replay`. Default: not given.

## Environment variables

These are read from the process environment, not from the console, and
are not cvars. They belong to the Metal renderer.

* **MTL_GPU_TIME**: When set (to anything, even empty) before the
  Metal renderer starts, it prints one line to standard error for each
  command buffer it commits, `ref_metal: gpu_ms <ms>`, the buffer's GPU
  time in milliseconds, with ` frame` appended for the frame's last
  buffer; the frame's drawing is then committed on its own, so its time
  leaves out the wait for a drawable. A measuring aid. Read once.
  A frame's GPU time is the sum of these lines up to and with the one
  that ends in ` frame`; the benchmark and the MetalFX report both take
  it so. The copy to the window is committed after that line, so its
  time counts in the next frame's sum. The sum is not the time the GPU
  was busy: buffers that ran at the same time count twice. In recorded
  runs the sum over a timedemo was above its wall time by up to 11 % with
  `r_vsync 0`, where the copy has a queue of its own, and by up to 0.6 %
  with `r_vsync 1`.

* **MTL_RT_STAGE_FAIL**: Development (FIX379): makes the native Metal
  renderer refuse the render-stage pass that `r_rt_stage 1` asks for,
  once its encoder is made (in the lighting resolve, where the shadows and
  the ambient occlusion have no pass of their own, when it is asked for),
  so the compute pass draws in its place. It takes exactly `all` (the
  four effects), `shadows`, `ao`, `sun` or `water`, with any blanks after
  it (the console's `setenv` leaves one). Not set, or empty, it refuses
  none; any other text refuses none too and is told once on standard
  error. With `r_rt_stage 0` it refuses nothing. Read each time the
  ray-tracing scene opens: when the first ray-traced effect goes on, and
  again when one goes on after the last was turned off (`r_rt_stats`
  alone keeps the scene open too).

* **MTL_RETRO_TIME**: When set (to anything, even empty) before the
  native Metal renderer draws its first Retro frame (`r_presentation
  2`), it prints one line to standard error for each Retro
  post-process pass, `ref_metal: retro_ms <ms>`, the pass's GPU time in
  milliseconds from timestamps sampled at its encoders' stage
  boundaries (the span from the start of its first encoder to the end
  of its last, which can overlap the work before it); on a device that
  samples none there it says so once and prints nothing more. Under
  `timerefresh 1`, which draws 128 views in one frame, the lines repeat
  the last 32 passes' times. A measuring aid. Read once per renderer
  start.
