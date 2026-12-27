#!/bin/sh
# Invariant (TASK289, AR-10): a Python script reaches shared code through
# scripts/lib only, never by putting another scripts/ directory on its path.
#
# In every file under scripts/ and tests/, a sys.path line is one with
# sys.path.insert(, sys.path.append(, sys.path.extend( (spaces or tabs may
# stand before the paren), a subscript assignment to sys.path (a slice such as
# sys.path[:0] = ... or an index such as sys.path[0] = ...; spaces or tabs before the [, and before and after the
# ]; a == compare is not one) or sys.path += (spaces or tabs before the +=).
# The pattern is one variable (spat, built from sp_call, sp_slice and sp_plus)
# that the prefilter grep and the awk rule both read, so they cannot drift.
# Such a line is refused when
# - other: it names a scripts/ directory other than scripts/lib
#   (scripts/<dir> or "scripts", "<dir>", either quote, any spacing),
#   whatever the file;
# - unnamed: it names no directory this check can read (a variable, an
#   argument) and its file is not on the allow list below.
# In an allow-listed .py file the "other" rule holds on ANY line that ends a
# path at another scripts/ directory (a variable that is put on the path
# later): scripts/<dir> or "scripts", "<dir>" at the end of a call, before a
# % format, or before a trailing empty or "." element ("scripts", "<dir>", "" or "."
# or ".", and scripts/<dir>/.). A
# path that is itself the argument of shutil.<fn>( or os.makedirs( (a space
# before the paren is read too) is exempt: it lies between the call's opening
# paren and its closing paren, or the end of the line when the call is not
# closed on it. So is a name with a dot, a file. A path in a statement after
# the closed call, or before it, is not exempt. A sys.path line there that puts the dirname( of a variable on the
# path (dirname of a file path assigned earlier) is refused; dirname of
# __file__ is not.
# A line that names scripts/lib ("scripts", "lib" in either quote, or a
# literal scripts/lib) and names no other scripts/ directory is accepted; a
# bare "lib") is not enough.
# A call whose span holds an assignment (:=, a walrus) is not exempt.
# A call split over several lines is read by its first line only.
#
# A sys.path line is found by text, with no comment or string handling: a
# "# sys.path.extend(" comment counts as one, as a commented insert( always
# did, while sys.path_hooks, sys.pathsep and sys.path[0] == x are not matched.
#
# Known limits (a text lint cannot see these; review them by eye):
# - sys . path split by spaces, or sys.path split over two lines;
# - a nested bracket: sys.path[a[0]] = x (the [^]]* stops at the first ]);
# - sys.path[0] += x (an augmented assignment to one element);
# - a plain sys.path = [...] + sys.path (an assignment to the whole list), and
#   sys.path.insert reached through an alias (P = sys.path; P.append(x));
# - sys.path.remove( and .pop( (they take a directory off, not put one on);
# - a base variable: SC = join(ROOT, "scripts") then join(SC, "<dir>");
# - pathlib: ROOT / "scripts" / "<dir>", or Path("scripts") / "<dir>";
# - a directory built by string pieces, a join over a list, or a path read
#   from a file or the environment;
# - a path put on sys.path through a second variable that is not a dirname( on
#   the sys.path line itself (P = os.path.dirname(MF) then insert(P));
# - a file path (a name with a dot) assigned on a line of its own is accepted
#   there, whatever later code does with it, except the dirname( case above.
# - a paren inside a triple-quoted string, or in a string that runs over the
#   end of the line, is counted: it can end an exempt call early (the safe
#   side) or stretch it to the end of the line; "..." and single-quoted strings
#   on one line are skipped;
# - only the first shutil.<fn>( or os.makedirs( call on a line is exempt, so a
#   path in a second call on the line is refused (the safe side);
# - "%s/scripts/<dir>/." % ROOT and a "//" suffix (scripts/<dir>//) are not
#   read, and a last element of one other character ("scripts", "<dir>", "a")
#   is not a trailing element;
# - a __file__ anywhere on the line (a comment included) lifts the dirname
#   rule for that line; the rule refuses every allow-listed sys.path line
#   with dirname( and no __file__;
# - .format(...) and os.path.split(...)[0] build a directory this check does
#   not read;
# The scan fails closed: a root it cannot enter, or one with no file under
# scripts/ and tests/, is an error, never a clean result.
#
# Self-cases first, on a scratch tree: a sys.path.insert of
# scripts/metalfx-report is refused in a plain file and in an allow-listed
# one, an argument path is refused outside the allow list, and scripts/lib
# is accepted; the allow-listed spellings dirname, percent, trailing (an empty or dot
# element too), shutil-same-line, a later statement after a closed call and
# a space before the paren of os.makedirs, an unbalanced paren in a string
# before a later statement, and a walrus in an exempt call are refused; then
# a revert proof for each rule (other, quote, anyline, lib, failclosed,
# dirname, percent, trailing, position, strparen, walrus): a copy of this check with that rule taken out accepts the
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
	pct=1  # rule: percent
	trail=1  # rule: trailing
	tb=$(printf '\t')  # a tab, which grep -E does not read as \t
	sp_call='sys\.path\.(insert|append|extend)['"$tb"' ]*\('  # rule: syspath
	sp_slice='sys\.path['"$tb"' ]*\[[^]]*\]['"$tb"' ]*=([^=]|$)'  # rule: syspath
	sp_plus='sys\.path['"$tb"' ]*\+='  # rule: syspath
	spat="$sp_call|$sp_slice|$sp_plus"  # the one source of the sys.path line pattern: grep here, awk through SPAT
	pat="$spat|[\"']scripts[\"'] *, *[\"'][^\"']*[\"'] *\\)|[\"'/]scripts/[A-Za-z0-9_-]+/?[\"'] *(\\)|\$)"
	[ "$pct" = 1 ] && pat="$pat|[\"'/]scripts/[A-Za-z0-9_-]+/?[\"'] *%"
	[ "$trail" = 1 ] && pat="$pat|[\"']scripts[\"'] *, *[\"'][^\"']*[\"'] *, *(\"\"|''|\"\\.\"|'\\.')|[\"'/]scripts/[A-Za-z0-9_-]+/\\.[\"'] *(\\)|\$)"
	hits=$(grep -rInE "$pat" --exclude=check-script-imports.sh scripts tests 2> /dev/null)
	rc=$?
	if [ "$strict" = 1 ] && [ "$rc" -gt 1 ]; then
		echo "scan: grep failed ($rc), nothing was scanned"
		return 2
	fi
	printf '%s\n' "$hits" |
	ALLOW=$allow SPAT=$spat awk '
	BEGIN {
		n = split(ENVIRON["ALLOW"], a, "\n"); for (i = 1; i <= n; i++) { split(a[i], f, "\t"); ok[f[1]] = 1 }
		spre = ENVIRON["SPAT"]
		q = "[\047\"]"  # rule: quote
		anyline = 1  # rule: anyline
		weak = 0  # rule: lib
		pos = 1  # rule: position
		dn = 1  # rule: dirname
			sq = "\047"
			qs = 1  # rule: strparen
			wal = 1  # rule: walrus
	}
	# names(): sets other and lib from the scripts/ directories line names
	# a path inside the parens of a shutil.<fn>( or os.makedirs( call on a line that is not an sp line is an
	# argument of that call and exempt: ex is where the call opens, ee where its closing paren is
	# (the end of the line when it is not closed); a path in a later statement is not exempt
	function names(line,    t, d, off, ex, ee, at, i, c, dp, qc) {
		other = 0; lib = 0; t = line; off = 0; ex = 0; ee = length(line) + 1
		if (!sp && match(line, /(shutil\.[A-Za-z0-9_]+ *|os\.makedirs *)\(/)) {
			ex = pos ? RSTART + RLENGTH : 1
			if (pos) {
				dp = 1; qc = ""
				for (i = ex; i <= length(line); i++) {
					c = substr(line, i, 1)
					if (qs && qc != "") { if (c == "\\") i++; else if (c == qc) qc = ""; continue }
					if (qs && (c == "\"" || c == sq)) { qc = c; continue }
					if (c == "(") dp++
					else if (c == ")" && --dp == 0) { ee = i; break }
				}
				if (wal && index(substr(line, ex, ee - ex), ":=")) ex = 0
			}
		}
		while (match(t, /scripts\/[A-Za-z0-9_.-]+/)) {
			d = substr(t, RSTART + 8, RLENGTH - 8); at = off + RSTART; off += RSTART + RLENGTH - 1; t = substr(t, RSTART + RLENGTH)
			if (d == "lib") lib = 1; else if (!(ex && at >= ex && at < ee)) other = 1  # rule: other
		}
		t = line; off = 0
		while (match(t, q "scripts" q " *, *" q "[^\047\".]*" q)) {
			d = substr(t, RSTART, RLENGTH); at = off + RSTART; off += RSTART + RLENGTH - 1; t = substr(t, RSTART + RLENGTH)
			sub("^" q "scripts" q " *, *" q, "", d); sub(q "$", "", d)
			if (d == "lib") lib = 1; else if (!(ex && at >= ex && at < ee)) other = 1  # rule: other
		}
		if (weak && line ~ /"lib"\)/) lib = 1
	}
	NF == 0 { next }
	{
		file = $0; sub(/:.*/, "", file)
		line = $0; sub(/^[^:]*:/, "", line); ln = line; sub(/:.*/, "", ln); sub(/^[^:]*:/, "", line)
		sp = (line ~ spre)
		if (!sp) {
			# any line of an allow-listed Python file: a directory of another scripts/ tree is refused
			# (a line that copies or makes files names the tree it works on, not a path to import from)
			if (anyline && (file in ok) && file ~ /\.py$/ && 1) {
				names(line)
				if (other) { printf "%s:%s: other: names a scripts/ directory other than scripts/lib, in a file that puts a directory on the path (move the shared code to scripts/lib)\n", file, ln; bad = 1 }
			}
			next
		}
		if (dn && (file in ok) && file ~ /\.py$/ && line ~ /dirname\(/ && line !~ /__file__/) { printf "%s:%s: other: puts the dirname of a path variable on the path, in an allow-listed file (move the shared code to scripts/lib)\n", file, ln; bad = 1; next }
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
_ok=0
trap '_rc=$?; rm -rf "${tmp:?}"; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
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
tb=$(printf '\t')
refused plain scripts/tool/a.py other 'import os, sys' 'sys.path.insert(0, os.path.join(ROOT, "scripts", "metalfx-report"))'
refused allowed scripts/pins/rtvar.py other 'import os, sys' 'sys.path.insert(1, os.path.join(ROOT, "scripts", "metalfx-report"))'
revert allowed 's/other = 1  # rule: other/other = 0/'
refused squote scripts/pins/rtvar.py other 'import os, sys' "sys.path.insert(1, os.path.join(ROOT, 'scripts', 'metalfx-report'))"
revert squote 's/q = "\[\\047\\"\]"  # rule: quote/q = "\\""/'
refused variable scripts/pins/rtvar.py other 'import os, sys' 'MF = os.path.join(ROOT, "scripts", "metalfx-report")' 'sys.path.insert(1, MF)'
revert variable 's/anyline = 1  # rule: anyline/anyline = 0/'
refused variable2 scripts/pins/rtvar.py other 'import os, sys' "MF = os.path.join(ROOT, 'scripts' , 'metalfx-report')" 'sys.path.insert(1, MF)'
refused libvar2 scripts/tool/d.py unnamed 'import os, sys' 'sys.path.insert(0, os.path.join(M, "lib"))'
revert libvar2 's/weak = 0  # rule: lib/weak = 1/'
refused dirname scripts/pins/rtvar.py other 'import os, sys' 'MF = os.path.join(ROOT, "scripts", "metalfx-report", "mfx.py")' 'sys.path.insert(1, os.path.dirname(MF))'
revert dirname 's/dn = 1  # rule: dirname/dn = 0/'
refused dirname2 scripts/pins/rtvar.py other 'import os, sys' 'MF = "%s/scripts/metalfx-report/mfx.py" % ROOT' 'sys.path.insert(1, os.path.dirname(MF))'
revert dirname2 's/dn = 1  # rule: dirname/dn = 0/'
refused percent scripts/pins/rtvar.py other 'import os, sys' 'D = "%s/scripts/metalfx-report" % ROOT' 'sys.path.insert(1, D)'
revert percent 's/pct=1  # rule: percent/pct=0/'
refused shutilline scripts/pins/rtvar.py other 'import os, sys' 'D = os.path.join(ROOT, "scripts", "metalfx-report"); shutil.copy2(A, B)' 'sys.path.insert(1, D)'
revert shutilline 's/pos = 1  # rule: position/pos = 0/'
refused trailing scripts/pins/rtvar.py other 'import os, sys' 'D = os.path.join(ROOT, "scripts", "metalfx-report", "")' 'sys.path.insert(1, D)'
revert trailing 's/trail=1  # rule: trailing/trail=0/'
refused after scripts/pins/rtvar.py other 'import os, sys' 'shutil.copy2(A, B); D = os.path.join(ROOT, "scripts", "metalfx-report")' 'sys.path.insert(1, D)'
revert after 's/pos = 1  # rule: position/pos = 0/'
refused mkspace scripts/pins/rtvar.py other 'import os, sys' 'os.makedirs (T); D = os.path.join(ROOT, "scripts", "metalfx-report")' 'sys.path.insert(1, D)'
revert mkspace 's/pos = 1  # rule: position/pos = 0/'
refused dot scripts/pins/rtvar.py other 'import os, sys' 'D = os.path.join(ROOT, "scripts", "metalfx-report", ".")' 'sys.path.insert(1, D)'
revert dot 's/trail=1  # rule: trailing/trail=0/'
refused dot2 scripts/pins/rtvar.py other 'import os, sys' "D = ROOT + '/scripts/metalfx-report/.'" 'sys.path.insert(1, D)'
revert dot2 's/trail=1  # rule: trailing/trail=0/'
refused walrus16 scripts/pins/rtvar.py other 'import os, sys' 'os.makedirs((D := os.path.join(ROOT, "scripts", "metalfx-report")))' 'sys.path.insert(1, D)'
revert walrus16 's/wal = 1  # rule: walrus/wal = 0/'
refused walrus17 scripts/pins/rtvar.py other 'import os, sys' 'os.makedirs ((D := os.path.join(ROOT, "scripts", "metalfx-report")))' 'sys.path.insert(1, D)'
revert walrus17 's/wal = 1  # rule: walrus/wal = 0/'
refused strparen4 scripts/pins/rtvar.py other 'import os, sys' 'shutil.copy2(A, "(x"); D = os.path.join(ROOT, "scripts", "metalfx-report")' 'sys.path.insert(1, D)'
revert strparen4 's/qs = 1  # rule: strparen/qs = 0/'
refused strparen22 scripts/pins/rtvar.py other 'import os, sys' 'os.makedirs(os.path.join(T, "(")); D = os.path.join(ROOT, "scripts", "metalfx-report")' 'sys.path.insert(1, D)'
revert strparen22 's/qs = 1  # rule: strparen/qs = 0/'
refused strparen21 scripts/pins/rtvar.py other 'import os, sys' 'shutil.copy2(A, ")"); D = os.path.join(ROOT, "scripts", "metalfx-report")' 'sys.path.insert(1, D)'
refused strparen4s scripts/pins/rtvar.py other 'import os, sys' "shutil.copy2(A, '(x'); D = os.path.join(ROOT, 'scripts', 'metalfx-report')" 'sys.path.insert(1, D)'
revert strparen4s 's/qs = 1  # rule: strparen/qs = 0/'
refused extend scripts/tool/a.py other 'import os, sys' 'sys.path.extend([os.path.join(ROOT, "scripts", "metalfx-report")])'
revert extend 's/|extend)/)/'
refused slice scripts/tool/a.py other 'import os, sys' 'sys.path[:0] = [os.path.join(ROOT, "scripts", "metalfx-report")]'
refused slice2 scripts/tool/a.py other 'import os, sys' 'sys.path[0:0]=[os.path.join(ROOT, "scripts", "metalfx-report")]'
revert slice 's/^\([[:space:]]*sp_slice=\).*/\1NOMATCH/'
refused pluseq scripts/tool/a.py other 'import os, sys' 'sys.path += [os.path.join(ROOT, "scripts", "metalfx-report")]'
refused pluseq2 scripts/tool/a.py other 'import os, sys' 'sys.path+=[os.path.join(ROOT, "scripts", "metalfx-report")]'
revert pluseq 's/^\([[:space:]]*sp_plus=\).*/\1NOMATCH/'
# a prefilter alternative alone: the line names no directory, so only the sys.path pattern can refuse it
refused uextend tests/c.py unnamed 'import sys' 'sys.path.extend(sys.argv[1:])'
revert uextend 's/|extend)/)/;s/^\([[:space:]]*sp_call=\).*/\1NOMATCH/'
refused uslice tests/c.py unnamed 'import sys' 'sys.path[:0] = [sys.argv[1]]'
revert uslice 's/^\([[:space:]]*sp_slice=\).*/\1NOMATCH/'
refused uplus tests/c.py unnamed 'import sys' 'sys.path += [sys.argv[1]]'
revert uplus 's/^\([[:space:]]*sp_plus=\).*/\1NOMATCH/'
refused utabplus tests/c.py unnamed 'import sys' "sys.path$tb+= [sys.argv[1]]"
refused utabslice tests/c.py unnamed 'import sys' "sys.path$tb[:0] = [sys.argv[1]]"
refused uspslice tests/c.py unnamed 'import sys' 'sys.path [:0] = [sys.argv[1]]'
refused uspeq tests/c.py unnamed 'import sys' "sys.path[:0]$tb= [sys.argv[1]]"
refused uspext tests/c.py unnamed 'import sys' 'sys.path.extend (sys.argv[1:])'
refused argument tests/c.py unnamed 'import sys' 'sys.path.append(sys.argv[1])'
# an allow-listed file may name a file under another scripts/ directory (a copy, a path to a script)
mk filename scripts/pins/rtvar.py 'import os, sys' 'MFX = os.path.join(ROOT, "scripts", "metalfx-report", "mfx.py")' 'for d in ("scripts/metalfx-report", "scripts/bench/core"):' 'shutil.copy2(MFX, os.path.join(tree, "scripts", "metalfx-report"))' 'sys.path.insert(1, os.path.join(ROOT, "scripts", "lib"))'
out=$(scan "${tmp:?}/filename") || bad "self-case filename: a file under scripts/metalfx-report was refused: $out"
# the space form of a call exempts the path inside its parens
mk mkok scripts/pins/rtvar.py 'import os, sys' 'os.makedirs (os.path.join(tree, "scripts", "metalfx-report"), exist_ok=True)' 'sys.path.insert(1, os.path.join(ROOT, "scripts", "lib"))'
out=$(scan "${tmp:?}/mkok") || bad "self-case mkok: a path inside os.makedirs ( was refused: $out"
# a trailing one-character element other than a dot is not a trailing element (the dot is literal)
mk dotlit scripts/pins/rtvar.py 'import os, sys' 'MF = os.path.join(ROOT, "scripts", "metalfx-report", "a")' 'sys.path.insert(1, os.path.join(ROOT, "scripts", "lib"))'
out=$(scan "${tmp:?}/dotlit") || bad "self-case dotlit: a one-character last element was refused: $out"
mk libext scripts/tool/b.py 'import os, sys, HERE' 'sys.path.extend([os.path.join(ROOT, "scripts", "lib")])' 'sys.path[:0] = [os.path.join(ROOT, "scripts", "lib")]' 'sys.path += [os.path.join(ROOT, "scripts", "lib")]' 'if sys.path[0] == "x": pass' 'if sys.path[0] != "x" and sys.path[0]=="s": pass' 'H = sys.path_hooks, sys.pathsep'
out=$(scan "${tmp:?}/libext") || bad "self-case libext: scripts/lib or a look-alike was refused: $out"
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
_ok=1
exit "$fail"
