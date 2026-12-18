# FIX28: network parser hardening (tokenizer cap, explicit bounds, the begin state)

The hardening items H1, H2, H4, H6 and H7 (H3 is declined, below) of the audit record
[`docs/audits/network-parsers.md`](../audits/network-parsers.md), and the
card's two additional download items. None was reachable as an out-of-bounds
access; each was a bound implied by a type or another function. Each item is
its own commit. No network protocol, savegame or module API change.

## Per item

Every item was traced on main at `4833118b` before the change; all eight were
still open.

| Item | Where (on main) | Was | Change | Test | Before the change |
|---|---|---|---|---|---|
| H1 | `src/common/shared/shared.c` `COM_Parse` | a token of `MAX_TOKEN_CHARS` (1024) characters or more came back empty (`len = 0` at `done:`) | the write guards are `len < MAX_TOKEN_CHARS - 1`; the reset is gone: the token is cut to 1023 characters, the cursor still moves past all of it | `com_parse_long_token_truncated` (`tests/unit/test_shared.c`) | `strlen(tok) == MAX_TOKEN_CHARS - 1: got 0, want 1023` (plain, exactly 1024, quoted, unterminated quote) |
| H2 | `cl_entities.c` `CL_AddPacketEntities` (`modelindex`..`modelindex4`), `CL_AddViewWeapon` (`gunindex`); `cl_prediction.c` (two `model_clip` reads) | in range of `cl.model_draw[MAX_MODELS]` / `cl.model_clip[MAX_MODELS]` only because `CL_ParseDelta` and `CL_ParsePlayerstate` read them with `MSG_ReadByte` | `CL_DrawModel` / `CL_ClipModel` (`client.h`) return no model outside `0..MAX_MODELS - 1`; the defender-shell test bounds `modelindex2` before indexing `cl.configstrings` | `cl_model_index_inside_table_drawn`, `cl_model_index_past_table_not_drawn` (`tests/unit/test_cl_entities.c`) | `watched_models_drawn(MAX_MODELS, slot) == 0: got 1, want 0`, once per slot: index 256 read `cl.model_clip[0]` |
| H3 | `cl_parse.c` `CL_ParseStartSoundPacket` | `ent = channel >> 3` of a signed short (up to 4095), only `ent < 0` refused; `S_StartSound` and `S_PickChannel` bounded it later | declined: no change to the bound (see below) | `cl_sound_large_entity_keeps_stream` (`tests/unit/test_cl_parse.c`) pins that entities `MAX_EDICTS - 1`, `MAX_EDICTS` and 4095 with `SND_POS` leave the next message readable | the first version of H3 refused `ent >= MAX_EDICTS`: `Illegible server message` for 1024 and 4095 |
| H4 | `cl_effects.c` `CL_AddMuzzleFlash2` | `flash_number > 210`, a literal | `flash.c` exports `monster_flash_count` (`sizeof` of the table); the client refuses `flash_number >= monster_flash_count - 1`. The table has 212 entries, the last only ends it, so 0..210 are accepted as before | none: `cl_effects.c` and `flash.c` are not linked into the runner | trace: the bound equals the old literal for the current table |
| H6 | `sv_conless.c` `SVC_Info` | the wrong-version `Com_sprintf` passed `sizeof(string)` after `hostname->string`, for a format with one conversion | the extra argument dropped | none: no observable difference (the reply text is the same) | trace |
| H7 | `sv_user.c` `SV_Begin_f` | only the spawn count checked; a spawned client could send `begin` again and run `ge->ClientBegin` a second time | refuses a client not in `cs_connected` ("Begin not valid -- already spawned"), before the spawn-count test, as `SV_New_f`, `SV_Configstrings_f` and `SV_Baselines_f` do | `tests/unit/test_sv_begin.c`: `sv_begin_once_from_connected`, `sv_begin_while_spawned_refused`, `sv_begin_while_not_connected_refused`, `sv_begin_again_after_map_change` | `begins == 1: got 2, want 1` (spawned) and `begins == 0: got 1, want 0` (zombie slot) |
| Download percentage | `sv_user.c` `SV_NextDownload_f` | `downloadcount * 100` in `int`: undefined from about 21,474,837 bytes on | the product is a `long long` | `sv_download_percent_of_large_file` (`tests/unit/test_sv_download.c`, a generated 22,000,000-byte file) | `MSG_ReadByte(m) == 100: got 161, want 100` |
| Download resume offset | `sv_user.c` `SV_BeginDownload_f` | `(int)strtol(...)` narrowed before the sign test: 4294967296 became 0, -4294967295 became 1, both accepted | the parsed `long` is tested against `0..INT_MAX` and refused like a negative offset, then narrowed | `sv_download_offset_outside_int_refused` (`tests/unit/test_sv_download.c`) | `m->cursize == 4: got 1028, want 4` for 2^32, 2^32 + 1 and 1 - 2^32 |

H3 is declined. The first version refused `ent >= MAX_EDICTS` at the read. The
correctness review caught that this engine's own server sends sound entity
numbers up to 4095 (`sv_send.c` `SND_MAX_ENTNUM 4096`) when `maxentities` is
raised, that upstream commit `474b2d8d2` removed exactly that client check on
purpose, and that the sinks (`S_StartSound`, `S_PickChannel`) bound the number by
`cl_numentities`, not by `MAX_EDICTS`. The refusal also returned before the
`SND_POS` bytes were read, so the rest of the message was parsed out of step and
the client dropped with "Illegible server message". The code is as on main
(`ent < 0` only); the test pins that the stream stays readable. The same early
return on `ent < 0` is older than this card and belongs to FIX283.

## H1: the callers of COM_Parse

A token of 1023 characters was already possible before the change, so no
caller meets a longer token than before; what changes is that an over-long
token arrives as its first 1023 characters instead of as the empty string.

- `src/game/g_spawn.c` `ED_ParseEdict` (key and value) and `SpawnEntities`
  (the opening brace). The key is copied into `keyname[256]` with
  `Q_strlcpy`, so a cut key is still no field name ("is not a field"), as the
  empty key was. A cut value is stored as a value of that length was. A cut
  token starting with `}` or `{` now reads as the brace, as any shorter token
  starting with it always did; one starting with anything else still ends in
  the same `gi.error`. Entity strings come from the map and `stuff/mapfixes/`,
  not from the network; stock maps have no token near 1024 characters.
- `src/common/cmdparser.c` `Cmd_MacroExpandString` (the cvar name after `$`)
  and `Cmd_TokenizeString` (every argument, on the client and on the server
  for client commands). A cut cvar name names no cvar, as the empty one did
  (both expand to the empty string), unless a cvar was created under the same
  cut name, which now matches consistently. A cut argument is copied into its
  own `Z_Malloc` of its length. On the server, an over-long command name now
  reaches `ge->ClientCommand` as the cut name instead of the empty one: the
  game's unknown-command path (`Cmd_Say_f` with `arg0`) appends with
  `Q_strlcat` into `text[2048]` and cuts at 150 characters, as for the empty
  name. A cut `userinfo` in `connect` is copied with `Q_strlcpy` into
  `MAX_INFO_STRING`, as a long one always was, and FIX30 forces the `ip` key.
  A cut download name passes the same denylist in `SV_BeginDownload_f` and,
  on the client, `CL_DownloadFilter`.
- `src/client/cl_screen.c` `SCR_ExecuteLayoutString` (every layout token):
  numbers are read with `strtol` from a token that could already be 1023
  characters; strings are drawn by the functions FIX13 bounded (D4); an over-long word token that used to be
  skipped as empty is now reported with `Com_DPrintf("Unknown token")`.
- `src/client/menu/menu.c` (`maps.lst`): a cut short name is longer than
  `shortname[64]` and skipped (`continue`) instead of ending the list
  (`break`); a cut description is drawn to 63 characters. The file is local
  game data.

No caller relied on the empty token as a refusal. The only callers that stop
on an empty token (`menu.c`'s `maps.lst` loop and the layout's empty-line
skip) treat it as the end or a blank, not as the refusal of an over-long
input; neither guards a bound. Savegames do not go through `COM_Parse`
(`src/game/savegame/savegame.c` reads binary fields), and demos replay the
server's messages, which use the same callers as live play.

## H7: how a client reaches begin

`SVC_DirectConnect` sets the new client to `cs_connected`; the client sends
`new` (`SV_New_f`, refused unless connected), then `configstrings` and
`baselines` (both refused unless connected); the server stuffs
`precache <spawncount>` and the client answers `begin <spawncount>`
(`CL_RequestNextDownload` in `cl_download.c`, once, after its downloads).
`SV_Begin_f` moves the client to `cs_spawned`. On a map change or a savegame
load `SV_SpawnServer` (`sv_init.c`) puts every client above `cs_connected`
back to `cs_connected` and the clients reconnect, so each begins once per
level. A client's own `reconnect` (`CL_Reconnect_f`) sends `new` only while
it is still connecting (`ca_connected`); from a game it connects anew, through
`SVC_DirectConnect` to `cs_connected`. A begin with an old spawn count from
a connected client still gets `SV_New_f` as before. The demo server and the
cinematic states keep the client in `cs_connected` until its begin, as
before.

## Checks

`make test` (658 tests, 0 failed), `make test ASAN=1 UBSAN=1` with the new and
touched tests (`com_parse`, `cl_sound_large_entity_keeps_stream`, `cl_model_index`,
`cl_entities`, `sv_download`, `sv_begin`: 20 tests, 0 failed), `make server
game`, `make client`, `tests/check-runbook-index.sh`,
`tests/check-doc-links.sh`. Stock play, demo playback and savegame load
against game data: see the next section.

## Stock play, demos and savegames

The acceptance line "Stock play, demo playback and savegame load are unchanged" was
first only traced. It is now run against real game data, `main` against the branch
(`77252cf3`).

Method. `make server game client ref_soft` in a `git archive` of `origin/main` and in
the branch worktree; each `release/` copied to its own scratch directory (so `-portable`
writes the config, the `save/` directory and the log next to the copy, never into
`<datadir>` or the repository). `<datadir>` is the licensed game data, read-only, passed
with `+set basedir <datadir>`; no game file was copied. Every run is bounded with
`perl -e 'alarm N; exec @ARGV'`, its console log captured, then compared after removing
the ANSI colours, the timing numbers and the scratch path.

```sh
cd <scratch>/release
./q2ded -portable +set basedir <datadir> +map base1           # 8 s; same for +map q2dm1
./quake2 -portable +set basedir <datadir> +set vid_renderer soft \
         +set timedemo 1 +demomap demo1.dm2                   # and demo2.dm2
./quake2 -portable +set basedir <datadir> +set vid_renderer soft +exec fix28.cfg
```

`fix28.cfg` (in the scratch `baseq2/`) is `map base1`, 400 `wait`, `save fix28test`,
100 `wait`, `load fix28test`, 400 `wait`, `quit`.

| Run | main | branch |
| --- | --- | --- |
| `q2ded +map base1`, 8 s | loads, runs until stopped, no error | identical log |
| `q2ded +map q2dm1`, 8 s | loads, runs until stopped, no error | identical log |
| `demo1.dm2` timedemo | 689 frames, plays `base2` to the end | 689 frames, identical log |
| `demo2.dm2` timedemo | 618 frames, plays to the end | 618 frames, identical log |
| `map base1`, `save`, `load` | saves, "Server restarted", reconnects, `Outer Base`, `DONE`, clean quit | identical log, clean quit |

After the normalization the logs are line for line equal on both trees (the only
difference is the scratch directory name). Neither shows an error, a refused `begin` or
an "already spawned" line. Both print `NET_Socket: bind: Address already in use` on the
dedicated server (a second socket bind, present on `main` too) and
`SDL_OpenAudio() failed: No default audio device available` on the client (no audio
device on the host); neither is new. After the demos the client sits at the console until
the bound stops it, on both trees.

Result: stock maps, both stock demos and a save and load behave the same on the branch as
on `main`.

## Re-run at the merged head (2026-12-18)

`origin/main` (`3a6d03bf6`) merged into the branch with no conflict (merge `f96e18778`).

- `make server game client` builds. `make test` at the merged head: `yq2test: 872 tests, 0 failed`.
- Red proof, each item's source change reverted alone, its test failing, then restored (tree clean):
  H1 `strlen(tok) == MAX_TOKEN_CHARS - 1: got 0, want 1023`; H2 (the `cl_entities.c` sinks)
  `watched_models_drawn(MAX_MODELS, slot) == 0: got 1, want 0`; H3 declined (see above); H7 `begins == 1: got 2, want 1`;
  download offset `m->cursize == 4: got 1028, want 4`; download percentage `MSG_ReadByte(m) == 100: got 161, want 100`.
  (H2's `client.h` hunk no longer reverses cleanly on main; the `cl_entities.c` part alone was reverted.)
- Stock play, demos, save and load: the recipe of the section above, `origin/main` against the merged head, same
  game data. Logs equal after normalization for `q2ded +map base1`, `+map q2dm1`, `demo1.dm2` (689 frames),
  `demo2.dm2` (618 frames) and the `save`/`load` run; no error, no "already spawned" line.
