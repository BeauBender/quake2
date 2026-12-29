#!/bin/sh
# Invariant (TASK397): scripts/lane-checks.sh, the command a lane runs before
# its review, chooses, runs and reports what its header says.
#   - each step that a rule names is in this checkout;
#   - in a scratch repository with stand-in checks: a check runs by the time
#     of its last green run, one without a time runs, a slow one of the
#     gate's quick list runs (no such list: status 2), one that is left out is
#     named, as are the gate's builds, "make test" and the steps of rules that
#     do not match; those of them that belong to a changed file, by the map or
#     as the file itself, are named on a line of their own with the command,
#     and no such line is there for a file of none; what a check says it skipped is printed; a rule runs its
#     step, with its argument, for a file that is changed, removed or
#     untracked; without a record every check runs, with a line that says so;
#     a red check gives status 1, its name and its last
#     lines; a rule whose step is gone gives status 2 and runs nothing.
#
# Usage: tests/check-lane-checks.sh
set -eu
export SUPERVISE_LEDGER=/dev/null # what this check starts is no use of the supervisor (TASK232)
cd "$(dirname "$0")/.."
me=check-lane-checks
tmp=$(mktemp -d "${TMPDIR:-/tmp}/lanechecks.XXXXXX")
_ok=0
trap '_rc=$?; rm -rf "${tmp:?}"; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT

if ! scripts/lane-checks.sh --list HEAD > "$tmp/out" 2>&1; then
	cat "$tmp/out"
	echo "$me: scripts/lane-checks.sh does not run in this checkout; is a step of its rules gone?"
	exit 1
fi

t=$tmp/tree
mkdir -p "$t/scripts/bench/core" "$t/tests" "$t/src/client/vid" "$t/src/game" "$t/stuff"
cp scripts/lane-checks.sh scripts/gate-checks.sh scripts/ci-select.sh "$t/scripts/"
cp -R scripts/lib "$t/scripts/lib"
cp scripts/bench/core/common.sh "$t/scripts/bench/core/"
cd "$t"
printf '%s\n' 'fast check-quick.sh' 'mutants check-quick.sh src/*' 'fast check-grant.sh' 'mutants check-grant.sh scripts/lib/grant.c' \
	'harness check-harness.sh scripts/lib/grant.c' 'harness check-harness.sh scripts/lib/outpath.py' \
	'product stuff/*' 'product scripts/test.sh' 'product tests/check-*' > tests/ci-map.txt
printf '%s\n' ran /build/ > .gitignore
echo 'gate_quick="check-quick.sh"' > scripts/test.sh
# each stand-in says in "ran" that it ran, and with what
for n in tests/check-quick.sh tests/check-slow.sh tests/check-fails-fast.sh tests/check-new.sh \
	tests/check-scenario-parsers.sh tests/check-bounded-run.sh tests/check-unit-sanitizers.sh \
	tests/check-static-modules.sh tests/check-sdl-dynapi.sh tests/check-stop-invariants.sh \
	tests/check-wallclock-selftests.sh tests/check-grant.sh tests/check-harness.sh scripts/coverage.sh; do
	printf '#!/bin/sh\necho "${0##*/} $* ${CHECK_QUICK_MUTANTS:-}" >> ran\n' > "$n"
	chmod +x "$n"
done
echo one > src/client/vid/vid.c
echo one > src/game/g.c
echo one > stuff/text
g() { git -c user.name=t -c user.email=t@example.invalid -c commit.gpgsign=false -c core.hooksPath=/dev/null "$@"; }
g init -q .
git config maintenance.auto false
g add -A
g commit -q -m base
slow='"check-grant.sh":359,"check-harness.sh":100,"check-slow.sh":21,"check-sdl-dynapi.sh":200,"check-scenario-parsers.sh":200,"check-bounded-run.sh":200,"check-unit-sanitizers.sh":200,"check-static-modules.sh":200,"check-stop-invariants.sh":200,"check-wallclock-selftests.sh":200'
cat > .git/gate-times.jsonl << EOF
{"v":1,"outcome":"pass","failed":[],"checks":{"check-quick.sh":90,"check-fails-fast.sh":90,$slow}}
{"v":1,"outcome":"fail","failed":["check-fails-fast.sh"],"checks":{"check-quick.sh":20,"check-fails-fast.sh":1}}
EOF

# run <status>: the command against the base; its output in $tmp/out
run() {
	rm -f ran
	: > ran
	rc=0
	BENCH_LOCK=0 scripts/lane-checks.sh HEAD > "$tmp/out" 2>&1 || rc=$?
	[ "$rc" = "$1" ] || bad "status $rc, not $1"
}
bad() {
	cat "$tmp/out" ran
	echo "$me: $case: $1"
	exit 1
}
# ran <line>...: exactly these ran
ran() {
	printf '%s\n' "$@" | LC_ALL=C sort > "$tmp/want"
	LC_ALL=C sort ran | sed 's/ *$//' | cmp -s - "$tmp/want" || bad "not the steps that should run: $*"
}
says() { grep -qF -- "$1" "$tmp/out" || bad "no line with: $1"; }

case="no rule matches"
echo two > stuff/text
run 0
ran 'check-quick.sh  0' 'check-new.sh  0'
says 'runs them: the builds, make test, coverage.sh check-static-modules.sh--full check-'
says 'check-slow.sh (21 s)'
says 'check-grant.sh (359 s)'
! grep -q 'belongs' "$tmp/out" || bad "a check is named for a file that none reads"
says 'check-fails-fast.sh (90 s)'
says 'all 2 passed'

case="a removed file under a rule"
rm src/client/vid/vid.c
run 0
ran 'check-quick.sh  0' 'check-new.sh  0' 'check-scenario-parsers.sh  0' 'check-sdl-dynapi.sh  0' 'coverage.sh  0' 'check-static-modules.sh --full 0'
says 'runs them: the builds, make test, check-'
g checkout -q -- src

case="a change of the game"
echo two > src/game/g.c
run 0
ran 'check-quick.sh  0' 'check-new.sh  0' 'check-unit-sanitizers.sh  0'
g checkout -q -- src

# belong <command>...: the line of the left-out checks of the change is this
belong() { grep -qxF "lane-checks: left out, and a changed file belongs to them; to run them: $1" "$tmp/out" || bad "not named: $1"; }
case="the slow checks of a changed file"
echo >> scripts/lib/grant.c
run 0
belong 'tests/check-grant.sh; tests/check-harness.sh'
ran 'check-quick.sh  0' 'check-new.sh  0'
g checkout -q -- scripts
echo >> scripts/lib/outpath.py
run 0
belong 'tests/check-harness.sh'
g checkout -q -- scripts
echo '# x' >> tests/check-slow.sh
run 0
belong 'tests/check-slow.sh'
g checkout -q -- tests

case="a slow check of the gate's quick list"
echo 'gate_quick="check-quick.sh check-slow.sh"' > scripts/test.sh
run 0
ran 'check-quick.sh  0' 'check-new.sh  0' 'check-slow.sh  0' 'check-bounded-run.sh  0' 'check-wallclock-selftests.sh  0'
echo 'gate_quick=' > scripts/test.sh
run 2
says 'no gate_quick list'
[ ! -s ran ] || bad "a check ran"
g checkout -q -- scripts

case="an untracked file under a rule"
printf '#!/bin/sh\n' > tests/check-zz.sh
chmod +x tests/check-zz.sh
run 0
says 'by a rule: check-stop-invariants.sh'
rm tests/check-zz.sh

case="no record"
mv .git/gate-times.jsonl .git/kept
run 0
says 'no gate record'
says 'all 13 passed'
mv .git/kept .git/gate-times.jsonl

case="a check that skips"
printf '#!/bin/sh\necho "check-quick: skipped: no zz"\necho "check-quick: mutant line-skipped: caught"\n' > tests/check-quick.sh
run 0
says 'check-quick: skipped: no zz'
! grep -q caught "$tmp/out" || bad "a line that is no skip is printed"

case="a red check"
printf '#!/bin/sh\necho the reason\nexit 1\n' > tests/check-quick.sh
run 1
says 'red: check-quick.sh: FAILED (status 1)'
says 'the reason'

case="a rule whose step is gone"
rm scripts/coverage.sh
run 2
says 'a rule names scripts/coverage.sh'
[ ! -s ran ] || bad "a check ran"

echo "$me: ok"
_ok=1
