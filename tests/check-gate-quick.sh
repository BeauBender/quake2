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
#   noleak  under a run that has GATE_QUICK set, no check sees it (a fake
#           prints ${GATE_QUICK-unset}; FIX304);
#   nested  scripts/ci-checks.sh, in a copy of the tree with fake checks,
#           run with GATE_QUICK set to a name of its first list: not refused
#           (status 0), no quick stage, and no check sees GATE_QUICK (FIX304);
#   red     scripts/test.sh, on a copy of the gate's layout whose checks are
#           fakes (one for each name of its quick and first lists and
#           check-zz.sh), one quick check failing and every other check a
#           90 s sleep: the gate fails inside 60 s, names the failed check,
#           and starts no slow check and no build;
#   overlap a quick name that is also a first name is refused (status 2)
#           before any check runs.
# The gate's own record (TASK312, scripts/gate-times.sh), each on a copy of
# the gate's layout that is a git repository:
#   rpass   a gate that passes writes one pass line with every field: the
#           per-check seconds, the selection line, head, tree, the loads at
#           start and at end; no check sees GATE_TIMES. It runs with
#           GATE_ALL=1, as for a release: the selection line says so, and no
#           check and no make sees that either (FIX557);
#   rfail   a failed check writes one fail line that names it; a failed
#           build one that names the make; a scheduler that refuses its
#           arguments one that names the step, checks;
#   rterm   SIGTERM while a check runs: status 143 and one signal line; a
#           SIGHUP during that line's write runs the stop path again
#           (status 129) and writes no second line; SIGTERM after a check
#           failed, while another runs: status 143 and one signal line
#           whose failed names exactly that check;
#   rsig    SIGTERM while the selector runs (no trap of the gate's catches
#           it): status 143 and one signal line with status null, also
#           when this check's caller has GATE_ALL=1 (FIX551); a make
#           that SIGTERM kills: status 143 and one signal line with 143;
#   rwatch  under a faked lock, a gate that passes stops the watcher of its
#           parent before it exits: when it writes its record it has no
#           child left but the writer, whose parent is test.sh itself (an
#           event, not a sample: FIX333), and no process outlives it seeing
#           another parent;
#   rrefuse the record's path a FIFO, a symbolic link, a directory or an
#           unwritable file: status 0, one warning line that names no path,
#           nothing written;
#   rtimes  the scheduler with GATE_TIMES a symbolic link or a FIFO: no line
#           written through it or into it;
#   rjson   a check name, a BENCH_LOCK, a step and selection lines holding a
#           quote, a backslash, control bytes (and a byte above 127) give
#           lines that parse (python3; without it, not parsed);
#   rreader scripts/gate-times.sh --since prints the count, median and max
#           per outcome, skips and counts a line it cannot parse, and
#           refuses a malformed --since; the writer refuses what would give
#           a line the reader skips (no wall seconds, no UTC time; a start
#           that is empty, a word, holds a colon, has a leading zero or is
#           after the clock) with one warning that names no path, and the
#           reader takes every line the writer wrote; a record that is a
#           directory: status 1 and a message that names no path;
#   ragain  --since says how often one tree was gated again, a repeat after a
#           green run apart from one after a red or stopped one; a run with
#           uncommitted changes, and an old line, are counted apart;
#   rhdr    the HDR light's GPU probe (FIX438), with a stand-in for the
#           program that asks the GPU (tests/metal/rt_device.m) and one for
#           tests/check-ref-metal.sh. Where the GPU traces rays the gate is
#           red unless the check recorded that the probe ran, with its
#           render stage where the GPU has that; where it does not, green.
#           Either way the gate's last lines and its record hold the one
#           line that says "ran", or "skipped" and why. A question with no
#           answer, or with a line more than one, is red before any check
#           starts, and the real program answers in the form the gate
#           reads. In every row the record names the step that failed (with
#           no directory for the program, mktemp, FIX469), a GATE_HDR_PROBE
#           of the caller's is not read, and nothing is left in TMPDIR
#           (CC="cc -g"). A red gate keeps its status and its record holds
#           the line when standard output is closed, or is a pipe with no
#           reader. A helper that is missing or broken is red too, before
#           any check (FIX469);
#   ralarm  the real rt_device.m, waiting where it asks the driver, ends by
#           its own limit (cut to 1 s) when its caller blocked SIGALRM
#           (FIX469);
#   rfill   the real rt_device.m, on a Mac with a Metal device, has the GPU fill
#           the buffer, waits for it and looks at the byte (TASK413): it fails
#           where the wrong byte is filled, and gets as far as the wait;
#   draws   gate_draws in scripts/test.sh names each check that links Metal
#           (TASK413), and only files of tests/. A check that uses the graphics
#           chip in another way (VideoToolbox, the game, a script that builds a
#           program) is not asked for;
#   rgone   the graphics have stopped (TASK413), with a stand-in for the same
#           program that gives no answer, at the first question or at a later
#           one (after a check that draws failed, or while one runs), or that
#           ignores each signal it can: the gate ends with 3, starts nothing
#           more, and its last line and its record say what to do first. The log
#           of a check seen to have failed before the question is printed, also
#           while one before it still runs. The bound is cut for this, from
#           45 s. A program that no KILL ends cannot be staged: there the
#           supervisor's status, 126, is put in its place, and the program
#           writes to files, so that nobody waits at a pipe. No device, a
#           failure of the question and one of the check itself say nothing
#           of it. SIGTERM while a later question is out ends the gate with
#           status 143, and that program with it. No program and no file is
#           left, and no check sees GATE_ASK;
#   setup   scripts/setup.sh says on every Mac that the Metal compiler is
#           missing where one kernel does not compile, whatever
#           "xcrun -f metal" says, since make needs it (TASK382), and that the
#           gate needs it too where that GPU traces rays, and changes no
#           status; it says nothing of it on another system or without the
#           developer tools, and with a missing or broken helper it still says
#           it for make and wires the hooks (FIX469);
#   rfull   SIGTERM, before a check runs and in the makes, to a gate whose
#           standard output and standard error are one full pipe that its
#           reader holds open and does not read: the signal line is written
#           at once, and the gate ends with status 143 when the reader
#           leaves;
#   rleft   a gate that passed keeps status 0, and its pass line, when its
#           reader leaves before the last line.
# Then each case is shown failing against a mutant: the red check moved back
# to the slow stage (out of gate_quick), GATE_QUICK left empty, the
# scheduler's stop after a red quick stage dropped, quick checks run twice,
# the scheduler's unset of GATE_QUICK dropped (quick-leak), scripts/ci-checks.sh's
# unset of GATE_QUICK dropped (nested-leak), and the overlap refusal dropped; and for the record: the fail, signal and
# pass lines dropped, a second writer in the stop path, a signal with no
# trap taken for a fail (the step guard dropped, a killed step counted as a
# fail, the checks step not marked), the watcher left running at the exit,
# the record's writer run from a subshell, a failed write that changes the
# status, GATE_TIMES passed to the checks,
# not written, or taken when it is a link or a FIFO, a link followed, a
# FIFO written, a warning or the reader's refusal that prints the record's
# path, a quote or a control byte left raw, a line with no wall seconds or
# no UTC time written, a malformed --since taken, the reader stopped by
# a bad line, a signal line that leaves out the checks that had failed, and
# the start and the clock checked by one pattern (a colon in the start gets
# through to the arithmetic); and for the HDR GPU probe: a GPU that traces
# rays asks for nothing, or not for the render stage, a question that failed
# taken for its answer, the line left out of the record, the caller's
# GATE_HDR_PROBE kept, either step's name left out of "failed", a PIPE
# that ends the exit trap, the line printed or the probe's directory removed
# before the record is written, a last print that changes the status, and
# rt_device.m blamed for a directory that is missing, and status 0 for a
# helper that cannot be sourced; for the case ralarm,
# SIGALRM left blocked; for rfill, the GPU not asked; for draws and rgone, those
# named draws-* and gone-*; and for setup, the compiler looked up by name, asked
# for on any GPU or before the developer tools, or a status that changes.
#
# Every run here has a wall bound (60 s); a run that outlives it fails its
# case and is stopped (SIGTERM, which the gate and its scheduler pass to
# every check).
#
# Usage: tests/check-gate-quick.sh
set -eu
export SUPERVISE_LEDGER=/dev/null # what this check starts is no use of the supervisor (TASK232)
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
_ok=0
trap '_rc=$?; gq_exit; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
trap 'exit 1' HUP INT TERM
fail=0
quiet=0
TESTSH=$top/scripts/test.sh
SCHED=$top/scripts/gate-checks.sh
RTLIB=$top/scripts/lib/rt-device.sh
SETUP=$top/scripts/setup.sh
RECWRITER=$top/scripts/gate-times.sh
say() { [ "$quiet" = 1 ] || echo "$me: $*"; }

# words <var> <file>: the words of the line <var>="..." of <file>
words() { sed -n "s/^$1=\"\\(.*\\)\"\$/\\1/p" "$2"; }

# lit <file> <old> <new>: <file> with the one line holding <old>
# changed (fails unless exactly one line holds it)
lit() {
	awk -v o="$2" -v n="$3" '
		{ p = index($0, o); if (p) { c++; $0 = substr($0, 1, p - 1) n substr($0, p + length(o)) } print }
		END { exit c != 1 }' "$1"
}

# bounded <secs> <dir> <command>...: runs <command> in the background, its
# output in <dir>/out, its pid in <dir>/pid, and waits for it at most <secs>
# s; status in rc (and, for a run stopped early, its own status in trc). With
# slowstop=1, a start event of a slow fake (<dir>/events, "start slow ...",
# or a line that matches stopre when it is set) ends the wait at once: the
# slow stage began. A run stopped early gets SIGTERM and has rc 124 (bound)
# or 125 (slow start).
bounded() {
	_bs=$1 _bd=$2
	shift 2
	"$@" > "$_bd/out" 2>&1 &
	_bp=$!
	printf '%s\n' "$_bp" > "$_bd/pid"
	_be=$(($(date +%s) + _bs))
	rc=
	while kill -0 "$_bp" 2> /dev/null; do
		if [ "${slowstop:-}" = 1 ] && [ -f "$_bd/events" ] && grep -q "${stopre:-^start slow }" "$_bd/events"; then rc=125; break; fi
		if [ "$(date +%s)" -ge "$_be" ]; then rc=124; break; fi
		sleep 0.2 2> /dev/null || sleep 1
	done
	trc=
	if [ -n "$rc" ]; then
		kill -s TERM "$_bp" 2> /dev/null || :
		trc=0
		wait "$_bp" 2> /dev/null || trc=$?
	else
		rc=0
		wait "$_bp" || rc=$?
	fi
	_bp=
}

# fake <file> <kind> <status> [<sleep>]: a fake check that logs its start
# and end to $GQ_EVENTS, sleeps, and exits with <status>
fake() {
	printf '#!/bin/sh\necho "start %s ${0##*/}" >> "$GQ_EVENTS"\necho "gt ${GATE_TIMES-unset}" >> "$GQ_EVENTS"\necho "ga ${GATE_ALL-unset}" >> "$GQ_EVENTS"\necho "gq ${GATE_QUICK-unset}" >> "$GQ_EVENTS"\necho "gk ${GATE_ASK-unset} ${GATE_DRAWS-unset}" >> "$GQ_EVENTS"\nsleep %s\necho "end %s ${0##*/}" >> "$GQ_EVENTS"\necho "output of ${0##*/}"\nexit %s\n' \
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

# ---- noleak --------------------------------------------------------------
# GATE_QUICK is the scheduler's own: under a run that has it set, no check
# sees it (FIX304)
c_noleak() {
	union_run 3
	[ "$rc" -eq 0 ] || { say "noleak: the scheduler gave status $rc"; return 1; }
	[ "$(grep -c '^gq ' "$d/events")" -eq 5 ] || { say "noleak: not every check recorded GATE_QUICK"; return 1; }
	if grep '^gq ' "$d/events" | grep -vqx 'gq unset'; then say "noleak: a check saw GATE_QUICK"; return 1; fi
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
	cp scripts/lib/supervise.sh scripts/lib/supervise.c scripts/lib/supervise_group.h "$d/tree/scripts/lib/"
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

# ---- nested (FIX304) ----------------------------------------------------
# scripts/ci-checks.sh execs the scheduler: a GATE_QUICK that reached it would
# be read as a quick list (here a name of its first list: refused, status 2)
c_nested() {
	d=$(newcase)
	mkdir -p "$d/tree/scripts/bench/core" "$d/tree/scripts/lib" "$d/tree/tests"
	cp "${CIS:-$top/scripts/ci-checks.sh}" "$d/tree/scripts/ci-checks.sh"
	cp "$SCHED" "$d/tree/scripts/gate-checks.sh"
	cp scripts/bench/core/common.sh "$d/tree/scripts/bench/core/common.sh"
	cp scripts/lib/supervise.sh scripts/lib/supervise.c scripts/lib/supervise_group.h "$d/tree/scripts/lib/"
	chmod +x "$d/tree/scripts/ci-checks.sh" "$d/tree/scripts/gate-checks.sh"
	printf 'check-ci-map.sh\ncheck-b.sh\n' > "$d/tree/tests/ci-checks.txt"
	fake "$d/tree/tests/check-ci-map.sh" slow 0 0
	fake "$d/tree/tests/check-b.sh" slow 0 0
	bounded 60 "$d" env GATE_JOBS=2 GATE_QUICK="check-ci-map.sh" GQ_EVENTS="$d/events" TMPDIR="$d/td" \
		sh "$d/tree/scripts/ci-checks.sh"
	[ "$rc" -eq 0 ] || { say "nested: ci-checks.sh with GATE_QUICK set gave status $rc"; return 1; }
	if grep -q 'quick' "$d/out"; then say "nested: a quick stage ran under ci-checks.sh"; return 1; fi
	[ "$(grep -c '^gq ' "$d/events")" -eq 2 ] || { say "nested: not every check ran"; return 1; }
	if grep '^gq ' "$d/events" | grep -vqx 'gq unset'; then say "nested: a check saw GATE_QUICK"; return 1; fi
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

# ---- the gate's record (TASK312) -----------------------------------------
# rlay [<zz status> [<make status> [<zz sleep>]]]: a copy of the gate's
# layout in $d/tree, a git repository with one commit: test.sh, the
# scheduler, the record's writer (scripts/gate-times.sh), the primitive and
# the supervisor, a passing fake for each name of the first list and
# check-zz.sh (the one "slow" fake: <zz status>, <zz sleep> s); a make that
# logs and exits 0 (<make status> for "server game"; "term": that make
# sends itself SIGTERM, which kills it); a sysctl whose
# vm.loadavg is "{ 1.00 2.00 3.00 }", counted in $d/nload, and which sends
# HUP to the run (its pid in $d/pid) on the second read, the writer's, when
# GQ_HUP is set, and waits there for a line in the FIFO $d/go when there is one
rlay() {
	d=$(newcase)
	mkdir -p "$d/tree/scripts/bench/core" "$d/tree/scripts/lib" "$d/tree/tests" "$d/bin"
	cp "${RTEST:-$TESTSH}" "$d/tree/scripts/test.sh"
	cp "${RSCHED:-$SCHED}" "$d/tree/scripts/gate-checks.sh"
	cp "${RECW:-$RECWRITER}" "$d/tree/scripts/gate-times.sh"
	cp scripts/bench/core/common.sh "$d/tree/scripts/bench/core/common.sh"
	cp scripts/lib/supervise.sh scripts/lib/supervise.c scripts/lib/supervise_group.h "$d/tree/scripts/lib/"
	cp "$RTLIB" "$d/tree/scripts/lib/rt-device.sh"
	chmod +x "$d/tree/scripts/test.sh" "$d/tree/scripts/gate-checks.sh"
	case ${2:-0} in term) _rlm='kill -s TERM $$; exit 1' ;; *) _rlm="exit ${2:-0}" ;; esac
	printf '#!/bin/sh\necho "make $*" >> "$GQ_EVENTS"\necho "ga ${GATE_ALL-unset}" >> "$GQ_EVENTS"\ncase "$*" in *" server game") %s ;; esac\nexit 0\n' "$_rlm" > "$d/bin/make"
	cat > "$d/bin/sysctl" << 'EOF'
#!/bin/sh
case "$*" in
*vm.loadavg*)
	n=$(($(cat "$GQ_DIR/nload" 2> /dev/null || echo 0) + 1))
	echo "$n" > "$GQ_DIR/nload"
	[ "$n" != 2 ] || [ -z "${GQ_HUP:-}" ] || kill -s HUP "$(cat "$GQ_DIR/pid")"
	[ "$n" != 2 ] || [ ! -p "$GQ_DIR/go" ] || read -r _ < "$GQ_DIR/go"
	echo "{ 1.00 2.00 3.00 }"
	exit 0
	;;
esac
exec /usr/sbin/sysctl "$@"
EOF
	chmod +x "$d/bin/make" "$d/bin/sysctl"
	for _rn in $(words gate_first "$TESTSH"); do fake "$d/tree/tests/$_rn" first 0 0; done
	fake "$d/tree/tests/check-zz.sh" slow "${1:-0}" "${3:-0}"
	(cd "$d/tree" && env -u GIT_DIR -u GIT_WORK_TREE -u GIT_INDEX_FILE -u GIT_COMMON_DIR sh -c 'git init -q && git config maintenance.auto false &&
		git add -A && git -c user.name=gq -c user.email=gq@example.invalid -c commit.gpgsign=false \
		-c core.hooksPath=/dev/null commit -q -m layout') > /dev/null 2>&1
	rf=$d/tree/.git/gate-times.jsonl
}

# rsel: rlay with a selector that writes its pid to $d/at, logs its start and
# runs until the gate that started it is gone (30 s at most)
rsel() {
	rlay
	printf '#!/bin/sh\necho $$ > "$GQ_DIR/at"\necho "select $*" >> "$GQ_EVENTS"\ni=0\nwhile [ "$i" -lt 300 ] && kill -0 "$PPID" 2> /dev/null; do sleep 0.1; i=$((i + 1)); done\n' \
		> "$d/tree/scripts/ci-select.sh"
	echo 'harness check-zz.sh tests/check-zz.sh' > "$d/tree/tests/ci-map.txt"
}

# rrun [<name>=<value>...]: test.sh on that layout, bound 60 s (RBOUND), the lock
# off, GATE_JOBS=4, with those settings last. GATE_ALL stays out when a person
# runs this check with it: the copy would not select (FIX551)
rrun() {
	bounded "${RBOUND:-60}" "$d" env -u GATE_QUICK -u BENCH_LOCK_ENTRY -u BENCH_LOCK_TOKEN -u GATE_ALL -u GATE_TIMES -u GIT_DIR \
		-u GIT_WORK_TREE -u GIT_INDEX_FILE -u GIT_COMMON_DIR GATE_JOBS=4 BENCH_LOCK=0 GQ_EVENTS="$d/events" \
		GQ_DIR="$d" PATH="$d/bin:$PATH" TMPDIR="$d/td" "$@" sh "$d/tree/scripts/test.sh"
}

# rjs <lines> <outcome> <status> <failed> [<checks> <selection>]: the record
# $rf holds <lines> lines, each one JSON with every field of the record; the
# last has that outcome, status (null: none), failed checks (joined by |),
# and, given, that many per-check seconds and that first selection line;
# head and tree are the layout's commit and tree, the loads the sysctl's.
# Without python3 only the line count and the outcome are read.
rjs_py='
import json, re, sys
f, n, out, st, failed = sys.argv[1:6]
extra = sys.argv[6:]
data = open(f, "rb").read()
if data and not data.endswith(b"\n"):
    print("the record does not end with a newline"); sys.exit(1)
ls = data.split(b"\n")[:-1] if data else []
if len(ls) != int(n):
    print("%d lines, not %s" % (len(ls), n)); sys.exit(1)
rs = []
for l in ls:
    try:
        rs.append(json.loads(l.decode("ascii")))
    except Exception as e:
        print("a line does not parse: %s" % e); sys.exit(1)
r = rs[-1]
keys = ["v", "ts", "head", "tree", "outcome", "status", "wall_s", "dirty", "failed", "selection",
        "gate_jobs", "bench_lock", "load_start", "load_end", "merge_gate", "checks"]
if sorted(r) != sorted(keys):
    print("fields %s" % sorted(r)); sys.exit(1)
want = {"outcome": out, "status": None if st == "null" else int(st),
        "failed": failed.split("|") if failed else [],
        "load_start": [1.0, 2.0, 3.0], "load_end": [1.0, 2.0, 3.0], "merge_gate": "unknown"}
for k in want:
    if r[k] != want[k]:
        print("%s is %r, not %r" % (k, r[k], want[k])); sys.exit(1)
if not re.match(r"^\d{4}-\d\d-\d\dT\d\d:\d\d:\d\dZ$", r["ts"]) or type(r["wall_s"]) is not int or r["wall_s"] < 0:
    print("ts %r or wall_s %r" % (r["ts"], r["wall_s"])); sys.exit(1)
if extra:
    nck, sel, head, tree = extra
    if len(r["checks"]) != int(nck) or any(type(v) is not int for v in r["checks"].values()):
        print("checks %r" % r["checks"]); sys.exit(1)
    if not r["selection"] or r["selection"][0] != sel:
        print("selection %r" % r["selection"]); sys.exit(1)
    if (r["head"], r["tree"]) != (head, tree):
        print("head %r, tree %r" % (r["head"], r["tree"])); sys.exit(1)
'
rjs() {
	[ -f "$rf" ] || { say "record: no record at all"; return 1; }
	if command -v python3 > /dev/null 2>&1; then
		if [ $# -gt 4 ]; then
			_rjh=$(env -u GIT_DIR -u GIT_WORK_TREE -u GIT_INDEX_FILE -u GIT_COMMON_DIR git -C "$d/tree" rev-parse HEAD)
			_rjt=$(env -u GIT_DIR -u GIT_WORK_TREE -u GIT_INDEX_FILE -u GIT_COMMON_DIR git -C "$d/tree" rev-parse 'HEAD^{tree}')
			_rjm=$(python3 -I -c "$rjs_py" "$rf" "$@" "$_rjh" "$_rjt" 2>&1) || { say "record: $_rjm"; return 1; }
		else
			_rjm=$(python3 -I -c "$rjs_py" "$rf" "$@" 2>&1) || { say "record: $_rjm"; return 1; }
		fi
	else
		[ "$(wc -l < "$rf" | tr -d ' ')" = "$1" ] && grep -q "\"outcome\":\"$2\"" "$rf" ||
			{ say "record: not $1 lines, or no $2 line"; return 1; }
	fi
}

# rpass: a gate that passes writes one pass line: status 0, every check's
# seconds, the selection line it printed, head and tree, the loads read at
# start and at end (two reads); no check sees GATE_TIMES. The gate reads its
# GATE_ALL=1, and none of the 11 checks and 2 makes sees it (FIX557)
c_rpass() {
	rlay
	rrun GATE_ALL=1
	[ "$rc" -eq 0 ] || { say "rpass: the gate gave status $rc"; return 1; }
	rjs 1 pass 0 "" 11 "test.sh: every check runs: GATE_ALL=1" ||
		{ say "rpass: the pass line is wrong"; return 1; }
	[ "$(cat "$d/nload")" = 2 ] || { say "rpass: the load was read $(cat "$d/nload") times, not at start and at end"; return 1; }
	if grep '^gt ' "$d/events" | grep -vqx 'gt unset'; then say "rpass: a check saw GATE_TIMES"; return 1; fi
	[ "$(grep -c '^ga unset$' "$d/events")" -eq 13 ] || { say "rpass: not 11 checks and 2 makes without GATE_ALL: $(grep '^ga ' "$d/events" | sort | uniq -c | tr -s ' \n' ' ')"; return 1; }
}

# rfail: a failed check writes one fail line that names it (status 1); a
# failed build one that names the make (status 2); a scheduler that refuses
# its arguments (a name of the first list that is no check) one that names
# the step, checks (status 2)
c_rfail() {
	rlay 1
	rrun
	[ "$rc" -eq 1 ] || { say "rfail: the gate with a failed check gave status $rc"; return 1; }
	rjs 1 fail 1 check-zz.sh || { say "rfail: the fail line of a failed check is wrong"; return 1; }
	rlay 0 2
	rrun
	[ "$rc" -eq 2 ] || { say "rfail: the gate with a failed build gave status $rc"; return 1; }
	rjs 1 fail 2 "make server game" || { say "rfail: the fail line of a failed build is wrong"; return 1; }
	rlay
	set -- $(words gate_first "$TESTSH")
	rm -f "$d/tree/tests/${1:?}"
	rrun
	[ "$rc" -eq 2 ] || { say "rfail: the gate whose scheduler refused gave status $rc"; return 1; }
	rjs 1 fail 2 checks || { say "rfail: the fail line of a scheduler that refused is wrong"; return 1; }
}

# rterm: SIGTERM while a check runs ends the gate with status 143 (as before
# TASK312) and writes one signal line; a SIGHUP that comes in while that line
# is written runs the stop path again (status 129) and writes no second line
c_rterm() {
	rlay 0 0 90
	slowstop=1
	rrun
	slowstop=
	[ "$rc" -eq 125 ] && [ "$trc" = 143 ] || { say "rterm: SIGTERM: rc $rc, the gate's status ${trc:-none}, not 143"; return 1; }
	rjs 1 signal 143 "" || { say "rterm: the line of a gate ended by SIGTERM is wrong"; return 1; }
	rlay 0 0 90
	slowstop=1
	rrun GQ_HUP=1
	slowstop=
	[ "$rc" -eq 125 ] && [ "$trc" = 129 ] || { say "rterm: SIGHUP in the stop path: the gate's status ${trc:-none}, not 129"; return 1; }
	rjs 1 signal 143 "" || { say "rterm: a SIGHUP in the stop path: not one line"; return 1; }
	# a check that failed before the signal is named in the signal line:
	# the first check of the first list fails at once, and check-zz.sh logs
	# the event the TERM waits for only once the scheduler has recorded
	# that fail (its line in GATE_TIMES, in the run's TMPDIR), then sleeps
	rlay 0 0 90
	set -- $(words gate_first "$TESTSH")
	fake "$d/tree/tests/${1:?}" first 1 0
	printf '%s\n' '#!/bin/sh' 'i=0' \
		'while [ "$i" -lt 300 ] && ! grep -qs "^fail " "$GQ_DIR"/td/gate-times.*; do sleep 0.1; i=$((i + 1)); done' \
		'echo "failed before the term" >> "$GQ_EVENTS"' 'sleep 90' > "$d/tree/tests/check-zz.sh"
	slowstop=1 stopre='^failed before the term$'
	rrun
	slowstop= stopre=
	[ "$rc" -eq 125 ] && [ "$trc" = 143 ] ||
		{ say "rterm: SIGTERM after a failed check: rc $rc, the gate's status ${trc:-none}, not 143"; return 1; }
	rjs 1 signal 143 "$1" || { say "rterm: the signal line does not name the check that failed before the signal"; return 1; }
}

# rsig: a signal that no trap of the gate's catches. SIGTERM while the
# selector runs, before the scheduler starts, ends the gate with status 143
# (as before TASK312) and writes one signal line with status null (bash 3.2
# gives the EXIT trap the status of the command before the signal, 1 there,
# not 143); a make that SIGTERM kills ends it with status 143 and writes one
# signal line with that status, not a fail line
c_rsig() {
	rsel
	slowstop=1 stopre='^select '
	export GATE_ALL=1 # (rrun keeps it out: the selector would not run)
	rrun
	unset GATE_ALL
	slowstop= stopre=
	_rsf=0
	if [ "$rc" -ne 125 ] || [ "$trc" != 143 ]; then
		say "rsig: SIGTERM in the selection: rc $rc, the gate's status ${trc:-none}, not 143"
		_rsf=1
	elif ! rjs 1 signal null ""; then
		say "rsig: the line of a gate ended by SIGTERM in the selection is wrong"
		_rsf=1
	fi
	rlay 0 term
	rrun
	if [ "$rc" -ne 143 ]; then
		say "rsig: a make killed by SIGTERM: the gate's status $rc, not 143"
		_rsf=1
	elif ! rjs 1 signal 143 ""; then
		say "rsig: the line of a gate whose make SIGTERM killed is wrong"
		_rsf=1
	fi
	return "$_rsf"
}

# rwatch: under the lock (faked: BENCH_LOCK_ENTRY=gate with a token, the
# case's shell standing for the lock shell) a gate that passes stops the
# watcher of its parent before it exits, as the lock's EXIT trap did: every
# process that saw test.sh as its parent (ps -o ppid=, through a ps on PATH
# that logs what it printed: the watcher and the scheduler) is gone at
# once, and none of them ever saw another parent. A watcher left running
# sees launchd as its parent on its next poll, within 0.5 s, and exits.
# Those two are samples, and a watcher left running can miss both: if
# test.sh exits and is reaped while the watcher is between its ps calls and
# its kill -0, it exits on that kill -0 with no ps that saw launchd (FIX333).
# So the decision is an event: the record's writer, which gate_exit runs
# after gate_unwatch and while test.sh is still alive (its watcher cannot
# exit then), is a probe that lists test.sh's children before it runs the
# real writer. Any child but the probe is a watcher left running; a probe
# that did not run, or whose listing does not show the probe itself, fails
# the case. The probe also writes its own parent, which must be test.sh:
# a writer run from a subshell (mutant record-in-subshell) would list the
# subshell's children, never the watcher, and make the event vacuous.
rwatch_bad='$1 == "-o" && $2 == "ppid=" && $3 == "-p" && $5 == "->" { if ($6 == p) c[$4] = 1; else if ($6 != "") o[$4] = 1 }'
c_rwatch() {
	rlay 0 0 2
	mv "$d/tree/scripts/gate-times.sh" "$d/tree/scripts/gate-times-real.sh"
	cat > "$d/tree/scripts/gate-times.sh" << 'EOF'
#!/bin/sh
{
	echo "ppid $PPID"
	/bin/ps -ax -o pid=,ppid=,command= 2> /dev/null | awk -v s="$$" -v p="$PPID" '
		$1 == s && $2 == p { me = 1; next }
		$2 == p { print "child " $0 }
		END { if (me) print "self" }'
} > "${GQ_DIR:?}/probe.tmp"
mv "${GQ_DIR:?}/probe.tmp" "${GQ_DIR:?}/probe"
exec sh "${0%/*}/gate-times-real.sh" "$@"
EOF
	cat > "$d/bin/ps" << 'EOF'
#!/bin/sh
o=$(/bin/ps "$@")
s=$?
printf '%s -> %s\n' "$*" "$(printf '%s' "$o" | tr -d ' ')" >> "$GQ_DIR/ps.log"
[ -z "$o" ] || printf '%s\n' "$o"
exit "$s"
EOF
	chmod +x "$d/bin/ps"
	rrun BENCH_LOCK_ENTRY=gate BENCH_LOCK_TOKEN=gq
	[ "$rc" -eq 0 ] || { say "rwatch: the gate under a faked lock gave status $rc"; return 1; }
	rjs 1 pass 0 "" || { say "rwatch: the pass line under a faked lock is wrong"; return 1; }
	_rwp=$(cat "$d/pid")
	[ -f "$d/probe" ] || { say "rwatch: the record step's probe did not run"; return 1; }
	grep -qx "ppid $_rwp" "$d/probe" ||
		{ say "rwatch: the record step's probe was not run by test.sh itself: $(sed -n 's/^ppid //p' "$d/probe")"; return 1; }
	grep -qx self "$d/probe" || { say "rwatch: the record step's probe could not list test.sh's children"; return 1; }
	if grep -q '^child ' "$d/probe"; then
		say "rwatch: test.sh still had a child (the watcher) when it wrote its record: $(sed -n 's/^child  *\([0-9]*\).*/\1/p' "$d/probe" | tr '\n' ' ' | sed 's/ $//')"
		return 1
	fi
	_rwc=$(awk -v p="$_rwp" "$rwatch_bad"' END { for (x in c) print x }' "$d/ps.log")
	[ -n "$_rwc" ] || { say "rwatch: no process asked ps for its parent while the gate ran"; return 1; }
	_rwi=0
	while [ "$_rwi" -lt 30 ]; do
		_rwa=
		for _rwx in $_rwc; do kill -0 "$_rwx" 2> /dev/null && _rwa=1; done
		[ -n "$_rwa" ] || break
		sleep 0.1
		_rwi=$((_rwi + 1))
	done
	[ -z "$_rwa" ] || { say "rwatch: a process that saw test.sh as its parent ran on for 3 s after it"; return 1; }
	if awk -v p="$_rwp" "$rwatch_bad"' END { for (x in o) if (x in c) b = 1; exit !b }' "$d/ps.log"; then
		say "rwatch: the watcher outlived test.sh: it saw another parent"
		return 1
	fi
}

# rrefuse: the record's path a FIFO (with a reader, so a write would not
# block), a symbolic link to a file, a directory, a file that cannot be
# written: the gate passes (status 0), says so in one warning line, and
# writes nothing
c_rrefuse() {
	rlay
	for _rk in fifo link dir ro; do
		rm -rf "${rf:?}" "${d:?}/target"
		: > "$d/target"
		_rr=
		case $_rk in
			fifo) mkfifo "$rf" && { cat "$rf" > "$d/target" & } && _rr=$! ;;
			link) ln -s "$d/target" "$rf" ;;
			dir) mkdir "$rf" ;;
			ro) : > "$rf" && chmod 444 "$rf" ;;
		esac
		rrun
		if [ -n "$_rr" ]; then
			: 9<> "$rf"
			wait "$_rr" 2> /dev/null || :
		fi
		[ "$rc" -eq 0 ] || { say "rrefuse: $_rk: the gate gave status $rc"; return 1; }
		[ "$(grep -c '^gate-times: warning: ' "$d/out")" -eq 1 ] || { say "rrefuse: $_rk: not one warning line"; return 1; }
		if grep '^gate-times: warning: ' "$d/out" | grep -q /; then say "rrefuse: $_rk: the warning names a path"; return 1; fi
		[ ! -s "$d/target" ] || { say "rrefuse: $_rk: the line was written through it"; return 1; }
		case $_rk in
			dir) [ -z "$(ls -A "$rf")" ] || { say "rrefuse: dir: written into"; return 1; } ;;
			ro) [ ! -s "$rf" ] || { say "rrefuse: ro: written"; return 1; } ;;
		esac
	done
	chmod 644 "$rf" 2> /dev/null || :
}

# rtimes: the scheduler takes GATE_TIMES only when it names a regular file
# that is not a symbolic link: a link to a file, and a FIFO (with a reader,
# so a write would not block), get no line, and the run passes
c_rtimes() {
	d=$(newcase)
	fake "$d/check-a.sh" slow 0 0
	: > "$d/target"
	ln -s "$d/target" "$d/link"
	mkfifo "$d/fifo"
	cat "$d/fifo" > "$d/fread" &
	_rtr=$!
	_rtf=0
	for _rtk in link fifo; do
		bounded 60 "$d" env GATE_JOBS=1 GATE_TIMES="$d/$_rtk" GQ_EVENTS="$d/events" TMPDIR="$d/td" \
			sh "$SCHED" "" "" "$d/check-a.sh"
		[ "$rc" -eq 0 ] || { say "rtimes: GATE_TIMES a $_rtk: the scheduler gave status $rc"; _rtf=1; }
	done
	: 9<> "$d/fifo"
	wait "$_rtr" 2> /dev/null || :
	[ "$_rtf" -eq 0 ] || return 1
	[ ! -s "$d/target" ] && [ -L "$d/link" ] || { say "rtimes: GATE_TIMES was written through a link"; return 1; }
	[ ! -s "$d/fread" ] || { say "rtimes: GATE_TIMES was written into a FIFO"; return 1; }
}

# rjson: a failed check whose name holds a quote, a backslash, a tab and a
# control byte, and a BENCH_LOCK with those and a newline, give one line that
# parses, with those values; so does a direct write whose selection lines
# and step hold them and a byte above 127
rjson_py='
import json, os, sys
try:
    r = [json.loads(l.decode("ascii")) for l in open(sys.argv[1], "rb").read().split(b"\n")[:-1]]
except Exception as e:
    print("a line does not parse: %s" % e); sys.exit(1)
if len(r) != 2:
    print("%d lines" % len(r)); sys.exit(1)
if r[0]["failed"] != [os.environ["GQ_WNAME"]] or r[0]["bench_lock"] != os.environ["GQ_WLOCK"]:
    print("gate line: failed %r, bench_lock %r" % (r[0]["failed"], r[0]["bench_lock"])); sys.exit(1)
if r[1]["selection"] != ["sel \"q\" \\ \x02 \xe9", "second"] or r[1]["failed"] != ["check-x\"y\\.sh"]:
    print("direct line: selection %r, failed %r" % (r[1]["selection"], r[1]["failed"])); sys.exit(1)
'
c_rjson() {
	rlay
	_rq=$(printf 'check-q"b\\\tc\001.sh')
	_rv=$(printf 'x"y\\z\001\nw')
	fake "$d/tree/tests/$_rq" first 1 0
	rrun BENCH_LOCK="$_rv"
	[ "$rc" -eq 1 ] || { say "rjson: the gate gave status $rc"; return 1; }
	printf 'fail 3 check-x"y\\.sh\n' > "$d/cks"
	(cd "$d/tree" && env -u GIT_DIR -u GIT_WORK_TREE -u GIT_INDEX_FILE -u GIT_COMMON_DIR \
		sh scripts/gate-times.sh record fail 1 "$(date +%s)" '{ 1.00 2.00 3.00 }' "$d/cks" \
		"$(printf 'st"e\\p\001')" "$(printf 'sel "q" \\ \002 \351\nsecond')") > /dev/null 2>&1 ||
		{ say "rjson: the direct write failed"; return 1; }
	command -v python3 > /dev/null 2>&1 || { say "rjson: no python3, the lines are not parsed" > /dev/null; return 0; }
	_rjm=$(GQ_WNAME=$_rq GQ_WLOCK=$_rv python3 -I -c "$rjson_py" "$rf" 2>&1) || { say "rjson: $_rjm"; return 1; }
}

# rreader: scripts/gate-times.sh --since: count, median and max per outcome
# of the lines at or after the time, every line it cannot parse skipped and
# counted; a malformed --since refused (status 2, nothing printed)
c_rreader() {
	d=$(newcase)
	mkdir "$d/r"
	# (every git here, the reader's too, under the same scrub as rlay: an
	# exported GIT_DIR would point it at the caller's repository)
	env -u GIT_DIR -u GIT_WORK_TREE -u GIT_INDEX_FILE -u GIT_COMMON_DIR git -C "$d/r" init -q
	env -u GIT_DIR -u GIT_WORK_TREE -u GIT_INDEX_FILE -u GIT_COMMON_DIR git -C "$d/r" config maintenance.auto false
	_rp='"head":null,"tree":null,"outcome":"'
	{
		for _rl in 2026-11-30T23:59:59Z:pass:9000 2026-12-01T00:00:00Z:pass:100 2026-12-01T01:00:00Z:pass:300 \
			2026-12-02T01:00:00Z:pass:200 2026-12-02T02:00:00Z:fail:50 2026-12-02T03:00:00Z:fail:70 \
			2026-12-03T03:00:00Z:signal:10 2026-12-03T04:00:00Z:short:3 2026-12-03T05:00:00Z:short:5; do
			_rt=${_rl%%:[a-z]*}
			_ro=${_rl#"$_rt":}
			printf '{"v":1,"ts":"%s",%s%s","status":0,"wall_s":%s,"failed":[]}\n' "$_rt" "$_rp" "${_ro%:*}" "${_ro#*:}"
		done
		echo 'not a record'
		printf '{"v":1,"ts":"2026-12-02T00:00:00Z",%sweird","status":0,"wall_s":5}\n' "$_rp"
	} > "$d/r/.git/gate-times.jsonl"
	_rw='gate-times: since 2026-12-01T00:00:00Z: 8 runs
pass: 3 runs, median 200 s, max 300 s
fail: 2 runs, median 60 s, max 70 s
signal: 1 runs, median 10 s, max 10 s
short: 2 runs, median 4 s, max 5 s
same tree again: 0 trees, 0 runs beyond the first, 0 s: 0 after a green run, 0 s; 0 after a red or stopped one, 0 s
same tree again, not compared: 0 runs with uncommitted changes, 8 unknown (no tree, or no field "dirty")
gate-times: 2 lines skipped: they do not parse'
	_rg=$(cd "$d/r" && env -u GIT_DIR -u GIT_WORK_TREE -u GIT_INDEX_FILE -u GIT_COMMON_DIR sh "${RECW:-$RECWRITER}" --since 2026-12-01 2>&1) ||
		{ say "rreader: status $? on a good --since"; return 1; }
	[ "$_rg" = "$_rw" ] || { say "rreader: printed: $(printf '%s' "$_rg" | tr '\n' '|')"; return 1; }
	for _rs in 2026-13-01 2026-12-01T24:00:00Z 2026-12-1 yesterday '' '2026-12-01 00:00:00'; do
		_rc=0
		_rg=$(cd "$d/r" && env -u GIT_DIR -u GIT_WORK_TREE -u GIT_INDEX_FILE -u GIT_COMMON_DIR sh "${RECW:-$RECWRITER}" --since "$_rs" 2> /dev/null) || _rc=$?
		[ "$_rc" -eq 2 ] && [ -z "$_rg" ] || { say "rreader: --since '$_rs' gave status $_rc"; return 1; }
	done
	_rc=0
	(cd "$d/r" && env -u GIT_DIR -u GIT_WORK_TREE -u GIT_INDEX_FILE -u GIT_COMMON_DIR sh "${RECW:-$RECWRITER}" > /dev/null 2>&1) || _rc=$?
	[ "$_rc" -eq 2 ] || { say "rreader: no --since gave status $_rc"; return 1; }
	# the writer writes no line the reader skips: a start that is not whole
	# seconds (a colon in it too: it must not pass for the separator of a
	# single pattern, and reach the arithmetic) or has a leading zero (read
	# as octal) or is after the clock, or a clock with no UTC time (a date
	# that fails for -u), is refused (status 1, one warning line, no path
	# in it); then the reader takes every line the writer wrote
	mkdir "$d/w" "$d/fbin"
	printf '#!/bin/sh\n[ "$1" != -u ] || exit 1\nexec /bin/date "$@"\n' > "$d/fbin/date"
	chmod +x "$d/fbin/date"
	(cd "$d/w" && env -u GIT_DIR -u GIT_WORK_TREE -u GIT_INDEX_FILE -u GIT_COMMON_DIR sh -c 'git init -q && git config maintenance.auto false') || { say "rreader: no scratch repository"; return 1; }
	_rn=$(date +%s)
	for _rs in empty word colon lead0 future noutc ok ok2; do
		_rp=$PATH
		case $_rs in
			empty) _rt= ;;
			word) _rt=x ;;
			colon) _rt=1:2 ;;
			lead0) _rt=0123 ;;
			future) _rt=$((_rn + 3600)) ;;
			noutc) _rt=$((_rn - 5)) _rp=$d/fbin:$PATH ;;
			ok) _rt=$((_rn - 5)) ;;
			ok2) _rt=$((_rn - 9)) ;;
		esac
		_rc=0
		(cd "$d/w" && env -u GIT_DIR -u GIT_WORK_TREE -u GIT_INDEX_FILE -u GIT_COMMON_DIR PATH="$_rp" \
			sh "${RECW:-$RECWRITER}" record pass 0 "$_rt" '' '' '' sel) > "$d/wout" 2>&1 || _rc=$?
		case $_rs in
			ok*) [ "$_rc" -eq 0 ] || { say "rreader: the writer ($_rs) gave status $_rc"; return 1; } ;;
			*)
				[ "$_rc" -eq 1 ] && [ "$(grep -c '^gate-times: warning: ' "$d/wout")" -eq 1 ] &&
					! grep -q / "$d/wout" ||
					{ say "rreader: the writer ($_rs start) gave status $_rc, not 1 with one warning that names no path"; return 1; }
				;;
		esac
	done
	_rg=$(cd "$d/w" && env -u GIT_DIR -u GIT_WORK_TREE -u GIT_INDEX_FILE -u GIT_COMMON_DIR sh "${RECW:-$RECWRITER}" --since 2000-01-01 2>&1) ||
		{ say "rreader: status $? reading the writer's lines"; return 1; }
	_rl=$(wc -l < "$d/w/.git/gate-times.jsonl" | tr -d ' ')
	printf '%s\n' "$_rg" | grep -qx "gate-times: since 2000-01-01T00:00:00Z: $_rl runs" &&
		printf '%s\n' "$_rg" | grep -qx 'gate-times: 0 lines skipped: they do not parse' && [ "$_rl" -eq 2 ] ||
		{ say "rreader: of the writer's $_rl lines (2 wanted) the reader printed: $(printf '%s' "$_rg" | tr '\n' '|')"; return 1; }
	# a record that is not a regular file: status 1, and the message names
	# no path
	rm -f "$d/w/.git/gate-times.jsonl"
	mkdir "$d/w/.git/gate-times.jsonl"
	_rc=0
	_rg=$(cd "$d/w" && env -u GIT_DIR -u GIT_WORK_TREE -u GIT_INDEX_FILE -u GIT_COMMON_DIR sh "${RECW:-$RECWRITER}" --since 2000-01-01 2>&1) || _rc=$?
	[ "$_rc" -eq 1 ] && [ -n "$_rg" ] && case $_rg in */*) false ;; esac ||
		{ say "rreader: a record that is a directory gave status $_rc: $_rg"; return 1; }
}

# ragain: the writer tells a clean tree from one with an untracked or a changed
# file, then the reader's two lines for hand-made records of
# <tree>:<outcome>:<seconds>:<dirty>, "old" for a line without the field: aa
# twice green (and short), bb red, green, green, cc stopped and once more, dd
# once, ee twice with changes, ff twice in old lines
c_ragain() {
	rlay
	for _rs in clean untracked changed; do
		case $_rs in
			untracked) echo x > "$d/tree/new" ;;
			changed) rm -f "$d/tree/new" && echo x >> "$d/tree/tests/check-zz.sh" ;;
		esac
		(cd "$d/tree" && env -u GIT_DIR -u GIT_WORK_TREE -u GIT_INDEX_FILE -u GIT_COMMON_DIR sh -c \
			'git config status.showUntrackedFiles no && sh scripts/gate-times.sh record pass 0 1 "" "" "" ""') || return 1
	done
	_rg=$(grep -oE '"dirty":[a-z]+' "$rf" | tr '\n' ' ')
	[ "$_rg" = '"dirty":false "dirty":true "dirty":true ' ] || { say "ragain: a clean, an untracked and a changed file: the writer wrote '$_rg'"; return 1; }
	for _rl in aa:pass:1:false bb:fail:2:false aa:pass:10:false dd:pass:4:false bb:pass:20:false ee:pass:5:true \
		bb:fail:100:false aa:short:1000:false ee:pass:6:true cc:signal:7:false cc:pass:200:false ff:pass:8:old ff:pass:9:old; do
		IFS=: read -r _rt _ro _rw _rs << EOF
$_rl
EOF
		case $_rs in old) _rs= ;; *) _rs="\"dirty\":$_rs," ;; esac
		printf '{"v":1,"ts":"2026-12-02T00:00:00Z","head":"0","tree":"%s","outcome":"%s","status":0,"wall_s":%s,%s"failed":[]}\n' "$_rt" "$_ro" "$_rw" "$_rs"
	done > "$rf"
	_rg=$(cd "$d/tree" && env -u GIT_DIR -u GIT_WORK_TREE -u GIT_INDEX_FILE -u GIT_COMMON_DIR sh scripts/gate-times.sh --since 2026-12-01 | grep '^same tree')
	[ "$_rg" = 'same tree again: 3 trees, 5 runs beyond the first, 1330 s: 3 after a green run, 1110 s; 2 after a red or stopped one, 220 s
same tree again, not compared: 2 runs with uncommitted changes, 2 unknown (no tree, or no field "dirty")' ] ||
		{ say "ragain: printed: $(printf '%s' "$_rg" | tr '\n' '|')"; return 1; }
}

# rhdr: per row <the stand-in GPU's answer>|<what the stand-in
# check-ref-metal.sh records>|<the gate's status>|<the gate's line>. "real" is
# tests/metal/rt_device.m itself, whose answer differs by host: a probe that
# ran whole passes on each. "dies" prints the best answer and fails
c_rhdr() {
	while IFS='|' read -r _ha _hw _hs _hl; do
		rlay
		mkdir "$d/tree/tests/metal"
		: > "$d/tree/tests/metal/rmb_light_probe.m"
		case $_ha in
			real) cp tests/metal/rt_device.m "$d/tree/tests/metal/" ;;
			twice) echo 'int puts(const char *); int main(void) { puts("compute=0 render=0"); puts("the GPU was lost"); return 0; }' > "$d/tree/tests/metal/rt_device.m" ;;
			dies) echo 'int puts(const char *); int main(void) { puts("compute=1 render=1"); return 1; }' > "$d/tree/tests/metal/rt_device.m" ;;
			*) echo "int puts(const char *); int main(void) { puts(\"$_ha\"); return 0; }" > "$d/tree/tests/metal/rt_device.m" ;;
		esac
		printf '#!/bin/sh\nw="%s"\necho "start ref-metal" >> "$GQ_EVENTS"\n[ -z "$w" ] || echo "$w" > "$GATE_HDR_PROBE"\n' "$_hw" \
			> "$d/tree/tests/check-ref-metal.sh"
		# (a gate that kept the caller's file would read a whole run there)
		echo "ran: 1 checks, 0 failed" > "$d/inherited"
		rrun GATE_HDR_PROBE="$d/inherited" CC="cc -g"
		_hc="rhdr: the GPU says '$_ha', the check '$_hw'"
		[ "$rc" -eq "$_hs" ] || { say "$_hc: the gate gave status $rc, not $_hs"; return 1; }
		[ "$(tail -n 3 "$d/out" | grep -cxF "test.sh: HDR GPU probe: $_hl")" = 1 ] ||
			{ say "$_hc: the gate's last lines do not hold 'HDR GPU probe: $_hl' once"; return 1; }
		grep -qF "\"test.sh: HDR GPU probe: $_hl\"" "$rf" || { say "$_hc: the gate's record does not hold 'HDR GPU probe: $_hl'"; return 1; }
		case $_hs$_ha in 0*) _hf= ;; 1dies | 1maybe | 1twice) _hf='"tests/metal/rt_device.m"' ;; *) _hf='"HDR GPU probe"' ;; esac
		grep -qF "\"failed\":[$_hf]," "$rf" || { say "$_hc: the record's failed is not [$_hf]"; return 1; }
		_hf=$(ls -A "$d/td")
		[ -z "$_hf" ] || { say "$_hc: left in the temporary directory: $_hf"; return 1; }
		case $_ha in dies | maybe | twice) [ ! -f "$d/events" ] || { say "$_hc: a check started"; return 1; } ;; esac
	done << 'EOF'
compute=1 render=1|skipped: no metallib|1|skipped: no metallib
compute=1 render=1|ran: 9 checks, 0 failed|0|ran: 9 checks, 0 failed
compute=1 render=1|ran without its render stage: 9 checks, 0 failed|1|ran without its render stage: 9 checks, 0 failed
compute=1 render=1||1|skipped: tests/check-ref-metal.sh recorded nothing
compute=1 render=0|ran without its render stage: 9 checks, 0 failed|0|ran without its render stage: 9 checks, 0 failed
compute=1 render=0|skipped: no metallib|1|skipped: no metallib
compute=0 render=0|skipped: no Metal device with ray tracing|0|skipped: no Metal device with ray tracing
real|ran: 9 checks, 0 failed|0|ran: 9 checks, 0 failed
twice||1|skipped: tests/check-ref-metal.sh recorded nothing
dies||1|skipped: tests/check-ref-metal.sh recorded nothing
maybe||1|skipped: tests/check-ref-metal.sh recorded nothing
EOF
	# the last row's gate, red before any check starts, twice more: standard
	# output closed, then a pipe with no reader. perl closes the one read end
	# before it becomes the gate, so the gate's first write there finds it
	# closed, whatever the timing; SIGPIPE is at its default. The hooks count
	# as wired: the warning that they are not would be that first write
	_hn=1
	for _ho in closed pipe; do
		_hn=$((_hn + 1))
		case $_ho in
			closed) set -- sh -c 'exec "$@" >&-' gq ;;
			pipe) set -- perl -e 'pipe(R, W); close(R); open(STDOUT, ">&W"); $SIG{PIPE} = "DEFAULT"; exec { $ARGV[0] } @ARGV' ;;
		esac
		rrun CC="cc -g" GIT_CONFIG_COUNT=1 GIT_CONFIG_KEY_0=core.hooksPath GIT_CONFIG_VALUE_0=.githooks "$@"
		_hc="rhdr: a red gate, standard output $_ho"
		_hf=$(ls -A "$d/td")
		[ -z "$_hf" ] || { say "$_hc: left in the temporary directory:" $_hf; return 1; }
		[ "$rc" -eq 1 ] || { say "$_hc: the gate gave status $rc, not 1"; return 1; }
		[ "$(grep -cF '"test.sh: HDR GPU probe: skipped: tests/check-ref-metal.sh recorded nothing"]' "$rf")" = "$_hn" ] ||
			{ say "$_hc: no record that holds the probe's line"; return 1; }
	done
	printf '#!/bin/sh\ncase $* in *gate-hdr*) echo "mktemp: $*" >&2; exit 1 ;; esac\nexec /usr/bin/mktemp "$@"\n' > "$d/bin/mktemp"
	chmod +x "$d/bin/mktemp"
	rrun GATE_HDR_PROBE="$d/inherited" # (the one way out with no file of the gate's own: the caller's must not be read)
	[ "$rc" -eq 1 ] || { say "rhdr: no directory for the GPU's question: the gate gave status $rc, not 1"; return 1; }
	! grep -q 'HDR GPU probe: ran' "$d/out" || { say "rhdr: no directory for the GPU's question: the gate read the caller's GATE_HDR_PROBE"; return 1; }
	{ grep -q '^test\.sh: mktemp ' "$d/out" && ! grep -q -F -e rt_device.m -e "$d/td" "$d/out" && tail -n 1 "$rf" | grep -qF '"failed":["mktemp"],'; } ||
		{ say "rhdr: no directory for the GPU's question: the message or the record does not name mktemp alone"; return 1; }
	rm -f "${d:?}/bin/mktemp"
	for _ho in missing broken; do
		if [ "$_ho" = missing ]; then rm -f "${d:?}/tree/scripts/lib/rt-device.sh"; else echo fi > "${d:?}/tree/scripts/lib/rt-device.sh"; fi
		rrun
		case $rc in 1 | 2) [ ! -f "$d/events" ] ;; *) false ;; esac || { say "rhdr: the helper rt-device.sh is $_ho: the gate gave status $rc, or ran a check"; return 1; }
	done
}

# ralarm: the driver's answer is a wait here, and the 60 s are 1 s; perl
# blocks SIGALRM, as a caller may, and kills a program that is there after 20 s
c_ralarm() {
	d=$(newcase)
	sed -e 's/alarm(60)/alarm(1)/' -e 's/= MTLCreateSystemDefaultDevice()/= (pause(), nil)/' "${RTDEV:-tests/metal/rt_device.m}" > "$d/rt.m"
	[ "$(grep -c -e 'alarm(1)' -e '(pause(), nil)' "$d/rt.m")" -eq 2 ] || { say "ralarm: the wait and the limit are not in rt_device.m"; return 1; }
	${CC:-cc} -fobjc-arc -o "$d/rt" "$d/rt.m" -framework Foundation -framework Metal -framework CoreGraphics || return 1
	rc=0
	perl -MPOSIX -e '
		sigprocmask(SIG_BLOCK, POSIX::SigSet->new(SIGALRM));
		my $p = fork;
		if (!$p) { exec { $ARGV[0] } @ARGV; }
		for (1 .. 200) { exit($? & 127) if waitpid($p, WNOHANG); select(undef, undef, undef, 0.1); }
		kill KILL => $p; waitpid($p, 0); exit 99;' "$d/rt" || rc=$?
	[ "$rc" -eq 14 ] || { say "ralarm: with SIGALRM blocked the program's own limit did not end it (status $rc)"; return 1; }
}

# rfill: per row <the status>|<the change to rt_device.m that gives it>. With no
# Metal device the program asks nothing, and there is nothing to see, for the
# mutant neither (nofill)
nofill=
c_rfill() {
	d=$(newcase)
	while IFS='|' read -r _fs _fe; do
		sed -e "$_fe" -e 's/= MTLCreateSystemDefaultDevice();/& if (!dev) return 77;/' "${RTDEV:-tests/metal/rt_device.m}" > "$d/fill.m"
		${CC:-cc} -fobjc-arc -o "$d/fill" "$d/fill.m" -framework Foundation -framework Metal -framework CoreGraphics || return 1
		_fr=0
		"$d/fill" > "$d/out" 2>&1 || _fr=$?
		[ "$_fr" -ne 77 ] || { nofill=1; echo "$me: rfill: skipped: no Metal device here"; return 0; }
		[ "$_fr" -eq "$_fs" ] || { say "rfill: rt_device.m with '$_fe' gave status $_fr, not $_fs: it does not ask the GPU, or not for its answer"; return 1; }
	done << 'EOF'
1|s/value:7/value:6/
42|s/\[cmd waitUntilCompleted\]/_exit(42)/
EOF
}

c_draws() {
	_dw=$(words gate_draws "$TESTSH") _dc=0
	for _dn in $(cd tests && grep -l '^[^#]*-framework Metal' check-*.sh); do
		case " $_dw " in *" $_dn "*) ;; *) say "draws: $_dn links Metal and is not in gate_draws of scripts/test.sh"; _dc=1 ;; esac
	done
	for _dn in $_dw; do [ -f "tests/$_dn" ] || { say "draws: $_dn, named in gate_draws, is not a check of tests/"; _dc=1; }; done
	return $_dc
}

# rgpu: rlay with a stand-in for the program that asks the graphics chip, a
# script that the stand-in for the compiler copies. Its answers are the letters
# of GQ_GPU, one a question, the last for each later one: a "yes", n "no device",
# c a failure, h none, d none and no signal ends it but KILL. Each one writes its
# pid to $d/asked and "ask <n>" to the events. One with no answer ends by itself
# after GQ_END seconds ("ask over"), so that none is there for good
rgpu() {
	rlay
	mkdir "$d/tree/tests/metal"
	: > "$d/tree/tests/metal/rmb_light_probe.m"
	: > "$d/asked"
	cat > "$d/gpu" << 'EOF'
#!/usr/bin/perl
sub event { open(E, ">>", $ENV{GQ_EVENTS}); print E "ask @_\n"; close(E); }
open(F, "+>>", "$ENV{GQ_DIR}/asked") or die;
seek(F, 0, 0);
my @l = <F>;
my $a = substr($ENV{GQ_GPU}, @l < length($ENV{GQ_GPU}) ? @l : -1, 1);
if ($a eq "d") { $SIG{$_} = "IGNORE" for grep { !/^(KILL|STOP)$/ } keys %SIG; }
print F "$$ ", (-f STDOUT && -f STDERR ? "files" : "a pipe"), "\n";
close(F);
event(@l + 1);
if ($a =~ /[hd]/) {
	my $e = time + $ENV{GQ_END};
	select(undef, undef, undef, 1) while time < $e;
	event("over");
	exit 1;
}
exit 1 if $a eq "c";
print $a eq "n" ? "compute=0 render=0\n" : "compute=1 render=1\n";
EOF
	printf '#!/bin/sh\ncp "$GQ_DIR/gpu" "$3"\n' > "$d/bin/gpucc"
	chmod +x "$d/gpu" "$d/bin/gpucc"
}

# rgone_left <file>...: 1 when a program whose pid is in one of those is there
rgone_left() {
	cat "$@" | while read -r _gp _; do ! kill -0 "$_gp" 2> /dev/null || exit 1; done
}

# rgone_rows: per row <name>|<GQ_GPU>|<the bound of the first question, and of
# the later ones>|<GATE_JOBS>|<status and sleep of check-ref-metal.sh>|<the
# gate's status; 125: ended by TERM at the second question>|<questions>|<what
# the gate says: stopped, no answer, nothing>|<events that must be there>|<and
# must not>. A bound is 2 s where no answer is to come, and 10 s where one is.
# With GROW set, that row alone
rgone_rows() {
	while IFS='|' read -r _gw _ga _gb _gj _gf _gs _gn _gm _ge _gx; do
		case ${GROW:-$_gw} in "$_gw") ;; *) continue ;; esac
		rgpu
		fake "$d/tree/tests/check-ref-metal.sh" metal $_gf
		_gu="rgone: $_gw"
		_gc=gpucc _go=${GEND:-90} _gt=1500
		case $_gw in
			runs) _gt=5 ;;
			stops) slowstop=1 stopre='^ask 2' _go=12 ;;
			nosource) _gc=cc ;;
			log) fake "$d/tree/tests/check-bench.sh" first 0 40 ;;
		esac
		{ lit "$d/tree/scripts/lib/rt-device.sh" rt_ask_s=45 "rt_ask_s=${_gb% *}" > "$d/rt" &&
			lit "$d/tree/scripts/gate-checks.sh" gate_ask_polls=1500 "gate_ask_polls=$_gt" > "$d/polls" &&
			lit "$d/polls" 'SV_BIN=$gate_sv' "SV_BIN=\$gate_sv rt_ask_s=${_gb#* }" > "$d/sched"; } ||
			{ slowstop= stopre=; say "$_gu: the times are not there to be cut"; return 1; }
		[ "$_gw" != stuck ] || echo 'sv_run() { return 126; }' >> "$d/rt"
		cat "$d/rt" > "$d/tree/scripts/lib/rt-device.sh"
		cat "$d/sched" > "$d/tree/scripts/gate-checks.sh"
		rrun GQ_GPU="$_ga" GQ_END="$_go" GATE_JOBS="$_gj" CC="$_gc"
		slowstop= stopre=
		[ "$rc" -eq "$_gs" ] || { say "$_gu: the gate gave status $rc, not $_gs"; return 1; }
		[ "$rc" -ne 125 ] || [ "$trc" = 143 ] || { say "$_gu: after SIGTERM the gate's status was ${trc:-none}, not 143"; return 1; }
		_gl=$(sed -n '/no answer, so whether/s/.*/no answer/p; /the graphics of this Mac have stopped/s/.*/stopped/p' "$d/out")
		[ "$_gl" = "$_gm" ] || { say "$_gu: the gate says '$_gl', not '$_gm'"; return 1; }
		[ "$_gm" != stopped ] || { grep -qF '"test.sh: FAILED: the graphics of this Mac have stopped' "$rf" && tail -n 1 "$d/out" |
			grep -q 'FIRST push all work, then restart this Mac in the normal way, before its screen is woken\.'; } ||
			{ say "$_gu: the last line does not say what to do first, or the record does not hold it"; return 1; }
		case $_gw in fails | log) grep -qx 'output of check-ref-metal\.sh' "$d/out" && grep -qF '"failed":["check-ref-metal.sh"],' "$rf" ;; esac ||
			{ say "$_gu: the log of the check that failed is not printed, or the record does not name it"; return 1; }
		touch "$d/events"
		[ "$(grep -c . "$d/asked")" -eq "$_gn" ] || { say "$_gu: not asked $_gn times"; return 1; }
		! grep -q 'a pipe' "$d/asked" || { say "$_gu: the program writes to a pipe"; return 1; }
		for _gp in $_ge; do grep -q "^$_gp" "$d/events" || { say "$_gu: no $_gp"; return 1; }; done
		for _gp in ask.over $_gx; do ! grep -q "^$_gp" "$d/events" || { say "$_gu: there is a $_gp"; return 1; }; done
		rgone_left "$d/asked" || { say "$_gu: a program is left"; return 1; }
		[ -z "$(ls -A "$d/td")" ] || { say "$_gu: a file is left"; return 1; }
	done << 'EOF'
hangs|h|2 2|4|0 0|3|1|stopped||start make
deaf|d|2 2|4|0 0|3|1|stopped||start make
stuck|a|10 10|4|0 0|3|0|stopped||start make
fails|ah|10 2|1|1 0|3|2|stopped|start.metal|start.slow make
log|ah|10 2|2|1 0|3|2|stopped|start.metal|start.slow make
runs|ah|10 2|4|0 40|3|2|stopped|start.metal|end.metal make
stops|ad|10 30|1|1 0|125|2||start.metal|start.slow make
nodevice|n|10 10|4|0 0|0|1||start.slow make|gk.[^u] gk.*sh
nosource|a|10 10|4|0 0|1|0|no answer||start make
other|a|10 10|1|3 0|1|2||start.slow|make
breaks|ac|10 10|1|1 0|1|2||start.slow|make
EOF
}
# (its last look is there after a red row too)
c_rgone() {
	_gr=0
	rgone_rows || _gr=1
	rgone_left "$d/asked" || { say "rgone: a program is left at the end of the case"; _gr=1; }
	return $_gr
}

# setup: per row <uname -s>|<the GPU's answer>|<status of xcode-select -p>|<of
# a compile>|<the line's start, or nothing>|<the helper: missing, broken, or
# nothing>. The stand-in xcrun knows every tool's path, and every other tool is
# there, so the status is 0; every row wires the hooks
c_setup() {
	while IFS='|' read -r _us _ua _ux _uc _ul _uh; do
		rlay
		case $_uh in missing) rm -f "${d:?}/tree/scripts/lib/rt-device.sh" ;; broken) echo fi > "${d:?}/tree/scripts/lib/rt-device.sh" ;; esac
		cp "$SETUP" "$d/tree/scripts/setup.sh"
		mkdir "$d/tree/tests/metal"
		: > "$d/tree/tests/metal/rmb_light_probe.m"
		echo "int puts(const char *); int main(void) { puts(\"$_ua\"); return 0; }" > "$d/tree/tests/metal/rt_device.m"
		printf '#!/bin/sh\necho %s\n' "$_us" > "$d/bin/uname"
		printf '#!/bin/sh\nexit %s\n' "$_ux" > "$d/bin/xcode-select"
		printf '#!/bin/sh\ncase $1 in -f) echo "/x/$2" ;; *) exit %s ;; esac\n' "$_uc" > "$d/bin/xcrun"
		printf '#!/bin/sh\n' > "$d/bin/gh"
		chmod +x "$d/bin"/*
		bounded 60 "$d" env -u GIT_DIR -u GIT_WORK_TREE -u GIT_INDEX_FILE -u GIT_COMMON_DIR PATH="$d/bin:$PATH" TMPDIR="$d/td" sh "$d/tree/scripts/setup.sh"
		_uw="setup: $_us, the GPU says '$_ua', a compile gives $_uc${_uh:+, the helper is $_uh}"
		[ "$rc" -eq 0 ] || { say "$_uw: status $rc"; return 1; }
		_ug=$(grep -i metal "$d/out" || :)
		case $_ug in "${_ul:-none}"*) ;; *) [ -z "$_ul$_ug" ] || { say "$_uw: it says '$_ug', not '$_ul'"; return 1; } ;; esac
		[ "$(env -u GIT_DIR -u GIT_WORK_TREE -u GIT_COMMON_DIR git -C "$d/tree" config core.hooksPath)" = .githooks ] || { say "$_uw: the hooks are not wired"; return 1; }
		[ -z "$(ls -A "$d/td")" ] || { say "$_uw: it left a temporary file"; return 1; }
	done << 'EOF'
Darwin|compute=1 render=1|0|1|setup: miss the Metal compiler -- the gate needs it
Darwin|compute=1 render=0|0|1|setup: miss the Metal compiler -- the gate needs it
Darwin|compute=1 render=1|0|0|setup: ok   the Metal compiler (the gate needs it
Darwin|compute=0 render=0|0|1|setup: miss the Metal compiler -- make needs it
Darwin|compute=0 render=0|0|0|setup: ok   the Metal compiler (make needs it
Darwin|compute=1 render=1|2|1|
Linux|compute=1 render=1|0|1|
Darwin|compute=1 render=1|0|1|setup: miss the Metal compiler -- make needs it|missing
Darwin|compute=1 render=1|0|1|setup: miss the Metal compiler -- make needs it|broken
EOF
}

# rfull_run <where>: the gate on the layout made before, its standard output and
# standard error one pipe, stopped by SIGTERM together with the program it
# waits for (its pid in $d/at). perl fills that pipe once the program has
# started, and holds the gate stopped until both signals are sent, so what the
# gate meets does not depend on the timing. It reads nothing until the record
# is there (20 s is a bound: status 3), then closes the pipe and ends as the
# gate did. The gate's standard input is a pipe that ends with perl
rfull_run() {
	rrun GIT_CONFIG_COUNT=1 GIT_CONFIG_KEY_0=core.hooksPath GIT_CONFIG_VALUE_0=.githooks perl -MFcntl -e '
		my $rec = shift;
		pipe(R, W) && pipe(I, O) or die;
		my $gate = fork;
		if (!$gate) { open(STDIN, "<&I"); open(STDOUT, ">&W"); open(STDERR, ">&W"); exec { $ARGV[0] } @ARGV; }
		$SIG{TERM} = sub { kill $_ => $gate for qw(TERM CONT); exit 1; };
		sub nap { select(undef, undef, undef, 0.1); }
		nap() until -s "$ENV{GQ_DIR}/at";
		my $fl = fcntl(W, F_GETFL, 0);
		fcntl(W, F_SETFL, $fl | O_NONBLOCK) or die;
		for my $n (65536, 1) { 1 while syswrite(W, "x" x $n); }
		fcntl(W, F_SETFL, $fl + 0) or die;
		open(AT, "$ENV{GQ_DIR}/at") or die;
		kill STOP => $gate;
		kill TERM => <AT> + 0, $gate;
		nap();
		kill CONT => $gate;
		for (1 .. 200) { last if -s $rec; nap(); }
		my $late = !-s $rec;
		close(R); close(W);
		waitpid($gate, 0);
		exit($late ? 3 : $? & 127 ? 128 + ($? & 127) : $? >> 8);' "$rf"
	[ "$rc" -ne 3 ] || { say "rfull: a gate stopped in the $1 wrote no record while its full output pipe was not read"; return 1; }
	[ "$rc" -eq 143 ] || { say "rfull: SIGTERM in the $1 with a full output pipe: the gate's status $rc, not 143"; return 1; }
	rjs 1 signal null "" || { say "rfull: the line of a gate stopped in the $1 with a full output pipe is wrong"; return 1; }
}

# rfull: that, while the selector runs and while the first make does. bash 3.2
# reports the killed program on the full pipe when it next waits for a child
c_rfull() {
	rsel
	rfull_run selector || return 1
	rlay
	printf '#!/bin/sh\necho $$ > "$GQ_DIR/at"\nread -r _\n' > "$d/bin/make"
	rfull_run make
}

# rleft: a gate that passes, whose reader leaves after "the gate passed": the
# record's writer waits (the sysctl of rlay) until the reader is gone, so the
# last line finds the pipe closed whatever the timing. perl holds the FIFO
# open from the start: should perl die, that wait ends
c_rleft() {
	rlay
	mkfifo "$d/go"
	rrun GIT_CONFIG_COUNT=1 GIT_CONFIG_KEY_0=core.hooksPath GIT_CONFIG_VALUE_0=.githooks perl -MFcntl -e '
		sysopen(F, "$ENV{GQ_DIR}/go", O_RDWR) && pipe(R, W) or die;
		my $gate = fork;
		if (!$gate) { open(STDOUT, ">&W"); $SIG{PIPE} = "DEFAULT"; exec { $ARGV[0] } @ARGV; }
		close(W);
		while (<R>) { last if /the gate passed/; }
		close(R);
		syswrite(F, "\n");
		waitpid($gate, 0);
		exit($? & 127 ? 128 + ($? & 127) : $? >> 8);'
	[ "$rc" -eq 0 ] || { say "rleft: a gate that passed gave status $rc when its reader left before the last line"; return 1; }
	rjs 1 pass 0 "" || { say "rleft: the line of a gate whose reader left is wrong"; return 1; }
}

RED_WALL=
for c in list whole union noleak nested red overlap rpass rfail rterm rsig rwatch rrefuse rtimes rjson rreader ragain rhdr ralarm rfill draws rgone setup rfull rleft; do
	if "c_$c"; then echo "  ok   $c"; else echo "  FAIL $c"; fail=1; fi
done
[ -z "$RED_WALL" ] || echo "$me: red: the gate failed in $RED_WALL s with a red quick check beside 90 s slow ones"

# mutants
mutants=0
# a scheduler's copy runs beside the primitive and the supervisor it sources
mkdir -p "$tmp/sv/bench/core" "$tmp/sv/lib"
cp scripts/bench/core/common.sh "$tmp/sv/bench/core/common.sh"
cp scripts/lib/supervise.sh scripts/lib/supervise.c scripts/lib/supervise_group.h "$tmp/sv/lib/"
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
mutant quick-leak noleak SCHED "$SCHED" '	unset GATE_QUICK' '	export GATE_QUICK'
mutant nested-leak nested CIS "$top/scripts/ci-checks.sh" 'GATE_PRE_PUSH_IN_IDENTITY_ENV GATE_QUICK GATE_TIMES' 'GATE_PRE_PUSH_IN_IDENTITY_ENV GATE_TIMES'
mutant overlap-allowed overlap SCHED "$SCHED" '		if gate_in "$_gserial $_gfirst" "$_gw"; then' '		if false; then'
mutant whole-subset whole WHOLE "$TESTSH" 'GATE_QUICK=$gate_quick' 'GATE_QUICK="$gate_quick check-x.sh"'
# the gate's record (TASK312)
mutant fail-line-dropped rfail RTEST "$TESTSH" '		gate_record fail "$_gx"' '		:'
mutant term-line-dropped rterm RTEST "$TESTSH" '		gate_record signal "$_gx"' '		:'
mutant stop-writes-too rterm RTEST "$TESTSH" '	exit "$1" # (gate_exit writes' '	gate_record signal "$1"; exit "$1" # (gate_exit writes'
mutant step-unguarded rsig RTEST "$TESTSH" 'elif [ -z "$gate_step" ] || [ "$_gx" -eq 0 ]; then' 'elif [ "$_gx" -eq 0 ]; then'
mutant killed-is-fail rsig RTEST "$TESTSH" 'elif [ "$_gx" -gt 128 ]; then' 'elif false; then'
mutant checks-unmarked rfail RTEST "$TESTSH" 'gate_step=checks' ':'
mutant unwatch-dropped rwatch RTEST "$TESTSH" '	gate_unwatch # (the lock' '	: # (the lock'
mutant record-in-subshell rwatch RTEST "$TESTSH" \
	'sh scripts/gate-times.sh record "$1" "$2" "$gate_t0" "$gate_load0" "$gate_ctimes" "$gate_step" "$gate_sel" < /dev/null || :' \
	'(sh scripts/gate-times.sh record "$1" "$2" "$gate_t0" "$gate_load0" "$gate_ctimes" "$gate_step" "$gate_sel" < /dev/null; :) || :'
mutant pass-line-dropped rpass RTEST "$TESTSH" 'gate_passed=1' ':'
mutant write-fail-status rrefuse RTEST "$TESTSH" '"$gate_sel" < /dev/null || :' '"$gate_sel" < /dev/null'
mutant gate-all-leak rpass RTEST "$TESTSH" 'unset GATE_ALL' ':'
mutant times-leak rpass RSCHED "$SCHED" '	unset GATE_TIMES' '	:'
mutant times-dropped rpass RSCHED "$SCHED" '		[ -z "$_gtimes" ] ||' '		true ||'
mutant times-any-file rtimes SCHED "$SCHED" '	if [ -n "$_gtimes" ] && { [ -L "$_gtimes" ]' '	if false && { [ -L "$_gtimes" ]'
mutant link-followed rrefuse RECW "$RECWRITER" 'if [ -L "$gt_f" ]; then' 'if false; then'
mutant fifo-written rrefuse RECW "$RECWRITER" 'elif [ -e "$gt_f" ] && [ ! -f "$gt_f" ]; then' 'elif false; then'
mutant quote-raw rjson RECW "$RECWRITER" 'if (c == q) o = o bs q' 'if (0) o = o'
mutant control-raw rjson RECW "$RECWRITER" 'if (k < 32 || k > 126)' 'if (k < 1)'
mutant reader-bad-since rreader RECW "$RECWRITER" '	gt_usage "--since $1 is not' '	: "--since $1 is not'
mutant reader-dies rreader RECW "$RECWRITER" '{ bad++; next }' '{ exit 1 }'
mutant path-in-warning rrefuse RECW "$RECWRITER" 'gt_warn "$gt_name is a symbolic link"' 'gt_warn "$gt_f is a symbolic link"'
mutant path-in-reader rreader RECW "$RECWRITER" 'echo "gate-times: $gt_name is not' 'echo "gate-times: $gt_f is not'
mutant wall-null rreader RECW "$RECWRITER" "case \$GT_WALL in '' | -*) gt_warn" "case \$GT_WALL in '' | -*) :"
mutant ts-null rreader RECW "$RECWRITER" '*) gt_warn "the clock cannot be read (UTC)"' '*) :'
mutant again-untracked ragain RECW "$RECWRITER" ' --untracked-files=normal' ''
mutant again-after-red ragain RECW "$RECWRITER" 'green[t] = o == "pass" || o == "short"' 'green[t] = 1'
mutant again-dirty ragain RECW "$RECWRITER" 'if (s ~ /^"dirty":true,/) dirty++' 'if (0) dirty++'
mutant again-old ragain RECW "$RECWRITER" 's !~ /^"dirty":(true|false),/' '0'
mutant signal-drops-failed rterm RECW "$RECWRITER" 'if (st == "fail") fl = fl' 'if (st == "fail" && ENVIRON["GT_OUTCOME"] != "signal") fl = fl'
mutant t0-one-pattern rreader RECW "$RECWRITER" \
	"case \$3 in '' | *[!0-9]* | 0?*) ;; *) case \$gt_now in '' | *[!0-9]* | 0?*) ;; *) GT_WALL=\$((gt_now - \$3)) ;; esac ;; esac" \
	'case $3:$gt_now in *[!0-9:]* | :* | *: | 0?*:*) ;; *) GT_WALL=$((gt_now - $3)) ;; esac'
# the HDR light's GPU probe (FIX438)
mutant hdr-not-needed rhdr RTLIB "$RTLIB" '"compute=1 render=1") rt_need=ran: ;;' '"compute=1 render=1") ;;'
mutant hdr-stage-lost rhdr RTLIB "$RTLIB" '"compute=1 render=1") rt_need=ran: ;;' '"compute=1 render=1") rt_need=ran ;;'
mutant hdr-no-answer rhdr RTLIB "$RTLIB" '[ "$_ra" -eq 0 ] || return "$_ra"' ':'
mutant hdr-first-line rhdr RTLIB "$RTLIB" 'rt_answer=$(cat "${1:?}/answer")' 'IFS= read -r rt_answer < "${1:?}/answer"'
mutant hdr-unrecorded rhdr RTEST "$TESTSH" '	gate_say "test.sh: HDR GPU probe: $gate_hdr"' '	: "test.sh: HDR GPU probe: $gate_hdr"'
mutant hdr-inherited rhdr RTEST "$TESTSH" 'unset GATE_HDR_PROBE' ':'
mutant hdr-probe-unnamed rhdr RTEST "$TESTSH" 'gate_step="HDR GPU probe"' ':'
mutant hdr-question-unnamed rhdr RTEST "$TESTSH" 'echo "test.sh: tests/metal/rt_device.m gives' 'gate_step=; echo "test.sh: tests/metal/rt_device.m gives'
mutant hdr-no-directory rhdr RTEST "$TESTSH" 'if [ -z "$gate_hdrd" ]; then' 'if false; then'
mutant hdr-source-lost rhdr RTEST "$TESTSH" '[ "$_gx" -ne 0 ] || exit 1' ':'
mutant alarm-blocked ralarm RTDEV "$top/tests/metal/rt_device.m" 'sigprocmask(SIG_UNBLOCK' 'sigprocmask(SIG_BLOCK'
[ -n "$nofill" ] || mutant fill-not-asked rfill RTDEV "$top/tests/metal/rt_device.m" 'if (dev && !answers(dev))' 'if (0 && !answers(dev))'
# the graphics that have stopped (TASK413): each on the one row of rgone it is
# for, inside 12 s; what is left of a stand-in then ends by itself 15 s after its
# start, so gone-no-kill, the one that leaves it, comes before the slow ones
mutant draws-name-lost draws TESTSH "$TESTSH" 'gate_draws="check-gate-quick.sh check-ref-metal.sh ' 'gate_draws="check-gate-quick.sh '
mutant draws-no-file draws TESTSH "$TESTSH" 'check-upscale-metalfx.sh check-upscale-vt.sh"' 'check-upscale-metalfx.sh check-none.sh"'
gone() {
	GROW=$1 RBOUND=12 GEND=15
	mutant "$2" rgone "$3" "$4" "$5" "$6"
	GROW= RBOUND= GEND=
}
gone deaf gone-no-kill RTLIB "$RTLIB" '--grace 2 ' '--grace 3600 '
gone hangs gone-unsaid RTEST "$TESTSH" 'echo "$gate_gone"' ':'
gone hangs gone-unrecorded RTEST "$TESTSH" 'gate_say "$gate_gone"' ':'
gone hangs gone-124-lost RTLIB "$RTLIB" '124 | 126)' '126)'
gone hangs gone-unbounded RTLIB "$RTLIB" '--timeout "$rt_ask_s" ' ''
gone stuck gone-126-lost RTLIB "$RTLIB" '124 | 126)' '124)'
gone fails gone-not-asked RSCHED "$SCHED" '[ -z "$_grw" ] || gate_ask "$_grw"' ':'
gone fails gone-goes-on RSCHED "$SCHED" '	exit 3' '	return 0'
gone fails gone-status-lost RSCHED "$SCHED" '	exit 3' '	exit 1'
gone other gone-any-status RTEST "$TESTSH" 'checks:3)' 'checks:*)'
gone log gone-log-lost RSCHED "$SCHED" '_gn=$_gai; gate_flush; }' ':; }'
gone runs gone-no-polls RSCHED "$SCHED" '[ "$_gpolls" -lt "$gate_ask_polls" ] || gate_ask' ':'
gone stops gone-no-term RSCHED "$SCHED" '	sv_term' '	:'
gone nodevice gone-pipe RTLIB "$RTLIB" '> "$2" 2> "$2.err"' '2> "$2.err" | cat > "$2"'
gone nodevice gone-leak RSCHED "$SCHED" '	unset GATE_ASK GATE_DRAWS' '	:'
gone breaks gone-any-failure RTLIB "$RTLIB" '124 | 126)' '*)'
rgone_left "$tmp"/case.*/asked || { echo "$me: a mutant left a program behind"; fail=1; }
mutant setup-by-name setup SETUP "$SETUP" 'xcrun -sdk macosx metal -c' 'xcrun -f metal'
mutant setup-any-gpu setup SETUP "$SETUP" '[ -n "$rt_need" ]' 'true'
mutant setup-status setup SETUP "$SETUP" '	) || :' '	); missing=1'
mutant setup-no-tools setup SETUP "$SETUP" 'xcode-select -p > /dev/null 2>&1' 'true'
mutant hdr-pipe rhdr RTEST "$TESTSH" "trap '' PIPE # (a reader" ': # (a reader'
mutant hdr-print-first rfull RTEST "$TESTSH" '	gate_say "test.sh: HDR GPU probe: $gate_hdr"' \
	'	echo "test.sh: HDR GPU probe: $gate_hdr" || :; gate_say "test.sh: HDR GPU probe: $gate_hdr"'
mutant hdr-remove-first rfull RTEST "$TESTSH" '	gate_say "test.sh: HDR GPU probe: $gate_hdr"' \
	'	rm -rf "$gate_hdrd"; gate_say "test.sh: HDR GPU probe: $gate_hdr"'
mutant hdr-print-status rleft RTEST "$TESTSH" '	echo "test.sh: HDR GPU probe: $gate_hdr" || :' '	echo "test.sh: HDR GPU probe: $gate_hdr"'

if [ "$fail" -ne 0 ]; then
	echo "$me: FAILED"
	exit 1
fi
echo "$me: ok (list, whole, union, noleak, nested, red, overlap, rpass, rfail, rterm, rsig, rwatch, rrefuse, rtimes, rjson, rreader, ragain, rhdr, ralarm, rfill, draws, rgone, setup, rfull, rleft; $mutants mutants caught)"
_ok=1
