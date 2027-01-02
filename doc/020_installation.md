# Installation

This guide shows how to install Portmanbeau Quake II from scratch, for
both the full and the demo version. Only Apple platforms are built and
tested by this fork: macOS, iOS, iPadOS, tvOS and visionOS. The game
data is the same on every platform.


## Getting the game

* **On a Mac, to play:** the download is on the page
  [Releases](https://github.com/BeauBender/quake2/releases), as "Portmanbeau
  Quake II" with a version number. Its file ends in *.dmg*. If there is no such
  entry, there is no download yet. The entry "Pull request evidence" has pictures
  for reviews and is not the game. [How to play](../README.md#how-to-play) has the
  steps to open the app. It needs no Xcode.
* **On a Mac, from source:** see
  [Compiling from source](#compiling-from-source) and
  [A macOS app bundle](#a-macos-app-bundle-and-game-mode).
* **iPhone, iPad, Apple TV and Vision Pro:** there is no download. For an iPhone
  or iPad you build the app and sign it yourself, see
  [Running on an iPhone or iPad](#running-on-an-iphone-or-ipad). On Apple TV and
  Vision Pro the game runs in Apple's simulators only.


## Game data on a Mac

The game needs the files of Quake II. This is the short way to them on a Mac.
Each way ends with a folder of your own, called *quake2-files* here, that looks
like this:

```
quake2-files/
  baseq2/
    pak0.pak      needed
    pak1.pak      full game only
    pak2.pak      full game only
    players/      the player models
    video/        full game only: the films
```

Then open the app and choose the folder *quake2-files*, not *baseq2*. If you
built the plain programs, use `release/quake2 -datadir /path/to/quake2-files`.

The app remembers the folder. To choose another one, for example when you had
the demo and then bought the game, quit the game and delete the file
*datadir.path* in *~/Library/Application Support/Portmanbeau*. The Finder opens
that folder with "Go", "Go to Folder". The next start asks again.

The mission packs, The Reckoning and Ground Zero, do not work with the app: each
needs a game library of its own, see [Executables](#executables). An addon or a
mod that has one for another system only, such as *gamex86.dll*, stays in the
list of the page "mods...", which says so and does not start it.

To see whether a file is the right one, type `md5` and its path in the
Terminal, and compare with the sums under
[The Full Version](#the-full-version) and [The Demo Version](#the-demo-version).

To check the Mac download on your Mac, save the file
[check-mac-download.sh](../scripts/check-mac-download.sh) and type
`bash check-mac-download.sh IMAGE.dmg quake2-files CHECKSUM` in the Terminal,
with the paths of the disk image and of your folder, and the SHA-256 from the
text of the release. The folder can be that of the full game or of the free
demo. It starts the game a few times by itself, for a minute or two. Then it needs
you for about five minutes: you play twice and answer six questions. When nobody
answers for five minutes, it leaves out the rest. It writes a
report that you can send back. The report is without your name, except that a very
short name or one with an accented letter may stay in some places (the top of the
script says which), so read it before you send it. The script removes only the
temporary folder that it made; macOS keeps a small cache for the app, as for any
app. So far it has been run on two Macs. On the second, an M1 Max with macOS 27.3.1, the
part that needs nobody passed on 2026-12-29, with a disk image that was built on that
Mac from commit 30dfe8d8b. The part that asks you was not run there.


### From a Windows PC, without the Terminal

*The game is run with the files of a Steam copy. Nobody has tried a GOG copy with
this version yet.*

Steam and GOG sell Quake II for Windows only. If you can use a Windows PC,
install the game there and copy its folder to your Mac. From Steam it is
*steamapps/common/Quake 2*.

* **Steam:** choose the folder that has *baseq2* and *rerelease* in it.
  Do not choose *rerelease* itself: that is the newer edition of 2023, which the
  app refuses, because it cannot load its levels. The old edition has no music.
  That of the newer one can be used: copy *rerelease/baseq2/music* to
  *baseq2/music*. Nobody has tried this yet.
  Copy *rerelease* too: the game takes its better models from it, see
  [The models of the re-release](#the-models-of-the-re-release).
* **GOG:** choose the folder that has *baseq2* in it. The music is the folder
  *music* with files like *Track02.ogg*. It belongs next to *baseq2*, not in it.


### The Free Demo

*Tried on 2026-12-30 in a virtual Mac with macOS 27.3.1, with the app built from
commit 2ce76fc64: these steps, the first start, a new game, a save, and loading it after
a restart. The second and the third level were opened by their names in the
console. The files were copied in the Terminal, not in the Finder. Not tried: the
window in which you choose the folder, sound, a controller, full screen, and the
way on foot from one level to the next.*

1. Download `q2-314-demo-x86.exe` from a source you trust. It is a Windows
   program, but also a ZIP archive, so it is unpacked and not run.
2. Open the Terminal and type these two lines. If your browser does not save to
   *Downloads*, use its folder in the first one.

   ```sh
   cd ~/Downloads
   unzip q2-314-demo-x86.exe -d q2demo
   ```

   A warning about "extra bytes" does no harm.
3. In the Finder, make a folder *quake2-files* and in it a folder *baseq2*.
   Copy *pak0.pak* and the folder *players* into *baseq2*. They are in
   *Downloads*, in *q2demo/Install/Data/baseq2*.

The demo has the first few levels, no films and no music.


### GOG, without a Windows PC

*Nobody has tried this way on a Mac with this version yet.*

This needs [innoextract](https://constexpr.org/innoextract/), a program that
unpacks the installer. Its page has no finished program for the Mac: it comes
through the package managers MacPorts and Homebrew, or you build it. If you have
no package manager and want none, use a Windows PC as above.

1. On GOG.com, download the offline installer for Windows from your library.
2. Open the Terminal and type these lines, with the name of your installer in the
   last one:

   ```sh
   cd ~/Downloads
   mkdir q2gog
   innoextract --output-dir q2gog INSTALLER.exe
   ```
3. In *q2gog*, find the folder *baseq2* that has *pak0.pak*, *pak1.pak* and
   *pak2.pak* in it. Copy it into a folder *quake2-files* of your own, and the
   folder *music* next to it.


### Steam, without a Windows PC

*No try of this way on a Mac is recorded yet.*

The Steam app on a Mac does not install Quake II. Valve's tool SteamCMD can
download the Windows files with your own account.

1. Install and start SteamCMD in the Terminal.
   [Valve's page](https://developer.valvesoftware.com/wiki/SteamCMD) has the
   steps, under "macOS".
2. At its prompt, type these lines. Put the name of your Mac's home folder in
   place of `NAME`, and your Steam account in place of `ACCOUNT`:

   ```
   @sSteamCmdForcePlatformType windows
   force_install_dir /Users/NAME/quake2-files
   login ACCOUNT
   app_update 2320 validate
   quit
   ```
3. The files are then in the folder *quake2-files* in your home folder. What is
   said above of *rerelease* and the music is true here too.


## The Full Version

**Who needs the patch:** only a copy without *pak1.pak* or *pak2.pak*, such as
the one on the CD. It brings these two files. A copy that has both in *baseq2*,
as the one from Steam does, needs no patch. The demo must not get it: it breaks
the demo.

This part is for a copy that needs it. The patch is a Windows program, but it is
only unpacked here, never run.


### Game Data Setup

1. Download the patch `q2-3.20-x86-full-ctf.exe` from a source you
   trust. Check its MD5 checksum against
   `490557d4a90ff346a175d865a2bade87`.
2. Extract the patch into an empty directory. The patch comes as a
   self-extracting ZIP file. On a Mac an archiver or the *unzip* command
   can be used.

Now remove the following files from the extracted patch. They're the
original executables, documentation and so on. They aren't needed for
Portmanbeau Quake II and just waste space:

* *3.20_Changes.txt*
* *quake2.exe*
* *ref_gl.dll*
* *ref_soft.dll*
* *baseq2/gamex86.dll*
* *ctf/ctf2.ico*
* *ctf/readme.txt*
* *ctf/server.cfg*

Leave *gamex86.dll* in *ctf*, *xatrix* and *rogue*: by that file the game knows
a mod that it cannot play.

Copy the *pak0.pak* file and the *video/* subdirectory from the Quake
II distribution (CD, Steam or GOG download, etc) into the *baseq2/*
subdirectory of the extracted patch.

The app cannot play the optional addons. For a build with a game library of
their own, their gamedata must be copied too:

* For The Reckoning (also know as "xatrix") copy the *pak0.pak* and the
  *video/* subdirectory from the addon distribution into the *xatrix/*
  subdirectory.
* For Ground Zero (also known as "rogue") copy the *pak0.pak* and the
  *video/* subdirectory from the addon distribution into the *rogue/*
  subdirectory.

The MD5 checksums of the pakfiles are:

* *baseq2/pak0.pak*: `1ec55a724dc3109fd50dde71ab581d70`
* *baseq2/pak1.pak*: `42663ea709b7cd3eb9b634b36cfecb1a`
* *baseq2/pak2.pak*: `c8217cc5557b672a87fc210c2347d98d`
* *ctf/pak0.pak*: `1f6bd3d4c08f7ed8c037b12fcffd2eb5`
* *rogue/pak0.pak*: `5e2ecbe9287152a1e6e0d77b3f47dcb2`
* *xatrix/pak0.pak*: `f5e7b04f7d6b9530c59c5e1daa873b51`


### Music Extraction

The retail releases of Quake II and both addons contain up to 11 Audio
CD tracks as soundtrack. Since modern computers lack the ability for
direct CD playback, Portmanbeau Quake II reads the music from OGG/Vorbis
files.

Later Quake II releases, for example the one included with Quake IV and
the one available through Steam, lack the soundtrack. Nevertheless
Portmanbeau Quake II can play it if the files are copied into the directories
mentioned below.

Some digital distributed versions are special, they includes the
soundtrack as OGG/Vorbis files, but in a non standard format. Portmanbeau
Quake II can read this format for the GOG.com release. Other releases
may be supported in the future.


#### Using a Generic CD Extractor

1. Install a CD extractor (for example CDex) and set it to OGG/Vorbis
   files. Quality factor 6 (192 kbit/s) is usually more than enough.
2. Put the Quake II CD into the CD drive and extract the files.
3. The files must be named after the corresponding CD track: CD track 02
   becomes the file *02.ogg*, CD track 03 becomes the file *03.ogg* and
   so on. On both the Quake II and the Addon CDs track 01 is the data
   track and thus can't be ripped.
4. Put these files into the corresponding subdirectory:
	* *baseq2/music* for Quake II.
	* *xatrix/music* for The Reckoning.
	* *rogue/music* for Ground Zero.


#### The GOG.com Release

The Quake II distributed by GOG.com contains the soundtrack, it just
needs to be copied into the game data directory. The target directory is
just *music/*, next to *baseq2/*. **Not** inside *baseq2/*.

On a case sensitive volume, and on an iPhone or iPad, the files should be
named *TrackXX.ogg* with a capital T. Otherwise the game won't find them.


### The models of the re-release

The re-release of 2023 has more detailed models of the monsters, weapons and
items. If you own it, the game draws them by itself. All it needs is the folder
*rerelease* next to *baseq2* in your game folder, as in Steam's copy. You can also
add it later; the next start finds it.

```
quake2-files/
  baseq2/pak0.pak
  rerelease/baseq2/pak0.pak
```

**What happens.** The first start that finds *rerelease/baseq2/pak0.pak* switches
"fine models" on, once, and copies the models out of it: 614 files, 44 MB. They
go to *~/Library/Application Support/Portmanbeau/baseq2/models*, each into a
folder named *md5*. Your game folder is only read. Nothing else of the re-release
is taken: its levels, textures and sounds stay out of the game. The console has
one line about the copy. Should it take longer than a second, the screen says so
too. A later start copies only what is missing. What is there already is never
replaced or removed, be it a model of your own, there or in *baseq2* of your game
folder, or anything else.

**Which models are drawn in their place.** Only those of the original game, its
free demo and the three official packs (The Reckoning, Ground Zero and Capture the
Flag). The game tells them by what is in the file, not by its name. So these are
drawn as they are:

* a model that a mod brings, or one of your own in *baseq2*, as a file or in a
  *.pak*. The console says "not a model of the original game".
* a model of the original game that a mod or a file of your own repaints: one of
  its skins is another *.pcx* than the original's or, with "fine textures" on,
  there is a *.tga* or *.jpg* in its place. One new skin is enough, also when it
  is for another rank or for a wounded monster: the model is then drawn in its
  old shape with all its skins. The console says "painted with a skin that is not
  the original game's" and names the skin.
* a model for which the re-release has no detailed one, such as the pieces of the
  dead and the ships.

A mod that brings detailed models of its own, in a folder named *md5* beside its
model, gets those, also when only the images there are its own.

Three cases in which you do not see a mod's own look:

* a *.png* in place of a skin can be a mod's repaint or a copy of the game's own
  skin that you made on the page "fine textures...". The game cannot tell, so it
  does not count, and you get the re-release's model. Set "fine models" to off for
  such a mod.
* such a copy that you made in *baseq2* is drawn over a mod's *.pcx*, with "fine
  textures" on: you get the old shape with the game's own paint. Set "fine
  textures" to off for such a mod.
* an edition of the re-release whose models are other files than those of Steam's
  copy still replaces a mod's model of the same name. Set "fine models" to off for
  such a mod.

**If you had switched "fine models" off before the game found the re-release,** in
an earlier version (1.0.0) or in this one, the first start that finds it switches
them on, once. They are also saved as off for those who never touched the
setting, and the game cannot tell the two apart. Switch them off again: from then
on they stay off.

**When it fails,** because the disk is full or the file is damaged, say, one line
in the console says why, nothing is left behind, and the game draws the models
of 1997. The next start tries again.

**When something is in the way** of a model, a file with the name of its folder,
say, that model is left out and the others are copied. One line in the console
says what it is, at each start until it is gone.

**To switch it off:** in the menu under "video", "fine textures...", set "fine
models" to off, or type `r_md5 0` in the console. The game then draws the models
of 1997, and once a start has found the re-release, no later one copies anything
or switches them on again. To get the
room on the disk back too, delete the folders named *md5* below *models*. To leave
the models out from the first start on, start the game once with `+set r_md5 0`,
or keep *rerelease* somewhere else.

**When they do not come by themselves:**

* The folder *rerelease* is in *~/Library/Application Support/Portmanbeau*. The
  game does not look there, because files from a server land there too.
* The game is started with `-portable` or with a mod (`+set game`).
* On an iPhone, iPad, Apple TV or Vision Pro.
* The re-release is somewhere else, from GOG say. Then use "import models" on the
  same page of the menu, or [`import_md5`](050_commands.md#import_md5).


### Alternate Startup Configuration

The source of Portmanbeau Quake II has an alternative startup config that sets
some global settings to saner defaults. It is not in the download. To use it,
copy [stuff/yq2.cfg](../stuff/yq2.cfg) into the *baseq2/* directory.


### Fixed Map Data Files

As an optional feature, the source of Portmanbeau Quake II has fixed map data
files (.ent files). They are not in the download. These files provide a
replacement entity list in order to fix some map bugs that have been
discovered by players over the years.

These fixes include fixes for bad monster counts in some maps /
difficulty settings, fixing broken spawn chains that made it impossible
to spawn some monsters, removing DM-only items that spawn in unreachable
areas in single player /co-op, and so on. You can find detailed
changelogs for each map by opening the .ent files with a text editor and
reading the comment section at the top (lines starting with "//").


#### Download And Setup

1. Take the .ent files from this repository's [stuff/mapfixes](../stuff/mapfixes/).
   * **baseq2**: `stuff/mapfixes/baseq2/`
   * **juggernaut**: `stuff/mapfixes/juggernaut/`
   * The map fixes for the addons (**xatrix**, **rogue**) and for
     **zaero** are kept in upstream's addon repositories, not here.
2. Once you have the .ent files you want, put them in the respective
   *maps/* sub-folder. So *xatrix* .ent files should go into your local
   *xatrix/maps/* folder (create this folder if it does not exist).
3. You will see a notification message in the console if an .ent file
   was loaded. If you see this message, you know the map fixes are in
   effect.


#### Reporting Map Bugs

If you know of any map bugs that are not addressed here, by all means
note that this fork does not accept bug reports or patches; the
repository at <https://github.com/BeauBender/quake2> is its home only.


### Monster Footstep Sounds

Portmanbeau Quake II has optional support for monster footstep sounds. These
require some custom audio files. Obtain the footsteps archive
`footsteps.pkz` (this repository does not host it; the project that
[FORK.md](../FORK.md) names does) and extract it. Copy the extracted sound directories into the
*baseq2/* directory as loose files, or repack them as a `.pak` archive
and copy that instead.
This fork does not load `.pkz`, `.pk3` or other ZIP based archives;
only `.pak` archives and loose files are read.


## The Demo Version

A free demo version of Quake II is available and supported by Portmanbeau
Quake II. This demo contains the first few levels, but no videos and
no soundtrack.


### Game Data Setup

The steps are under [The Free Demo](#the-free-demo). The MD5 checksum of
`q2-314-demo-x86.exe` is `4d1cd4618e80a38db59304132ea0856c`.

The MD5 checksums of the pakfiles are:

* *baseq2/pak0.pak*: `27d77240466ec4f3253256832b54db8a`


## Executables

The Mac download is one app with all of its parts inside, see
[Getting the game](#getting-the-game). This part is about the plain programs,
which you compile from source, see below. The build writes everything to the *release/* directory (*debug/*
with `DEBUG=1`); the executable finds its renderer library and its
game library next to itself, in the same directory, so copy everything from
*release/* into one directory, for example the game data directory created
above.

**Please note:** The addons need their own game library, *game.dylib* in
their own subdirectory (*xatrix/*, *rogue/*, *ctf/*). If you want to compile
from source, have a look at the README files supplied with the addons.

The game data is searched for, in this order, in:

- The user's home directory (see the [Index File](010_index.md)); not with
  `-portable`.
- The same directory as the quake2 executable.
- A directory given with the *-datadir /path/to/quake2_installation/*
  commandline argument.
- A systemwide directory, if the build set one (`WITH_SYSTEMWIDE`, see the
  [Packaging Guide](070_packaging.md)).
- On macOS, the folder chosen in the app's window (see
  [A macOS app bundle](#a-macos-app-bundle-and-game-mode)), only when none
  of the above has the game data.

Mods given with the `game` cvar are searched before *baseq2/*.


## Controllers

A controller works as soon as it is connected, on macOS and on the Apple
devices. The left stick moves and the right stick looks (`joy_layout`),
and Start (Menu, Options) opens the game menu. The first time a
physical controller is opened while none of its buttons is bound by the
person, the buttons below that are unbound get these commands. This
reads the person's own bindings, the ones `config.cfg` saves, not the
ones in effect: a server's `unbindall` does not make a button unbound. A
button a server bound keeps the server's binding. Either way, whether
the commands were written or not, `joy_autobind` turns to `0`
(*040_cvarlist.md*) when that controller is opened, so a button unbound
on purpose later stays unbound. A binding is never replaced; a button
that already holds its own default does not count as the person's. The
bindings are saved in `config.cfg` like any other. The table is in
*src/client/input/padmap.c*, and *tests/unit/test_keypreset.c* compares the
two row for row.

Setting `joy_autobind 1` again does not by itself bring the defaults
back: nothing is filled while any controller button holds a binding of
the person's. To get them back, unbind the controller buttons, set
`joy_autobind 1` and connect the controller again; the unbound buttons
of the table get their commands. Or choose "mouse and keys..." in the
options menu, then "gamepad's own": it lists every button it
would change, and writes them when "apply" is chosen. A button that held
`+joyaltselector` is replaced like any other, and the page says so when
no other button would hold it: the alternate layer is out of reach until
a button is bound to it again. The alternate layer's own bindings and the
paddles are left as they are. "reset to defaults" of the options menu gives
the buttons of the table their commands too, but for those that the game's
*default.cfg* or a *yq2.cfg* binds: these keep the file's. The keyboard and the
mouse get the keys of a first start (see [Keyboard](#keyboard)).

| button (Xbox) | PlayStation | command | action |
|---|---|---|---|
| RT | R2 | `+attack` | attack |
| LT | L2 | `+speed` | run or walk |
| A | cross | `+moveup` | jump |
| B | circle | `+movedown` | crouch |
| X | square | `invuse` | use the selected item |
| Y | triangle | `weapnext` | next weapon |
| LB | L1 | `weapprev` | previous weapon |
| RB | R1 | `weapnext` | next weapon |
| View | Create | `inven` | inventory |
| d-pad left | d-pad left | `invprev` | previous item |
| d-pad right | d-pad right | `invnext` | next item |
| d-pad up | d-pad up | `cmd help` | the help computer |
| d-pad down | d-pad down | `weaplast` | the last weapon |
| RS (press) | R3 | `centerview` | level the view |
| Share | Mic | `toggleconsole` | console |

On iOS, tvOS and visionOS a fresh start binds the keys the touch
controls press (A, B, X, Y, RT, LB, View, d-pad left, right and up, and
Share), and RB, with the same commands. Those count as defaults, not as
the person's, so the rest of the table is filled when a physical
controller is first opened, as long as no controller button has been
bound to something else by then.

The binding pages and the menus name the buttons as printed on the
controller: an Xbox controller A, B, X, Y, LB, RT and so on, a
PlayStation one cross, circle, square, triangle, L1, R2, a Nintendo one
its own. A controller of another kind gets the Xbox names. The touch
controls and a page shown with no controller keep the SDL names
(`BTN_SOUTH`); `joy_labels` chooses the names by hand.

## Keyboard

W, A, S and D walk and the mouse looks around: a first start gives the keys of
the layout "WASD and mouse", the first of the two tables below, and turns mouse
look on (`freelook`). A first start is one with no settings saved by the game
itself or by the mod that starts: no *config.cfg* of theirs in the folder that
the game saves in. If only another mod has saved settings there, a start of the
game itself is a first start too. The keys are yours from then on: *config.cfg*
gets them when the game ends, and what you change stays changed.

- The game's *default.cfg* walks with the arrow keys, as in 1997. The layout
  comes behind it, and behind a *config.cfg* that an older Quake II left beside
  the game data, but only where the keys to walk, to turn and to look are still
  those of 1997. A file, a mod's too, that has another key for one of these keeps
  all of its keys, and its `freelook`.
- With a *yq2.cfg* nothing is changed, and *autoexec.cfg*, which runs last, wins.
- A mod that you choose in the first session gets the same keys while you walk
  with those of the first start. Once you have chosen others, or a mod has
  brought others, that is over, and the keys are what the files say: a mod
  without a *config.cfg* has those that you saved in the game. In rare cases the
  arrow keys come back with a mod, or with the game behind one: after such a
  choice, or if the mod has a *yq2.cfg* or a *default.cfg* without `unbindall`.
  The layout "WASD and mouse" of the options menu changes them again.
- "reset to defaults" of the options menu reads *default.cfg* and *yq2.cfg* again
  and follows the same rule, for the keys and for mouse look.
- For the arrow keys of 1997 choose "options", "mouse and keys...", "classic Quake II"
  and "apply". Chosen in the game itself they stay there, at a later start too, until
  you change them, and a mod without a *config.cfg* has them as well. Chosen in a
  mod, they are that mod's.
- Five keys of 1997 do something else after a first start: A looked up, E was the
  environment suit, Q the quad damage, S the silencer and X the score. "classic
  Quake II" gives only A back. E and Q then stay as they are, and S and X do
  nothing. To have the other four again, open the console (Shift and Esc) and
  type `bind e "use environment suit"`, `bind q "use quad damage"`,
  `bind s "use silencer"` or `bind x score`. If you walk with W, A, S and D, take
  another key than S for the silencer. The middle mouse button walked forward in
  1997 and does nothing now; "classic Quake II" does not give it back, and takes
  the strafing from the right one. To have the two again, type
  `bind MOUSE3 +forward` and `bind MOUSE2 +strafe`.

The options menu has the two key layouts behind "mouse and keys..."
(TASK337): "WASD and mouse" and "classic Quake II". Choosing one shows every
change first (the key, what it does
now and what it will do); "apply" writes them and "back" writes nothing.
"undo the layout" on the page before puts the keys back, until the
options menu is left or the game directory changes. This section
is their tables, which *src/client/input/keypreset.c* holds and
*tests/unit/test_keypreset.c* compares with them row for row. A preset binds keys only
and sets no cvar; the mouse turns the view by `freelook` and `sensitivity`
as before. It covers the keyboard and mouse keys, but not Esc, `` ` ``, `~`
and `^` (the menu and the console), nor the controller's buttons. A preset
sets the keys its table names. It clears another key only when that key has
a movement or look command that the table gives to some key; every other
binding stays, the weapon number keys and the function keys but F1 for
example, which are in no table.

WASD with mouse look:

| key | command | action |
|---|---|---|
| `w` | `+forward` | walk forward |
| `s` | `+back` | walk back |
| `a` | `+moveleft` | strafe left |
| `d` | `+moveright` | strafe right |
| Space | `+moveup` | jump |
| `c` | `+movedown` | crouch |
| Mouse 1 | `+attack` | attack |
| Shift | `+speed` | run or walk |
| wheel up | `weapnext` | next weapon |
| wheel down | `weapprev` | previous weapon |
| `q` | `weaplast` | the last weapon |
| `e` | `invuse` | use the selected item |
| Tab | `inven` | inventory |
| `[` | `invprev` | previous item |
| `]` | `invnext` | next item |
| F1 | `cmd help` | help computer |
| Backspace | `invdrop` | drop the selected item |
| `x` | `centerview` | center the view |

WASD turns and looks with the mouse (free look is on by default), so it has no
key for `+left`, `+right`, `+lookup`, `+lookdown`, `+mlook`, `+klook` or
`+strafe`. F1 and Backspace are the original help and drop keys; `x`, the score
in 1997, centers the view after a look.

Classic Quake II, the keys of the original `default.cfg` as the engine binds
them (the file is game data and is not copied here):

| key | command | action |
|---|---|---|
| up arrow | `+forward` | walk forward |
| down arrow | `+back` | walk back |
| left arrow | `+left` | turn left |
| right arrow | `+right` | turn right |
| `,` | `+moveleft` | strafe left |
| `.` | `+moveright` | strafe right |
| Space | `+moveup` | jump |
| `c` | `+movedown` | crouch |
| `a` | `+lookup` | look up |
| `z` | `+lookdown` | look down |
| Page Down | `+lookup` | look up |
| Delete | `+lookdown` | look down |
| End | `centerview` | center the view |
| `\` | `+mlook` | mouse look while held |
| Insert | `+klook` | keyboard look while held |
| Mouse 1 | `+attack` | attack |
| Ctrl | `+attack` | attack |
| Shift | `+speed` | run or walk |
| Alt | `+strafe` | strafe with the arrows |
| `/` | `weapnext` | next weapon |
| Tab | `inven` | inventory |
| Enter | `invuse` | use the selected item |
| Backspace | `invdrop` | drop the selected item |
| `[` | `invprev` | previous item |
| `]` | `invnext` | next item |
| F1 | `cmd help` | help computer |

The original binds no previous-weapon key, so classic has no `weapprev` row.

## Compiling from source

The build is GNU Make with the toolchain that comes with Xcode (or the Xcode
command line tools), *clang* and *make*, and Apple's Metal compiler, a
separate Xcode component that `xcodebuild -downloadComponent MetalToolchain`
installs. Nothing else is needed: no package manager and no *pkgconf*.
SDL 3 is built from the source in *third_party/SDL3/* as part of the client
build and linked statically; see *docs/DEPENDENCIES.md* for what the build
links. The Metal shaders of
`ref_metal` are compiled with that compiler (`xcrun metal`);
`make METAL_SHADERS=no` skips that step and does not need it.
`METAL_FAST_MATH` sets their math mode: `relaxed` (the default) is fast math that keeps NaNs and infinities, `no`
is IEEE-safe math and slower, `yes` is the compiler's own default, fast math; changing it rebuilds
*ref_metal.metallib*.

Clone the source from https://github.com/BeauBender/quake2.git, change
into the *quake2/* source directory and type *make*. This builds the client,
the dedicated server, the game library and the Metal renderer
(*ref_metal.dylib* and *ref_metal.metallib*) into *release/*. After
`make METAL_SHADERS=no` there is no *ref_metal.metallib*: the game then ends
at its start with a message that names the missing file. On a system other
than macOS *make* builds the dedicated server and the game library alone,
since the game draws with Metal. A subset can be built by naming the targets, for
example `make client game ref_metal`; `make config` prints what the build
resolved. Run it against your game data with:

```
release/quake2 -datadir /path/to/quake2 -portable
```

`-portable` keeps the configuration and the savegames next to the binary
instead of in the user's home directory.

For the addons download or clone their source, change into the source
directory and type *make*. After the compilation finishes the
*release/game.dylib* is copied to the corresponding directory in the
Quake II installation.


### Compiling one executable with the modules linked in (MacOS)

`make STATIC_MODULES=1 client` builds a single
*quake2* executable that contains the game and the Metal renderer. There is no
*game.dylib* and no *ref_\*.dylib*, and the executable never calls
`dlopen` for either: `GetGameAPI` and `GetRefAPI` are resolved by the
linker.
`STATIC_ROOT` sets where the objects (*obj-metal/*) and the executable (*bin/*)
go, by default `build/release/static-metal/`, never *release/*. The
default build, with its libraries, is unchanged. This is the layout the
platforms that forbid loading code at run time (iOS, iPadOS, tvOS,
visionOS) need, and on MacOS it removes the search for a game library in
the game directories.

In this build:

* The game module is the one linked in. The `game` cvar still selects
  data directories (maps, models, sounds), but a code mod, a *game.dylib*
  in a game directory, is not loaded: it is unsupported.
* The renderer is the one linked in. If `vid_renderer` names another
  renderer, the engine prints two lines (the cvar value is not in this
  build, and the linked renderer is used) and loads the linked one. The
  cvar itself is left as it is, so a static run never rewrites the
  archived `vid_renderer` that a dynamic build shares.
* The build compiles out every module loader (`Sys_LoadLibrary`, the
  game library search), so no library is opened as a module. Only the
  client is built: `make STATIC_MODULES=1 client`; any other goal
  (`all`, `server`, `game`) is an error.
* It needs *ref_metal.metallib* beside the executable (the build writes
  it there).

The `tests/check-static-modules.sh` check, part of the gate, builds the
objects of the mode and checks that each module exports only its entry
point; `tests/check-static-modules.sh --full` also links the executable and
checks it with `otool` and `nm` (CI's macOS job runs it).

### A macOS app bundle, and Game Mode

`make macos-app` (macOS only; not part of `all`) builds
`Portmanbeau Quake II.app` into `build/release/` (`build/debug/` with
`DEBUG=1`). Its version is `APPVERSION` in *src/common/header/common.h*,
which the window title and the console show too. Its icon is drawn by
*stuff/macos/icon.c* as the app is built.
`Contents/MacOS/` holds *quake2*, *ref_metal.dylib*, *ref_metal.metallib*
and *baseq2/game.dylib*, where the engine looks for
them (the directory of the executable); *Contents/Info.plist* comes from
*stuff/macos/Info.plist.in*. It declares the app a game
(`LSApplicationCategoryType` `public.app-category.action-games`,
`GCSupportsGameMode`, `LSSupportsGameMode`), which macOS needs before it
turns Game Mode on for a full screen, frontmost app on Apple silicon with
macOS 14 or later. The bundle has only the linker's ad hoc signature and is
meant to be run where it was built, with `-datadir` and `-portable`:

    "build/release/Portmanbeau Quake II.app/Contents/MacOS/quake2" -datadir /path/to/quake2 -portable +set vid_fullscreen 1

With `-portable`, *config.cfg* and the saves are written under
*Contents/MacOS/baseq2/*. Running `make macos-app` again keeps them: it
replaces only the files it copies and the *ref_\** files beside the
executable, and never removes the bundle. `make clean`
removes *build/* and the bundle with it, including anything `-portable`
wrote there.

Opened with a double click, the app needs no option: when it finds no game
data it says so and offers to choose the folder that *baseq2/* is in. A
folder is refused when it has no *baseq2/pak0.pak*, when that file is not
a pack file, or when it holds the 2023 edition: the window then says what is wrong with the folder, and another
one can be chosen. Quit or Cancel ends the app. The choice is saved in
*datadir.path* in *~/Library/Application Support/Portmanbeau* (one line, the
path; [how to forget it](#game-data-on-a-mac)) and is used by every later start
that finds no game data elsewhere, except with `-datadir`, `+set basedir`,
`-portable` or as a dedicated server. Nothing is written to the chosen
folder. Choose a folder that holds Quake II only: every folder in it can be
loaded as a mod, and a mod runs code. The window opens only for a start
through the Finder, the Dock or `open` without arguments; from a terminal or
a script, missing data is an error message that names the missing file, the
option `-datadir` and the folders that were searched. If a folder given on
the command line does not exist, the message names that folder instead.

The first start, one with no saved settings, fills the screen at the
display's own size. To change that, choose "video" in the main menu. The
exact rule is under `vid_fullscreen` in
[the list of cvars](040_cvarlist.md). The keys of a first start are under
[Keyboard](#keyboard).

`MACOS_BUNDLE_ID` sets the bundle identifier
(`io.github.beaubender.portmanbeau`). `MACOS_MIN` (default 14.0) is
the oldest macOS the bundle is built for: the engine, SDL, the game, the
renderer and its shaders are compiled for it, and the Info.plist names it.
These programs are built apart from the plain build, under
`build/macos-<MACOS_MIN>/`, so `make macos-app` does not fill `release/`, and
the plain `make` is not affected by `MACOS_MIN`: its programs need the
macOS version they were built on. The bundle has not been run on an older
macOS (`docs/runbook/FIX356.md`). There is no public call that reads Game
Mode's state; `log show --last 2m --predicate 'process == "gamepolicyd"'`
shows "Game mode status is now on". The iOS, tvOS and visionOS Info.plists
carry the same three keys. The bench adapter's `bundle=1` case setting runs
a case from the bundle and records the verdict (`docs/runbook/TASK247.md`).

### iPhone and iPad (simulator)

On a Mac with Xcode and its iOS platform, `make ios` builds an app for
the iOS simulator, *build/ios-iphonesimulator/release/Quake2.app*, from
the Makefile's own source lists: no Xcode project. It is the build of
the section above, compiled for
`arm64-apple-ios17.0-simulator`: the vendored SDL3, the client, the game
and `ref_metal` are linked into one *quake2*, so, as there, a mod's game
library is not loaded (the `game` cvar still selects data directories).
The bundle holds *quake2*, *Info.plist* (from *stuff/ios/Info.plist.in*),
*ref_metal.metallib* and no game data, and is signed ad hoc. `IOS_SDK`
(`iphonesimulator` or `iphoneos`, the latter unsigned), `IOS_MIN`
(17.0), `IOS_BUNDLE_ID`, `IOS_ROOT` (the output, never *release/* or
*debug/*) and `IOS_BUNDLE_DATA` (a directory whose *baseq2/* is copied
into the bundle, for a local build only) are described at the top of the
Makefile. `make ios_objects` builds the objects alone.

`scripts/ios-sim.sh smoke --out DIR` builds the app with a synthetic pak
(*scripts/ios/smokepak.py*: a palette, a console font whose glyphs are
transparent and a console background, made from formulas, no id
Software data), runs it on a simulator device it creates and deletes
again, and checks from the engine's own log and frame that `ref_metal`
reached the console, that the simulator's screenshot of the screen
is that frame pixel for pixel (on the Apple TV and the Apple Vision Pro
the screen's safe area is; so a stretched, cropped or
shifted picture fails), and that the app quit through its own quit
path. On an iPhone or iPad the app must also open in portrait, as a new
simulator is held, and follow a turn to landscape and back with no
restart of the video. It writes the build and the logs to
DIR, which must be outside the checkout; the app's data and write
directory is *Documents/* in its data container (see below). The simulator's
Metal device reports no Apple GPU family; in the simulator only,
`ref_metal` does not check its apple5 floor and logs a line that says
so, while a device build still refuses a GPU below it.
`scripts/ios-sim.sh selftest` checks the smoke's own rules (bounded
`simctl` calls, the device lists, the launcher line) against a fake `xcrun`.

Before it deletes its device, every run of `ios-sim.sh` (`smoke` and
`run`) prints one line about the device's launcher process, SpringBoard
(the home screen), read from the device's own launchd and from nothing on
the host: `launcher: no crash` (the launcher kept its process and its last
exit status since the device booted), `launcher: 1 crash(es): ...` (it
exited meanwhile, with the process, the old and new pid, the last exit
status, -11 being a SIGSEGV, and the time it was seen), `launcher: 1
crash(es) before the run: <label>, pid <n>, last exit status <s>, seen at
<time>` (the first read already showed a last exit status other than 0,
so it crashed during the boot), or `launcher: unknown (...)` (the device
did not boot, or could not be asked, or its launcher was not listed or
not running at the start). A crash fails the run, and so does an
unknown: it is never a pass. `IOS_SIM_LAUNCHER_CRASH_OK=1` prints the
line and lets the run pass anyway (the count is 1: launchd keeps the last
exit only). This tells a run apart from the error dialogs about the
launcher that the simulator shows after many runs
(*docs/runbook/TASK180.md*).

`tests/check-ios.sh`, part of the gate, compiles the objects for the
simulator and checks their platform, exports and AppKit references;
`--full` also builds and checks the bundle. Both print one skipped line
where there is no iOS simulator SDK. With the device SDK they do the same
for a device (`IOS_SDK=iphoneos`, below), and they run
`scripts/ios-device.sh --selftest`.

### Apple TV (simulator)

`make ios IOS_SDK=appletvsimulator` builds the same app for the Apple TV
simulator (`arm64-apple-tvos17.0-simulator`, Xcode's tvOS platform needed),
with its own *Info.plist* (*stuff/ios/Info-tvos.plist.in*). It is the
iPhone build with the touch overlay, the on-screen keyboard and the
iPhone's window hints left out. An Apple TV has no Files app, so there is
no place a person can copy game data to on a device, and the way to put it
there is not settled. The app says so when it finds no game data (the text
is in `Sys_MissingDataMessage`). On the simulator the game data goes into
the app's *Documents/baseq2*, which `scripts/ios-sim.sh run --data` does
for you (*docs/runbook/TASK23.md*, "The missing-data text").

To play, pair a controller (an MFi, Xbox or PlayStation one) with the
Apple TV. Shown in the simulator, with a test build's virtual controller:
the left stick moves, the right stick turns and the menu button (options,
start) opens and closes the game menu; the Siri Remote drives the menus
(below). A fresh start also binds the rest of the controller from the
default table, which is unit-tested: the right trigger to attack, A
(cross) to jump, B (circle) to crouch, Y (triangle) and the right
shoulder to the next weapon, the left shoulder to the previous one, X
(square) to use the selected item and the view button to the inventory.
In the simulator, with the test build's controller, each of those but X
is shown firing (*docs/runbook/TASK23.md*). A binding that is already
there, and every binding once a `config.cfg` exists, is kept. In the
menus the d-pad or the left stick moves, A selects and B goes back. On
the key and controller binding screens select waits for the new key, as
on every platform: in the tvOS simulator the walk of the menus enters
bind mode on every binding item, a controller button binds it, and back
(Escape) leaves it without binding anything.

The tvOS simulator adds a controller of its own, named `Gamepad`, about
a second after the start. The engine opens it only when no other
controller is connected, and turns to a controller connected later. The match
is the name `Gamepad` (SDL gives every unidentified controller on tvOS 14 and
later the same vendor and product), so a real third-party pad that reports
that name would also be passed over while another gamepad is connected. A real
Apple TV is not verified.

The Siri Remote drives the menus as keys: a click on the up, down, left
or right edge of its touch surface (the ring on the second generation)
moves, a click in the middle selects, and the Back (Menu) button goes
back, or opens the game menu during play. Every menu screen works with
those six; the address book (typing a server address) is not there,
since tvOS has no keyboard to type it with, and a server found
on the local network is still joined from the list.
`IOS_SIM_SDK=appletvsimulator scripts/ios-sim.sh run --out DIR --data DATA`
runs it on an Apple TV simulator device (DIR outside the checkout, as for
the smoke); `tests/check-tvos.sh` builds its objects in the gate. The
launcher line (above) is about PineBoard there, the Apple TV's launcher:
`launcher: no crash`, a crash or `unknown`, with the same effect on the
run.

### Apple Vision Pro (simulator)

`make ios IOS_SDK=xrsimulator` builds the same app for the Apple Vision Pro
simulator (`arm64-apple-xros1.0-simulator`, Xcode's visionOS platform
needed), with its own *Info.plist* (*stuff/ios/Info-visionos.plist.in*,
the Apple Vision device family). It runs in a window, on `ref_metal`, and is the iPhone build with the touch overlay,
the on-screen keyboard and the iPhone's window hints left out (the
on-screen keyboard is back, below). The game data goes where it does on an
iPhone: the app's *Documents* is meant to show in the Files app under
"On My Apple Vision Pro" > "Quake II" (the app's missing-data text names
that place; the Files app itself was not driven), and the engine finds
*baseq2* there with no option. On the simulator the paks were copied into
*Documents/baseq2*, where the Files app would put them, and the engine
found them (TASK175 slices 2a and 2b). A
controller walks the menus and plays on the simulator, which adds a
controller of its own named `Gamepad` that the engine passes over while
another is connected (slice 2b). Look-and-pinch input is wired from the
code: the app's *Info.plist* asks for indirect input events, a pinch
reaches the engine as a mouse button, and the on-screen keyboard shows
while the console takes text (slice 2c-1). In a menu a pinch selects the
item it is on, moves a slider one step towards it, and steps a spin
control; on no item it does nothing (slice 2c-3). Leaving a menu takes a
pad or a keyboard. The window's size is the system's: the engine does not
set it, and it follows a change of it live (slice 2c-2). Not done: nothing here has been run on a
headset; a real pinch, typing on the visionOS keyboard and a person's
resize of the window were not tried, since `simctl` cannot send them
(*docs/runbook/TASK175.md*, "Left for slice 2c").
`IOS_SIM_SDK=xrsimulator scripts/ios-sim.sh run --out DIR --data DATA`
runs it on an Apple Vision Pro simulator device (DIR outside the
checkout, as for the smoke); `tests/check-visionos.sh` builds its objects
in the gate. The launcher line (above) is about SurfBoard there, the
visionOS launcher: `launcher: no crash`, a crash or
`unknown`, with the same effect on the run.

### Running on an iPhone or iPad

A device runs only an app signed by the owner's Apple developer team, so
the device build is made unsigned and signed afterwards, on the Mac that
holds the signing identity. What the owner needs:

- an Apple developer team: the paid Apple Developer Program, or a free
  personal team, whose profiles last 7 days and hold fewer entitlements;
- an "Apple Development" signing identity (certificate and key) in the
  login keychain;
- a development provisioning profile for the app's bundle identifier
  (`IOS_BUNDLE_ID`, `org.yquake2.quake2` unless the build sets another)
  that lists the device, as a *.mobileprovision* file. The profile's
  App ID must be that identifier exactly; a wildcard App ID is refused;
- the device paired with the Mac, with Developer Mode on (Settings >
  Privacy & Security > Developer Mode);
- Xcode, whose `xcrun devicectl` installs and starts the app.

One command does the whole of it, "Build, sign, install and copy the data in
one command" below. Its steps one by one, from the checkout:

```sh
make ios IOS_SDK=iphoneos
scripts/ios-device.sh sign --identity "Apple Development: NAME (ID)" --profile PROFILE.mobileprovision
scripts/ios-device.sh install --device DEVICE
scripts/ios-device.sh launch --device DEVICE
```

`make ios IOS_SDK=iphoneos` builds
*build/ios-iphoneos/release/Quake2.app* for `arm64-apple-ios17.0`, with
MetalFX linked weak (`ref_metal` uses it where the device has it), the
shaders compiled for the device and `CFBundleSupportedPlatforms`
`iPhoneOS`, and leaves it unsigned: a device refuses the ad hoc signature
of the simulator's build. With a bundle identifier of your own, pass
`IOS_BUNDLE_ID=...` to `make` and set it in the environment for the
script too.

`scripts/ios-device.sh sign` takes the identity's name (as Keychain
Access shows the certificate) and the profile on the command line or in
`IOS_SIGN_IDENTITY` and `IOS_PROFILE`; neither is stored anywhere. It
refuses a profile that `security cms -D` cannot decode, that has no
application identifier or team, or that is for another bundle identifier
than the app's (it names both), and an app that is not the device build.
It then writes the profile's entitlements to a private scratch file,
copies the profile into the bundle as *embedded.mobileprovision* and signs
the bundle with `codesign --force --sign IDENTITY --entitlements FILE`;
the signature is checked with `codesign --verify --strict`. If signing or
the check fails, or is interrupted, the profile and the signature are
removed from the bundle again, so `install` refuses it. An identity that
starts with a hyphen is refused (`-` is codesign's ad hoc identity).
Nothing of the decoded profile, which holds the team's certificates, is
printed. A line of `codesign` is printed only when it is one of a few known
messages that name no certificate, with the identity replaced by
`<identity>`. Of a failing `devicectl` (or `make`, see below) up to five
lines are printed, with the scratch directory, the home directory, the team
(in `deploy` only) and the device replaced by `<scratch>`, `<home>`, `<team>` and `<device>`.
The script's messages name paths relative to the repository.

`install` and `launch` take the device's identifier as `xcrun devicectl
list devices` shows it (or `IOS_DEVICE`). `launch` passes any further
arguments to the engine, for example `scripts/ios-device.sh launch
--device DEVICE +map base1`. Each step is bounded (`IOS_DEVICE_SIGN_SECONDS`,
`IOS_DEVICE_INSTALL_SECONDS`, `IOS_DEVICE_LAUNCH_SECONDS`); Ctrl-C ends
the running `codesign` or `devicectl` before the script exits. The
script's header describes the rest. The game data then goes into the
app's folder as described below; the app finds it there with no option.

#### Build, sign, install and copy the data in one command

`scripts/ios-device.sh deploy` builds the app, signs it, installs it on the
connected iPhone or iPad and copies the game data into it. Put your own
values into *config.mk* at the top of the checkout, a file git ignores and
`make` reads too, one plain value to a line:

```make
IOS_BUNDLE_ID = com.example.yourname.quake2
IOS_TEAM = YOURTEAMID
IOS_DATA = /path/to/quake2
```

`IOS_BUNDLE_ID` is a bundle identifier of your own, `IOS_TEAM` the
identifier of your developer team (10 letters and digits), and `IOS_DATA`
the folder that holds *baseq2/*. Then, with the device connected and
unlocked:

```sh
scripts/ios-device.sh deploy --renew-profile
```

- **The device.** The only connected iPhone or iPad is taken. With several,
  the script lists them by name and ends; name one with `--device`
  (`IOS_DEVICE`). One that the Mac reaches over Wi-Fi counts as connected.
- **The profile.** The script looks in the folders where Xcode keeps
  provisioning profiles for one that is for the bundle identifier (and for
  `IOS_TEAM`, when that is set), lists the device and has not expired. Without one it ends, unless `--renew-profile`
  is given: then Xcode makes one, which **registers the device with your
  developer team**; the script says so before it starts. When that fails, the
  script names the cause if it knows it, and after every cause, not only an
  unknown one, it prints the command that shows Xcode's own text, which may
  name your certificate and so is not printed; the command works on a copy of
  `stuff/ios/profile-app`. Xcode needs your
  Apple account in its settings (Accounts) for that. A profile that still
  fits is used as it is, with or without the option. `--profile`
  (`IOS_PROFILE`) names a file to use instead.
- **The signature.** The identity is the "Apple Development" one of your
  login keychain. With several of them, `security find-identity -v
  -p codesigning` lists them; give the SHA-1 of one with `--identity`
  (`IOS_SIGN_IDENTITY`). macOS may ask for the login password before the key
  is used; after about 3 seconds of waiting the script says that a prompt may
  be on the screen.
- **The app.** The script signs the app that its own build wrote. It takes
  the path from the build's output, where `make` names the app (`===> APP`),
  so it is the right one too when `DEBUG`, `ASAN`, `UBSAN` or `IOS_ROOT`, in
  the environment or in *config.mk*, moves the app out of
  *build/ios-iphoneos/release/*. When the build names no app, the script ends
  before it signs.
- **The data.** Copied are *baseq2/\*.pak* (names in lower case) and the
  folders *players/*, *video/* and *music/*. A pak with a line break in its
  name is not copied, and the script says so. A pak that the device has with
  the same size is left out. Your configuration and saved games on the
  device are not touched, and nothing is deleted there. If the first copy
  fails, start the app once, so that it makes its *baseq2/* folder, then run
  the command again with `--skip build --skip sign --skip install`.

`--skip build`, `--skip sign`, `--skip install` and `--skip data` leave a
step out, and can be given together: `--skip build --skip sign --skip
install` copies the data alone. An option goes before the environment, and
the environment before *config.mk*; `--bundle-id`, `--team` and `--data` are
the options of the three values above. The script does not print the values,
and because a folder may be named after one, for an app outside
*build/ios-iphoneos/release/* and *debug/* it prints only `Quake2.app`, or
"the app" when the name is another one, and `<path>` for such a folder in the
error lines of `make`.
`--app DIR` (`IOS_APP`) signs and installs an app that is built already, and
leaves the build out. With `--skip build` and no `--app` the script takes
*build/ios-iphoneos/release/Quake2.app*, whatever `DEBUG`, `ASAN`, `UBSAN` and
`IOS_ROOT` say, and so do `sign`, `install` and `launch`. When `make` put the
app elsewhere, give that app's path with `--app`.

The first time, the device refuses to start the app until you trust the
developer: Settings > General > VPN & Device Management. With a free team the
profile ends after 7 days and the app no longer starts: run the command
again.

Distribution through the App Store or TestFlight is not covered: the
build is for the owner's own devices.

### Game data on iPhone and iPad

The app holds no game data. On iOS the only place a person can put files
into an app is its *Documents* folder, which the Files app shows under
"On My iPhone" (or "On My iPad") > "Quake II" (the app sets
`UIFileSharingEnabled` and `LSSupportsOpeningDocumentsInPlace`). The engine
uses *Documents* as its home directory, so it searches *Documents/baseq2/*
first and needs no option:

1. Start the app once. It creates *Documents/baseq2/* and, with no game
   data, shows an alert that names this place and *pak0.pak*, then quits.
2. Copy *pak0.pak* (and *pak1.pak*, *pak2.pak* if you have them) from the
   *baseq2/* folder of your Quake II into *Quake II > baseq2* in the Files
   app, or into the app's folder through Finder's device file sharing. The
   optional *players/*, *video/* and *music/* folders go next to them.
3. Start the app again.

The device's volume is case sensitive and the engine opens numbered paks
as *pak0.pak*, *pak1.pak* and so on, in lower case. A file named
*PAK0.PAK* is not found; the alert says to rename it.

`scripts/ios-sim.sh run --out DIR --data GAMEDIR` does the same on the
simulator: it copies *GAMEDIR/baseq2/\*.pak* (and *players/*, *video/*,
*music/* when present) into the app's *Documents/baseq2/*, starts the app
on a throwaway device and deletes the device at the end. `--no-data` runs
with no data at all, `--launch "ARGS"` (repeatable) is one start of the
app with engine arguments, and `--shot SECONDS` takes a simulator
screenshot and ends the app. Without either data option the synthetic
data of the smoke is used. The words of a `--launch` argument are split at
spaces and never expanded as file patterns. The engine's log is removed
before each start, so each start is judged by its own. A start that ended
on its own must show the engine's quit line, as a whole line, in its own
log (*engine.N.log*), or, for a start with no game data, the whole
missing-data text as a line there and, in the app's output
(*console.N.log*), that text followed by the engine's last line on quitting
as the last line of the engine's output there, which is where that start
ends;
without either the app was killed or crashed and the run fails. A
start that `--shot` ended needs none, and an app that ended before the shot
is reported. Without `--shot`, closing the app from the app switcher is
reported as killed.

The script touches only its own device. Every `simctl` call that changes
something (`shutdown`, `delete`, `erase`, `uninstall`, `terminate`, `boot`,
`bootstatus -b`, `install`, `launch`) names
the UDID of the device it created, never another. That device must be
absent from the device list before `simctl create`, present in the list
taken after it and gone from the list at the end; each of the three is a
failure. Other devices come and go on a Mac (Xcode Previews creates and
deletes its own): one that was listed before the run and is missing at the
end is printed as a warning that names its UDID, and does not fail the run.

### Playing on iPhone and iPad

With the touch controls on (the default on iOS) the game is played with
the fingers. In the game the left half of the screen is the move stick
and the right half the look stick, both floating: the stick is where the
finger lands, and a ring is drawn there. The buttons are in the lower
right corner (fire, jump, use item, crouch, next weapon, previous weapon)
and at the top (inventory, menu, console, help computer). A tap on
inventory or help computer opens it and a second tap closes it; in a
deathmatch the help computer's button shows the scores. While the
inventory is open, the previous weapon and the next weapon button are
labelled `^` and `v` and move the selection up and down, and use item uses
the selected item; a weapon is chosen in the list too. In a menu, the
console or a chat message the screen shows a d-pad at the lower left and
OK and Back at the lower right instead: they press the d-pad and the
confirm and back buttons of the virtual gamepad, which the menus read as
they read a controller, but for `joy_confirm` and `+joyaltselector`: OK
always selects and Back always goes back; only where a page waits for a
button to bind are they answers like any other. The console button is there
too; it raises the on-screen keyboard, which is shown only while text is
typed.

A start changes no binding of a *config.cfg* that exists. If it was written
before a first start bound the d-pad's left and right, `^` and `v` print
that `DP_LEFT` or `DP_RIGHT` is unbound. Bind them in the console with
`bind DP_LEFT "invprev"` and `bind DP_RIGHT "invnext"`, or by touch: options
menu, "gamepad...", "buttons...", "prev item", OK, then the
d-pad's left, and "next item", OK, then its right.

A menu item can also be tapped. That opens it, moves a slider one step
towards the finger, or puts a list on its next choice (after the last the
first), and makes a text field the current one. Where the name of a slider or
a list ends in three dots, a tap on the name opens the page behind it, and one
on the value changes the value. A tap beside the items does
nothing, and neither does one between the four keys of the d-pad, or a
finger that moves more than 10 points before it lifts. A finger that was
down before the page was shown, or before a warning that the item ends the
game or a new list of a key preset was, does nothing either, on an item or on the d-pad or OK. While a
message box is up a tap closes it and does nothing else, and a finger that was
down when it opened or went does nothing. After a box has gone by itself the
menu takes no touch for a quarter of a second, and none while the loading
picture is over it. Back alone goes one step back in each of these cases (a
message box closes and the page stays), but for one that would cancel textures
being upscaled, which is held back as the others are unless the loading
picture is over the menu. A finger that lands just as the d-pad and the
buttons change their size or side does nothing either, but for one that lands
where Back is now: so one on "Back" as it was drawn may do nothing, and one on
"down" as it was drawn may go one step back. Nothing is selected. Crouch is
the same button as Back: pressed just as a menu opens, it closes that menu
again. While a key is waited for on the pages of the keys and buttons a tap ends the wait and
binds nothing. When a saved game is about to be deleted, a tap on it is yes
and one anywhere else is no. A tap with a Pencil acts as Enter on the current
item, not on the one touched, and nothing of this holds it back. The rows of a
menu are small on a phone; `r_menuscale` makes them larger.

The size and the side of the controls are the "touch size" and "left-handed"
items of the page behind "touch controls..." in the options menu. Elsewhere
`in_touch` does nothing, and the menus have none of the three.

When the safe area (the part of the screen clear of the sensor housing, the
rounded corners and the home indicator) is taller than it is wide, the
controls have a layout of their own. The two sticks are side by side at the
bottom, each half the width. Above them fire, jump and use item stand in a
column at the right edge, and crouch, next weapon and previous weapon at the
left edge, which leaves the middle third of the width free of them.
Inventory, menu, console and help computer stay at the top, the d-pad, OK
and Back at the bottom, and "left-handed" mirrors it all.

The controls are shown only while touch is the only input. While a hardware
keyboard is connected they are not drawn in the game, the console or a chat
message, and a touch there does nothing; a menu still has its d-pad, OK and
Back, and its items can be tapped. A physical controller is used instead of
them, and then they are not drawn anywhere and a tap does nothing. Both
count from the moment they are connected, at the start or later, and the
controls come back without a restart when the last of them is disconnected.
A controller is in use about two seconds after it is connected. The console
says which one: `Gamepad in use: '<name>', the touch controls are idle.`, or
`No controller is connected, only the touch controls are there.`
A control that is held when they go is released, and a finger that is down
when they come back has to be lifted first.

The row "touch controls..." of the options menu turns them off and on at
once. While they are off and no keyboard or controller is connected, the
menu button stays in the game and the menus keep their d-pad, OK and Back,
and take taps, so they can always be turned on again. While a scoreboard,
the help computer or the inventory is up, the menu button's first press puts
it away, and ends a deathmatch intermission once it has lasted five seconds;
if it is still up, the next press opens the menu.

A hardware keyboard works with nothing to configure: W, A, S and D walk after
a first start, as on a desktop ([Keyboard](#keyboard)), and "key bindings..."
of the options menu changes the keys; with
neither a keyboard nor a mouse it is grey. On a keyboard without an
Esc key, press and release the Command key alone,
within half a second: that is Esc, which opens the menu and goes back in
it. Hold Shift and do the same for the console; the backquote key, left of 1,
opens it too, where the keyboard has one. A Command key you have bound
(`bind COMMAND` in the console; the menu cannot capture it) is
never taken for this, so bind another key to `menu_main` then. There is no stand-in for the function keys: save and
load from the menu, or bind their commands to other keys.

A trackpad or a mouse on an iPad turns the view, and a click is a mouse
button, as on a desktop. The pointer is hidden in the game. In a menu it is
shown, and a click anywhere is Enter on the current item, as on a Mac; the
on-screen d-pad, OK and Back, and the items by their place, take fingers
only. With the whole screen, iPadOS can lock the pointer, and the view turns
without end. Where it does not, as in a smaller window, the game follows the
mouse's own movement if iPadOS passes it on, and else the hidden pointer:
the view then turns until the pointer reaches the edge
(*docs/runbook/FIX374.md*).

#### The iPhone Duo

The iPhone Duo is a foldable with an outer and a larger inner display. The
window follows a change of its size or of its safe area (the part of the
screen clear of the sensor housing, the status bar, the home indicator and,
from iOS 26, the rounded corners, *docs/runbook/FIX421.md*) while the game
runs, with no `vid_restart`: the drawable, the 3D view, the HUD, the
console, the menus and the touch controls are laid out again on the next
frame. Each of the system's insets is taken on its own, since the two sides
need not be equal. Only the move for the rounded corners ties them
together: both sides go in by the smaller of the two that the system asks
for, unless the safe area has a side further in already, and the top and
the bottom go in as far. The view is never narrower than `fov` across, so
in a tall window the whole 4:3 view stays in the picture and more shows
above and below it (*docs/runbook/TASK172.md*). The same path runs on an
iPad when the home indicator's inset moves after a turn between the two
landscape orientations, and on an iPhone or iPad turned to portrait and
back (*docs/runbook/FIX207.md*).

On 2026-12-19 the iPhone Duo simulator with iOS 27.3 was unfolded and then
folded with the game running, through Xcode 27.3's device tools. The game
moved to the other display each time and filled it, with no restart
(*docs/runbook/TASK352.md*). The simulator with iOS 27.2 cannot be folded
this way: the same command answers that the device has no hinge.

Not supported yet:

* A fold has not been shown on a real device (card
  [#1182](https://github.com/BeauBender/quake2/issues/1182)).
* A turn of a real iPhone or iPad to portrait has not been shown, only the
  simulator's.
