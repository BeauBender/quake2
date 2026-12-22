# FIX1: a truncated download header drops, save names are an allowlist

Two weaknesses next to the TASK1 fixes: `CL_ParseDownload`
(`src/client/cl_download.c`) honoured a "file not found" that was really a
truncated message, and `SV_Savegame_f` / `SV_Loadgame_f`
(`src/server/sv_save.c`) checked the save name against a denylist.

## Trace before the fix

### A `svc_download` truncated after the opcode

`CL_ParseServerMessage` (`src/client/cl_parse.c`) checks
`net_message.readcount > net_message.cursize` at the top of its loop, reads
the opcode with `MSG_ReadByte` and calls `CL_ParseDownload` for
`svc_download`. With 0 bytes left after the opcode (`readcount == cursize`):

1. `size = MSG_ReadShort(&net_message)`: `readcount + 2 > cursize`, so it
   returns -1 and still adds 2 to `readcount` (`src/common/movemsg.c`).
2. `percent = MSG_ReadByte(&net_message)`: returns -1, adds 1.
   `readcount` is now `cursize + 3`.
3. `size == -1` is taken as "the server does not have this file": it prints
   `Server does not have this file.`, closes `cls.download` if a resume was
   open, then either sets the static `second_try` or, if it was already set,
   advances `precache_check`, sets `dont_restart_texture_stage` and clears
   `second_try`.
4. `CL_RequestNextDownload()`: when `cls.state == ca_connected` it walks the
   precache list from the (possibly advanced) `precache_check` and may queue a
   new `download` string command in `cls.netchan.message`.
5. Back in the parse loop, the top-of-loop test sees `readcount > cursize` and
   drops with `CL_ParseServerMessage: Bad server message`, after the state
   above was already changed.

With 1 byte left (`readcount == cursize - 1`) the short read fails the same
way (`readcount + 2 > cursize`), `readcount` ends at `cursize + 2`, and steps
3 to 5 are identical. A header with the short but no percent byte (2 bytes
left, the short being -1) also ends past the end and took the same path.

### `save ""`, `save .`, `load ""`, `load .`

`Cmd_TokenizeString` keeps `""` as an empty argument, so `Cmd_Argc() == 2`
with `Cmd_Argv(1)` equal to `""`.

- `save ""` (in a single-player game, alive): the name passed the denylist
  (`..`, `/`, `\`), so it printed `Saving game...`, wrote the level and
  server files into `save/current`, then `SV_CopySaveGame("current", "")`.
  `SV_WipeSavegame("")` removed `save//server.ssv`, `save//game.ssv` and every
  `*.sav` and `*.sv2` in `save/` itself, and the copy wrote them there:
  the save directory itself was used as a slot.
- `save .`: the same, through `save/./`, which is `save/`.
- `load ""`: printed `Loading game...` first, passed the denylist, opened
  `save//server.ssv`; if a `save ""` had left one there, it copied `save/`
  into `save/current` and loaded it, otherwise `No such savegame`.
- `load .`: the same, through `save/./`.

The load path also printed `Loading game...` before `Bad savedir.`, while the
save path printed its rejection before `Saving game...`.

## The change

- `CL_ParseDownload` tests `net_message.readcount > net_message.cursize`
  after reading the size and the percent, before it looks at the -1
  sentinel, and drops with `Com_Error(ERR_DROP, ...)` as the parse loop's own
  check does. `precache_check`, `second_try` and `cls.download` are untouched
  and no new request is made.
- `SV_SaveNameValid` (`src/server/sv_save.c`, declared in
  `src/server/header/server.h`) is the allowlist: non-empty, only
  `[A-Za-z0-9_-]`, shorter than `MAX_QPATH`. `SV_Savegame_f` and
  `SV_Loadgame_f` both use it and print `Bad savedir.` on a refusal; load now
  prints it before `Loading game...`, the order save uses.

## Proof

Red, `make test TEST_ARGS="download_truncated_header savename_allowlist
loadgame_refuses_before_loading loadgame_savedir download_chunk_size"` with
the tests committed and `SV_SaveNameValid` still holding the denylist:

```
FAIL download_truncated_header (tests/unit/test_download.c:451): expected Com_Error(ERR_DROP) from CL_ParseDownload()
FAIL download_truncated_header (tests/unit/test_download.c:455): a 2-byte header was taken as "not found":
FAIL download_truncated_header (tests/unit/test_download.c:459): precache_check == 7: got 8, want 7
not ok download_truncated_header
FAIL loadgame_refuses_before_loading (tests/unit/test_download.c:765): console lacks "Bad savedir."; it was:
Loading game...
FAIL loadgame_refuses_before_loading (tests/unit/test_download.c:770): load "" went past the name check:
not ok loadgame_refuses_before_loading
FAIL savename_allowlist (tests/unit/test_download.c:730): save name "" accepted
FAIL savename_allowlist (tests/unit/test_download.c:730): save name "." accepted
FAIL savename_allowlist (tests/unit/test_download.c:730): save name "a b" accepted
FAIL savename_allowlist (tests/unit/test_download.c:730): save name "a.b" accepted
FAIL savename_allowlist (tests/unit/test_download.c:745): check failed: !SV_SaveNameValid(longname)
not ok savename_allowlist
yq2test: 5 tests, 3 failed
```

Green, the same command after the fix: `yq2test: 5 tests, 0 failed`; the
whole suite, `make test`: `yq2test: 651 tests, 0 failed`.
