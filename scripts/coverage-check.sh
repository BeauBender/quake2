#!/bin/sh
# The floor check of scripts/coverage.sh, split out so tests/check-coverage-floor.sh
# can run it on sample files. Usage: coverage-check.sh <floorfile> <tool> <report>
# <report> is the report scripts/coverage.sh prints (the "by top-level
# directory" rows end in "/**"; a row of each file with a floor of its own and
# the "TOTAL" row follow them).
# With --floor-only (usage: coverage-check.sh --floor-only <floorfile> <tool>)
# only the floor file is validated and no report is read, so scripts/coverage.sh
# can reject a malformed floor file before its full instrumented build.
# Exit 1 on a floor below which the measurement fell, on an llvm-cov floor two
# points or more below the measurement, on a report row that coverage.sh does
# not print and on a malformed floor file; the floor file format is documented
# in scripts/coverage-floor, and what an author does then in
# doc/085_unittests.md, "Coverage".
set -eu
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

# Read the floor file, valid by now, and then the report. The floors compare
# the lines, not the printed percent, which is rounded: 806 of 4243 lines
# print as 19.00% and are below 19%.
awk -v tool="$tool" -v floorfile="$floorfile" '
	function fail(text) {
		print "coverage: FAIL: " text > "/dev/stderr"
		failed = 1
	}
	NR == FNR {
		if ($1 == tool) {
			row[++n] = NF == 2 ? "TOTAL" : $2 ~ /\.c$/ ? $2 : $2 "/**"
			floor[n] = $NF
		}
		next
	}
	FNR == 1 && /^  directory +lines +covered +percent$/ { next }
	/^  by top-level directory:$/ { next }
	# Any other line is a row: a name that no row had before, its lines,
	# the covered ones, and the percent that these two give.
	NF != 4 || $1 in lines || $2 !~ /^[0-9]+$/ || $3 !~ /^[0-9]+$/ ||
	$2 + 0 == 0 || $3 + 0 > $2 + 0 || $4 != sprintf("%.2f%%", 100 * $3 / $2) {
		fail("malformed report row \047" $0 "\047 (want what scripts/coverage.sh prints: a name not seen before, its lines, the covered ones, their percent)")
		exit
	}
	{ lines[$1] = $2; covered[$1] = $3; percent[$1] = $4 }
	END {
		if (failed) exit 1
		for (i = 1; i <= n; i++) {
			r = row[i]; f = floor[i]
			name = r; sub(/\/\*\*$/, "", name)
			if (!(r in lines)) {
				fail(floorfile " has a floor for \047" name "\047 (" tool "), which this run did not measure")
				continue
			}
			l = lines[r]; c = covered[r]
			is = name " covers " c " of " l " lines (" percent[r] ")"
			if (100 * c < f * l) {
				fail(is ", below its floor of " f "% (" tool ") in " floorfile)
				below = 1
			}
			# The floor to write: the measured percent rounded down, or one
			# less when it is fewer than ten lines, and less than half a
			# percent, above that. Two runs of the same sources can differ by
			# a few lines, and the next one must pass the new floor too.
			to = int(100 * c / l)
			if (100 * c - to * l < (l < 2000 ? l / 2 : 1000)) to--
			if (to <= f) continue
			line = tool (name == "TOTAL" ? " " : " " name " ")
			todo = "\ncoverage:   in " floorfile " replace \047" line f "\047 with \047" line to "\047"
			# The gcov floor is a guess (the floor file says why), so a
			# gain over it says nothing about the change that is measured.
			if (tool == "llvm-cov" && 100 * c >= (f + 2) * l)
				fail("RATCHET: " is ", two points or more above its floor of " f "%: raise the floor in this change" todo)
			else
				print "coverage: RATCHET: " is ", a point or more above its floor of " f "%" todo
		}
		if (below) print "coverage: what to do below a floor: doc/085_unittests.md, \"Coverage\"" > "/dev/stderr"
		if (failed) exit 1
		print "coverage: ok (total " percent["TOTAL"] ", " tool ")"
	}' "$floorfile" "$report"
