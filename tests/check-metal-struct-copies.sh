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
# 3. Pairs (TASK328). A struct X that a .metal file or a header it reaches
#    defines is paired with each struct named X, X_t, or either with rmb_ for
#    rm_ in the headers, .c and .m files under every directory of src/ that
#    holds a shader (ref_metal's today; the scratch copies have a second one). Each needs a literal
#    sizeof assertion beside it, in the shader's file, and one for the host's
#    in any of those files, with one value; EXCEPT names the pairs that are
#    left out. A pair whose names differ otherwise has a row in ASSERTS. A
#    directory with a shader and no pair is refused, so a new one whose host
#    code is elsewhere is not passed over; so is a paired host struct whose
#    name a second file defines, and white space in a path under src/.
# 4. Includes (TASK328). A quoted #include that resolves to no shader or
#    header under src/ is refused in a .metal file and in what it reaches,
#    but not under "#ifndef __METAL_VERSION__", "#if 0" or the #else of
#    "#ifdef __METAL_VERSION__", which no shader compiles.
#
# Its mutants run on a scratch copy of the two shader directories and must
# each be refused. Needs no GPU, no compiler and no game data.
set -eu
cd "$(dirname "$0")/.."

MDIR=src/client/refresh/metal
SECOND=src/second

# key file assertion-start: the rows of one key hold one value after "=="
ASSERTS='
rtt-size common/mtl_rtt_math.h static_assert(sizeof(mtl_rtt_view_t)
rtt-size common/mtl_rtt_math.h _Static_assert(sizeof(mtl_rtt_view_t)
vert2d-size rm_shaders.metal static_assert(sizeof(rm_vertex2d)
vert2d-size rmb_encode.m _Static_assert(sizeof(rmb_vert2d_t)
mv-size rm_gbuf.metal static_assert(sizeof(rm_uniforms_mv)
mv-size rmb_gbuf.m _Static_assert(sizeof(rm_gb_uniforms_t)
resolve-size rm_gbuf.metal static_assert(sizeof(rm_uniforms_resolve)
resolve-size rm_rtshadow.metal static_assert(sizeof(rm_uniforms_resolve)
resolve-size rmb_gbuf.m _Static_assert(sizeof(rm_gb_resolve_t)
light-size rm_rtwater.metal static_assert(sizeof(rm_rtw_light)
light-size rmb_rtshadow.m _Static_assert(sizeof(rm_rts_light_t)
lm-prefix rm_shaders.metal static_assert(sizeof(rm_uniforms_lm)
lm-prefix rmb_encode.m _Static_assert(offsetof(rmb_uniforms_lm_t,flat)
dir-inv rmb_rtdir.m _Static_assert(offsetof(rm_rtdir_view_t,inv)
dir-inv rm_rtptemporal.metal static_assert(__builtin_offsetof(rm_rtp_dirview,inv)
dir-vp rmb_rtdir.m _Static_assert(offsetof(rm_rtdir_view_t,vp)
dir-vp rm_rtptemporal.metal static_assert(__builtin_offsetof(rm_rtp_dirview,vp)
dir-eye rmb_rtdir.m _Static_assert(offsetof(rm_rtdir_view_t,eye)
dir-eye rm_rtptemporal.metal static_assert(__builtin_offsetof(rm_rtp_dirview,eye)
'

# shader-file struct reason: the pairs whose two sizes differ on purpose
EXCEPT='
rm_shaders.metal rm_uniforms_lm it stops before flat, which rm_gbuf.metal alone reads (lm-prefix above)
'

tmp=$(mktemp -d "${TMPDIR:-/tmp}/metalstructs.XXXXXX")
_ok=0
trap '_rc=$?; rm -rf "${tmp:?}"; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT

# uncomment FILE...: each FILE after a line "#@ FILE", with its /* */ and // comments blanked, one output line an input line
uncomment()
{
	awk '
	FNR == 1 { print "#@ " FILENAME; inc = 0 }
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
	}' "$@"
}

# structs FILE...: "file<TAB>line<TAB>name<TAB>field names" for each struct a FILE defines, under its tag and each typedef name
structs()
{
	uncomment "$@" | awk '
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
		if (tag != "") print file "\t" start "\t" tag "\t" fl
		gsub(/[*,]/, " ", tail)
		n = split(tail, names, " ")
		for (k = 1; k <= n; k++) if (names[k] != "") print file "\t" start "\t" names[k] "\t" fl
	}
	# alignas(N) and __attribute__((...)) left out, so "struct alignas(16) name {" reads as "struct name {"
	function noattr(s)
	{
		gsub(/alignas[ \t]*\([^()]*\)/, " ", s)
		gsub(/__attribute__[ \t]*\(\(([^()]|\([^()]*\))*\)\)/, " ", s)
		return s
	}
	/^#@ / { file = substr($0, 4); base = NR; cap = 0; next }
	{ s = noattr($0) }
	!cap && s ~ /^[ \t]*(typedef[ \t]+)?struct([ \t]+[A-Za-z_][A-Za-z0-9_]*)?[ \t]*(\{.*)?$/ {
		cap = 1; buf = ""; start = NR - base; depth = 0; seen = 0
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
# are relative to ROOT, an #include resolved against its file's directory;
# "!<TAB>file<TAB>include" for one that does not resolve
reach()
{
	# fail closed: a find or awk error, or no file at all, returns 1
	(cd "$1" && find src \( -name '*.metal' -o -name '*.h' \) > "${tmp:?}/found") || return 1
	sort "${tmp:?}/found" > "${tmp:?}/files" || return 1
	[ -s "${tmp:?}/files" ] || return 1
	# the includes a shader compiles: off is the depth of the #if that leaves the line out
	(cd "$1" && xargs awk '
	FNR == 1 { d = 0; off = 0 }
	!/^[ \t]*#/ { next }
	{ s = $0; gsub(/[ \t]/, "", s); sub(/\/[\/*].*/, "", s) }
	s ~ /^#if/ { d++; neg[d] = (s == "#ifdef__METAL_VERSION__"); if (!off && (s == "#if0" || s == "#ifndef__METAL_VERSION__")) off = d; next }
	s ~ /^#el/ { if (off == d) off = 0; else if (!off && neg[d]) off = d; next }
	s ~ /^#endif/ { if (off == d) off = 0; d--; next }
	!off && s ~ /^#include"/ { print FILENAME ":" $0 }' \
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
		if (p in known) { ne[f]++; edge[f, ne[f]] = p } else lost[f] = lost[f] "!\t" f "\t" i "\n"
	}
	END {
		for (k = 1; k <= nm; k++) {
			m = metal[k]; split("", seen); q[1] = m; nq = 1; seen[m] = 1
			for (j = 1; j <= nq; j++) {
				f = q[j]; printf "%s", lost[f]; lost[f] = ""
				for (e = 1; e <= ne[f]; e++) {
					g = edge[f, e]
					if (!(g in seen)) { seen[g] = 1; q[++nq] = g; if (g ~ /\.h$/) print m "\t" g }
				}
			}
		}
	}' "${tmp:?}/files" "${tmp:?}/incs"
}

# live FILE...: uncomment's lines without what "#if 0" leaves out, up to its #else, #elif or #endif
live()
{
	uncomment "$@" | awk '
	/^#@ / { d = 0; off = 0; print; next }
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
	awk -F '\t' '$1 == "!" { print $2 ": #include \"" $3 "\" does not resolve, and a shader compiles it" }' "${tmp:?}/reach"
	# "file<TAB>alias" for each "typedef <T> <alias>_t;" in the renderer's headers
	for h in "$1/$MDIR"/header/*.h "$1/$MDIR"/common/*.h; do
		[ -f "$h" ] || continue
		uncomment "$h" | awk -v h="${h#"$1"/}" '
		/^[ \t]*typedef[ \t][^;{}()]*[ \t*][A-Za-z_][A-Za-z0-9_]*_t[ \t]*;/ {
			a = $0; sub(/[ \t]*;.*/, "", a); sub(/.*[ \t*]/, "", a); print h "\t" a
		}'
	done > "${tmp:?}/aliases"
	: > "${tmp:?}/hdefs"
	awk -F '\t' '$1 != "!" { print $2 }' "${tmp:?}/reach" | sort -u > "${tmp:?}/reached"
	(cd "$1" && structs $(cat "${tmp:?}/reached") /dev/null) > "${tmp:?}/hdefs"
	(cd "$1" && structs $(find src -name '*.metal' | sort) /dev/null) > "${tmp:?}/own"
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

# pairs ROOT: one line per pair with an assertion missing or the two sizes
# apart; $tmp/paired then holds the pairs. Reads what copies left in $tmp.
pairs()
{
	: > "${tmp:?}/paired"
	dirs=$(cd "$1" && find src -name '*.metal' | sed 's|/[^/]*$||' | sort -u)
	[ -n "$dirs" ] || { echo "$1/src: no shader found"; return 0; }
	(cd "$1" && find $dirs -name '*.[chm]' | sort -u) > "${tmp:?}/hostfiles"
	(cd "$1" && cat $(cat "${tmp:?}/hostfiles") /dev/null) > /dev/null 2>&1 || echo "$1: cannot read the host's files beside the shaders"
	(cd "$1" && structs $(cat "${tmp:?}/hostfiles") /dev/null) > "${tmp:?}/host"
	(cd "$1" && live $(cat "${tmp:?}/hostfiles") $(find src -name '*.metal' | sort) /dev/null) | tr -d ' \t' | awk '
			/^#@/ { f = substr($0, 3) }
			match($0, /^(_S|s)tatic_assert\(sizeof\([A-Za-z0-9_]+\)==[0-9]+[,)]/) {
				s = substr($0, 1, RLENGTH - 1); n = s; sub(/.*==/, "", n)
				sub(/^[^(]*\(sizeof\(/, "", s); sub(/\).*/, "", s); print f "\t" s "\t" n
			}' > "${tmp:?}/sizes"
	printf '%s\n' "$EXCEPT" | awk -v d="$MDIR/" 'NF > 2 { print d $1 "\t" $2 }' > "${tmp:?}/except"
	awk -F '\t' -v paired="${tmp:?}/paired" '
	FILENAME ~ /except$/ { ex[$1, $2] = 1; exn[++nx] = $1 "\t" $2; next }
	FILENAME ~ /sizes$/ { at[$1, $2] = $3; if ($1 !~ /\.metal$/ && !($2 in any)) { any[$2] = $3; in_[$2] = $1 } next }
	FILENAME ~ /host$/ { nh[$3]++; hf[$3, nh[$3]] = $1; next }
	{
		b = $3; sub(/^rm_/, "rmb_", b); split($3 " " $3 "_t " b " " b "_t", c, " ")
		for (k = 1; k <= (b == $3 ? 2 : 4); k++) for (j = 1; j <= nh[c[k]]; j++) {
			if (hf[c[k], j] == $1 && c[k] == $3) continue
			if (($1, $3) in ex) { used[$1 "\t" $3] = 1; continue }
			print $1 "\t" $3 "\t" hf[c[k], j] "\t" c[k] > paired
			if (hf[c[k], j] != hf[c[k], 1]) print hf[c[k], j] ": " c[k] " is " $1 "'"'"'s " $3 ", and " hf[c[k], 1] " defines " c[k] " too"
			if (!(($1, $3) in at)) print $1 ": struct " $3 " is " hf[c[k], j] "'"'"'s " c[k] ", with no static_assert(sizeof(" $3 ") == N) beside it"
			if (!(c[k] in any)) print hf[c[k], j] ": " c[k] " is " $1 "'"'"'s " $3 ", with no _Static_assert(sizeof(" c[k] ") == N) on the host'"'"'s side"
			if ((($1, $3) in at) && (c[k] in any) && at[$1, $3] != any[c[k]])
				print $1 ": " $3 " is " at[$1, $3] " bytes, " in_[c[k]] " says " c[k] " is " any[c[k]]
		}
	}
	END { for (k = 1; k <= nx; k++) if (!(exn[k] in used)) { split(exn[k], e, "\t"); print e[1] ": " e[2] " is in EXCEPT and has no pair" } }
	' "${tmp:?}/except" "${tmp:?}/sizes" "${tmp:?}/host" "${tmp:?}/own" "${tmp:?}/hdefs"
	for d in $dirs; do
		grep "^$d/" "${tmp:?}/paired" > /dev/null || echo "$1/$d: no struct pair found"
	done
}

verdict()
{
	if [ -n "$(cd "$1" && find src -path '*[[:space:]]*')" ]; then
		echo "$1/src: a path with white space, which this check cannot read"
		return 0
	fi
	copies "$1"
	asserts "$1"
	pairs "$1"
}

# scratch ROOT: a copy of the shader directory under ROOT, and a second
# directory with a shader and its host header, one pair of 16 bytes
scratch()
{
	mkdir -p "${1:?}/$MDIR" "${1:?}/$SECOND"
	cp -R "$MDIR/." "${1:?}/$MDIR"
	printf '%s\n' 'struct two_view' '{' '	float4 a;' '};' 'static_assert(sizeof(two_view) == 16, "");' > "${1:?}/$SECOND/two.metal"
	printf '%s\n' 'typedef struct' '{' '	float a[4];' '} two_view_t;' '_Static_assert(sizeof(two_view_t) == 16, "");' > "${1:?}/$SECOND/two.h"
}

fail=0
: > "${tmp:?}/paired"
out=$(verdict .)
# nothing was read, so there is no verdict to hold the mutants against
case "$out" in
	"./src: a path with white space"*) echo "check-metal-struct-copies: $out"; exit 1 ;;
esac
npairs=$(wc -l < "${tmp:?}/paired" | tr -d ' ')
if [ -n "$out" ]; then
	echo "check-metal-struct-copies: a shader copies a header's struct, or a shared struct's assertions are missing or disagree:"
	printf '%s\n' "$out"
	echo "Use the header's type in the shader (mtl_rtt_view_t, say); keep each ASSERTS row's assertion, with one value per key;"
	echo "assert a shared struct's size on both sides (docs/runbook/TASK328.md)."
	fail=1
fi

# the mutants, each on a fresh scratch copy of the shader directories; each
# changes one place of its file, or as many as its fifth argument says
mutant()
{
	name=$1 file=$2 want=$3 expr=$4
	r="${tmp:?}/m-$name"
	scratch "$r"
	sed -e "$expr" "${r:?}/$MDIR/$file" > "${r:?}/edit"
	if [ "$(diff "${r:?}/$MDIR/$file" "${r:?}/edit" | grep -c '^[0-9]')" != "${5:-1}" ]; then
		echo "check-metal-struct-copies: mutant $name does not change exactly ${5:-1} place of $file"; fail=1
	fi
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
	scratch "$r"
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
mutant assert-disagrees rm_rtdir.metal "rm_rtdir_view is 208 bytes, $MDIR/rmb_rtdir.m says rm_rtdir_view_t is 192" 's/static_assert(sizeof(rm_rtdir_view) == 192/static_assert(sizeof(rm_rtdir_view) == 208/'
mutant row-disagrees rm_rtshadow.metal "rm_rtshadow.metal: resolve-size is 32, rm_gbuf.metal says 16" 's/static_assert(sizeof(rm_uniforms_resolve) == 16/static_assert(sizeof(rm_uniforms_resolve) == 32/'
mutant copy-reordered rm_rtao.metal "struct rm_rtt_view: $MDIR/header/rm_rttemporal.h aliases rm_rtt_view_t" "$reordered"
mutant copy-alignas rm_rtshadow.metal "struct rm_rta_view has the fields of $MDIR/common/mtl_rtt_math.h's mtl_rtt_view_t" "$aligned"
mutant copy-int-types rm_rtsun.metal "struct rm_rti_view has the fields of $MDIR/common/mtl_rtt_math.h's mtl_rtt_view_t" "$inttypes"

# TASK328: the pairs the check finds, and the includes
mutant pair-shader rm_rtao.metal "struct rm_rtao_view is $MDIR/header/rm_rtao.h's rm_rtao_view_t, with no static_assert" '/^static_assert(sizeof(rm_rtao_view)/d'
mutant pair-host rmb_encode.m "rmb_uniforms3d_t is $MDIR/rm_gbuf.metal's rm_uniforms3d, with no _Static_assert" '/^_Static_assert(sizeof(rmb_uniforms3d_t)/d'
mutant pair-in-header common/rm_rts_stages.h "struct rm_rts_lo is $MDIR/rmb_rtshadow.m's rmb_rts_lo_t, with no static_assert" '/^static_assert(sizeof(rm_rts_lo)/d'
mutant pair-new rm_rtao.metal "struct rm_surfrec is $MDIR/header/rmb.h's rm_surfrec_t, with no static_assert" '$a\
struct rm_surfrec { uint4 w[3]; };
'
# the second directory's shader, one float4 larger than the host's block
mutant pair-second ../../../second/two.metal "two_view is 32 bytes, $SECOND/two.h says two_view_t is 16" '/^	float4 a;$/a\
	float4 extra;
s/static_assert(sizeof(two_view) == 16/static_assert(sizeof(two_view) == 32/' 2
mutant host-twice rm_rt.c "rm_rt.c: rm_gb_avx_t is $MDIR/rm_gbuf.metal's rm_gb_avx, and $MDIR/header/rm_gbuf.h defines rm_gb_avx_t too" '$a\
typedef struct { float prev[4]; } rm_gb_avx_t;
'
mutant except-stale rm_shaders.metal "rm_uniforms_lm is in EXCEPT and has no pair" 's/^struct rm_uniforms_lm$/struct rm_uniforms_lx/'
mutant include-broken rm_rtao.metal "rm_rtao.metal: #include \"common/mtl_rtao_mth.h\" does not resolve" 's|^#include "common/mtl_rtao_math.h"|#include "common/mtl_rtao_mth.h"|'
mutant include-reached common/mtl_rtd_math.h "mtl_rtd_math.h: #include \"mtl_rtao_mth.h\" does not resolve" 's|^#include "mtl_rtao_math.h"|#include "mtl_rtao_mth.h"|'
# a tree whose host structs are gone has no pair, which is no pass; nor has a
# third directory whose shader has no host file beside it
r="${tmp:?}/m-none"
mkdir -p "${r:?}/$MDIR"
cp -R "$MDIR"/*.metal "$MDIR/common" "${r:?}/$MDIR/"
mkdir "${r:?}/src/third"
echo 'struct t_view { float4 a; };' > "${r:?}/src/third/t.metal"
got=$(verdict "$r")
for d in "$MDIR" src/third; do
	case "$got" in
		*"$d: no struct pair found"*) echo "mutant pair-none: refused ($d: no struct pair found)" ;;
		*) echo "check-metal-struct-copies: mutant pair-none was not refused: $d: no struct pair found"; fail=1 ;;
	esac
done
got=$(touch "${r:?}/src/third/a b.h"; verdict "$r")
case "$got" in
	*"a path with white space"*) echo "mutant white-space: refused (a path with white space)" ;;
	*) echo "check-metal-struct-copies: mutant white-space was not refused"; fail=1 ;;
esac
rm -rf "${r:?}"
# what a shader does not compile may include what is not there
accepted include-ifndef common/mtl_rtd_math.h '$a\
#ifndef __METAL_VERSION__\
#include "not_there.h"\
#endif
'
accepted include-ifdef-else common/mtl_rtd_math.h '$a\
#ifdef __METAL_VERSION__\
#else\
#include "not_there.h"\
#endif
'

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
}' 2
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
scratch "$r"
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

echo "check-metal-struct-copies: ok ($npairs pairs found by name)"
_ok=1
