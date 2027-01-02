#!/bin/bash
# Invariant (FIX582): the fields of a struct that the host hands to a Metal
# shader by its bytes are the same on both sides: their names, types, order
# and places. check-metal-struct-copies.sh compares the sizes; two fields of
# one size that change places on one side pass it, and the shader then reads
# the one for the other.
#
# tests/metal-struct-fields.py reads every directory of src/ that holds a
# shader, with no list of names:
#
# 1. Each struct that a shader reads through a "constant" or "device" pointer
#    or reference is a struct the host fills, whoever binds it: by set...Bytes,
#    a shared buffer or the frame's ring. Its partner is the host's struct of
#    its name (X with X_t or X, rm_ or rmb_), or that of its "pair" row in
#    tests/metal-struct-fields.txt. One with no partner is refused, and the
#    line says what to do. So is a [[buffer(n)]] argument of a form that the
#    reader does not know.
# 2. Both are laid out as their compiler lays them out, and each number of
#    each field is compared: name, type, byte. float4 is float[4], a field
#    called pad may be a hole on the other side, and an array that the shader
#    has as one field a number has a "split" row with their order.
# 3. What the host fills as plain numbers has no second struct. It has a
#    "numbers" row, which holds the shader's fields and says who fills them.
# 4. The other way round: a host struct that a back end (.m) names where it
#    gives bytes to the GPU has a partner too, or a "host" row.
# 5. A row that matches nothing is refused.
#
# It does not see a host that puts its numbers in a wrong order into a plain
# array, or the wrong struct bound at an index.
#
# Its mutants run on a scratch copy and must each be refused. Needs python3
# (docs/DEPENDENCIES.md); no GPU, no compiler and no game data.
set -eu
cd "$(dirname "$0")/.."

MDIR=src/client/refresh/metal
ROWS=tests/metal-struct-fields.txt

tmp=$(mktemp -d "${TMPDIR:-/tmp}/metalfields.XXXXXX")
_ok=0
trap '_rc=$?; rm -rf "${tmp:?}"; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT

fail=0

# verdict ROOT: the reader's lines; "= <compared> <listed>" is the last one of a whole run
verdict()
{
	/usr/bin/python3 -I tests/metal-struct-fields.py "$1" "$1/$ROWS" 2>&1 || echo "the reader ended with $?"
}

out=$(verdict .)
counts=$(printf '%s\n' "$out" | sed -n 's/^= \([0-9]* [0-9]*\)$/\1/p')
if [ "$out" != "= $counts" ] || [ -z "$counts" ]; then
	echo "check-metal-struct-fields: a struct that the host hands to a shader is not the same on both sides:"
	printf '%s\n' "$out" | grep -v '^= '
	echo "(the page of FIX582 says what a new struct needs)"
	fail=1
fi

s="${tmp:?}/tree"
mkdir -p "${s:?}/$MDIR" "${s:?}/tests"
cp -R "$MDIR/." "${s:?}/$MDIR"
cp "$ROWS" "${s:?}/$ROWS"

# changed FILE SED PLACES: FILE of the scratch copy with PLACES of it changed; the old one is kept
changed()
{
	cp "${s:?}/$1" "${tmp:?}/kept"
	sed -e "$2" "${tmp:?}/kept" > "${s:?}/$1"
	[ "$(diff "${tmp:?}/kept" "${s:?}/$1" | grep -c '^[0-9]')" = "$3" ] || { echo "check-metal-struct-fields: $name does not change exactly $3 place(s) of $1"; fail=1; }
}

# mutant NAME FILE WANT SED [PLACES]: must be refused with WANT
mutant()
{
	name="mutant $1"
	changed "$2" "$4" "${5:-1}"
	got=$(verdict "$s")
	case "$got" in
		*"$3"*) echo "$name: refused ($3)" ;;
		*) echo "check-metal-struct-fields: $name was not refused ($3): $got"; fail=1 ;;
	esac
	cp "${tmp:?}/kept" "${s:?}/$2"
}

D=$MDIR/header/rm_detail.h
mutant order-shader $MDIR/rm_gbuf.metal "rm_detail_t differ: the shader has int lit at byte 24 where the host has int pack at byte 24" \
	'/^struct rm_detail$/,/^}/{
s/int pack;/int TMP;/
s/int lit;/int pack;/
s/int TMP;/int lit;/
}' 2
mutant order-host $D "the shader has int pack at byte 24 where the host has int lit at byte 24" '/int on; /,/int lit; /{
s/int pack;/int TMP;/
s/int lit;/int pack;/
s/int TMP;/int lit;/
}'
mutant name $MDIR/header/rm_rtao.h "rm_rtao_view_t differ: the shader has float range at byte 100 where the host has float reach at byte 100" \
	's/^	float range; /	float reach; /'
mutant type $MDIR/rm_gbuf.metal "the shader has uint nrivets at byte 68 where the host has int nrivets at byte 68" 's/^	int nrivets;/	uint nrivets;/'
mutant array-size $D "the shader has float x 64 rivets at byte 72 where the host has float x 66 rivets at byte 72" \
	's/^\(#define RM_DETAIL_RIVETS\) .*/\1 33/'
mutant field-more $MDIR/header/rm_rtdir.h "the host has float x 4 more at byte 48 and the shader has no such field" 's/^	float end\[4\]; /	float end[4], more[4]; /'
mutant size $MDIR/rm_rtao.metal "the shader's is 144 bytes and the host's 128" '/^struct rm_rtao_view$/,/^}/s/uint pad\[1\];/uint pad[2];/'
mutant split-order $MDIR/rm_gbuf.metal "the shader has float worn_spread at byte 328 where the host has float worn_mid at byte 328" \
	's/float worn_mid, worn_spread,/float worn_spread, worn_mid,/'
mutant no-name $MDIR/rmb_gbuf.m "soft_u differ: the shader has float a at byte 0 where the host has float b at byte 0" \
	's/^static struct { float a, b, range, pad; } soft_u;/static struct { float b, a, range, pad; } soft_u;/'
mutant numbers $MDIR/rm_rtshadow.metal 'struct rm_rts_mapn: its fields are "uint nsurf; uint ntris; uint nverts; uint pad", and the host, which fills them as plain numbers, goes by' \
	'/^struct rm_rts_mapn$/,/^}/{
s/uint ntris;/uint TMP;/
s/uint nsurf;/uint ntris;/
s/uint TMP;/uint nsurf;/
}' 2

# a struct that is new: no partner, then partners that differ, then partners that agree
mutant new-shader $MDIR/rm_rtao.metal "struct rm_new_view: a shader reads it from a buffer and no host struct is its partner: name the host's struct rm_new_view_t" \
	'$a\
struct rm_new_view { float a; float b; };\
static float rm_new(constant rm_new_view &v) { return v.a; }
'
mutant new-host $MDIR/rmb_rtao.m "rm_new_view_t goes to the GPU by its bytes and no shader's struct is its partner" '$a\
typedef struct { float a, b; } rm_new_view_t;\
static void rm_new(id<MTLComputeCommandEncoder> ce) { rm_new_view_t v = { 0 }; [ce setBytes:\&v length:sizeof(v) atIndex:0]; }
'
cp "${s:?}/$MDIR/rm_rtao.metal" "${tmp:?}/rtao"
cat >> "${s:?}/$MDIR/rm_rtao.metal" <<'NEW'
struct rm_new_view { float a; float b; };
static float rm_new(constant rm_new_view &v) { return v.a; }
NEW
mutant new-differ $MDIR/header/rm_rtao.h "rm_new_view_t differ: the shader has float a at byte 0 where the host has float b at byte 0" '$a\
typedef struct { float b, a; } rm_new_view_t;
'
name="case new-agree"
changed $MDIR/header/rm_rtao.h '$a\
typedef struct { float a, b; } rm_new_view_t;
' 1
got=$(verdict "$s")
if [ "$fail" = 0 ] && [ "$got" != "= $((${counts% *} + 1)) ${counts#* }" ]; then
	echo "check-metal-struct-fields: a new struct that is the same on both sides was not accepted: $got"
	fail=1
else
	echo "$name: accepted"
fi
cp "${tmp:?}/kept" "${s:?}/$MDIR/header/rm_rtao.h"
cp "${tmp:?}/rtao" "${s:?}/$MDIR/rm_rtao.metal"

mutant argument $MDIR/rm_rtao.metal 'the buffer argument "MY_VIEW" is of no form this check reads' '$a\
kernel void rm_new_k(MY_VIEW [[buffer(0)]]) { }
'
mutant row-stale $ROWS 'the row "host rm_gone_t" matches nothing' '$a\
host rm_gone_t it was there once
'

if [ "$fail" -ne 0 ]; then
	exit 1
fi

echo "check-metal-struct-fields: ok (${counts% *} structs compared, ${counts#* } filled as plain numbers)"
_ok=1
