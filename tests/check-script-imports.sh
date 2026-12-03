#!/bin/sh
# Invariant (TASK289, AR-10): a Python script reaches shared code through
# scripts/lib only, never by putting another scripts/ directory on its path.
#
# In every file under scripts/ and tests/, a line with sys.path.insert( or
# sys.path.append( is refused when
# - other: it names a scripts/ directory other than scripts/lib
#   (scripts/<dir> or "scripts", "<dir>"), whatever the file;
# - unnamed: it names no directory this check can read (a variable, an
#   argument) and its file is not on the allow list below.
# A line that names scripts/lib ("scripts", "lib", scripts/lib, or a path
# that ends in "lib")) and names no other scripts/ directory is accepted.
# A call split over several lines is read by its first line only.
#
# Self-cases first, on a scratch tree: a sys.path.insert of
# scripts/metalfx-report is refused in a plain file and in an allow-listed
# one, an argument path is refused outside the allow list, and scripts/lib
# is accepted; then the revert proof: a copy of this check with the "other"
# rule taken out accepts the allow-listed case, so that case holds by the
# rule alone.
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

# scan <root>: prints one line per refused call, exits 1 if any
scan() {
	(cd "${1:?}" && grep -rInE 'sys\.path\.(insert|append)\(' --exclude=check-script-imports.sh scripts tests 2> /dev/null) |
	ALLOW=$allow awk '
	BEGIN { n = split(ENVIRON["ALLOW"], a, "\n"); for (i = 1; i <= n; i++) { split(a[i], f, "\t"); ok[f[1]] = 1 } }
	{
		file = $0; sub(/:.*/, "", file)
		line = $0; sub(/^[^:]*:/, "", line); ln = line; sub(/:.*/, "", ln); sub(/^[^:]*:/, "", line)
		other = 0; lib = 0; t = line
		while (match(t, /scripts\/[A-Za-z0-9_.-]+/)) {
			d = substr(t, RSTART + 8, RLENGTH - 8); t = substr(t, RSTART + RLENGTH)
			if (d == "lib") lib = 1; else other = 1  # rule: other
		}
		t = line
		while (match(t, /"scripts", *"[^"]*"/)) {
			d = substr(t, RSTART, RLENGTH); t = substr(t, RSTART + RLENGTH)
			sub(/^"scripts", *"/, "", d); sub(/"$/, "", d)
			if (d == "lib") lib = 1; else other = 1  # rule: other
		}
		if (line ~ /"lib"\)/) lib = 1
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

# the self-cases
mkdir -p "${tmp:?}/t/scripts/tool" "${tmp:?}/t/scripts/pins" "${tmp:?}/t/tests" || exit 1
printf '%s\n' 'import os, sys' 'sys.path.insert(0, os.path.join(ROOT, "scripts", "metalfx-report"))' > "${tmp:?}/t/scripts/tool/a.py"
out=$(scan "${tmp:?}/t") && bad "self-case: a sys.path.insert of scripts/metalfx-report was accepted"
case $out in *"scripts/tool/a.py:2: other:"*) ;; *) bad "self-case: no 'other' line for scripts/metalfx-report: $out";; esac
rm -f "${tmp:?}/t/scripts/tool/a.py"
printf '%s\n' 'import os, sys' 'sys.path.insert(1, os.path.join(ROOT, "scripts", "metalfx-report"))' > "${tmp:?}/t/scripts/pins/rtvar.py"
out=$(scan "${tmp:?}/t") && bad "self-case: scripts/metalfx-report was accepted in an allow-listed file"
case $out in *"scripts/pins/rtvar.py:2: other:"*) echo "$me: self-case refused: $out";; *) bad "self-case: no 'other' line in an allow-listed file: $out";; esac
# the revert proof: the same tree, the "other" rule taken out of a copy of this check
sed 's/else other = 1  # rule: other/else other = 0/' "$self" > "${tmp:?}/norule.sh" || exit 1
grep -q 'else other = 1  # rule: other' "${tmp:?}/norule.sh" && bad "revert proof: the rule was not taken out"
if out=$(sh "${tmp:?}/norule.sh" --root "${tmp:?}/t"); then
	echo "$me: revert proof: without the rule, accepted: scripts/pins/rtvar.py"
else
	bad "revert proof: without the rule the allow-listed case is still refused, so it does not prove the rule: $out"
fi
rm -f "${tmp:?}/t/scripts/pins/rtvar.py"
printf '%s\n' 'import sys' 'sys.path.append(sys.argv[1])' > "${tmp:?}/t/tests/c.py"
out=$(scan "${tmp:?}/t") && bad "self-case: an argument path outside the allow list was accepted"
case $out in *"tests/c.py:2: unnamed:"*) ;; *) bad "self-case: no 'unnamed' line: $out";; esac
rm -f "${tmp:?}/t/tests/c.py"
printf '%s\n' 'import os, sys' 'sys.path.insert(0, os.path.join(ROOT, "scripts", "lib"))' 'sys.path.insert(0, "/x/scripts/lib")' > "${tmp:?}/t/scripts/tool/b.py"
out=$(scan "${tmp:?}/t") || bad "self-case: scripts/lib was refused: $out"

# this tree
root=$(cd "$(dirname "$0")/.." && pwd -P)
out=$(scan "$root") || { printf '%s\n' "$out"; fail=1; }
if [ "$fail" = 0 ]; then
	echo "$me: OK (no sys.path change reaches a scripts/ directory other than scripts/lib; the self-cases and the revert proof pass)"
fi
exit "$fail"
