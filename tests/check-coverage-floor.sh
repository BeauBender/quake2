#!/bin/sh
# Invariant: scripts/coverage-check.sh (the floor check of scripts/coverage.sh,
# TASK304) fails below a total or per-directory floor, passes at a floor,
# fails closed on a floor line naming a directory the run did not measure,
# and still accepts the old one-line-per-tool floor file.
#
# Usage: tests/check-coverage-floor.sh
set -eu
cd "$(dirname "$0")/.."

T=$(mktemp -d "${TMPDIR:-/tmp}/cov-floor.XXXXXX")
trap 'rm -rf "${T:?}"' EXIT INT TERM

printf '%s\n' \
	'Line coverage of the code linked into the unit-test binary (llvm-cov):' \
	'  directory                       lines  covered  percent' \
	'  src/common                       1000      500   50.00%' \
	'  by top-level directory:' \
	'  src/common/**                    1000      500   50.80%' \
	'  src/server/**                     400      200   50.00%' \
	'TOTAL 50.57% of 1400 lines' > "${T:?}/report"

bad=0
# run <name> <want: 0|1> <floor lines...>
run() {
	name=$1
	want=$2
	shift 2
	printf '%s\n' "$@" > "${T:?}/floor"
	got=0
	sh scripts/coverage-check.sh "${T:?}/floor" llvm-cov "${T:?}/report" > "${T:?}/out" 2>&1 || got=1
	if [ "$got" != "$want" ]; then
		echo "FAIL: $name: exit $got, want $want" >&2
		cat "${T:?}/out" >&2
		bad=1
	fi
}

run "old one-line file" 0 'llvm-cov 33' 'gcov 25'
run "total below floor" 1 'llvm-cov 51'
run "directory exactly at floor" 0 'llvm-cov 33' 'llvm-cov src/server 50'
run "directory above floor (ratchet hint)" 0 'llvm-cov 33' 'llvm-cov src/common 49'
run "directory below floor" 1 'llvm-cov 33' 'llvm-cov src/common 51'
run "unknown directory (floor 0)" 1 'llvm-cov 33' 'llvm-cov src/commmon 0'
run "gcov directory lines are not checked" 0 'llvm-cov 33' 'gcov 25' 'gcov src/nowhere 99'
run "non-numeric directory floor" 1 'llvm-cov 33' 'llvm-cov src/common x'
run "duplicate directory line" 1 'llvm-cov 33' 'llvm-cov src/common 10' 'llvm-cov src/common 11'
run "four-field directory line" 1 'llvm-cov 33' 'llvm-cov src/common 49 extra'
run "unknown tool line" 1 'llvm-cov 33' 'llvn-cov src/common 49'
run "missing total line" 1 'llvm-cov src/common 10'

# Totals exactly at the floor pass; the RATCHET line text is printed above it.
printf '%s\n' 'TOTAL 50.00% of 1400 lines' > "${T:?}/report-at"
printf '%s\n' 'llvm-cov 50' > "${T:?}/floor"
sh scripts/coverage-check.sh "${T:?}/floor" llvm-cov "${T:?}/report-at" > "${T:?}/out" 2>&1 || { echo "FAIL: total exactly at floor" >&2; cat "${T:?}/out" >&2; bad=1; }
grep -q RATCHET "${T:?}/out" && { echo "FAIL: RATCHET printed for a total exactly at floor" >&2; cat "${T:?}/out" >&2; bad=1; }
printf '%s\n' 'llvm-cov 33' 'llvm-cov src/server 50' > "${T:?}/floor"
sh scripts/coverage-check.sh "${T:?}/floor" llvm-cov "${T:?}/report" > "${T:?}/out" 2>&1 || true
grep -q 'RATCHET: src/server' "${T:?}/out" && { echo "FAIL: RATCHET printed for a directory exactly at floor" >&2; cat "${T:?}/out" >&2; bad=1; }
printf '%s\n' 'llvm-cov 33' 'llvm-cov src/common 49' > "${T:?}/floor"
sh scripts/coverage-check.sh "${T:?}/floor" llvm-cov "${T:?}/report" > "${T:?}/out" 2>&1 || true
grep -q "RATCHET: src/common measured 50.80% (llvm-cov) is at least one whole percent above the floor of 49%" "${T:?}/out" || { echo "FAIL: ratchet text" >&2; cat "${T:?}/out" >&2; bad=1; }
printf '%s\n' 'llvm-cov 33' 'llvm-cov src/commmon 0' > "${T:?}/floor"
sh scripts/coverage-check.sh "${T:?}/floor" llvm-cov "${T:?}/report" > "${T:?}/out" 2>&1 || true
grep -q 'did not measure' "${T:?}/out" || { echo "FAIL: unknown directory message" >&2; cat "${T:?}/out" >&2; bad=1; }

# An unknown tool line fails --floor-only for either tool.
printf '%s\n' 'llvm-cov 33' 'gcov 25' 'llvn-cov src/common 49' > "${T:?}/floor"
for tl in llvm-cov gcov; do
	if sh scripts/coverage-check.sh --floor-only "${T:?}/floor" "$tl" > "${T:?}/out" 2>&1; then echo "FAIL: --floor-only ($tl) accepted an unknown tool line" >&2; bad=1; fi
done
printf '%s\n' 'llvm-cov 33' 'gcov 25' 'gcov src/common 1 2' > "${T:?}/floor"
if sh scripts/coverage-check.sh --floor-only "${T:?}/floor" gcov > "${T:?}/out" 2>&1; then echo "FAIL: --floor-only gcov accepted a malformed gcov line" >&2; bad=1; fi

# --floor-only reads no report: a good file passes, a malformed one fails.
printf '%s\n' '# comment' '' 'llvm-cov 33' 'llvm-cov src/common 49' > "${T:?}/floor"
sh scripts/coverage-check.sh --floor-only "${T:?}/floor" llvm-cov > "${T:?}/out" 2>&1 || { echo "FAIL: --floor-only good file" >&2; cat "${T:?}/out" >&2; bad=1; }
printf '%s\n' 'llvm-cov 33' 'llvm-cov src/common x' > "${T:?}/floor"
if sh scripts/coverage-check.sh --floor-only "${T:?}/floor" llvm-cov > "${T:?}/out" 2>&1; then echo "FAIL: --floor-only accepted a malformed file" >&2; bad=1; fi
grep -q 'whole number' "${T:?}/out" || { echo "FAIL: --floor-only message" >&2; cat "${T:?}/out" >&2; bad=1; }
grep -q -- '--floor-only' scripts/coverage.sh || { echo "FAIL: scripts/coverage.sh does not validate the floor file before the build" >&2; bad=1; }

# The message names the directory, the measured value and the floor.
printf '%s\n' 'llvm-cov 33' 'llvm-cov src/common 51' > "${T:?}/floor"
sh scripts/coverage-check.sh "${T:?}/floor" llvm-cov "${T:?}/report" > "${T:?}/out" 2>&1 || true
grep -q 'src/common 50.80% is below the floor of 51%' "${T:?}/out" || { echo "FAIL: message" >&2; cat "${T:?}/out" >&2; bad=1; }

# The repository's own floor file parses against the sample report's tool.
for tl in llvm-cov gcov; do
	sh scripts/coverage-check.sh --floor-only scripts/coverage-floor "$tl" > "${T:?}/out" 2>&1 || { echo "FAIL: scripts/coverage-floor does not validate for $tl" >&2; cat "${T:?}/out" >&2; bad=1; }
done

[ "$bad" -eq 0 ] || exit 1
echo "check-coverage-floor: ok"
