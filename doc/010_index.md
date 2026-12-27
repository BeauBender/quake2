# Portmanbeau Quake II Documentation

This is the fork's copy of upstream's documentation; see [FORK.md](../FORK.md).

Welcome to the Portmanbeau Quake II documentation. Here is documented how
Portmanbeau Quake II is installed and configured. Please make sure to read
through the whole guide before asking questions!

Portmanbeau Quake II is based on Yamagi Quake II, which descends from
Icculus Quake II and id Software's Quake II source release. The files
are modified from upstream; the git history is the record.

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
