# TASK36: drop the Info-ZIP and miniz credits from LICENSE

TASK8 removed `src/common/unzip/` (minizip and miniz). `LICENSE` kept the
"- Info-ZIP" and "- miniz" summary lines and the Info-ZIP licence text.

## Checks before the removal

- `git grep -il 'info-zip\|miniz\|unzip'` outside `docs/plans/` and `CHANGELOG`
  finds `LICENSE`, `doc/020_installation.md` (the macOS `unzip` command, not
  code), `docs/DEPENDENCIES.md` (the TASK8 removal row),
  `docs/decisions/0001-remove-optional-dependencies.md`,
  `tests/check-removed-deps.sh` (the guard that keeps them out) and the vendored
  SDL 3 tree. No shipped source file carries an Info-ZIP header.
- The one real hit is `third_party/SDL3/src/video/miniz.h` (and `SDL_stb.c`,
  which includes it), part of the byte-identical upstream SDL 3 tarball. Its
  header names the "unlicense" public-domain statement, not the Info-ZIP
  licence. It is not editable (`tests/check-vendored.sh`); SDL 3 is already
  credited in `LICENSE`. The orchestrator may card whether that file needs its
  own credit line.

## The change

`LICENSE`: removed the "- Info-ZIP" and "- miniz" summary lines and the whole
Info-ZIP licence block with its separator. Nothing else changed (the
"- libopenal" line is left for FIX2).
`grep -niE 'info-zip|miniz|unzip' LICENSE` prints nothing.

## Other summary entries, shipped or linked today

- Quake II, stb_image_resize.h, stb_vorbis.h, GLAD
  (`src/client/refresh/gl3/glad/`) and SDL 3: still in the tree.
- Client credits (Hecatomb, Icculus Quake 2, KMQuake2, Q2Pro, QuDoS, r1q2,
  stereo quake, zeq2): code lineage, not checked file by file.

## Stale entries (follow-up for the orchestrator to card)

- cURL: `src/client/curl` was removed (`tests/check-removed-deps.sh`); no
  `curl` reference remains in `src` or `Makefile`.
- libopenal: removed with OpenAL; FIX2 takes that line.
- "SDL (on platforms other than macOS ...)": the library-form SDL line; the
  tree builds Apple platforms only (record 0008).
- libGL: no `libGL` link in `Makefile`; the renderers load OpenGL through the
  system or the shim. Verify before removing.
- "Cocoa SDL entry points": no `SDLMain` or `NSApplication` hit in `src`;
  the licence text for it near the end of `LICENSE` may be stale. Verify.
- zlib: no `zlib` reference in `src` or `Makefile`; the zlib licence text may
  be stale. Verify.
