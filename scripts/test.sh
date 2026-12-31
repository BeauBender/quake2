#!/bin/sh
# dev-loop gate entry point (gate.test in .claude/maxine-agents.json).
#
# The gate first runs the repo invariants in tests/check-*.sh (each runs
# in seconds on an idle host, longer on a loaded one, and can be run on its
# own; the three identity checks build throwaway git repositories): the
# quick text checks first, as a stage of their own that stops the gate when
# one fails (gate_quick below, FIX303), then the others, then
# builds the parts that need nothing beyond the system toolchain: the
# dedicated server (q2ded) and the game module. This compiles src/common, src/server,
# src/game and the unix backend. The client and renderers need SDL and
# are not built here. Last it builds and runs the unit-test suite
# (make test: tests/unit against the real q2ded objects, pins under
# tests/pins/unit; see doc/085_unittests.md). Coverage is a separate,
# slower command: scripts/coverage.sh. UPDATE_PINS= TEST_ARGS= on the make
# command line override anything the environment holds: the gate never
# rewrites a pin and never runs a filtered subset of the suite.
#
# Usage: scripts/test.sh            (from anywhere; exits non-zero on failure)
#
# -B forces a full rebuild: the gate must compile every file of the commit
# under test, whatever objects an earlier build left (the .d files track
# headers, not a changed compiler, flag or Makefile). The full build of these
# two targets takes a few seconds; the suite builds and runs in a few more.
set -eu

# A closed standard error becomes /dev/null, as bench_spawn does (FIX83):
# a write to it would end this script (set -e) with no word, and the
# scheduler's start below (3>&2) would fail and leave $! the watcher's, so
# the gate would wait on that (FIX176). The lock's re-entry (an exec) keeps
# a closed one.
{ :; } 3>&2 2> /dev/null || exec 2> /dev/null

# GLOBIGNORE from the environment would drop checks from the glob below,
# and would reach the scheduler and every check; only the selection of the
# harness checks sets it (TASK227)
# (this host's /bin/sh, bash 3.2, imports it but does not filter globs by it)
unset GLOBIGNORE
# CHECK_<NAME>_MUTANTS=0 from the environment would leave a check's mutants
# out; only the selection of the harness checks below sets it (TASK257).
# The names come from the shell's own set, no command found on PATH; a
# line that is not one whole name of that shape is skipped. POSIX: dash
# refuses bash's ${!CHECK_@} (review round 1, N3)
while IFS= read -r gate_v; do
	gate_v=${gate_v%%=*}
	case $gate_v in
		CHECK_*_MUTANTS) ;;
		*) continue ;;
	esac
	case $gate_v in *[!A-Z0-9_]*) continue ;; esac
	unset "$gate_v"
done << gate_vars
$(set)
gate_vars

CDPATH='' cd "$(dirname "$0")/.."

# Only the variables of one keep list reach the checks and the builds below
# (FIX442): with any other in the environment (a check's test hook, MAKEFLAGS=-i
# or -n, GIT_DIR) this script runs itself again without it. A tree with
# neither the list nor a Makefile is a check's scratch copy of this script.
if [ -s scripts/lib/gate-env.sh ]; then
	. scripts/lib/gate-env.sh
	gate_env_only test.sh "$@"
elif [ -e scripts/lib/gate-env.sh ] || [ -e Makefile ]; then
	echo "test.sh: scripts/lib/gate-env.sh is missing or empty, so a check could get any variable; nothing ran" >&2
	exit 2
fi

# The host lock (docs/plans/bench-harness.md, "The host lock"): everything
# below runs as one hold of "scripts/bench/bench.sh lock run gate", so no
# timing run on this host shares the machine with the gate. Under a caller
# that holds the lock already (BENCH_LOCK_TOKEN), bench.sh passes straight
# through; so do the entry points the gate runs in turn (the pin selftest).
# The lock is off, with one line on stderr that names why, with
# BENCH_LOCK=0, on GitHub Actions (CI=true and GITHUB_ACTIONS=true: a runner
# has no other lanes), in a tree without scripts/bench/bench.sh, and with no
# directory for its state (BENCH_STATE, XDG_CACHE_HOME and HOME all unset).
# The run under the lock comes back here with BENCH_LOCK_ENTRY=gate (cleared
# at once, so nothing below inherits it) and with the caller's LC_ALL, which
# bench.sh sets to C.
#
# On a TERM, INT or HUP the lock shell gives this run its grace (twice
# BENCH_STOP_GRACE and at least BENCH_STOP_GRACE + 5 s) before it KILLs it
# and frees the lock. Stopping the checks takes up to the scheduler's own
# 10 s (gate_grace in scripts/gate-checks.sh), so the lock shell gets a
# BENCH_STOP_GRACE of at least 10 (a grace of 20 s); the run under it gets
# the caller's value back, so the checks see what the caller set.
lock_entry=${BENCH_LOCK_ENTRY:-}
unset BENCH_LOCK_ENTRY
lock_off=
if [ "$lock_entry" != gate ] || [ -z "${BENCH_LOCK_TOKEN:-}" ]; then
	if [ "${BENCH_LOCK:-}" = 0 ]; then
		lock_off="BENCH_LOCK=0"
	elif [ "${CI:-}" = true ] && [ "${GITHUB_ACTIONS:-}" = true ]; then
		lock_off="CI (GITHUB_ACTIONS=true)"
	elif [ ! -f scripts/bench/bench.sh ]; then
		lock_off="no bench core (scripts/bench/bench.sh)"
	elif [ -z "${BENCH_STATE:-}${XDG_CACHE_HOME:-}${HOME:-}" ]; then
		lock_off="no state directory (BENCH_STATE, XDG_CACHE_HOME and HOME unset)"
	else
		set -- BENCH_LOCK_ENTRY=gate sh "$PWD/scripts/test.sh" "$@"
		# A value that is not whole seconds by the core's rule (bench_is_uint:
		# digits, no leading zero but 0, at most 9) is left alone: it is not
		# raised and bench.sh refuses it at once (status 2, nothing runs).
		case ${BENCH_STOP_GRACE:-10} in
		'' | *[!0-9]* | 0?*) ;;
		??????????*) ;;
		*)
			if [ "${BENCH_STOP_GRACE:-10}" -lt 10 ]; then
				set -- BENCH_STOP_GRACE="$BENCH_STOP_GRACE" "$@"
				BENCH_STOP_GRACE=10
				export BENCH_STOP_GRACE
			fi
			;;
		esac
		if [ -n "${LC_ALL+x}" ]; then set -- LC_ALL="$LC_ALL" "$@"; else set -- -u LC_ALL "$@"; fi
		exec sh scripts/bench/bench.sh lock run gate -- env "$@"
	fi
	echo "test.sh: the host lock is off: $lock_off" >&2
fi

# Under the lock this run leads a process group of its own (bench.sh starts
# it so), and its parent is the lock shell: the caller's own pid, which ran
# this script first, or a host's own holder. A KILL to the caller's process
# group reaches the lock shell alone, so a watcher (gate_watch_sh, in a
# process group of its own) polls this run's parent every 0.5 s. Once it is
# no longer the lock shell, it sends TERM to this run's process group (to
# this run alone if it leads none): before the makes the trap below runs
# gate_stop, which ends the scheduler and every check; during a make that
# make ends with this run. The watcher signals only after ps has shown that
# this run is still its parent and that this run's parent is another
# process; then it waits to be stopped. This run stops it on every way out
# (gate_unwatch, from gate_stop and on EXIT) and waits for it; should this
# run die by KILL, it sees its own parent go and exits within one poll.
# A run whose parent at start is pid 1 lost its lock shell before its own
# shell started (a KILL to the caller's group after bench_spawn's fork):
# the watcher would take launchd for the lock shell and never signal, and
# the lock may be free, so that run says so and exits before it starts
# anything.
gate_watch=
gate_lock_shell=
gate_watch_sh='trap "exit 0" TERM
pp() { ps -o "$1=" -p "$2" 2> /dev/null | tr -d " "; }
on=1
while kill -0 "$PPID" 2> /dev/null; do # bounded-run: allowed: the gate parent watch: it polls the caller, and sends TERM only
	sleep 0.5 2> /dev/null || sleep 1
	o=$(pp ppid $$)
	[ -z "$o" ] || [ "$o" = "$PPID" ] || exit 0
	[ -n "$on" ] && [ "$o" = "$PPID" ] || continue
	l=$(pp ppid "$PPID")
	[ -n "$l" ] && [ "$l" != "$1" ] || continue
	on=
	if [ "$(pp pgid "$PPID")" = "$PPID" ]; then
		kill -s TERM -- "-$PPID" 2> /dev/null
	else
		kill -s TERM "$PPID" 2> /dev/null
	fi
done'
gate_unwatch() {
	if [ -n "$gate_watch" ]; then
		kill -s TERM -- "-$gate_watch" 2> /dev/null || kill -s TERM "$gate_watch" 2> /dev/null || :
		wait "$gate_watch" 2> /dev/null || :
		gate_watch=
	fi
}
if [ "$lock_entry" = gate ] && [ -n "${BENCH_LOCK_TOKEN:-}" ]; then
	gate_lock_shell=$PPID
	if [ "$gate_lock_shell" = 1 ]; then
		echo "test.sh: the lock shell is gone before the gate started" >&2
		exit 143
	fi
	_ok=0 # nothing before gate_exit takes over ends the gate green
	trap '_rc=$?; gate_unwatch; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
	# job control, in its long spelling: the scheduler's short one below
	# must stay the one line that tests/check-gate-parallel.sh mutates
	set -o monitor
	# (its standard error is /dev/null before its fork too: see gate_sched)
	{ sh -c "$gate_watch_sh" gate-watch "$gate_lock_shell" < /dev/null > /dev/null 2>&1 & } 2> /dev/null
	gate_watch=$!
	set +o monitor
fi

# A warning, not a failure: without the hooks the commit and push guards
# (.githooks/) do not run in this checkout.
if [ "$(git config --get core.hooksPath || true)" != ".githooks" ]; then
	echo "test.sh: warning: core.hooksPath is not .githooks in this checkout, so the commit and push hooks are not wired; run scripts/setup.sh (if it says it skipped, wire them by hand: git config core.hooksPath .githooks)"
fi

gate_t0=$(date +%s)

# The gate's own record (TASK312, scripts/gate-times.sh): one JSON line per
# run, in gate-times.jsonl in the git common directory, with the wall time,
# the outcome, the failing checks, the selection lines (gate_say), the
# per-check seconds (GATE_TIMES, from the scheduler) and the load at start
# and at end. The EXIT trap, gate_exit, writes it on every way out from
# here: a pass, a fail, and a signal, through gate_stop's exit or with no
# trap of its own (the selection, the makes). The fail line needs that
# trap: a failed check ends this script by errexit at the scheduler's wait,
# a line that stays as it is (tests/check-gate-parallel.sh, wiring). The
# trap cannot tell that errexit from a signal with no trap by its status:
# bash 3.2 hands it the status of the command before the signal (often 1,
# in the selection), not 128+N. So gate_step marks the steps where errexit
# is the way a fail ends the run (checks, from just before the stop traps
# are set, then each make). There a status from 1 to 128 is a fail, and one
# above 128 a signal with that status (gate_stop's exit, or the scheduler
# or a make that a signal killed). A status of 0 with no pass, or any
# status outside a step, is a signal with no known status (or, with 0, a "."
# that failed: gate_exit's last line). bash runs the
# EXIT trap once, so the line is written once. The trap takes over the
# lock's EXIT trap above and stops the watcher first, as that one did, and
# a write that fails never changes the status (|| :).
gate_load0=$(sysctl -n vm.loadavg 2> /dev/null) || gate_load0=
gate_ctimes=$(mktemp "${TMPDIR:-/tmp}/gate-times.XXXXXX" 2> /dev/null) || gate_ctimes=
gate_sel= gate_step= gate_passed= gate_text=
# The HDR light's GPU probe (FIX438, tests/metal/rmb_light_probe.m) is the one
# guard of what only the GPU shows, and tests/check-ref-metal.sh passes
# without it on a host that cannot run it. So that check records in the
# file GATE_HDR_PROBE names whether the probe ran, and gate_exit says it in
# one line, on every way out: "test.sh: HDR GPU probe: ran..." or
# "... skipped: <why>", in the gate's last lines and in its record. Where the
# GPU traces rays (asked below), a gate without the probe is red. That file
# and the program that asks are in a directory only this account can write.
unset GATE_HDR_PROBE
gate_hdrd=$(mktemp -d "${TMPDIR:-/tmp}/gate-hdr.XXXXXX" 2> /dev/null) || gate_hdrd=
rt_need=
gate_hdr_read() {
	gate_hdr=
	[ ! -f "${GATE_HDR_PROBE:-}" ] || IFS= read -r gate_hdr < "$GATE_HDR_PROBE" || :
	[ -n "$gate_hdr" ] || [ -z "$gate_text" ] || gate_hdr="not part of the short check"
	[ -n "$gate_hdr" ] || gate_hdr="skipped: tests/check-ref-metal.sh recorded nothing"
}
gate_say() {
	gate_sel="$gate_sel${gate_sel:+
}$1"
	echo "$1" >&2
}
gate_record() {
	[ ! -f scripts/gate-times.sh ] ||
		sh scripts/gate-times.sh record "$1" "$2" "$gate_t0" "$gate_load0" "$gate_ctimes" "$gate_step" "$gate_sel" < /dev/null || :
	[ -z "$gate_ctimes" ] || rm -f "$gate_ctimes" 2> /dev/null || :
}
# gate_ready: one line that says whether the process supervisor has earned its
# promotion, as scripts/supervise-ready.sh reads it from the run ledger
# (TASK232, docs/runbook/TASK232.md). It is a report and never the gate's
# status: a script that is not there, fails or does not end within 10 s has
# a line too. After a signal, or before the first step, there is none.
gate_ready() {
	_gl=
	[ ! -f scripts/supervise-ready.sh ] || _gl=$(sh -c '. scripts/lib/supervise.sh && SV_SRC_DIR=${PWD:?}/scripts/lib &&
		sv_run --timeout 10 --grace 1 --name supervise-ready -- bash scripts/supervise-ready.sh --mark' < /dev/null 2> /dev/null) || :
	_gl=${_gl%%
*}
	case $_gl in READY | "NOT-READY "*) ;; *) _gl="no answer from scripts/supervise-ready.sh" ;; esac
	echo "test.sh: the process supervisor: $_gl" || :
}
gate_exit() {
	_gx=$?
	_gr=1
	gate_unwatch # (the lock's EXIT trap did this; this one took its place)
	trap '' PIPE # (a reader that is gone must not change the status: the print below)
	gate_hdr_read
	gate_say "test.sh: HDR GPU probe: $gate_hdr" 2> /dev/null || :
	gate_gone=
	# (3 at one of these steps means only that, TASK413; a gate that passed is at no step)
	case $gate_step:$_gx in
		tests/metal/rt_device.m:3 | checks:3)
			_gx=1
			gate_gone="test.sh: FAILED: the graphics of this Mac have stopped: the graphics chip gave a small program no answer. FIRST push all work, then restart this Mac in the normal way, before its screen is woken. Until then start nothing that draws."
			gate_say "$gate_gone" 2> /dev/null || :
			;;
	esac
	if [ "$gate_passed" = short ]; then
		gate_record short "$_gx" # (not pass: it would pull down the full gate's median)
	elif [ -n "$gate_passed" ]; then
		gate_record pass "$_gx"
	elif [ -z "$gate_step" ] || [ "$_gx" -eq 0 ]; then
		gate_record signal ''
		_gr=
	elif [ "$_gx" -gt 128 ]; then
		gate_record signal "$_gx"
		_gr=
	else
		gate_record fail "$_gx"
	fi
	# (both after the record, since on a pipe that nobody reads each can wait:
	# the print, and the removal, if it is the first child after a stop: there
	# the shell reports the command the signal killed on its standard error)
	[ -z "$gate_hdrd" ] || rm -rf "$gate_hdrd" 2> /dev/null || :
	echo "test.sh: HDR GPU probe: $gate_hdr" || :
	[ -z "$_gr" ] || gate_ready
	[ -z "$gate_gone" ] || { echo "$gate_gone" || :; exit 1; }
	# a failed "." (or an unset variable) ends bash 3.2 with status 0 when there is an
	# EXIT trap (FIX469). A signal's status stays: bash sends it again after this trap
	[ -n "$gate_passed" ] || [ "$_gx" -ne 0 ] || exit 1
}
trap gate_exit EXIT

# The build host's gate requires the Metal builds (FIX115): on macOS with
# the Metal compiler (xcrun -f metal, the test the check uses),
# tests/check-ref-metal.sh fails rather than
# skip its build. A host without it still runs it, and it says that its
# build is skipped (a gate whose GPU traces rays is then red all the same:
# the light probe below needs that build). A value already in the
# environment is kept.
if [ "$(uname -s)" = Darwin ] && command -v xcrun > /dev/null 2>&1 && xcrun -f metal > /dev/null 2>&1; then
	CHECK_REF_METAL_REQUIRE=${CHECK_REF_METAL_REQUIRE:-1}
	export CHECK_REF_METAL_REQUIRE
fi

if [ -n "$gate_hdrd" ]; then
	GATE_HDR_PROBE=$gate_hdrd/probe
	: > "$GATE_HDR_PROBE"
	export GATE_HDR_PROBE
fi

# The checks run through scripts/gate-checks.sh (FIX72): GATE_JOBS at a
# time (default half the CPUs, at least 1; GATE_JOBS=1 runs them one after
# another in the glob's order, as before), each into a log of its own that
# is printed whole and in the glob's order with its wall time. The run fails
# if any check fails, and names every one that did; then nothing below runs.
#
# gate_serial lists the checks that write a fixed path another check also
# uses (a build directory, release/, debug/, a scratch path made without
# mktemp, a tracked file of the checkout): they run alone, after the others.
# None does today: each check writes only below its own mktemp -d, and the
# builds among them (autorelease-pool, ref-metal) copy the tree
# into it; static-modules builds in the checkout with STATIC_ROOT in it.
gate_serial=""
# gate_first: the long checks, roughly longest first, started before the others so
# that a long one does not start late and set the gate's wall time
# (GATE_JOBS=1 ignores it). In seconds, the middle value of each check over the
# three quiet gates of PERF8 (8 CPUs, four at a time, every harness check): bounded-run
# 542, bench 515, ref-metal 459, metalfx-report 363, scenario-parsers 251,
# unit-sanitizers 234, video-menu 86. gate-parallel took 116 there, without
# its mutants, and takes 650 with them. ios is about 430 since slice 5
# (docs/runbook/PERF8.md). video-menu is here because its name would start it
# last. The other long checks start early enough by their names. Time them
# again when a check outside the list ends the gate. Keep identity-env (83)
# in it, and the list near ten names: check-gate-parallel makes gates with a
# fake of each name here, one of its cases needs identity-env, and another
# reads a gate's last 40 lines.
# gate_quick (FIX303): the checks that need no build and no bench lock and
# end in seconds, run by the scheduler as a stage of their own before every
# other check (GATE_QUICK); when one fails, the gate names it and stops
# before the slow checks start, so a red text check is reported in seconds,
# not after the long checks (TASK258's gate: 36 min). Only the order
# changes: these checks run in every gate as before (none is a harness
# check, so the selection below never leaves one out), and a name that is
# not among the checks is skipped. Wall seconds of each, run alone with
# BENCH_LOCK=0 on the 6-core build VM at load 6 to 7 (docs/runbook/FIX303.md):
# memory-rules 14, runbook-index 10, runbook-dedupe 5, workflow-pins 4,
# card-close-labels 4, keyboard-sites 3, input-sites 3, no-tracked-memory
# 3, removed-deps 2, doc-links 2, runbook-headings 2, script-imports 1,
# unittest-doc 1, vendored, safe-names and compat-names under 1
# (input-sites and unittest-doc: TASK344, run alone on an 8-core host at
# load 5, where keyboard-sites took 2). On the M6 host,
# wallclock-selftests 2 (FIX350), 15 with the exit flag at load 7 (FIX459). allowed-drift 48 to 64 at a load of 10 to 15 (PERF16; 29 s of processor time, where FIX377 had 13 s in all). no-putenv 1.3 (FIX413). include-edges 12 (TASK343, measured 12 to 17 s). setting-owners about 2 (TASK379). tests/check-gate-quick.sh holds the
# rules for this list.
gate_quick="check-runbook-index.sh check-runbook-headings.sh check-runbook-dedupe.sh check-doc-links.sh check-removed-deps.sh check-workflow-pins.sh check-no-tracked-memory.sh check-memory-rules.sh check-compat-names.sh check-safe-names.sh check-script-imports.sh check-vendored.sh check-card-close-labels.sh check-keyboard-sites.sh check-wallclock-selftests.sh check-allowed-drift.sh check-no-putenv.sh check-include-edges.sh check-input-sites.sh check-unittest-doc.sh check-setting-owners.sh"
# gate_draws (TASK413): the checks that start a program which uses the graphics
# chip. When one of them fails, or runs for long, the scheduler asks that chip
# for a result before it goes on. The case "draws" of tests/check-gate-quick.sh
# wants each check that links Metal here; one that uses the chip in another way
# (VideoToolbox, the game, a script that builds one) is added by hand.
gate_draws="check-gate-quick.sh check-ref-metal.sh check-upscale-metalfx.sh check-upscale-vt.sh"
gate_first="check-gate-parallel.sh check-bounded-run.sh check-bench.sh check-ref-metal.sh check-metalfx-report.sh check-ios.sh check-scenario-parsers.sh check-unit-sanitizers.sh check-video-menu.sh check-identity-env.sh"

# The harness checks a change cannot affect are left out (TASK227), as a
# pull request's CI leaves them out (TASK211, docs/runbook/TASK211.md). The
# changed paths are the commits since the merge base of HEAD and
# refs/remotes/origin/main, and the staged and unstaged files, and the
# untracked files beside such a change (FIX337), each read NUL-delimited; scripts/ci-select.sh chooses the harness checks
# from them with tests/ci-map.txt. Only a harness check is ever left out,
# and one that is chosen runs whole. Every check runs, with one line that
# says why, on GATE_ALL=1, with no selector or an empty or unreadable map,
# no origin/main, no merge base, a git that fails, and a selector that
# fails (it does, for a map that names no harness check: one rule, in
# scripts/ci-select.sh, FIX337), or prints a name it was not given or one
# twice. A selector that, with none of these doubts,
# chooses no harness check for the change (each changed path a "product"
# one) leaves every harness check out, as a pull request's CI does, with
# one line that says so (FIX312, docs/runbook/FIX312.md). A change that only
# adds lines to tests/ci-map.txt and tests/ci-checks.txt is judged by the map
# at the merge base, in CI by the one at HEAD^1 (--base, PERF5). The
# checks left out are taken from the scheduler's glob below by GLOBIGNORE
# (its line stays as it is) and from gate_first, since the scheduler
# refuses a name it is not given; a shell that ignores GLOBIGNORE runs
# every check. Paths are never printed, only check names.
#
# The mutants (TASK257, TASK310), as CI leaves them out: when the checks were
# chosen with no doubt (no harness check included), the selector's mutants mode names the checks, harness,
# fast, fast2 or ios, whose mutants no changed path reaches (the "mutants" lines of
# the map), and each one that runs gets CHECK_<NAME>_MUTANTS=0: it runs its
# plain cases alone. Every mutant runs whenever every check does (each reason
# above), and when that selector fails or prints a name that is not a
# check it was given, or one twice.
#
# A change of text only (PERF16, docs/runbook/PERF16.md) runs the short check:
# the checks that read a text, and no build, unit test or other check. When
# the checks were chosen with no doubt, scripts/text-select.sh, in its version
# at the merge base, decides from the same changed paths and names those
# checks. The gate is the full one, as above, when it says no, is not there or
# fails, or prints no name, one that is not a check, or one twice.
gate_why=
gate_skip=
gate_tmp=
gate_hall=
gate_hsel=
gate_names=
gate_odd=
gate_none=
for gate_t in tests/check-*.sh; do
	case ${gate_t#tests/} in *[!A-Za-z0-9._-]*) gate_odd=1 ;; esac
	if [ -f "$gate_t" ]; then
		gate_names="$gate_names${gate_names:+ }${gate_t#tests/}"
	fi
done
# gate_list <file> <names>: the lines of <file> on one line, when each is
# one of <names> and none is there twice; fails otherwise
gate_list() {
	_gl=
	while IFS= read -r _gn || [ -n "$_gn" ]; do
		case $_gn in '' | *[!A-Za-z0-9._-]*) return 1 ;; esac
		case " $2 " in *" $_gn "*) ;; *) return 1 ;; esac
		case " $_gl " in *" $_gn "*) return 1 ;; esac
		_gl="$_gl${_gl:+ }$_gn"
	done < "$1"
	printf '%s' "$_gl"
}
# gate_paths <base>: every changed path, each ended by a NUL: the tree's
# difference from <base>, every path a commit since it touched (with a
# stale origin/main the lane can hold main commits after <base>, and a path
# one of them changed and the lane set back is in CI's list, not in the
# tree's difference; --cc adds what a merge changed beyond its parents),
# the index and the work tree; gate_untracked adds the untracked files, only
# where a path is there already (FIX337: with none, the list stays empty and
# the selector runs every harness check, as the nightly run does; an untracked
# doc must not turn "no change" into "no harness check")
gate_paths() {
	git diff --no-renames --no-relative --no-ext-diff --no-color --name-only -z "$1" HEAD -- &&
		git log --format= --name-only -z --no-renames --no-relative --no-ext-diff --no-color --cc "$1..HEAD" -- &&
		git diff --cached --no-renames --no-relative --no-ext-diff --no-color --name-only -z -- &&
		git diff --no-renames --no-relative --no-ext-diff --no-color --name-only -z --
}
gate_untracked() {
	git ls-files -z --others --exclude-standard --full-name
}
# (the names go to the selector unquoted: each holds no blank and no glob
# character, or every check runs)
# shellcheck disable=SC2086
if [ "${GATE_ALL:-}" = 1 ]; then
	gate_why="GATE_ALL=1"
elif [ ! -f scripts/ci-select.sh ] || [ ! -f tests/ci-map.txt ] || [ ! -r tests/ci-map.txt ] || [ ! -s tests/ci-map.txt ]; then
	gate_why="no selector, or an empty or unreadable map (scripts/ci-select.sh, tests/ci-map.txt)"
elif [ -z "$gate_names" ] || [ -n "$gate_odd" ]; then
	gate_why="no check, or a check name the selection does not take"
elif ! gate_tmp=$(mktemp -d "${TMPDIR:-/tmp}/gate-select.XXXXXX" 2> /dev/null); then
	gate_tmp=
	gate_why="no scratch directory"
elif ! bash scripts/ci-select.sh tests/ci-map.txt harness - $gate_names > "$gate_tmp/all" 2> /dev/null ||
	! gate_hall=$(gate_list "$gate_tmp/all" "$gate_names"); then
	gate_why="the selector failed on the map, or printed a name it was not given"
elif ! git rev-parse -q --verify 'refs/remotes/origin/main^{commit}' > /dev/null 2>&1; then
	gate_why="no origin/main (refs/remotes/origin/main)"
elif ! gate_base=$(git merge-base HEAD refs/remotes/origin/main 2> /dev/null) || [ -z "$gate_base" ]; then
	gate_why="no merge base of HEAD and origin/main"
elif ! gate_paths "$gate_base" > "$gate_tmp/changed" 2> /dev/null ||
	{ [ -s "$gate_tmp/changed" ] && ! gate_untracked >> "$gate_tmp/changed" 2> /dev/null; }; then
	gate_why="git failed to list the changed paths"
elif ! bash scripts/ci-select.sh tests/ci-map.txt harness "$gate_tmp/changed" --base "$gate_base" $gate_names > "$gate_tmp/sel" 2> /dev/null ||
	! gate_hsel=$(gate_list "$gate_tmp/sel" "$gate_hall"); then
	gate_why="the selector failed on the changed paths, or printed a name it was not given"
elif [ -z "$gate_hsel" ]; then
	gate_none=1
fi
# (read once, above: a check that runs a copy of this script would get the
# answer meant for this gate, and so would a make; FIX557)
unset GATE_ALL
gate_mut=
# shellcheck disable=SC2086
if [ -z "$gate_why" ] && [ -n "$gate_tmp" ]; then
	if ! bash scripts/ci-select.sh tests/ci-map.txt mutants "$gate_tmp/changed" --base "$gate_base" $gate_names > "$gate_tmp/mut" 2> /dev/null ||
		! gate_mut=$(gate_list "$gate_tmp/mut" "$gate_names"); then
		gate_mut=
	fi
fi
if [ -z "$gate_why" ] && [ -n "$gate_tmp" ]; then
	if ! git show "$gate_base:scripts/text-select.sh" > "$gate_tmp/text-select" 2> /dev/null ||
		! bash "$gate_tmp/text-select" "$gate_base" "$gate_tmp/changed" > "$gate_tmp/text" 2> /dev/null ||
		! gate_text=$(gate_list "$gate_tmp/text" "$gate_names"); then
		gate_text=
	fi
fi
if [ -n "$gate_tmp" ]; then
	rm -rf "$gate_tmp"
fi
if [ -z "$gate_why" ]; then
	for gate_t in $gate_hall; do
		case " $gate_hsel " in *" $gate_t "*) ;; *) gate_skip="$gate_skip${gate_skip:+ }$gate_t" ;; esac
	done
fi
if [ -n "$gate_text" ]; then
	gate_skip=
	for gate_t in $gate_names; do
		case " $gate_text " in *" $gate_t "*) ;; *) gate_skip="$gate_skip${gate_skip:+ }$gate_t" ;; esac
	done
fi
if [ -n "$gate_skip" ]; then
	# not exported (allexport from SHELLOPTS in the environment would): the
	# scheduler's glob needs it, the scheduler and the checks must not see it
	set +a
	GLOBIGNORE=
	for gate_t in $gate_skip; do
		GLOBIGNORE="$GLOBIGNORE${GLOBIGNORE:+:}tests/$gate_t"
	done
	for gate_t in tests/check-*.sh; do
		case " $gate_skip " in *" ${gate_t#tests/} "*) gate_why="this shell ignores GLOBIGNORE" ;; esac
	done
	if [ -n "$gate_why" ]; then
		unset GLOBIGNORE
		gate_skip=
		gate_text=
	fi
fi
# gate_serial and gate_first keep only the checks that run: the scheduler
# refuses a name it is not given
gate_keep=
for gate_t in $gate_serial; do
	case " $gate_skip " in *" $gate_t "*) ;; *) gate_keep="$gate_keep${gate_keep:+ }$gate_t" ;; esac
done
gate_serial=$gate_keep
gate_keep=
for gate_t in $gate_first; do
	case " $gate_skip " in *" $gate_t "*) ;; *) gate_keep="$gate_keep${gate_keep:+ }$gate_t" ;; esac
done
gate_first=$gate_keep
gate_mrun=
if [ -z "$gate_why" ]; then
	for gate_t in $gate_mut; do
		case " $gate_skip " in *" $gate_t "*) continue ;; esac
		gate_v=$(printf '%s' "${gate_t%.sh}" | tr 'abcdefghijklmnopqrstuvwxyz-' 'ABCDEFGHIJKLMNOPQRSTUVWXYZ_')_MUTANTS
		case $gate_v in *[!A-Z0-9_]*) continue ;; esac
		export "$gate_v=0"
		gate_mrun="$gate_mrun${gate_mrun:+ }$gate_t"
	done
fi
if [ -n "$gate_why" ]; then
	gate_say "test.sh: every check runs: $gate_why"
elif [ -n "$gate_text" ]; then
	gate_say "test.sh: the short check: every path changed since the merge base with origin/main is a text that no build, unit test or other check reads (scripts/text-select.sh; GATE_ALL=1 runs the full gate); only these run: $gate_text"
elif [ -n "$gate_none" ] && [ -n "$gate_skip" ]; then
	gate_say "test.sh: no harness check runs, as in CI: the selector chose none, since no path changed since the merge base with origin/main is one a harness check reads (tests/ci-map.txt; GATE_ALL=1 runs them); left out: $gate_skip"
elif [ -n "$gate_skip" ]; then
	gate_say "test.sh: harness checks left out, as CI leaves them out: no path changed since the merge base with origin/main is one they read (tests/ci-map.txt; GATE_ALL=1 runs them): $gate_skip"
else
	gate_say "test.sh: no harness check is left out: the change reaches every one"
fi
if [ -n "$gate_mrun" ]; then
	gate_say "test.sh: mutants not run, as in CI: no path changed since the merge base with origin/main is one they change or read (tests/ci-map.txt; the nightly run, a push to main that runs the suite, and GATE_ALL=1 run them): $gate_mrun"
fi
# Does this Mac's GPU trace rays, and does it answer at all? rt_need
# (scripts/lib/rt-device.sh) is what the light probe's line must then start
# with. A question with no answer ends the gate: it is not a no. Where the
# graphics have stopped (TASK413) no check is started, and gate_exit says what
# to do; the scheduler asks again with the same program (GATE_ASK, gate_draws).
# The short check starts nothing that draws, so it asks nothing. A tree without
# the light probe has nothing to ask for (check-ref-metal.sh fails without that
# source, but only where it built ref_metal.metallib: with no Metal compiler it
# skips the probe and passes).
unset GATE_ASK
if [ -z "$gate_text" ] && [ "$(uname -s)" = Darwin ] && [ -f tests/metal/rmb_light_probe.m ]; then
	gate_step=mktemp
	if [ -z "$gate_hdrd" ]; then
		echo "test.sh: mktemp made no directory in TMPDIR, so whether this Mac's GPU can run the HDR GPU probe is not known" >&2
		exit 1
	fi
	gate_step="tests/metal/rt_device.m"
	. scripts/lib/rt-device.sh
	gate_q=0
	rt_ask "$gate_hdrd" || gate_q=$?
	[ "$gate_q" -ne 2 ] || exit 3 # (gate_exit says what to do, and makes it a 1)
	if [ "$gate_q" -ne 0 ]; then
		echo "test.sh: tests/metal/rt_device.m gives no answer, so whether this Mac's GPU can run the HDR GPU probe is not known" >&2
		exit 1
	fi
	gate_step=
	GATE_ASK=$gate_hdrd/rt_device
	GATE_DRAWS=$gate_draws
	export GATE_ASK GATE_DRAWS
fi
# The scheduler runs in the background so that a SIGHUP, SIGINT or SIGTERM
# to this script is acted on at once (a trap waits for a command in the
# foreground to end): gate_stop passes it on as SIGTERM, which ends the
# scheduler and every check it runs, waits for that, and fails the gate.
# Job control is on for that one command: it leads a process group of its
# own, with the supervisor of each check it runs, so a SIGKILL to this
# script's group leaves them to end every check (below), and it keeps
# SIGINT and SIGQUIT as this script got them (a command started in the
# background without job control ignores both; each check gets every
# signal at its default from its supervisor either way). GATE_PARENT=$$ names
# this script to it: when this script dies, by any signal (SIGKILL too,
# which no trap sees), the scheduler sees it within one poll and ends every
# check, as on SIGTERM. Under the lock a SIGKILL to the caller's process
# group kills the lock shell, not this script: the watcher above sees that
# and sends this script the SIGTERM, so the same holds there.
#
# The child forked for each background start here (the watcher above, the
# scheduler below) is in a process group of its own with SIGTTOU at its
# default before its exec, and a line the shell writes there (under load
# bash's "child setpgid (<pid> to <pid>): Operation not permitted", the
# side of that race the parent's call already won) goes to this script's
# standard error: on a terminal set to tostop it would stop that child and
# hang the gate (FIX176). So that standard error is /dev/null for the fork
# alone; the scheduler gets this script's back on fd 3.
# One run of check-pre-push-hook per gate (TASK305): check-identity-env runs
# it under a hostile git environment, the stricter of its two runs, so the
# gate leaves its standalone run to that check (it says so and passes); CI,
# which does not run identity-env, and a run by hand still run it whole.
# FIX307: the hand-off holds only when check-identity-env.sh is one of the
# checks the scheduler is given below, read from the same glob after the
# harness selection's GLOBIGNORE (gate_skip goes nowhere else) and
# executable; otherwise the variable is cleared, a caller's value included,
# and check-pre-push-hook runs whole.
unset GATE_PRE_PUSH_IN_IDENTITY_ENV
for gate_t in tests/check-*.sh; do
	if [ "$gate_t" = tests/check-identity-env.sh ] && [ -f "$gate_t" ] && [ -x "$gate_t" ]; then
		GATE_PRE_PUSH_IN_IDENTITY_ENV=1
		export GATE_PRE_PUSH_IN_IDENTITY_ENV
	fi
done
# The short check has no check-pre-push-hook.sh: it reads no text, so nothing
# is handed off, and check-identity-env leaves that run out too (minutes).
unset CHECK_IDENTITY_ENV_PRE_PUSH
if [ -n "$gate_text" ]; then
	GATE_PRE_PUSH_IN_IDENTITY_ENV= CHECK_IDENTITY_ENV_PRE_PUSH=0
	export CHECK_IDENTITY_ENV_PRE_PUSH
fi
# the quick stage (gate_quick above): the scheduler runs these first, and
# none of the others when one fails
GATE_QUICK=$gate_quick
[ -z "$gate_text" ] || GATE_QUICK= # (one stage: its longest check starts first)
export GATE_QUICK
# the per-check seconds for the record (gate_record above)
GATE_TIMES=$gate_ctimes
export GATE_TIMES
gate_sched=
gate_stop() {
	gate_unwatch
	if [ -n "$gate_lock_shell" ]; then
		_gp=$(ps -o ppid= -p "$$" 2> /dev/null | tr -d ' ')
		if [ -n "$_gp" ] && [ "$_gp" != "$gate_lock_shell" ]; then
			# the caller's output may be a pipe nobody reads any more
			trap '' PIPE
			echo "test.sh: the lock shell (pid $gate_lock_shell) is gone; ending every check" >&2 || :
		fi
	fi
	if [ -n "$gate_sched" ]; then
		kill -s TERM "$gate_sched" 2> /dev/null || :
		wait
	fi
	exit "$1" # (gate_exit writes the signal line, with this status)
}
# (from here on a fail ends this script by errexit: gate_exit reads this)
gate_step=checks
trap 'gate_stop 129' HUP
trap 'gate_stop 130' INT
trap 'gate_stop 143' TERM
set -m
{ 2>&3 3>&- GATE_PARENT=$$ scripts/gate-checks.sh "$gate_serial" "$gate_first" tests/check-*.sh & } 3>&2 2> /dev/null
gate_sched=$!
set +m
wait "$gate_sched"
trap - HUP INT TERM

# a change of text only: no other check, no build and no unit test reads it
if [ -n "$gate_text" ]; then
	gate_step=
	echo "test.sh: the gate passed in $(($(date +%s) - gate_t0)) s: the short check of a change of text only"
	gate_passed=short
	exit 0
fi

gate_step="HDR GPU probe"
gate_hdr_read
case $gate_hdr in
	"$rt_need"*) ;;
	*)
		echo "test.sh: FAILED: this Mac's GPU traces rays ($rt_answer), and the HDR GPU probe did not run whole; see check-ref-metal.sh above" >&2
		exit 1
		;;
esac

gate_step="make server game"
make -B -j"$(sysctl -n hw.ncpu 2>/dev/null || nproc 2>/dev/null || echo 4)" server game
gate_step="make test"
make -B -j"$(sysctl -n hw.ncpu 2>/dev/null || nproc 2>/dev/null || echo 4)" UPDATE_PINS= TEST_ARGS= test
gate_step=
echo "test.sh: the gate passed in $(($(date +%s) - gate_t0)) s"
gate_passed=1
