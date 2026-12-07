#!/bin/sh
# The floor check of scripts/coverage.sh, split out so tests/check-coverage-floor.sh
# can run it on sample files. Usage: coverage-check.sh <floorfile> <tool> <report>
# <report> is the report scripts/coverage.sh prints (the "by top-level
# directory" rows end in "/**" and are "<dir>/** <lines> <covered> NN.NN%"; the
# last line is "TOTAL NN.NN% of N lines (N covered)").
# With --floor-only (usage: coverage-check.sh --floor-only <floorfile> <tool>)
# only the floor file is validated and no report is read, so scripts/coverage.sh
# can reject a malformed floor file before its full instrumented build.
# Exit 1 when: the total or a floored directory is below its floor; the total
# or a floored directory is two or more whole percent above its floor (record
# the value it prints; one whole point only prints RATCHET); a report row or the
# TOTAL line is malformed or has no lines; the floor file is malformed; or a
# floored directory is duplicated or was not measured. The floor file format is
# documented in scripts/coverage-floor.
set -eu
# The directory loop splits a word list; a floor line must never glob.
set -f
floor_only=0
if [ "${1:-}" = --floor-only ]; then
	floor_only=1
	shift
	[ $# -eq 2 ] || { echo "usage: coverage-check.sh --floor-only <floorfile> <tool>" >&2; exit 2; }
	set -- "$1" "$2" /dev/null
fi
[ $# -eq 3 ] || { echo "usage: coverage-check.sh [--floor-only] <floorfile> <tool> <report>" >&2; exit 2; }
floorfile=$1
tool=$2
report=$3

fail() {
	echo "coverage: $*" >&2
	exit 1
}

[ -r "$floorfile" ] || fail "$floorfile is missing"
# A line that is neither blank, a comment nor for a known tool is a typo.
bad=$(awk '/^[ \t]*#/ || NF == 0 { next } $1 != "llvm-cov" && $1 != "gcov" { print; exit }' "$floorfile")
[ -z "$bad" ] || fail "$floorfile: unknown tool in line '$bad' (want llvm-cov or gcov)"
# Exactly one "<tool> <N>" total line, N a non-negative whole number.
nfloor=$(awk -v t="$tool" '$1 == t && NF == 2 { n++ } END { print n + 0 }' "$floorfile")
[ "$nfloor" -eq 1 ] || fail "$floorfile must have exactly one '$tool' line, it has $nfloor"
floor=$(awk -v t="$tool" '$1 == t && NF == 2 { print $2 }' "$floorfile")
case $floor in
	'' | *[!0-9]*) fail "$floorfile: the '$tool' floor must be a single whole number of percent, not '$floor'" ;;
esac
# Any other line naming the tool: "<tool> <directory> <N>", exactly.
bad=$(awk -v t="$tool" '$1 == t && NF != 2 && NF != 3 { print; exit }' "$floorfile")
[ -z "$bad" ] || fail "$floorfile: malformed line '$bad' (want '$tool <directory> <N>')"
bad=$(awk -v t="$tool" '$1 == t && NF == 3 && $3 !~ /^[0-9]+$/ { print; exit }' "$floorfile")
[ -z "$bad" ] || fail "$floorfile: the floor of '$bad' must be a whole number of percent"
dupe=$(awk -v t="$tool" '$1 == t && NF == 3 { if (seen[$2]++) { print $2; exit } }' "$floorfile")
[ -z "$dupe" ] || fail "$floorfile: the directory '$dupe' has two '$tool' lines"

[ "$floor_only" -eq 0 ] || exit 0

# The report is read strictly (FIX305). A "/**" row is exactly
# "<dir>/** <lines> <covered> NN.NN%" and the last line is exactly
# "TOTAL NN.NN% of <lines> lines (<covered> covered)": whole numbers, covered
# not above lines, a percent in 0..100 with two decimals. Anything else
# fails, naming the line, so a column added to a row cannot read as 7900%.
bad=$(awk '
	function isnum(x) { return x ~ /^[0-9]+$/ }
	function ispct(x) { return x ~ /^[0-9]+\.[0-9][0-9]%$/ && x + 0 <= 100 }
	$1 ~ /\/\*\*$/ { if (NF != 4 || !isnum($2) || !isnum($3) || !ispct($4) || $3 + 0 > $2 + 0) { bad = 1; print; exit } }
	$1 == "TOTAL" { n++; c = $6; sub(/^\(/, "", c)
		if (NF != 7 || !ispct($2) || $3 != "of" || !isnum($4) || $5 != "lines" || !isnum(c) || $7 != "covered)" || c + 0 > $4 + 0) { bad = 1; print; exit } }
	END { if (!n && !bad) print "(no TOTAL line)" }' "$report")
[ -z "$bad" ] || fail "$report: malformed report line '$bad' (want '<dir>/** <lines> <covered> NN.NN%' or 'TOTAL NN.NN% of N lines (N covered)')"

# verdict <lines> <covered> <floor>: prints nolines (0 lines: nothing was
# measured, a plain refusal), fail, ratchet2 (two or more
# whole points above the floor), ratchet1 or ok. It compares the counts,
# never the rounded percent: covered * 100 against floor * lines.
verdict() {
	awk -v l="$1" -v c="$2" -v f="$3" 'BEGIN {
		if (l == 0) print "nolines"
		else if (c * 100 < f * l) print "fail"
		else if (c * 100 >= (f + 2) * l) print "ratchet2"
		else if (c * 100 >= (f + 1) * l) print "ratchet1"
		else print "ok" }'
}
# show <lines> <covered>: the unrounded percent, three decimals, with the counts.
show() {
	awk -v l="$1" -v c="$2" 'BEGIN { printf "%.3f%% (%d/%d lines)", l ? 100 * c / l : 0, c, l }'
}
whole() {
	awk -v l="$1" -v c="$2" 'BEGIN { print l ? int(c * 100 / l) : 0 }'
}

# Per-directory floors (a directory with no line is not checked). The
# directory must be a top-level row of the report: a typo fails closed.
rc=0
dirs=$(awk -v t="$tool" '$1 == t && NF == 3 { print $2 ":" $3 }' "$floorfile")
for entry in $dirs; do
	d=${entry%:*}
	f=${entry##*:}
	m=$(awk -v d="$d/**" '$1 == d { print $2, $3 }' "$report")
	if [ -z "$m" ]; then
		echo "coverage: FAIL: $floorfile names the directory '$d' ($tool), which this run did not measure" >&2
		rc=1
		continue
	fi
	# shellcheck disable=SC2086
	set -- $m
	v=$(verdict "$1" "$2" "$f")
	case $v in
		nolines)
			echo "coverage: FAIL: $d has 0 lines in the report ($tool): nothing was measured" >&2
			rc=1 ;;
		fail)
			echo "coverage: FAIL: $d $(show "$1" "$2") is below the floor of $f% ($tool) in $floorfile" >&2
			rc=1 ;;
		ratchet2)
			echo "coverage: FAIL: $d $(show "$1" "$2") ($tool) is two or more whole percent above the floor of $f%: set the '$tool $d' line in $floorfile to $(whole "$1" "$2")" >&2
			rc=1 ;;
		ratchet1)
			echo "coverage: RATCHET: $d measured $(show "$1" "$2") ($tool) is at least one whole percent above the floor of $f%"
			echo "coverage:   set the '$tool $d' line in $floorfile to $(whole "$1" "$2")" ;;
	esac
done

# The TOTAL line: lines and covered.
# shellcheck disable=SC2046
set -- $(awk '$1 == "TOTAL" { c = $6; sub(/^\(/, "", c); print $4, c }' "$report")
tl=$1
tc=$2
v=$(verdict "$tl" "$tc" "$floor")
case $v in
	nolines)
		echo "coverage: FAIL: total has 0 lines in the report ($tool): nothing was measured" >&2
		exit 1 ;;
	fail)
		echo "coverage: FAIL: total $(show "$tl" "$tc") is below the floor of $floor% ($tool) in $floorfile" >&2
		exit 1 ;;
	ratchet2)
		echo "coverage: FAIL: total $(show "$tl" "$tc") ($tool) is two or more whole percent above the floor of $floor%: set the '$tool' line in $floorfile to $(whole "$tl" "$tc")" >&2
		rc=1 ;;
esac
[ "$rc" -eq 0 ] || exit 1

# The same on every platform and for both tools: CI logs show this line,
# and on Linux it is the only way to learn the gcov value.
if [ "$v" = ratchet1 ]; then
	echo "coverage: RATCHET: measured total $(show "$tl" "$tc") ($tool) is at least one whole percent above the floor of $floor%"
	echo "coverage:   set the '$tool' line in $floorfile to $(whole "$tl" "$tc")"
fi

echo "coverage: ok ($(show "$tl" "$tc") >= floor $floor%, $tool)"
