#!/bin/sh
# Invariant (TASK289, AR-10): a Python script reaches shared code through
# scripts/lib only, never by putting another scripts/ directory on its path.
#
# In every file under scripts/ and tests/, a line with sys.path.insert( or
# sys.path.append( is refused when
# - other: it names a scripts/ directory other than scripts/lib
#   (scripts/<dir> or "scripts", "<dir>", either quote, any spacing),
#   whatever the file;
# - unnamed: it names no directory this check can read (a variable, an
#   argument) and its file is not on the allow list below.
# In an allow-listed .py file the "other" rule holds on ANY line that ends a
# path at another scripts/ directory (a variable that is put on the path
# later); a line that copies or makes files (shutil., os.makedirs() is
# exempt, and so is a name with a dot, a file.
# A line that names scripts/lib ("scripts", "lib" in either quote, or a
# literal scripts/lib) and names no other scripts/ directory is accepted; a
# bare "lib") is not enough.
# A call split over several lines is read by its first line only.
# The scan fails closed: a root it cannot enter, or one with no file under
# scripts/ and tests/, is an error, never a clean result.
#
# Self-cases first, on a scratch tree: a sys.path.insert of
# scripts/metalfx-report is refused in a plain file and in an allow-listed
# one, an argument path is refused outside the allow list, and scripts/lib
# is accepted; then a revert proof for each rule (other, quote, anyline, lib,
# failclosed): a copy of this check with that rule taken out accepts the
# case, so the case holds by the rule alone.
#
#   tests/check-script-imports.sh            the self-cases, then this tree
#   tests/check-script-imports.sh --root DIR this tree only, rooted at DIR

set -u
me=check-script-imports
self=$(cd "$(dirname "$0")" && pwd -P)/$(basename "$0")

# The allow list: files that put a directory they pass as an argument (or
# their own directory) on the path, one file a line, then its reason.
allow='tests/check-metalfx-report.sh	imports mfx.py from the generator copy under test, the directory it passes (a mutant tree or this one)
tests/check-upscale-report.sh	imports report.py from the directory it passes, to call open_out and copy_out with no check before them
scripts/pins.sh	imports evidence.py from its own scripts/pins, the directory it passes
scripts/pins/rtvar.py	puts its own directory (HERE, scripts/pins) on the path for evidence.py'

# scan <root>: prints one line per refused call, exits 1 if any, 2 if it could
# not scan (the fail-closed rule: no readable root, or no file scanned)
scan() {
	strict=1  # rule: failclosed
	if ! cd "${1:?}" 2> /dev/null; then
		[ "$strict" = 1 ] && { echo "scan: cannot enter ${1:?}"; return 2; }
		return 0
	fi
	nfiles=$(find scripts tests -type f 2> /dev/null | wc -l | tr -d ' ')
	if [ "$strict" = 1 ] && [ "${nfiles:-0}" = 0 ]; then
		echo "scan: no file under scripts/ or tests/ in ${1:?}, nothing was scanned"
		return 2
	fi
	hits=$(grep -rInE "sys\\.path\\.(insert|append)\\(|[\"']scripts[\"'] *, *[\"'][^\"']*[\"'] *\\)|[\"'/]scripts/[A-Za-z0-9_-]+/?[\"'] *(\\)|\$)" --exclude=check-script-imports.sh scripts tests 2> /dev/null)
	rc=$?
	if [ "$strict" = 1 ] && [ "$rc" -gt 1 ]; then
		echo "scan: grep failed ($rc), nothing was scanned"
		return 2
	fi
	printf '%s\n' "$hits" |
	ALLOW=$allow awk '
	BEGIN {
		n = split(ENVIRON["ALLOW"], a, "\n"); for (i = 1; i <= n; i++) { split(a[i], f, "\t"); ok[f[1]] = 1 }
		q = "[\047\"]"  # rule: quote
		anyline = 1  # rule: anyline
		weak = 0  # rule: lib
	}
	# names(): sets other and lib from the scripts/ directories line names
	function names(line,    t, d) {
		other = 0; lib = 0; t = line
		while (match(t, /scripts\/[A-Za-z0-9_.-]+/)) {
			d = substr(t, RSTART + 8, RLENGTH - 8); t = substr(t, RSTART + RLENGTH)
			if (d == "lib") lib = 1; else other = 1  # rule: other
		}
		t = line
		while (match(t, q "scripts" q " *, *" q "[^\047\".]*" q)) {
			d = substr(t, RSTART, RLENGTH); t = substr(t, RSTART + RLENGTH)
			sub("^" q "scripts" q " *, *" q, "", d); sub(q "$", "", d)
			if (d == "lib") lib = 1; else other = 1  # rule: other
		}
		if (weak && line ~ /"lib"\)/) lib = 1
	}
	NF == 0 { next }
	{
		file = $0; sub(/:.*/, "", file)
		line = $0; sub(/^[^:]*:/, "", line); ln = line; sub(/:.*/, "", ln); sub(/^[^:]*:/, "", line)
		sp = (line ~ /sys\.path\.(insert|append)\(/)
		if (!sp) {
			# any line of an allow-listed Python file: a directory of another scripts/ tree is refused
			# (a line that copies or makes files names the tree it works on, not a path to import from)
			if (anyline && (file in ok) && file ~ /\.py$/ && line !~ /shutil\.|os\.makedirs\(/) {
				names(line)
				if (other) { printf "%s:%s: other: names a scripts/ directory other than scripts/lib, in a file that puts a directory on the path (move the shared code to scripts/lib)\n", file, ln; bad = 1 }
			}
			next
		}
		names(line)
		if (other) { printf "%s:%s: other: puts a scripts/ directory other than scripts/lib on the path (move the shared code to scripts/lib)\n", file, ln; bad = 1; next }
		if (lib) next
		if (!(file in ok)) { printf "%s:%s: unnamed: puts a directory this check cannot read on the path, and the file is not on the allow list\n", file, ln; bad = 1 }
	}
	END { exit bad }'
}

if [ "${1:-}" = --root ]; then
	scan "${2:?}"
	exit $?
fi

tmp=$(mktemp -d "${TMPDIR:-/tmp}/script-imports.XXXXXX") || exit 1
trap 'rm -rf "${tmp:?}"' EXIT
fail=0
bad() { echo "$me: $*"; fail=1; }

# mk <name> <file> <line>...: a scratch tree ${tmp}/<name> holding <file> with the lines
mk() {
	n=$1; f=$2; shift 2
	mkdir -p "${tmp:?}/$n/scripts/pins" "${tmp:?}/$n/scripts/tool" "${tmp:?}/$n/tests" || exit 1
	printf '%s\n' "$@" > "${tmp:?}/$n/$f"
}
# refused <name> <file> <kind> <line>...: the case must be refused with a <kind> line on <file>
refused() {
	n=$1; f=$2; k=$3; shift 3
	mk "$n" "$f" "$@"
	if out=$(scan "${tmp:?}/$n"); then bad "self-case $n: accepted"; return; fi
	case $out in *"$f:"*": $k:"*) echo "$me: self-case $n refused: $out";; *) bad "self-case $n: no '$k' line on $f: $out";; esac
}
# revert <name> <sed expression>: the case $name, with one rule taken out of a copy of this check, is accepted
revert() {
	n=$1; x=$2
	sed "$x" "$self" > "${tmp:?}/rev-$n.sh" || exit 1
	if cmp -s "$self" "${tmp:?}/rev-$n.sh"; then bad "revert proof $n: the rule was not taken out"; return; fi
	if out=$(sh "${tmp:?}/rev-$n.sh" --root "${tmp:?}/$n"); then
		echo "$me: revert proof $n: with the rule removed, accepted"
	else
		bad "revert proof $n: with the rule removed it is still refused, so the case does not prove the rule: $out"
	fi
}

# the self-cases
refused plain scripts/tool/a.py other 'import os, sys' 'sys.path.insert(0, os.path.join(ROOT, "scripts", "metalfx-report"))'
refused allowed scripts/pins/rtvar.py other 'import os, sys' 'sys.path.insert(1, os.path.join(ROOT, "scripts", "metalfx-report"))'
revert allowed 's/else other = 1  # rule: other/else other = 0/'
refused squote scripts/pins/rtvar.py other 'import os, sys' "sys.path.insert(1, os.path.join(ROOT, 'scripts', 'metalfx-report'))"
revert squote 's/q = "\[\\047\\"\]"  # rule: quote/q = "\\""/'
refused variable scripts/pins/rtvar.py other 'import os, sys' 'MF = os.path.join(ROOT, "scripts", "metalfx-report")' 'sys.path.insert(1, MF)'
revert variable 's/anyline = 1  # rule: anyline/anyline = 0/'
refused variable2 scripts/pins/rtvar.py other 'import os, sys' "MF = os.path.join(ROOT, 'scripts' , 'metalfx-report')" 'sys.path.insert(1, MF)'
refused libvar2 scripts/tool/d.py unnamed 'import os, sys' 'sys.path.insert(0, os.path.join(M, "lib"))'
revert libvar2 's/weak = 0  # rule: lib/weak = 1/'
refused argument tests/c.py unnamed 'import sys' 'sys.path.append(sys.argv[1])'
# an allow-listed file may name a file under another scripts/ directory (a copy, a path to a script)
mk filename scripts/pins/rtvar.py 'import os, sys' 'MFX = os.path.join(ROOT, "scripts", "metalfx-report", "mfx.py")' 'for d in ("scripts/metalfx-report", "scripts/bench/core"):' 'shutil.copy2(MFX, os.path.join(tree, "scripts", "metalfx-report"))' 'sys.path.insert(1, os.path.join(ROOT, "scripts", "lib"))'
out=$(scan "${tmp:?}/filename") || bad "self-case filename: a file under scripts/metalfx-report was refused: $out"
mk lib scripts/tool/b.py 'import os, sys' 'sys.path.insert(0, os.path.join(ROOT, "scripts", "lib"))' 'sys.path.insert(0, "/x/scripts/lib")' "sys.path.insert(0, os.path.join(ROOT, 'scripts', 'lib'))"
out=$(scan "${tmp:?}/lib") || bad "self-case: scripts/lib was refused: $out"
# the fail-closed rule: an empty root and a missing root are not clean
mkdir -p "${tmp:?}/empty" || exit 1
mkdir -p "${tmp:?}/emptydirs/scripts" "${tmp:?}/emptydirs/tests" || exit 1
for e in empty emptydirs missing; do
	if out=$(scan "${tmp:?}/$e"); then bad "self-case $e: a root with no file to scan was accepted"; else echo "$me: self-case $e refused: $out"; fi
done
revert empty 's/strict=1  # rule: failclosed/strict=0/'
revert missing 's/strict=1  # rule: failclosed/strict=0/'

# this tree
root=$(cd "$(dirname "$0")/.." && pwd -P)
out=$(scan "$root") || { printf '%s\n' "$out"; fail=1; }
if [ "$fail" = 0 ]; then
	echo "$me: OK (no sys.path change reaches a scripts/ directory other than scripts/lib; the self-cases and the revert proof pass)"
fi
exit "$fail"
