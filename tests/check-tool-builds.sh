#!/bin/sh
# Invariant (FIX309): the report tools, scripts/pins/*.c and
# scripts/metalfx-report/*.c, are built by one helper,
# scripts/pins/build-tool.sh, with one set of flags, and the pins harness
# rebuilds a stored tool when the helper changes.
#
# (scan)    Scanned: the .sh, .py and .yml files under scripts/, tests/ and
#           .github/, every file under .githooks/ and .claude/hooks/, the
#           Makefile and third_party/sdl3.make. A shell line ending in a
#           backslash and a Python line inside open brackets are joined with
#           the next first; a comment line does not count. Refused: a logical
#           line with a compiler command word (cc, gcc or clang, by a path or
#           quoted, $cc, $CC, ${CC}, ${CC:-...}, $(CC), or one of the names
#           quoted in a Python list) that names one of those sources (by its
#           name, or by its directory after scripts/ or a variable), and, in a
#           file that builds a tool (one that names such a source or the
#           helper anywhere), any line with a compiler command word, whatever
#           names its source, so a source named only through a variable
#           ("$s", "$ssrc") is covered too. The lines that build no tool in
#           such files (the charscan and iqcases builds) are listed exactly,
#           in allowed(); the helper itself is not scanned.
# (flags)   The helper prints exactly "-std=gnu99 -O2 -Wall -Wextra -Werror".
# (clean)   Every one of those sources builds through the helper (no warning,
#           since a warning is an error).
# (rebuild) build_tool, cut from scripts/pins.sh, run in a scratch tree:
#           builds framediff and keeps the helper's checksum beside it, does
#           not build it again when nothing changed, and builds it again when
#           only the helper's flags changed (-Werror dropped), and again when
#           only its command changed (-pipe added).
#
# Mutants, each run here on a scratch copy and required to be refused:
#   direct-cc, direct-path, direct-quoted, direct-quoted-var, direct-clang,
#   direct-gcc  scripts/rt-variations.sh with a direct build of framediff.c
#              added, by cc, /usr/bin/cc, "cc", "$CC", clang and gcc:
#              refused by (scan);
#   direct-var tests/check-imgq.sh with a direct cc of "$s" added: refused by
#              (scan);
#   pre-fix309 tests/check-metalfx-report.sh with its direct cc of "$ssrc"
#              from before FIX309 restored: refused by (scan);
#   no-rekey   build_tool with its key comparison deleted, so dropping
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

# The compiler lines that build no tool and stay, each "<file><TAB><logical
# line>" with the line's runs of blanks made one space and the compiler's name
# written @CC@ (so that this file holds no such line itself):
#   pins.sh build_tool builds the charscan scanner from tests/refrecord/ and
#   src/client/vid/, which is not a report tool and keeps its own flags;
#   rtvar.py's self-test builds the same scanner into its scratch tree;
#   iqdrive.sh builds its iqcases driver from tests/refrecord/.
allowed() {
	printf '%s\t%s\n' \
		scripts/pins.sh '@CC@ $charscan_flags -DYQ2OSTYPE='"'"'"pins"'"'"' -DYQ2ARCH='"'"'"pins"'"'"' -o "$tmp" "$1" "$root/src/client/vid/refrecord.c" -lm ||' \
		scripts/iqdrive.sh '@CC@ $cflags -DYQ2OSTYPE='"'"'"test"'"'"' -DYQ2ARCH='"'"'"test"'"'"' -iquote tests/refrecord -c -o "${scratch:?}/refrecord.o" src/client/vid/refrecord.c ||' \
		scripts/iqdrive.sh '@CC@ $cflags -DYQ2OSTYPE='"'"'"test"'"'"' -DYQ2ARCH='"'"'"test"'"'"' -iquote tests/refrecord -o "${scratch:?}/iqcases" tests/refrecord/iqcases.c \ "${scratch:?}/refrecord.o" -lm || die "tests/refrecord/iqcases.c does not build"' \
		scripts/pins/rtvar.py 'ok(subprocess.run(["@CC@", "-std=gnu99", "-O1", "-DYQ2OSTYPE=\"pins\"", "-DYQ2ARCH=\"pins\"", "-o", scan, os.path.join(tree, "tests/refrecord/charscan.c"), os.path.join(tree, "src/client/vid/refrecord.c"), "-lm"]).returncode == 0, "charscan must build")'
}
allowed > "${tmp:?}/allowed"

# scan <file>...: prints "<file>:<line>: <text>" for each logical line that
# runs a compiler outside the helper (the helper itself is skipped) and
# either names a tool source or is in a file that builds a tool: one that
# names a tool source or the helper anywhere. In such a file every compiler
# command word but the helper is refused, whatever names the source, unless
# the line is in the list above. A compiler command word: cc, gcc or clang
# (with a version suffix, a directory before it or quotes around it), $cc,
# $CC, ${CC}, ${CC:-...}, $(CC), or one of those names quoted in a Python
# list; at the start of a command, or after a blank or a quote.
scan() {
	for f in "$@"; do
		case $f in "$HELPER" | */"$HELPER") continue ;; esac
		awk -v names="$names" -v cc="$C2" -v file="$f" -v allowf="${tmp:?}/allowed" '
		function brackets(s,  t, o, c) {
			t = s; o = gsub(/[([{]/, "", t); t = s; c = gsub(/[])}]/, "", t); return o - c
		}
		BEGIN {
			py = (file ~ /[.]py$/)
			comp = "(" cc "|g" cc "|cl" "ang)(-[0-9][0-9.]*)?"
			# where a command word stands: the start of a line or of a
			# command, after a keyword or a command that runs its
			# arguments, and after assignments to the environment
			pos = "(^|[;&|({!`]|[$][(]|(^|[^A-Za-z0-9_])(then|do|else|elif|if|while|until|exec|xcrun|env|time|nice|command|builtin)[[:space:]])[[:space:]]*[@+-]*([A-Za-z_][A-Za-z0-9_]*=[^[:space:]]*[[:space:]]+)*"
			word = pos "[\"\x27]?([^[:space:];&|\"\x27]*/)?(" comp "|[$]" cc "|[$][{]" cc "[}]|[$]CC|[$][{]CC([:]?[-=+?][^}]*)?[}]|[$][(]CC[)])[\"\x27]?([[:space:]]|$)"
			pyword = "[\"\x27](" comp "|/[^\"\x27]*/" comp ")[\"\x27]"
			src = "(^|[^A-Za-z0-9_])(" names ")([^A-Za-z0-9_]|$)|(scripts|[$][{]?[A-Za-z_]+[}]?)/(pins|metalfx-report)/[^[:space:]\"\x27]*[.]c([^A-Za-z0-9_]|$)"
			helper = "build-tool[.]sh"
			while ((getline a < allowf) > 0) {
				t = index(a, "\t"); p = substr(a, 1, t - 1); a = substr(a, t + 1)
				gsub(/@CC@/, cc, a); ok[p "\t" a] = 1
			}
			buf = ""; depth = 0; tooly = 0
		}
		# the first reading: does the file build a tool?
		NR == FNR { if ($0 ~ src || $0 ~ helper) tooly = 1; next }
		{
			line = $0
			if (buf == "") { start = FNR; if (line ~ /^[[:space:]]*#/) next }
			buf = buf " " line
			if (!py && line ~ /\\$/) next
			if (py) { depth += brackets(line); if (depth > 0) next }
			if ((buf ~ word || (py && buf ~ pyword)) && (tooly || buf ~ src)) {
				n = buf; gsub(/[[:space:]]+/, " ", n); sub(/^ /, "", n); sub(/ $/, "", n)
				mine = 0
				for (k in ok) { t = index(k, "\t"); p = substr(k, 1, t - 1)
					if (substr(k, t + 1) == n && (file == p || substr(file, length(file) - length(p)) == "/" p)) mine = 1 }
				if (!mine) print file ":" start ": " n
			}
			buf = ""; depth = 0
		}' "$f" "$f"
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
	h="${d:?}/scripts/pins/build-tool.sh"
	[ "$(cat "$b.key" 2> /dev/null)" = "$(cksum < "$h")" ] || { echo "the first build kept no checksum of the helper beside $b"; return; }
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
	[ "$(cat "$b.key")" = "$(cksum < "$h")" ] || { echo "the new helper's checksum is not kept beside $b"; return; }
	# the helper's command alone changes, its flags do not: -pipe added
	sed 's/"[$]@" -lm$/"$@" -lm -pipe/' "$h" > "${d:?}/helper" && mv "${d:?}/helper" "$h" || { echo "cannot change the command"; return; }
	grep -q '"[$]@" -lm -pipe$' "$h" || { echo "the command did not change"; return; }
	[ "$(sh "$h" --flags)" = "-std=gnu99 -O2 -Wall -Wextra" ] || { echo "the flags changed with the command"; return; }
	bash "${d:?}/run.sh" "$d" > /dev/null || { echo "the fourth run failed"; return; }
	i4=$(ls -i "$b" | awk '{ print $1 }')
	[ "$i4" != "$i3" ] || { echo "the helper's command changed, yet framediff was not built again"; return; }
	[ "$(cat "$b.key")" = "$(cksum < "$h")" ] || { echo "the changed helper's checksum is not kept beside $b"; return; }
	echo ok
}

# (scan)
files=$( (find scripts tests .github -type f \( -name '*.sh' -o -name '*.py' -o -name '*.yml' \)
	find .githooks .claude/hooks -type f; echo Makefile; echo third_party/sdl3.make) | sort)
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

# scan_mutant <name> <copy>: the scan must refuse the mutated copy
scan_mutant() {
	if [ -n "$(scan "$2")" ]; then refused "$1" scan; else bad "the mutant $1 is not refused by (scan)"; fi
}
# append_mutant <name> <file> <line>: a direct build appended to a copy of
# <file>, which keeps its name
append_mutant() {
	mkdir -p "${tmp:?}/m-$1" || exit 1
	cp "$2" "${tmp:?}/m-$1/" || exit 1
	printf '%s\n' "$3" >> "${tmp:?}/m-$1/$(basename "$2")"
	scan_mutant "$1" "${tmp:?}/m-$1/$(basename "$2")"
}
# the compiler's other names, spelled in parts like C2
CL=cl
CL=${CL}ang
GC=g$C2
fd='-std=gnu99 -O2 -o "$tools/framediff" "$here/pins/framediff.c" -lm'
# direct-cc and its spellings: a direct build of framediff.c added to a copy
# of scripts/rt-variations.sh, which names the source on the line
append_mutant direct-cc scripts/rt-variations.sh "$C2 $fd"
append_mutant direct-path scripts/rt-variations.sh "/usr/bin/$C2 $fd"
append_mutant direct-quoted scripts/rt-variations.sh "\"$C2\" $fd"
append_mutant direct-quoted-var scripts/rt-variations.sh "\"\$CC\" $fd"
append_mutant direct-clang scripts/rt-variations.sh "$CL $fd"
append_mutant direct-gcc scripts/rt-variations.sh "$GC $fd"
# direct-var: a direct build of a source named only through a variable,
# appended to a copy of tests/check-imgq.sh, which builds a tool
append_mutant direct-var tests/check-imgq.sh "	$C2 -std=c99 -O2 -o \"\${d:?}/imgq2\" \"\$s\" -lm"
# pre-fix309: the direct build of ssim.c that tests/check-metalfx-report.sh
# held before FIX309, restored in a copy
from='sh "$root/scripts/pins/build-tool.sh" "$w/ssim" "$ssrc" 2>/dev/null'
to="$C2 -O2 -o \"\$w/ssim\" \"\$ssrc\" -lm 2>/dev/null"
if [ "$(grep -c -F "$from" tests/check-metalfx-report.sh)" != 1 ]; then
	bad "the target of the mutant pre-fix309 does not occur exactly once in tests/check-metalfx-report.sh: $from"
else
	mkdir -p "${tmp:?}/m-pre" || exit 1
	awk -v from="$from" -v to="$to" '{ i = index($0, from); if (i) $0 = substr($0, 1, i - 1) to substr($0, i + length(from)); print }' \
		tests/check-metalfx-report.sh > "${tmp:?}/m-pre/check-metalfx-report.sh"
	scan_mutant pre-fix309 "${tmp:?}/m-pre/check-metalfx-report.sh"
fi

# no-rekey: build_tool without its flag comparison
target='[ "$(cat "$bin.key" 2>/dev/null)" = "$key" ] || stale=1'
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
