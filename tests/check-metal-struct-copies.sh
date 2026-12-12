#!/bin/bash
# Invariant (TASK288): a Metal shader does not keep a hand copy of a
# parameter struct that a header it includes already defines, and the
# structs the host and the shaders share have their size asserted on both
# sides with the same value.
#
# 1. Copies. For each .metal file under src/, the headers it reaches through
#    its quoted #includes (followed through included .metal files too) are
#    read for their structs. A struct the .metal file itself defines is
#    refused when a reached header defines a struct with the same field names
#    in the same order (types ignored, so int for uint or uint32_t passes no
#    copy; a comma declaration counts each name), which is how a renamed copy
#    looks, if it has at least three fields (two, "x; y;" say, are too common
#    to mean a copy); when a reached header defines its name or <name>_t; or when any
#    header under src/client/refresh/metal/header/ or common/ declares
#    <name>_t with a "typedef <T> <name>_t;", so a copy of an aliased struct
#    is refused whatever its fields. "struct alignas(N) name" and
#    "struct __attribute__((...)) name" are read as "struct name". A find or
#    grep that fails while the includes are read is a failure, not an empty
#    include list.
# 2. Assertions. Each row of ASSERTS below names a file under
#    src/client/refresh/metal/ and the start of an assertion (white space
#    left out) that must be there, outside a comment and outside "#if 0";
#    the rows of one key must all say the
#    same value after "==", so the C and the Metal side agree.
#
# Its mutants run on a scratch copy of src/client/refresh/metal/ and must
# each be refused. Needs no GPU, no compiler and no game data.
set -eu
cd "$(dirname "$0")/.."

MDIR=src/client/refresh/metal

# key file assertion-start: the rows of one key hold one value after "=="
ASSERTS='
rtt-size common/mtl_rtt_math.h static_assert(sizeof(mtl_rtt_view_t)
rtt-size common/mtl_rtt_math.h _Static_assert(sizeof(mtl_rtt_view_t)
dir-size rm_rtdir.metal static_assert(sizeof(rm_rtdir_view)
dir-size rmb_rtdir.m _Static_assert(sizeof(rm_rtdir_view_t)
dir-inv rmb_rtdir.m _Static_assert(offsetof(rm_rtdir_view_t,inv)
dir-inv rm_rtptemporal.metal static_assert(__builtin_offsetof(rm_rtp_dirview,inv)
dir-vp rmb_rtdir.m _Static_assert(offsetof(rm_rtdir_view_t,vp)
dir-vp rm_rtptemporal.metal static_assert(__builtin_offsetof(rm_rtp_dirview,vp)
dir-eye rmb_rtdir.m _Static_assert(offsetof(rm_rtdir_view_t,eye)
dir-eye rm_rtptemporal.metal static_assert(__builtin_offsetof(rm_rtp_dirview,eye)
'

tmp=$(mktemp -d "${TMPDIR:-/tmp}/metalstructs.XXXXXX")
trap 'rm -rf "${tmp:?}"' EXIT

# uncomment FILE: FILE with its /* */ and // comments blanked, one output line an input line
uncomment()
{
	awk '
	{
		line = $0; out = ""
		while (length(line) > 0) {
			if (inc) {
				i = index(line, "*/")
				if (i == 0) { line = ""; break }
				line = substr(line, i + 2); inc = 0; continue
			}
			i = index(line, "/*"); j = index(line, "//")
			if (j > 0 && (i == 0 || j < i)) { out = out substr(line, 1, j - 1); break }
			if (i == 0) { out = out line; break }
			out = out substr(line, 1, i - 1) " "; line = substr(line, i + 2); inc = 1
		}
		print out
	}' "$1"
}

# structs FILE: "line<TAB>name<TAB>field names" for each struct FILE defines, under its tag and each typedef name
structs()
{
	uncomment "$1" | awk '
	function emit(   o, c, tag, body, tail, n, f, k, fl, t, names, nd, d, e)
	{
		o = index(buf, "{")
		c = length(buf); while (c > 0 && substr(buf, c, 1) != "}") c--
		tag = substr(buf, 1, o - 1)
		sub(/^[ \t]*(typedef[ \t]+)?struct[ \t]*/, "", tag); tag = noattr(tag); gsub(/[ \t]/, "", tag)
		body = substr(buf, o + 1, c - o - 1)
		tail = substr(buf, c + 1); sub(/;.*/, "", tail)
		gsub(/[ \t]+/, " ", body)
		gsub(/\[\[[^]]*\]\]/, " ", body); gsub(/\[[^]]*\]/, " ", body)
		n = split(body, f, ";"); fl = ""
		for (k = 1; k <= n; k++) {
			nd = split(f[k], d, ",")
			for (e = 1; e <= nd; e++) {
				t = d[e]; sub(/[:=].*/, "", t)
				if (!match(t, /[A-Za-z_][A-Za-z0-9_]*[ \t]*$/)) continue
				t = substr(t, RSTART, RLENGTH); sub(/[ \t]+$/, "", t)
				fl = fl t ";"
			}
		}
		if (tag != "") print start "\t" tag "\t" fl
		gsub(/[*,]/, " ", tail)
		n = split(tail, names, " ")
		for (k = 1; k <= n; k++) if (names[k] != "") print start "\t" names[k] "\t" fl
	}
	# alignas(N) and __attribute__((...)) left out, so "struct alignas(16) name {" reads as "struct name {"
	function noattr(s)
	{
		gsub(/alignas[ \t]*\([^()]*\)/, " ", s)
		gsub(/__attribute__[ \t]*\(\(([^()]|\([^()]*\))*\)\)/, " ", s)
		return s
	}
	{ s = noattr($0) }
	!cap && s ~ /^[ \t]*(typedef[ \t]+)?struct([ \t]+[A-Za-z_][A-Za-z0-9_]*)?[ \t]*(\{.*)?$/ {
		cap = 1; buf = ""; start = NR; depth = 0; seen = 0
	}
	cap {
		buf = buf " " s
		l = s; op = gsub(/\{/, "{", l); cl = gsub(/\}/, "}", l)
		if (op > 0) seen = 1
		depth += op - cl
		if (!seen && (s ~ /[;(]/)) { cap = 0; next }
		if (seen && depth == 0) {
			rest = buf; while (match(rest, /\}/)) rest = substr(rest, RSTART + 1)
			if (rest ~ /;/) { emit(); cap = 0 }
		}
	}'
}

# reach ROOT: "metal<TAB>header" for each .metal file under ROOT/src and each
# header its quoted #includes reach, followed through included files; paths
# are relative to ROOT, an #include resolved against its file's directory
reach()
{
	# fail closed: a find or grep error, or no file at all, returns 1; grep
	# finding no #include (its exit 1) is not an error
	(cd "$1" && find src \( -name '*.metal' -o -name '*.h' \) > "${tmp:?}/found") || return 1
	sort "${tmp:?}/found" > "${tmp:?}/files" || return 1
	[ -s "${tmp:?}/files" ] || return 1
	(cd "$1" && xargs sh -c 'grep -H "^[[:space:]]*#[[:space:]]*include[[:space:]]*\"" "$@"; [ $? -le 1 ]' sh \
		< "${tmp:?}/files" > "${tmp:?}/incs") || return 1
	awk '
	function norm(p,   n, a, o, k, top)
	{
		n = split(p, a, "/"); top = 0
		for (k = 1; k <= n; k++) {
			if (a[k] == "" || a[k] == ".") continue
			if (a[k] == ".." && top > 0) { top--; continue }
			o[++top] = a[k]
		}
		p = ""
		for (k = 1; k <= top; k++) p = p (k > 1 ? "/" : "") o[k]
		return p
	}
	NR == FNR { known[$0] = 1; if ($0 ~ /\.metal$/) metal[++nm] = $0; next }
	{
		f = substr($0, 1, index($0, ":") - 1)
		i = $0; sub(/^[^"]*"/, "", i); sub(/".*/, "", i)
		d = f; sub(/\/[^\/]*$/, "", d)
		p = norm(d "/" i)
		if (p in known) { ne[f]++; edge[f, ne[f]] = p }
	}
	END {
		for (k = 1; k <= nm; k++) {
			m = metal[k]; split("", seen); q[1] = m; nq = 1; seen[m] = 1
			for (j = 1; j <= nq; j++) {
				f = q[j]
				for (e = 1; e <= ne[f]; e++) {
					g = edge[f, e]
					if (!(g in seen)) { seen[g] = 1; q[++nq] = g; if (g ~ /\.h$/) print m "\t" g }
				}
			}
		}
	}' "${tmp:?}/files" "${tmp:?}/incs"
}

# live FILE: FILE without comments and without what "#if 0" leaves out, up to its #else, #elif or #endif
live()
{
	uncomment "$1" | awk '
	/^[ \t]*#[ \t]*if/ { d++; if (!off && ($0 ~ /^[ \t]*#[ \t]*if[ \t]+0[ \t]*$/)) { off = d; next } }
	/^[ \t]*#[ \t]*(else|elif)/ { if (off == d) { off = 0; next } }
	/^[ \t]*#[ \t]*endif/ { if (off == d) off = 0; d-- }
	!off { print }'
}

# copies ROOT: one line per hand copy in ROOT's shaders, none when there is none
copies()
{
	if ! reach "$1" > "${tmp:?}/reach"; then
		echo "$1/src: cannot list the shaders and headers or read their #includes"
		return 0
	fi
	# "file<TAB>alias" for each "typedef <T> <alias>_t;" in the renderer's headers
	for h in "$1/$MDIR"/header/*.h "$1/$MDIR"/common/*.h; do
		[ -f "$h" ] || continue
		uncomment "$h" | awk -v h="${h#"$1"/}" '
		/^[ \t]*typedef[ \t][^;{}()]*[ \t*][A-Za-z_][A-Za-z0-9_]*_t[ \t]*;/ {
			a = $0; sub(/[ \t]*;.*/, "", a); sub(/.*[ \t*]/, "", a); print h "\t" a
		}'
	done > "${tmp:?}/aliases"
	: > "${tmp:?}/hdefs"
	cut -f 2 "${tmp:?}/reach" | sort -u | while IFS= read -r h; do
		structs "$1/$h" | awk -v h="$h" '{ print h "\t" $0 }'
	done > "${tmp:?}/hdefs"
	(cd "$1" && find src -name '*.metal' | sort) | while IFS= read -r m; do
		structs "$1/$m" | awk -v m="$m" '{ print m "\t" $0 }'
	done > "${tmp:?}/own"
	awk -F '\t' '
	FILENAME ~ /reach$/ { r[$1, $2] = 1; nh[$1]++; hl[$1, nh[$1]] = $2; next }
	FILENAME ~ /aliases$/ { if (!($2 in al)) al[$2] = $1; next }
	FILENAME ~ /hdefs$/ { nd[$1]++; dn[$1, nd[$1]] = $3; db[$1, nd[$1]] = $4; next }
	{
		m = $1; why = ""; f = $4; nf = gsub(/;/, "", f)
		for (k = 1; k <= nh[m] && why == ""; k++) {
			h = hl[m, k]
			for (j = 1; j <= nd[h] && why == ""; j++) {
				if (nf >= 3 && db[h, j] == $4) why = " has the fields of " h "'"'"'s " dn[h, j]
				else if (dn[h, j] == $3 || dn[h, j] == ($3 "_t")) why = ": " h " defines " dn[h, j]
			}
		}
		if (why == "" && (($3 "_t") in al)) why = ": " al[$3 "_t"] " aliases " $3 "_t"
		else if (why == "" && ($3 in al)) why = ": " al[$3] " aliases " $3
		if (why != "") print m ":" $2 ": struct " $3 why
	}' "${tmp:?}/reach" "${tmp:?}/aliases" "${tmp:?}/hdefs" "${tmp:?}/own"
}

# asserts ROOT: one line per missing assertion or disagreeing key
asserts()
{
	printf '%s\n' "$ASSERTS" | awk 'NF == 3' | while read -r key file pre; do
		f="$1/$MDIR/$file"
		v=$( (live "$f" 2>/dev/null || true) | tr -d ' \t' | awk -v p="$pre" '
			index($0, p) == 1 { s = substr($0, length(p) + 1); if (sub(/^==/, "", s) && match(s, /^[0-9]+/)) { print substr(s, 1, RLENGTH); exit } }')
		if [ -z "$v" ]; then
			echo "$MDIR/$file: no $pre == N assertion ($key)"
		else
			echo "= $key $v $file"
		fi
	done | awk '
	/^= / { if (($2 in val) && val[$2] != $3) print "'"$MDIR"'/" $4 ": " $2 " is " $3 ", " where[$2] " says " val[$2]; else if (!($2 in val)) { val[$2] = $3; where[$2] = $4 } next }
	{ print }'
}

verdict()
{
	copies "$1"
	asserts "$1"
}

fail=0
out=$(verdict .)
if [ -n "$out" ]; then
	echo "check-metal-struct-copies: a shader copies a header's struct, or a shared struct's assertions are missing or disagree:"
	printf '%s\n' "$out"
	echo "Use the header's type in the shader (mtl_rtt_view_t, say); keep each ASSERTS row's assertion, with one value per key."
	fail=1
fi

# the mutants, each on a fresh scratch copy of the renderer's directory
mutant()
{
	name=$1 file=$2 want=$3 expr=$4
	r="${tmp:?}/m-$name"
	mkdir -p "${r:?}/$(dirname "$MDIR")"
	cp -R "$MDIR" "${r:?}/$MDIR"
	sed -e "$expr" "${r:?}/$MDIR/$file" > "${r:?}/edit"
	mv "${r:?}/edit" "${r:?}/$MDIR/$file"
	got=$(verdict "$r")
	case "$out" in
		*"$want"*) echo "check-metal-struct-copies: mutant $name proves nothing: the tree's own verdict says $want"; fail=1 ;;
	esac
	case "$got" in
		*"$want"*) echo "mutant $name: refused ($want)" ;;
		*) echo "check-metal-struct-copies: mutant $name was not refused: $want"; fail=1 ;;
	esac
	rm -rf "${r:?}"
}

# a change that must be accepted: the verdict stays the tree's own
accepted()
{
	r="${tmp:?}/a-$1"
	mkdir -p "${r:?}/$(dirname "$MDIR")"
	cp -R "$MDIR" "${r:?}/$MDIR"
	sed -e "$3" "${r:?}/$MDIR/$2" > "${r:?}/edit"
	if cmp -s "${r:?}/edit" "${r:?}/$MDIR/$2"; then echo "check-metal-struct-copies: case $1 changes nothing"; fail=1; fi
	mv "${r:?}/edit" "${r:?}/$MDIR/$2"
	got=$(verdict "$r")
	if [ "$got" = "$out" ]; then
		echo "case $1: accepted"
	else
		echo "check-metal-struct-copies: case $1 was refused: $got"
		fail=1
	fi
	rm -rf "${r:?}"
}

copy='$a\
struct rm_rtt_view\
{\
	float alpha;\
	float move;\
	uint reset;\
	uint seq;\
};
'
renamed='$a\
struct rm_rtx_view\
{\
	float alpha;\
	float move;\
	uint reset;\
	uint seq;\
};
'
taken='$a\
struct mtl_rtt_view\
{\
	float a;\
};
'
reordered='$a\
struct rm_rtt_view\
{\
	float move;\
	float alpha;\
	uint reset;\
	uint seq;\
};
'
aligned='$a\
struct alignas(16) rm_rta_view {\
	float alpha;\
	float move;\
	uint reset;\
	uint seq;\
};
'
inttypes='$a\
struct rm_rti_view\
{\
	float alpha, move;\
	int reset;\
	uint32_t seq;\
};
'
mutant copy-readded rm_rtao.metal "struct rm_rtt_view has the fields of $MDIR/common/mtl_rtt_math.h's mtl_rtt_view_t" "$copy"
mutant name-taken rm_rtptemporal.metal "struct mtl_rtt_view: $MDIR/common/mtl_rtt_math.h defines mtl_rtt_view_t" "$taken"
mutant copy-renamed rm_rtsun.metal "struct rm_rtx_view has the fields of" "$renamed"
mutant assert-removed common/mtl_rtt_math.h "no _Static_assert(sizeof(mtl_rtt_view_t) == N assertion" '/_Static_assert(sizeof(mtl_rtt_view_t)/d'
mutant assert-disagrees rm_rtdir.metal "dir-size is 192, rm_rtdir.metal says 208" 's/static_assert(sizeof(rm_rtdir_view) == 192/static_assert(sizeof(rm_rtdir_view) == 208/'
mutant copy-reordered rm_rtao.metal "struct rm_rtt_view: $MDIR/header/rm_rttemporal.h aliases rm_rtt_view_t" "$reordered"
mutant copy-alignas rm_rtshadow.metal "struct rm_rta_view has the fields of $MDIR/common/mtl_rtt_math.h's mtl_rtt_view_t" "$aligned"
mutant copy-int-types rm_rtsun.metal "struct rm_rti_view has the fields of $MDIR/common/mtl_rtt_math.h's mtl_rtt_view_t" "$inttypes"

# two fields that happen to match a header's struct (mtl_mv_t's x and y) are no copy
accepted two-fields rm_rtao.metal '$a\
struct rm_pix { int x; int y; };
'
# an assertion that no compiler reads is no assertion
n=0
for dead in "if 0" "if 0 /* off */"; do
	n=$((n + 1))
	mutant "assert-dead-$n" common/mtl_rtt_math.h "no _Static_assert(sizeof(mtl_rtt_view_t) == N assertion" \
		'/_Static_assert(sizeof(mtl_rtt_view_t)/{
i\
#'"$dead"'
a\
#endif
}'
done
accepted assert-else common/mtl_rtt_math.h '/_Static_assert(sizeof(mtl_rtt_view_t)/{
i\
#if 0\
#else
a\
#endif
}'

# a header the include scan cannot read is a failure, not an empty include list
r="${tmp:?}/m-unreadable"
mkdir -p "${r:?}/$(dirname "$MDIR")"
cp -R "$MDIR" "${r:?}/$MDIR"
chmod 000 "${r:?}/$MDIR/common/mtl_rtt_math.h"
want="$r/src: cannot list the shaders and headers or read their #includes"
if [ -r "${r:?}/$MDIR/common/mtl_rtt_math.h" ]; then
	echo "mutant reach-unreadable: skipped (a mode-000 file is still readable here)"
else
	got=$(verdict "$r" 2>/dev/null)
	case "$got" in
		*"$want"*) echo "mutant reach-unreadable: refused (cannot read their #includes)" ;;
		*) echo "check-metal-struct-copies: mutant reach-unreadable was not refused: $want"; fail=1 ;;
	esac
fi
chmod 644 "${r:?}/$MDIR/common/mtl_rtt_math.h"
rm -rf "${r:?}"

if [ "$fail" -ne 0 ]; then
	exit 1
fi

echo "check-metal-struct-copies: ok"
