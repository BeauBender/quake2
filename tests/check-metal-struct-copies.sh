#!/bin/sh
# Invariant: a Metal shader takes a parameter struct that a header it
# includes already defines from that header, never from a hand copy, and the
# structs that the host binds whole are size-asserted on both sides (TASK288,
# AR-09). Needs no GPU and no Metal compiler.
#
# 1. Copies. For each src/client/refresh/metal/*.metal file, the type names
#    of every header it includes (quoted #include, followed through headers
#    and included .metal files alike; names are taken from the .h files
#    only: "} name;", "struct name", "typedef ... name;") are compared with
#    every struct the .metal file itself defines ("struct name" opening a
#    definition). The comparison is on the stem: the name without a leading
#    rm_, rmb_ or mtl_ and without a trailing _t, so the kernels' old
#    "struct rm_rtt_view" is a copy of common/mtl_rtt_math.h's
#    mtl_rtt_view_t. A match is refused.
# 2. Assertions. Each line of the table below names a file (relative to
#    src/client/refresh/metal) and a text that must appear in it: the size
#    assertion that makes the build fail when a field is added to the
#    struct on one side only. A missing one is refused.
#
# Self-cases run the same rule on a scratch copy of the tree: a copy of
# struct rm_rtt_view re-added to one shader must be refused, and a size
# assertion removed must be refused, so the check cannot pass vacuously.
#
# Usage: tests/check-metal-struct-copies.sh
set -eu
cd "$(dirname "$0")/.."
export LC_ALL=C

tmp=$(mktemp -d)
trap 'rm -rf "${tmp:?}"' EXIT

# file|text: the size assertions that must exist (see 2. above)
asserts='common/mtl_rtt_math.h|_Static_assert(sizeof(mtl_rtt_view_t) ==
common/mtl_rtt_math.h|static_assert(sizeof(mtl_rtt_view_t) ==
header/rm_rtdir.h|_Static_assert(sizeof(rm_rtdir_view_t) ==
header/rm_rtdir.h|_Static_assert(offsetof(rm_rtdir_view_t, vp) ==
header/rm_rtdir.h|_Static_assert(offsetof(rm_rtdir_view_t, eye) ==
rm_rtdir.metal|static_assert(sizeof(rm_rtdir_view) ==
rm_rtptemporal.metal|static_assert(sizeof(rm_rtp_dirview) =='

# the quoted includes of a file, resolved to absolute paths
includes() {
	d=$(cd "$(dirname "$1")" && pwd -P)
	sed -nE 's/^[[:space:]]*#[[:space:]]*include[[:space:]]+"([^"]+)".*/\1/p' "$1" |
	while IFS= read -r inc; do
		p="$d/$inc"
		[ -f "$p" ] || continue
		printf '%s/%s\n' "$(cd "$(dirname "$p")" && pwd -P)" "$(basename "$p")"
	done
}

# the type names a header defines
header_names() {
	sed -nE \
		-e 's/^[[:space:]]*\}[[:space:]]*([A-Za-z_][A-Za-z0-9_]*)[[:space:]]*;.*/\1/p' \
		-e 's/^[[:space:]]*(typedef[[:space:]]+)?struct[[:space:]]+([A-Za-z_][A-Za-z0-9_]*)[[:space:]]*(\{.*)?$/\2/p' \
		-e 's/^[[:space:]]*typedef[[:space:]]+[A-Za-z_][A-Za-z0-9_ ]*[[:space:]]+([A-Za-z_][A-Za-z0-9_]*)[[:space:]]*;.*/\1/p' \
		"$1"
}

# the structs a .metal file defines itself
metal_structs() {
	sed -nE 's/^[[:space:]]*struct[[:space:]]+([A-Za-z_][A-Za-z0-9_]*)[[:space:]]*(\{.*)?$/\1/p' "$1"
}

stem() {
	printf '%s\n' "$1" | sed -E -e 's/^(rmb|rm|mtl)_//' -e 's/_t$//'
}

# scan ROOT: print every refusal for the metal tree at ROOT; 1 when any
scan() {
	root=$1
	bad=0
	for f in "$root"/*.metal; do
		[ -f "$f" ] || continue
		# the include closure, breadth first
		: >"$tmp/seen"
		includes "$f" >"$tmp/queue"
		while [ -s "$tmp/queue" ]; do
			p=$(sed -n 1p "$tmp/queue")
			sed 1d "$tmp/queue" >"$tmp/q2" && mv "$tmp/q2" "$tmp/queue"
			grep -qxF "$p" "$tmp/seen" && continue
			printf '%s\n' "$p" >>"$tmp/seen"
			includes "$p" >>"$tmp/queue"
		done
		: >"$tmp/names"
		while IFS= read -r h; do
			case $h in
			*.h)
				header_names "$h" |
					sed -E -e 'h' -e 's/^(rmb|rm|mtl)_//' -e 's/_t$//' -e 'G' -e 's/\n/ /' |
					sed "s|\$| ${h#"$root"/}|" >>"$tmp/names"
				;;
			esac
		done <"$tmp/seen"
		for s in $(metal_structs "$f"); do
			hit=$(awk -v s="$(stem "$s")" '$1 == s { print $2 " (" $3 ")"; exit }' "$tmp/names")
			if [ -n "$hit" ]; then
				echo "check-metal-struct-copies: ${f#"$root"/}: struct $s copies $hit, which the file includes; use the header's type"
				bad=1
			fi
		done
	done
	printf '%s\n' "$asserts" | while IFS='|' read -r file text; do
		if ! grep -qF "$text" "$root/$file" 2>/dev/null; then
			echo "check-metal-struct-copies: $file: no size assertion \"$text ...\""
			echo x >"$tmp/assert-bad"
		fi
	done
	if [ -f "$tmp/assert-bad" ]; then
		rm -f "$tmp/assert-bad"
		bad=1
	fi
	return $bad
}

fail=0
real=$(cd src/client/refresh/metal && pwd -P)
if ! scan "$real"; then
	fail=1
fi

# self-cases on a scratch copy of the tree
selfcase() {
	name=$1
	rm -rf "${tmp:?}/m"
	cp -R "$real" "${tmp:?}/m"
	m=$(cd "${tmp:?}/m" && pwd -P)
	case $name in
	copy)
		# a copy of the accumulation's view re-added to one shader
		printf '\nstruct rm_rtt_view\n{\n\tfloat alpha;\n\tfloat move;\n\tuint reset;\n\tuint seq;\n};\n' >>"$m/rm_rtsun.metal"
		;;
	assert)
		# the Metal side's size assertion of the accumulation's view removed
		grep -vF 'static_assert(sizeof(mtl_rtt_view_t) ==' "$m/common/mtl_rtt_math.h" >"$tmp/h" || true
		mv "$tmp/h" "$m/common/mtl_rtt_math.h"
		grep -vF '_Static_assert(sizeof(rm_rtdir_view_t) ==' "$m/header/rm_rtdir.h" >"$tmp/h" || true
		mv "$tmp/h" "$m/header/rm_rtdir.h"
		;;
	esac
	if scan "$m" >"$tmp/out"; then
		echo "check-metal-struct-copies: self-case $name: FAIL (the scratch tree was accepted)"
		fail=1
	elif [ "$name" = copy ] && ! grep -q 'rm_rtsun.metal: struct rm_rtt_view copies mtl_rtt_view_t' "$tmp/out"; then
		echo "check-metal-struct-copies: self-case $name: FAIL (refused, but not for the copy)"
		sed 's/^/  /' "$tmp/out"
		fail=1
	elif [ "$name" = assert ] && ! grep -q 'no size assertion' "$tmp/out"; then
		echo "check-metal-struct-copies: self-case $name: FAIL (refused, but not for the assertion)"
		sed 's/^/  /' "$tmp/out"
		fail=1
	else
		echo "check-metal-struct-copies: self-case $name: ok (refused)"
	fi
}
selfcase copy
selfcase assert

if [ $fail -eq 0 ]; then
	echo "check-metal-struct-copies: ok"
fi
exit $fail
