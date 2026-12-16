#!/bin/sh
# Invariant (FIX309): the report tools, scripts/pins/*.c and
# scripts/metalfx-report/*.c, are built by one helper,
# scripts/pins/build-tool.sh, with one set of flags, and the pins harness
# rebuilds a stored tool when those flags change.
#
# (scan)    No line of a .sh, .py or .yml file under scripts/, tests/ or
#           .github/, nor the Makefile, runs cc (as a command word, $cc, $CC,
#           ${CC}, $(CC), or "cc" in a Python list) on one of those sources
#           outside the helper. A shell line ending in a backslash and a
#           Python line inside open brackets are joined with the next first.
#           A comment line does not count. Seen: the source by its name, or
#           by its directory after scripts/ or a variable ("$here/pins/*.c"),
#           on the same logical line. Not seen: a source named only
#           through a variable set elsewhere (tests/check-imgq.sh's "$s", for
#           one); those sites call the helper, and a reviewer keeps it so.
# (flags)   The helper prints exactly "-std=gnu99 -O2 -Wall -Wextra -Werror".
# (clean)   Every one of those sources builds through the helper (no warning,
#           since a warning is an error).
# (rebuild) build_tool, cut from scripts/pins.sh, run in a scratch tree:
#           builds framediff, does not build it again when nothing changed,
#           and builds it again when only the helper's flags changed (here
#           -Werror dropped), keeping the new flags beside it.
#
# Mutants, each run here on a scratch copy and required to be refused:
#   direct-cc  scripts/rt-variations.sh with a direct cc of framediff.c added:
#              refused by (scan);
#   no-rekey   build_tool with its flag comparison deleted, so dropping
#              -Werror from the helper skips the rebuild: refused by (rebuild);
#   warning    ssim.c with an unused variable planted: refused by (clean).
#
# Reads files only; writes nothing outside its scratch directory. Needs cc.
# bash 3.2 (as sh) and BSD tools.
#
# Usage: tests/check-tool-builds.sh
set -u
cd "$(dirname "$0")/.." || exit 1
root=$(pwd -P)
me=check-tool-builds
export LC_ALL=C

fail=0
bad() {
	printf '%s: %s\n' "$me" "$*"
	fail=1
}

tmp=$(mktemp -d "${TMPDIR:-/tmp}/toolbuilds.XXXXXX") || exit 1
trap 'rm -rf "${tmp:?}"' EXIT

HELPER=scripts/pins/build-tool.sh
WANT="-std=gnu99 -O2 -Wall -Wextra -Werror"
# the compiler's name, spelled in parts so that this file's own lines are
# scanned by the same rule as any other's and hold no build of a tool
C2=c
C2=$C2$C2

[ -f "$HELPER" ] || { echo "$me: $HELPER is missing"; exit 1; }
command -v "$C2" > /dev/null 2>&1 || { echo "$me: $C2 is not on PATH"; exit 1; }

# the tool sources, from the tree, and an extended regular expression of
# their names
SRCS=$(ls scripts/pins/*.c scripts/metalfx-report/*.c 2> /dev/null)
[ -n "$SRCS" ] || { echo "$me: no tool source under scripts/pins or scripts/metalfx-report"; exit 1; }
names=""
for s in $SRCS; do
	n=$(basename "$s" | sed 's/[.]/[.]/g')
	names="$names${names:+|}$n"
done

# scan <file>...: prints "<file>:<line>: <text>" for each logical line that
# runs the compiler on a tool source; the helper itself is skipped
scan() {
	for f in "$@"; do
		case $f in "$HELPER" | */"$HELPER") continue ;; esac
		awk -v names="$names" -v cc="$C2" -v file="$f" '
		function brackets(s,  t, o, c) {
			t = s; o = gsub(/[([{]/, "", t); t = s; c = gsub(/[])}]/, "", t); return o - c
		}
		BEGIN {
			py = (file ~ /[.]py$/)
			word = "(^|[[:space:];&|({!`]|[$][(])(" cc "|[$]" cc "|[$][{]" cc "[}]|[$]CC|[$][{]CC[}]|[$][(]CC[)])[[:space:]]"
			pyword = "[\"\x27]" cc "[\"\x27]"
			src = "(^|[^A-Za-z0-9_])(" names ")([^A-Za-z0-9_]|$)|(scripts|[$][{]?[A-Za-z_]+[}]?)/(pins|metalfx-report)/[^[:space:]\"\x27]*[.]c([^A-Za-z0-9_]|$)"
			buf = ""; depth = 0
		}
		{
			line = $0
			if (buf == "") { start = NR; if (line ~ /^[[:space:]]*#/) next }
			buf = buf " " line
			if (!py && line ~ /\\$/) next
			if (py) { depth += brackets(line); if (depth > 0) next }
			if ((buf ~ word || (py && buf ~ pyword)) && buf ~ src) {
				sub(/^[[:space:]]+/, "", buf); print file ":" start ": " buf
			}
			buf = ""; depth = 0
		}' "$f"
	done
}

# build_clean <source> <output>: the source builds through the helper
build_clean() {
	sh "$HELPER" "$2" "$1" > "$2.log" 2>&1
}

# rebuild <pins.sh> <dir>: (rebuild) on build_tool cut from <pins.sh>, in the
# scratch tree <dir>; prints "ok" or the reason it failed
rebuild() {
	d=$2
	mkdir -p "${d:?}/scripts/pins" || { echo "cannot make the tree"; return; }
	cp "$HELPER" "${d:?}/scripts/pins/build-tool.sh" && cp scripts/pins/framediff.c "${d:?}/scripts/pins/" ||
		{ echo "cannot copy the tree"; return; }
	awk '/^charscan_flags=/ { on = 1 } on { print } on && /^}$/ { exit }' "$1" > "${d:?}/bt.sh"
	grep -q '^build_tool() {$' "${d:?}/bt.sh" || { echo "no build_tool in $1"; return; }
	printf '%s\n' 'root=$1' 'store() { echo "$root/store"; }' 'die() { echo "die: $*" >&2; exit 1; }' \
		'. "$root/bt.sh"' 'build_tool framediff framediff "$root/scripts/pins/framediff.c"' > "${d:?}/run.sh"
	b=$(bash "${d:?}/run.sh" "$d") && [ -x "$b" ] || { echo "the first build failed"; return; }
	i1=$(ls -i "$b" | awk '{ print $1 }')
	[ "$(cat "$b.flags" 2> /dev/null)" = "$WANT" ] || { echo "the first build kept no flags $WANT beside $b"; return; }
	bash "${d:?}/run.sh" "$d" > /dev/null || { echo "the second run failed"; return; }
	i2=$(ls -i "$b" | awk '{ print $1 }')
	[ "$i1" = "$i2" ] || { echo "nothing changed, yet framediff was built again"; return; }
	# the flags alone change: -Werror dropped from the helper of the tree
	sed 's/ -Werror"$/"/' "$HELPER" > "${d:?}/helper" && mv "${d:?}/helper" "${d:?}/scripts/pins/build-tool.sh" ||
		{ echo "cannot change the flags"; return; }
	[ "$(sh "${d:?}/scripts/pins/build-tool.sh" --flags)" = "-std=gnu99 -O2 -Wall -Wextra" ] || { echo "the flags did not change"; return; }
	bash "${d:?}/run.sh" "$d" > /dev/null || { echo "the third run failed"; return; }
	i3=$(ls -i "$b" | awk '{ print $1 }')
	[ "$i3" != "$i2" ] || { echo "the flags changed, yet framediff was not built again"; return; }
	[ "$(cat "$b.flags")" = "-std=gnu99 -O2 -Wall -Wextra" ] || { echo "the new flags are not kept beside $b"; return; }
	echo ok
}

# (scan)
files=$( (find scripts tests .github -type f \( -name '*.sh' -o -name '*.py' -o -name '*.yml' \); echo Makefile) | sort)
hits=$(scan $files)
if [ -n "$hits" ]; then
	bad "a tool source is built outside $HELPER:"
	printf '%s\n' "$hits"
else
	echo "ok scan ($(printf '%s\n' "$files" | wc -l | tr -d ' ') files)"
fi
# the scan sees the sites that use the helper as calls of it
for f in scripts/pins.sh scripts/iqdrive.sh scripts/metalfx-report.sh scripts/rt-variations.sh tests/check-imgq.sh tests/check-metalfx-report.sh; do
	grep -q 'scripts/pins/build-tool.sh\|pins/build-tool.sh' "$f" || bad "(scan) $f does not call $HELPER"
done

# (flags)
got=$(sh "$HELPER" --flags)
if [ "$got" = "$WANT" ]; then echo "ok flags"; else bad "(flags) $HELPER prints '$got', not '$WANT'"; fi

# (clean)
k=0
for s in $SRCS; do
	k=$((k + 1))
	if build_clean "$s" "${tmp:?}/clean-$k"; then :; else
		bad "(clean) $s does not build through $HELPER:"
		cat "${tmp:?}/clean-$k.log"
	fi
done
[ "$fail" = 1 ] || echo "ok clean ($k sources)"

# (rebuild)
r=$(rebuild scripts/pins.sh "${tmp:?}/rebuild")
if [ "$r" = ok ]; then echo "ok rebuild"; else bad "(rebuild) $r"; fi

# the mutants
mutants=0
refused() {
	mutants=$((mutants + 1))
	echo "ok mutant $1 refused by $2"
}

# direct-cc: a direct build of framediff.c added to a copy of a script
mkdir -p "${tmp:?}/m-direct" || exit 1
cp scripts/rt-variations.sh "${tmp:?}/m-direct/rt-variations.sh" || exit 1
printf '%s -std=gnu99 -O2 -o "$tools/framediff" "$here/pins/framediff.c" -lm\n' "$C2" >> "${tmp:?}/m-direct/rt-variations.sh"
if [ -n "$(scan "${tmp:?}/m-direct/rt-variations.sh")" ]; then refused direct-cc scan; else bad "the mutant direct-cc is not refused by (scan)"; fi

# no-rekey: build_tool without its flag comparison
target='[ "$(cat "$bin.flags" 2>/dev/null)" = "$flags" ] || stale=1'
n=$(grep -c -F -x "    $target" scripts/pins.sh)
if [ "$n" != 1 ]; then
	bad "the target of the mutant no-rekey does not occur exactly once in scripts/pins.sh: $target"
else
	grep -v -F -x "    $target" scripts/pins.sh > "${tmp:?}/m-pins.sh"
	r=$(rebuild "${tmp:?}/m-pins.sh" "${tmp:?}/m-rekey")
	case $r in
		*"was not built again"*) refused no-rekey rebuild ;;
		*) bad "the mutant no-rekey is not refused by (rebuild): $r" ;;
	esac
fi

# warning: an unused variable planted in a copy of ssim.c
mkdir -p "${tmp:?}/m-warn" || exit 1
sed 's/^int main(/static int fix309_unused; int main(/' scripts/metalfx-report/ssim.c > "${tmp:?}/m-warn/ssim.c"
if cmp -s scripts/metalfx-report/ssim.c "${tmp:?}/m-warn/ssim.c"; then
	bad "the mutant warning found no line 'int main(' in scripts/metalfx-report/ssim.c"
elif build_clean "${tmp:?}/m-warn/ssim.c" "${tmp:?}/m-warn/ssim"; then
	bad "the mutant warning is not refused by (clean): ssim.c with an unused variable builds"
else
	refused warning clean
fi

if [ "$fail" = 0 ]; then
	echo "$me: ok, $mutants mutants refused"
else
	echo "$me: FAIL"
fi
exit "$fail"
