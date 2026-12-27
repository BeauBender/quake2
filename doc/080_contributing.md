# Contributing Code

Portmanbeau Quake II does not accept contributions. The repository at
<https://github.com/BeauBender/quake2> is the project's home; issues and
pull requests there are open to its owner only, so bug reports and patches
are not accepted. The code is under the GPL, version 2 ([LICENSE](../LICENSE)),
so you may change it and share your version.

AI coding agents write the code of this fork, and its owner directs and tests
it. These are the rules that a change follows. [CLAUDE.md](../CLAUDE.md) has
them in full, with the build and the structure of the code.

* Work starts from an issue that says what must be true at the end. A change
  lands through a pull request, never directly on `main`.
* `scripts/test.sh` passes on every commit. It is never skipped or weakened.
* Gameplay and the default look stay as they are. The savegame format, the
  network protocol and the interfaces between the engine, the game and the
  renderer change only when an issue asks for it, for a very strong reason.
* No new dependency without the owner's approval.
* The history is made of small, distinct commits.
* A change keeps the style of the file it edits.
* A change in the shared code, the server or the tested parts of the client
  starts with a test that fails ([Unit Tests, Pins And Coverage](085_unittests.md)).
* A new console variable or command is described in the
  [variable list](040_cvarlist.md) or the [command list](050_commands.md).
* The code is built and tested on Apple platforms only.
* No game data, secrets or build output in the repository.
