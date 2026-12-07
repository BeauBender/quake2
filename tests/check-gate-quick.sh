#!/bin/sh
# Invariant (FIX303): the gate runs its quick text checks first, as a stage
# of their own, and stops before the slow checks when one of them fails;
# the set of checks the gate runs is unchanged, only the order.
#
#   list    every word of gate_quick in scripts/test.sh is a check of
#           tests/ (named once, in tests/ci-checks.txt or
#           tests/ci-local-only.txt), no harness check of tests/ci-map.txt
#           (so the gate's selection never leaves one out), and in neither
#           gate_first nor gate_serial (the scheduler refuses that);
#   whole   scripts/test.sh, in a copy of the tree with a scheduler that
#           records what it is given, gives it every tests/check-*.sh of
#           this tree, unchanged, and the quick list in GATE_QUICK;
#   union   the scheduler (scripts/gate-checks.sh) on fake checks, two of
#           them named quick (and a quick name that is no check): every
#           check runs once and is printed once, the quick ones first, and
#           no other check starts before both quick ones have ended; the
#           same with GATE_JOBS=1;
#   red     scripts/test.sh, on a copy of the gate's layout whose checks are
#           fakes (one for each name of its quick and first lists and
#           check-zz.sh), one quick check failing and every other check a
#           90 s sleep: the gate fails inside 60 s, names the failed check,
#           and starts no slow check and no build;
#   overlap a quick name that is also a first name is refused (status 2)
#           before any check runs.
# Then each case is shown failing against a mutant: the red check moved back
# to the slow stage (out of gate_quick), GATE_QUICK left empty, the
# scheduler's stop after a red quick stage dropped, quick checks run twice,
# and the overlap refusal dropped.
#
# Every run here has a wall bound (60 s); a run that outlives it fails its
# case and is stopped (SIGTERM, which the gate and its scheduler pass to
# every check).
#
# Usage: tests/check-gate-quick.sh
set -eu
cd "$(dirname "$0")/.."
me=check-gate-quick
top=$(pwd -P)
tmp=$(mktemp -d "${TMPDIR:-/tmp}/gatequick.XXXXXX")
tmp=$(cd "${tmp:?}" && pwd -P)
_bp=
gq_exit() {
	if [ -n "$_bp" ]; then
		kill -s TERM "$_bp" 2> /dev/null || :
		wait "$_bp" 2> /dev/null || :
	fi
	rm -rf "${tmp:?}"
}
trap gq_exit EXIT
trap 'exit 1' HUP INT TERM
fail=0
quiet=0
TESTSH=$top/scripts/test.sh
SCHED=$top/scripts/gate-checks.sh
say() { [ "$quiet" = 1 ] || echo "$me: $*"; }

# words <var> <file>: the words of the line <var>="..." of <file>
words() { sed -n "s/^$1=\"\\(.*\\)\"\$/\\1/p" "$2"; }

# bounded <secs> <dir> <command>...: runs <command> in the background, its
# output in <dir>/out, and waits for it at most <secs> s; status in rc. With
# slowstop=1, a start event of a slow fake (<dir>/events, "start slow ...")
# ends the wait at once: the slow stage began. A run stopped early gets
# SIGTERM and has rc 124 (bound) or 125 (slow start).
bounded() {
	_bs=$1 _bd=$2
	shift 2
	"$@" > "$_bd/out" 2>&1 &
	_bp=$!
	_be=$(($(date +%s) + _bs))
	rc=
	while kill -0 "$_bp" 2> /dev/null; do
		if [ "${slowstop:-}" = 1 ] && [ -f "$_bd/events" ] && grep -q '^start slow ' "$_bd/events"; then rc=125; break; fi
		if [ "$(date +%s)" -ge "$_be" ]; then rc=124; break; fi
		sleep 0.2 2> /dev/null || sleep 1
	done
	if [ -n "$rc" ]; then
		kill -s TERM "$_bp" 2> /dev/null || :
		wait "$_bp" 2> /dev/null || :
	else
		rc=0
		wait "$_bp" || rc=$?
	fi
	_bp=
}

# fake <file> <kind> <status> [<sleep>]: a fake check that logs its start
# and end to $GQ_EVENTS, sleeps, and exits with <status>
fake() {
	printf '#!/bin/sh\necho "start %s ${0##*/}" >> "$GQ_EVENTS"\nsleep %s\necho "end %s ${0##*/}" >> "$GQ_EVENTS"\necho "output of ${0##*/}"\nexit %s\n' \
		"$2" "${4:-0}" "$2" "$3" > "$1"
	chmod +x "$1"
}

newcase() {
	_nd=$(mktemp -d "$tmp/case.XXXXXX")
	mkdir "$_nd/td"
	printf '%s\n' "$_nd"
}

# ---- list ----------------------------------------------------------------
c_list() {
	_lq=$(words gate_quick "$TESTSH")
	_lf=$(words gate_first "$TESTSH")
	_ls=$(words gate_serial "$TESTSH")
	[ -n "$_lq" ] || { say "list: scripts/test.sh has no gate_quick list"; return 1; }
	_lseen= _lc=0
	for _ln in $_lq; do
		case " $_lseen " in *" $_ln "*) say "list: $_ln is in gate_quick twice"; _lc=1 ;; esac
		_lseen="$_lseen $_ln"
		[ -f "tests/$_ln" ] || { say "list: $_ln is not a check of tests/"; _lc=1; }
		grep -qx "$_ln" tests/ci-checks.txt || grep -q "^$_ln:" tests/ci-local-only.txt ||
			{ say "list: $_ln is in neither tests/ci-checks.txt nor tests/ci-local-only.txt"; _lc=1; }
		if awk -v n="$_ln" '$1 == "harness" && $2 == n { f = 1 } END { exit !f }' tests/ci-map.txt; then
			say "list: $_ln is a harness check (tests/ci-map.txt): the selection may leave it out"
			_lc=1
		fi
		case " $_lf $_ls " in *" $_ln "*) say "list: $_ln is in gate_quick and in gate_first or gate_serial"; _lc=1 ;; esac
	done
	return $_lc
}

# ---- whole ---------------------------------------------------------------
c_whole() {
	_wt=${WHOLE:-$TESTSH}
	d=$(newcase)
	mkdir "$d/tree" "$d/tree/scripts" "$d/tree/tests" "$d/bin"
	cp "$_wt" "$d/tree/scripts/test.sh"
	printf '#!/bin/sh\nexit 0\n' > "$d/bin/make"
	printf '#!/bin/sh\nprintf "quick %%s\\n" "$GATE_QUICK"\nshift 2\nfor t; do printf "%%s\\n" "${t#tests/}"; done\n' > "$d/tree/scripts/gate-checks.sh"
	chmod +x "$d/bin/make" "$d/tree/scripts/gate-checks.sh"
	for _wn in tests/check-*.sh; do : > "$d/tree/$_wn"; done
	bounded 60 "$d" env -u GATE_QUICK -u BENCH_LOCK_ENTRY -u BENCH_LOCK_TOKEN GATE_ALL=1 BENCH_LOCK=0 \
		PATH="$d/bin:$PATH" TMPDIR="$d/td" sh "$d/tree/scripts/test.sh"
	[ "$rc" -eq 0 ] || { say "whole: test.sh on a recording scheduler gave status $rc"; return 1; }
	_wgot=$(grep '^check-' "$d/out" | sort | tr '\n' ' ')
	_wwant=$(cd tests && ls check-*.sh | sort | tr '\n' ' ')
	[ "$_wgot" = "$_wwant" ] || { say "whole: the scheduler was given: $_wgot; the checks are: $_wwant"; return 1; }
	_wq=$(sed -n 's/^quick //p' "$d/out")
	[ "$_wq" = "$(words gate_quick "$TESTSH")" ] || { say "whole: GATE_QUICK was '$_wq', not the gate_quick list"; return 1; }
}

# ---- union ---------------------------------------------------------------
# union_run <jobs>: five fakes, b and d quick (and check-absent.sh, no
# check), all passing
union_run() {
	d=$(newcase)
	for _un in a b c d e; do
		case $_un in b | d) fake "$d/check-$_un.sh" quick 0 1 ;; *) fake "$d/check-$_un.sh" slow 0 0 ;; esac
	done
	bounded 60 "$d" env GATE_JOBS="$1" GATE_QUICK="check-d.sh check-absent.sh check-b.sh" GQ_EVENTS="$d/events" TMPDIR="$d/td" \
		sh "$SCHED" "" "" "$d/check-a.sh" "$d/check-b.sh" "$d/check-c.sh" "$d/check-d.sh" "$d/check-e.sh"
}
c_union() {
	for _uj in 3 1; do
		union_run "$_uj"
		[ "$rc" -eq 0 ] || { say "union: GATE_JOBS=$_uj: the scheduler gave status $rc"; return 1; }
		_ugot=$(sed -n 's/^gate: \(check-[a-z]*\.sh\): ok, [0-9]* s$/\1/p' "$d/out" | tr '\n' ' ')
		[ "$_ugot" = "check-b.sh check-d.sh check-a.sh check-c.sh check-e.sh " ] ||
			{ say "union: GATE_JOBS=$_uj: printed '$_ugot', not each check once, the quick ones first"; return 1; }
		grep -qx 'gate: checks: all 5 passed in [0-9]* s, '"$_uj"' at a time' "$d/out" ||
			{ say "union: GATE_JOBS=$_uj: no 'all 5 passed' line"; return 1; }
		[ "$(grep -c '^output of ' "$d/out")" -eq 5 ] || { say "union: GATE_JOBS=$_uj: not every log printed once"; return 1; }
		# no slow start before both quick ends
		_uq=$(awk '/^end quick /{e++} /^start slow /{if (e < 2) bad = 1} END {print bad + 0}' "$d/events")
		[ "$_uq" = 0 ] || { say "union: GATE_JOBS=$_uj: a slow check started before the quick stage ended"; return 1; }
	done
}

# ---- red -----------------------------------------------------------------
# the copy of the gate's layout: test.sh, the scheduler, the primitive and
# the supervisor it needs, and the fakes
c_red() {
	_rt=${RED:-$TESTSH}
	d=$(newcase)
	mkdir -p "$d/tree/scripts/bench/core" "$d/tree/scripts/lib" "$d/tree/tests" "$d/bin"
	cp "$_rt" "$d/tree/scripts/test.sh"
	cp "${REDSCHED:-$SCHED}" "$d/tree/scripts/gate-checks.sh"
	cp scripts/bench/core/common.sh "$d/tree/scripts/bench/core/common.sh"
	cp scripts/lib/supervise.sh scripts/lib/supervise.c "$d/tree/scripts/lib/"
	chmod +x "$d/tree/scripts/test.sh" "$d/tree/scripts/gate-checks.sh"
	printf '#!/bin/sh\necho "make $*" >> "$GQ_EVENTS"\nexit 0\n' > "$d/bin/make"
	chmod +x "$d/bin/make"
	_rq=$(words gate_quick "$TESTSH")
	for _rn in $_rq; do fake "$d/tree/tests/$_rn" quick 0 0; done
	fake "$d/tree/tests/check-runbook-index.sh" quick 1 0
	for _rn in $(words gate_first "$TESTSH") check-zz.sh; do fake "$d/tree/tests/$_rn" slow 0 90; done
	_r0=$(date +%s)
	slowstop=1
	bounded 60 "$d" env -u GATE_QUICK -u BENCH_LOCK_ENTRY -u BENCH_LOCK_TOKEN GATE_JOBS=3 BENCH_LOCK=0 \
		GQ_EVENTS="$d/events" PATH="$d/bin:$PATH" TMPDIR="$d/td" sh "$d/tree/scripts/test.sh"
	slowstop=
	_rw=$(($(date +%s) - _r0))
	case $rc in
		124) say "red: the gate did not end inside 60 s"; return 1 ;;
		125) say "red: a slow check started after the quick stage failed"; return 1 ;;
		0) say "red: the gate passed with a red quick check"; return 1 ;;
	esac
	grep -q '^gate: check-runbook-index\.sh: FAILED (status 1), ' "$d/out" || { say "red: the failed check is not named FAILED"; return 1; }
	grep -q '^gate: checks: 1 of [0-9]* quick checks FAILED in [0-9]* s, 3 at a time: check-runbook-index\.sh; the other [0-9]* checks were not started$' "$d/out" ||
		{ say "red: no line that names the failed quick check and the checks not started"; return 1; }
	if grep -q -e '^start slow ' -e '^make ' "$d/events"; then say "red: a slow check or a build started"; return 1; fi
	say "red: the gate failed in $_rw s, naming check-runbook-index.sh" > /dev/null
	RED_WALL=$_rw
}

# ---- overlap -------------------------------------------------------------
c_overlap() {
	d=$(newcase)
	fake "$d/check-a.sh" slow 0 0
	fake "$d/check-b.sh" slow 0 0
	bounded 60 "$d" env GATE_JOBS=2 GATE_QUICK="check-a.sh" GQ_EVENTS="$d/events" TMPDIR="$d/td" \
		sh "$SCHED" "" "check-a.sh" "$d/check-a.sh" "$d/check-b.sh"
	[ "$rc" -eq 2 ] && [ ! -f "$d/events" ] || { say "overlap: a name in the quick and the first list gave status $rc"; return 1; }
}

RED_WALL=
for c in list whole union red overlap; do
	if "c_$c"; then echo "  ok   $c"; else echo "  FAIL $c"; fail=1; fi
done
[ -z "$RED_WALL" ] || echo "$me: red: the gate failed in $RED_WALL s with a red quick check beside 90 s slow ones"

# mutants: lit <file> <old> <new>: <file> with the one line holding <old>
# changed (fails unless exactly one line holds it)
lit() {
	awk -v o="$2" -v n="$3" '
		{ p = index($0, o); if (p) { c++; $0 = substr($0, 1, p - 1) n substr($0, p + length(o)) } print }
		END { exit c != 1 }' "$1"
}
mutants=0
# a scheduler's copy runs beside the primitive and the supervisor it sources
mkdir -p "$tmp/sv/bench/core" "$tmp/sv/lib"
cp scripts/bench/core/common.sh "$tmp/sv/bench/core/common.sh"
cp scripts/lib/supervise.sh scripts/lib/supervise.c "$tmp/sv/lib/"
# mutant <name> <case> <var> <file> <old> <new>: the case, run with <var>
# naming the mutated copy of <file>, must fail
mutant() {
	_mf=$tmp/sv/mutant-$1.sh
	lit "$4" "$5" "$6" > "$_mf" || { echo "$me: mutant $1 does not apply"; fail=1; return 0; }
	if (eval "$3=\$_mf"; "c_$2") > "$tmp/mout" 2>&1; then
		echo "$me: mutant $1 was not caught by case $2"
		fail=1
	else
		mutants=$((mutants + 1))
		echo "  caught $1 ($2): $(head -n 1 "$tmp/mout" | sed "s/^$me: //")"
	fi
}
mutant moved-to-slow red RED "$TESTSH" 'gate_quick="check-runbook-index.sh ' 'gate_quick="'
mutant quick-unset red RED "$TESTSH" 'GATE_QUICK=$gate_quick' 'GATE_QUICK='
mutant no-stop red REDSCHED "$SCHED" '		if [ "$_gnf" -ne 0 ]; then' '		if false; then'
mutant quick-twice union SCHED "$SCHED" '		if gate_in "$_gquick" "${_gc##*/}"; then continue; fi' '		:'
mutant overlap-allowed overlap SCHED "$SCHED" '		if gate_in "$_gserial $_gfirst" "$_gw"; then' '		if false; then'
mutant whole-subset whole WHOLE "$TESTSH" 'GATE_QUICK=$gate_quick' 'GATE_QUICK="$gate_quick check-x.sh"'

if [ "$fail" -ne 0 ]; then
	echo "$me: FAILED"
	exit 1
fi
echo "$me: ok (list, whole, union, red, overlap; $mutants mutants caught)"
