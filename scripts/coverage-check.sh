#!/bin/sh
# The floor check of scripts/coverage.sh, split out so tests/check-coverage-floor.sh
# can run it on sample files. Usage: coverage-check.sh <floorfile> <tool> <report>
# <report> is the report scripts/coverage.sh prints (the "by top-level
# directory" rows end in "/**"; the last line is "TOTAL <pct>% of <n> lines").
# With --floor-only (usage: coverage-check.sh --floor-only <floorfile> <tool>)
# only the floor file is validated and no report is read, so scripts/coverage.sh
# can reject a malformed floor file before its full instrumented build.
# Exit 1 on a floor below which the measurement fell or on a malformed floor
# file; the floor file format is documented in scripts/coverage-floor.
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

total=$(awk '/^TOTAL/ { sub(/%/, "", $2); print $2 }' "$report")
[ -n "$total" ] || fail "no TOTAL line in $report"

# Per-directory floors (a directory with no line is not checked). The
# directory must be a top-level row of the report: a typo fails closed.
rc=0
dirs=$(awk -v t="$tool" '$1 == t && NF == 3 { print $2 ":" $3 }' "$floorfile")
for entry in $dirs; do
	d=${entry%:*}
	f=${entry##*:}
	m=$(awk -v d="$d/**" '$1 == d { sub(/%$/, "", $4); print $4 }' "$report")
	if [ -z "$m" ]; then
		echo "coverage: FAIL: $floorfile names the directory '$d' ($tool), which this run did not measure" >&2
		rc=1
	elif awk -v t="$m" -v f="$f" 'BEGIN { exit !(t + 0 < f + 0) }'; then
		echo "coverage: FAIL: $d $m% is below the floor of $f% ($tool) in $floorfile" >&2
		rc=1
	elif awk -v t="$m" -v f="$f" 'BEGIN { exit !(int(t + 0) > f + 0) }'; then
		echo "coverage: RATCHET: $d measured $m% ($tool) is at least one whole percent above the floor of $f%"
		echo "coverage:   set the '$tool $d' line in $floorfile to $(awk -v t="$m" 'BEGIN { print int(t + 0) }')"
	fi
done

if awk -v t="$total" -v f="$floor" 'BEGIN { exit !(t + 0 < f + 0) }'; then
	echo "coverage: FAIL: total $total% is below the floor of $floor% ($tool) in $floorfile" >&2
	exit 1
fi
[ "$rc" -eq 0 ] || exit 1

# The same on every platform and for both tools: CI logs show this line,
# and on Linux it is the only way to learn the gcov value.
if awk -v t="$total" -v f="$floor" 'BEGIN { exit !(int(t + 0) > f + 0) }'; then
	echo "coverage: RATCHET: measured total $total% ($tool) is at least one whole percent above the floor of $floor%"
	echo "coverage:   set the '$tool' line in $floorfile to $(awk -v t="$total" 'BEGIN { print int(t + 0) }')"
fi

echo "coverage: ok ($total% >= floor $floor%, $tool)"
