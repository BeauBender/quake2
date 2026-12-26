# 0020. Metal is the only renderer

Status: decided by the owner, 2026-12-25. Replaces one sentence of
[record 0008](0008-apple-platforms-only.md): "`ref_gl1`, `ref_gl3` and
`ref_soft` stay as references", and with it that record's remark that
OpenGL may stay as a switch for comparison.

## Context

The fork runs on Apple platforms, where `ref_metal` draws everything the
other renderers drew. The OpenGL renderers and the layer that ran OpenGL on
Metal were kept to compare it with. Each of them loads the same untrusted
maps, models and images with a loader of its own, so each fault in a loader
had to be found and mended up to four times, and the settings menu had to
explain which setting belongs to which renderer.

## Decision

1. The last commit that builds the older renderers gets a tag,
   `last-four-renderers`, and records of their frames are kept outside this repository. That is the way back to
   a reference.
2. The OpenGL 1.4 renderer, the OpenGL 3.2 renderer with its vendored
   loader and headers, and the layer that ran OpenGL on Metal are removed,
   with their settings, menu entries, tests and checks.
3. Metal is the default renderer on macOS. A configuration that names a
   renderer that was removed starts the default one, and says so once.
4. The software renderer is removed too, in a change of its own after the
   others. When Metal cannot start, the game ends with a message that says
   why; no other renderer is tried.
5. `tests/check-removed-deps.sh` keeps the renderers out of the build, and
   the names of graphics systems this fork does not support out of the
   manual, the README, the build file and the texts a player reads.

## What this does not change

- The settings whose names start with `gl_` and `gl1_` that the Metal
  renderer reads keep their names, so a saved configuration keeps its look.
- The renderer interface (`ref.h`) and the search for a renderer library
  beside the program stay as they are.
- Older records, plans and runbook entries are history and are not
  rewritten.

## Consequences

- A platform without Metal has no renderer: `make` builds the dedicated
  server and the game module there. Record 0008 already calls those
  platforms unmaintained.
- Frames are judged against records of the Metal renderer itself, or
  against the kept ones.
- What tested shared code through an OpenGL renderer tests it through the
  Metal renderer now (`docs/runbook/TASK382.md`).

## Reversal

Take the files from the commit with the tag `last-four-renderers` and add a record that names this one.
