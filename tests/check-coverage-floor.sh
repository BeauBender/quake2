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
run "directory at floor" 0 'llvm-cov 33' 'llvm-cov src/common 50'
run "directory above floor (ratchet hint)" 0 'llvm-cov 33' 'llvm-cov src/server 48'
run "directory below floor" 1 'llvm-cov 33' 'llvm-cov src/common 51'
run "unknown directory" 1 'llvm-cov 33' 'llvm-cov src/commmon 10'
run "gcov directory lines are not checked" 0 'llvm-cov 33' 'gcov 25' 'gcov src/nowhere 99'
run "non-numeric directory floor" 1 'llvm-cov 33' 'llvm-cov src/common x'
run "duplicate directory line" 1 'llvm-cov 33' 'llvm-cov src/common 10' 'llvm-cov src/common 11'
run "missing total line" 1 'llvm-cov src/common 10'

# The message names the directory, the measured value and the floor.
printf '%s\n' 'llvm-cov 33' 'llvm-cov src/common 51' > "${T:?}/floor"
sh scripts/coverage-check.sh "${T:?}/floor" llvm-cov "${T:?}/report" > "${T:?}/out" 2>&1 || true
grep -q 'src/common 50.80% is below the floor of 51%' "${T:?}/out" || { echo "FAIL: message" >&2; cat "${T:?}/out" >&2; bad=1; }

# The repository's own floor file parses against the sample report's tool.
sh scripts/coverage-check.sh scripts/coverage-floor llvm-cov "${T:?}/report" > "${T:?}/out" 2>&1 || true
grep -q "must have exactly one\|must be a single\|malformed" "${T:?}/out" && { echo "FAIL: scripts/coverage-floor is malformed" >&2; cat "${T:?}/out" >&2; bad=1; }

[ "$bad" -eq 0 ] || exit 1
echo "check-coverage-floor: ok"
