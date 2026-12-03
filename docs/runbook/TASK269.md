# The re-release's MD5 models, imported from the player's own pak (TASK269)
<!-- index: `import_md5 <pak>` copies the MD5 meshes, animations and their images under `models/<...>/md5/` from the player's re-release pak into the write directory, read-only and never mounted, header and directory bounded before any write, names allowlisted, each file renamed into place; 605 files and 43,771,293 bytes from the player's copy, unchanged on a second run -->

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
  overlapping the directory. Then no two non-empty entries may share a byte:
  a copy of their ranges is sorted by offset and each is compared with the
  next (review round 1). The values are 31-bit and compared in 64 bits
  as `len > size - pos`, which cannot overflow. Any failure copies nothing
  and prints one line, `import_md5: <pak>: <why>, nothing written`.
- `CL_MD5ImportClassify` sorts each 56-byte name field into copy, skip or
  refuse. Refused: no NUL in the field, `FS_SafeRelativeName` fails, or the
  last extension (a trailing `.<digits>` run ignored, case ignored, as
  `CL_DownloadFilter` reads it) is `.dll`, `.dylib`, `.lib`, `.so`, `.a`,
  `.cfg`, `.pak` or `.tmp`. Copied: begins with `models/`, the file's own
  directory is `md5`, the name ends in `.md5mesh`, `.md5anim`, `.png`,
  `.tga`, `.pcx` or `.jpg`, and it passes `CL_UpscaleNameOk` (plain
  characters, no empty or dot-led component); that shape failing
  `CL_UpscaleNameOk` is refused. Everything else is skipped. A terminated
  name is at most 55 bytes, so it always fits `MAX_QPATH` (a static assert).
- Each copied entry: a run reads no more bytes to copy than the pak holds
  (a second bound beside the overlap check); the path `FS_Gamedir()/<name>`
  must fit `MAX_OSPATH`; the entry (at most 64 MiB) is read into memory; the
  git work-tree check (`CL_UpscaleDirGit`, cached) of the deepest directory
  of the path that is already there must say outside, before any directory
  is made; a local `mkdir` loop makes the rest, failing the entry (not
  the engine) when something else is in the way (review round 2); then
  `lstat`: nothing there,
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
| `FS_CreatePath` | `src/common/filesystem.c` | `cl_console.c`, `cl_download.c`, `cl_main.c`, `cl_upscale_cmd.c`, `menu/rtpreset.c`, `sv_cmd.c`, `sv_save.c` (no longer called here after review round 2) |
| `CL_UpscaleNameOk`, `CL_UpscaleEntryKind`, `CL_UpscaleDirExists`, `CL_UpscaleWriteFile`, `CL_UpscaleParentDir`, `CL_UpscaleCachedInGitTree`, `CL_UpscaleDirGit`, `CL_UpscaleDirInGitTree`, `CL_UpscaleAllowed` | `src/client/cl_upscale.c` | `cl_upscale_cmd.c`; the tests `test_cl_upscale.c`, `test_alias_source.c`, `test_cbuf_defer.c` |
| `Cmd_AddCommand` list | `src/client/cl_main.c` `CL_InitLocal` | one line added |
| `CLIENT_OBJS_`, `TEST_OBJS` | `Makefile` | one object added to each |

## The tests

`tests/unit/test_md5import.c`, 13 tests in the first round (17 after
review round 1 and 23 after review round 2, below), written first and committed red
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

## Review round 1

The security and correctness passes found two Importants each; all four are
fixed, with a test first.

- **Entries that share bytes** (security I1). A pak could point many
  entries at one region: 65,536 entries over one 64 MiB region ask for
  about 4 TiB of writes from a 68 MB pak. `CL_MD5ImportCheck` now refuses
  any two non-empty entries that overlap, before anything is written, and
  the copy loop bounds a run's reads by the pak's size. Tests: the same
  region twice, one entry inside another that is not its neighbour in the
  directory, one byte over the next, all refused; adjacent entries in either
  order and empty entries anywhere accepted; and a run on a pak whose png
  shares the mesh's bytes copies nothing. The budget cannot be reached while
  the overlap check stands (non-overlapping entries hold at most the pak's
  size); with that check disabled, a scratch case (not committed) of ten
  entries over one 200-byte region of an 852-byte pak copied 4 files, 800
  bytes, refused 6, and with the budget deleted as well, 10 files, 2,000
  bytes.
- **The command's other refusals** (correctness I1). A line run through the
  real `Cbuf_AddServerText` and `Cbuf_Execute` is refused, the player's own
  line in the same state is not, and so is an active connection to a
  non-local address. Red against the gate reduced to `cl.attractloop` (both
  legs) and against `0` passed for `connected` (the remote leg).
- **The size cap and the path length** (correctness I2). A sparse pak
  (`ftruncate`, no data written) holds one allowlisted entry of
  `MD5IMPORT_MAX_FILE + 1` bytes: refused 1, copied 0. A write directory
  padded so that it, the `/` and the name make exactly `MAX_OSPATH` bytes is
  refused; one byte shorter passes that check and fails (the system takes no
  path that long). Each red with its guard deleted: copied 1 (67,108,865
  bytes) for the cap, and refused 0, failed 1 for the length.
- **The docs** (security N3, correctness N2). The 63-byte name limit could
  never fire (the field is 56 bytes); it is now a static assert that the
  field fits `MAX_QPATH`, and `doc/050_commands.md` names the refusal that
  does happen (a name filling its field with no NUL), the refusal of a
  server's text and the overlap check.
- **Directories made before the git check** (security N2, correctness N4).
  Chosen: the code moved, not the doc. The check runs on the deepest
  directory of the path that is already there, before `FS_CreatePath`; the
  directories made below it are new and hold no `.git`, so "writes nothing
  inside a git work tree" now holds for directories too. The tests' git
  callback asserts it is asked about an existing directory, and the git
  refusal leaves no `models/` behind (both red on the old order).

The local run, repeated into the same scratch write directory with these
changes: `copied 0 files (0 bytes), unchanged 605 (43771293 bytes), skipped
14056, refused 2, failed 0` in 0.13 s. The real pak has no entries that share
bytes. The suite: `yq2test: 624 tests, 0 failed`, and the same under
`make ASAN=1 UBSAN=1 test`.

## Review round 2

The correctness pass found one Important: something other than a
directory where the command makes one quit the engine. `FS_CreatePath`
calls `Sys_Mkdir`, which ends in `Com_Error(ERR_FATAL)` when a `mkdir`
fails. Three inputs reached it: a regular file at a directory name (a
server's download can leave one, such as `models/monsters/tank/md5`: a
`/` and no extension), a directory component that is a link to nothing,
and a directory that cannot be written. The fix is a local, non-fatal
directory maker in `cl_md5import.c`; the command no longer calls
`FS_CreatePath`.

- `CL_MD5ImportGitAbove` does not climb past a name that `lstat` finds
  while `stat` does not (a link to nothing), and answers no when the
  deepest thing there is not a directory. Either fails the entry.
- `CL_MD5ImportMakeDirs` makes each missing component below that
  directory with `mkdir(..., 0755)`, after the git check as before.
  `EEXIST` counts only when `lstat` shows a real directory, not a link
  or a file; any other failure fails the entry, with nothing written, and
  the run goes on.
- `Sys_Mkdir`, `FS_CreatePath` and `upscale_textures` are unchanged.
  This command uses its own directory maker until a shared non-fatal
  primitive replaces both (a separate card; `upscale_textures` has the
  same fatal path).

Tests, each ending with `CL_MD5ImportPak` returning 1 and the entry
counted failed:

| test | head before the fix | after |
| --- | --- | --- |
| a regular file at the entry's `md5` directory | dies: `Couldn't create dir .../models/monsters/m/md5` | green |
| a link to nothing at `models/monsters` | dies: `Couldn't create dir .../models/monsters` | green |
| `models` not writable (mode 0555) | dies: `Couldn't create dir .../models/monsters` | green |
| the control: a regular file at `models/monsters` | green; dies with `FS_CreatePath` before the git check (round 1's order) | green |
| a later entry below an earlier copied file (`.../md5/x.png/md5/y.png`) | green; dies with round 1's order | green |

The production git callback (correctness N2) is now reached by a test.
A real pak runs through `CL_MD5Import_f` into the suite's write
directory, with a `.git` directory made below it at the deepest existing
directory of the entry's path: refused 1, nothing written. The work tree
starts below the write directory, because a write directory inside one
is refused before the pak is read. The check only looks for a `.git`
entry, so a hand-made directory stands for `git init`. With the callback
reverted to `CL_UpscalePathInGitTree` (the parent of that directory), the
test is red: `copied 1 files (4 bytes)`.

The local run, repeated into the same scratch write directory: `copied 0
files (0 bytes), unchanged 605 (43771293 bytes), skipped 14056, refused 2,
failed 0` in 0.12 s. The suite: `yq2test: 630 tests, 0 failed`, and the
same under `make ASAN=1 UBSAN=1 test`.

## Limits

- A symbolic link at a directory component below the write directory is
  followed, as with `upscale_textures`: only the final name is checked with
  `lstat`. The git check works on the real path, so a link into a work tree
  is still refused. Neither a pak nor a download can make a link, so only a
  local user who can already write to the write directory can plant one.
- On a case-folding volume, two entries whose names differ only in case
  write the same file, so every run reports both copied and neither reaches
  unchanged. The player's pak has no such pair.
- The pak is opened with `O_NONBLOCK` and without `O_NOCTTY`, so a device
  path is opened before `fstat` refuses it. On Apple platforms opening a tty
  does not make it the controlling terminal.

## Still open

- `players/<...>/md5/` (64 meshes, 64 animations, 4 images) is not copied:
  the card's allowlist is `models/` only. Part 3 decides whether player
  models need it; widening the prefix is a one-line change to
  `CL_MD5ImportClassify` and its tests.
- The nine `.md5scale` files under `models/` are skipped; if part 3 needs
  them, they join the extension list.
