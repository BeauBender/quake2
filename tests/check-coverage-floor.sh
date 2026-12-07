#!/bin/sh
# Invariant: scripts/coverage-check.sh (the floor check of scripts/coverage.sh,
# TASK304, FIX305) fails below a total or per-directory floor, passes at a
# floor, fails closed on a floor line naming a directory the run did not
# measure, still accepts the old one-line-per-tool floor file, compares the
# unrounded covered/total counts and not the printed percent, refuses a
# report row that is not "<dir>/** N N NN.NN%", fails a measurement two or
# more whole percent above its floor, and the repository's floor file holds
# the untrusted-input directory src/client. The sample reports are made by
# scripts/coverage-report.awk, the report code of scripts/coverage.sh, so a
# format change in one breaks the other. Each rule has a mutant of the check
# (or of the floor file) that this self-test must see fail.
#
# Usage: tests/check-coverage-floor.sh
set -eu
cd "$(dirname "$0")/.."

T=$(mktemp -d "${TMPDIR:-/tmp}/cov-floor.XXXXXX")
trap 'rm -rf "${T:?}"' EXIT INT TERM

# mk <file> <summary lines...>: the report scripts/coverage.sh prints for a
# per-file summary "<path> <lines> <missed>".
mk() {
	out=$1
	shift
	printf '%s\n' "$@" > "${T:?}/summary"
	awk -f scripts/coverage-report.awk "${T:?}/summary" > "$out"
}
# 1000 lines 50.80% in src/common, 400 lines 50.00% in src/server: total 50.57%.
mk "${T:?}/report" 'src/common/a.c 1000 492' 'src/server/a.c 400 200'
# src/server 806/4243 = 18.996% prints 19.00%; the total is 25.06%.
mk "${T:?}/report-round" 'src/common/a.c 1000 492' 'src/server/a.c 4243 3437'
grep -q 'src/server/\*\* *4243 *806 *19.00%' "${T:?}/report-round" || { echo "FAIL: sample report-round is not the rounding case" >&2; cat "${T:?}/report-round" >&2; exit 1; }
# Hand-damaged copies of the sample: an extra column, 7900%, a percent that
# is not NN.NN, a total with an extra column.
sed 's|^\(  src/common/\*\* .*\)$|\1 1|' "${T:?}/report" > "${T:?}/report-col"
sed 's|508 *50.80%|508 7900.00%|' "${T:?}/report" > "${T:?}/report-7900"
sed 's|508 *50.80%|508 50.8%|' "${T:?}/report" > "${T:?}/report-shape"
sed 's|^\(TOTAL .*\)$|\1 1|' "${T:?}/report" > "${T:?}/report-tot"
for f in report-col report-7900 report-shape report-tot; do
	cmp -s "${T:?}/report" "${T:?}/$f" && { echo "FAIL: sample $f was not damaged" >&2; exit 1; }
done

# cases <checker> <floorfile>: every case against one copy of the check.
# Sets bad=1 and prints on stderr for each failing case.
cases() {
CHK=$1
REPOFLOOR=$2
bad=0
# run <name> <want: 0|1> <floor lines...>
run() {
	name=$1
	want=$2
	shift 2
	printf '%s\n' "$@" > "${T:?}/floor"
	got=0
	sh "$CHK" "${T:?}/floor" llvm-cov "${T:?}/report" > "${T:?}/out" 2>&1 || got=1
	if [ "$got" != "$want" ]; then
		echo "FAIL: $name: exit $got, want $want" >&2
		cat "${T:?}/out" >&2
		bad=1
	fi
}

run "old one-line file" 0 'llvm-cov 50' 'gcov 25'
run "total below floor" 1 'llvm-cov 51'
run "directory exactly at floor" 0 'llvm-cov 50' 'llvm-cov src/server 50'
run "directory above floor (ratchet hint)" 0 'llvm-cov 50' 'llvm-cov src/common 49'
run "directory below floor" 1 'llvm-cov 50' 'llvm-cov src/common 51'
run "unknown directory (floor 0)" 1 'llvm-cov 50' 'llvm-cov src/commmon 0'
run "gcov directory lines are not checked" 0 'llvm-cov 50' 'gcov 25' 'gcov src/nowhere 99'
run "non-numeric directory floor" 1 'llvm-cov 50' 'llvm-cov src/common x'
run "duplicate directory line" 1 'llvm-cov 50' 'llvm-cov src/common 10' 'llvm-cov src/common 11'
run "four-field directory line" 1 'llvm-cov 50' 'llvm-cov src/common 49 extra'
run "unknown tool line" 1 'llvm-cov 50' 'llvn-cov src/common 49'
run "missing total line" 1 'llvm-cov src/common 10'

# Totals exactly at the floor pass; the RATCHET line text is printed above it.
printf '%s\n' 'TOTAL 50.00% of 1400 lines (700 covered)' > "${T:?}/report-at"
printf '%s\n' 'llvm-cov 50' > "${T:?}/floor"
sh "$CHK" "${T:?}/floor" llvm-cov "${T:?}/report-at" > "${T:?}/out" 2>&1 || { echo "FAIL: total exactly at floor" >&2; cat "${T:?}/out" >&2; bad=1; }
grep -q RATCHET "${T:?}/out" && { echo "FAIL: RATCHET printed for a total exactly at floor" >&2; cat "${T:?}/out" >&2; bad=1; }
printf '%s\n' 'llvm-cov 50' 'llvm-cov src/server 50' > "${T:?}/floor"
sh "$CHK" "${T:?}/floor" llvm-cov "${T:?}/report" > "${T:?}/out" 2>&1 || true
grep -q 'RATCHET: src/server' "${T:?}/out" && { echo "FAIL: RATCHET printed for a directory exactly at floor" >&2; cat "${T:?}/out" >&2; bad=1; }
printf '%s\n' 'llvm-cov 50' 'llvm-cov src/common 49' > "${T:?}/floor"
sh "$CHK" "${T:?}/floor" llvm-cov "${T:?}/report" > "${T:?}/out" 2>&1 || true
grep -q "RATCHET: src/common measured 50.800% (508/1000 lines) (llvm-cov) is at least one whole percent above the floor of 49%" "${T:?}/out" || { echo "FAIL: ratchet text" >&2; cat "${T:?}/out" >&2; bad=1; }
printf '%s\n' 'llvm-cov 50' 'llvm-cov src/commmon 0' > "${T:?}/floor"
sh "$CHK" "${T:?}/floor" llvm-cov "${T:?}/report" > "${T:?}/out" 2>&1 || true
grep -q 'did not measure' "${T:?}/out" || { echo "FAIL: unknown directory message" >&2; cat "${T:?}/out" >&2; bad=1; }

# An unknown tool line fails --floor-only for either tool.
printf '%s\n' 'llvm-cov 50' 'gcov 25' 'llvn-cov src/common 49' > "${T:?}/floor"
for tl in llvm-cov gcov; do
	if sh "$CHK" --floor-only "${T:?}/floor" "$tl" > "${T:?}/out" 2>&1; then echo "FAIL: --floor-only ($tl) accepted an unknown tool line" >&2; bad=1; fi
done
printf '%s\n' 'llvm-cov 50' 'gcov 25' 'gcov src/common 1 2' > "${T:?}/floor"
if sh "$CHK" --floor-only "${T:?}/floor" gcov > "${T:?}/out" 2>&1; then echo "FAIL: --floor-only gcov accepted a malformed gcov line" >&2; bad=1; fi

# --floor-only reads no report: a good file passes, a malformed one fails.
printf '%s\n' '# comment' '' 'llvm-cov 50' 'llvm-cov src/common 49' > "${T:?}/floor"
sh "$CHK" --floor-only "${T:?}/floor" llvm-cov > "${T:?}/out" 2>&1 || { echo "FAIL: --floor-only good file" >&2; cat "${T:?}/out" >&2; bad=1; }
printf '%s\n' 'llvm-cov 50' 'llvm-cov src/common x' > "${T:?}/floor"
if sh "$CHK" --floor-only "${T:?}/floor" llvm-cov > "${T:?}/out" 2>&1; then echo "FAIL: --floor-only accepted a malformed file" >&2; bad=1; fi
grep -q 'whole number' "${T:?}/out" || { echo "FAIL: --floor-only message" >&2; cat "${T:?}/out" >&2; bad=1; }
grep -q -- '--floor-only' scripts/coverage.sh || { echo "FAIL: scripts/coverage.sh does not validate the floor file before the build" >&2; bad=1; }

# The message names the directory, the measured value and the floor.
printf '%s\n' 'llvm-cov 50' 'llvm-cov src/common 51' > "${T:?}/floor"
sh "$CHK" "${T:?}/floor" llvm-cov "${T:?}/report" > "${T:?}/out" 2>&1 || true
grep -q 'src/common 50.800% (508/1000 lines) is below the floor of 51%' "${T:?}/out" || { echo "FAIL: message" >&2; cat "${T:?}/out" >&2; bad=1; }


# FIX305. The unrounded compare: 806/4243 = 18.996% prints 19.00% and fails a floor of 19.
run_round() {
	name=$1
	want=$2
	shift 2
	printf '%s\n' "$@" > "${T:?}/floor"
	got=0
	sh "$CHK" "${T:?}/floor" llvm-cov "${T:?}/report-round" > "${T:?}/out" 2>&1 || got=1
	if [ "$got" != "$want" ]; then
		echo "FAIL: $name: exit $got, want $want" >&2
		cat "${T:?}/out" >&2
		bad=1
	fi
}
run_round "unrounded: 18.996% against a floor of 19" 1 'llvm-cov 25' 'llvm-cov src/server 19'
run_round "unrounded: 18.996% against a floor of 18" 0 'llvm-cov 25' 'llvm-cov src/server 18'
# A malformed report row or total is refused and named.
run_report() {
	name=$1
	rep=$2
	printf '%s\n' 'llvm-cov 50' > "${T:?}/floor"
	got=0
	sh "$CHK" "${T:?}/floor" llvm-cov "${T:?}/$rep" > "${T:?}/out" 2>&1 || got=1
	if [ "$got" != 1 ] || ! grep -q 'malformed report line' "${T:?}/out"; then
		echo "FAIL: $name: exit $got, want 1 with a malformed report line" >&2
		cat "${T:?}/out" >&2
		bad=1
	fi
	if grep -q 'no TOTAL line' "${T:?}/out"; then
		echo "FAIL: $name: a malformed row is also reported as a missing TOTAL line" >&2
		cat "${T:?}/out" >&2
		bad=1
	fi
}
run_report "extra column in a row (read as a percent)" report-col
run_report "a percent of 7900%" report-7900
run_report "a percent that is not NN.NN%" report-shape
run_report "an extra column in the total" report-tot
# FIX305 review round 1: the refusals the first five mutants did not pin.
sed 's|508 *50.80%|1508 50.80%|' "${T:?}/report" > "${T:?}/report-rowcov"
sed 's|^TOTAL .*$|TOTAL 7900.00% of 1400 lines (708 covered)|' "${T:?}/report" > "${T:?}/report-totpct"
sed 's|^TOTAL .*$|TOTAL 50.57% of 1400 lines (1708 covered)|' "${T:?}/report" > "${T:?}/report-totcov"
for f in report-rowcov report-totpct report-totcov; do
	cmp -s "${T:?}/report" "${T:?}/$f" && { echo "FAIL: sample $f was not damaged" >&2; bad=1; }
done
run_report "a row with more covered than lines" report-rowcov
run_report "a TOTAL percent of 7900%" report-totpct
run_report "a TOTAL with more covered than lines" report-totcov
# Zero lines: a refusal that names the directory, never a ratchet hint.
mk "${T:?}/report-zero" 'src/common/a.c 0 0' 'src/server/a.c 400 200'
printf '%s\n' 'llvm-cov 50' 'llvm-cov src/common 0' > "${T:?}/floor"
got=0
sh "$CHK" "${T:?}/floor" llvm-cov "${T:?}/report-zero" > "${T:?}/out" 2>&1 || got=1
if [ "$got" != 1 ] || ! grep -q 'src/common has 0 lines' "${T:?}/out" || grep -q 'set the' "${T:?}/out"; then
	echo "FAIL: a floored directory with 0 lines: exit $got, want 1 naming the directory" >&2
	cat "${T:?}/out" >&2
	bad=1
fi
printf '%s\n' 'TOTAL 0.00% of 0 lines (0 covered)' > "${T:?}/report-zerotot"
printf '%s\n' 'llvm-cov 0' > "${T:?}/floor"
got=0
sh "$CHK" "${T:?}/floor" llvm-cov "${T:?}/report-zerotot" > "${T:?}/out" 2>&1 || got=1
if [ "$got" != 1 ] || ! grep -q 'total has 0 lines' "${T:?}/out" || grep -q 'set the' "${T:?}/out"; then
	echo "FAIL: a total with 0 lines: exit $got, want 1 with a clear message" >&2
	cat "${T:?}/out" >&2
	bad=1
fi
# One point above: the RATCHET line and the value to record (508/1400: 50).
printf '%s\n' 'llvm-cov 49' > "${T:?}/floor"
sh "$CHK" "${T:?}/floor" llvm-cov "${T:?}/report" > "${T:?}/out" 2>&1 || true
grep -q 'RATCHET: measured total 50.571% (708/1400 lines)' "${T:?}/out" || { echo "FAIL: the total RATCHET line is not printed" >&2; cat "${T:?}/out" >&2; bad=1; }
grep -q 'to 50$' "${T:?}/out" || { echo "FAIL: the RATCHET line does not advise 50" >&2; cat "${T:?}/out" >&2; bad=1; }
# RATCHET: two whole percent or more above the floor fails, one prints.
run "total two points above the floor" 1 'llvm-cov 48'
run "total one point above the floor" 0 'llvm-cov 49'
run "directory two points above the floor" 1 'llvm-cov 50' 'llvm-cov src/common 48'
printf '%s\n' 'llvm-cov 48' > "${T:?}/floor"
sh "$CHK" "${T:?}/floor" llvm-cov "${T:?}/report" > "${T:?}/out" 2>&1 || true
grep -q 'two or more whole percent above the floor of 48%' "${T:?}/out" || { echo "FAIL: ratchet failure message" >&2; cat "${T:?}/out" >&2; bad=1; }
# The repository's floor file guards the untrusted-input directory.
if ! grep -Eq '^llvm-cov src/client [0-9]+$' "$REPOFLOOR"; then echo "FAIL: $REPOFLOOR has no 'llvm-cov src/client N' line" >&2; bad=1; fi
return 0
}


bad=0
cases scripts/coverage-check.sh scripts/coverage-floor
[ "$bad" -eq 0 ] || exit 1

# mutant <name> <sed script>: a copy of the check with one rule reverted must
# make the cases fail. A sed that changes nothing is itself a failure.
mutant() {
	name=$1
	sed "$2" scripts/coverage-check.sh > "${T:?}/chk-mut.sh"
	if cmp -s scripts/coverage-check.sh "${T:?}/chk-mut.sh"; then
		echo "FAIL: mutant '$name' did not change scripts/coverage-check.sh" >&2
		exit 1
	fi
	cases "${T:?}/chk-mut.sh" scripts/coverage-floor > /dev/null 2>&1
	if [ "$bad" -eq 0 ]; then
		echo "FAIL: mutant '$name' survived" >&2
		exit 1
	fi
	bad=0
}
mutant "compare the printed percent, not the counts" 's/c \* 100 < f \* l/sprintf("%.2f", 100 * c \/ l) + 0 < f/'
mutant "a row may have extra columns" 's/NF != 4 /NF < 4 /'
mutant "a percent above 100 is accepted" 's/ \&\& x + 0 <= 100//'
mutant "a row may have covered above lines" 's/ || \$3 + 0 > \$2 + 0//'
mutant "the TOTAL percent shape is not checked" 's/ || !ispct(\$2) || \$3 != "of"/ || \$3 != "of"/'
mutant "the TOTAL may have covered above lines" 's/ || c + 0 > \$4 + 0//'
mutant "the 0-lines guard is dropped" 's/if (l == 0) print "nolines"; else //; s/if (l == 0) print "nolines"$/if (0) print "nolines"/'
mutant "whole() is off by one" 's/int(c \* 100 \/ l) : 0/int(c * 100 \/ l) + 1 : 0/'
mutant "the total RATCHET line is never printed" 's/if \[ "\$v" = ratchet1 \]/if false/'
mutant "RATCHET only prints" 's/else if (c \* 100 >= (f + 2) \* l) print "ratchet2"/else if (0) print "ratchet2"/'
# The floor-file mutant: the src/client line removed.
grep -v '^llvm-cov src/client ' scripts/coverage-floor > "${T:?}/floor-mut" || true
cmp -s scripts/coverage-floor "${T:?}/floor-mut" && { echo "FAIL: the floor file has no src/client line to remove" >&2; exit 1; }
cases scripts/coverage-check.sh "${T:?}/floor-mut" > /dev/null 2>&1
[ "$bad" -ne 0 ] || { echo "FAIL: mutant 'no src/client floor' survived" >&2; exit 1; }
bad=0
grep -q 'coverage-report.awk' scripts/coverage.sh || { echo "FAIL: scripts/coverage.sh does not print its report with scripts/coverage-report.awk" >&2; exit 1; }

# The repository's own floor file parses against the sample report's tool.
for tl in llvm-cov gcov; do
	sh scripts/coverage-check.sh --floor-only scripts/coverage-floor "$tl" > "${T:?}/out" 2>&1 || { echo "FAIL: scripts/coverage-floor does not validate for $tl" >&2; cat "${T:?}/out" >&2; bad=1; }
done

[ "$bad" -eq 0 ] || exit 1
echo "check-coverage-floor: ok"
