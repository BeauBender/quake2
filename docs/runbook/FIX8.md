# FIX8: the server no longer registers `sv_downloadserver` or advertises `dlserver=`

## Cause

After the client stopped acting on `dlserver=` (TASK3), the server still registered `sv_downloadserver` and sent its value to every connecting peer in `client_connect dlserver=%s`.

## Change

- `sv_main.c`, `server.h`: the cvar is gone.
- `sv_conless.c`: the accept reply is always `client_connect`.
- `client.h`: `downloadposition`, which nothing reads or writes, is gone from `client_static_t`.
- `tests/baselines/undocumented-cvars.txt`: the cvar's line is gone. `upstream-names.txt` keeps it: it lists upstream's names, not this tree's.

## Effect on players and server owners

- Other clients that still download over HTTP no longer get the server's address from this server.
- The engine never wrote the cvar to `config.cfg` by itself (it had no archive flag). It did, and still does, when the player asks for it: `set sv_downloadserver <address> a`.
- A `set sv_downloadserver ...` line, in a config or as `+set` on the command line, makes an ordinary cvar that nothing reads.
- The name without `set` is no longer a cvar once the server has started: `+sv_downloadserver ...`, a later config or rcon gets the answer for an unknown command (the client prints it or forwards it to a server; `q2ded` says nothing). Startup configs run before the server registered it, so nothing changes there.

## Reply format trace

With the cvar empty, the old call was `Netchan_OutOfBandPrint(NS_SERVER, adr, "client_connect")`. That call is now the only one, so the bytes are the same.

`sv_connect_reply_has_no_dlserver` (`tests/unit/test_server.c`) drives the real `SVC_DirectConnect` through the loopback, with a fake game module that accepts, and compares the one reply to `\xff\xff\xff\xffclient_connect`, also with a leftover cvar of that name set. Red at `b488eb3e1`, before the change, on the check with the cvar set; the check with it unset passed there.

## Docs

`git grep -n 'downloadserver\|dlserver' -- src doc` returned nothing at this change; `doc/040_cvarlist.md` never held the
name. Since then `doc/060_multiplayer.md` says that the server reads it no more.
