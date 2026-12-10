# TASK282: LICENSE names only software the tree ships, links or vendors

`docs/runbook/TASK36.md` is not on `main` yet (it is on `origin/task36`), so the Info-ZIP and miniz entries are
still in `LICENSE` here and are TASK36's. This card judged the entries TASK36 listed as stale.

## Verdicts

| Entry | Verdict | Reason | Proof |
| --- | --- | --- | --- |
| cURL (library-form list) | removed | No source, build or link reference; `tests/check-removed-deps.sh` keeps it out. | `git grep -il 'curl' -- src Makefile stuff scripts third_party/sdl3.make` prints nothing |
| libGL (library-form list) | kept | `ref_gl1.so` still links `-lGL`, and the GL1 and GL3 renderers load a libGL by name. | `git grep -n -i 'libGL\|-lGL\|-framework OpenGL' -- src Makefile` prints `Makefile:951: ... LDLIBS += -lGL`, `Makefile:872` and `Makefile:1715` (`-framework OpenGL`), and `src/client/refresh/gl3/gl3_sdl.c:159-165` |
| Cocoa SDL entry points (summary line and the Darrell Walisser / Max Horn text) | removed | No SDLMain file or NSApplication entry point in the tree; the engine uses SDL 3's `SDL_RunApp`. | `git grep -n -i 'SDLMain\|NSApplication\|Cocoa-ized\|Darrell Walisser\|Max Horn' -- . ':!third_party/SDL3' ':!LICENSE'` hits only `SDL_main` in `tests/check-ios.sh`, no source file; `git ls-files \| grep -i sdlmain` prints nothing |
| zlib (summary line and the Gailly / Adler notice) | removed | No zlib library, header, link flag or copied zlib source in the tree. The Python `zlib` module in `scripts/` is the interpreter's own and ships nothing. SDL 3's own zlib-licensed text stays in `LICENSE`. | `git grep -n -i 'zlib\|-lz\b' -- src Makefile stuff third_party/sdl3.make` prints nothing; `git grep -il 'Gailly\|Mark Adler\|madler'` hits only `LICENSE` before this change |
| SDL (on platforms other than macOS, system SDL 3) | kept | `Makefile` still finds the system SDL 3 by `pkgconf` on non-macOS targets and `third_party/sdl3.make` says so; the line is true of the build files even though record 0008 builds Apple only. | `git grep -n 'pkgconf' -- Makefile third_party/sdl3.make` hits `Makefile:12,150,172-173,486` and `third_party/sdl3.make:13` |

Kept without a check, as TASK36 recorded: Quake II, Info-ZIP and miniz (TASK36's), stb, GLAD, SDL 3 and the client
credits.

## The vendored SDL 3 tree

`third_party/sdl3.make` compiles `video/SDL_stb.c`, `stdlib/SDL_crc32.c`, `video/SDL_yuv.c`,
`video/yuv2rgb/yuv_rgb_*.c`, `hidapi/SDL_hidapi.c` and `joystick/hidapi/*`. Bundled third-party code that ends up in the build:

- stb_image and miniz (`video/SDL_stb.c`): stb_image is Sean Barrett's dual public domain / MIT; `LICENSE` already carries that author's
  MIT text. miniz is public domain (unlicense), no notice owed.
- Gareth McCaughan's qsort (`stdlib/SDL_qsort.c`): zlib licence, the SDL 3 text in `LICENSE` covers it; the file keeps its notice.
- Khronos headers (`video/khronos`): headers only, not linked code.
- HIDAPI (`hidapi/SDL_hidapi.c`, BSD) and yuv2rgb (`video/yuv2rgb`, BSD): both BSD 3-clause with the clause that binary
  redistributions reproduce the notice "in the documentation and/or other materials". The existing SDL 3 credit only pointed at the
  files, so a binary release would not carry the notice. The credit is extended: `LICENSE` now ends with the two texts,
  copied unmodified from `third_party/SDL3/src/hidapi/LICENSE-bsd.txt` and `third_party/SDL3/src/video/yuv2rgb/LICENSE`.

## Diff check

`git diff --numstat LICENSE` prints `65 36`: 36 deleted lines (three summary lines, the zlib block and the Cocoa block with
one separator each) and the 65 added lines are the two appended texts. No other line moved.
