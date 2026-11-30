# The re-release's MD5 models, imported from the player's own pak (TASK269)

Part 2 of 3 of P3 in [the high-resolution plan](../plans/high-resolution.md):
the console command `import_md5 <pak>` copies the MD5 meshes, animations and
their images from the player's re-release `baseq2/pak0.pak` into the write
directory, where part 3 (`r_md5 1`) will find them. The command is documented
in [`doc/050_commands.md`](../../doc/050_commands.md).

## What it does

- `src/client/cl_md5import.c`, `src/client/header/md5import.h`; registered
  beside `upscale_textures` in `CL_InitLocal` (`src/client/cl_main.c`).
- The pak path is opened with `open(O_RDONLY | O_NONBLOCK)` (a FIFO cannot
  hold the open) and refused unless `fstat` says it is a regular file. It is
  read with `pread` only, never written and never mounted, so its maps,
  textures and MD2s never enter the search path.
- `CL_MD5ImportCheck` checks the header and then the whole directory
  against the file's size, before the first write: the size at least 12
  bytes; the `PACK` ident; `dirlen` not negative and a multiple of 64; at
  most 65,536 entries (the stock `MAX_FILES_IN_PACK` is 4,096, the
  re-release pak has 14,663); `dirofs` not inside the header; the directory
  inside the file. Then each entry: offset and length not negative, the data
  inside the file, and a non-empty entry neither inside the header nor
  overlapping the directory. The values are 31-bit and compared in 64 bits
  as `len > size - pos`, which cannot overflow. Any failure copies nothing
  and prints one line, `import_md5: <pak>: <why>, nothing written`.
- `CL_MD5ImportClassify` sorts each 56-byte name field into copy, skip or
  refuse. Refused: no NUL in the field, `FS_SafeRelativeName` fails, or the
  last extension (a trailing `.<digits>` run ignored, case ignored, as
  `CL_DownloadFilter` reads it) is `.dll`, `.dylib`, `.lib`, `.so`, `.a`,
  `.cfg`, `.pak` or `.tmp`. Copied: begins with `models/`, the file's own
  directory is `md5`, the name ends in `.md5mesh`, `.md5anim`, `.png`,
  `.tga`, `.pcx` or `.jpg`, and it passes `CL_UpscaleNameOk` (plain
  characters, no empty or dot-led component) and is at most 63 bytes; that
  shape failing the last two is refused. Everything else is skipped.
- Each copied entry: the path `FS_Gamedir()/<name>` must fit `MAX_OSPATH`;
  the entry (at most 64 MiB) is read into memory; `FS_CreatePath` makes the
  directories; the git work-tree check of the file's directory
  (`CL_UpscalePathInGitTree`) must say outside; then `lstat`: nothing there,
  or a regular file with other bytes, is written by `CL_UpscaleWriteFile`
  (a new `O_EXCL | O_NOFOLLOW` temporary file in the same directory, synced
  and renamed over the name, removed on failure); a regular file with the
  same size and bytes is left alone and counted unchanged; a link or a
  directory is left as it is and counted refused.
- One summary line: `import_md5: copied N files (B bytes), unchanged N (B
  bytes), skipped N, refused N, failed N, into <write dir>`. A refused or
  failed entry's reason is printed with `developer 1`.
- Like `upscale_textures`, it is refused from a server's or a demo's text,
  while a demo plays and while connected to a remote server
  (`CL_UpscaleAllowed`), and refused outright when the write directory is
  inside a git work tree (`CL_UpscaleDirInGitTree`).

## The allowlist: the md5 directories' images, not the shader names

The card asks for the image files the meshes name as shaders. In the
player's copy, the 71 distinct `shader "..."` names of the 135 meshes under
`models/` are bare names (`skin_1`, `am_disr`, `ammoBox.new`, `rockets.001`):
none is a path and none names a file in the pak, so no shader-derived
allowlist can be built from them. The command copies the images in the md5
directory instead (`skin.png`, `skin_glow.png` and the like), which are the
skins and glow maps the meshes use. It does not depend on TASK268's parser.

## What the pak holds

Read from the player's re-release copy (14,663 entries):

| under `models/<...>/md5/` | files |
| --- | --- |
| `.md5mesh` | 135 |
| `.md5anim` | 135 |
| `.png` | 334 |
| `.tga` | 1 |
| `.md5scale` | 9 (skipped: not on the card's list) |

The brief's 199 meshes and 199 animations count `players/<...>/md5/` too:
64 meshes, 64 animations, 5 `.md5scale` and 4 images live there, which the
card's allowlist (`models/` only) does not copy. Every name under
`models/<...>/md5/` sits directly in its `md5` directory, uses only the
characters `CL_UpscaleNameOk` accepts, and is lower case. The longest name in
the pak is 50 bytes. The two names refused are the top-level `default.cfg`
and `switchdefault.cfg`.

## The local run

A driver that was never committed called `CL_MD5ImportPak` with the real
git check, from the player's copy into a scratch write directory outside
the repository:

| run | copied | unchanged | skipped | refused | failed | time |
| --- | --- | --- | --- | --- | --- | --- |
| first | 605 files, 43,771,293 bytes | 0 | 14,056 | 2 | 0 | 0.10 s |
| second | 0 | 605 files, 43,771,293 bytes | 14,056 | 2 | 0 | 0.02 s |

605 = 135 + 135 + 334 + 1, and 605 + 14,056 + 2 = 14,663. Each of the 605
written files was compared with its entry in the pak: all identical. No
`.tmp` file was left. Nothing from the pak is in the repository.

## Readers and writers touched

Found by grep before the change. Nothing below was modified; the new file
only calls it.

| symbol | defined in | other callers |
| --- | --- | --- |
| `FS_SafeRelativeName` | `src/common/filesystem.c` | `cl_console.c` (`condump`), `cl_main.c` (`record`) |
| `FS_CreatePath` | `src/common/filesystem.c` | `cl_console.c`, `cl_download.c`, `cl_main.c`, `cl_upscale_cmd.c`, `menu/rtpreset.c`, `sv_cmd.c`, `sv_save.c` |
| `CL_UpscaleNameOk`, `CL_UpscaleEntryKind`, `CL_UpscaleDirExists`, `CL_UpscaleWriteFile`, `CL_UpscalePathInGitTree`, `CL_UpscaleDirInGitTree`, `CL_UpscaleAllowed` | `src/client/cl_upscale.c` | `cl_upscale_cmd.c`; the tests `test_cl_upscale.c`, `test_alias_source.c`, `test_cbuf_defer.c` |
| `Cmd_AddCommand` list | `src/client/cl_main.c` `CL_InitLocal` | one line added |
| `CLIENT_OBJS_`, `TEST_OBJS` | `Makefile` | one object added to each |

## The tests

`tests/unit/test_md5import.c`, 13 tests, written first and committed red
against a stub (`yq2test: 13 tests, 12 failed`; the one that passed was the
skip test, since the stub skips everything), then green (`13 tests, 0
failed`). The whole suite: `yq2test: 620 tests, 0 failed`, and the same
under `make ASAN=1 UBSAN=1 test`.

- The allowlist: copied, skipped and refused names, among them `..`, an
  absolute name, `.cfg`, `.pak` (also `.pak.1`), libraries, `.tmp`, a
  backslash, `:`, a space, a non-ASCII byte, an empty or dot-led component,
  a non-`md5` model, `players/`, a deeper directory, and a 56-byte field
  with no NUL, beside the longest name that fits.
- The checks: a short file, a bad ident, bad and oversized directory
  lengths, a directory over the header or past the end (also at 2^31 - 1),
  an entry past the end, overflowing (`0x7fffffff + 0x7fffffff`), negative,
  over the directory at either end or over the header, empty entries
  accepted, and an unterminated name printed cut at its field.
- Runs on paks the test writes below its scratch directory: five entries
  copied with their bytes, an empty one included, and the six skipped and
  seven refused kinds absent, with no temporary file left; a second run
  unchanged (same inode); a changed file of the same size and a shorter one
  replaced; a link left as a link with its target untouched, and a
  directory at a name left; the git check refusing every write; each
  malformed pak copying nothing, with its reason; a directory, a missing
  path and a FIFO refused as the pak; the pak read-only and unchanged, and
  none of its names reachable through the search path; the command's usage,
  its demo refusal and its one-line failure.

## Still open

- `players/<...>/md5/` (64 meshes, 64 animations, 4 images) is not copied:
  the card's allowlist is `models/` only. Part 3 decides whether player
  models need it; widening the prefix is a one-line change to
  `CL_MD5ImportClassify` and its tests.
- The nine `.md5scale` files under `models/` are skipped; if part 3 needs
  them, they join the extension list.
