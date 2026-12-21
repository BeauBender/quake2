# FIX38: the client's address check distinguishes the IPv6 zone

`netadr_t` already carries the zone (`scope_id`, `src/common/header/common.h`); both backends fill it from
`sin6_scope_id` in `SockadrToNetadr` and `NET_StringToSockaddr` reads it back. `NET_CompareAdr` and
`NET_CompareBaseAdr` compared the 16 address bytes (and the port) and not the zone, so `CL_ReadPackets` accepted a
packet from the same link-local address on another interface. No struct, protocol or savegame change: `netadr_t`
is in no module API header (`game.h`, `ref.h`).

## The rule

`NET_SameZone` (a static helper in `src/backends/unix/network.c` and `src/backends/windows/network.c`): two zones
match when either is 0 ("no zone given") or both are equal. `NET_CompareAdr` and `NET_CompareBaseAdr` require it
for `NA_IP6`. IPv4, loopback, IPX and global IPv6 (zone 0 on both sides) are compared exactly as before.

Why 0 is a wildcard: the client keeps the address it asked for (`cl_connect_adr`, which becomes
`cls.netchan.remote_address`), parsed from what the player typed. `fe80::1` typed without `%iface` has zone 0, while
every reply carries the zone of the interface it arrived on. A strict compare would drop the server's packets for a
connect that works today. The wildcard keeps it working and still separates two different non-zero zones, which
is the case the card names.

## Callers

- `CL_ReadPackets` (`NET_CompareAdr`, sequenced packets from the server): the fix.
- `CL_IsConnectReplyFrom` (`NET_CompareAdr`): already had its own zone check with the same 0-wildcard rule; it is
  now redundant and left as is.
- `NET_IsLocalAddress` (`NET_CompareAdr` against `net_local_adr`): the local address is IPv4 or loopback, no change.
- Server, `NET_CompareBaseAdr`: `sv_main.c` (packet from a client), `sv_conless.c` (challenge and connect lookups,
  by `net_from` against addresses that were themselves taken from `net_from`, so zones are equal or both 0): a
  client on the same link-local address on another interface is now a different client, which is the same reasoning.
  The base compare takes the same rule so the server and client agree.

## The warning

`CL_CheckForResend` prints, on the first attempt of a connect only (`cls.connect_time == -99999`, as set by
`CL_Connect_f`), `WARNING: <server> is an IPv6 link-local address without a zone; add the interface, as in
fe80::1%en0` when the resolved address is fe80::/10 with zone 0. It warns and does not refuse: the system may still
pick a link (a single-interface host), and the connect path worked before. No cvar or command was added.

## Tests (`tests/unit/test_cl_network.c`)

`net_compare_ipv6_zone`, `net_compare_unchanged` and `cl_connect_warns_link_local_without_zone`. The unit
build links `src/backends/unix/network.c`, so the real functions run. Red on main (sources reverted, tests kept):

```
FAIL cl_connect_warns_link_local_without_zone (tests/unit/test_cl_network.c:240): console lacks "link-local address without a zone"
FAIL net_compare_ipv6_zone (tests/unit/test_cl_network.c:189): check failed: !NET_CompareAdr(en0, en1)
yq2test: 651 tests, 2 failed
```

Green with the change: `yq2test: 651 tests, 0 failed`. Rechecked at the head merged with main (2026-12-18):
`yq2test: 865 tests, 0 failed`; with only `src/backends/unix/network.c` reverted, `net_compare_ipv6_zone` fails at
lines 189-191 (`NET_CompareAdr` both ways and `NET_CompareBaseAdr`), `865 tests, 1 failed`. `net_compare_unchanged` passes on both sides.
Windows' `network.c` is not built here (Apple platforms only, record 0008); it carries the identical edit.

## Residual

A sender that forges the source address, zone included, is not stopped; the netchan's sequence checks remain.
