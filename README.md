# Portmanbeau Quake II

Quake II, the shooter from 1997, for Macs with Apple silicon. It plays the
original game from your own copy of its files, and draws it with Metal,
Apple's graphics system. Ray-traced light, MetalFX scaling and HDR are there
if you want them. Without them the game keeps its original light, and it always
plays as it did.

![A pool on the map cool1 with ray-traced lighting: the water mirrors the wall, the lamps and an Enforcer standing in a doorway](docs/images/readme-rt.png)

*The map `cool1` with "all light" ray tracing. Sky light, bounced light and
reflections are set stronger than their defaults. Quake II © id Software;
the picture was made with this program from a legally owned copy of the game.*

## What you need

* **A Mac with Apple silicon.** The game was run on a Mac with an M6, and
  built and run on one with an M1 Max. On the M1 Max sound, mouse, keyboard
  and controller were not tested. Other Apple chips should work, but no run on
  one is recorded.
* **macOS.** It was run on macOS 27.2 to 27.3.1. The app is built for
  macOS 14 or later, but no run on a version older than 27.2 is recorded.
* **The files of Quake II.** They are not included. The free demo, or a copy
  from GOG, Steam or the CD, has them. The mission packs The Reckoning and
  Ground Zero do not work with this app.
* **Xcode,** only if you build the game yourself. The download does not need it.

## How to play

1. Get the game's files. [Game data on a Mac](doc/020_installation.md#game-data-on-a-mac)
   has the steps for the free demo, GOG and Steam. You end up with a folder
   that has a folder `baseq2` in it, and in that the file `pak0.pak`.

2. Get the app from the page
   [Releases](https://github.com/BeauBender/quake2/releases). The game is the
   entry "Portmanbeau Quake II" with a version number, and its file ends in
   `.dmg`. If there is no such entry, there is no download yet, and you can
   [build the app](#build-it-yourself). The entry "Pull request evidence" has
   pictures for reviews and is not the game.

3. Open the file that you downloaded, drag the app onto "Applications", and
   open it there. If macOS refuses, close the warning, open System Settings,
   click "Privacy & Security", and click "Open Anyway" under "Security". Do
   this only for a file from the page above. "Read me first" in the download
   says more.

4. The first time, the game asks for the folder that `baseq2` is in. If the
   game's files are not there, it says what is wrong and asks again. It
   remembers the folder and writes nothing into it. Then the game starts and
   fills the screen.

W, A, S and D walk, the mouse looks around, its left button shoots, and Space
jumps. The game of 1997 walked with the arrow keys. To walk with them again,
choose "options" in the main menu, then "mouse speed...", "classic Quake II" and
"apply". If a *config.cfg* or a *yq2.cfg* in the folder of your copy of the game
has other keys to walk with, those stay, and a *yq2.cfg* that names none keeps
the arrow keys of 1997.

Your settings and saved games are kept in
`~/Library/Application Support/Portmanbeau`. A controller works as soon as it
is connected. To change how the game looks, choose "video" in the main menu:
"graphics preset" sets everything at once, and "ray tracing..." has the light.

### Build it yourself

With Xcode installed, type this in the Terminal in place of steps 2 and 3:

```sh
xcodebuild -downloadComponent MetalToolchain   # once: Apple's Metal compiler
git clone https://github.com/BeauBender/quake2.git
cd quake2
make macos-app
open "build/release/Portmanbeau Quake II.app"
```

### If something does not work

See the
[installation guide](doc/020_installation.md) and the
[configuration guide](doc/030_configuration.md).

## What is new in this version

* **Ray tracing**, as "effects" (shadows, sun, ambient occlusion and water
  reflections on top of the original light) or as "all light", which replaces
  the original light. It needs a GPU that can trace rays.
* **MetalFX**, which draws the 3D view smaller and scales it up.
* **HDR**, on a display that can show it.
* **Sharper textures and models**: textures enlarged on your Mac, and the
  models of the 2023 re-release from your own copy of it. When the folder
  *rerelease* is in your game folder, as in Steam's copy, the models are there
  from the first start.
* **An experimental optimizer** (`optimize run`), which tries settings to
  reach a target that you set. It often does not finish.

All of these but the models are off until you turn them on. The levels, the rules, saved
games and network play are those of the original. The
[full list](doc/010_index.md#what-is-new-in-this-version) says more, and what
was removed.

## iPhone, iPad, Apple TV and Vision Pro

There is no download for these.

* **iPhone and iPad:** you build the app from source and sign it with your
  own Apple developer account. See
  [Running on an iPhone or iPad](doc/020_installation.md#running-on-an-iphone-or-ipad).
* **Apple TV and Vision Pro:** the game runs in Apple's simulators only. No
  run on a real one is recorded.

Linux and Windows are not supported
([why](docs/decisions/0008-apple-platforms-only.md)).

## How this was made

AI coding agents wrote the code of this fork. The owner directs the work and
tests the game. The tool that runs the agents, [Maxine](https://maxine.run),
is the owner's own.

The project has one maintainer and takes no bug reports or patches. The
[contributing guide](doc/080_contributing.md) has its rules, and
[docs/README.md](docs/README.md) is a map of the code.

## Credits and licence

This is a fork of [Yamagi Quake II](https://github.com/yquake2/yquake2), which
is built on Icculus Quake II and on id Software's release of the Quake II
source code. [FORK.md](FORK.md) names the version it was taken from. The git
history is the record of every change.

The code is under the GPL, version 2; see [LICENSE](LICENSE). The game's files
belong to id Software and are not part of this repository. This project is not
affiliated with or endorsed by id Software, Bethesda or Microsoft.
