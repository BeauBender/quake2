# Portmanbeau Quake II Documentation

Welcome to the Portmanbeau Quake II documentation. Here is documented how
Portmanbeau Quake II is installed and configured. Please make sure to read
through the whole guide before asking questions!

Portmanbeau Quake II is based on id Software's Quake II source release.
[FORK.md](../FORK.md) names the project and the commit its code was taken
from; the git history is the record of every change since.

Some general hints:

* No matter what's the current keyboard layout or on which platform the
  game is running, the console is always opened and closed by pressing
  **Left Shift + Escape**.
* Portmanbeau Quake II saves its configuration, savegames and screenshots to
  *~/Library/Application Support/Portmanbeau*, a folder no other Quake II
  uses. It does not look for the files of another Quake II. To bring them
  along, copy the folder yourself before the first start, for example
  `cp -R ~/.yq2 ~/Library/Application\ Support/Portmanbeau` (or
  *~/.local/share/YamagiQ2* in place of *~/.yq2*).
  If you have started the game already, move its new folder away first, or
  the copy ends up inside it.
  If Portmanbeau Quake II is started with the `-portable` switch all data is
  saved in the same directory as the executables. On iOS, iPadOS, tvOS and
  visionOS the app's *Documents* folder is used instead, see the
  [Installation Guide](020_installation.md).

The documentation is split into several documents:

* [Index File](010_index.md)
* [Installation Guide](020_installation.md)
* [Configuration Guide](030_configuration.md)
* [List Of All New Console Variables](040_cvarlist.md)
* [List Of All New Commands](050_commands.md)
* [Multiplayer Server Configuration](060_multiplayer.md)
* [Packaging Guide For Maintainers](070_packaging.md)
* [Contributing Guide](080_contributing.md)
* [Unit Tests, Pins And Coverage](085_unittests.md)
* [File Listings](090_filelists.md)
* [Renderer Frame Pins](100_renderpins.md)
