# FIX8: the server no longer registers `sv_downloadserver` or advertises `dlserver=`

Property: the out-of-band accept reply of a connecting peer is exactly `client_connect`, whatever a config or rcon holds.

## Cause

After the client stopped acting on `dlserver=` (TASK3), `src/server/sv_main.c` still registered `sv_downloadserver` (flags 0, so settable from a config or rcon) and `SVC_DirectConnect` in `src/server/sv_conless.c` still interpolated it into `client_connect dlserver=%s` for every connecting peer. Its documentation had left with the deleted HTTP section of `doc/060_multiplayer.md`.

## Change

- `sv_main.c`: the global and its `Cvar_Get` are gone.
- `server.h`: the extern is gone.
- `sv_conless.c`: the `if (sv_downloadserver->string[0])` branch is gone; `Netchan_OutOfBandPrint(NS_SERVER, adr, "client_connect")` is called unconditionally.
- `client.h`: `size_t downloadposition` is gone from `client_static_t`. `git grep downloadposition` showed no reader and no writer; the struct is client-internal (no module API carries it).

The protocol change is the one asked for: a server no longer advertises `dlserver=`. The rest of the handshake is untouched.

## Reply format trace, non-dlserver case

Before, with `sv_downloadserver` empty, the call was `Netchan_OutOfBandPrint(NS_SERVER, adr, "client_connect")`. After, it is the same call with the same format string and no arguments, so the bytes are the same: four `0xff` bytes, then `client_connect` and its terminator.

The unit test checks this over the real code path, not by reading: `sv_connect_reply_has_no_dlserver` drives `SVC_DirectConnect` through the loopback (the seam: a fake game module whose `ClientConnect` accepts and whose `ClientUserinfoChanged` does nothing; the real connect code runs) and compares the single reply, escaped, to `\xff\xff\xff\xffclient_connect`. Its first check, the unset case, passes on the red head and on the green head: byte-identical.

## Test lines

- Red (head `b488eb3e`, the test with the old global registered and set): `FAIL sv_connect_reply_has_no_dlserver (tests/unit/test_server.c:680): check failed: pin.data && strcmp(pin.data, "  reply: \\xff\\xff\\xff\\xffclient_connect\n") == 0`. Only the second check failed, the first (unset) passed.
- Green (the fix): `yq2test: 649 tests, 0 failed`. The test now sets a leftover cvar of that name through `Cvar_Set`, which makes a plain cvar nothing reads, and the reply is still bare.

## Baselines

- `tests/baselines/undocumented-cvars.txt`: the `sv_downloadserver` line is dropped. That file lists cvars `src` creates that are not documented; the cvar is no longer created, so a stale line would pre-approve a future cvar of that name.
- `tests/baselines/upstream-names.txt`: unchanged. It records the names upstream's source holds at the base commit, and `--verify-upstream` diffs it against that commit; upstream still has the cvar.

## Docs and pins

`git grep -n 'downloadserver\|dlserver' -- src doc` returns nothing, and `doc/040_cvarlist.md` never held the name. No pin under `tests/pins/unit/` covers the connect reply, so none changed.
