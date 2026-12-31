# Portmanbeau Quake II Commands

This list explains all commands that Portmanbeau Quake II has beyond those of the original clients. All of the
original clients (Vanilla Quake II) commands are still in place.

<a id="server-text"></a>**What a server may not run.** A server can send the
client console commands, and a demo holds such text too. The client runs them,
but for a few that only the player may give: [bind_gamepad](#bind_gamepad),
[bind_wasd](#bind_wasd), [condump](#condump),
[import_md5](#import_md5), [optimize](#optimize), [rcon](#rcon), [setenv](#setenv),
[upscale_cancel](#upscale_cancel), [upscale_textures](#upscale_textures),
[vid_preset](#vid_preset), the
`save` of `rt_preset`, the `writeip` of `sv`, which replaces your `listip.cfg`,
on iOS [ios_orientation](#ios_orientation) and, in a
test build, [in_probe](#in_probe). Five more end or replace a game or a
savegame of yours: `demomap`, `gamemap`, `load`, `map` and `save`. Of these
texts only that of the game you run in this program may give those, as a mod
does for a level change, and so may an `rcon` command to it; the text of a
server you joined and of a demo may not. Such text runs no file but one whose
name ends in `.cfg`: `exec` refuses any other name from it, with one line in
the console. Such a server changes the level and reconnects you with commands
that it still may give (`changing`, `reconnect`, `precache`). None of these
texts may set the cvars `allow_download`, `allow_download_maps`,
`allow_download_models`, `allow_download_players`, `allow_download_sounds`,
`logfile`, `log_stats`, `nextdemo`, `nextserver`, `r_gpu`,
`r_hdr_headroom`, `r_metalfx_modes`, `r_rt_available`, `rcon_address`, `rcon_password`,
`s_sdldriver`, `vid_gl3_taken`, `vid_gpu_speed` and
`vid_preset_saved`, or take the value of `rcon_password`: a line of a server's that would hold it is
discarded. The refusal is one line in the console, and nothing changes. When a player-only command, or a line with
the password, is refused because of a `$` value in the line, a second line
names that cvar. An alias, a key or a cvar's value that a server wrote counts
as that server's text when the player uses it, in a later game of their own
too, the name of the game directory (`game`, `gamedir`) included. So does a
file that it sent, when you run it with [exec](#exec-sent), and
a text that a mod writes into a cvar, as that of the game that runs here; the
player's own console, keys, aliases, config files and menus are not refused in
this way (`import_md5` and `upscale_textures` have further limits, given
there). One exception. When a server changes the game directory, and when
yours comes back after that, the config files run again: `rcon` and the value
of `rcon_password` are refused in them then, no line of them is sent to a
server (below), and the rest runs as yours. An error in one of them, a
`disconnect` for one, ends that line and not the game: the console shows it
behind the message that ended the connection, and the rest of the files runs.
Commands of a server that still wait when its connection ends are dropped. The
aliases, keys and values that it made stay until you set others or the game
ends, since a mod may send them once for many levels and connections; where one
has a name that your config files or keys use, its text runs there, still as that
server's.
The list of these commands, and of those a server may run with what each of
them does, is in
`tests/baselines/player-only-commands.txt` in the source.

**What a server does not get to read.** A line that the client does not know as
a command, an alias or a cvar goes to the server, as the commands of a mod need.
That holds for what you type, bind or write in a file or an alias of yours, and
for what the server itself sends. But when the text of a server you joined, or
of a demo, runs one of your files (`exec`), names an alias of yours, or runs a
value that it did not write itself with `vstr`, and when a server is why your
config files run again, no line of these is sent to a server: not an unknown
command, not `cmd`, `say` or another command that only the server knows, and not
`download` or `packet`. The rest of the file, the alias or the value runs as
before. One line in the console names the first command that was not sent. An
alias or a key that such a file makes does send what it holds when you use it,
and so does what it names, a second alias or a file for one; and when you run
the file yourself, with `exec`, all of it is sent. A value that a loaded savegame
changed counts as a server's here, since the file does not say who wrote it. A
server can still ask for the value of a setting with `$name` in a line of its own,
but for `rcon_password`; mods do. `dir`, whoever gives it, lists nothing outside
the search path: a name with a `..` between slashes is refused. The game that you
host in this program is not held to this: a file or an alias of yours that its
text names is sent to it.

A line of yours does not run where a server's value would choose what is done
with something that is not the server's alone: the server could read it. A
server's value is the value of a cvar that a server wrote, alone or together with
words of yours (also a value of the running game's that was put back, one that a
loaded savegame changed, and one that the engine derives from a value of a server's
or of the running game's, as `gender` from `skin`); only a value that it wrote
alone, or that follows from one, is the server's alone, and everything else in a
line is somebody else's. Two kinds of line are not run. The
first has a server's value in front of its first word, in it or at its end, also
an empty one, and anything of somebody else's anywhere in the line: `$mode hello`
and `say$mode hello`, where a server has set `mode`. The second is a line of
`alias` or `bind` with a server's value anywhere in it and anything of somebody
else's behind the name: `alias hi say $mode hello`. A value that is not the
server's alone counts anywhere in such a line, in the name too, and so does a
name of your own with a server's value in front of it, in it or at its end,
also an empty one (`alias $mode hi`). No alias or key is made, so a name that
was no alias before goes to the server as an unknown command when you use it. The
console says `Not run: the value of mode counts as a server's, and it stands in
this line's command, or beside other words in a line of alias or bind.` For an
alias or a key, put the text in quotes: `alias hi "say $mode hello"` and
`bind k "say $mode hello"` keep the `$mode`, the value comes in when the text
runs, and the command is your own `say`. Or make the value yours: give the cvar
another value first and then the one you want, since writing the same value
again leaves it the server's. `$mode` with nothing else in the line runs, as
`vstr mode` does, and so does `alias hi $mode`, where the server wrote the value
alone. A line other than `alias` or `bind` whose command is a word or a value
of your own, with a server's value further back (`say $mode hello`), runs as
before.

* **alias <name> <commands>**: Makes a new command of others, separated by
  `;`, which are put in quotes together: `alias zoomin "fov 40; sensitivity 1"`.
  Without arguments, lists the aliases. <a id="started-text"></a>An alias may
  run itself again if it holds a `wait`: such a loop runs once a frame for as
  long as the game does, and while it runs nothing that you type and no key's
  command has its turn. That is so too when the loop changes the game directory:
  only a loop that goes on in the config files of the directory it changes to
  lets what you type run. Without a `wait` it would never end, so what the
  commands of one frame can start is limited, whether by an alias, `vstr`,
  `exec` or a change of the `game` directory: 1 MiB of text, where a short text
  counts as 256 bytes, a short file as 1 KiB and a change of the directory as
  64 KiB. That is at most 4096 aliases, 1024 files or 15 changes of the
  directory in one frame, and fewer with long files, since each file that runs
  counts too. A directory that waits for the next level, because a game runs,
  counts by its config files alone. Where the game runs your commands twice in
  a frame, each time counts by itself. The time is limited as well: behind the
  first 16 aliases, files and changes of a frame, others are started for ten
  seconds only, so that a loop with a slow command (`snd_restart`) ends too. At
  either limit the console says `Stopped at "<command>": too much
  text started by other text in one frame.`, all that the commands of that
  frame had queued is dropped, the rest of a config file too, and the game goes
  on. What you type afterwards runs. What a server, or the game that you host
  in this program, sends or makes run is counted by itself, over the whole
  frame, the change of the directory as 256 KiB, which is four changes at most,
  and the line says `a server's`: then only its text is dropped, and with it the
  rest of a file of yours that the server itself ran with `exec`, or that a line
  of yours ran by a server's value (`exec $mode`). Your config files that run
  again because the server changed the directory are kept. A connect message
  that changes the directory uses up the same count, and one change more than is
  left of it ends the connection, with a line that says so.

* **cycleweap <weapons>**: Cycles through the given weapons. Can be used
  to bind several weapons on one key. The list is provided as a list of
  weapon classnames separated by whitespaces. A weapon in the list is
  skipped if it is not a valid weapon classname, you do not own it in
  your inventory or you do not have enough ammo to use it.
  By quickly tapping the bound key, you can navigate the list faster.

* **exec <file>**: Runs a config file. The file is looked up in the
  game's search path (see `path`), and its lines are executed one after
  the other, ahead of whatever is already waiting in the command buffer.
  Prints `execing <file>.`, or `couldn't exec <file>` when no file is
  found. The text of a server you joined, or of a demo, may give only a name
  that ends in `.cfg`, and so may a key, an alias or a `$` value that it
  wrote: no console dump, log or download is run for it. A name that a file
  of yours gives in its own words is not held to that.
  <a id="exec-sent"></a>A file that a server sent since the program started
  runs as that server's text, whoever gives the `exec`: what only you may give
  is refused in it, its settings and keys are not saved, and the console says
  `execing <file>, which a server sent: its lines count as a server's.` The
  file counts and not its name: a new file of your own in its place is yours
  (on a FAT32 volume it may be so only after a restart). A sent file that you
  change in place stays the server's until you start the game again (on an
  exFAT volume it may be yours at once). A file
  that an earlier start of the program got runs as yours too, since nothing in
  it says who sent it.
  The command buffer holds 32 KiB. If the file and the commands
  that wait do not fit in it, none of the file runs and the console says
  `No room in the command buffer, not run: <file> (none of its settings
  were loaded)`. A file may run other files, and those again others; how much
  that can be in one frame says [alias](#started-text). Any other command, alias or chat message of yours that
  does not fit is refused as a whole too, with a line that names it (a
  key's binding by its key). Only a game module that sends one command in
  several parts can lose a part.
  When the game directory changes, its four config files (`default.cfg`,
  `yq2.cfg`, `config.cfg`, `autoexec.cfg`) are asked for together or not at
  all: without room for the four `exec` lines the console says `No room in the
  command buffer, not run: the config files of <game directory>`, and the
  settings in force stay. Each file can still be refused by itself: with a
  `config.cfg` of 32760 bytes the settings of the two files before it are in
  force, and the file is kept.
  Your own `config.cfg` is kept when it was not loaded whole, for this or
  any other reason, and when you put it there or change it while the game
  runs: the game saves no settings in it and says once that the file
  `holds settings that this session has not loaded`. Then
  `exec config.cfg` puts the file's settings in force, and once all of its
  lines have run the game saves again. To keep the session's settings
  instead, move the file away. With two games running in the same
  directory, the one that ends first saves, and the other one does not.
  `exec` cannot load a file that is larger than the buffer or has a
  zero byte in the middle, one that switches to another `game` itself,
  or one beside a pak in the same directory that has a `config.cfg` too.

* **in_probe <what> [args]**: Only in a test build (compiled with <a id="in_probe"></a>
  `-DYQ2_INPUT_PROBE`, TASK23); a release has no such command. Drives
  input without hands, since a simulator cannot press a controller
  button: `pad` attaches an SDL virtual gamepad, which the engine finds
  as any controller plugged in after the start (it is refused in the
  start's first frames, where a new device is taken as one that was
  already there); `pads` lists the joysticks and which one the engine
  uses; `button <name> <0|1>` presses or releases one of its
  buttons and `axis <name> <value>` moves one of its axes (SDL's names:
  `a`, `b`, `start`, `dpup`, `leftx`, `righttrigger`, ...); `key <name>
  <0|1>` pushes the key event of a scancode (`Up`, `Down`, `Left`,
  `Right`, `Return`, `Escape`: the Siri Remote as keys); `pads` also
  prints each joystick's vendor, product, version, GUID, types, path and
  counts; `state` prints where input goes, the player's origin, view
  angles, gun frame, gun, crouch flag, layouts and ammo, the right
  trigger as the engine reads it, the trigger key's state and the bytes
  left in the command buffer. `mark` keeps those values, and `expect
  <field> <what>` (`gunframe`, `gun`, `duck`, `z`, `layouts`, `dest`,
  `ammo`) then prints `ok` if the field changed since and `FAIL` if not;
  `bound <key>` prints a key's binding; `script <file>` runs a file from
  the game's filesystem one line a frame, a line only when the command
  buffer is empty, so the command a press queues runs in the frame after
  it, and `wait <n>` in it counts n input updates while the command buffer is
  empty, not frames (TASK182: a bound key's
  command goes to the end of the buffer, behind the rest of an exec'd
  file that waits).

* **menu_probe state|walk**: Only in a test build (compiled with
  `-DYQ2_INPUT_PROBE`, TASK23); a release has no such command. `state`
  prints the menu's depth, screen and the item under the cursor, and
  whether a binding item is in bind mode. `walk`
  visits every screen reachable from the main menu with only up, down,
  left, right, select and back, fails a screen whose selectable items are
  not all reached with down and with up or that back does not leave,
  fails a binding item (on the four key and controller binding screens)
  where select does not enter bind mode or back does not leave it binding
  nothing, and any other greyed item that select changes (but for one whose
  name ends in three dots, which select opens), prints how many
  binding items passed, then `menu_probe: walk ok` or `walk FAIL` with the
  counts, drops the
  commands the selects queued and quits.

* **metal_hdr_info**: The Metal renderer only. Prints the state of its
  layer for `r_hdr`: the pixel format (`BGRA8Unorm`, or `RGBA16Float`
  under `r_hdr 1`), the colour space's name (`none` when the layer has
  none), whether extended dynamic range is on, and the headroom of the
  screen the window is on, as multiples of SDR white: now, its potential
  (`1.00` for a display without extended range) and its reference
  (`none` for a display without a reference mode; macOS only), each
  `unavailable` when there is no reading (no screen found; always on
  Apple TV and visionOS). macOS raises the headroom now above `1.00` only
  while a layer with extended dynamic range is on screen. Then, on a
  second line, the peak in force (`r_hdr_peak` held to the headroom now,
  `1.00` without one). It only reads; it changes nothing.

* **metal_hdr_probe <x> <y>**: The Metal renderer only. Reads the pixel
  at `x`, `y` (whole numbers from the top left, held to the drawable's
  size, so a negative one reads the first row or column and a huge one the
  last; anything else prints the usage line) of the next
  frame shown, after the renderer wrote it and before the system displays
  it, and prints its four values (four 16-bit floats under `r_hdr 1`, the
  bytes as fractions of 255 otherwise) and whether a colour component is
  above SDR white (1.0). Under `r_hdr 1` a value above 1.0 needs a peak
  in force above 1.0, so a display with extended range. When no frame is
  shown within 60 frames (the display off or asleep, the window hidden)
  it says so and reads nothing. It changes nothing.

* **r_mark <kind> <x> <y> <z> <nx> <ny> <nz> <size>**: The Metal renderer
  only, and not meant to be typed: the game runs it for each shot that hits
  the level while `r_marks` is `1` (see there). It leaves a mark of `kind`
  (`0` a bullet, `1` a shotgun pellet, `2` a blaster bolt, `3` the railgun,
  `4` a rocket, `5` a grenade) on the faces of the level at `x y z` that
  face along `nx ny nz`, `size` (0.25 to 1) of the kind's own size. Where
  there is no such face it does nothing; with other arguments it prints
  its usage line. A server's text can run it, as a server can send the hit
  itself.

* **bind_gamepad**: Gives each gamepad button of the table in <a id="bind_gamepad"></a>
  [020_installation.md](020_installation.md#controllers) that you have bound to
  nothing its command there, as your own binding; the others stay as they are.
  "reset to defaults" of the options menu runs it behind `default.cfg` and
  `yq2.cfg`. Only you may give it: from a server's or a demo's text, or in an
  alias or a key that such a text wrote or used, it does nothing but print one
  line.

* **bind_wasd [look]**: Gives the keys of the layout "WASD and mouse" <a id="bind_wasd"></a>
  ([020_installation.md](020_installation.md#keyboard)) as your own bindings, if
  your keys to walk, to turn and to look are those of the game of 1997, and there
  is no `yq2.cfg`. With `look` it also sets `freelook` to `1` then, so that the
  mouse looks up and down. Otherwise it changes nothing. A first start runs it
  with `look` behind `config.cfg`, and "reset to defaults" of the options menu
  behind `yq2.cfg`. Only you may give it, as `bind_gamepad`.

* **condump <name>**: Writes the console's text to `<name>.txt` in the <a id="condump"></a>
  write directory. The directories of the name are made, but a name that
  needs a directory that is not there yet and has a `.` in its name is
  refused, and nothing is made. With a directory in its name, but for `save/`,
  the file can be downloaded from a server that has downloads on
  (`allow_download`). A file of that name is replaced. Only you may give
  the command, since `exec` would run what a server had printed as your own words:
  in the lines in which [record](#no-replace) replaces no file, it writes none.

* **download <filename>**: Asks the server for a file, named from the game
  directory (`maps/q2dm1.bsp`). One file is downloaded at a time: while
  another is under way the command is refused with a message, and works
  again when that one has ended. It is also refused while a new level is
  on its way from the server. When a new level comes, a download the
  player started stops, and what came of it stays in `<filename>.tmp`. So
  does a download when the game directory changes under it, with a line in the
  console: nothing of it is written into the new one.
  The same command asks for the file from its start again; a level that
  needs the file goes on from what is there. If the server never answers a
  request, the command stays refused until `reconnect`, or until the next
  level of a server that has the client ask for the level's strings, as
  this engine's does; after 10 seconds the message names `reconnect`.
  A `download` that you type asks whatever the `allow_download` settings say;
  one that a server sends asks only for what they allow, and a refusal is said
  once for a connection.

* **gamemode <mode>**: Provides a convenient way to switch the game mode
  between `coop`, `dm` and `sp` without having to set three cvars the
  correct way. `?` prints the current mode.

* **import_md5 <pak>**: Copies the MD5 models of your own copy of the <a id="import_md5"></a>
  Quake II re-release into the write directory, for the Metal
  renderer's MD5 support. `pak` is the path to the re-release's
  `baseq2/pak0.pak` (quote it if it holds spaces). The pak is opened
  read-only and never mounted, so its maps, textures and MD2 models do
  not change the game. Only these entries are copied, under the same
  names: files in a directory named `md5` below `models/`
  (`models/<...>/md5/<file>`) that end in `.md5mesh`, `.md5anim`,
  `.md5scale`, `.png`, `.tga`, `.pcx` or `.jpg`; no 1997 file has such a
  name. A name that is not a plain relative path (`..`, a leading `/` or
  `.`, `:`, a backslash, a character other than letters, digits, `_`,
  `-`, `+`, `.` and `/`, or a name that fills its 56-byte field with no
  terminating NUL), and any name ending in `.cfg`, `.pak`, `.tmp` or a
  library extension, is refused. The pak's header and every directory
  entry are checked against the file's size first, and no two entries
  may share bytes: a malformed pak copies nothing and the command says
  why in one line. Each file is written to a temporary name and renamed into
  place, so a partial copy never stands under the final name; a file
  with the same bytes is left alone, another file is replaced, and a
  link or a directory at the name is left as it is. A link where a
  directory below the write directory should be is refused: the file
  fails. It ends with one
  line: the files copied and unchanged, with their bytes, and the
  entries skipped (not on the list), refused and failed. As
  `upscale_textures`, it writes nothing inside a git work tree (each
  file's directory is checked before any directory is made), and it is
  refused from a server's text, while a demo plays and while connected
  to a remote server. A server's or a demo's line that names it is
  refused before the command reads it: it prints the refusal and copies
  nothing.

* **ios_orientation <name>**: <a id="ios_orientation"></a>iOS (iPhone and iPad) only; not registered on tvOS or visionOS. Asks the window
  scene for an interface orientation, the way turning the device does, so
  a test can change the window's size or insets with no hand on the
  device. `name` is `portrait`, `portraitupsidedown`, `landscapeleft`,
  `landscaperight`, `landscape` (either) or `all`. The system grants only
  an orientation the app supports (portrait and the two landscapes), and answers
  `Orientation: refused (...)` in the console for another. The window
  then follows as it does for any size change. A server's or a demo's
  line that names the command is refused before it runs.
  Without a name it only reports the scene's interface orientation and
  the window's size, insets and orientation as `Screen now: ...`.

* **listentities <class>**: Lists the coordinates of all entities of a
  given class.  Possible classes are `ammo`, `items`, `keys`, `monsters`
  and `weapons`. Multiple classes can be given, they're separated by
  whitespaces. The special class `all` lists the coordinates of all
  entities.

* **listmaps**: Lists available maps for the player to load. Maps from
  loaded pak files will be listed first followed by maps placed in 
  the current game's maps folder.

* **load <name>**: Loads the single-player savegame `save/<name>` from
  the write directory. It also sets the latched cvars that the savegame holds
  (`skill`, for example), but not `game`: the save does not change the game directory. The file does not say who chose their values, so one
  that the load changes counts as [a server's](#server-text) and is not saved to
  `config.cfg`, until you set another value at the console. The name of a save that an earlier version made may
  have other characters than `save` takes now; put one with a space in
  quotes. A name with `..`, `/` or `\` is refused with `Bad savedir.` An
  empty name (`""`) and `.` are the save that an earlier version wrote
  straight into `save/`. A save whose `server.ssv` is damaged is refused and
  the running game goes on. So is one whose files cannot be copied to `save/current`, on a full disk for
  example, or while another copy of the game saves (`The game was not loaded: ...`, with the reason). A cut exactly between two settings is not noticed. If another of its files is cut short, if
  `game.ssv` or a level's `.sav` holds a length, an index or a name that is
  out of its range or unknown to the game, or if a level's `.sv2` is
  missing, the game ends with a message in the console when that file is
  read: at the load, or on coming back to that level. While you are connected to
  a server and the game directory in use is another than the one that comes back
  when the connection ends, `load` is refused with `Not loaded: ...`; type
  `disconnect` first.

* **ogg <cmd>**: Controls OGG/Vobis music playback. Commands are:
  * **info**: Print informations about the current track.
  * **mute**: Mute playback.
  * **play <num>**: Play track number <num>.
  * **skip**: Depending on the the value of `ogg_shuffle` skip back to
    the start of the current track, replay the last track or skip to
    another random track.
  * **stop**: Stop playback.
  * **toggle**: Pause or unpause playback.

* **path**: Prints the filesystem search path: every pak file with its
  number of files and every directory, in the order they are searched,
  then the raw search paths, then the files that are open.

* **perfdisplay_next**: Steps "performance info", an item of the video
  menu, to its next value: off, FPS, FPS with details, Metal HUD, then
  off again. It writes `cl_showfps` and `metal_hud`; the Metal HUD is
  skipped unless the renderer that runs is `metal`, whatever
  `vid_renderer` names until the next `vid_restart`. Bind a key or a
  controller button to it, e.g. `bind F11 perfdisplay_next`.

* **playermodels**: Lists available multiplayer models.

* **prefweap <weapons>**: Similar to the cycleweap command, this will
  select the first weapon available in the priority list given. Useful
  to set a "panic button". E.g. the following will select your best
  shotgun: `prefweap weapon_supershotgun weapon_shotgun`.

* **rcon <command>**: Runs a command on a server: the one the client is <a id="rcon"></a>
  connected to, or without a connection the one `rcon_address` names. It
  sends `rcon_password` there, unencrypted, so only the player may give it:
  the text of a server or a demo [is refused](#server-text), and so is an
  `rcon` in your config files while a server is why they run again.
  The server takes it when `rcon_password` is the same on both sides and
  not empty, and sends the output back, with the error's text if the
  command ends in an error; the server's console shows the error too.
  On a dedicated server (`q2ded`,
  or the client program with `dedicated 1`) the command runs as if typed
  at its console. In a game that a player hosts from the client it counts
  as a server's text, whoever sent it, the host included. There `rcon`
  runs and sets nothing of [what a server may not](#server-text) (so of
  `map <a>+<b>` only the first level is kept, since `nextserver` is one of
  them, and the host alone changes `rcon_password`): the sender gets the
  refusal. Other cvars, bindings and aliases
  it sets hold for the session and are not saved in `config.cfg` (a
  savegame keeps the rules of its game, such as `skill`, whoever set
  them): a cvar it changed is left out until the host types another value
  at the console (a change in a menu is not enough), and a key keeps the
  host's own binding there. Commands it leaves waiting are dropped when
  the host's client disconnects, and at every `map` or `load`: what
  follows one in an alias, a `vstr` or an `exec` file does not run, so
  set the rules first. The host's console has none of these limits.

* **screenshot <tga>**: Writes the current frame to `scrnshot/q2_NNNN.tga`
  as an uncompressed 24-bit TGA. TGA is the only format; the argument is
  optional and, if given, must be `tga`.

* **setenv <name> <value>**: Sets an environment variable of the client <a id="setenv"></a>
  process (`setenv <name>` prints it). The value stays for the life of the
  process, so what reads it later (the Metal
  variables of the renderer, say) sees it. It is refused from a server's or a demo's text: a server's
  line that names it prints the refusal and sets nothing.

* **optimize run [name] | speed | cancel | report | undo**: The settings <a id="optimize"></a>
  optimizer (docs/plans/settings-optimizer.md), Metal renderer only. `run`
  plays the benchmark, `timedemo 1` on `optimize_demo`, which ends the
  current game: once untimed (the probe), once with the player's own
  settings as they are (timed as a trial is, but no trial: one more play,
  as long as one trial, that counts in `optimize_seconds` and not in
  `optimize_rounds`), then once per trial, each with its candidate as the
  B side of `rt_ab`. Over at most
  `optimize_rounds` trials and `optimize_seconds` seconds it gives up the
  lowest-ranked of `optimize_rank` first and keeps the configuration
  that best meets `optimize_target`, or the closest one. It saves the
  player's values as the preset `before-optimize` first, saves the
  result as the preset `name` (default `optimized`, the name checked as
  `rt_preset`'s is; the report says when it replaced one), makes it B,
  and prints a report: the player's settings' line (`your settings: stat
  ...: meets` or `misses`, printed too when they are timed), each trial,
  each change and why, and when nothing met the target, what limits it. It never writes a setting: accepting
  the result is the player's own `rt_preset load <name>`, and
  `rt_preset load before-optimize` undoes that: your own values are in force
  again and saved, also where a server had written over one before the run. The
  exception is a setting that has no line in that set, because you had no value
  of your own under the server's or a set may not hold it (see `rt_preset`
  below): it stays as it is. In the menu "keep the result"
  on the page "Optimizer result" accepts it: it writes only the settings that
  the result changes. `cancel`, or a play that
  fails (the renderer changed or restarted once the run has counted its
  first frame, a disconnect before the demo's end, a demo that ends with no
  frame drawn or is gone, `timedemo` reset by the engine, a server or the
  demo's text, the time cap), stops the run and puts back the B side and
  A/B state from before it; after a trial, the report then ends with the
  best result so far, its limit and what it gave up. The run's `timedemo`
  is never saved: `config.cfg` keeps the player's. A `timedemo` line that
  the player types during a run does not stop it, `optimize cancel` does:
  the value takes effect when the run ends (the console says so when it is
  not the run's own value, 1), and it is saved only if the cvar is archived.
  `report` prints the last report again, the player's settings' line first; `undo` puts back the B side and
  A/B state from before the last run. Refused under another renderer, with a run on, for the name
  `before-optimize`, or when an `optimize_*` value does not parse or is
  not a finite number. Run it with no local multiplayer
  game on: the cheat check resets `timedemo` while the old game's
  `maxclients` is above 1, so the run fails at once ("timedemo is not 1")
  and puts everything back. A demo that did not reach its end marker, or
  an error while the demo starts, fails the run the same way, with its
  own reason. A run started from the menu ends on its result screen
  (`030_configuration.md`); the console lines are the same either way.
  A server's or a demo's line that names the command, the benchmark's own
  demo included, is refused before the command reads it: it prints the
  refusal and changes nothing.

  `speed` measures how fast the GPU is, for the graphics presets ("measure
  speed" in [Graphics presets](030_configuration.md#graphics-presets)):
  it plays `optimize_demo` in one fixed look, whatever your settings are, for
  at most 15 seconds, reads the GPU's own time for each frame
  (`metal_gpu_busy`), and writes `vid_gpu_speed`. It ends a game that is on;
  a demo loop goes on after it. Your settings are never written: `config.cfg`
  keeps them while it runs, and they are in force again when it ends. When you
  run a presentation other than Stock or Enhanced the renderer restarts before
  and after it. The menu key or `optimize cancel` stops it, and then, as when
  it draws too few frames, an earlier `vid_gpu_speed` stays. The same holds
  when a server's or the demo's text changes a setting that the look holds:
  the measurement ends with no result. A demo that a server's line named is
  not played, but your own `optimize_demo`. It is refused
  under another renderer, on a device without ray tracing or without
  MetalFX's temporal scaler, and while a run is on.

* **record <name>**: Records the game being played to `demos/<name>.dm2`
  in the write directory. The directories of the name are made, with the
  exception that `condump` has. A demo of that name is replaced when you give
  the command: type it, or have it in a key, an alias or a file of yours, the
  config files that run again after a server changed `game` included. <a id="no-replace"></a>
  A line that counts as a [server's](#server-text) or a demo's replaces no file
  that is there, a link included: nothing is written, and the console says so and
  names the cvar if a `$` value is why. What such a line runs or makes, a file,
  an alias or a key of yours too, counts as one, and so does the text that a game
  which runs in this program sends you, and an `rcon` command to it; on a dedicated
  server `rcon` counts as its console. A name that is free works for all of them.

* **rt_ab [stock]**: Flips the Metal renderer between A, the player's
  own ray-tracing settings, and B, a second set: every tuning setting at
  its default ("B: stock", the default), or a preset given with
  `rt_preset ab`. B is an overlay (`r_rt_ab`): no setting is written, and
  flipping back shows the player's values. The console and the page
  "Video: advanced" ("showing A") show which side is on screen. `rt_ab stock` makes B the
  defaults again without flipping. Bindable to a key.

* **rt_preset save|load|ab <name>, rt_preset list**: The ray-tracing
  tuning presets, which the menus call sets ("Video: advanced": "save set",
  "load set", "set as B"), so that a preset there is a graphics preset only:
  `<writedir>/presets/rt-<name>.cfg`: plain `set` lines
  for every tuning setting (those of the pages "Ray tracing", but for the
  denoiser, "Ray tracing: amounts" and "MetalFX", and "flat light", without the debug views and the presentation, with `r_hdr`,
  `r_hdr_peak` and `r_metalfx_scale`; a preset saved before
  `r_metalfx_scale` was held loads with its current value kept) under a
  comment with the engine version and the date; a setting the renderer
  has not registered, or whose value holds a quote or one
  of `;`, `|` and `=`, gets no line. Of a setting that a server wrote, the
  line holds your own value, the one that the server's took the place of, and
  there is no line where you had none. While the optimizer measures the speed,
  the lines hold your own values too, and not the measurement's. Its first word: save writes your
  values ([not from a server's text](#server-text)), load sets them from the file (only those settings;
  any other line, and an empty value, is passed over) and prints each one it changed, ab
  makes the preset the B side of `rt_ab` without writing any setting (one that
  the preset has no line for keeps its current value there, or its default if a
  server wrote it),
  and list names the presets. The name is refused when it is empty,
  longer than 32 characters, holds `..`, a slash or a backslash, starts
  with a dot, or holds a character other than a letter, a digit, `_` or
  `-`.

  From a preset to defaults or a presentation: `scripts/rt/preset-to-table.sh
  <preset.cfg> [--as defaults|enhanced|retro|raytraced]` reads a saved
  preset and prints, for `defaults`, each setting that differs from
  today's default with the source line to change, or, for a
  presentation, the C rows of that mode's overlay in the format of
  `rm_rtgate.c`. It refuses any line that is not `set <name> "<value>"`
  and any name that is not a tuning setting, and never edits a file; the
  change itself is made in a pull request.

* **save <name>**: Saves the single-player game as `save/<name>` in the
  write directory. `<name>` is letters, digits, `_` and `-` only, at most 63
  characters; any other name is refused with a line that says so. `current`
  is the engine's own slot and is refused too, in upper or lower case. A save
  that cannot be written whole, on a full disk for example, is not made: the
  console says `The save was not made: ...` with the reason, an older save of
  that name stays as it was, and the game goes on. For a moment the disk holds
  both saves. The same holds for the game's own save at the start of a level,
  `save0`. A level that you leave and that cannot be kept lets the next one
  start: the console says `The level ... was not kept: ...`, outside a
  deathmatch a note on the screen points to it, and when you come back that level is as
  an earlier visit left it, or starts anew. Two copies of the game that use the
  same folder take turns: one waits for the other for about two seconds, and
  gives up with the reason `another program saves or loads`. Like
  `load`, `map`, `gamemap` and `demomap`, `save` is refused in the text of
  [another server or a demo](#server-text).

* **serverrecord <name>**: Records the game that runs in this program, or on
  this dedicated server, to `demos/<name>.dm2` in the write directory: every
  entity and every message, but not what belongs to one player alone, for a tool
  that merges demos. It works in a level, one at a time; `serverstop` ends it, and
  so does the end of the game. A name with a slash, a backslash or `..` is
  refused. Whether a demo of that name is replaced depends on who gives the line,
  as for [record](#no-replace).

* **spawnentity classname x y z <angle_x angle_y angle_z> <flags>**:
  Spawn new entity of `classname` at `x y z` coordinates.

* **spawnonstart classname**: Spawn new entity of `classname` at start point.

* **teleport <x y z>**: Teleports the player to the given coordinates.

* **upscale_cancel**: Ends the `upscale_textures` run under way after <a id="upscale_cancel"></a>
  the texture it is on. The files it finished stay, none is left half
  written, and the command without `force` goes on from there. After a
  run with `force`, the files it did not reach keep their earlier
  copies; `upscale_textures <factor> [backend] force` writes them all
  again. A server's or a demo's line that names it is refused before
  the command reads it: it prints the refusal and the run goes on.

* **upscale_textures <2|4> [scale2x|metalfx|vt] [force] [quit]**: Writes PNG <a id="upscale_textures"></a>
  versions, twice or four times the size, of the world textures, the
  faces of the skies and the model and player skin images of the game
  data into the write directory, where `r_retexturing 1` loads them.
  A sky is made from its `.tga`, the full-colour file that the game draws,
  and from the `.pcx` with 256 colours where no `.tga` can be read. Skies
  that an earlier version made, all from the `.pcx`, are replaced with
  `force`, or by deleting them first.
  The backend is `scale2x` (the default: pixel-art edges, no new
  colour) or, on macOS, `metalfx` (MetalFX's spatial scaler) or `vt`
  (VideoToolbox's machine-learning super-resolution scaler, macOS 26 or
  later). `vt` needs a model that macOS downloads once from Apple. Only
  the menu item fetches it ("Textures and models", "VideoToolbox
  ML"; a key press, which a server's stuffed commands cannot make): a
  first press says so in one line and starts the fetch, which runs
  while the game stays responsive, the item greyed until it is done;
  meanwhile the page says that macOS is downloading the model, with how
  much of it is there when macOS reports that.
  The command with the model missing refuses in one line, says to fetch
  it from the menu, and writes nothing (decision 0013). Where `metalfx` or `vt` is unsupported (on
  iOS, an older macOS, or a Mac VideoToolbox does not support) the
  command says why in one line and uses `scale2x`. Any other backend
  name is refused with the usage line.
  Files that exist are skipped unless `force` is given, and a symlink at
  an output name is never written through. A link where a directory
  below the write directory should be is refused: the file fails. Names that are not plain
  paths (letters, digits, `_`, `-`, `+`, `.` and `/`) are refused,
  nothing is written inside a git work tree, and the command is refused
  from a server's or a demo's text, while a demo plays and while connected
  to a remote server. The
  page "Textures and models" of the menu runs it (the video page,
  "fine textures..."). The run goes on
  across frames, about 12 ms of each (one file at least), so the game
  keeps drawing and reading keys; it shows how many files are done, of
  how many, and about how long is left (once: on the menu's progress
  page, the page alone shows it). `upscale_cancel` ends it, and so
  do a map change, a connection to a server, a demo, a change of the
  game directory, `vid_restart`, quitting and an error during a file
  (which is not tried again), each with a line that says
  why and how far it got. A second `upscale_textures` while one runs is
  refused. With `quit`, last, the engine quits when the run ends, or at
  once when the command refuses to start one, unless it refuses because
  a run is under way: that run is not touched, and the engine quits at
  its end only if the line that started it had `quit`. A line the command cannot
  read prints the usage line and does not quit.
  A server's or a demo's line that names the command is refused before
  the command reads it: it prints the refusal, never quits, whatever its
  arguments, and does not change the menu's last result. See
  "Textures upscaled on your own machine" in `030_configuration.md`.

* **vid_preset performance | balanced | quality**: Chooses that graphics <a id="vid_preset"></a>
  preset as the video page does ([Graphics presets](030_configuration.md#graphics-presets)):
  it picks the look for your GPU and your window's size, keeps your own values
  in `vid_preset_saved`, and restarts the renderer once if that is needed. It
  closes an open menu, and prints the preset's name. A server's or a demo's line that names it
  is refused.

* **vid_restart**: Restarts the renderer. The restart runs at the
  client's next check for video changes, not at once: it stops all
  sounds, shuts the loaded renderer down and loads the one `vid_renderer`
  names, so a change to `vid_renderer` takes effect here; in a game, the
  map's models and images are then registered with it again. If that renderer cannot be
  loaded, `metal` is tried and written to `vid_renderer`; when that does not
  start either, the game ends with "Quake II cannot start its graphics and has to end."
  and why each did not start. Every cvar a renderer
  reads only at its start takes a change at this command, among them
  `vid_gamma` and
  `r_presentation`; `doc/040_cvarlist.md` says which other cvars need
  it. The video page restarts the renderer in the same way: at "apply"
  (the mode or fullscreen), again when they are not kept,
  at "go back to" when it needs one, and by itself, once, when a page is left on which such a cvar was
  changed, or when the video page is left, or a page is opened from it,
  with a graphics preset chosen that needs it.

* **viewpos**: Show player position.

* **vstr**: Inserts the current value of a variable as command text. How
  much text can be started in one frame says [alias](#started-text).

* **wait**: Stops the rest of the command buffer for about one frame
  (16 ms, whatever the frame rate), so the commands before it in a bind
  or an exec'd file run in one frame and the ones after it in the next.
  Any argument is ignored. A command that starts itself again needs one
  ([alias](#started-text)).
