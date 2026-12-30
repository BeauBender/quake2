#!/bin/sh
# Invariant: the bench harness (scripts/bench/, plan
# docs/plans/bench-harness.md) keeps its contract.
#
# Hermetic: a temporary lock state directory, a temporary store and a
# throwaway git repository under mktemp -d; no engine, no game data, no
# network. The null adapter and case (scripts/bench/adapters/null.sh,
# scripts/bench/cases/null-sleep.case) stand in for a game. It covers:
#   - the lock, on the grant (TASK258 slice 3b-2, one cpu unit here): two
#     concurrent holders run one after the other; a waiter says once that
#     it waits, with its needs and the holder, and gives up with the
#     grant's 75; a TERMed waiter runs nothing; lock status lists the
#     holder and the waiters in grant order with their needs, and lock.log
#     one granted and one freed row per hold; every line of lock status is
#     of a documented kind, in the documented order
#     (t_lock_status_grammar, TASK320); what lock run asks for (no
#     --needs is cpu, --quiet adds timing, bad words and BENCH_LOCK_CPU
#     refused, another count the grant's 78) and a label shown whole;
#     re-entry through BENCH_LOCK_TOKEN alone (a forged, stale or empty
#     token, or a caller's GRANT_TOKEN, waits like anyone), a nested call
#     needing more refused with 69; release on EXIT, TERM and HUP, whole
#     when a signal comes during it, as is the clean-up of any other
#     bench.sh command (t_lock_release_signal), and never
#     blocked by a FIFO where it opens a file (t_lock_release_fifo); the
#     stop of the command's whole process group, before the
#     lock is free, on TERM and on INT to the lock shell's group (Ctrl-C),
#     a grandchild and a command that catches TERM included, with the
#     lock's grace floor; a TERM in the supervisor's fork window, before
#     its pid is stored; a command that stays stopped (a STOP to its
#     group, and stty on a pty from script when there is one) said, its
#     group stopped and the lock freed with 74, with no signal to the lock
#     shell, and one that is continued at once left to run (FIX239);
#     one that is stopped before the supervisor first looks at it the same
#     (t_lock_stop_first, FIX553);
#     a lock shell that writes to a terminal set to tostop starts its
#     command (t_lock_tostop, FIX314);
#     work a command leaves running on a normal exit stopped before the
#     lock is free, with the same grace floor when it catches TERM; no line
#     but the lock shell's own on its output (the lines found shown; the
#     fixture's own shells silenced, and a probe that they are); the
#     command with the caller's standard error and standard input
#     (/dev/null when either is closed); the command's own INT trap; the
#     lock state's records (group, hand and an older harness's pid
#     records, in UTC whatever the TZ, shown by lock status for a live
#     grant); the default state directory and its override, and the
#     outside-repository guard (a relative path, a . or .. segment, a git
#     ceiling, a failing git; a host without git uses the .git walk); a
#     baseline put under lock run --quiet whose run was not quiet stores
#     nothing (the refusal case); a stranger's drift waits for another
#     hold's timing (FIX301); the bridge to an older tree's mkdir lock
#     (t_lock_bridge, t_lock_bridge_zero, t_lock_bridge_status,
#     t_lock_bridge_log, t_lock_hold_ends; FIX324: lock status shows
#     <state>/lock's older holder, with the recorded commands that may still run and no rm -rf
#     beside them, and marks a lock shell still waiting for <state>/lock, a
#     tree older than 3b-1 whose records are in <state>/lock is never
#     reclaimed, and each meeting with an older holder, a pass-through
#     under its hold included, is logged and shown, with a FIFO or a link
#     at <state>/bridge.log neither read nor written);
#   - what it starts itself (FIX354): a case that calls case_start ends
#     every process it started when it ends, also early (t_lock_stop_end
#     plants one in t_lock_stop that TERM does not end) and when the gate
#     stops the check (t_stopped, within the gate's 10 s), and neither it
#     nor the whole check leaves a process with the scratch directory in its
#     arguments: one that is left is a failure that names its pid
#     (t_end_look);
#   - the wall-time bound: it stops a grandchild, bounds a command that
#     ignores TERM, stops the work a command leaves running, ends a
#     stopped command and its group with 124 (HOW=wall) at its wall
#     time, and shows no job notice;
#   - the host token and class line: stable, from system facts only, and
#     free of the identity values tests/check-no-local-identity.sh refuses
#     (hostname -s, whoami, $HOME), with the scrub and the salt tried on
#     synthetic values;
#   - the inputs: the adapter's paths (equal across a documentation-only
#     commit, changed by a src/ edit, a missing path as the "missing"
#     marker), the whole tree without a case, the case's flags, with shasum
#     and with cksum, and a failing, malformed or missing digest tool as an
#     error;
#   - case files: the key whitelist, no evaluation of values, the hash of
#     the normalised content, the name cap of 58;
#   - the store: its layout, a store inside a repository, relative or with
#     a .. segment refused, a set stored whole or not at all (a failed copy or rename
#     leaves the old baseline live), reads that take only the runs of the
#     live set, the live set by number, the runs oldest first, a preflight
#     refusal, the wall-time bound and its default;
#   - statistics against hand-computed values; the drift rule inside, at
#     the edge and outside; compare's table and verdict;
#   - a leading zero (08, 010) refused by every numeric setting and case key
#     the core reads, before anything runs;
#   - the core and bench.sh name no game and no project layout, and use no
#     eval;
#   - the quiet evidence (TASK166), with stubbed readers (snapstub,
#     freqstub; no GPU needed): every new run-file key, the gate's wait,
#     its hold and its bound, a not-quiet set refused by baseline put
#     (the gate ran out, GPU use in a snapshot), the flag in drift and
#     compare (unknown for a set stored without it), the pre-warm's length,
#     its one lock hold with the runs, its thermal stop and drift's
#     pre-warm, the quiet marker's fields, a live one left alone by a nested
#     call, and its removal on every exit
#     (0, another status, a stopped command's 74, TERM
#     and HUP to the lock shell, an outer hold, a measurement), the new case keys, the
#     frequency probe's arithmetic and failures on synthetic dumps, and the
#     host's own snapshot reader printing the stub's keys; and, from the
#     review (round 1): a top line that takes the kernel's name and not an
#     argv[0] the process rewrote, the probe's own reason in the run file,
#     drift's own not-quiet guard, BENCH_GATE_POLL refused before anything
#     runs and each gate nap cut to the time left, the probe built before
#     the gate without a pre-warm, and the readers (snap.source,
#     freq.source) in the run file, drift and compare.
# The tests that do not test the host facts use a fast stand-in for
# system_profiler (fast_profiler). Then the mutants, each applied to
# a copy of scripts/bench/ (or scripts/lib/) and each required to fail the
# test it targets: the records' rules (the release keeping its
# records directory, a record's written= ignored or not written, a start
# time or written= in the local zone), the lock on the grant (a caller's
# GRANT_TOKEN kept, any token taken as the older holder's own, every caller
# taken as covered (FIX301), a pass-through taken as a hold, --quiet without
# timing, BENCH_LOCK_CPU not passed, a bad --needs word passed on, the
# status label read from its last match, the waiting line or a lock.log
# row not written, the grant's --dir ending in /, not_quiet that says
# quiet), the drift rule drops t, the core names a game, the store's
# outside-repository check deleted, the leading-zero refusal dropped; the
# gate without its hold, its bound or its reading, GPU use in a snapshot
# ignored, baseline put or drift's re-measure storing a not-quiet set,
# compare's unknown flag lost, the pre-warm not run, without its thermal
# stop or missing from drift, the snapshots or the frequencies not
# written, the marker not written, not removed or replaced while it is
# live, a bounded run's grace not the caller's, the probe's mean not
# weighted, the host's reader with a key of its own, a top line read from
# comm, the probe's own reason lost, BENCH_GATE_POLL or BENCH_QUIET_TTL
# unchecked, a gate nap not cut, the probe built after the gate, the
# snapshot's reader not named, a stub reader not printed by drift, a field
# of the record line renamed in the runner or in its reader (TASK399), the
# supervisor never taking a stop as seen, lock run without --stopped
# (FIX239), a report of a stop taken for the command's end (FIX553); and
# 28 to this test itself: its fixture gc.sh with its standard error left
# open, six to the clean-up of what a case leaves running (FIX354), a process
# of another user that ended not told from one that runs (FIX492), and 20 to
# its runner (t_workers: a failed item, a name used twice, another list, a
# worker that ended early or found a process left, a process that make would
# wait for, what a killed worker left, not ended or no failure, a process that
# is not the check's ended with it, a worker not waited for or cut off by a
# second signal, a part that is not there or fails by its status, a mutant
# judged by its part alone, an item not listed or taken).
#
# The cases, then the mutants, run in up to three workers, each this file
# again with a scratch directory of its own, and a long test's mutant runs the
# part of the test that refuses it (PERF8, docs/runbook/PERF8.md, "Slice 3").
#
# CHECK_BENCH_MUTANTS=0 (TASK257) runs every test and leaves out the
# mutants' runs: each mutant is still made in its copy, and one that no
# longer applies still fails. Unset, or any other value, every mutant runs.
# Only the gate's selection sets it (scripts/test.sh and
# scripts/ci-checks.sh, from the "mutants" lines of tests/ci-map.txt), when
# no file the mutants edit changed; a push to main and the nightly run never
# set it.
#
# Usage: tests/check-bench.sh [<test>...]   (named tests only, no mutants)
#        tests/check-bench.sh --mutant-inputs   (TASK271: prints and builds
#        and runs nothing; one repo-relative path a line, sorted: every file
#        the mutants edit and every file they read. tests/check-ci-map.sh
#        compares the list with this check's "mutants" and "full" globs in
#        tests/ci-map.txt)
set -eu
export SUPERVISE_LEDGER=/dev/null # what this check starts is no use of the supervisor (TASK232)
cd "$(dirname "$0")/.."
export LC_ALL=C
me=check-bench
REAL=$(pwd -P)/scripts/bench
# the reader of the record line, or a mutant of it (t_record)
ACCEPT=$REAL/../card-acceptance.sh

# The files the mutants edit, as the mutant helper names them: under
# scripts/bench, or under scripts/lib as ../lib/<file>. The mutant helper
# records each file it is given, and the end of the run fails when the
# recorded set is not this one, so the list cannot drift from the mutants.
MUTANT_EDITS="../lib/grant.c ../lib/supervise.c bench.sh core/case.sh core/common.sh core/freq.c core/host.sh core/lock.sh core/measure.sh core/snap.sh core/stats.sh core/store.sh ../lib/supervise.sh"
if [ "${1:-}" = --mutant-inputs ]; then
	[ "$#" -eq 1 ] || { echo "$me: --mutant-inputs takes no other argument" >&2; exit 2; }
	{
		# edited: each in a copy of scripts/bench (or of scripts/lib)
		for _f in $MUTANT_EDITS; do
			case $_f in
			../lib/*) echo "scripts/lib/${_f#../lib/}" ;;
			*) echo "scripts/bench/$_f" ;;
			esac
		done
		# read: the copy holds all of scripts/bench, whose adapters and cases
		# the tests run, the supervisor's source and shell of scripts/lib, and
		# the grant's (core/lock.sh's bench_grant sources grant.sh). The files
		# git tracks, so a stray .DS_Store or .orig is not one; find and ls
		# only where git tracks none of them (a copy outside the repository)
		git ls-files -- scripts/bench 'scripts/lib/supervise*' 'scripts/lib/grant.*' 2> /dev/null | grep . ||
			{ find scripts/bench -type f; ls scripts/lib/supervise* scripts/lib/grant.*; }
		# and the reader of the record line, which t_record runs (TASK399)
		echo scripts/card-acceptance.sh
	} | sort -u
	exit 0
fi
# --worker <phase> <directory> [<case>...]: one of the shells of workers below
WORKER= WDIR=
if [ "${1:-}" = --worker ]; then
	[ "$#" -ge 3 ] || { echo "$me: --worker is this check's own, for a phase, a directory and its cases" >&2; exit 2; }
	WORKER=$2 WDIR=$3
	shift 3
fi

# The identity values, read before anything changes HOME.
id_host=$(hostname -s 2> /dev/null || true)
id_user=$(whoami 2> /dev/null || true)
id_home=${HOME:-}

# Nothing from the caller's environment: no bench setting (a lock token
# from an outer lock would let every lock call here pass through) and no
# git setting or configuration.
for _v in $(env | sed -n 's/^\(BENCH_[A-Za-z0-9_]*\)=.*/\1/p; s/^\(GIT_[A-Za-z0-9_]*\)=.*/\1/p'); do
	unset "$_v"
done
unset XDG_CACHE_HOME

tmp=$(mktemp -d "${TMPDIR:-/tmp}/checkbench.XXXXXX")
mkdir "${tmp:?}/tpl"
export GIT_CONFIG_GLOBAL=/dev/null GIT_CONFIG_NOSYSTEM=1 GIT_TEMPLATE_DIR="${tmp:?}/tpl"
: > "${tmp:?}/pids"
# The bounded path's process supervisor (TASK221): a copy of scripts/bench
# alone (a mutant, a stage) finds scripts/lib through BENCH_SV_LIB, and
# every bounded run here shares one tool cache of this check's own.
BENCH_SV_LIB=$(pwd -P)/scripts/lib
SUPERVISE_CACHE=${tmp:?}/svcache
# the workers of one check build its supervisor and its grant once
if [ -n "$WORKER" ]; then SUPERVISE_CACHE=${WDIR%/*}/svcache; fi
export BENCH_SV_LIB SUPERVISE_CACHE

# pid_running <pid>: 0 while <pid> runs; 1 when it has gone or is a zombie;
# 2 when the check cannot tell: <pid> answers kill -0 but ps gives no answer
# for it, so it may be a zombie or still run (FIX177); when ps gives no
# answer, kill -0 is asked once more, since the pid may have ended and been
# reaped between the two probes, and then it has gone (1). kill -0 needs no ps
# and sends no signal; it is the shell's own (command kill), never a case's
# stand-in. It fails for a pid that has gone and for one another user runs,
# and every pid this check waits for is its own user's: so when it fails, ps
# decides when it answers, and a pid ps gives no answer for has gone. A
# zombie answers kill -0, so it is told from a running pid by ps alone.
pid_running() {
	case $1 in
	'' | 0 | *[!0-9]*) return 1 ;;
	esac
	if ! command kill -0 "$1" 2> /dev/null; then
		_s=$(ps -o stat= -p "$1" 2> /dev/null) || return 1
		case $_s in
		'' | Z*) return 1 ;;
		esac
		return 0
	fi
	_s=$(ps -o stat= -p "$1" 2> /dev/null) || _s=
	case $_s in
	'')
		# ps gave no answer: the pid may have ended since the first probe
		# (and been reaped), so ask kill -0 once more (FIX177, round 1).
		command kill -0 "$1" 2> /dev/null || return 1
		return 2
		;;
	Z*) return 1 ;;
	esac
	return 0
}

# The cleanup list holds a line per process this check started, or read
# from a file, and has not seen end: "<pid> <identity>", the identity taken
# when the pid was put on it: its start time. A pid is signalled only while
# it still runs with that start time: one that has gone, or that ps gives no
# answer for, is not, since the system may have given its pid to another
# process by then (FIX171). The command line is no part of it: a process
# this check started may exec another program after it was put on the list
# (bench.sh baseline put re-execs under the lock), and it is still this
# check's to stop; another process in the pid with the same start time would
# need the pid counter to go round within that second. The same primitive is
# in tests/check-bench-entry.sh.
# pid_id <pid>: the identity of a running <pid>, a checksum of its start
# time as ps prints it; fails when it does not run or ps gives no answer.
pid_id() {
	pid_running "$1" || return 1
	_il=$(ps -o lstart= -p "$1" 2> /dev/null) || return 1
	[ -n "$_il" ] || return 1
	id_of "$_il"
}
# id_of <start time>: the identity of a process started then, a checksum of
# the time in its one form: its words with one blank between them and none
# around them (ps pads it with blanks at the end). Every identity here comes
# from this function (FIX171).
id_of() {
	printf '%s\n' "$1" | awk '{ $1 = $1; print }' | cksum
}
# pid_same <pid> <identity>: <pid> runs and is still the process recorded
# with <identity>; never for an empty <identity>.
pid_same() {
	[ -n "${2:-}" ] || return 1
	_is=$(pid_id "$1") || return 1
	[ "$_is" = "$2" ]
}
# record <pid> [<list>]: puts <pid> on the cleanup list (or on <list>) with
# its identity now. A pid that has already ended, or that ps gives no answer
# for, is put on it with no identity: it is never signalled, and it stays on
# the list until it is forgotten.
record() {
	case_mark "$1"
	_ri=$(pid_id "$1") || _ri=
	printf '%s %s\n' "$1" "$_ri" >> "${2:-${tmp:?}/pids}"
}
# settle <pid>: waits, at most 1 s, until a child this shell has just
# started has become its command (until its exec the child has this shell's
# command line, and env's until env execs the command), so that a signal to
# it reaches the command and not the forked shell. The identity does not
# depend on it: an exec keeps the start time.
self_args=$(ps -o args= -p "$$" 2> /dev/null || true)
settle() {
	_sn=0
	while [ "$_sn" -lt 20 ]; do
		case $(ps -o args= -p "$1" 2> /dev/null || true) in
		"$self_args" | 'env '*) ;;
		*) return 0 ;;
		esac
		sleep 0.05
		_sn=$((_sn + 1))
	done
	return 0
}
# forget <pid>: takes <pid> off the cleanup list once it has been waited for
# or seen gone.
forget() {
	case $1 in
	'' | *[!0-9]*) return 0 ;;
	esac
	grep -v -- "^$1 " "${tmp:?}/pids" > "${tmp:?}/pids.new" || true
	mv "${tmp:?}/pids.new" "${tmp:?}/pids"
}
# collect <pid>: waits for a child this check started (the status is
# wait's), then forgets it.
collect() {
	_cs=0
	wait "$1" || _cs=$?
	forget "$1"
	return "$_cs"
}
# stop_listed <list>: TERM to each pid on <list> that is still the process
# recorded there; nothing else.
stop_listed() {
	sed 's/ .*//' "$1" | sort -u | while read -r _p; do
		if listed_same "$_p" "$1"; then kill -TERM "$_p" 2> /dev/null || true; fi
	done
}
# listed_same <pid> [<list>]: <pid> runs, and one of its lines on the cleanup
# list (or on <list>) holds the identity it has now. stop_listed and reap
# both judge a pid by it, so the two agree whatever older lines the list
# holds for that pid.
listed_same() {
	_ln=$(pid_id "$1") || return 1
	grep -qxF -- "$1 $_ln" "${2:-${tmp:?}/pids}"
}

# ---- What a case leaves running (FIX354). -----------------------------
# A case that calls case_start ends every process it started when its
# subshell ends, also when it fails early or a mutant
# makes it: case_end, its EXIT trap. CASE_PIDS is its own list, in the
# shell and not in a file, so it outlives the scratch directory: a word
# "<pid>@<start time>" for each pid the case recorded (record, and a pid
# file of its own) and, from case_mark, for each process below it and each
# member of a process group one of these is in. The check's own group is
# never taken as one. The children of the case's own subshell count too
# (CASE_SELF is its pid), so one a signal finds started and not yet
# recorded is ended as well. A word stands for a process only while that
# pid has that start time.
CASE_ON=
CASE_SELF=
CASE_PIDS=
CASE_LIVE=
# The signals case_end sends, in order, and the seconds it waits after
# each; how long it, and the check's cleanup, then look for what is left.
# The mutants end-dropped and end-no-kill change CASE_SIGS.
CASE_SIGS='TERM KILL'
CASE_WAIT=12
CASE_LOOK=5
END_LOOK=30
# how often both look: LOOKS times a second, with a nap of LOOK_NAP between
LOOKS=10
LOOK_NAP=0.1
# a worker of t_workers' short lists: one of the cases, that looks 1 s
if [ "$WORKER" = probe ]; then WORKER=cases END_LOOK=1; fi
# stop_soon: a signal ends this run, or comes while it already ends. The
# gate sends the check's group TERM and KILL 10 s later (gate_grace in
# scripts/gate-checks.sh), so the clean-up has to be through well before
# that: these waits, also for one that has begun (left_over's _lo_s). Two
# looks a second then: each is a ps of every process, and on a busy host ten
# of them took three seconds (FIX499).
stop_soon() {
	CASE_WAIT=2 CASE_LOOK=1 END_LOOK=1 LOOKS=2 LOOK_NAP=0.5 _lo_s=1 _wb=0 STOPPING=1
}
STOPPING=
# on_signal: from here a signal ends this shell through its EXIT trap, with
# those waits. The trap runs once the command in the foreground has ended:
# for a worker that is the case or the mutant, for the check's main shell the
# make of the whole phase. The gate signals the group, so each cleans up
# first, and make ends when its workers have; a signal to the main shell
# alone waits for the end of the phase. make sends its workers a TERM too: a
# second signal is ignored until the clean-up has a trap of its own, or it
# would end the EXIT trap that has just begun.
on_signal() {
	trap 'end_by 129' HUP
	trap 'end_by 130' INT
	trap 'end_by 143' TERM
}
end_by() {
	trap '' HUP INT TERM
	stop_soon
	STOPPED=$1
	exit "$1"
}
STOPPED=
# case_walk [<pid>]: sets CASE_LIVE to the words of the case's processes
# that run now, <pid> included, and adds them to CASE_PIDS. 2 when ps does
# not list this shell, so it cannot tell, and CASE_LIVE is then an older
# walk's.
case_walk() {
	# exec: this ps is then itself a child of this shell, told by its name
	_cw=$(exec ps -axww -o pid=,ppid=,pgid=,stat=,lstart=,ucomm= 2> /dev/null) || _cw=
	_cr=0
	_cw=$(printf '%s\n' "$_cw" | awk -v self="$CASE_SELF" -v add="${1:-}" -v have="$CASE_PIDS" '
		function take(p) { mine[p] = 1; if (pg[p] != pg[self]) grp[pg[p]] = 1; more = 1 }
		$1 ~ /^[0-9]+$/ && $4 !~ /^Z/ { pp[$1] = $2; pg[$1] = $3; id[$1] = $1 "@" $5 "_" $6 "_" $7 "_" $8 "_" $9; name[$1] = $10 }
		END {
			if (!(self in pp)) exit 2
			n = split(have, h, " ")
			for (i = 1; i <= n; i++) { p = h[i]; sub(/@.*/, "", p); if (p in id && id[p] == h[i]) take(p) }
			if (add in pp && add != self) take(add)
			for (p in pp) if (pp[p] == self && name[p] != "ps") take(p)
			while (more) {
				more = 0
				for (p in pp) if (p != self && !(p in mine) && (pp[p] in mine || pg[p] in grp)) take(p)
			}
			for (p in mine) printf "%s ", id[p]
		}') || _cr=2
	[ "$_cr" -eq 0 ] || return 2
	CASE_LIVE=$_cw
	for _cp in $CASE_LIVE; do
		case " $CASE_PIDS " in
		*" $_cp "*) ;;
		*) CASE_PIDS="$CASE_PIDS $_cp" ;;
		esac
	done
	return 0
}
# case_live: CASE_LIVE as ps confirms it now, and empty when it cannot: no
# signal goes to a pid on an older walk's word. Twice, since the signal
# that ends the case may have ended the first ps.
case_live() {
	case_walk || case_walk || CASE_LIVE=
}
# case_mark [<pid>]: puts <pid> and what runs below it on the case's list;
# nothing outside such a case.
case_mark() {
	[ -n "$CASE_ON" ] || return 0
	case_walk "${1:-}" || true
}
# case_mark_files <file...>: case_mark for the pid each pid file holds,
# while the process there has this case's scratch directory in its
# arguments: a pid read from a file may be another process's by now.
case_mark_files() {
	for _cf in "$@"; do
		_cq=$(cat "$_cf" 2> /dev/null) || _cq=
		case $_cq in
		'' | *[!0-9]*) continue ;;
		esac
		case $(ps -ww -o args= -p "$_cq" 2> /dev/null) in
		*"/${tmp##*/}/${E##*/}/"*) case_mark "$_cq" ;;
		esac
	done
}
# left_over <seconds> <path under the scratch directory>...: whether a
# process has one of these directories in its arguments ("" is the whole
# scratch directory), looked at until there is none, at most <seconds>: a
# process may be just ending. 0 with a line for each in LEFT; 1 when there
# is none; 2 when ps does not list this shell, so it cannot tell. The
# directory is matched as "/<name mktemp gave>/<path>/": a program may have
# resolved what stands before it, no other check has that name, and ps is
# read before awk, whose arguments hold it, starts. With LEFT_OF, the start of
# a worker's command line, only the shells of this check's workers and of
# their cases count: in its process group, and with the command line make gave
# the worker, from its first word to the directory. One that only quotes that
# line is someone else's.
LEFT_OF=
left_over() {
	_lo_s=$1
	shift
	_lo_n=0
	while :; do
		_lo_p=$(ps -axww -o pid=,pgid=,stat=,args= 2> /dev/null) || _lo_p=
		_lo_st=0
		LEFT=$(printf '%s\n' "$_lo_p" | awk -v self="$$" -v d="/${tmp##*/}/" -v w="$*" -v t="$tmp" -v b="$REAL" -v c="${REAL%/scripts/bench}" -v of="$LEFT_OF" '
			function mask(s, p, r,   i) {
				while ((i = index(s, p)) > 0) s = substr(s, 1, i - 1) r substr(s, i + length(p))
				return s
			}
			function worker(s) {
				s = s " "
				return index(s, of " cases " t "/cases ") == 1 || index(s, of " mutants " t "/mutants ") == 1 || index(s, of " probe " t "/probe ") == 1
			}
			$1 == self { seen = 1; group = $2; next }
			$3 ~ /^Z/ { next }
			{
				n = split(w, a, " ")
				hit = n == 0 && index($0, d)
				for (i = 1; i <= n; i++) if (index($0, d a[i] "/")) hit = 1
				if (!hit) next
				p[++k] = $1
				g[k] = $2
				sub(/^[ \t]*[0-9]+[ \t]+[0-9]+[ \t]+[^ \t]+[ \t]+/, "")
				l[k] = $0
			}
			END {
				if (!seen) exit 2
				for (i = 1; i <= k; i++) {
					if (of != "" && (g[i] != group || !worker(l[i]))) continue
					print "pid " p[i] ": " substr(mask(mask(mask(l[i], t, "<tmp>"), b, "<bench>"), c, "<repo>"), 1, 200)
				}
			}') || _lo_st=2
		[ "$_lo_st" -eq 0 ] && [ -z "$LEFT" ] && return 1
		[ "$_lo_n" -lt $((_lo_s * LOOKS)) ] || return "$_lo_st"
		sleep "$LOOK_NAP"
		_lo_n=$((_lo_n + 1))
	done
}
# left_none <seconds> <what> <path...>: left_over, said: false, with a line
# for each process that is left, or when the check cannot tell.
left_none() {
	_lw=$2
	_lq=$1
	shift 2
	_ls_r=0
	left_over "$_lq" "$@" || _ls_r=$?
	case $_ls_r in
	1) return 0 ;;
	2) echo "$me: $_lw: cannot tell whether a process was left running: ps does not list this check" ;;
	*) printf '%s\n' "$LEFT" | sed "s/^/$me: $_lw: still runs with the scratch path in its arguments: /" ;;
	esac
	return 1
}
# case_start: the calling case's processes are listed from here, and ended
# when its subshell ends.
case_start() {
	CASE_ON=1
	CASE_PIDS=
	# $$ is the check's main shell, in a subshell too
	CASE_SELF=$(exec sh -c 'echo "$PPID"')
	_ok=0 # whoever runs the case sets it when the case has passed
	trap case_end EXIT
	on_signal # without it a subshell that a signal ends runs no EXIT trap
}
# case_gone: waits, CASE_WAIT seconds at most, until none of the case's
# processes runs
case_gone() {
	_cg=0
	while ! case_walk || [ -n "$CASE_LIVE" ]; do
		[ "$_cg" -lt $((CASE_WAIT * LOOKS)) ] || return 1
		sleep "$LOOK_NAP"
		_cg=$((_cg + 1))
	done
	return 0
}
# case_end: TERM to each process of the case that still runs, KILL to each
# that runs CASE_WAIT seconds later (a lock shell gives a command that
# catches TERM its grace floor first), each only as the process recorded;
# then none may be left with the case's scratch directory, or its mutant's,
# in its arguments. The subshell's status stays, or is 1.
case_end() {
	_ce=$?
	set +e
	unset -f kill ps 2> /dev/null
	trap stop_soon INT TERM HUP
	for _sg in $CASE_SIGS; do
		case_mark_files "${E:?}"/gc.* "${E:?}/s2/pid" "${E:?}/l2/pid"
		case_live
		for _cp in $CASE_LIVE; do kill -s "$_sg" "${_cp%%@*}" 2> /dev/null; done
		if case_gone; then break; fi
	done
	_cm=
	[ "$R" = "$REAL" ] || _cm=${R##*/}
	# shellcheck disable=SC2086 # no word for the real tree
	left_none "$CASE_LOOK" "${E##*/}" "${E##*/}" $_cm || _ce=1
	[ "$_ok" = 1 ] || [ "$_ce" != 0 ] || _ce=1
	exit "$_ce"
}

# worker_lists: the cleanup lists of the workers that did not clean up.
# worker_shells, worker_listed: the pids of what those left: their own shells
# and those of their cases (LEFT_OF), and what is on the lists, while it is
# the process recorded there. Both run in a shell of their own.
worker_lists() {
	for _wq in cases mutants probe; do
		for _wp in "${tmp:?}/$_wq"/checkbench.*/pids; do [ ! -f "$_wp" ] || printf '%s\n' "$_wp"; done
	done
}
worker_shells() {
	LEFT_OF="sh tests/${0##*/} --worker"
	left_over 0 || :
	printf '%s\n' "$LEFT" | sed -n 's/^pid \([0-9]*\): .*/\1/p'
}
worker_listed() {
	worker_lists | while IFS= read -r _wp; do
		sed 's/ .*//' "$_wp" | sort -u | while read -r _p; do
			if listed_same "$_p" "$_wp"; then echo "$_p"; fi
		done
	done
}
# workers_left: a worker that was killed made no clean-up, so its scratch
# directory is still there; the shell of its case goes on without it. That and
# what the worker had listed are ended here, TERM and then KILL, each named,
# and the check fails. A shell that gets TERM cleans up after its case, 5 s at
# most (stop_soon: CASE_WAIT twice and CASE_LOOK), so its KILL comes after
# CASE_WAIT, 12 s; when a signal ends this run it gets none, since it had the
# signal too. The worst case is then a worker that was killed and a TERM: make
# waits 6 s for the others (those 5 s and END_LOOK), then CASE_WAIT 2 s here
# and END_LOOK 1 s, 9 s in all: less than the gate's 10 s before its KILL.
workers_left() {
	[ -n "$(worker_lists)" ] || return 0
	_ok=
	echo "$me: at its end: a worker did not clean up"
	_wb=$CASE_WAIT
	for _sg in TERM KILL; do
		_wv=$({ [ "$_sg" = KILL ] && [ -n "$STOPPING" ] || worker_shells; worker_listed; } | sort -u | tr '\n' ' ')
		[ -n "$_wv" ] || return 0
		echo "$me: at its end: $_sg to what a worker left: pid $_wv"
		# shellcheck disable=SC2086 # a list of pids
		kill -s "$_sg" $_wv 2> /dev/null || :
		for _wp in $_wv; do
			until wait_gone 0 "$_wp" || [ "$_wb" -le 0 ]; do
				_wb=$((_wb - 1))
				wait_gone 1 "$_wp" || :
			done
		done
	done
}

cleanup() {
	# A signal inside a decoy window runs this with decoy's kill and ps
	# still defined, so they go first (FIX171, round 2; t_decoy_term).
	unset -f kill ps 2> /dev/null || true
	trap stop_soon INT TERM HUP
	# Stop any process this check started that still runs; nothing else.
	stop_listed "${tmp:?}/pids"
	workers_left
	# Then none may be left (FIX354): one that is, is named, and not ended
	# here, since nothing recorded it. A lock shell that TERM reached just
	# now may give its command 20 s.
	left_none "$END_LOOK" "at its end" || _ok=
	# (a signal may have come while a test had a mode taken away; a directory
	# that is left makes the check red)
	rm -rf "${tmp:?}" 2> /dev/null || { chmod -R u+rwx "${tmp:?}" || :; rm -rf "${tmp:?}"; } || _ok=
	[ "${_ok:-}" = 1 ] || exit "${STOPPED:-1}"
}
_ok=0
trap cleanup EXIT
on_signal

R=$REAL
MUTANT=
fails=0
bad() {
	echo "$me: $*"
	fails=$((fails + 1))
	if [ -n "$MUTANT" ]; then exit 1; fi
}
# outlived <pid> <text> [<reporter>]: a negative assertion, that <pid> has
# ended (FIX179). <reporter> (default bad) is called with <text> while <pid>
# runs, and with "cannot tell whether pid <pid> outlived it ..." in front of
# <text> while pid_running cannot tell (2): a pid ps gives no answer for is
# never taken as ended.
outlived() {
	_ov=0
	pid_running "$1" || _ov=$?
	case $_ov in
	0) "${3:-bad}" "$2" ;;
	2) "${3:-bad}" "cannot tell whether pid $1 outlived it, ps gives no answer for it: $2" ;;
	esac
	return 0
}
# forget_ended <pid>: takes <pid> off the cleanup list once it has gone (1).
# While it runs (0) it stays; while pid_running cannot tell (2) it stays too,
# and that is a failure, since a pid dropped from the list is never stopped
# by the cleanup (FIX179).
forget_ended() {
	_fe=0
	pid_running "$1" || _fe=$?
	case $_fe in
	1) forget "$1" ;;
	2) bad "cannot tell whether pid $1 ended, ps gives no answer for it: it stays on the cleanup list" ;;
	esac
	return 0
}
B() {
	sh "$R/bench.sh" "$@"
}
# start <command...>: runs it in the background (BG), recorded for cleanup.
start() {
	"$@" &
	BG=$!
	settle "$BG"
	record "$BG"
}
# wait_gone <seconds> <pid>: 0 once <pid> is seen gone, and then it is
# forgotten; past <seconds>, 1 while it still runs and 2 while the check
# cannot tell (pid_running): a pid that ps gives no answer for is never
# taken as gone (FIX177).
wait_gone() {
	_n=0
	while :; do
		_wg=0
		pid_running "$2" || _wg=$?
		case $_wg in
		0) _wg=1 ;;
		1) break ;;
		esac
		[ "$_n" -lt $(($1 * 10)) ] || return "$_wg"
		sleep 0.1
		_n=$((_n + 1))
	done
	forget "$2"
	return 0
}
# reap <pid> [<seconds>]: after a failed wait, ends a process this check
# started (TERM, which its trap turns into a stop of its command; KILL after
# <seconds>, 30 by default). True once <pid> has gone: only then may the
# caller wait for it. Each of the two signals goes only while listed_same
# holds for <pid> (FIX171): the KILL comes 30 s after the TERM, time enough
# for the system to give the pid to another process. A pid that runs but is
# not on the list, was listed with no identity, has another identity now,
# or that ps gives no start time for, gets no signal; that is a failure,
# said, and reap is false, since nothing would bound a wait for that
# process. So is a pid that ps gives no answer for at all while it answers
# kill -0 (the check cannot tell whether it runs, FIX177), and a pid that
# still runs 30 s after its KILL.
reap() {
	if ! listed_same "$1"; then
		reap_skip TERM "$1"
		return
	fi
	kill -TERM "$1" 2> /dev/null || true
	wait_gone "${2:-30}" "$1" && return 0
	if ! listed_same "$1"; then
		reap_skip KILL "$1"
		return
	fi
	kill -KILL "$1" 2> /dev/null || true
	wait_gone 30 "$1" && return 0
	bad "reap: pid $1 still runs 30 s after its KILL, so it is not waited for"
	return 1
}
# reap_skip <signal> <pid>: the signal reap did not send; true when <pid>
# has gone, a failure (said) and false while it still runs or the check
# cannot tell (FIX177).
reap_skip() {
	_rk=0
	wait_gone 0 "$2" || _rk=$?
	case $_rk in
	0) return 0 ;;
	2) bad "reap: no $1 to pid $2: it answers kill -0 and ps gives no answer for it, so the check cannot tell whether it still runs, and it is not waited for" ;;
	*) bad "reap: no $1 to pid $2: it is not the process this check recorded (another identity, none, or no answer from ps), so it is not waited for" ;;
	esac
	return 1
}
# decoy <how> <identity>: sets _id, the identity one run of a signal site
# checks, for a site that signals a pid read from a file (FIX171, round 1):
# another (other), none (none), <identity> with ps giving no answer (nops),
# or <identity> itself (own). For each but own, kill only notes the signal
# it is asked for in $E/decoy.sig and sends nothing, so the site runs on
# the real process and no signal reaches it.
decoy() {
	_id=$2
	: > "${E:?}/decoy.sig"
	case $1 in
	own) return 0 ;;
	other) _id=$(id_of 'Thu Jan  1 00:00:00 2026') ;;
	none) _id= ;;
	nops) ps() { return 1; } ;;
	esac
	kill() { printf '%s\n' "$*" >> "${E:?}/decoy.sig"; }
}
# decoy_end <how> <text>: after that run, kill and ps are the system's
# again, and a signal the site asked for is a failure, <text>.
decoy_end() {
	[ "$1" != own ] || return 0
	unset -f kill ps
	[ ! -s "${E:?}/decoy.sig" ] || bad "$2: $1: a signal went to a process that is not the one read: $(tr '\n' ' ' < "${E:?}/decoy.sig")"
}
# ended <seconds> <pid> [<text>]: true once <pid>, a child this check
# started, has ended within <seconds>. Past them, <text> (when given) is a
# failure, <pid> is reaped, and ended is true only when reap ended it: the
# caller waits for <pid> (collect) only then.
ended() {
	wait_gone "$1" "$2" && return 0
	[ -z "${3:-}" ] || bad "$3"
	reap "$2"
}
# reap_lint <file> <helpers>: prints each line of <file> that holds the word
# reap (not reaped, reap_skip or t_reap_id: a word ends at a character other
# than a letter, a digit, _ or -, and a path's /reap is not one), joined
# with the lines a trailing \
# continues, unless it is a whole-line comment or lies in one of the
# functions <helpers> names (an awk alternation). A function runs from a line
# that starts with its definition (a name of [A-Za-z_][A-Za-z0-9_]*) to the
# next line that starts with }; no other line is exempt, the top level
# included, so no form of a call outside the helpers gets past it (FIX171).
reap_lint() {
	awk -v ok="$2" '
	/\\$/ { b = b substr($0, 1, length($0) - 1); next }
	{ $0 = b $0; b = "" }
	/^(function[ \t]+)?[A-Za-z_][A-Za-z0-9_]*[ \t]*\(\)/ || /^function[ \t]/ {
		f = $0; sub(/^function[ \t]+/, "", f); sub(/[^A-Za-z0-9_].*/, "", f)
	}
	/^}/ { f = ""; next }
	f ~ ("^(" ok ")$") || /^[ \t]*#/ { next }
	(" " $0 " ") ~ /[^A-Za-z0-9_\/-]reap[^A-Za-z0-9_-]/ { print FILENAME ":" FNR ": " $0 }
	' "$1"
}
# last_look [<pid>]: for a wait on what only <pid> can bring: sets _wd once
# it has gone, and then the wait looks once more and ends.
last_look() {
	[ -n "${1:-}" ] || return 0
	_wr=0
	pid_running "$1" || _wr=$?
	[ "$_wr" -ne 1 ] || _wd=1
}
# wait_held <seconds> <label> [<pid>]: the lock shows <label> (the holder's
# line, the first: a waiter's line has a label too), that of the lock run
# <pid>.
wait_held() {
	_n=0 _wd=
	while :; do
		case $(B lock status 2> /dev/null) in
		"lock=held label=$2 "*)
			case_mark
			return 0
			;;
		esac
		[ -z "$_wd" ] && [ "$_n" -lt $(($1 * 10)) ] || return 1
		last_look "${3:-}"
		sleep 0.1
		_n=$((_n + 1))
	done
}
# wait_file <seconds> <file>: the file exists and is not empty.
wait_file() {
	_n=0
	while [ ! -s "$2" ]; do
		[ "$_n" -lt $(($1 * 10)) ] || return 1
		sleep 0.1
		_n=$((_n + 1))
	done
	case_mark
	return 0
}
# Whether SIGINT reaches a command here: when this check itself started
# with it ignored, so does everything it starts, and the INT tests cannot
# run (they are skipped, and said).
INT_OK=
sh -c 'kill -INT $$; exit 0' 2> /dev/null || INT_OK=1
# fast_profiler: puts a system_profiler on PATH (for the rest of the test)
# that answers at once with a fixed GPU; the real one takes a third of a
# second on every call that reads the host facts. Only for the tests that
# do not test the facts themselves.
fast_profiler() {
	mkdir -p "${E:?}/sp"
	printf '#!/bin/sh\necho "      Chipset Model: Zzq GPU"\n' > "${E:?}/sp/system_profiler"
	chmod +x "${E:?}/sp/system_profiler"
	PATH=${E:?}/sp:$PATH
	export PATH
}
# The stubbed readers (TASK166). snapstub <snap|gate> prints a snapshot
# with every key the host's reader prints (t_snap_system checks that); the
# values of gpu.<mode>, cpu.<mode> and thermal come from the files of that
# name in $STUB, one a line: the n-th call of a mode takes line n, the last
# line repeats. It logs each call (mode, run kind, lock token) to
# $STUB/log and keeps a copy of a quiet marker it sees. freqstub dump|delta
# stands in for the frequency probe.
cat > "${tmp:?}/snapstub" << 'EOF'
#!/bin/sh
m=$1
n=$(($(cat "$STUB/n.$m" 2> /dev/null || echo 0) + 1))
echo "$n" > "$STUB/n.$m"
printf '%s %s %s\n' "$m" "${BENCH_RUN_KIND:-none}" "${BENCH_LOCK_TOKEN:-none}" >> "$STUB/log"
if [ -f "$BENCH_STATE/quiet" ]; then cp "$BENCH_STATE/quiet" "$STUB/marker.seen"; fi
v() {
	if [ -f "$STUB/$1" ]; then
		awk -v n="$n" '{ l = $0 } NR == n { print; f = 1; exit } END { if (!f) print l }' "$STUB/$1"
	else
		echo "$2"
	fi
}
printf 'cpu.busy=%s\ngpu.device=%s\n' "$(v "cpu.$m" 5)" "$(v "gpu.$m" 0)"
[ "$m" = snap ] || exit 0
printf 'gpu.renderer=0\ngpu.tiler=0\ngpu.mem=100\nload=1.5\nmem.free=80\nswap.used=0\n'
printf 'thermal=%s\nperf=none\nlowpower=0\n' "$(v thermal none)"
printf 'top.%d=1.0 zzqproc%d\n' 1 1 2 2 3 3 4 4 5 5
EOF
cat > "${tmp:?}/freqstub" << 'EOF'
#!/bin/sh
case $1 in
dump) echo 'dump.gpu=100 1000:100' ;;
delta) printf 'freq.gpu.mhz=1000\nfreq.gpu.top=100.0\nfreq.gpu.active=50.0\nfreq.gpu.max=1000\n' ;;
*) exit 2 ;;
esac
EOF
chmod +x "${tmp:?}/snapstub" "${tmp:?}/freqstub"
SNAP_KEYS='cpu.busy gpu.device gpu.renderer gpu.tiler gpu.mem load mem.free swap.used thermal perf lowpower top.1 top.2 top.3 top.4 top.5'

# fresh <name>: a new directory E with its own lock state and store, and
# the stubbed readers with their own files (STUB).
fresh() {
	E=${tmp:?}/$1
	rm -rf "${E:?}"
	mkdir -p "${E:?}/stub"
	BENCH_STATE=${E:?}/state
	BENCH_STORE=${E:?}/store
	BENCH_LOCK_WAIT=10
	BENCH_SNAP_READER=${tmp:?}/snapstub
	BENCH_FREQ_PROBE=${tmp:?}/freqstub
	BENCH_GATE_POLL=0.05
	STUB=${E:?}/stub
	export BENCH_STATE BENCH_STORE BENCH_LOCK_WAIT BENCH_SNAP_READER BENCH_FREQ_PROBE BENCH_GATE_POLL STUB
	# BENCH_LOCK_CPU unset: its default, one cpu unit, so two lock runs that
	# ask for cpu exclude each other, as every lock run did before the
	# grant (TASK258 slice 3b-2)
	unset BENCH_LOCK_CPU BENCH_LOCK_TOKEN BENCH_NULL_VALUES BENCH_NULL_REFUSE BENCH_HASH BENCH_SESSION_ID CLAUDE_CODE_SESSION_ID BENCH_QUIET_TTL 2> /dev/null || true
}
# parts <test> <part>...: runs each part of <test>, the function
# <test>_<part>, in a shell and an E (lock state, store, stubs) of its own,
# so none has anything of another and each passes or fails alone. PART holds
# the parts a mutant names ("t_<test>:<part>", or "...:<part>=<argument>"
# where a part takes one): the part with the assertion that catches it, run
# as the whole test runs it (mutant_test; PERF8).
PART=
# no_proof <text>: a part that cannot be run at all fails the test, and
# never counts as a mutant caught: a mutant's run ends as one that passed
# (mutant_test).
no_proof() {
	echo "$me: $1"
	[ -n "$MUTANT" ] || exit 1
	: > "${tmp:?}/no-proof"
	_ok=1
	exit 0
}
# mutant_test <test>[:<part>]: the test of a mutant, false when it refuses
# the mutant. The part goes first, alone; when it passes, the whole test runs,
# so a mutant that another part refuses, as one that depends on the host's
# speed may be, is refused as before.
mutant_test() {
	rm -f "${tmp:?}/no-proof" "${tmp:?}/part-passed"
	cd "$REAL/../.." || return 1
	case $1 in
	*:*)
		(PART=${1#*:} && "${1%%:*}" && _ok=1) || return 1
		[ ! -e "${tmp:?}/no-proof" ] || return 0
		: > "${tmp:?}/part-passed"
		;;
	esac
	"${1%%:*}" && _ok=1
}
# caught_by <test>[:<part>]: how the last mutant's line names it
caught_by() {
	if [ -e "${tmp:?}/part-passed" ]; then
		echo "${1%%:*}, and not by its part ${1#*:}"
	else
		echo "$1"
	fi
}
parts() {
	_pt=$1
	shift
	for _pn in ${PART:-"$@"}; do
		_pa=
		case $_pn in *=*) _pa=${_pn#*=} _pn=${_pn%%=*} ;; esac
		case " $* " in
		*" $_pn "*) ;;
		*) no_proof "$_pt has no part $_pn" ;;
		esac
		command -v "${_pt}_$_pn" > /dev/null || no_proof "$_pt: there is no function for its part $_pn"
		_pd=$(mktemp -d "${tmp:?}/$_pt-$_pn.XXXXXX") || no_proof "cannot make a directory for $_pt"
		(fails=0; fresh "${_pd##*/}"; "${_pt}_$_pn" ${_pa:+"$_pa"} && [ "$fails" -eq 0 ] && _ok=1) || {
			[ -z "$MUTANT" ] || exit 1
			bad "$_pt: part $_pn failed"
		}
	done
	[ "$fails" -eq 0 ]
}
# runfile <case name>: the one run file of the live set of <case name> in
# the store (the first, when there are more).
runfile() {
	ls "$BENCH_STORE"/*/*/"$1"/*/set-*/r-*.run 2> /dev/null | sed -n '$p'
}
# foreign <file...>: prints the lines of the files that are not the lock
# shell's own ("bench: ..."), at most five, each cut to 200 characters and
# shown after the name of the file it came from (the name is not part of
# the 200), with this check's temporary directory as <tmp> and the bench
# root as <bench>; fails when there is none. A file it cannot read counts
# as a finding, so the caller fails.
foreign() {
	for _f in "$@"; do
		[ -r "$_f" ] || {
			printf '%s:   foreign: cannot read %s\n' "$me" "${_f##*/}"
			return 0
		}
	done
	awk -v me="$me" -v t="$tmp" -v b="$REAL" '
	function mask(s, p, r,   i) {
		while ((i = index(s, p)) > 0) s = substr(s, 1, i - 1) r substr(s, i + length(p))
		return s
	}
	!/^bench: / && n < 5 {
		f = FILENAME; sub(/.*\//, "", f)
		s = mask(mask($0, t, "<tmp>"), b, "<bench>")
		print me ":   " f ": " substr(s, 1, 200); n++
	} END { exit !n }' "$@"
}
# lit <file> <old> <new> [<next>]: replaces the first occurrence of <old>
# on each line, as fixed text; fails when there is none. With <next>, only
# on the one line followed by a line holding <next>, and fails unless there
# is exactly one (one call site of several written alike).
lit() {
	awk -v o="$2" -v n="$3" -v x="${4:-}" '
		function put(s,   p) { p = index(s, o); if (p) { s = substr(s, 1, p - 1) n substr(s, p + length(o)); c++ } return s }
		x == "" { print put($0); next }
		{ if (h) print (index($0, x) ? put(l) : l); l = $0; h = 1 }
		END { if (x != "" && h) print l; exit (x == "" ? !c : c != 1) }' "$1" > "$1.new" &&
		mv "$1.new" "$1"
}

# ---- A throwaway repository: commits A (base), B (docs only), C (a src/
# edit), D (adds third_party/), F (adds a top-level .make file). ----------
repo=${tmp:?}/zzqrepo
gitc() {
	git -C "${repo:?}" -c user.name=zzq -c user.email=zzq@example.invalid -c commit.gpgsign=false "$@"
}
git -c init.defaultBranch=main init -q "${repo:?}"
git -C "${repo:?}" config maintenance.auto false
mkdir "${repo:?}/src" "${repo:?}/docs"
printf 'all:\n' > "${repo:?}/Makefile"
printf 'int a;\n' > "${repo:?}/src/a.c"
printf 'doc\n' > "${repo:?}/docs/x.md"
gitc add -A
gitc commit -q -m A
cA=$(gitc rev-parse HEAD)
printf 'more doc\n' >> "${repo:?}/docs/x.md"
gitc commit -q -am B
cB=$(gitc rev-parse HEAD)
printf 'int b;\n' >> "${repo:?}/src/a.c"
gitc commit -q -am C
cC=$(gitc rev-parse HEAD)
mkdir "${repo:?}/third_party"
printf 'x\n' > "${repo:?}/third_party/x"
gitc add -A
gitc commit -q -m D
cD=$(gitc rev-parse HEAD)
printf 'x:\n' > "${repo:?}/extra.make"
gitc add -A
gitc commit -q -m F
cF=$(gitc rev-parse HEAD)

# ---- Tests. Each runs in a subshell and fails by status. ------------------

t_hygiene() {
	for _f in "$R/bench.sh" "$R"/core/*.sh "$R"/adapters/*.sh; do
		sh -n "$_f" || bad "syntax error in ${_f#"$R"/}"
	done
	[ -x "$R/bench.sh" ] || bad "scripts/bench/bench.sh is not executable"
	if grep -nwE 'eval' "$R/bench.sh" "$R"/core/*.sh > "${tmp:?}/eval.out"; then
		bad "eval in the core or bench.sh: $(sed 's/:.*//' "${tmp:?}/eval.out" | tr '\n' ' ')"
	fi
	[ "$fails" -eq 0 ]
}

t_generic() {
	if grep -inE 'quake|q2|yquake|ref_|gl1' "$R/bench.sh" "$R"/core/*.sh > "${tmp:?}/game.out"; then
		bad "the core or bench.sh names a game: $(cut -d: -f1,2 "${tmp:?}/game.out" | sed "s#^$R/##" | tr '\n' ' ')"
	fi
	if grep -inE 'third_party|makefile' "$R/bench.sh" "$R"/core/*.sh > "${tmp:?}/layout.out"; then
		bad "the core or bench.sh names a project layout (adapter_inputs_paths does): $(cut -d: -f1,2 "${tmp:?}/layout.out" | sed "s#^$R/##" | tr '\n' ' ')"
	fi
	[ "$fails" -eq 0 ]
}

# t_cleanup_id: cleanup's stop (stop_listed) signals a listed pid only while
# it still runs with the start time recorded there. Live processes listed
# with another's identity (its pid given to a stranger) or with their own
# command line but another start time (the pid reused by the same command)
# are left running, as are lines that name no pid and a pid recorded after
# it ended (listed with no identity). The one listed with its own identity
# is stopped, and so is one that exec'd another program after it was
# recorded (bench.sh baseline put re-execs under the lock): the same start
# time with another command line is still the process this check started.
# The processes are shells that end on TERM, and by themselves within about
# 30 s, so no wait here outlives that even when TERM is ignored.
t_cleanup_id() {
	fresh cleanup-id
	: > "${E:?}/list"
	: > "${E:?}/own"
	printf '%s\n' 'trap "exit 0" TERM' 'n=0' 'while [ "$n" -lt 900 ]; do sleep 0.1; n=$((n + 1)); done' > "${E:?}/loop.sh"
	start sh "${E:?}/loop.sh" cleanup-id-x
	_x=$BG
	start sh "${E:?}/loop.sh" cleanup-id-y
	_y=$BG
	start sh "${E:?}/loop.sh" cleanup-id-k
	_k=$BG
	# execs the loop once it has been recorded (go)
	start sh -c 'n=0; while [ ! -e "$2" ] && [ "$n" -lt 600 ]; do sleep 0.1; n=$((n + 1)); done; exec sh "$0" "$1"' "${E:?}/loop.sh" cleanup-id-e "${E:?}/go"
	_e=$BG
	record "$_e" "${E:?}/list"
	case $(ps -o args= -p "$_e" 2> /dev/null) in
	*'exec sh'*) ;;
	*) bad "cleanup-id: the exec case had exec'd, or ps gave no answer for it, before it was recorded" ;;
	esac
	: > "${E:?}/go"
	record "$_x" "${E:?}/own"
	record "$_y" "${E:?}/own"
	true &
	_d=$!
	wait "$_d" || true
	_o=$(pid_id 1) || bad "cleanup-id: ps gave no start time for pid 1"
	printf '%s %s\n' "$_x" "$_o" >> "${E:?}/list"
	printf '%s %s\n' "$_y" "$(id_of 'Thu Jan  1 00:00:00 2026')" >> "${E:?}/list"
	printf '%s\n' '' x "0 $(pid_id "$_x")" "$_x" >> "${E:?}/list"
	record "$_d" "${E:?}/list"
	grep -qx "$_d " "${E:?}/list" || bad "cleanup-id: a pid recorded after it ended is not on the list with no identity"
	record "$_k" "${E:?}/list"
	_n=0
	while [ "$_n" -lt 300 ]; do
		case $(ps -o args= -p "$_e" 2> /dev/null) in
		*'exec sh'*) ;;
		*) break ;;
		esac
		sleep 0.1
		_n=$((_n + 1))
	done
	case $(ps -o args= -p "$_e" 2> /dev/null) in
	*'exec sh'*) bad "cleanup-id: the exec case did not exec within 30 s" ;;
	*cleanup-id-e*) ;;
	*) bad "cleanup-id: ps gave no answer for the exec case" ;;
	esac
	record "$_e" "${E:?}/own"
	stop_listed "${E:?}/list"
	wait_gone 30 "$_k" || bad "cleanup-id: the process listed with its own identity was not stopped"
	wait_gone 30 "$_e" || bad "cleanup-id: a process this check started that exec'd after it was recorded was left running"
	sleep 0.5
	pid_running "$_x" || bad "cleanup-id: a process listed with another's identity was signalled"
	pid_running "$_y" || bad "cleanup-id: a process listed with another start time was signalled"
	stop_listed "${E:?}/own"
	for _q in "$_x" "$_y" "$_k" "$_e"; do
		wait_gone 120 "$_q" || bad "cleanup-id: pid $_q outlived its own bound"
		collect "$_q" 2> /dev/null || true
	done
	[ "$fails" -eq 0 ]
}

# t_reap_id: reap's TERM and its KILL each go only while the pid still has
# the identity it was recorded with on the cleanup list (FIX171). The
# check's own processes stand in for a pid the system gave to another
# process: shells that note a TERM and go on (so that only a KILL ends
# them), and end by themselves once the stop file is there, or within
# about 30 s. Listed with another's identity, one gets no TERM (t) and one
# no KILL (k), and reap says so; listed with no identity (none), not listed
# (off), or with ps giving no start time (ps), one gets neither; listed
# with its own identity (own), one gets the TERM and then the KILL.
t_reap_id() {
	fresh reap-id
	printf '%s\n' 'trap "echo TERM >> \"\$1\"" TERM' 'echo up > "$1.up"' 'n=0' 'while [ ! -e "$2" ] && [ "$n" -lt 900 ]; do sleep 0.1; n=$((n + 1)); done' > "${E:?}/deaf.sh"
	set --
	for _q in t k none off ps; do
		start sh "${E:?}/deaf.sh" "${E:?}/$_q.sig" "${E:?}/stop"
		set -- "$@" "$BG"
		wait_file 30 "${E:?}/$_q.sig.up" || bad "reap-id: the process $_q never caught TERM"
	done
	_o=$(pid_id 1) || bad "reap-id: ps gave no start time for pid 1"
	for _q in "$1" "$3" "$4"; do forget "$_q"; done
	printf '%s %s\n' "$1" "$_o" >> "${tmp:?}/pids"
	printf '%s \n' "$3" >> "${tmp:?}/pids"
	# A reap that sends no signal to a pid that still runs is a failure and
	# false. Each runs in a subshell, so that its failure is checked here
	# and not counted.
	_rs=0
	(reap "$1" 1) > "${E:?}/t.out" || _rs=$?
	[ ! -s "${E:?}/t.sig" ] || bad "reap-id: a TERM went to a pid listed with another identity"
	grep -q "reap: no TERM to pid $1:" "${E:?}/t.out" && [ "$_rs" -ne 0 ] || bad "reap-id: the TERM not sent was not a failure (status $_rs): $(cat "${E:?}/t.out")"
	# k: listed with its own identity, with ps giving no start time from the
	# second time it is asked (after the TERM, for the KILL)
	_rs=0
	(
		ps() {
			case " $* " in
			*' lstart= '*)
				echo x >> "${E:?}/k.ps"
				[ $(($(wc -l < "${E:?}/k.ps"))) -le 1 ] || return 1
				;;
			esac
			command ps "$@"
		}
		reap "$2" 1
	) > "${E:?}/k.out" || _rs=$?
	wait_file 30 "${E:?}/k.sig" || bad "reap-id: no TERM went to a pid listed with its own identity (k)"
	pid_running "$2" || bad "reap-id: a KILL went to a pid that ps gave no start time for after its TERM"
	grep -q "reap: no KILL to pid $2:" "${E:?}/k.out" && [ "$_rs" -ne 0 ] || bad "reap-id: the KILL not sent was not a failure (status $_rs): $(cat "${E:?}/k.out")"
	for _q in none off; do
		if [ "$_q" = none ]; then _p=$3; else _p=$4; fi
		_rs=0
		(reap "$_p" 1) > "${E:?}/$_q.out" || _rs=$?
		[ ! -s "${E:?}/$_q.sig" ] && pid_running "$_p" || bad "reap-id: a signal went to a pid listed as $_q"
		grep -q "reap: no TERM to pid $_p:" "${E:?}/$_q.out" && [ "$_rs" -ne 0 ] || bad "reap-id: $_q: the TERM not sent was not a failure (status $_rs): $(cat "${E:?}/$_q.out")"
	done
	_rs=0
	(
		ps() {
			case " $* " in
			*' lstart= '*) return 1 ;;
			esac
			command ps "$@"
		}
		reap "$5" 1
	) > "${E:?}/ps.out" || _rs=$?
	[ ! -s "${E:?}/ps.sig" ] && pid_running "$5" || bad "reap-id: a signal went to a pid that ps gave no start time for"
	grep -q "reap: no TERM to pid $5:" "${E:?}/ps.out" && [ "$_rs" -ne 0 ] || bad "reap-id: the signals not sent with no answer from ps were not a failure (status $_rs): $(cat "${E:?}/ps.out")"
	# own: started, reaped and collected in a subshell with no standard
	# error, so that the shell's job notice for the KILL is not printed
	_f0=$fails
	(
		start sh "${E:?}/deaf.sh" "${E:?}/own.sig" "${E:?}/stop"
		wait_file 30 "${E:?}/own.sig.up" || bad "reap-id: the process own never caught TERM"
		# reap's own waits last until the TERM was caught
		(wait_gone() { wait_file 30 "${E:?}/own.sig" && return 1; }; reap "$BG") > /dev/null || :
		[ -s "${E:?}/own.sig" ] || bad "reap-id: no TERM went to a pid listed with its own identity"
		wait_gone 30 "$BG" || bad "reap-id: no KILL went to a pid listed with its own identity"
		collect "$BG" || true
		[ "$fails" -eq "$_f0" ]
	) 2> /dev/null || bad "reap-id: the case listed with its own identity failed"
	: > "${E:?}/stop"
	for _q in "$@"; do
		wait_gone 120 "$_q" || bad "reap-id: pid $_q outlived its own bound"
		collect "$_q" 2> /dev/null || true
	done
	[ "$fails" -eq 0 ]
}

# t_reap_wait: no caller of reap waits for a pid that reap did not end
# (FIX171). A child of the check's that ends only once the stop file is
# there (or after about 30 s) is listed with no identity, or with another's,
# or with its own while ps fails for every call (nops, FIX177: the check
# cannot tell, and reap must say so and send nothing). Each kind of caller,
# finish and ended (then collect, as each caller of ended does), must return
# within 10 s and count the failure. And no line
# outside reap, reap_skip, ended and reap's own tests holds the word reap
# (reap_lint, checked on its own shapes): a caller that did would wait for
# its pid with nothing to bound the wait.
t_reap_wait() {
	fresh reap-wait
	printf '%s\n' 'trap "echo TERM >> \"\$1\"" TERM' 'n=0' 'while [ ! -e "$2" ] && [ "$n" -lt 900 ]; do sleep 0.1; n=$((n + 1)); done' > "${E:?}/deaf.sh"
	_o=$(pid_id 1) || bad "reap-wait: ps gave no start time for pid 1"
	for _k in finish:none finish:other finish:nops ended:none ended:other ended:nops; do
		rm -f "${E:?}/stop" "${E:?}/c.pid" "${E:?}/c.sig" "${E:?}/c.rv"
		(
			start sh "${E:?}/deaf.sh" "${E:?}/c.sig" "${E:?}/stop"
			echo "$BG" > "${E:?}/c.pid"
			case ${_k#*:} in
			none) forget "$BG" && printf '%s \n' "$BG" >> "${tmp:?}/pids" ;;
			other) forget "$BG" && printf '%s %s\n' "$BG" "$_o" >> "${tmp:?}/pids" ;;
			# Listed with its own identity, then ps fails for every call
			# (FIX177): the check cannot tell whether the child runs.
			nops) ps() { return 1; } ;;
			esac
			_f0=$fails
			case ${_k%:*} in
			finish) finish reap-wait "$BG" 0 1 || echo false > "${E:?}/c.rv" ;;
			ended) if ended 1 "$BG"; then collect "$BG" || true; fi ;;
			esac
			[ "$fails" -gt "$_f0" ]
		) > "${E:?}/w.out" 2> /dev/null &
		_w=$!
		wait_gone 30 "$_w" || bad "reap-wait: $_k: the caller still waited 30 s after reap sent no signal"
		: > "${E:?}/stop"
		_ws=0
		wait "$_w" || _ws=$?
		[ "$_ws" -eq 0 ] || bad "reap-wait: $_k: the caller counted no failure: $(cat "${E:?}/w.out")"
		grep -q "reap: no TERM to pid " "${E:?}/w.out" || bad "reap-wait: $_k: reap did not say it sent no TERM: $(cat "${E:?}/w.out")"
		[ "${_k%:*}" != finish ] || [ -s "${E:?}/c.rv" ] || bad "reap-wait: $_k: finish was true for a pid reap did not end"
		if [ "${_k#*:}" = nops ]; then
			grep -q "so the check cannot tell whether it still runs" "${E:?}/w.out" || bad "reap-wait: $_k: reap did not say it cannot tell: $(cat "${E:?}/w.out")"
			[ ! -s "${E:?}/c.sig" ] || bad "reap-wait: $_k: a signal went to a pid that ps gave no answer for"
		fi
		_c=$(cat "${E:?}/c.pid" 2> /dev/null) || _c=
		wait_gone 30 "$_c" || bad "reap-wait: $_k: pid $_c outlived its stop file"
		forget "$_c"
	done
	# A pid that ends between the two probes (FIX177, round 1): kill -0
	# answers, the pid ends and is reaped while ps is slow, and ps then
	# gives no answer. The second kill -0 fails, so it has gone (1), not
	# "cannot tell" (2). A child of this shell, and one that is not.
	for _k in child other; do
		_r=$(
			# the pid ends once ps has been asked, and ps answers once it has
			_go=${E:?}/go.$_k
			ps() {
				: > "$_go"
				_n=0
				while kill -0 "$_p" 2> /dev/null && [ "$_n" -lt 300 ]; do sleep 0.1; _n=$((_n + 1)); done
				command ps "$@"
			}
			_u='n=0; while [ ! -e "$1" ] && [ "$n" -lt 300 ]; do sleep 0.1; n=$((n + 1)); done'
			if [ "$_k" = child ]; then
				sh -c "$_u" x "$_go" &
				_p=$!
			else
				_p=$(sh -c 'sh -c "$1" x "$2" > /dev/null 2>&1 & echo $!' x "$_u" "$_go")
			fi
			_rv=0
			pid_running "$_p" || _rv=$?
			echo "$_rv"
		)
		[ "$_r" = 1 ] || bad "reap-wait: a $_k pid that ended between the two probes read as $_r, not 1 (gone)"
	done
	_bare=$(reap_lint "$0" 'reap|reap_skip|ended|reap_lint|t_reap_id|t_reap_wait')
	[ -z "$_bare" ] || bad "reap-wait: reap is called outside ended, so a wait after it may have no bound: $_bare"
	# The lint itself (FIX171, round 2): each shape below calls reap in a
	# function after ended's, and must be refused; ended and collect pass.
	lint_shape() {
		_ln=$1
		shift
		printf '%s\n' 'ended() {' '	reap "$2"' '}' "$_ln() {" "$@" '}' > "${E:?}/lint.sh"
		[ -n "$(reap_lint "${E:?}/lint.sh" ended)" ] || bad "reap-wait: the lint let through, in $_ln: $*"
	}
	while IFS= read -r _s; do
		lint_shape t_f "	$_s"
	done << 'SHAPES'
reap "$x"
reap "$x"; collect "$x"
reap "$x" || wait "$x"
reap "$x" 2>&1
reap "$x" 2>&1; wait "$x"
if :; then reap "$x"; fi
if :; then :; else reap "$x"; fi
{ reap "$x"; }
reap $x
eval reap "$x"
eval 'reap "$x"'
r=reap; $r "$x"
foo && reap "$x"
reap "$BG" || true
SHAPES
	lint_shape t_f '	reap "$x" || true' '	collect "$x"'
	lint_shape t_f '	reap "$x" || true' '	wait "$x"'
	lint_shape t_f '	reap \' '		"$x"'
	lint_shape t_f '	re\' 'ap "$x"'
	lint_shape t_x2 '	reap "$x"'
	lint_shape Tx '	reap "$x"'
	printf '%s\n' 'ended() {' '	reap "$2"' 't_x2() {' '	reap "$x"' '}' > "${E:?}/lint.sh"
	[ -n "$(reap_lint "${E:?}/lint.sh" ended)" ] || bad "reap-wait: the lint let through a reap in t_x2() with no } before it"
	printf '%s\n' 't_f() {' '	if ended 10 "$x"; then collect "$x" || true; fi' '	ended 0 "$BG" || true' '	# then reap it' '}' > "${E:?}/lint.sh"
	_l=$(reap_lint "${E:?}/lint.sh" ended)
	[ -z "$_l" ] || bad "reap-wait: the lint refused a plain ended: $_l"
	[ "$fails" -eq 0 ]
}

# t_decoy_term: a signal inside a decoy window still lets cleanup stop what
# the cleanup list holds (FIX171, round 2). decoy defines kill and, for nops,
# ps, and an EXIT trap a signal runs there runs with them defined. A shell
# the case starts sets the check's own cleanup trap on a list of its own,
# lists a stand-in, opens a decoy window and waits in it (10 s at most); the
# case sends that shell a TERM. A subshell's EXIT trap runs on a signal only
# through a trap of its own for that signal (the system sh installs no
# handler again in a subshell), so the shell also has trap 'exit 1' TERM.
# The stand-in ends on TERM, and by itself within about 90 s.
t_decoy_term() {
	fresh decoy-term
	printf '%s\n' 'trap "exit 0" TERM' 'n=0' 'while [ "$n" -lt 900 ]; do sleep 0.1; n=$((n + 1)); done' > "${E:?}/loop.sh"
	for _how in other none nops; do
		rm -f "${E:?}/sd.pid" "${E:?}/open"
		(
			tmp=${E:?}/sub.$_how
			mkdir "${tmp:?}" || exit 1
			trap cleanup EXIT
			trap 'exit 1' TERM
			start sh "${E:?}/loop.sh" decoy-term-sd
			echo "$BG" > "${E:?}/sd.pid"
			decoy "$_how" "$(pid_id "$BG")"
			echo open > "${E:?}/open"
			_n=0
			while [ "$_n" -lt 600 ]; do
				sleep 0.1
				_n=$((_n + 1))
			done
		) > /dev/null 2>&1 &
		_s=$!
		wait_file 30 "${E:?}/open" || bad "decoy-term: $_how: the shell never opened its decoy window"
		_sd=$(cat "${E:?}/sd.pid" 2> /dev/null) || _sd=
		if [ -n "$_sd" ]; then record "$_sd"; else bad "decoy-term: $_how: the shell listed no stand-in"; fi
		kill -TERM "$_s" 2> /dev/null || true
		wait_gone 30 "$_sd" || bad "decoy-term: $_how: a TERM inside a decoy window left the process on the cleanup list running 30 s later"
		wait_gone 90 "$_s" || bad "decoy-term: $_how: the shell outlived its own bound"
		collect "$_s" 2> /dev/null || true
		wait_gone 120 "$_sd" || bad "decoy-term: $_how: pid $_sd outlived its own bound"
	done
	[ "$fails" -eq 0 ]
}

# t_lock_exclusion: the first holder keeps the lock until the second lock run
# has said that it waits, however slow the host (FIX501), or, when they
# overlap, has ended.
t_lock_exclusion() {
	fresh excl
	case_start
	qfix
	holder first
	start env BENCH_LOCK_WAIT=600 sh "$R/bench.sh" lock run second -- sh "${E:?}/rec.sh" "${E:?}/log" second > "${E:?}/second.out" 2>&1
	_b=$BG
	wait_said 30 "${E:?}/second.out" "$_b" || ! pid_running "$_b" || bad "exclusion: the second lock run did not say within 30 s that it waits"
	: > "${E:?}/release"
	finish exclusion "$HOLDER" 0
	finish exclusion "$_b" 0
	_got=$(awk '{ printf "%s-%s ", $1, $2 }' "${E:?}/log")
	[ "$_got" = "first-start first-end second-start second-end " ] || bad "exclusion: the two commands overlapped: $_got"
	grep -q '^bench: waiting for the lock (needs cpu) held by first (pid ' "${E:?}/second.out" || bad "exclusion: the waiter did not name its needs and the holder: $(cat "${E:?}/second.out")"
	[ "$(B lock status)" = lock=free ] || bad "exclusion: the lock was not released"
	[ "$fails" -eq 0 ]
}

t_lock_tokens() {
	fresh tokens
	B lock run early -- sh -c 'printf "%s\n" "$BENCH_LOCK_TOKEN" > "$1"' x "${E:?}/stale" || bad "tokens: a plain lock run failed"
	_stale=$(cat "${E:?}/stale")
	case $_stale in
	[0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f]) ;;
	*) bad "tokens: the lock exported no BENCH_LOCK_TOKEN of the grant's: [$_stale]" ;;
	esac
	# Re-entry: with no wait at all, a nested call must pass straight
	# through, as no hold of its own (one granted row, the outer's).
	_st=0
	: > "${E:?}/state/lock.log"
	_out=$(env BENCH_LOCK_WAIT=0 sh "$R/bench.sh" lock run outer -- sh "$R/bench.sh" lock run inner -- echo inner-ran 2> "${E:?}/reenter.err") || _st=$?
	[ "$_st" -eq 0 ] && [ "$_out" = inner-ran ] || bad "re-entry: a nested call with the holder's token did not pass through (status $_st)"
	[ "$(grep -c ' granted ' "${E:?}/state/lock.log")" -eq 1 ] && grep -q ' granted label=outer ' "${E:?}/state/lock.log" ||
		bad "re-entry: the nested call took a hold of its own: $(tr '\n' '|' < "${E:?}/state/lock.log")"
	# Its command has its caller's TTOU, not the lock shell's ignore (FIX314):
	# the default, which the supervisor gives the outer command.
	_out=$(env BENCH_LOCK_WAIT=0 sh "$R/bench.sh" lock run outer -- sh "$R/bench.sh" lock run inner -- perl -e 'print $SIG{TTOU} || "default"' 2>> "${E:?}/reenter.err") || _out="exit $?"
	[ "$_out" = default ] || bad "re-entry: a nested call's command does not have TTOU at its caller's default: $_out"
	# A nested call that needs more than its holder holds is refused at
	# once (69), and runs nothing.
	_st=0
	_out=$(env BENCH_LOCK_WAIT=5 sh "$R/bench.sh" lock run outer -- sh "$R/bench.sh" lock run --needs display inner -- echo inner-ran 2> "${E:?}/refused.err") || _st=$?
	[ "$_st" -eq 69 ] && [ -z "$_out" ] || bad "re-entry: a nested call that needs more than its holder holds was not refused with 69 (status $_st, output $_out)"
	start sh "$R/bench.sh" lock run holder-h -- sleep 600 > "${E:?}/h.out" 2>&1
	_h=$BG
	wait_held 30 holder-h || bad "tokens: the holder never showed in lock status"
	# The four intruders wait at the same time: a forged, a stale and an
	# empty BENCH_LOCK_TOKEN, and none with the holder's token as
	# GRANT_TOKEN (lock run passes the grant BENCH_LOCK_TOKEN alone). Each
	# has its TERM once it has said that it waits.
	_live=$(ls "${E:?}/state/grant" | sed -n 's/^h\.//p')
	[ -n "$_live" ] || bad "tokens: the holder has no holder file in the grant's state"
	_ips=
	for _tok in forged:0123456789abcdef "stale:$_stale" "empty:" "grant:"; do
		_kind=${_tok%%:*}
		_gt=
		[ "$_kind" != grant ] || _gt=$_live
		start env BENCH_LOCK_TOKEN="${_tok#*:}" GRANT_TOKEN="$_gt" BENCH_LOCK_WAIT=600 sh "$R/bench.sh" lock run intruder -- echo ran > "${E:?}/int.$_kind.out" 2> "${E:?}/int.$_kind.err"
		_ips="$_ips $_kind:$BG"
	done
	for _ip in $_ips; do
		_kind=${_ip%%:*}
		wait_said 30 "${E:?}/int.$_kind.err" "${_ip#*:}" || : # judged below
		kill -TERM "${_ip#*:}" 2> /dev/null || :
		[ ! -s "${E:?}/int.$_kind.out" ] || bad "tokens: a $_kind token ran its command under someone else's lock"
		finish "tokens: a $_kind token's waiter" "${_ip#*:}" 143
		grep -q 'waiting for the lock (needs cpu) held by holder-h (pid ' "${E:?}/int.$_kind.err" || bad "tokens: the $_kind-token waiter did not name the holder: $(cat "${E:?}/int.$_kind.err")"
	done
	# Release on a signal: TERM to the holder (the grant, the lock run's
	# pid) stops its lock shell and command and frees the lock.
	_c=$(B lock status | sed -n 's/^lock=held .* child=\([0-9]*\) .*/\1/p')
	pid_running "$_c" || bad "tokens: the holder's lock shell is not running"
	kill -TERM "$_h"
	finish "release: TERM to the holder" "$_h" 143
	[ "$(B lock status)" = lock=free ] || bad "release: TERM did not release the lock"
	wait_gone 30 "$_c" || bad "release: the lock shell outlived its holder"
	start sh "$R/bench.sh" lock run holder-hup -- sleep 600 > "${E:?}/hup.out" 2>&1
	_h=$BG
	wait_held 30 holder-hup || bad "release: the HUP holder never showed"
	kill -HUP "$_h"
	# the grant sends its HUP on to the lock shell as TERM (143)
	finish "release: HUP to the holder" "$_h" 143
	[ "$(B lock status)" = lock=free ] || bad "release: HUP did not release the lock"
	# EXIT: a failing command gives its status and frees the lock.
	_st=0
	B lock run failing -- sh -c 'exit 7' || _st=$?
	[ "$_st" -eq 7 ] || bad "release: wanted the command's status 7, got $_st"
	[ "$(B lock status)" = lock=free ] || bad "release: a failing command left the lock held"
	# A command killed by a signal gives its status, and the lock shell
	# prints no job notice (it names an internal path) on the caller's
	# standard error.
	_st=0
	B lock run killed -- sh -c 'sleep 0.3; kill -KILL $$' 2> "${E:?}/killed.err" || _st=$?
	[ "$_st" -eq 137 ] || bad "release: wanted status 137 from a command killed by KILL, got $_st"
	[ ! -s "${E:?}/killed.err" ] || bad "release: the lock shell printed a job notice on standard error"
	# The command reads the caller's standard input, not /dev/null.
	_out=$(printf 'from-stdin\n' | B lock run reader -- cat)
	[ "$_out" = from-stdin ] || bad "lock run: the command did not get the caller's standard input"
	_st=0
	B lock run 'bad label' -- true 2> /dev/null || _st=$?
	[ "$_st" -eq 2 ] || bad "tokens: a label with a space was not refused"
	# A forged token beside an older tree's live holder (old_hold) is not
	# that holder's own: the caller waits and gives up (FIX301,
	# bridge-any-token; beside a hold of this tree the grant's queue stops
	# it whatever that test says). It goes with the bridge.
	mkdir "${E:?}/state/lock"
	old_hold ''
	start env BENCH_LOCK_TOKEN=0123456789abcdef BENCH_LOCK_WAIT=1 sh "$R/bench.sh" lock run intruder -- echo ran > "${E:?}/int.older.out" 2> "${E:?}/int.older.err"
	_st=0
	if ended 30 "$BG"; then collect "$BG" || _st=$?; fi
	rm -rf "${E:?}/state/lock"
	[ ! -s "${E:?}/int.older.out" ] || bad "tokens: a forged token ran its command under an older tree's lock"
	[ "$_st" -eq 75 ] || bad "tokens: a forged token beside an older tree's holder: wanted exit 75, got $_st: $(tr '\n' '|' < "${E:?}/int.older.err")"
	[ "$fails" -eq 0 ]
}

# grandchild <dir>: writes <dir>/gc.sh, a command whose grandchild writes
# its pid to $1, then "$3-late" to the log $2: after $4 seconds, or, with no
# $4, as soon as the lock it runs under is free and never before, so it
# still runs whenever a signal is sent, however slow the host (FIX499); and
# <dir>/stubborn.sh, a command that catches TERM, says so in $2 and goes on
# (its pid in $1). Each of these two loops ends by itself, with no line,
# after 600 naps, 60 s at least and longer than any one wait of a case, so
# a KILL of the check, or a supervisor that cannot stop it, leaves neither
# for ever.
# gc.sh's shells print nothing: its first line, GC_QUIET, sends their
# standard error to /dev/null. A shell prints a job notice ("<script>: line
# 1: <pid> Terminated: 15 <command>") for a foreground child that a signal
# it does not trap ends while the shell lives on, and a TERM to a process
# group reaches its members one after the other, so under load gc.sh, or
# its sh -c, can see its child end first (FIX83, docs/runbook/FIX83.md).
# Its notice would land in the lock shell's output, which t_lock_stop
# requires to hold the lock shell's own lines alone. The gc-notice mutant
# clears GC_QUIET.
GC_QUIET='exec 2> /dev/null'
grandchild() {
	{
		printf '%s\n' "$GC_QUIET"
		cat << 'EOF'
sh -c 'echo $$ > "$1"; if [ -n "${4:-}" ]; then sleep "$4"; else _n=0; while [ -f "$BENCH_STATE/grant/h.$BENCH_LOCK_TOKEN" ]; do [ "$_n" -lt 600 ] || exit 0; sleep 0.1; _n=$((_n + 1)); done; fi; echo "$3-late" >> "$2"' gc "$@"
EOF
	} > "${1:?}/gc.sh"
	cat > "${1:?}/stubborn.sh" << 'EOF'
trap 'echo got-term >> "$2"' TERM
echo $$ > "$1"
_n=0
while [ "$_n" -lt 600 ]; do sleep 0.1; _n=$((_n + 1)); done
EOF
}

# t_lock_needs (TASK258 slice 3b-2): what lock run asks the grant for. No
# --needs asks for cpu, --quiet adds timing, --needs names the words; a
# word that is none of the five, and a BENCH_LOCK_CPU that is not 1 to 16,
# are refused (2) before anything runs; a BENCH_LOCK_CPU other than the
# count of a hold of cpu units that runs is the grant's 78 (FIX323), and
# lock status ends with that count. A label the grant was given
# directly, with blanks, " pid=" and " label=" in it and a byte that is no
# UTF-8, shows whole in lock status: label= is the rest of the line.
t_lock_needs() {
	fresh needs
	qfix
	_nl='
'
	_o=$(B lock run plain -- sh "$R/bench.sh" lock status) || bad "needs: a plain lock run failed"
	case $_o in
	"lock=held label=plain "*" needs=cpu${_nl}cpu=1 held=1") ;;
	*) bad "needs: no --needs did not ask for cpu: $_o" ;;
	esac
	_o=$(B lock run --quiet --needs display q -- sh "$R/bench.sh" lock status) || bad "needs: a quiet lock run failed"
	case $_o in
	"lock=held label=q "*" needs=timing,display${_nl}cpu=1 held=1") ;;
	*) bad "needs: --quiet did not add timing to --needs display: $_o" ;;
	esac
	for _a in '--needs bogus' '--needs cpu,display' '--needs' ; do
		rm -f "${E:?}/ran"
		_st=0
		# shellcheck disable=SC2086 # the words
		B lock run $_a w -- touch "${E:?}/ran" > /dev/null 2>&1 || _st=$?
		[ "$_st" -eq 2 ] && [ ! -e "${E:?}/ran" ] || bad "needs: lock run $_a was not refused with 2 before it ran (status $_st)"
	done
	for _v in 0 17 08 x; do
		rm -f "${E:?}/ran"
		_st=0
		env BENCH_LOCK_CPU="$_v" sh "$R/bench.sh" lock run w -- touch "${E:?}/ran" > /dev/null 2> "${E:?}/err" || _st=$?
		[ "$_st" -eq 2 ] && [ ! -e "${E:?}/ran" ] && grep -q 'BENCH_LOCK_CPU is' "${E:?}/err" ||
			bad "needs: BENCH_LOCK_CPU=$_v was not refused with 2 before it ran (status $_st): $(cat "${E:?}/err")"
	done
	holder H
	rm -f "${E:?}/ran"
	_st=0
	env BENCH_LOCK_CPU=3 sh "$R/bench.sh" lock run w -- touch "${E:?}/ran" > /dev/null 2> "${E:?}/err" || _st=$?
	[ "$_st" -eq 78 ] && [ ! -e "${E:?}/ran" ] || bad "needs: BENCH_LOCK_CPU=3 beside a hold that counts 1 was not the grant's 78 (status $_st): $(cat "${E:?}/err")"
	# The grant exits 78 before its first event, and a caller that reads
	# the lock run's output to EOF before it reaps it (dash's $(...),
	# Python's capture_output) gets that 78, within a cap of 30 s: the
	# waiting-line watcher takes the unreaped grant, a zombie, as gone
	# (TASK258 slice 3b-2 review: security I2, correctness I1). One that
	# does not holds that output for its whole bound, 40 s, or for ever.
	if command -v dash > /dev/null 2>&1; then
		rm -f "${E:?}/eof.st"
		start env BENCH_LOCK_CPU=3 dash -c 'o=$(sh "$1" lock run w -- true 2>&1); echo "$?" > "$2"' x "$R/bench.sh" "${E:?}/eof.st"
		_h=$BG
		if ended 30 "$_h" "needs: a dash \$(...) caller of a lock run that exits 78 did not return within 30 s"; then collect "$_h" || :; fi
		[ "$(cat "${E:?}/eof.st" 2> /dev/null)" = 78 ] || bad "needs: a dash \$(...) caller did not get the grant's 78: [$(cat "${E:?}/eof.st" 2> /dev/null)]"
	else
		echo "$me: no dash here, so the \$(...) caller of a 78 is not run"
	fi
	if command -v python3 > /dev/null 2>&1; then
		_o=$(env BENCH_LOCK_CPU=3 python3 -I -c '
import subprocess, sys
try:
    r = subprocess.run(["sh", sys.argv[1], "lock", "run", "w", "--", "true"], stdin=subprocess.DEVNULL, capture_output=True, timeout=30)
    print(r.returncode)
except subprocess.TimeoutExpired:
    print("timeout")
' "$R/bench.sh" 2>&1)
		[ "$_o" = 78 ] || bad "needs: a Python capture_output caller of a lock run that exits 78 did not get it within 30 s: $_o"
	else
		echo "$me: no python3 here, so the capture_output caller of a 78 is not run"
	fi
	: > "${E:?}/release"
	finish needs "$HOLDER" 0
	(
		. "$BENCH_SV_LIB/grant.sh"
		_g=$(gr_path) || exit 1
		exec "$_g" --dir "${E:?}/state/grant" --label "$(printf 'a b pid=9 label=z \377')" -- sh -c 'echo $$ > "$1"; exec sleep 600' x "${E:?}/gs.pid"
	) > /dev/null 2>&1 &
	_gp=$!
	record "$_gp"
	wait_file 30 "${E:?}/gs.pid" || bad "needs: the direct grant never ran its command"
	# a grant run directly has no lock shell to take <state>/lock, the
	# bridge's: lock=waiting (FIX324)
	_o=$(B lock status)
	[ "$_o" = "$(printf 'lock=waiting label=a b pid=9 label=z \377 pid=%s child=%s alive=yes since=' "$_gp" "$(cat "${E:?}/gs.pid")")${_o##* since=}" ] ||
		bad "needs: a label with blanks, pid= and label= in it did not show whole, with the grant's own pid: $_o"
	kill -TERM "$_gp" 2> /dev/null || :
	finish needs "$_gp" 143
	# A records directory no live grant holds (its lock shell KILLed) is
	# listed as stale, with its recorded pids that may still run, and the
	# rm -rf that removes it; it is never waited for. A directory whose name
	# is not of A-Z a-z 0-9 and - (here one with a newline and a forged
	# status line in it) is not listed: its name is never printed raw.
	_sd=${E:?}/state/held/0123456789abcdef
	mkdir -p "${_sd:?}" "${E:?}/state/held/$(printf 'x\nlock=held label=forged')"
	printf 'pid=%s\nstart=-\nwritten=x\ntoken=0123456789abcdef\n' "$$" > "${_sd:?}/untold.$$"
	_o=$(B lock status)
	[ "$_o" = "$(printf "lock=free\nstale=0123456789abcdef untold=%s rm -rf '%s'" "$$" "$_sd")" ] ||
		bad "needs: a records directory with no live grant was not listed as stale, or a forged name was listed: $_o"
	rm -rf "${_sd:?}" "${E:?}/state/held/x"?lock=held*
	[ "$fails" -eq 0 ]
}

# stop_plant: a command of the case that ends neither soon nor on TERM
# and runs below a shell that ends on TERM; then the case ends early. The
# command is known by its pid file (written once it catches TERM) alone,
# and $E/plant holds both with their identity for t_lock_stop_end.
STOP_PLANT=
stop_plant() {
	CASE_WAIT=1
	start sh -c 'sh "$1" "$2" "$3" & wait' x "${E:?}/stubborn.sh" "${E:?}/plant.pid" "${E:?}/log"
	wait_file 30 "${E:?}/plant.pid" || { echo "$me: plant: the command never started"; exit 4; }
	_pp=$(cat "${E:?}/plant.pid")
	printf '%s %s\n' "$BG" "$(pid_id "$BG")" "$_pp" "$(pid_id "$_pp")" > "${E:?}/plant"
	left_over 0 "${E##*/}" || { echo "$me: plant: the scan for what is left does not see pid $_pp"; exit 5; }
	case $LEFT in
	*"pid $_pp: "*) ;;
	*) echo "$me: plant: the scan for what is left does not name pid $_pp"; exit 5 ;;
	esac
	exit 3
}

t_lock_stop() {
	fresh stop
	case_start
	# the event file of a lock shell that dies without its own clean-up (a
	# mutant's, or one case_end sends KILL) stays in TMPDIR: in here it goes
	# with the scratch directory
	mkdir "${E:?}/tmp"
	export TMPDIR="${E:?}/tmp"
	grandchild "${E:?}"
	: > "${E:?}/log"
	[ -z "$STOP_PLANT" ] || stop_plant
	# The fixture prints no job notice itself, so the check at the end sees
	# the lock shell's lines alone: its grandchild ends by TERM while gc.sh
	# lives on (the order a TERM to the group can take under load), under
	# the lock and into one file, as below. gc.sh then exits with 143; its
	# leftover sleep of 0.1 s ends by itself or is stopped by the lock.
	start sh "$R/bench.sh" lock run quiet -- sh "${E:?}/gc.sh" "${E:?}/gc.quiet" "${E:?}/log" quiet > "${E:?}/quiet.out" 2>&1
	_h=$BG
	wait_file 30 "${E:?}/gc.quiet" || bad "stop: the quiet probe's grandchild never started"
	# the pid read with its start time, and signalled only while it still
	# has it (FIX171)
	_gq=$(cat "${E:?}/gc.quiet" 2> /dev/null) || _gq=
	_gi=$(pid_id "$_gq") || _gi=
	{ pid_same "$_gq" "$_gi" && kill -TERM "$_gq" 2> /dev/null; } || bad "stop: the quiet probe's grandchild is gone, or ps gave no answer for it"
	_st=0
	if ended 30 "$_h" "stop: the quiet probe's lock shell did not exit"; then collect "$_h" || _st=$?; fi
	[ "$_st" -eq 143 ] || bad "stop: the quiet probe: wanted exit 143 from gc.sh after its grandchild's TERM, got $_st"
	if foreign "${E:?}/quiet.out" > "${E:?}/foreign"; then
		cat "${E:?}/foreign"
		bad "stop: the fixture printed a line itself (a job notice), above; the check below would blame the lock shell for it"
	fi
	# TERM to the lock shell stops the command's whole process group before
	# the lock is free.
	start sh "$R/bench.sh" lock run gc -- sh "${E:?}/gc.sh" "${E:?}/gc.term" "${E:?}/log" term > "${E:?}/term.out" 2>&1
	_h=$BG
	wait_file 30 "${E:?}/gc.term" || bad "stop: the grandchild never started"
	kill -TERM "$_h"
	_st=0
	if ended 30 "$_h" "stop: the lock shell did not exit on TERM"; then collect "$_h" || _st=$?; fi
	[ "$_st" -eq 143 ] || bad "stop: wanted exit 143 on TERM, got $_st"
	[ "$(B lock status)" = lock=free ] || bad "stop: TERM did not release the lock"
	outlived "$(cat "${E:?}/gc.term")" "stop: a grandchild of the command outlived the lock (TERM)"
	# A command that catches TERM and goes on is killed after the grace,
	# which is at least BENCH_STOP_GRACE + 5 s even when that is 0, so a
	# nested bench.sh stopping a group of its own finishes first. It runs
	# under a lock of its own (s2) while the tests below run, and its end
	# is checked after them.
	mkdir "${E:?}/s2"
	start sh -c 'st=0; env BENCH_STATE="$1/state" BENCH_STOP_GRACE=0 sh "$2/bench.sh" lock run stubborn -- sh "$3" "$1/pid" "$1/log" > "$1/out" 2>&1 || st=$?; echo "$st" > "$1/st"; date +%s > "$1/end"' x "${E:?}/s2" "$R" "${E:?}/stubborn.sh"
	wait_file 30 "${E:?}/s2/pid" || bad "stop: the stubborn command never started"
	_sl=$(env BENCH_STATE="${E:?}/s2/state" sh "$R/bench.sh" lock status | sed -n 's/^lock=held .* pid=\([0-9]*\) child=.*/\1/p')
	record "$_sl"
	_sli=$(pid_id "$_sl") || _sli=
	# The TERM goes only while the lock shell still has the identity read
	# with it (FIX171): run with that identity replaced (decoy), the site
	# sends nothing; the last run, own, sends it. Two clocks: the grace
	# floor is timed from _t0, just before that TERM, and the upper bound
	# from _ts, after it, so neither counts the time the site takes against
	# the lock.
	for _how in other none nops own; do
		[ "$_how" != own ] || _t0=$(date +%s)
		decoy "$_how" "$_sli"
		{ pid_same "$_sl" "$_id" && kill -TERM "$_sl"; } || [ "$_how" != own ] || bad "stop: the stubborn command's lock shell is not running, or is not the process read (FIX171)"
		decoy_end "$_how" "stop: the TERM to the stubborn command's lock shell"
	done
	_ts=$(date +%s)
	# Ctrl-C at a terminal: INT to the lock run's process group, which
	# holds the grant (the lock run's pid) but not the lock shell, which
	# runs in a group of its own (FIX314).
	if [ -n "$INT_OK" ]; then
		set -m
		sh "$R/bench.sh" lock run cc -- sh "${E:?}/gc.sh" "${E:?}/gc.int" "${E:?}/log" int > "${E:?}/int.out" 2>&1 &
		_h=$!
		set +m
		settle "$_h"
		record "$_h"
		wait_file 30 "${E:?}/gc.int" || bad "stop: the grandchild never started (INT)"
		kill -s INT -- "-$_h"
		_st=0
		if ended 30 "$_h" "stop: the lock shell did not exit on INT to its group"; then collect "$_h" 2> /dev/null || _st=$?; fi
		# the group's INT reaches only the grant, which sends it on to the
		# lock shell as TERM, so the lock shell exits 143 by its TERM trap
		# (FIX314); the test still takes 130, as before the lock shell left the
		# group (TASK258 slice 3b-2)
		[ "$_st" -eq 130 ] || [ "$_st" -eq 143 ] || bad "stop: wanted exit 130 or 143 on INT, got $_st"
		[ "$(B lock status)" = lock=free ] || bad "stop: INT did not release the lock"
		outlived "$(cat "${E:?}/gc.int")" "stop: a grandchild of the command outlived the lock (INT)"
		# INT to the lock shell alone (lock status's child=), which the
		# grant never sends on: the lock shell's own INT trap stops the
		# command and runs the release, so lock run exits 130, the lock.log
		# row "freed" is written and the quiet marker is gone (TASK258 slice
		# 3b-2 review, correctness N1: the group INT above may run either
		# trap, so only this reaches the INT trap for sure).
		set -m
		sh "$R/bench.sh" lock run --quiet lsint -- sh "${E:?}/gc.sh" "${E:?}/gc.lsint" "${E:?}/log" int > "${E:?}/lsint.out" 2>&1 &
		_h=$!
		set +m
		settle "$_h"
		record "$_h"
		wait_file 30 "${E:?}/gc.lsint" || bad "stop: the grandchild never started (INT to the lock shell)"
		_ls=$(B lock status | sed -n 's/^lock=held label=lsint .* child=\([0-9]*\) .*/\1/p')
		case $_ls in
		'' | 0* | *[!0-9]*) bad "stop: lock status named no lock shell for lsint" ;;
		*) kill -s INT "$_ls" ;;
		esac
		_st=0
		if ended 30 "$_h" "stop: the lock run did not exit on INT to its lock shell"; then collect "$_h" 2> /dev/null || _st=$?; fi
		[ "$_st" -eq 130 ] || bad "stop: wanted exit 130 on INT to the lock shell, got $_st"
		[ "$(grep -c ' freed label=lsint ' "${E:?}/state/lock.log")" -eq 1 ] || bad "stop: INT to the lock shell wrote no freed row: the release did not run ($(tr '\n' '|' < "${E:?}/state/lock.log"))"
		[ ! -e "${E:?}/state/quiet" ] || bad "stop: INT to the lock shell left the quiet marker"
		[ "$(B lock status)" = lock=free ] || bad "stop: INT to the lock shell did not release the lock"
		outlived "$(cat "${E:?}/gc.lsint")" "stop: a grandchild of the command outlived the lock (INT to the lock shell)"
		# The command's own INT trap runs: INT is not ignored under the lock.
		_st=0
		_out=$(B lock run trapper -- sh -c 'trap "echo handled; exit 5" INT; kill -INT $$; echo unhandled') || _st=$?
		[ "$_st" -eq 5 ] && [ "$_out" = handled ] || bad "stop: the command's own INT trap did not run under lock run (status $_st, output $_out)"
	else
		echo "$me: SIGINT is ignored where this check runs, so the INT tests are skipped"
	fi
	# A command that stays stopped (a STOP to its group here; at a
	# terminal, one that touches it from the background, below) is said,
	# its group is stopped, and the lock is freed with 74, never a wait
	# without end (FIX239: the supervisor's --stopped). No signal goes to
	# the lock shell. The supervisor gives the command every signal at its
	# default, whatever this check inherits.
	start env BENCH_STOP_GRACE=0 sh "$R/bench.sh" lock run stopped -- sh "${E:?}/gc.sh" "${E:?}/gc.stop" "${E:?}/log" stopped > "${E:?}/stopped.out" 2>&1
	_h=$BG
	wait_held 30 stopped || bad "stop: the stopped command's holder never showed"
	wait_file 30 "${E:?}/gc.stop" || bad "stop: the stopped command's grandchild never started"
	_gs=$(cat "${E:?}/gc.stop" 2> /dev/null) || _gs=
	_c=$(ps -o pgid= -p "$_gs" 2> /dev/null | tr -d ' ') || _c=
	case $_c in
	'' | *[!0-9]*) bad "stop: no process group read for the stopped command's grandchild" ;;
	*) kill -s STOP -- "-$_c" ;;
	esac
	_st=0
	if ended 30 "$_h" "stop: lock run still waits on a stopped command"; then collect "$_h" || _st=$?; fi
	[ "$_st" -eq 74 ] || bad "stop: wanted exit 74 from a stopped command, got $_st"
	grep -q '^bench: the command stayed stopped' "${E:?}/stopped.out" || bad "stop: a stopped command was not said"
	[ "$(B lock status)" = lock=free ] || bad "stop: a stopped command's lock was not released"
	outlived "$(cat "${E:?}/gc.stop")" "stop: the stopped command's grandchild outlived the lock"
	# One that is continued at once (0.3 s, within the lock's 2 s) is left
	# alone: it goes on and exits with its own status. (That one still
	# running when the 2 s end is left alone is check-supervise's
	# stopped-continued, on the test clock.)
	_st=0
	B lock run cont -- sh -c '(sleep 0.3; kill -CONT $$) & kill -STOP $$; exit 7' > "${E:?}/cont.out" 2>&1 || _st=$?
	[ "$_st" -eq 7 ] || bad "stop: a command continued at once exited $_st, not its own 7: $(tr '\n' ' ' < "${E:?}/cont.out")"
	# A command that exits and leaves work running in its group: the work is
	# stopped before the lock is free. Its line is looked for below.
	_st=0
	B lock run left -- sh -c 'sh "$1" "$2" "$3" left & echo left-end >> "$3"' x "${E:?}/gc.sh" "${E:?}/gc.left" "${E:?}/log" 2> "${E:?}/left.err" || _st=$?
	[ "$_st" -eq 0 ] || bad "stop: a command that left work running exited $_st"
	[ "$(B lock status)" = lock=free ] || bad "stop: the lock was not released after a command that left work running"
	grep -q '^bench: stopped what the command left running' "${E:?}/left.err" || bad "stop: the work a command left running was not said"
	# A command that exits and leaves one that catches TERM running in its
	# group: the leftover gets TERM at once (the supervisor's stop at the
	# leader's exit, TASK221 slice 3; it was given 1 to 2 s first) and the
	# same grace floor as on a signal (at least BENCH_STOP_GRACE + 5 s, even
	# when that is 0), so a nested bench.sh left running stops its own
	# bounded group first. The command exits once the leftover has set its
	# trap (its pid file). Under a lock of its own (l2), checked below with s2.
	mkdir "${E:?}/l2"
	printf '%s\n' 'sh "$1" "$2" "$3" & _n=0; while [ ! -s "$2" ] && [ "$_n" -lt 300 ]; do sleep 0.1; _n=$((_n + 1)); done; exit 0' > "${E:?}/leave.sh"
	_t2=$(date +%s)
	start sh -c 'st=0; env BENCH_STATE="$1/state" BENCH_STOP_GRACE=0 sh "$2/bench.sh" lock run left2 -- sh "$4" "$3" "$1/pid" "$1/log" > "$1/out" 2>&1 || st=$?; echo "$st" > "$1/st"; date +%s > "$1/end"' x "${E:?}/l2" "$R" "${E:?}/stubborn.sh" "${E:?}/leave.sh"
	# At a terminal (a pty from script, when there is one): a command that
	# touches it from its background process group is stopped by the
	# terminal, said, and stopped with its group, and the lock freed with
	# 74 (FIX239).
	if script -q /dev/null true < /dev/null > /dev/null 2>&1; then
		printf '%s\n' 'st=0; sh "$1/bench.sh" lock run tty -- sh -c "stty -echo < /dev/tty; echo after-stty" > "$2/tty.out" 2>&1 || st=$?; echo "$st" > "$2/tty.st"' > "${E:?}/tty.sh"
		start env BENCH_STOP_GRACE=0 script -q /dev/null sh "${E:?}/tty.sh" "$R" "${E:?}" < /dev/null > /dev/null 2>&1
		_h=$BG
		ended 30 "$_h" "stop: a command that touched the terminal held the lock" || true
		wait_file 30 "${E:?}/tty.st" || bad "stop: the terminal test never ended"
		[ "$(cat "${E:?}/tty.st" 2> /dev/null)" = 74 ] || bad "stop: a command that touched the terminal: wanted 74, got $(cat "${E:?}/tty.st" 2> /dev/null)"
		grep -q '^bench: the command stayed stopped' "${E:?}/tty.out" || bad "stop: a command that touched the terminal was not said"
		if grep -q after-stty "${E:?}/tty.out"; then bad "stop: a command that touched the terminal went on"; fi
		[ "$(B lock status)" = lock=free ] || bad "stop: a command that touched the terminal left the lock held"
	else
		[ "${CHECK_BENCH_TTY_REQUIRE:-0}" != 1 ] || { bad "stop: CHECK_BENCH_TTY_REQUIRE=1 and there is no working script(1) for the terminal test"; return 1; }
		echo "$me: no working script(1) here, so the terminal test is skipped"
	fi
	# The command that catches TERM, started above: killed after the floor.
	wait_file 30 "${E:?}/s2/end" || bad "stop: the lock shell did not exit after TERM to a command that ignores it"
	forget_ended "$_sl"
	_t1=$(cat "${E:?}/s2/end" 2> /dev/null || echo 0)
	[ "$(cat "${E:?}/s2/st" 2> /dev/null)" = 143 ] || bad "stop: wanted exit 143 from the stubborn command's lock shell, got $(cat "${E:?}/s2/st" 2> /dev/null)"
	[ $((_t1 - _t0)) -ge 4 ] || bad "stop: with BENCH_STOP_GRACE=0 the lock shell killed its command after $((_t1 - _t0)) s, under its floor of 5 s"
	[ $((_t1 - _ts)) -le 19 ] || bad "stop: a command that ignores TERM was stopped after $((_t1 - _ts)) s, not within the grace floor of 5 s and a margin"
	[ "$(env BENCH_STATE="${E:?}/s2/state" sh "$R/bench.sh" lock status)" = lock=free ] || bad "stop: the stubborn command's lock was not released"
	grep -q got-term "${E:?}/s2/log" || bad "stop: the stubborn command never got TERM"
	outlived "$(cat "${E:?}/s2/pid")" "stop: the stubborn command outlived the lock"
	# The command that left one that catches TERM running, started above.
	wait_file 30 "${E:?}/l2/end" || bad "stop: lock run did not return after a command left one that ignores TERM running"
	_t3=$(cat "${E:?}/l2/end" 2> /dev/null || echo 0)
	[ "$(cat "${E:?}/l2/st" 2> /dev/null)" = 0 ] || bad "stop: wanted exit 0 from a command that left one that ignores TERM running, got $(cat "${E:?}/l2/st" 2> /dev/null)"
	[ $((_t3 - _t2)) -ge 4 ] || bad "stop: with BENCH_STOP_GRACE=0 the work a command left running was killed after $((_t3 - _t2)) s, under the floor of 5 s"
	[ "$(env BENCH_STATE="${E:?}/l2/state" sh "$R/bench.sh" lock status)" = lock=free ] || bad "stop: the lock was not released after a command left one that ignores TERM running"
	grep -q got-term "${E:?}/l2/log" || bad "stop: the work a command left running never got TERM"
	outlived "$(cat "${E:?}/l2/pid" 2> /dev/null)" "stop: the work a command left running, which ignores TERM, outlived the lock"
	# Commands that print nothing themselves: no job notice either.
	if foreign "${E:?}/stopped.out" "${E:?}/term.out" "${E:?}/left.err" > "${E:?}/foreign"; then
		cat "${E:?}/foreign"
		bad "stop: the lock shell printed a line that is not its own (a job notice), above"
	fi
	# A grandchild that still ran once its lock was free has written its line
	# by now: the last of those locks was freed before the 5 s of l2 began.
	if grep -q 'late$' "${E:?}/log"; then bad "stop: something wrote after the lock was free: $(grep 'late$' "${E:?}/log" | tr '\n' ' ')"; fi
	outlived "$(cat "${E:?}/gc.left" 2> /dev/null)" "stop: the work a command left running outlived the lock"
	[ "$fails" -eq 0 ]
}

# t_lock_stop_first (FIX553): a command that is stopped before the supervisor
# first looks at it. A line more in a copy of supervise.c holds that moment open
# until the command has stopped itself. The lock must not be given up while the
# command lives: it is stopped with 74 like any other. It ignores the HUP that
# the kernel sends to a stopped group whose supervisor has gone, and once it is
# continued it waits on a FIFO that nobody opens.
t_lock_stop_first() {
	fresh stopfirst
	case_start
	mkfifo "${E:?}/never"
	mkdir "${E:?}/tree"
	cp -R "$R" "${E:?}/tree/bench"
	cp -R "$BENCH_SV_LIB" "${E:?}/tree/lib"
	lit "${E:?}/tree/lib/supervise.c" '	sv_track(sv_leader);' '	{ struct kinfo_proc k; while (sg_read(sv_leader, &k) == 1 && k.kp_proc.p_stat != SSTOP && !sg_exiting(&k)) usleep(1000); } sv_track(sv_leader);' ||
		bad "stop-first: the held copy of supervise.c could not be made"
	start env BENCH_SV_LIB= BENCH_STOP_GRACE=0 sh "${E:?}/tree/bench/bench.sh" lock run first -- sh -c 'trap "" HUP; echo "$$" > "$1"; kill -s STOP "$$"; : < "$2"' x "${E:?}/gc.first" "${E:?}/never" > "${E:?}/first.out" 2>&1
	_h=$BG
	_st=0
	if ended 30 "$_h" "stop-first: lock run still waits on a stopped command"; then collect "$_h" || _st=$?; fi
	[ "$_st" -eq 74 ] || bad "stop-first: wanted exit 74 from a command stopped in its first moment, got $_st: $(cat "${E:?}/first.out")"
	outlived "$(cat "${E:?}/gc.first" 2> /dev/null)" "stop-first: the lock was given up while its command lived"
	[ "$(B lock status)" = lock=free ] || bad "stop-first: the lock was not released"
	[ "$fails" -eq 0 ]
}

# t_lock_tostop (FIX314): at a terminal set to "stty tostop" (a pty from
# script), where a write stops a process of a background group. The lock
# shell is in one, and here it writes to the terminal before its command
# starts: it reclaims <state>/lock from a dead older tree's holder, and says
# so. The command must start all the same, and a TERM to the lock run must
# end it and free the lock.
t_lock_tostop() {
	if ! script -q /dev/null true < /dev/null > /dev/null 2>&1; then
		[ "${CHECK_BENCH_TTY_REQUIRE:-0}" != 1 ] || { bad "tostop: CHECK_BENCH_TTY_REQUIRE=1 and there is no working script(1) for the terminal test"; return 1; }
		echo "$me: no working script(1) here, so the tostop test is skipped"
		return 0
	fi
	fresh tostop
	case_start
	sh -c 'exit 0' &
	_dp=$!
	wait "$_dp" || :
	mkdir -p "${E:?}/state/lock"
	printf 'label=old\npid=%s\nchild=%s\nstart=2026-12-01T00:00:00Z\ntoken=t-1-2-3\n' "$_dp" "$_dp" > "${E:?}/state/lock/holder"
	printf '%s\n' 'stty tostop < /dev/tty; st=0; sh "$1/bench.sh" lock run tostop -- sh -c "echo ran > \"\$0\"; exec tail -f /dev/null" "$2/ran" || st=$?; echo "$st" > "$2/st"' > "${E:?}/tostop.sh"
	start env BENCH_STOP_GRACE=0 script -q /dev/null sh "${E:?}/tostop.sh" "$R" "${E:?}" < /dev/null > "${E:?}/tty.out" 2>&1
	_h=$BG
	wait_file 30 "${E:?}/ran" || bad "tostop: the lock run's command did not start at a terminal set to tostop: $(B lock status 2> /dev/null | tr '\n' '|')"
	grep -q 'bench: reclaimed a stale lock' "${E:?}/tty.out" || bad "tostop: the lock shell did not say on the terminal that it reclaimed the older tree's lock: $(tr '\n' '|' < "${E:?}/tty.out")"
	_tp=$(B lock status 2> /dev/null | sed -n 's/^lock=[a-z]* .* pid=\([0-9]*\) child=.*/\1/p') || _tp=
	case $_tp in
	'' | *[!0-9]*) bad "tostop: no lock run read at the terminal" ;;
	*) kill -TERM "$_tp" ;;
	esac
	ended 30 "$_h" "tostop: the lock run held the lock after a TERM" || true
	[ "$(cat "${E:?}/st" 2> /dev/null)" = 143 ] || bad "tostop: wanted 143 on TERM, got $(cat "${E:?}/st" 2> /dev/null)"
	[ "$(B lock status)" = lock=free ] || bad "tostop: the lock was not free after the TERM"
	[ "$fails" -eq 0 ]
}

# t_lock_release_signal (FIX499): a signal to the lock shell while it
# releases (run), and to the group of another bench.sh command, as a Ctrl-C
# sends it, while that removes its temporary directory (case). On the PATH of
# this one command a cat holds it where it reads the quiet marker, before it
# has removed anything, and an rm where it removes the directory, and at no
# other file (FIX501): each makes the file here, then naps until the case has
# made the file go, at most 120 times (60 s at least), so a KILL of the check
# does not leave it for ever. The case makes go only once it has sent the
# signal, so within those naps the signal comes first however slow the host.
# A command that never gets there makes no here: the case is then red after
# 30 s, and makes go all the same. The record that the run leaves names a
# group that has gone.
t_lock_release_signal() {
	fresh relsig
	case_start
	for _sg in TERM HUP INT; do
		if [ "$_sg" = INT ] && [ -z "$INT_OK" ]; then
			echo "$me: SIGINT is ignored where this check runs, so the INT part of t_lock_release_signal is skipped"
			continue
		fi
		for _sc in run case; do
			fresh "relsig-$_sg-$_sc"
			mkdir "${E:?}/bin" "${E:?}/tmp"
			for _sb in cat rm; do
				_sf='*/state/quiet'
				[ "$_sb" = cat ] || _sf='-rf\ */tmp/bench.*'
				printf '#!/bin/sh\ncase "$*" in\n%s) echo 1 > "%s/here"; n=0; while [ ! -e "%s/go" ] && [ "$n" -lt 120 ]; do sleep 0.5; n=$((n + 1)); done ;;\nesac\nexec "%s" "$@"\n' "$_sf" "${E:?}" "${E:?}" "$(command -v "$_sb")" > "${E:?}/bin/$_sb"
				chmod +x "${E:?}/bin/$_sb"
			done
			_w=0
			set -- case null-sleep
			if [ "$_sc" = run ]; then
				_w=7
				set -- lock run --quiet rs -- sh -c 'cd "$1/held" && mkdir -p "$BENCH_LOCK_TOKEN" && printf "pid=999999\ngroup=999999\n" > "$BENCH_LOCK_TOKEN/untold.999999"; exit 7' x "${E:?}/state"
			fi
			set -m
			env PATH="${E:?}/bin:$PATH" TMPDIR="${E:?}/tmp" sh "$R/bench.sh" "$@" > "${E:?}/out" 2>&1 &
			_h=$!
			set +m
			settle "$_h"
			record "$_h"
			_st=0 _msg= _sp=-$_h
			if wait_file 30 "${E:?}/here"; then
				[ "$_sc" != run ] || _sp=$(sed -n 's/^pid=//p' "${E:?}/state/quiet")
				kill -s "$_sg" -- "$_sp" || _msg="the signal was not sent"
			else
				_msg="it never got to the file it was to be held at: $(tr '\n' '|' < "${E:?}/out")"
			fi
			: > "${E:?}/go"
			[ -z "$_msg" ] || bad "relsig: $_sc: $_sg: $_msg"
			if ended 30 "$_h" "relsig: $_sc: $_sg: it did not end"; then collect "$_h" 2> /dev/null || _st=$?; fi
			[ "$_st" -eq "$_w" ] || bad "relsig: $_sc: $_sg in the clean-up: wanted the command's status $_w, got $_st"
			[ "$_sc" != run ] || [ "$(grep -c ' freed label=rs ' "${E:?}/state/lock.log")" -eq 1 ] || bad "relsig: $_sc: $_sg in the clean-up: no freed row"
			_l=$(cd "${E:?}" && ls -d state/quiet state/lock state/held/* tmp/bench.* 2> /dev/null | tr '\n' ' ')
			[ -z "$_l" ] || bad "relsig: $_sc: $_sg in the clean-up left $_l"
		done
	done
	[ "$fails" -eq 0 ]
}

# t_lock_release_fifo (FIX499): the release, which takes no signal, blocks on
# no file: lock status and a lock run each leave a FIFO at <state>/quiet or
# <state>/lock.log and end by themselves (bounded and freed as in
# t_lock_bridge_log); a link at each is not followed; a FIFO, a directory or a
# link (to a record of a group that has gone, or to a directory) at a
# record's name keeps the lock until the command that the note names has run
# (rm -f, or rm -rf for the directory). A directory whose name is no
# record's, which the release cannot remove, is left and keeps nothing; a
# nested lock run --quiet opens no FIFO at <state>/quiet (FIX501).
t_lock_release_fifo() {
	fresh relfifo
	case_start # a signal waits for the part, whose shell ends what it started
	parts release_fifo open link record noid nested
}
# release_fifo_open [<file>]: a FIFO at each of the two files, or at that one
release_fifo_open() {
	case_start
	for _ff in ${1:-quiet lock.log}; do
		for _fk in status run; do
			fresh "relfifo-$_ff-$_fk"
			mkdir "${E:?}/state" && mkfifo "${E:?}/state/$_ff" || bad "release-fifo: cannot make a FIFO"
			_w=0 _msg=
			set -- status
			if [ "$_fk" = run ]; then _w=7 && set -- run rf -- sh -c 'exit 7'; fi
			start sh "$R/bench.sh" lock "$@" > "${E:?}/out" 2>&1
			_h=$BG
			wait_gone 30 "$_h" || _msg="lock $_fk hung on a FIFO at <state>/$_ff"
			[ -p "${E:?}/state/$_ff" ] || _msg="${_msg:+$_msg; }lock $_fk did not leave the FIFO at <state>/$_ff"
			bridge_unfifo "${E:?}/state/$_ff"
			finish release-fifo "$_h" "$_w"
			[ -z "$_msg" ] || bad "release-fifo: $_msg"
		done
	done
	[ "$_ff" != lock.log ] || grep -q '^bench: not logged: <state>/lock.log is not a regular file.*: freed label=rf ' "${E:?}/out" || bad "release-fifo: the lock run did not say that its freed row is not in lock.log: $(tr '\n' '|' < "${E:?}/out")"
}
release_fifo_link() {
	case_start
	fresh relfifo-link
	B lock run --quiet rl -- sh -c 'cd "$1" && for f in quiet lock.log; do mv "$f" "../$f" && ln -s "../$f" "$f"; done' x "${E:?}/state" 2> /dev/null || bad "release-fifo: the lock run with the links failed"
	[ -h "${E:?}/state/quiet" ] || bad "release-fifo: the release read the quiet marker through a link"
	[ "$(grep -c . "${E:?}/lock.log")" -eq 1 ] || bad "release-fifo: the release wrote to lock.log through a link"
}
# release_fifo_record [<kind>]: each of the four at a record's name, or that one
release_fifo_record() {
	case_start
	for _mk in ${1:-fifo directory link dirlink}; do
		fresh relfifo-record
		_fk=f
		case $_mk in
		fifo) _mk=mkfifo ;;
		directory) _mk=mkdir _fk=rf ;;
		link) _mk='ln -s ../../../gone' ;;
		dirlink) _mk='ln -s ..' ;;
		*) no_proof "release-fifo: no record of the kind $_mk" ;;
		esac
		printf 'pid=999999\ngroup=999999\n' > "${E:?}/gone"
		start sh "$R/bench.sh" lock run rr -- sh -c 'cd "$1/held" && mkdir -p "$BENCH_LOCK_TOKEN" && $2 "$BENCH_LOCK_TOKEN/untold.999999"; exit 7' x "${E:?}/state" "$_mk" > "${E:?}/out" 2>&1
		_h=$BG
		wait_file 30 "${E:?}/out" || : # the release's note, the first line there
		_rm=$(sed -n "s|^bench: keeping the lock while recorded pid 999999 .*: \\(rm -$_fk '[^']*/untold\\.999999'\\)\$|\\1|p" "${E:?}/out")
		[ -n "$_rm" ] && sh -c "$_rm" || bad "release-fifo: a $_mk at a record's name did not keep the lock, said with the rm -$_fk that removes it: $(tr '\n' '|' < "${E:?}/out")"
		finish release-fifo "$_h" 7
		[ "$(B lock status)" = lock=free ] || bad "release-fifo: the lock was not free once the named command had removed what $_mk made at a record's name"
	done
}

release_fifo_noid() {
	case_start
	_st=0
	B lock run rn -- sh -c 'mkdir -p "$1/held/$BENCH_LOCK_TOKEN/untold.none"; exit 7' x "${E:?}/state" > "${E:?}/out" 2>&1 || _st=$?
	[ "$_st" -eq 7 ] && [ "$(grep -c ' freed label=rn ' "${E:?}/state/lock.log")" -eq 1 ] || bad "release-fifo: a directory untold.none ended the release: status $_st, not the command's 7, or no freed row: $(tr '\n' '|' < "${E:?}/out")"
}
release_fifo_nested() {
	case_start
	mkdir "${E:?}/state" && mkfifo "${E:?}/state/quiet" || bad "release-fifo: cannot make a FIFO"
	start sh "$R/bench.sh" lock run --needs timing ro -- sh "$R/bench.sh" lock run --quiet ri -- cp "${E:?}/state/quiet" "${E:?}/seen" > "${E:?}/out" 2>&1
	_h=$BG _msg=
	wait_gone 30 "$_h" || _msg="a nested lock run --quiet hung on a FIFO at <state>/quiet"
	bridge_unfifo "${E:?}/state/quiet"
	finish release-fifo "$_h" 0
	[ -z "$_msg" ] || bad "release-fifo: $_msg"
	grep -qx label=ri "${E:?}/seen" || bad "release-fifo: the nested lock run --quiet wrote no marker in the FIFO's place"
}

# t_lock_stop_end (FIX354): t_lock_stop ends what it started when it ends
# early. It runs with stop_plant, which ends it with 3: the planted command
# must be gone, and the case must have found nothing left. Nothing here is
# timed: the command is recorded after it catches TERM and ends by itself
# only after a minute. What is found running is ended here, by the pid and the start
# time stop_plant wrote down, before anything is said, so a mutant of the
# clean-up leaves nothing either.
# stop_plant_end: ends the plant on a signal too, which a mutant of case_end
# leaves: by its pid file, there before stop_plant has written plant, then by
# that.
stop_plant_end() {
	_sp=$(cat "${tmp:?}/stop/plant.pid" 2> /dev/null) || _sp=
	case $(ps -ww -o args= -p "${_sp:-0}" 2> /dev/null) in
	*"/${tmp##*/}/stop/plant.pid "*) kill -s KILL "$_sp" ;;
	esac
	while read -r _sp _si; do if pid_same "$_sp" "$_si"; then kill -s KILL "$_sp"; fi; done < "${tmp:?}/stop/plant"
}
t_lock_stop_end() {
	_ok=0
	trap '_rc=$?; stop_plant_end; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
	on_signal
	_se=0
	(STOP_PLANT=1 && t_lock_stop) > "${tmp:?}/stop-end.out" 2>&1 || _se=$?
	_sr=
	while read -r _sp _si; do
		pid_same "$_sp" "$_si" || continue
		_sr="$_sr $_sp"
		kill -KILL "$_sp" 2> /dev/null || true
		wait_gone 5 "$_sp" || _sr="$_sr(not ended by KILL)"
	done < "${tmp:?}/stop/plant"
	[ -z "$_sr" ] || bad "stop-end: t_lock_stop ended and left what it started running: pid$_sr; it said: $(tr '\n' ' ' < "${tmp:?}/stop-end.out")"
	[ "$_se" -eq 3 ] || bad "stop-end: wanted the planted early end's status 3 with nothing left, got $_se: $(tr '\n' ' ' < "${tmp:?}/stop-end.out")"
	[ "$fails" -eq 0 ]
}

# term_group <pid>: TERM to the group of <pid>, unless <pid> has gone; also
# when ps gives no answer for it (pid_running's 2), so that a case never says
# that a process outlived a TERM which was not sent (FIX501).
term_group() {
	_tg=0
	pid_running "$1" || _tg=$?
	[ "$_tg" -eq 1 ] || kill -s TERM -- "-$1" 2> /dev/null || :
}

# t_stopped (FIX354): the gate stops the check, TERM to its group and KILL
# 10 s later. A shell stands for the check's main shell (its own scratch
# directory, cleanup and traps) and runs a case in the foreground that has
# started a command which ignores TERM, in a process group of its own, so
# neither signal of the gate reaches it. The case does not record it, so
# only the walk over the case's own children finds it. Within the 10 s the command must be
# gone and the scratch directory too. What is left is ended here.
t_stopped() {
	fresh stopped
	case_start # a signal to the real check ends what is started here
	grandchild "${E:?}"
	_sd=${E:?}/${tmp##*/}-sub
	set -m
	(
		set +m
		tmp=$_sd
		mkdir "${tmp:?}"
		: > "${tmp:?}/pids"
		trap cleanup EXIT
		on_signal
		(
			E=${tmp:?}/case
			mkdir "${E:?}"
			case_start
			set -m
			sh "${E:?}/../../stubborn.sh" "${E:?}/plant.pid" "${E:?}/log" &
			set +m
			wait_file 30 "${E:?}/plant.pid" || exit 4
			_pp=$(cat "${E:?}/plant.pid")
			printf '%s %s\n' "$_pp" "$(pid_id "$_pp")" > "${E:?}/../../plant"
			_n=0
			while [ "$_n" -lt 600 ]; do sleep 0.1; _n=$((_n + 1)); done
			_ok=1 # never signalled: status 0, which is not the 143 wanted below
		)
	) > "${E:?}/out" 2>&1 &
	_h=$!
	set +m
	record "$_h"
	wait_file 30 "${E:?}/plant" || bad "stopped: the planted command never started: $(cat "${E:?}/out")"
	term_group "$_h"
	_sr=
	if ! wait_gone 10 "$_h"; then
		kill -s KILL -- "-$_h"
		_sr=" the check still ran 10 s after TERM;"
		wait_gone 5 "$_h" || _sr="$_sr and 5 s after KILL;"
	fi
	_st=0
	collect "$_h" 2> /dev/null || _st=$?
	read -r _sp _si < "${E:?}/plant" || true
	if pid_same "${_sp:-}" "${_si:-}"; then
		kill -KILL "$_sp" 2> /dev/null || true
		_sr="$_sr the planted command, pid $_sp, still ran;"
	fi
	[ ! -e "$_sd" ] || _sr="$_sr the scratch directory is left;"
	[ -z "$_sr" ] || bad "stopped: after the gate's TERM and KILL:$_sr it said: $(tr '\n' ' ' < "${E:?}/out")"
	[ "$_st" -eq 143 ] || bad "stopped: wanted exit 143 on TERM, got $_st: $(tr '\n' ' ' < "${E:?}/out")"
	[ "$fails" -eq 0 ]
}

# t_end_look (FIX354): the check's cleanup fails the check, and names the
# pid, when a process has the scratch directory in its arguments, with the
# checkout's path not printed; and case_end signals nothing when ps gives no
# answer, whatever an older walk found, and says that it cannot tell.
t_end_look() {
	fresh look
	printf '%s\n' 'n=0' 'while [ "$n" -lt 900 ]; do sleep 0.1; n=$((n + 1)); done' > "${E:?}/loop.sh"
	_sd=${E:?}/${tmp##*/}-sub
	start sh "${E:?}/loop.sh" "${REAL%/scripts/bench}/zzq" "$_sd/zzq"
	_v=$BG
	_st=0
	(
		tmp=$_sd
		mkdir "${tmp:?}"
		: > "${tmp:?}/pids"
		_ok=1 END_LOOK=0
		trap cleanup EXIT
		exit 0
	) > "${E:?}/out" 2>&1 || _st=$?
	[ "$_st" -eq 1 ] && grep -q "still runs with the scratch path in its arguments: pid $_v: " "${E:?}/out" ||
		bad "look: the check's cleanup did not fail (status $_st) and name pid $_v, left with the scratch path: $(cat "${E:?}/out")"
	if grep -qF -- "${REAL%/scripts/bench}" "${E:?}/out"; then bad "look: the cleanup printed the checkout's path"; fi
	mkdir "${E:?}/bin"
	printf '#!/bin/sh\nexit 1\n' > "${E:?}/bin/ps"
	chmod +x "${E:?}/bin/ps"
	_st=0
	(
		case_start
		CASE_LIVE="$_v@an_older_walk" CASE_WAIT=0 CASE_LOOK=0
		PATH=${E:?}/bin:$PATH
		_ok=1 # so that only case_end's own answer can fail this
		exit 0
	) > "${E:?}/out" 2>&1 || _st=$?
	pid_running "$_v" || bad "look: with no answer from ps, case_end signalled pid $_v on an older walk's word"
	[ "$_st" -eq 1 ] && grep -q 'cannot tell whether a process was left running' "${E:?}/out" ||
		bad "look: with no answer from ps, case_end did not fail (status $_st) and say that it cannot tell: $(cat "${E:?}/out")"
	{ ended 0 "$_v" && collect "$_v"; } 2> /dev/null || true
	[ "$fails" -eq 0 ]
}

# The command under the lock (its supervisor's spawn since TASK221 slice
# 3; FIX83's forked shell is gone with the shell spawn) gets the caller's
# standard error, fds 3 and 9 closed, /dev/null when standard error is
# closed, and the caller's standard input, or /dev/null when that is closed.
t_spawn_stderr() {
	fresh spawn
	_st=0
	_out=$(B lock run in -- sh -c 'st=0; read x || st=$?; echo "got $x"; exit "$st"' <&-) || _st=$?
	[ "$_st" -eq 1 ] && [ "$_out" = "got " ] || bad "spawn: with standard input closed, wanted the command to read /dev/null (status 1, an empty read), got status $_st: $_out"
	_out=$(B lock run err -- sh -c 'echo to-stderr >&2; (: >&3) 2> /dev/null && echo fd3-open; (: >&9) 2> /dev/null && echo fd9-open' < /dev/null 2>&1 3< /dev/null 9> /dev/null)
	[ "$_out" = to-stderr ] || bad "spawn: wanted the command's standard error and fds 3 and 9 closed, got: $_out"
	_st=0
	B lock run noerr -- sh -c 'echo ran > "$1"; echo to-stderr >&2' x "${E:?}/noerr" 2>&- || _st=$?
	[ "$_st" -eq 0 ] && [ "$(cat "${E:?}/noerr" 2> /dev/null)" = ran ] || bad "spawn: with standard error closed, wanted the command run with /dev/null for it (status 0 and its line), got status $_st"
	# foreign itself: it masks the bench root and the scratch directory, it
	# fails closed on a file it cannot read, and the file name is not part
	# of the 200 characters of the line.
	printf '%s\n' "$REAL/core/common.sh: line 9: x: ${tmp:?}/y: nope" > "${E:?}/f.one"
	_out=$(foreign "${E:?}/f.one") || _out=
	case $_out in
	*"f.one: <bench>/core/common.sh: line 9: x: <tmp>/y: nope") ;;
	*) bad "spawn: foreign did not mask the bench root and the scratch directory, got: $_out" ;;
	esac
	case $_out in *"$REAL"* | *"$tmp"*) bad "spawn: foreign printed a path" ;; esac
	foreign "${E:?}/f.one" "${E:?}/f.missing" > "${E:?}/f.out" || bad "spawn: foreign passed over a file it cannot read"
	grep -q 'cannot read f.missing' "${E:?}/f.out" || bad "spawn: foreign did not name the file it cannot read"
	awk 'BEGIN { for (i = 0; i < 200; i++) printf "z"; print "END" }' > "${E:?}/f.long"
	foreign "${E:?}/f.long" > "${E:?}/f.out" || true
	case $(cat "${E:?}/f.out") in *"f.long: zzzz"*) ;; *) bad "spawn: foreign did not show the line after the file name" ;; esac
	[ "$(awk '{ print length($0) }' "${E:?}/f.out")" -eq $((${#me} + 4 + 6 + 2 + 200)) ] || bad "spawn: foreign counted the file name in the 200 characters"
	[ "$fails" -eq 0 ]
}

t_lock_defer() {
	fresh defer
	grandchild "${E:?}"
	: > "${E:?}/log"
	# A TERM that arrives between the supervisor's fork and the stored pid
	# (sv_start's window, TASK221 slice 3; it was the shell spawn's) finds the
	# supervisor as $! (sv_pid), and the command is stopped, not lost (as
	# today). The stall, which the TERM ends, is in a copy of scripts/bench
	# and scripts/lib, side by side, so the copy finds its own supervise.sh.
	_s=${tmp:?}/defer-tree/bench
	rm -rf "${tmp:?}/defer-tree"
	mkdir -p "${tmp:?}/defer-tree"
	cp -R "$R" "$_s"
	cp -R "$BENCH_SV_LIB" "${tmp:?}/defer-tree/lib"
	lit "${tmp:?}/defer-tree/lib/supervise.sh" 'SV_PID=$!' '_dw=0; while [ "$_dw" -lt 300 ]; do sleep 0.1; _dw=$((_dw + 1)); done; SV_PID=$!' || bad "defer: the injected stall does not apply"
	start env BENCH_STOP_GRACE=1 BENCH_SV_LIB= sh "$_s/bench.sh" lock run defer -- sh "${E:?}/gc.sh" "${E:?}/d.gc" "${E:?}/log" defer > "${E:?}/defer.out" 2>&1
	_h=$BG
	wait_file 30 "${E:?}/d.gc" || bad "defer: the grandchild never started"
	kill -TERM "$_h"
	_st=0
	if ended 30 "$_h" "defer: the lock shell did not exit on a TERM in the window"; then collect "$_h" || _st=$?; fi
	[ "$_st" -eq 143 ] || bad "defer: wanted exit 143 on a TERM in the window, got $_st"
	[ "$(B lock status)" = lock=free ] || bad "defer: the lock was not released"
	outlived "$(cat "${E:?}/d.gc")" "defer: a TERM in the window left the command's grandchild running"
	if grep -q 'defer-late$' "${E:?}/log"; then bad "defer: the command ran on after a TERM in the window"; fi
	[ "$fails" -eq 0 ]
}

t_bounded() {
	fresh bounded
	grandchild "${E:?}"
	: > "${E:?}/log"
	(
		BENCH_ROOT=$R
		. "$R/core/common.sh"
		BENCH_STOP_GRACE=1
		bfail() {
			echo "$me: $*"
			exit 1
		}
		# A command that exits and leaves work running in its group: the
		# work is stopped before the bound returns.
		_st=0
		bench_bounded 60 sh -c 'sh "$1" "$2" "$3" bleft 30 &' x "${E:?}/gc.sh" "${E:?}/b.left" "${E:?}/log" 2> "${E:?}/bleft.err" || _st=$?
		[ "$_st" -eq 0 ] || { echo "$me: bounded: a command that left work running gave $_st, not 0"; exit 1; }
		grep -q '^bench: stopped what the command left running' "${E:?}/bleft.err" || { echo "$me: bounded: the work a command left running was not said"; exit 1; }
		# The wall bound (stops between 1 and 2.5 s) stops the command's
		# grandchild too.
		_st=0
		bench_bounded 1 sh "${E:?}/gc.sh" "${E:?}/b.gc" "${E:?}/log" wall 30 2> /dev/null || _st=$?
		[ "$_st" -eq 124 ] || { echo "$me: bounded: wanted 124 from a command over its wall time, got $_st"; exit 1; }
		outlived "$(cat "${E:?}/b.gc" 2> /dev/null)" "bounded: a grandchild outlived the wall bound" bfail
		# A command killed by a signal gives its status, and no job notice
		# (it names an internal path) reaches standard error.
		_st=0
		bench_bounded 60 sh -c 'sleep 0.3; kill -KILL $$' 2> "${E:?}/killed.err" || _st=$?
		[ "$_st" -eq 137 ] || { echo "$me: bounded: wanted 137 from a command killed by KILL, got $_st"; exit 1; }
		[ ! -s "${E:?}/killed.err" ] || { echo "$me: bounded: a job notice reached standard error"; exit 1; }
		# A wall time of 0 is one, not none.
		_st=0
		bench_bounded 0 sleep 60 2> /dev/null || _st=$?
		[ "$_st" -eq 124 ] || { echo "$me: bounded: wanted 124 past a wall time of 0, got $_st"; exit 1; }
		# A command that goes on after TERM is ended by the KILL, once the
		# caller's grace is over. No time is measured (FIX501): the stop comes
		# when the command has caught TERM (its pid file), the KILL is read
		# from the supervisor's events, and the grace from the arguments that
		# a script in the supervisor's place writes down before it becomes it.
		bench_sv
		printf '#!/bin/sh\necho "$*" > "%s"\nexec "%s" "$@"\n' "${E:?}/b.args" "$BENCH_SV" > "${E:?}/sv"
		chmod +x "${E:?}/sv"
		deaf_up() { [ -s "${E:?}/b.deaf" ]; }
		_st=0
		(BENCH_SV=${E:?}/sv BENCH_BOUNDED_UNTIL=deaf_up BENCH_BOUNDED_TAP=${E:?}/b.ev && bench_bounded 60 sh "${E:?}/stubborn.sh" "${E:?}/b.deaf" "${E:?}/log") 2> /dev/null || _st=$?
		grep -q -- ' --grace 1 ' "${E:?}/b.args" || { echo "$me: bounded: the supervisor did not get the caller's grace of 1 s: $(sed 's| -- .*||' "${E:?}/b.args")"; exit 1; }
		[ "$_st" -eq 124 ] && grep -qx 'exited status=137' "${E:?}/b.ev" || { echo "$me: bounded: a command that goes on after TERM was not ended by the KILL (status $_st): $(tr '\n' '|' < "${E:?}/b.ev")"; exit 1; }
		_st=0
		bench_bounded 60 sh -c 'exit 7' || _st=$?
		[ "$_st" -eq 7 ] || { echo "$me: bounded: wanted the command's status 7, got $_st"; exit 1; }
		# A command that is stopped (a STOP to its own group, once its
		# grandchild runs) is said, stopped with its group, and gives 124
		# (HOW=wall) at its wall time; nothing of it runs on.
		_st=0
		bench_bounded 2 sh -c 'echo $$ > "$4"; sh "$1" "$2" "$3" bstop 30 & while [ ! -s "$2" ]; do sleep 0.05; done; kill -s STOP -- "-$$"; echo bstop-went-on >> "$3"' x "${E:?}/gc.sh" "${E:?}/b.stop" "${E:?}/log" "${E:?}/b.leader" 2> "${E:?}/bstop.err" || _st=$?
		[ "$_st" -eq 124 ] || { echo "$me: bounded: wanted 124 from a stopped command past its wall time, got $_st"; exit 1; }
		grep -q '^bench: stopped a command that outlived its wall time' "${E:?}/bstop.err" || { echo "$me: bounded: a stopped command's stop was not said"; exit 1; }
		outlived "$(cat "${E:?}/b.leader" 2> /dev/null)" "bounded: a stopped command outlived the bound" bfail
		outlived "$(cat "${E:?}/b.stop" 2> /dev/null)" "bounded: a stopped command's grandchild outlived the bound" bfail
		if grep -q bstop-went-on "${E:?}/log"; then echo "$me: bounded: a stopped command went on after the bound stopped it"; exit 1; fi
		if grep -q 'late$' "${E:?}/log"; then echo "$me: bounded: something wrote after the bound returned: $(grep 'late$' "${E:?}/log" | tr '\n' ' ')"; exit 1; fi
		outlived "$(cat "${E:?}/b.left" 2> /dev/null)" "bounded: the work a command left running outlived the bound" bfail
	) || bad "bounded: the wall-time bound does not stop the whole command"
	[ "$fails" -eq 0 ]
}

# core_decoy <name>: starts a shell of this check's own as the leader of a
# process group of its own (python3's setpgid, no job control), with a
# sleep in that group, from a subshell that exits at once, so it is no
# child of this shell. Both end by themselves within 30 s. It sets _dp (the
# shell), _dm (the sleep) and _ds (the shell's start time, ps's lstart in
# UTC, its words one blank apart), and records both pids.
core_decoy() {
	rm -f "${E:?}/m.$1" "${E:?}/d.$1"
	(
		python3 -I -c 'import os, sys
os.setpgid(0, 0)
os.execvp("sh", ["sh", "-c", "sleep 600 & printf \"%s\\n\" \"$!\" > \"$1\"; wait", "x", sys.argv[1]])' "${E:?}/m.$1" &
		printf '%s\n' "$!" > "${E:?}/d.$1"
	) < /dev/null > /dev/null 2>&1
	wait_file 30 "${E:?}/m.$1" && wait_file 30 "${E:?}/d.$1" || return 1
	_dp=$(cat "${E:?}/d.$1")
	_dm=$(cat "${E:?}/m.$1")
	record "$_dp"
	record "$_dm"
	_ds=$(LC_ALL=C TZ=UTC0 ps -o lstart= -p "$_dp" 2> /dev/null | awk '{ $1 = $1; print }') || return 1
	[ -n "$_ds" ]
}
# core_decoy_end <pid>...: KILLs each pid that is still the process recorded
# (listed_same), and waits for it to go.
core_decoy_end() {
	for _de in "$@"; do
		if listed_same "$_de"; then command kill -KILL "$_de" 2> /dev/null || true; fi
		wait_gone 30 "$_de" || nok "a decoy ($_de) still ran 30 s after its KILL"
	done
}
# t_core_id: the lock state's records (FIX184, TASK221). Since TASK221
# slice 3 the core reads no start time of its own commands (the
# supervisor owns their reap), so what is left here is the lock's side: a
# group record holds the lock while its group has a member and no later
# group has its id, in UTC whatever the TZ of the writer and the reader;
# a record of an older harness (pid=, no group= or hand=) holds while its
# pid answers kill -0 (fail closed: a start time no longer decides); lock
# status names the holder's live records; the release frees a lock whose
# record holds nothing at once, with its records directory; a token that
# is empty or not of A-Z a-z 0-9 and - names no records directory; and
# bench_bounded_untold writes its group record, in <state>/held/<token>,
# with the time it was written. The records are read only by the hold's
# release and lock status (TASK258 slice 3b-1; lock status shows them for
# a live grant since 3b-2).
t_core_id() {
	fresh coreid
	(
		BENCH_ROOT=$R
		. "$R/core/common.sh"
		. "$R/core/lock.sh"
		BENCH_STOP_GRACE=1
		_f=0
		nok() {
			echo "$me: core-id: $*"
			_f=$((_f + 1))
			if [ -n "$MUTANT" ]; then exit 1; fi
		}
		core_decoy d1 || { echo "$me: core-id: the decoy did not start"; exit 1; }
		_d=$_dp _dm1=$_dm _ds1=$_ds
		_other='Thu Jan 1 00:00:00 1970'

		# The record (FIX184): the holder's shell and command here are a pid
		# that has exited, so the record alone decides.
		bench_lock_init
		# A hold's records directory is <state>/held/<token> only for a
		# token of A-Z a-z 0-9 and - (TASK258 slice 3b-1): empty, ., ..,
		# ../esc and a/b are refused, false with BENCH_LOCK_HOLD empty.
		for _tk in '' . .. ../esc a/b; do
			BENCH_LOCK_HOLD=x
			_tr=0
			bench_lock_hold "$_tk" || _tr=$?
			[ "$_tr" -eq 1 ] && [ -z "$BENCH_LOCK_HOLD" ] || nok "hold: the token [$_tk] was taken: r=$_tr HOLD=[$BENCH_LOCK_HOLD]"
		done
		sh -c 'exit 0' &
		_gp=$!
		wait "$_gp" 2> /dev/null || :
		# srec <token> <pid> <start> [<written> [<kind>]]: the hold <token>,
		# with one record, written at <written> (the decoy's own start when
		# not given, empty when empty); <kind> group writes a group record
		# (group=<pid>), else an older harness's pid record.
		srec() {
			bench_lock_hold "$1" || nok "record: bench_lock_hold refused the token $1"
			mkdir -p "${BENCH_LOCK_HOLD:?}"
			rm -f "${BENCH_LOCK_HOLD:?}"/untold.*
			_sk=
			if [ "${5:-}" = group ]; then _sk="group=$2
"; fi
			printf 'pid=%s\nstart=%s\nwritten=%s\ntoken=%s\n%s' "$2" "$3" "${4-$_ds1}" "$1" "$_sk" > "${BENCH_LOCK_HOLD:?}/untold.$2"
		}
		# A live pid record holds, whatever its start time says (TASK221
		# slice 3: the start time no longer decides, so another start, an
		# unknown one, a written time before it and a silent ps all hold),
		# and so does a live group record.
		for _how in same unknown unwritten nops other reused group; do
			case $_how in
			same) srec t-stale "$_d" "$_ds1" ;;
			unknown) srec t-stale "$_d" '?' ;;
			unwritten) srec t-stale "$_d" '?' '' ;;
			nops)
				srec t-stale "$_d" "$_ds1"
				ps() { return 1; }
				;;
			other) srec t-stale "$_d" "$_other" ;;
			reused) srec t-stale "$_d" '?' 'Sat Jan 1 00:00:00 2000' ;;
			group) srec t-stale "$_d" - "$(bench_lock_now)" group ;;
			esac
			bench_lock_untold_live || nok "record: $_how: a live record was not taken as live"
			unset -f ps
		done
		# That group record in a directory that can be listed but not searched
		# (mode 600): it is held as one that cannot be read, not as a hand
		# record, whose removal is offered while the group runs (FIX499).
		chmod 600 "${BENCH_LOCK_HOLD:?}"
		bench_lock_untold_live || :
		chmod 700 "${BENCH_LOCK_HOLD:?}"
		[ "$BENCH_LOCK_UNREAD/$BENCH_LOCK_HAND" = "$_d/" ] || [ "$(id -u)" -eq 0 ] || nok "record: in a directory that cannot be searched: unread=[$BENCH_LOCK_UNREAD] hand=[$BENCH_LOCK_HAND], not unread=[$_d]"
		# lock status names a live grant's live records: a grant of this
		# test's own (label stale), its token read from its holder file.
		bench_grant
		"$BENCH_GRANT" --dir "$BENCH_LOCK_GRANT" --cpu 1 --label stale -- sleep 600 &
		_gg=$!
		record "$_gg"
		_gt= _gn=0
		while [ -z "$_gt" ] && [ "$_gn" -lt 300 ]; do
			_gt=$(ls "$BENCH_LOCK_GRANT" | sed -n 's/^h\.//p')
			[ -n "$_gt" ] || sleep 0.1
			_gn=$((_gn + 1))
		done
		srec "${_gt:-none}" "$_d" "$_ds1"
		# (its first line: the t-stale directory above follows as stale=;
		# lock=waiting: a grant run directly takes no <state>/lock, FIX324)
		_l=$(bench_lock_status | sed -n 1p)
		case $_l in
		"lock=waiting label=stale pid=$_gg child="[0-9]*" alive=yes since="*" needs=cpu untold=$_d") ;;
		*) nok "record: lock status does not show the live recorded pid: $_l" ;;
		esac
		kill -TERM "$_gg" 2> /dev/null || :
		wait "$_gg" 2> /dev/null || :
		rm -rf "${BENCH_LOCK_HOLD:?}"
		# A stale record holds nothing: a pid record whose pid has gone, a
		# group record whose group has none, and one whose leader started
		# after written= (another group under the id).
		for _how in gone groupgone reused; do
			case $_how in
			gone) srec t-stale "$_gp" "$_ds1" ;;
			groupgone) srec t-stale "$_gp" - "$(bench_lock_now)" group ;;
			reused) srec t-stale "$_d" - 'Sat Jan 1 00:00:00 2000' group ;;
			esac
			if bench_lock_untold_live; then nok "record: $_how: a stale record was taken as live"; fi
		done
		# Time zones (FIX184, round 2): a group record written under one TZ
		# and read under another, while its group runs, holds: written= and
		# the leader's start are both in UTC, whatever the caller's TZ. A
		# reader east of the writer that read the start in its own zone
		# would see the leader start after written=; a writer west of the
		# reader that wrote written= in its own zone would write it before
		# the leader's start.
		for _zz in UTC,Asia/Tokyo UTC,America/Los_Angeles America/Los_Angeles,UTC; do
			_zw=${_zz%%,*} _zr=${_zz#*,}
			_zt=$(TZ=$_zw && export TZ && bench_lock_now)
			srec t-stale "$_d" - "$_zt" group
			(TZ=$_zr && export TZ && bench_lock_untold_live) || nok "record: TZ $_zw then $_zr: a live group record was not taken as live"
		done
		rm -rf "${BENCH_LOCK_HOLD:?}"
		# This shell's own lock, with a stale record: the release frees it
		# at once.
		srec t-own "$_gp" "$_ds1"
		BENCH_LOCK_OWNED=1 BENCH_LOCK_MINE=t-own
		bench_lock_release 2> "${E:?}/rel.err"
		BENCH_LOCK_MINE=
		[ ! -e "$BENCH_LOCK_HELD/t-own" ] || nok "record: release: the release left its records directory"
		if [ -s "${E:?}/rel.err" ]; then nok "record: release: the release said it held for a stale record: $(cat "${E:?}/rel.err")"; fi
		# The record bench_lock_record writes, on today's path (TASK221
		# slice 2 hold): after a supervisor's 126, bench_bounded_untold
		# records the group its "spawned" event names (here the decoy's,
		# which still has a member) under this shell's lock, in its records directory
		# <state>/held/t-rec, made mode 0700. The record
		# carries the time it was written (bench_lock_now), and the reader
		# compares the group leader's start with it: written with the clock
		# at 2000, the leader started after written=, so it is another group
		# under the id and the record holds nothing.
		BENCH_LOCK_OWNED=1 BENCH_LOCK_MINE=t-rec
		printf 'spawned pgid=%s\n' "$_d" > "${E:?}/rec.ev"
		BENCH_BOUNDED_EV=${E:?}/rec.ev
		_w0=$(bench_lock_now)
		bench_bounded_untold 2> "${E:?}/rec.err"
		bench_lock_hold t-rec
		_rh=$(cat "${BENCH_LOCK_HOLD:?}/untold.$_d" 2> /dev/null) || _rh=
		case $(ls -ld "${BENCH_LOCK_HOLD:?}" "${BENCH_LOCK_HELD:?}" 2> /dev/null | cut -c1-10 | tr '\n' ' ') in
		'drwx------ drwx------ ') ;;
		*) nok "record: written: the records directories are not mode 0700: $(ls -ld "${BENCH_LOCK_HOLD:?}" "${BENCH_LOCK_HELD:?}" 2>&1 | tr '\n' ' ')" ;;
		esac
		[ "$(bench_kv "$_rh" group)" = "$_d" ] || nok "record: written: bench_bounded_untold wrote no group record for $_d: $(printf '%s' "$_rh" | tr '\n' ' ')"
		_w=$(bench_kv "$_rh" written)
		bench_lock_later "$_w" 'Sat Jan 1 00:00:00 2000' || nok "record: written: the group record holds no written time in the form of a start time: '$_w'"
		if bench_lock_later "$_w0" "$_w"; then nok "record: written: the record's written time ($_w) is before the call ($_w0)"; fi
		bench_lock_untold_live || :
		case " $BENCH_LOCK_UNTOLD " in
		*" $_d "*) ;;
		*) nok "record: written: the record of a live group did not hold (untold: $BENCH_LOCK_UNTOLD)" ;;
		esac
		rm -f "${BENCH_LOCK_HOLD:?}"/untold.*
		(
			bench_lock_now() { printf '%s' 'Sat Jan 1 00:00:00 2000'; }
			bench_bounded_untold
		) 2>> "${E:?}/rec.err"
		_w=$(bench_kv "$(cat "${BENCH_LOCK_HOLD:?}/untold.$_d" 2> /dev/null)" written)
		[ "$_w" = 'Sat Jan 1 00:00:00 2000' ] || nok "record: written: the record does not carry the clock's time when it was written: '$_w'"
		bench_lock_untold_live || :
		case " $BENCH_LOCK_UNTOLD " in
		*" $_d "*) nok "record: written: the reader took a group whose leader started after the record's written= ($_w) as the recorded one" ;;
		esac
		BENCH_BOUNDED_EV= BENCH_LOCK_OWNED= BENCH_LOCK_MINE=
		rm -rf "${BENCH_LOCK_HOLD:?}"

		core_decoy_end "$_d" "$_dm1"
		[ "$_f" -eq 0 ]
	) || bad "core-id: the lock state's records do not hold as they should (above)"
	[ "$fails" -eq 0 ]
}
# ---- The queue (FIX106): waiters are served in arrival order. ------------
# qfix: the scripts the queue tests run, in E. rec.sh <log> <label> appends
# "<label> start <time>", sleeps 0.2 s, then "<label> end <time>" (times
# from Time::HiRes); hold.sh <file> <log> <label> does the same, holding
# until <file> exists, or, so that a KILL of the check does not leave it for
# ever, for 12000 naps (600 s at least, longer than the waits of a case):
# then it ends with 1, and the case that finishes it is red.
qfix() {
	cat > "${E:?}/rec.sh" << 'EOF'
t() { perl -MTime::HiRes=time -e 'printf "%.6f\n", time'; }
printf '%s start %s\n' "$2" "$(t)" >> "$1"
sleep 0.2
printf '%s end %s\n' "$2" "$(t)" >> "$1"
EOF
	cat > "${E:?}/hold.sh" << 'EOF'
t() { perl -MTime::HiRes=time -e 'printf "%.6f\n", time'; }
printf '%s start %s\n' "$3" "$(t)" >> "$2"
_n=0
while [ ! -e "$1" ]; do [ "$_n" -lt 12000 ] || exit 1; sleep 0.05; _n=$((_n + 1)); done
printf '%s end %s\n' "$3" "$(t)" >> "$2"
EOF
	: > "${E:?}/log"
}
# wait_said <seconds> <file> [<pid>]: <file> says its caller, the lock run
# <pid>, waits for the lock.
wait_said() {
	_n=0 _wd=
	while ! grep -q "${4:-waiting for the lock}" "$2" 2> /dev/null; do
		[ -z "$_wd" ] && [ "$_n" -lt $(($1 * 10)) ] || return 1
		last_look "${3:-}"
		sleep 0.1
		_n=$((_n + 1))
	done
}
# holder <label> [<needs>]: a holder that keeps the lock until $E/release
# exists.
holder() {
	start sh "$R/bench.sh" lock run ${2:+--needs "$2"} "$1" -- sh "$E/hold.sh" "$E/release" "$E/log" "$1" > "${E:?}/$1.out" 2>&1
	HOLDER=$BG
	wait_held 30 "$1" "$HOLDER" || bad "queue: the holder $1 never held the lock"
}
# finish <test> <pid> <status> [<seconds>]: waits for <pid> (at most
# <seconds>, 30 by default, then reaps it), wants <status>. False, the
# failure counted by ended, when reap did not end <pid> (FIX177).
finish() {
	_st=0
	ended "${4:-30}" "$2" "$1: pid $2 did not finish" || return 1
	collect "$2" || _st=$?
	[ "$_st" -eq "$3" ] || bad "$1: pid $2 exited $_st, not $3"
}

# t_lock_giveup: a waiter behind a holder gives up after BENCH_LOCK_WAIT
# with the grant's 75 and its line; a waiter TERMed once it said that it
# waits, naming its needs and the holder, exits 143 and runs nothing, and
# neither is listed after (TASK258 slice 3b-2: the grant).
t_lock_giveup() {
	fresh giveup
	qfix
	holder H
	start env BENCH_LOCK_WAIT=2 sh "$R/bench.sh" lock run G -- echo ran > "${E:?}/g.out" 2>&1
	finish give-up "$BG" 75
	grep -q '^grant: the wait bound passed$' "${E:?}/g.out" || bad "give-up: the waiter did not say the wait bound passed: $(cat "${E:?}/g.out")"
	! grep -q '^ran$' "${E:?}/g.out" || bad "give-up: the waiter that gave up ran its command"
	start env BENCH_LOCK_WAIT=600 sh "$R/bench.sh" lock run --needs exclusive T -- echo ran > "${E:?}/t.out" 2>&1
	_w=$BG
	wait_said 30 "${E:?}/t.out" "$_w" && grep -q '^bench: waiting for the lock (needs exclusive) held by H (pid ' "${E:?}/t.out" || bad "give-up: the waiter did not say it waits, with its needs and the holder: $(cat "${E:?}/t.out")"
	kill -TERM "$_w"
	finish give-up "$_w" 143
	! grep -q '^ran$' "${E:?}/t.out" || bad "give-up: the TERMed waiter ran its command"
	B lock status > "${E:?}/status"
	# the holder's line and its count's (FIX323)
	[ "$(wc -l < "${E:?}/status")" -eq 2 ] && [ "$(sed -n 2p "${E:?}/status")" = "cpu=1 held=1" ] ||
		bad "give-up: a waiter that gave up or was TERMed is still listed: $(tr '\n' '|' < "${E:?}/status")"
	: > "${E:?}/release"
	finish give-up "$HOLDER" 0
	[ "$fails" -eq 0 ]
}

# t_lock_cpu_idle (FIX323): the cpu count belongs to the holds of cpu
# units, not to the state. On one idle state, BENCH_LOCK_CPU=2, then a lock
# run with it unset, then BENCH_LOCK_CPU=1: each runs (none is the grant's
# 78, which the permanent record made of every call after the first).
t_lock_cpu_idle() {
	fresh cpuidle
	_st=0
	_o=$(env BENCH_LOCK_CPU=2 sh "$R/bench.sh" lock run first -- echo FIRST-RAN 2>&1) || _st=$?
	[ "$_st" -eq 0 ] && [ "$_o" = FIRST-RAN ] || bad "cpu-idle: BENCH_LOCK_CPU=2 on a fresh state did not run (status $_st): $_o"
	_st=0
	_o=$(B lock run gate -- echo GATE-RAN 2>&1) || _st=$?
	[ "$_st" -eq 0 ] && [ "$_o" = GATE-RAN ] ||
		bad "cpu-idle: a lock run with BENCH_LOCK_CPU unset after a hold of 2 did not run (status $_st): $_o"
	_st=0
	_o=$(env BENCH_LOCK_CPU=1 sh "$R/bench.sh" lock run second -- echo SECOND-RAN 2>&1) || _st=$?
	[ "$_st" -eq 0 ] && [ "$_o" = SECOND-RAN ] ||
		bad "cpu-idle: BENCH_LOCK_CPU=1 on an idle state after a hold of 2 did not run (status $_st): $_o"
	[ "$(B lock status)" = lock=free ] || bad "cpu-idle: lock status is not lock=free on the idle state: $(B lock status)"
	[ "$fails" -eq 0 ]
}

# t_lock_cpu_overlap (FIX323): holds that count different cpu units never
# overlap. Beside a hold of count 1 (BENCH_LOCK_CPU unset), BENCH_LOCK_CPU=2
# is the grant's 78, says how to recover and runs nothing, and lock status
# ends with "cpu=1 held=1"; beside a hold of count 2, a lock run with
# BENCH_LOCK_CPU unset passes no --cpu, so it takes the count 2 and is
# granted the second unit (lock status: both holds, "cpu=2 held=2").
t_lock_cpu_overlap() {
	fresh cpuover
	qfix
	holder H
	rm -f "${E:?}/ran"
	_st=0
	env BENCH_LOCK_CPU=2 sh "$R/bench.sh" lock run w -- touch "${E:?}/ran" > /dev/null 2> "${E:?}/err" || _st=$?
	[ "$_st" -eq 78 ] && [ ! -e "${E:?}/ran" ] ||
		bad "cpu-overlap: BENCH_LOCK_CPU=2 beside a hold of count 1 was not the grant's 78 before it ran (status $_st): $(cat "${E:?}/err")"
	grep -q 'count 1 cpu units; run it again once they end' "${E:?}/err" ||
		bad "cpu-overlap: the 78 does not name the count in force and how to recover: $(cat "${E:?}/err")"
	_o=$(B lock status)
	[ "$(printf '%s\n' "$_o" | sed -n '$p')" = "cpu=1 held=1" ] ||
		bad "cpu-overlap: lock status does not end with the count in force: $(printf '%s' "$_o" | tr '\n' '|')"
	: > "${E:?}/release"
	finish cpu-overlap "$HOLDER" 0
	rm -f "${E:?}/release"
	BENCH_LOCK_CPU=2
	export BENCH_LOCK_CPU
	holder H2
	unset BENCH_LOCK_CPU
	start sh "$R/bench.sh" lock run beside -- true > "${E:?}/beside.out" 2>&1
	_b=$BG
	# (wait_held reads the first line only, and the two holders' order is
	# the grant's directory order). Granted, its lock shell waits for H2's
	# lock shell to free <state>/lock (the bridge, FIX324), so lock status
	# shows it lock=waiting until H2 ends; a hold the grant has not granted
	# is a waiter= line.
	wait_line 30 '^lock=(held|waiting) label=beside ' "$_b" ||
		bad "cpu-overlap: a lock run with BENCH_LOCK_CPU unset was not granted beside a hold of 2: $(tr '\n' '|' < "${E:?}/beside.out")"
	_o=$(B lock status)
	[ "$(printf '%s\n' "$_o" | sed -n '$p')" = "cpu=2 held=2" ] ||
		bad "cpu-overlap: lock status beside a hold of 2 does not end with cpu=2 held=2: $(printf '%s' "$_o" | tr '\n' '|')"
	: > "${E:?}/release"
	finish cpu-overlap "$HOLDER" 0
	finish cpu-overlap "$_b" 0
	[ "$fails" -eq 0 ]
}

# t_lock_queue_status: lock status lists the holder, then each live waiter
# in the order the grant serves them, with its needs (the grant's
# --status); once they are done, lock=free. The lock.log rows: one
# "granted" (label, needs, seconds waited) and one "freed" (label, seconds
# held) per hold, and no other row.
# bridge_tree <commit> <dir>: the scripts/ of <commit> as <dir>, whole or
# not at all. t_lock_bridge and its mutants only run these trees, so each is
# extracted once for them all (PERF8).
bridge_tree() {
	rm -rf "${2:?}.new"
	mkdir -p "${2:?}.new" || return 1
	git -C "$REAL/../.." archive "$1" scripts > "${2:?}.tar" || return 1
	tar -x -C "${2:?}.new" -f "${2:?}.tar" || return 1
	[ -f "${2:?}.new/scripts/bench/bench.sh" ] && mv "${2:?}.new" "$2"
}
# bridge_old <dir>: extracts into <dir> the scripts of the last tree that
# ran the mkdir lock: refs/remotes/origin/task258-lock3b1 when git has it,
# else the parent of the newest commit that took bench_lock_acquire out of
# scripts/bench/core/lock.sh (TASK258 slice 3b-2). False when git cannot
# give it (a shallow clone).
bridge_old() {
	[ ! -f "${1:?}/scripts/bench/bench.sh" ] || return 0
	_bo_g="git -C $REAL/../.."
	_bo_r=
	if $_bo_g rev-parse -q --verify 'refs/remotes/origin/task258-lock3b1^{commit}' > /dev/null 2>&1; then
		_bo_r=refs/remotes/origin/task258-lock3b1
	else
		_bo_c=$($_bo_g log -1 --format=%H -S'bench_lock_acquire() {' -- scripts/bench/core/lock.sh 2> /dev/null) || _bo_c=
		[ -n "$_bo_c" ] || return 1
		$_bo_g show "$_bo_c^:scripts/bench/core/lock.sh" 2> /dev/null | grep -q '^bench_lock_acquire() {' || return 1
		_bo_r=$_bo_c^
	fi
	bridge_tree "$_bo_r" "$1"
}

# bridge_pre <dir>: extracts into <dir> the scripts of the last tree before
# TASK258 slice 3b-1 (the 3870daf-era lock.sh, which keeps its records,
# untold.* and bench-sv.*, in <state>/lock): the parent of the commit that
# brought BENCH_LOCK_HELD= into scripts/bench/core/lock.sh, checked to read
# its supervisor's events files there (bench_lock_group_live). False when
# git cannot give it (FIX324).
bridge_pre() {
	[ ! -f "${1:?}/scripts/bench/bench.sh" ] || return 0
	_bp_g="git -C $REAL/../.."
	_bp_c=$($_bp_g log --reverse --format=%H -S'BENCH_LOCK_HELD=' -- scripts/bench/core/lock.sh 2> /dev/null | sed -n 1p) || _bp_c=
	[ -n "$_bp_c" ] || return 1
	$_bp_g show "$_bp_c^:scripts/bench/core/lock.sh" 2> /dev/null | grep -q '^bench_lock_group_live() {' || return 1
	bridge_tree "$_bp_c^" "$1"
}

# t_lock_bridge (TASK258 slice 3b-2 review, security I1): the older tree's
# mkdir lock (bridge_old) and the grant exclude each other on one
# BENCH_STATE while the bridge lasts. The older tree holds: a lock run of
# this tree waits without asking the grant (lock status shows no grant
# held meanwhile), says it waits for the older tree's holder, and exits
# 75 without running; once that is free, a lock run of this tree runs.
# This tree holds (a display grant): the older tree's lock run waits,
# names the holder, and gives up (75) without running; once freed,
# <state>/lock is gone and the older tree's lock run runs. Its mutants:
# bridge-no-prewait (lock run asks the grant at once: the grant is held
# while the older tree holds) and bridge-no-holder (the lock shell writes
# no old-format holder: the older tree runs beside it).
# Review round 2: nested under the older tree's hold, one level of this
# tree and the nests old -> new -> new and old -> new -> old each run at
# once with status 0, no granted row, and the outer BENCH_LOCK_TOKEN at
# every level (bridge-token-replaced: the call goes to the grant, which
# replaces the token, so the innermost waits for its own ancestor;
# bridge-no-oldown: the caller's own older holder is not told apart, so
# even one level waits); an older holder whose pid= and child= are gone is
# reclaimed by the next lock run, with its lock.log row, and <state>/lock
# is gone (bridge-no-reclaim); with a grant of the test's own holding the
# set and the older tree holding for 2 s from the bound run's own
# bridge.log row (FIX347), the grant of that run waits at least 2 s less
# than its BENCH_LOCK_WAIT (bridge-wait-twice: the grant gets the whole
# wait again).
# Review round 3: under the older tree's hold, a drift of this tree ends
# at once with the adapter's status (covers-no-old-hold: need_lock's lock
# run passes through to need_lock again, for ever), and a record under
# old -> new leaves held/<the outer t- token>/untold.<id>
# (record-no-old-hold: it is refused); a lock shell's take that cannot
# write its holder file dies 70 and removes the directory it made
# (bridge-made-unmarked: the directory stays); a dead older holder whose
# token is the caller's BENCH_LOCK_TOKEN is reclaimed and the command runs
# under a grant token (bridge-token-before-live: it passes through with
# the dead token, and the directory stays).
# Where git gives no older tree (a shallow clone) it skips, and fails under
# CHECK_BENCH_REQUIRE=1 (tests/check-require-guards.sh forces it with a git
# that refuses archive).
# bridge_grant: holds the grant of BENCH_STATE (label gq) as a grant run
# directly does, with no old-format holder, until it is TERMed.
bridge_grant() {
	BENCH_ROOT=$R
	. "$R/core/common.sh"
	. "$R/core/lock.sh"
	bench_lock_init
	bench_grant
	exec "$BENCH_GRANT" --dir "$BENCH_LOCK_GRANT" --cpu 1 --label gq -- sleep 600
}
# gone_pid: _dp, the pid of a process that has ended.
gone_pid() {
	sh -c 'exit 0' &
	_dp=$!
	wait "$_dp" || :
}
t_lock_bridge() {
	fresh bridge
	if ! bridge_old "${tmp:?}/bridge-old" 2> "${E:?}/err"; then
		[ "${CHECK_BENCH_REQUIRE:-0}" != 1 ] || { bad "t_lock_bridge: CHECK_BENCH_REQUIRE=1 and git gives no tree with the mkdir lock: $(cat "${E:?}/err")"; return 1; }
		echo "$me: git gives no tree with the mkdir lock here (a shallow clone?), so the bridge test is skipped"
		return 0
	fi
	_o=${tmp:?}/bridge-old/scripts/bench/bench.sh
	parts bridge hold nest drift record made dead deadmine bound records
}
bridge_hold() {
	# the older tree holds
	start sh "$_o" lock run oldh -- sh -c 'echo $$ > "$1"; exec sleep 600' x "${E:?}/oldh.pid"
	_h=$BG
	wait_file 30 "${E:?}/oldh.pid" || bad "bridge: the older tree's lock run never ran its command"
	rm -f "${E:?}/ran"
	start env BENCH_LOCK_WAIT=3 sh "$R/bench.sh" lock run newq -- touch "${E:?}/ran" > "${E:?}/newq.out" 2>&1
	_w=$BG
	wait_said 30 "${E:?}/newq.out" "$_w" || : # judged below, by its status and its line
	_s=$(B lock status 2>&1)
	# FIX324: the older tree's holder is shown, and no grant is held
	case $_s in
	"bridge=held label=oldh "*) ;;
	*) bad "bridge: lock status does not show the older tree's holder: $(printf '%s' "$_s" | tr '\n' '|')" ;;
	esac
	! printf '%s\n' "$_s" | grep -q '^lock=' || bad "bridge: a lock run asked the grant while the older tree held the lock: $(printf '%s' "$_s" | tr '\n' '|')"
	_st=0
	if ended 30 "$_w" "bridge: the waiter behind the older tree did not end"; then collect "$_w" || _st=$?; fi
	# the grant writes seq for each run that asks it
	[ ! -e "${E:?}/state/grant/seq" ] || bad "bridge: a lock run asked the grant while the older tree held the lock (status $_st)"
	[ "$_st" -eq 75 ] && [ ! -e "${E:?}/ran" ] || bad "bridge: a lock run while the older tree held the lock exited $_st, not 75 without running: $(tr '\n' '|' < "${E:?}/newq.out")"
	grep -q '^bench: waiting for the lock (needs cpu) held by oldh .* older tree' "${E:?}/newq.out" || bad "bridge: the waiter did not say it waits for the older tree's holder: $(tr '\n' '|' < "${E:?}/newq.out")"
	kill -TERM "$_h" 2> /dev/null || :
	finish bridge "$_h" 143
	B lock run newafter -- touch "${E:?}/ran" > /dev/null 2>&1 || :
	[ -e "${E:?}/ran" ] || bad "bridge: a lock run after the older tree freed the lock did not run"
	# this tree holds, a display grant
	start sh "$R/bench.sh" lock run --needs display newh -- sh -c 'echo $$ > "$1"; exec sleep 600' x "${E:?}/newh.pid"
	_h=$BG
	wait_file 30 "${E:?}/newh.pid" || bad "bridge: this tree's lock run never ran its command"
	rm -f "${E:?}/ran"
	_st=0
	env BENCH_LOCK_WAIT=2 BENCH_LOCK_POLL=0.2 sh "$_o" lock run oldq -- touch "${E:?}/ran" > "${E:?}/oldq.out" 2>&1 || _st=$?
	[ "$_st" -eq 75 ] && [ ! -e "${E:?}/ran" ] || bad "bridge: the older tree's lock run while this tree held the lock exited $_st, not 75 without running: $(tr '\n' '|' < "${E:?}/oldq.out")"
	grep -q 'held by newh ' "${E:?}/oldq.out" || bad "bridge: the older tree's waiter did not name this tree's holder: $(tr '\n' '|' < "${E:?}/oldq.out")"
	kill -TERM "$_h" 2> /dev/null || :
	finish bridge "$_h" 143
	[ ! -e "${E:?}/state/lock" ] || bad "bridge: the release left <state>/lock"
	_st=0
	env BENCH_LOCK_WAIT=5 BENCH_LOCK_POLL=0.2 sh "$_o" lock run oldafter -- touch "${E:?}/ran" > /dev/null 2>&1 || _st=$?
	[ "$_st" -eq 0 ] && [ -e "${E:?}/ran" ] || bad "bridge: the older tree's lock run after this tree freed the lock did not run (status $_st)"
}
bridge_nest() {
	# nested under the older tree's hold (review round 2): lvl.sh records
	# BENCH_LOCK_TOKEN, then runs the next level under the next bench.sh
	printf '%s\n' 'o=$1' 'shift' 'printf "%s\n" "${BENCH_LOCK_TOKEN:-none}" >> "$o"' '[ "$#" -gt 0 ] || exit 0' 'b=$1' 'shift' 'exec sh "$b" lock run lvl -- sh "$0" "$o" "$@"' > "${E:?}/lvl.sh"
	for _c in new new,new new,old; do
		set --
		for _t in $(printf '%s' "$_c" | tr , ' '); do
			if [ "$_t" = new ]; then set -- "$@" "$R/bench.sh"; else set -- "$@" "$_o"; fi
		done
		rm -f "${E:?}/tok"
		start env BENCH_LOCK_WAIT=8 BENCH_LOCK_POLL=0.2 sh "$_o" lock run oldn -- sh "${E:?}/lvl.sh" "${E:?}/tok" "$@" > "${E:?}/nest.out" 2>&1
		_w=$BG
		_st=0
		if ended 40 "$_w" "bridge: old -> $_c did not end"; then collect "$_w" || _st=$?; fi
		# (a level that waits for its own ancestor gives up, 75)
		[ "$_st" -eq 0 ] || bad "bridge: old -> $_c exited $_st, not 0: $(tr '\n' '|' < "${E:?}/nest.out")"
		[ "$(($(wc -l < "${E:?}/tok")))" -eq $(($# + 1)) ] && [ "$(($(sort -u "${E:?}/tok" | wc -l)))" -eq 1 ] && [ "$(sed -n 1p "${E:?}/tok")" != none ] ||
			bad "bridge: old -> $_c: BENCH_LOCK_TOKEN is not the outer token at every level: $(tr '\n' ' ' < "${E:?}/tok")"
		! grep -q 'granted label=lvl ' "${E:?}/state/lock.log" 2> /dev/null || bad "bridge: old -> $_c: a call under the older tree's hold took a grant"
	done
	[ ! -e "${E:?}/state/lock" ] || bad "bridge: the nests left <state>/lock"
}
bridge_drift() {
	# review round 3, correctness B1: a drift of this tree under the older
	# tree's hold passes need_lock (the older hold covers timing) and ends
	# at once with the adapter's status, here 2 for an adapter that is not
	# there
	printf '%s\n' adapter=nosuchadapter runs=1 metric=ms abs_tol=1 rel_tol=0.1 > "${E:?}/x.case"
	start env BENCH_LOCK_WAIT=8 BENCH_LOCK_POLL=0.2 sh "$_o" lock run oldd -- sh -c 'cd "$1" && exec sh "$2" drift "$3" "$4"' x "${repo:?}" "$R/bench.sh" "${E:?}/x.case" "$cA" > "${E:?}/drift.out" 2>&1
	_w=$BG
	_st=0
	# no text to ended: a drift that goes round is reaped (the older lock
	# run's TERM stops its group) before the case fails, so no looping
	# process outlives the case into the next one's state
	_dn=0
	wait_gone 30 "$_w" || _dn=$?
	if [ "$_dn" -eq 0 ] || ended 0 "$_w"; then collect "$_w" || _st=$?; fi
	[ "$_dn" -eq 0 ] || bad "bridge: a drift under the older tree's hold did not end within 30 s (need_lock goes round through lock run); reaped, status $_st"
	[ "$_st" -eq 2 ] && grep -q '^bench: no adapter nosuchadapter' "${E:?}/drift.out" ||
		bad "bridge: a drift under the older tree's hold exited $_st, not 2 from the adapter: $(tr '\n' '|' < "${E:?}/drift.out" | cut -c1-600)"
	! grep -q 'granted label=bench.x ' "${E:?}/state/lock.log" 2> /dev/null || bad "bridge: a drift under the older tree's hold took a grant"
}
bridge_record() {
	# review round 3, correctness I1: a record under old -> new goes to
	# <state>/held/<the outer t- token>/untold.<id>, which the older lock
	# shell's release waits on
	printf '%s\n' 'BENCH_ROOT=$1' '. "$1/core/common.sh"' '. "$1/core/lock.sh"' 'bench_lock_record "$$" group' 'case $BENCH_LOCK_TOKEN in t-*) ;; *) echo "not the outer token: $BENCH_LOCK_TOKEN" > "$2"; exit 0 ;; esac' 'if [ -f "$BENCH_STATE/held/$BENCH_LOCK_TOKEN/untold.$$" ]; then echo recorded > "$2"; else echo "no held/$BENCH_LOCK_TOKEN/untold.$$" > "$2"; fi' > "${E:?}/rec.sh"
	rm -f "${E:?}/rec.res"
	start env BENCH_LOCK_WAIT=8 BENCH_LOCK_POLL=0.2 sh "$_o" lock run oldr -- sh "$R/bench.sh" lock run mid -- sh "${E:?}/rec.sh" "$R" "${E:?}/rec.res" > "${E:?}/rec.out" 2>&1
	_w=$BG
	_st=0
	if ended 30 "$_w" "bridge: a record under old -> new did not end"; then collect "$_w" || _st=$?; fi
	[ "$_st" -eq 0 ] && [ "$(cat "${E:?}/rec.res" 2> /dev/null)" = recorded ] ||
		bad "bridge: a record under old -> new (status $_st) left no record under the outer token: $(cat "${E:?}/rec.res" 2> /dev/null) $(tr '\n' '|' < "${E:?}/rec.out" | cut -c1-600)"
	[ ! -e "${E:?}/state/lock" ] || bad "bridge: the record case left <state>/lock"
}
bridge_made() {
	# review round 3, correctness I2: the lock shell's take dies 70 when
	# it cannot write the holder file (mktemp fails here), and the
	# directory it made goes with it
	_st=0
	(
		BENCH_ROOT=$R
		. "$R/core/common.sh"
		. "$R/core/lock.sh"
		bench_lock_init
		mktemp() { return 1; }
		bench_lock_old_take $(($(date +%s) + 5))
	) > "${E:?}/made.out" 2>&1 || _st=$?
	[ "$_st" -eq 70 ] || bad "bridge: a take that cannot write its holder file exited $_st, not 70: $(tr '\n' '|' < "${E:?}/made.out")"
	[ ! -e "${E:?}/state/lock" ] || bad "bridge: a take that died 70 left the <state>/lock it made: $(ls -a "${E:?}/state/lock" | tr '\n' ' ')"
}
bridge_dead() {
	# a dead older holder: pid= and child= gone
	mkdir -p "${E:?}/state/lock"
	gone_pid
	printf 'label=deadold\npid=%s\nchild=%s\nstart=x\ntoken=t-1-2-3\n' "$_dp" "$_dp" > "${E:?}/state/lock/holder"
	rm -f "${E:?}/ran"
	start env BENCH_LOCK_WAIT=20 sh "$R/bench.sh" lock run reclaimer -- touch "${E:?}/ran" > "${E:?}/reclaim.out" 2>&1
	_w=$BG
	_st=0
	if ended 30 "$_w" "bridge: the lock run behind a dead older holder did not end"; then collect "$_w" || _st=$?; fi
	[ "$_st" -eq 0 ] && [ -e "${E:?}/ran" ] || bad "bridge: the lock run behind a dead older holder exited $_st, not 0 having run: $(tr '\n' '|' < "${E:?}/reclaim.out")"
	grep -q 'reclaimed a stale lock: label=deadold ' "${E:?}/state/lock.log" 2> /dev/null || bad "bridge: no reclaimed row in lock.log for the dead older holder"
	[ ! -e "${E:?}/state/lock" ] || bad "bridge: the dead older holder's <state>/lock is still there"
}
bridge_deadmine() {
	# review round 3, security I1: the same with the caller's
	# BENCH_LOCK_TOKEN the dead holder's token: liveness comes before the
	# token, so it is reclaimed and a grant is taken, never passed through
	mkdir -p "${E:?}/state/lock"
	gone_pid
	printf 'label=deadmine\npid=%s\nchild=%s\nstart=x\ntoken=t-1-2-3\n' "$_dp" "$_dp" > "${E:?}/state/lock/holder"
	rm -f "${E:?}/dtok"
	start env BENCH_LOCK_WAIT=20 BENCH_LOCK_TOKEN=t-1-2-3 sh "$R/bench.sh" lock run reclaimmine -- sh -c 'printf "%s\n" "$BENCH_LOCK_TOKEN" > "$1"' x "${E:?}/dtok" > "${E:?}/reclaim2.out" 2>&1
	_w=$BG
	_st=0
	if ended 30 "$_w" "bridge: the lock run behind a dead older holder of its own token did not end"; then collect "$_w" || _st=$?; fi
	[ "$_st" -eq 0 ] && grep -Eq '^[0-9a-f]{16}$' "${E:?}/dtok" 2> /dev/null ||
		bad "bridge: the lock run behind a dead older holder of its own token exited $_st and ran with token $(cat "${E:?}/dtok" 2> /dev/null), not 0 under a grant token: $(tr '\n' '|' < "${E:?}/reclaim2.out")"
	grep -q 'reclaimed a stale lock: label=deadmine ' "${E:?}/state/lock.log" 2> /dev/null || bad "bridge: no reclaimed row in lock.log for the dead older holder of the caller's token"
	[ ! -e "${E:?}/state/lock" ] || bad "bridge: the dead older holder of the caller's token left <state>/lock"
}
bridge_bound() {
	# one bound: a grant of the test's own holds the set and the older tree
	# holds <state>/lock, until 2 s after the bound run has met it (its row
	# in <state>/bridge.log). So the run has spent at least 2 s of its wait
	# before it asks the grant, on any host, and the --wait that its grant
	# runs with must be that much shorter (FIX501). Its end at the bound is
	# t_lock_giveup's.
	start bridge_grant
	_g=$BG
	# a grant with no lock shell takes no <state>/lock: lock=waiting (FIX324)
	wait_line 30 '^lock=waiting label=gq ' "$_g" || bad "bridge: the test's own grant never held the set"
	start sh "$_o" lock run oldshort -- sh -c 'echo $$ > "$1"; n=0; while [ ! -s "$2" ] && [ "$n" -lt 600 ]; do sleep 0.1; n=$((n + 1)); done; exec sleep 2' x "${E:?}/olds.pid" "${E:?}/state/bridge.log"
	_h=$BG
	wait_file 30 "${E:?}/olds.pid" || bad "bridge: the older tree's short hold never ran its command"
	start env BENCH_LOCK_WAIT=600 sh "$R/bench.sh" lock run bound -- touch "${E:?}/ran" > "${E:?}/bound.out" 2>&1
	_w=$BG
	wait_said 60 "${E:?}/bound.out" "$_w" 'waiting for the lock .needs cpu. held by gq ' || bad "bridge: the bound run did not say that it waits for the grant: $(tr '\n' '|' < "${E:?}/bound.out")"
	grep -q 'older tree' "${E:?}/bound.out" || bad "bridge: the bound case did not wait for the older holder first: $(tr '\n' '|' < "${E:?}/bound.out")"
	_d=$(ps -ww -o args= -p "$_w" 2> /dev/null | sed -n 's/.* --wait \([0-9]*\) .*/\1/p') || _d=
	[ -n "$_d" ] && [ "$_d" -le 598 ] || bad "bridge: the bound run has BENCH_LOCK_WAIT=600 and spent at least 2 s on the older tree, and its grant still waits ${_d:-an unknown number of} s, not 598 at most"
	kill -TERM "$_w" 2> /dev/null || :
	finish bridge "$_w" 143
	[ ! -e "${E:?}/ran" ] || bad "bridge: the bound run ran its command"
	finish bridge "$_h" 0
	kill -TERM "$_g" 2> /dev/null || :
	if ended 30 "$_g" "bridge: the test's own grant did not end"; then collect "$_g" || :; fi
}
bridge_records() {
	gone_pid
	# FIX324: a tree older than 3b-1 (bridge_pre) keeps its records in
	# <state>/lock and holds the lock while they live, its lock shell and
	# supervisor gone or not. Under its hold, its own bench_lock_record
	# records a live group (this test's own process group), then its lock
	# shell is KILLed (its supervisor sees it go and ends): lock status
	# shows its holder with the records, this tree's lock run waits for it
	# and exits 75 without running, nothing in <state>/lock is deleted and
	# no reclaimed row is written; that tree's own lock run waits too.
	# Review round 1: the status line names the recorded commands that may
	# still run (untold=, from an untold.* record or a supervisor's
	# bench-sv.* events file) and shows no rm -rf beside one; with none
	# left, untold=none and the rm -rf. Review round 2 (correctness N1): a
	# hand record there is named by hand= and its own removal line too.
	# Mutants: bridge-records-ignored (the dead holder's records do not keep
	# it busy: no waiting line, the grant is asked),
	# bridge-records-reclaimed (that and the reclaim's own records test
	# dropped: the holder file is deleted) and bridge-rm-beside-live (the
	# rm -rf shown beside this test's live recorded group).
	if bridge_pre "${tmp:?}/bridge-pre" 2> "${E:?}/pre.err"; then
		_p=${tmp:?}/bridge-pre/scripts/bench/bench.sh
		_pg=$(own_pgid)
		printf '%s\n' 'BENCH_ROOT=$1' '. "$1/core/common.sh"' '. "$1/core/lock.sh"' 'bench_lock_record "$2" group' 'echo $$ > "$3"' 'exec sleep 600' > "${E:?}/prerec.sh"
		rm -f "${E:?}/preh.pid"
		start sh "$_p" lock run preh -- sh "${E:?}/prerec.sh" "${tmp:?}/bridge-pre/scripts/bench" "$_pg" "${E:?}/preh.pid"
		_h=$BG
		wait_file 30 "${E:?}/preh.pid" || bad "bridge-pre: the older tree's lock run never ran its command"
		[ ! -s "${E:?}/preh.pid" ] || record "$(cat "${E:?}/preh.pid")"
		[ -f "${E:?}/state/lock/untold.$_pg" ] || bad "bridge-pre: the older tree wrote no record untold.$_pg in <state>/lock: $(ls "${E:?}/state/lock" | tr '\n' ' ')"
		_hc=$(sed -n 's/^child=//p' "${E:?}/state/lock/holder" 2> /dev/null)
		kill -KILL "$_h" 2> /dev/null || :
		collect "$_h" || :
		case $_hc in
		'' | *[!0-9]*) bad "bridge-pre: the older tree's holder names no child=: $_hc" ;;
		*) wait_gone 30 "$_hc" || bad "bridge-pre: the older tree's supervisor (pid $_hc) outlived its KILLed lock shell" ;;
		esac
		# its records keep it: untold= names the recorded commands that may
		# still run (this test's own group among them), and no removal is
		# shown beside them (review round 1, security N1, correctness N2)
		_s=$(B lock status 2>&1) || :
		_s1=$(printf '%s\n' "$_s" | sed -n 1p)
		case $_s1 in
		"bridge=held label=preh "*" alive=no records="[1-9]*" untold="[1-9]*) ;;
		*) bad "bridge-pre: lock status does not show the older tree's dead holder kept by its records, with the recorded commands that may still run: $(printf '%s' "$_s" | tr '\n' '|')" ;;
		esac
		case ,$(printf '%s\n' "$_s1" | sed -n 's/.* untold=\([0-9,]*\).*/\1/p'), in
		*",$_pg,"*) ;;
		*) bad "bridge-pre: lock status does not name the live recorded group $_pg: $_s1" ;;
		esac
		case $_s in
		*"rm -rf"*) bad "bridge-pre: lock status shows the removal of <state>/lock while a recorded command may still run: $(printf '%s' "$_s" | tr '\n' '|')" ;;
		esac
		rm -f "${E:?}/ran"
		_st=0
		env BENCH_LOCK_WAIT=3 sh "$R/bench.sh" lock run prenew -- touch "${E:?}/ran" > "${E:?}/prenew.out" 2>&1 || _st=$?
		[ "$_st" -eq 75 ] && [ ! -e "${E:?}/ran" ] || bad "bridge-pre: a lock run behind the older tree's records exited $_st, not 75 without running: $(tr '\n' '|' < "${E:?}/prenew.out")"
		grep -q "^bench: waiting for the lock (needs cpu) held by a pre-3b-1 tree's records (recorded commands that may still run, untold=[0-9,]*), left by the dead holder preh (pid .* older tree" "${E:?}/prenew.out" || bad "bridge-pre: the lock run did not wait for the older tree's records, naming its holder dead (FIX336): $(tr '\n' '|' < "${E:?}/prenew.out")"
		[ -f "${E:?}/state/lock/untold.$_pg" ] && [ -f "${E:?}/state/lock/holder" ] || bad "bridge-pre: the older tree's holder or record was deleted: $(ls "${E:?}/state/lock" 2> /dev/null | tr '\n' ' ')"
		! grep -q 'reclaimed a stale lock: label=preh ' "${E:?}/state/lock.log" 2> /dev/null || bad "bridge-pre: the older tree's holder was reclaimed while its record lives"
		_st=0
		env BENCH_LOCK_WAIT=2 BENCH_LOCK_POLL=0.2 sh "$_p" lock run preq -- touch "${E:?}/ran" > "${E:?}/preq.out" 2>&1 || _st=$?
		[ "$_st" -eq 75 ] && [ ! -e "${E:?}/ran" ] || bad "bridge-pre: the older tree's own lock run did not keep the lock for its record (status $_st): $(tr '\n' '|' < "${E:?}/preq.out")"
		_c=$(cat "${E:?}/preh.pid" 2> /dev/null) || _c=
		case $_c in
		'' | 0* | *[!0-9]*) ;;
		*)
			kill -TERM "$_c" 2> /dev/null || :
			wait_gone 30 "$_c" || bad "bridge-pre: the older tree's command (pid $_c) outlived its TERM"
			;;
		esac
		# the record of this test's group swapped for one of a group that
		# has gone, and a supervisor's events file there that names this
		# test's group instead: untold= names it from that file
		rm -f "${E:?}/state/lock/untold.$_pg"
		printf 'pid=%s\nstart=-\nwritten=-\ntoken=t-0-0-0\ngroup=%s\n' "$_dp" "$_dp" > "${E:?}/state/lock/untold.$_dp"
		printf 'spawned pid=%s pgid=%s\n' "$_pg" "$_pg" > "${E:?}/state/lock/bench-sv.0.forged"
		_s=$(B lock status 2>&1) || :
		case $(printf '%s\n' "$_s" | sed -n 1p) in
		"bridge=held label=preh "*" alive=no records="[1-9]*" untold=$_pg") ;;
		*) bad "bridge-pre: lock status does not name the live group a supervisor's events file in <state>/lock names: $(printf '%s' "$_s" | tr '\n' '|')" ;;
		esac
		# and a hand record beside it (review round 2, correctness N1):
		# untold= and hand= name it, the next line gives its removal, as a
		# lock=held row's do, and no rm -rf is shown
		printf 'pid=999999\nstart=-\nwritten=-\ntoken=t-0-0-0\nhand=999999\n' > "${E:?}/state/lock/untold.999999"
		_s=$(B lock status 2>&1) || :
		case $(printf '%s\n' "$_s" | sed -n 1p) in
		"bridge=held label=preh "*" alive=no records="[1-9]*" untold=999999,$_pg hand=999999") ;;
		*) bad "bridge-pre: lock status does not name a hand record in <state>/lock as one (hand=): $(printf '%s' "$_s" | tr '\n' '|')" ;;
		esac
		[ "$(printf '%s\n' "$_s" | sed -n 2p)" = "hand=999999 rm -f '${E:?}/state/lock/untold.999999'" ] ||
			bad "bridge-pre: lock status does not give the removal of the hand record in <state>/lock: $(printf '%s' "$_s" | tr '\n' '|')"
		case $_s in
		*"rm -rf"*) bad "bridge-pre: lock status shows the removal of <state>/lock beside a hand record: $(printf '%s' "$_s" | tr '\n' '|')" ;;
		esac
		rm -f "${E:?}/state/lock/untold.999999"
		# with no recorded command left (that command gone too), the dead
		# holder and its record, proven gone, hold nothing (FIX336): lock
		# status shows the lock free, the next lock run reclaiming it; a
		# record beside it that names no command keeps it: untold=none and
		# the removal
		rm -f "${E:?}/state/lock/bench-sv.0.forged"
		_s=$(B lock status 2>&1) || :
		[ "$(printf '%s\n' "$_s" | sed -n 1p)" = lock=free ] || bad "bridge-pre: a dead holder whose record is proven gone is not shown free: $(printf '%s' "$_s" | tr '\n' '|')"
		: > "${E:?}/state/lock/untold.tmp.Ab12Cd"
		_s=$(B lock status 2>&1) || :
		case $(printf '%s\n' "$_s" | sed -n 1p) in
		"bridge=held label=preh "*" alive=no records="[1-9]*" untold=none rm -rf '${E:?}/state/lock'") ;;
		*) bad "bridge-pre: with no recorded command left, lock status does not show untold=none and the removal: $(printf '%s' "$_s" | tr '\n' '|')" ;;
		esac
		rm -rf "${E:?}/state/lock"
	else
		[ "${CHECK_BENCH_REQUIRE:-0}" != 1 ] || { bad "bridge-pre: CHECK_BENCH_REQUIRE=1 and git gives no tree older than 3b-1: $(cat "${E:?}/pre.err")"; return 1; }
		echo "$me: git gives no tree older than 3b-1 here, so the bridge's pre-3b-1 case is skipped"
	fi
}

# t_lock_bridge_zero (TASK258 slice 3b-2 review round 1, security I1): a
# child= with a leading zero names no process group. kill -0 -- -00 is the
# caller's own group and kill -0 -- -01 is kill(-1, 0), every process, so
# an older holder file holding either would count as live for ever: every
# lock run would wait for it and exit 75, and nothing would reclaim it.
# A holder whose pid= is dead and whose child= is 00, 01 or 007 is dead to
# bench_lock_old_live, and no kill names a group or sends a signal: kill
# is a function there that logs its arguments, then runs the shell's own
# (signal 0 only). It needs no older tree. Its mutant,
# bridge-zero-accepted (the guard's 0* arm dropped), fails it: 00 and 01
# answer kill -0, and every one of the three names a group.
t_lock_bridge_zero() {
	fresh bridgezero
	sh -c 'exit 0' &
	_dp=$!
	wait "$_dp" || :
	for _zv in 00 01 007; do
		: > "${E:?}/kills.$_zv"
		_zo=$(sh -c '. "$1/core/common.sh"; . "$1/core/lock.sh"
K=$2
kill() { printf "%s\n" "$*" >> "$K"; command kill "$@"; }
v=dead
if bench_lock_old_live "$(printf "label=zero\npid=%s\nchild=%s\nstart=x\ntoken=t-1-2-3\n" "$3" "$4")"; then v=live; fi
printf "%s\n" "$v"' sh "$R" "${E:?}/kills.$_zv" "$_dp" "$_zv" 2>&1) || _zo="failed: $_zo"
		_zg=$(awk '/-- -/ { g++ } $1 != "-0" { s++ } END { printf "groups=%d signals=%d", g, s }' "${E:?}/kills.$_zv")
		[ "$_zo" = dead ] && [ "$_zg" = "groups=0 signals=0" ] ||
			bad "bridge-zero: a dead older holder with child=$_zv is $_zo to bench_lock_old_live, not dead with no kill naming a group ($_zg: $(tr '\n' '|' < "${E:?}/kills.$_zv"))"
	done
	[ "$fails" -eq 0 ]
}

# wait_line <seconds> <ERE> [<pid>]: a line of lock status matches <ERE>.
# With <pid>, the lock run the line is of (last_look).
wait_line() {
	_n=0 _wd=
	until B lock status 2> /dev/null | grep -Eq "$2"; do
		[ -z "$_wd" ] && [ "$_n" -lt $(($1 * 10)) ] || return 1
		last_look "${3:-}"
		sleep 0.1
		_n=$((_n + 1))
	done
}

# The processes of t_lock_bridge_status (FIX324, review): the case lists on
# BS_LIST, with record, each process it starts (its two lock runs) and the
# ones that take or wait for <state>/lock or run for long (their lock
# shells, read from lock status, and the display hold's command), each on
# the cleanup list too. bridge_status_end is its teardown on every way out:
# the case's own end, and the EXIT trap of the subshell the case runs in
# (the run loop and mutant() both run a case in a subshell of its own, so
# the check's own cleanup trap is untouched; under MUTANT=1 bad exits that
# subshell at once, with the lock runs still live).
# bridge_status_shell <label>: lists the lock shell of the grant hold
# <label>, the child= of its lock status line, when lock status shows one.
bridge_status_shell() {
	_bc=$(B lock status 2> /dev/null | sed -n "s/^lock=[a-z]* label=$1 pid=[0-9]* child=\([1-9][0-9]*\) .*/\1/p" | sed -n 1p) || _bc=
	[ -n "$_bc" ] || return 0
	record "$_bc"
	record "$_bc" "${BS_LIST:?}"
}
# bridge_status_end [end]: sees each process on BS_LIST gone, in the order
# listed (a lock run before its lock shell: a TERM to the grant goes on to
# its lock shell, and the grant ends only once it has reaped it), by its
# recorded pid and identity alone (pid_same, then ended, and reap under
# it), never by a name. A pid that no longer runs with its recorded
# identity has gone, unless the check cannot tell (pid_running's 2, which
# ended then reports; FIX177). With end (the case's own end, its lock runs
# waited for), each has 30 s to be seen gone; one still running then fails
# the case, and is reaped. Without (the EXIT trap), one still running is
# reaped at once (TERM, KILL 30 s later), and one that reap cannot end
# fails the case. bad does not exit here (MUTANT is cleared), so every
# listed process is seen to: the case has failed already, or fails by its
# count.
bridge_status_end() {
	trap - EXIT
	MUTANT=
	[ -s "${BS_LIST:-}" ] || return 0
	while read -r _bp _bi <&3; do
		if ! pid_same "$_bp" "$_bi"; then
			_br=0
			pid_running "$_bp" || _br=$?
			[ "$_br" -eq 2 ] || continue
		fi
		if [ "${1:-}" = end ]; then
			ended 30 "$_bp" "bridge-status: pid $_bp, which the case started, still runs 30 s after its end" || :
		else
			ended 0 "$_bp" || :
		fi
	done 3< "${BS_LIST:?}"
}

# t_lock_bridge_status (FIX324): lock status sees the bridge, one state at
# a time, with no older tree (a forged older-format holder, whose pid= and
# child= are this test's shell, stands for one), so it runs everywhere:
#   - an older tree's live holder in <state>/lock: a "bridge=held" line
#     names it, and no lock=free, while a lock run waits for it and exits
#     75 without running (status-no-bridge: lock=free and no bridge line);
#   - this tree holds a display grant, and with it <state>/lock: its
#     lock=held line (status-held-as-waiting: lock=waiting);
#   - a cpu lock run granted beside it waits in bench_lock_old_take for
#     that holder: lock=waiting (status-waiting-as-held: lock=held, as if
#     its command ran), and its give-up line (75, nothing run) names a lock
#     shell of this tree, never an older tree (giveup-says-older);
#   - the removal trigger: no bridge-older= line before any meeting; the
#     lock run that met the older holder logged one dated line in
#     <state>/bridge.log, with no host or account name (bridge-not-logged:
#     none), and lock status ends with bridge-older=<that date>
#     (status-no-trigger: no line); waiting for this tree's holder logs
#     nothing (bridge-logs-own: a second line).
# Each run has a state directory of its own, $tmp/bridgestatus.XXXXXX, so a
# process an earlier run left behind cannot reach it, and leaves no process
# behind (bridge_status_end above; FIX324, review).
t_lock_bridge_status() {
	_bd=$(mktemp -d "${tmp:?}/bridgestatus.XXXXXX") || {
		bad "bridge-status: cannot make the run's own directory"
		return 1
	}
	fresh "${_bd##*/}"
	BS_LIST=${E:?}/procs
	: > "${BS_LIST:?}"
	_ok=0
	trap '_rc=$?; bridge_status_end; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
	# the forged holder's pid= and child= are this test's own shell
	_sp=$$
	mkdir -p "${E:?}/state/lock"
	printf 'label=forged\npid=%s\nchild=%s\nstart=2026-01-01T00:00:00Z\ntoken=t-9-9-9\n' "$_sp" "$_sp" > "${E:?}/state/lock/holder"
	_s=$(B lock status 2>&1) || :
	case $_s in
	"bridge=held label=forged pid=$_sp child=$_sp since=2026-01-01T00:00:00Z alive=yes"*) ;;
	*) bad "bridge-status: an older tree's live holder in <state>/lock is not shown: $(printf '%s' "$_s" | tr '\n' '|')" ;;
	esac
	! printf '%s\n' "$_s" | grep -q '^lock=free$' || bad "bridge-status: lock=free while an older tree's holder is in <state>/lock"
	rm -f "${E:?}/ran"
	_st=0
	env BENCH_LOCK_WAIT=1 sh "$R/bench.sh" lock run q -- touch "${E:?}/ran" > "${E:?}/q.out" 2>&1 || _st=$?
	[ "$_st" -eq 75 ] && [ ! -e "${E:?}/ran" ] || bad "bridge-status: a lock run behind the older tree's holder exited $_st, not 75 without running: $(tr '\n' '|' < "${E:?}/q.out")"
	rm -rf "${E:?}/state/lock"
	# the trigger: no bridge-older= line before any meeting; that lock run
	# met the older holder once, so one dated line, with no host or
	# account name, and lock status shows its date
	case $_s in
	*bridge-older=*) bad "bridge-status: a bridge-older= line before any lock run met an older holder: $(printf '%s' "$_s" | tr '\n' '|')" ;;
	esac
	_bl=$(cat "${E:?}/state/bridge.log" 2> /dev/null) || _bl=
	[ "$(printf '%s\n' "$_bl" | grep -Ec "^[0-9]{4}-[0-9]{2}-[0-9]{2}T[0-9]{2}:[0-9]{2}:[0-9]{2}Z met an older tree's holder in <state>/lock\$")" -eq 1 ] && [ "$(printf '%s\n' "$_bl" | wc -l | tr -d ' ')" -eq 1 ] ||
		bad "bridge-status: a lock run that met an older holder did not log one dated line in <state>/bridge.log: $(printf '%s' "$_bl" | tr '\n' '|')"
	for _id in "$id_host" "$id_user"; do
		[ -z "$_id" ] || ! printf '%s\n' "$_bl" | grep -qF "$_id" || bad "bridge-status: <state>/bridge.log holds an identity value"
	done
	_s=$(B lock status 2>&1) || :
	[ "$_s" = "$(printf 'lock=free\nbridge-older=%s' "${_bl%% *}")" ] || bad "bridge-status: lock status does not end with the last meeting's date: $(printf '%s' "$_s" | tr '\n' '|')"
	# this tree's display hold, and a cpu lock run granted beside it
	start sh "$R/bench.sh" lock run --needs display newh -- sh -c 'echo $$ > "$1"; exec sleep 600' x "${E:?}/newh.pid"
	_h=$BG
	record "$_h" "${BS_LIST:?}"
	_wf=0
	wait_file 30 "${E:?}/newh.pid" || _wf=1
	bridge_status_shell newh
	_hc=$(cat "${E:?}/newh.pid" 2> /dev/null) || _hc=
	case $_hc in
	'' | 0* | *[!0-9]*) ;;
	*)
		record "$_hc"
		record "$_hc" "${BS_LIST:?}"
		;;
	esac
	[ "$_wf" -eq 0 ] || bad "bridge-status: this tree's display hold never ran its command"
	rm -f "${E:?}/ran"
	start env BENCH_LOCK_WAIT=600 sh "$R/bench.sh" lock run --needs cpu newc -- touch "${E:?}/ran" > "${E:?}/newc.out" 2>&1
	_w=$BG
	record "$_w" "${BS_LIST:?}"
	_wl=0
	wait_line 30 '^lock=waiting label=newc .* needs=cpu$' "$_w" || _wl=1
	bridge_status_shell newc
	[ "$_wl" -eq 0 ] || bad "bridge-status: a cpu lock run waiting for this tree's holder in <state>/lock is not shown waiting: $(B lock status 2>&1 | tr '\n' '|')"
	_s=$(B lock status 2>&1) || :
	printf '%s\n' "$_s" | grep -q '^lock=held label=newh .* needs=display$' || bad "bridge-status: this tree's hold of <state>/lock is not shown held: $(printf '%s' "$_s" | tr '\n' '|')"
	kill -TERM "$_w" 2> /dev/null || :
	finish bridge-status "$_w" 143
	# and its end at a bound
	_st=0
	env BENCH_LOCK_WAIT=1 sh "$R/bench.sh" lock run --needs cpu newc -- touch "${E:?}/ran" > "${E:?}/newc.out" 2>&1 || _st=$?
	[ "$_st" -eq 75 ] && [ ! -e "${E:?}/ran" ] || bad "bridge-status: the cpu lock run behind this tree's holder exited $_st, not 75 without running: $(tr '\n' '|' < "${E:?}/newc.out")"
	grep -q 'still held by newh .*a lock shell of this tree' "${E:?}/newc.out" && ! grep -q 'older tree' "${E:?}/newc.out" ||
		bad "bridge-status: the give-up line does not name this tree's lock shell: $(tr '\n' '|' < "${E:?}/newc.out")"
	# a holder of this tree is no older one: the trigger logged nothing more
	[ "$(wc -l < "${E:?}/state/bridge.log" | tr -d ' ')" -eq 1 ] || bad "bridge-status: waiting for this tree's holder logged an older one: $(tr '\n' '|' < "${E:?}/state/bridge.log")"
	kill -TERM "$_h" 2> /dev/null || :
	finish bridge-status "$_h" 143
	bridge_status_end end
	[ "$fails" -eq 0 ]
}

# t_lock_bridge_log (FIX324, review round 1): <state>/bridge.log, the
# bridge's removal trigger, with no older tree (a forged older-format
# holder, whose pid= and child= are this test's shell, stands for one):
#   - a lock run under that holder's hold (BENCH_LOCK_TOKEN is its token)
#     passes straight through, runs its command and logs the meeting, one
#     dated line (bridge-passthrough-unlogged: no line; correctness I1);
#   - a FIFO at <state>/bridge.log (security I1): lock status ends within
#     30 s with the holder's line and no bridge-older= line, and a lock
#     run behind the holder (BENCH_LOCK_WAIT=2) ends within 30 s with 75,
#     having run nothing and said once that it did not log; the FIFO is
#     left (bridge-log-read-any: lock status hangs in the read;
#     bridge-log-append-any: the lock run hangs in the append, past its
#     BENCH_LOCK_WAIT);
#   - a link at <state>/bridge.log to a file that holds a dated line: lock
#     status shows no bridge-older= line from it, and the lock run behind
#     the holder ends with 75, appends nothing to that file and says once
#     that it did not log; the link is left (the same two mutants: the
#     date shown, a line appended);
#   - a FIFO at <state>/lock/holder (review round 2, security I1): lock
#     status ends within 30 s with "bridge=held label=none pid=none
#     child=none since=none alive=unknown holder=not-regular" and no
#     lock=free, and a lock run (BENCH_LOCK_WAIT=2) waits for it and ends
#     within 30 s with 75, having run nothing; the FIFO is left; a link
#     there to a live holder's file is not read either, and is left
#     (bridge-holder-read-any: lock status hangs in the read).
# The probes of the FIFO are bounded by waiting, not by a signal (a lock
# status blocked in the read waits for its awk, and defers a signal's trap
# until awk ends): past its bound bridge_unfifo frees it, it is waited for
# (finish), and only then does the case fail. Each part has a state
# directory of its own (parts).
# bridge_unfifo <fifo>: frees every process an open of <fifo> blocks, a
# reader or a writer: moves it out of its name, opens it for reading and
# writing (which does not block) five times, a tenth of a second each,
# then removes it. t_lock_release_fifo uses it too, so it stays when the
# bridge goes.
bridge_unfifo() {
	_uf=${E:?}/fifo.gone
	mv -f "$1" "${_uf:?}" 2> /dev/null || return 0
	perl -MFcntl -e 'for (1 .. 5) { if (sysopen(my $f, $ARGV[0], O_RDWR | O_NONBLOCK)) { select(undef, undef, undef, 0.1); close $f } }' "$_uf" 2> /dev/null || true
	rm -f "${_uf:?}"
}
t_lock_bridge_log() {
	parts bridge_log passthrough fifo link holder
}
# bridge_log_old: the forged older holder of each part
bridge_log_old() {
	_sp=$$
	mkdir -p "${E:?}/state/lock"
	printf 'label=forged\npid=%s\nchild=%s\nstart=2026-01-01T00:00:00Z\ntoken=t-9-9-9\n' "$_sp" "$_sp" > "${E:?}/state/lock/holder"
}
bridge_log_passthrough() {
	bridge_log_old
	# under the older holder's hold: the lock run passes through, and has
	# met that holder
	rm -f "${E:?}/ran"
	start env BENCH_LOCK_TOKEN=t-9-9-9 sh "$R/bench.sh" lock run nested -- touch "${E:?}/ran" > "${E:?}/pt.out" 2>&1
	finish bridge-log "$BG" 0
	[ -e "${E:?}/ran" ] || bad "bridge-log: the lock run under the older holder's hold did not run its command: $(tr '\n' '|' < "${E:?}/pt.out")"
	_bl=$(cat "${E:?}/state/bridge.log" 2> /dev/null) || _bl=
	[ "$(printf '%s\n' "$_bl" | grep -Ec "^[0-9]{4}-[0-9]{2}-[0-9]{2}T[0-9]{2}:[0-9]{2}:[0-9]{2}Z met an older tree's holder in <state>/lock\$")" -eq 1 ] && [ "$(printf '%s\n' "$_bl" | wc -l | tr -d ' ')" -eq 1 ] ||
		bad "bridge-log: a lock run that passed through under an older tree's hold did not log one dated line in <state>/bridge.log: $(printf '%s' "$_bl" | tr '\n' '|')"
}
bridge_log_fifo() {
	bridge_log_old
	# a FIFO at <state>/bridge.log: lock status, then a lock run behind the
	# older holder, each on a FIFO of its own (an open of one blocked
	# reader and one blocked writer would pair them) and bounded by waiting
	mkfifo "${E:?}/state/bridge.log" || bad "bridge-log: cannot make a FIFO"
	_msg=
	start sh "$R/bench.sh" lock status > "${E:?}/fs.out" 2>&1
	_fs=$BG
	wait_gone 30 "$_fs" || _msg="lock status read a FIFO at <state>/bridge.log and hung"
	[ -p "${E:?}/state/bridge.log" ] || _msg="${_msg:+$_msg; }lock status did not leave the FIFO at <state>/bridge.log as it was"
	bridge_unfifo "${E:?}/state/bridge.log"
	finish bridge-log "$_fs" 0
	[ -z "$_msg" ] || bad "bridge-log: $_msg"
	case $(cat "${E:?}/fs.out") in
	"bridge=held label=forged "*) ;;
	*) bad "bridge-log: lock status with a FIFO at <state>/bridge.log did not show the older holder: $(tr '\n' '|' < "${E:?}/fs.out")" ;;
	esac
	! grep -q '^bridge-older=' "${E:?}/fs.out" || bad "bridge-log: lock status showed a bridge-older= line from a FIFO: $(tr '\n' '|' < "${E:?}/fs.out")"
	mkfifo "${E:?}/state/bridge.log" || bad "bridge-log: cannot make a FIFO"
	rm -f "${E:?}/ran"
	start env BENCH_LOCK_WAIT=2 sh "$R/bench.sh" lock run fq -- touch "${E:?}/ran" > "${E:?}/fq.out" 2>&1
	_fq=$BG
	wait_gone 30 "$_fq" || _msg="a lock run behind the older holder (BENCH_LOCK_WAIT=2) hung on a FIFO at <state>/bridge.log"
	[ -p "${E:?}/state/bridge.log" ] || _msg="${_msg:+$_msg; }the lock run did not leave the FIFO at <state>/bridge.log as it was"
	bridge_unfifo "${E:?}/state/bridge.log"
	finish bridge-log "$_fq" 75
	[ -z "$_msg" ] || bad "bridge-log: $_msg"
	[ ! -e "${E:?}/ran" ] || bad "bridge-log: the lock run behind the older holder ran its command"
	[ "$(grep -c '^bench: not logged: <state>/bridge.log is not a regular file' "${E:?}/fq.out")" -eq 1 ] ||
		bad "bridge-log: the lock run did not say once that a FIFO at <state>/bridge.log kept it from logging: $(tr '\n' '|' < "${E:?}/fq.out")"
}
bridge_log_link() {
	bridge_log_old
	# a link at <state>/bridge.log to a file that holds a dated line
	printf "2020-01-01T00:00:00Z met an older tree's holder in <state>/lock\n" > "${E:?}/elsewhere.log"
	ln -s "${E:?}/elsewhere.log" "${E:?}/state/bridge.log" || bad "bridge-log: cannot make a link"
	start sh "$R/bench.sh" lock status > "${E:?}/ls.out" 2>&1
	finish bridge-log "$BG" 0
	! grep -q '^bridge-older=' "${E:?}/ls.out" || bad "bridge-log: lock status read <state>/bridge.log through a link: $(tr '\n' '|' < "${E:?}/ls.out")"
	rm -f "${E:?}/ran"
	start env BENCH_LOCK_WAIT=2 sh "$R/bench.sh" lock run lq -- touch "${E:?}/ran" > "${E:?}/lq.out" 2>&1
	finish bridge-log "$BG" 75
	[ "$(wc -l < "${E:?}/elsewhere.log" | tr -d ' ')" -eq 1 ] || bad "bridge-log: a lock run appended to <state>/bridge.log through a link: $(tr '\n' '|' < "${E:?}/elsewhere.log")"
	[ -h "${E:?}/state/bridge.log" ] || bad "bridge-log: the link at <state>/bridge.log was not left as it was"
	[ ! -e "${E:?}/ran" ] || bad "bridge-log: the lock run behind the older holder ran its command"
	[ "$(grep -c '^bench: not logged: <state>/bridge.log is not a regular file' "${E:?}/lq.out")" -eq 1 ] ||
		bad "bridge-log: the lock run did not say once that a link at <state>/bridge.log kept it from logging: $(tr '\n' '|' < "${E:?}/lq.out")"
}
bridge_log_holder() {
	bridge_log_old
	# a FIFO at <state>/lock/holder (review round 2, security I1): lock
	# status, then a lock run, each on a FIFO of its own and bounded by
	# waiting, as for bridge.log; then a link there to a live holder's file
	rm -f "${E:?}/state/lock/holder"
	mkfifo "${E:?}/state/lock/holder" || bad "bridge-log: cannot make a FIFO"
	_msg=
	start sh "$R/bench.sh" lock status > "${E:?}/hs.out" 2>&1
	_hs=$BG
	wait_gone 30 "$_hs" || _msg="lock status read a FIFO at <state>/lock/holder and hung"
	[ -p "${E:?}/state/lock/holder" ] || _msg="${_msg:+$_msg; }lock status did not leave the FIFO at <state>/lock/holder as it was"
	bridge_unfifo "${E:?}/state/lock/holder"
	finish bridge-log "$_hs" 0
	[ -z "$_msg" ] || bad "bridge-log: $_msg"
	[ "$(sed -n 1p "${E:?}/hs.out")" = "bridge=held label=none pid=none child=none since=none alive=unknown holder=not-regular" ] ||
		bad "bridge-log: lock status with a FIFO at <state>/lock/holder did not show <state>/lock held by a holder it does not read: $(tr '\n' '|' < "${E:?}/hs.out")"
	! grep -q '^lock=free$' "${E:?}/hs.out" || bad "bridge-log: lock status showed lock=free while <state>/lock holds a FIFO at holder: $(tr '\n' '|' < "${E:?}/hs.out")"
	mkfifo "${E:?}/state/lock/holder" || bad "bridge-log: cannot make a FIFO"
	_msg=
	rm -f "${E:?}/ran"
	start env BENCH_LOCK_WAIT=2 sh "$R/bench.sh" lock run hq -- touch "${E:?}/ran" > "${E:?}/hq.out" 2>&1
	_hq=$BG
	wait_gone 30 "$_hq" || _msg="a lock run (BENCH_LOCK_WAIT=2) hung on a FIFO at <state>/lock/holder"
	[ -p "${E:?}/state/lock/holder" ] || _msg="${_msg:+$_msg; }the lock run did not leave the FIFO at <state>/lock/holder as it was"
	bridge_unfifo "${E:?}/state/lock/holder"
	finish bridge-log "$_hq" 75
	[ -z "$_msg" ] || bad "bridge-log: $_msg"
	[ ! -e "${E:?}/ran" ] || bad "bridge-log: the lock run behind a FIFO at <state>/lock/holder ran its command"
	grep -q '^bench: waiting for the lock (needs cpu) held by a holder file that is not a regular file' "${E:?}/hq.out" ||
		bad "bridge-log: the lock run did not wait for <state>/lock held by a FIFO at holder: $(tr '\n' '|' < "${E:?}/hq.out")"
	printf 'label=linked\npid=%s\nchild=%s\nstart=2026-01-01T00:00:00Z\ntoken=t-9-9-9\n' "$_sp" "$_sp" > "${E:?}/holder.elsewhere"
	ln -s "${E:?}/holder.elsewhere" "${E:?}/state/lock/holder" || bad "bridge-log: cannot make a link"
	start sh "$R/bench.sh" lock status > "${E:?}/hl.out" 2>&1
	finish bridge-log "$BG" 0
	[ "$(sed -n 1p "${E:?}/hl.out")" = "bridge=held label=none pid=none child=none since=none alive=unknown holder=not-regular" ] ||
		bad "bridge-log: lock status read <state>/lock/holder through a link: $(tr '\n' '|' < "${E:?}/hl.out")"
	[ -h "${E:?}/state/lock/holder" ] || bad "bridge-log: the link at <state>/lock/holder was not left as it was"
}

# t_lock_bridge_dead_records (FIX336): a pre-3b-1 tree's dead holder in
# <state>/lock whose records are dead, forged with no older tree, so it
# runs everywhere: the holder's pid= and child=, an untold.* group record's
# group and a bench-sv.* events file's spawned group are a process that has
# ended (and was never a group's leader).
#   - a lock run reclaims it at once and runs its command, with no waiting
#     line; the holder and both records are gone, and lock.log has the
#     reclaimed row (dead-records-refused: the reclaim refuses while a
#     record is there, so the run gives up after BENCH_LOCK_WAIT);
#   - so does an empty untold.<digits> beside them, which names no command
#     (review round 1, spec I1; dead-records-empty-kept: it keeps the lock);
#   - so does a dead plain pid record with start=?, as d93444d38 writes it
#     when ps gave no start (review round 4, correctness I1;
#     dead-records-start-unknown: the grammar refuses ?, and it keeps the
#     lock);
#   - beside the dead records, one whose command may still run (a group
#     record of this test's own process group; another user's process,
#     which kill -0 refuses as not permitted; an events file whose first
#     spawned group is this test's, its last a dead one) or whose liveness
#     cannot be proven (a record that cannot be read, a link to a dead
#     record, an events file with no spawned line, an untold.tmp.* name, a
#     name with a blank, an untold.* record whose pid= is not one valid id:
#     a live process followed by a blank, or named twice; one with two
#     pid= lines, the dead one first, or a spawned line with two pgid=
#     fields, the live one first; review round 4: a NUL in an events
#     file, inside an id, before a line or splitting a live id from
#     digits that make it a dead one; an untold.<dead> record with a
#     second pid= naming a live process, or a group= naming a live group;
#     a line its writer never writes) keeps the lock:
#     the lock run waits, exits 75
#     without running and leaves the record, and its waiting line calls the
#     holder dead and names what keeps the lock (a name shown with plain
#     characters), never "held by <the holder's label> (pid"
#     (dead-records-unproven-gone: such a record taken as gone;
#     dead-records-tmpname, dead-records-oddname: the name guards dropped;
#     dead-records-eperm-gone, dead-records-last-spawned: review round 1,
#     security N1 and N2; dead-records-untold-blank: review round 2,
#     security I1; dead-records-untold-dup, dead-records-spawned-dupfield:
#     review round 3, security I1);
#   - with every record dead but a reclaim guard left behind, the reclaim
#     cannot finish: the lock shell gives up, and its line calls the holder
#     dead and names the reclaim (review round 1, correctness I2;
#     dead-records-reclaim-unnamed).
# The process of another user is not this test's own and may end at any
# time (FIX492: a short-lived one of root was taken, and the lock rightly
# called it dead). So it is looked at again once the lock run has ended: if
# it has gone, the run proves nothing, and the next of eperm1 to eperm3
# takes another; when all three have gone, the test fails and says so. When
# root has no such process, or a lock run does not end, it says that instead.
# eperm0 stands in for one that ends while the lock run goes: a process
# that has ended, whose run is not judged (other-not-asked: it is not
# looked at again).
# own_pgid: this shell's process group (the one ps read both lock tests use).
own_pgid() {
	ps -o pgid= -p $$ | tr -d ' '
}
# other_lives <pid>: <pid> runs and is another user's: kill -0, which sends
# no signal, refuses it as not permitted, as the lock asks it.
other_lives() {
	_ol=$(command kill -0 "$1" 2>&1) && return 1
	case $_ol in
	*'not permitted'*) return 0 ;;
	esac
	return 1
}
# other_user: the process of root that has run longest and that other_lives
# finds, which is the least likely to end soon; nothing when there is none.
# Never pid 1, which no record may name, nor one that root owns and this
# user started (ps itself): kill -0 does not refuse it.
other_user() {
	for _ou in $(ps -A -o pid= -o uid= -o etime= | awk '$2 == 0 && $1 > 1 {
		n = split($3, t, /[-:]/) # [[days-]hours:]minutes:seconds
		print t[n] + 60 * t[n - 1] + 3600 * t[n - 2] + 86400 * t[n - 3], $1
	}' | sort -k1,1rn -k2,2n | awk '{ print $2 }'); do
		if other_lives "$_ou"; then
			echo "$_ou"
			return 0
		fi
	done
	return 0
}
dead_records_lock() {
	rm -rf "${E:?}/state/lock"
	mkdir -p "${E:?}/state/lock"
	printf 'label=deadh\npid=%s\nchild=%s\nstart=2026-01-01T00:00:00Z\ntoken=t-8-8-8\n' "$1" "$1" > "${E:?}/state/lock/holder"
	printf 'pid=%s\nstart=-\nwritten=-\ntoken=t-0-0-0\ngroup=%s\n' "$1" "$1" > "${E:?}/state/lock/untold.$1"
	printf 'spawned pid=%s pgid=%s\n' "$1" "$1" > "${E:?}/state/lock/bench-sv.$1.dead"
}
t_lock_bridge_dead_records() {
	gone_pid
	_pg=$(own_pgid)
	parts dead_records gone empty start kept guard
}
dead_records_gone() {
	dead_records_lock "$_dp"
	rm -f "${E:?}/ran"
	start env BENCH_LOCK_WAIT=5 sh "$R/bench.sh" lock run dr -- touch "${E:?}/ran" > "${E:?}/dr.out" 2>&1
	finish bridge-dead "$BG" 0
	[ -e "${E:?}/ran" ] || bad "bridge-dead: the lock run behind a dead holder with dead records did not run: $(tr '\n' '|' < "${E:?}/dr.out")"
	! grep -q 'waiting for the lock' "${E:?}/dr.out" || bad "bridge-dead: the lock run waited for a dead holder with dead records: $(tr '\n' '|' < "${E:?}/dr.out")"
	[ ! -e "${E:?}/state/lock" ] || bad "bridge-dead: <state>/lock was left: $(ls -A "${E:?}/state/lock" | tr '\n' ' ')"
	grep -q "reclaimed a stale lock: label=deadh pid=$_dp (gone)" "${E:?}/state/lock.log" 2> /dev/null || bad "bridge-dead: no reclaimed row in lock.log: $(cat "${E:?}/state/lock.log" 2> /dev/null | tr '\n' '|')"
}
dead_records_empty() {
	# an empty record beside them is gone too
	dead_records_lock "$_dp"
	: > "${E:?}/state/lock/untold.999996"
	rm -f "${E:?}/ran"
	start env BENCH_LOCK_WAIT=5 sh "$R/bench.sh" lock run dr -- touch "${E:?}/ran" > "${E:?}/dr.out" 2>&1
	finish "bridge-dead (empty)" "$BG" 0
	[ -e "${E:?}/ran" ] && ! grep -q 'waiting for the lock' "${E:?}/dr.out" && [ ! -e "${E:?}/state/lock" ] ||
		bad "bridge-dead (empty): an empty record kept the lock: $(tr '\n' '|' < "${E:?}/dr.out") $(ls -A "${E:?}/state/lock" 2> /dev/null | tr '\n' ' ')"
}
dead_records_start() {
	# so is a plain pid record as d93444d38 writes it when ps gave no
	# start (start=?), with a real written= and token= (review round 4,
	# correctness I1)
	dead_records_lock "$_dp"
	printf 'pid=999995\nstart=?\nwritten=Sat Dec 19 02:44:39 2026\ntoken=t-999995-1797734679-3fa9c2\n' > "${E:?}/state/lock/untold.999995"
	rm -f "${E:?}/ran"
	start env BENCH_LOCK_WAIT=5 sh "$R/bench.sh" lock run dr -- touch "${E:?}/ran" > "${E:?}/dr.out" 2>&1
	finish "bridge-dead (start=?)" "$BG" 0
	[ -e "${E:?}/ran" ] && ! grep -q 'waiting for the lock' "${E:?}/dr.out" && [ ! -e "${E:?}/state/lock" ] ||
		bad "bridge-dead (start=?): a dead pid record with start=? kept the lock: $(tr '\n' '|' < "${E:?}/dr.out") $(ls -A "${E:?}/state/lock" 2> /dev/null | tr '\n' ' ')"
}
# dead_records_kept [<kind>,...]: each record that keeps the lock, or those
dead_records_kept() {
	_dks=$(printf '%s' "${1:-live,unreadable,link,nospawn,tmpname,oddname,eperm0,eperm1,eperm2,eperm3,twospawn,pidblank,pidtwo,dup2,svdupfield,nulfield,nullead,nulsplit,dup2b,grpother,svlead}" | tr , ' ')
	# set once a process of another user outlived its lock run (none is
	# asked for as root, which may signal any); _dy: why none did, when it
	# is not that each had ended (none: none found; hung: a lock run did
	# not end)
	_dh= _dy=
	[ "$(id -u)" -ne 0 ] || _dh=root
	# each record that keeps the lock, beside the dead ones: <name> <what
	# the waiting line names>
	for _dk in $_dks; do
		dead_records_lock "$_dp"
		case $_dk in
		live)
			_dn=untold.$_pg _dw="untold=$_pg"
			printf 'pid=%s\nstart=-\nwritten=-\ntoken=t-0-0-0\ngroup=%s\n' "$_pg" "$_pg" > "${E:?}/state/lock/$_dn"
			;;
		unreadable)
			[ "$(id -u)" -ne 0 ] || continue
			_dn=untold.999998 _dw=$_dn
			printf 'pid=%s\nstart=-\nwritten=-\ntoken=t-0-0-0\n' "$_dp" > "${E:?}/state/lock/$_dn"
			chmod 000 "${E:?}/state/lock/$_dn"
			;;
		link)
			_dn=untold.999997 _dw=$_dn
			printf 'pid=%s\nstart=-\nwritten=-\ntoken=t-0-0-0\n' "$_dp" > "${E:?}/dead.record"
			ln -s "${E:?}/dead.record" "${E:?}/state/lock/$_dn"
			;;
		nospawn)
			_dn=bench-sv.$_dp.nospawn _dw=$_dn
			printf 'reaped status=0\n' > "${E:?}/state/lock/$_dn"
			;;
		tmpname)
			_dn=untold.tmp.Ab12Cd _dw=$_dn
			printf 'pid=%s\nstart=-\nwritten=-\ntoken=t-0-0-0\n' "$_dp" > "${E:?}/state/lock/$_dn"
			;;
		oddname)
			_dn='bench-sv.a b' _dw='bench-sv.a?b'
			printf 'spawned pid=%s pgid=%s\n' "$_dp" "$_dp" > "${E:?}/state/lock/$_dn"
			;;
		eperm*)
			[ -z "$_dh" ] || continue
			if [ "$_dk" = eperm0 ]; then _de=$_dp; else _de=$(other_user); fi
			[ -n "$_de" ] || { _dy=${_dy:-none}; continue; }
			_dn=untold.$_de _dw="untold=$_de"
			printf 'pid=%s\nstart=-\nwritten=-\ntoken=t-0-0-0\n' "$_de" > "${E:?}/state/lock/$_dn"
			;;
		twospawn)
			_dn=bench-sv.$_dp.two _dw="untold=$_pg"
			printf 'spawned pid=%s pgid=%s\nspawned pid=%s pgid=%s\n' "$_pg" "$_pg" "$_dp" "$_dp" > "${E:?}/state/lock/$_dn"
			;;
		pidblank)
			_dn=untold.$$ _dw=$_dn
			printf 'pid=%s \nstart=-\nwritten=-\ntoken=t-0-0-0\n' "$$" > "${E:?}/state/lock/$_dn"
			;;
		pidtwo)
			_dn=untold.$$ _dw=$_dn
			printf 'pid=%s %s\nstart=-\nwritten=-\ntoken=t-0-0-0\n' "$$" "$$" > "${E:?}/state/lock/$_dn"
			;;
		dup2)
			_dn=untold.$$ _dw=$_dn
			printf 'pid=%s\npid=%s\nstart=-\nwritten=-\ntoken=t-0-0-0\n' "$_dp" "$$" > "${E:?}/state/lock/$_dn"
			;;
		svdupfield)
			_dn=bench-sv.$_dp.dup _dw=$_dn
			printf 'spawned pid=%s pgid=%s pgid=%s\n' "$_pg" "$_pg" "$_dp" > "${E:?}/state/lock/$_dn"
			;;
		nulfield)
			_dn=bench-sv.$_dp.nul _dw=$_dn
			printf 'spawned pid=%s pgid=\0%s\n' "$_pg" "$_pg" > "${E:?}/state/lock/$_dn"
			;;
		nullead)
			_dn=bench-sv.$_dp.lead _dw=$_dn
			printf '\0spawned pid=%s pgid=%s\n' "$_pg" "$_pg" > "${E:?}/state/lock/$_dn"
			;;
		nulsplit)
			# this test's live group, then a NUL and digits no process
			# has: the NUL dropped, one dead id
			_dn=bench-sv.$_dp.split _dw=$_dn
			printf 'spawned pid=%s\000%s pgid=%s\000%s\n' "$_pg" 99999 "$_pg" 99999 > "${E:?}/state/lock/$_dn"
			;;
		dup2b)
			_dn=untold.$_dp _dw=$_dn
			printf 'pid=%s\npid=%s\nstart=-\nwritten=-\ntoken=t-0-0-0\n' "$_dp" "$$" > "${E:?}/state/lock/$_dn"
			;;
		grpother)
			_dn=untold.$_dp _dw=$_dn
			printf 'pid=%s\nstart=-\nwritten=-\ntoken=t-0-0-0\ngroup=%s\n' "$_dp" "$_pg" > "${E:?}/state/lock/$_dn"
			;;
		svlead)
			# a line the writer never writes: a blank before a spawned
			# line naming this test's live group (awk's fields read it)
			_dn=bench-sv.$_dp.blank _dw=$_dn
			printf 'spawned pid=%s pgid=%s\n spawned pid=%s pgid=%s\n' "$_dp" "$_dp" "$_pg" "$_pg" > "${E:?}/state/lock/$_dn"
			;;
		*) no_proof "bridge-dead: no record of the kind $_dk" ;;
		esac
		rm -f "${E:?}/ran"
		start env BENCH_LOCK_WAIT=1 sh "$R/bench.sh" lock run dk -- touch "${E:?}/ran" > "${E:?}/dk.out" 2>&1
		case $_dk in
		eperm*)
			ended 30 "$BG" "bridge-dead ($_dk): pid $BG did not finish" || {
				[ "$_dk" = eperm0 ] || _dy=hung
				continue
			}
			if other_lives "$_de"; then
				_dh=$_de
			else
				collect "$BG" || :
				[ "$_dk" = eperm0 ] || echo "$me: bridge-dead ($_dk): pid $_de, another user's, ended while the lock run went, which proves nothing"
				continue
			fi
			;;
		esac
		finish "bridge-dead ($_dk)" "$BG" 75
		[ ! -e "${E:?}/ran" ] || bad "bridge-dead ($_dk): the lock run ran while a record keeps the lock: $(tr '\n' '|' < "${E:?}/dk.out")"
		{ [ -e "${E:?}/state/lock/$_dn" ] || [ -h "${E:?}/state/lock/$_dn" ]; } && [ -f "${E:?}/state/lock/holder" ] ||
			bad "bridge-dead ($_dk): the holder or the record that keeps the lock was removed: $(ls -A "${E:?}/state/lock" 2> /dev/null | tr '\n' ' ')"
		_dl=$(grep '^bench: waiting for the lock' "${E:?}/dk.out") || _dl=
		case $_dl in
		*"held by deadh (pid"*) bad "bridge-dead ($_dk): the waiting line calls the dead holder the holder: $_dl" ;;
		*"$_dw"*"dead holder deadh (pid $_dp,"*) ;;
		*) bad "bridge-dead ($_dk): the waiting line does not call the holder dead and name what keeps the lock ($_dw): $(tr '\n' '|' < "${E:?}/dk.out")" ;;
		esac
		chmod 600 "${E:?}/state/lock/untold.999998" 2> /dev/null || :
	done
	case " $_dks " in *' eperm1 '*) ;; *) return 0 ;; esac
	[ -n "$_dh" ] || case $_dy in
	none) bad "bridge-dead (eperm): asked for a process of another user and found none: none of root's, pid 1 aside, that kill -0 refuses" ;;
	hung) bad "bridge-dead (eperm): no lock run was judged with a process of another user: one did not finish" ;;
	*) bad "bridge-dead (eperm): no process of another user, of three asked for, ran until its lock run ended" ;;
	esac
}
dead_records_guard() {
	# a reclaim guard left behind: the reclaim cannot finish
	dead_records_lock "$_dp"
	mkdir "${E:?}/state/reclaim.t-8-8-8"
	rm -f "${E:?}/ran"
	start env BENCH_LOCK_WAIT=1 sh "$R/bench.sh" lock run dg -- touch "${E:?}/ran" > "${E:?}/dg.out" 2>&1
	finish "bridge-dead (guard)" "$BG" 75
	[ ! -e "${E:?}/ran" ] && [ -f "${E:?}/state/lock/holder" ] || bad "bridge-dead (guard): the lock run ran, or the holder was removed: $(tr '\n' '|' < "${E:?}/dg.out")"
	_dl=$(grep 'giving up' "${E:?}/dg.out") || _dl=
	case $_dl in
	*"held by deadh (pid"*) bad "bridge-dead (guard): the give-up line calls the dead holder the holder: $_dl" ;;
	*"held by a reclaim that cannot finish"*"reclaim.t-8-8-8"*"dead holder deadh (pid $_dp,"*) ;;
	*) bad "bridge-dead (guard): the give-up line does not call the holder dead and name the reclaim: $(tr '\n' '|' < "${E:?}/dg.out")" ;;
	esac
	rmdir "${E:?}/state/reclaim.t-8-8-8"
	rm -rf "${E:?}/state/lock"
}

t_lock_queue_status() {
	fresh qstatus
	qfix
	BENCH_LOCK_WAIT=300
	holder H
	_ps=
	for _c in S1:timing S2:display S3:cpu; do
		start sh "$R/bench.sh" lock run --needs "${_c#*:}" "${_c%%:*}" -- true > "${E:?}/${_c%%:*}.out" 2>&1
		_ps="$_ps $BG"
		wait_said 30 "${E:?}/${_c%%:*}.out" || bad "status: ${_c%%:*} never waited"
	done
	B lock status > "${E:?}/status"
	_d='[0-9]{4}-[0-9]{2}-[0-9]{2}T[0-9]{2}:[0-9]{2}:[0-9]{2}Z'
	sed -n 1p "${E:?}/status" | grep -Eq "^lock=held label=H pid=$HOLDER child=[0-9]+ alive=yes since=$_d needs=cpu\$" ||
		bad "status: the holder's line changed: $(sed -n 1p "${E:?}/status")"
	_i=0
	for _p in $_ps; do
		_i=$((_i + 1))
		_n=timing
		[ "$_i" -ne 2 ] || _n=display
		[ "$_i" -ne 3 ] || _n=cpu
		sed -n "$((_i + 1))p" "${E:?}/status" | grep -Eq "^waiter=$_i label=S$_i pid=$_p since=$_d needs=$_n\$" ||
			bad "status: line $((_i + 1)) is not waiter $_i (S$_i, pid $_p, needs $_n): $(sed -n "$((_i + 1))p" "${E:?}/status")"
	done
	# then the count in force (FIX323)
	[ "$(wc -l < "${E:?}/status")" -eq 5 ] && [ "$(sed -n 5p "${E:?}/status")" = "cpu=1 held=1" ] ||
		bad "status: wanted the holder, three waiters and the count, got: $(tr '\n' '|' < "${E:?}/status")"
	: > "${E:?}/release"
	for _p in $_ps; do finish status "$_p" 0; done
	finish status "$HOLDER" 0
	[ "$(B lock status)" = lock=free ] || bad "status: not lock=free once the waiters are done: $(B lock status)"
	_g=$(grep -c ' granted ' "${E:?}/state/lock.log") || _g=0
	_f=$(grep -c ' freed ' "${E:?}/state/lock.log") || _f=0
	[ "$_g" -eq 4 ] && [ "$_f" -eq 4 ] && [ "$(wc -l < "${E:?}/state/lock.log")" -eq 8 ] ||
		bad "status: lock.log is not one granted and one freed row per hold: $(tr '\n' '|' < "${E:?}/state/lock.log")"
	grep -Eq "^$_d granted label=S2 needs=display waited=[0-9]+ token=[0-9a-f]{16}\$" "${E:?}/state/lock.log" ||
		bad "status: no granted row with the label, needs and seconds waited: $(tr '\n' '|' < "${E:?}/state/lock.log")"
	grep -Eq "^$_d freed label=H held=[0-9]+ token=[0-9a-f]{16}\$" "${E:?}/state/lock.log" ||
		bad "status: no freed row with the label and seconds held: $(tr '\n' '|' < "${E:?}/state/lock.log")"
	[ "$fails" -eq 0 ]
}

# t_lock_status_grammar (TASK320): every line that lock status prints is of a
# kind that the header of bench_lock_status names, and the kinds come in the
# order it and doc/085_unittests.md give: the older tree's holder, the grants,
# the waiters, the count, what a KILLed hold left, the last meeting; hand= and
# unread= lines right after the line of the hold they belong to. Three states
# on one directory: a hold H and a waiter S after a meeting; the same with an
# older tree's holder (forged, as in t_lock_bridge_status) in H's place in
# <state>/lock and with one record of each kind; and both over. The states are
# written to files and judged once nothing runs any more.
# grammar <file> <the kinds, in order>
grammar() {
	_gk=$(sed -e 's/^\(lock=[a-z]*\).*/\1/' -e t -e 's/=.*//' "${E:?}/$1" | tr '\n' ' ')
	[ "$_gk" = "$2 " ] || bad "grammar: $1 has the lines $_gk, not $2: $(tr '\n' '|' < "${E:?}/$1")"
	_gd='[0-9]{4}-[0-9]{2}-[0-9]{2}T[0-9]{2}:[0-9]{2}:[0-9]{2}Z' _gw='[A-Za-z0-9._:@+?-]+' _gi='[0-9]+(,[0-9]+)*'
	_gx=$(grep -Evx \
		-e "bridge=held label=$_gw pid=$_gw child=$_gw since=$_gw alive=(yes|no|unknown)( holder=not-regular)?( records=[0-9]+ untold=(none|$_gi)( hand=$_gi)?( rm -rf '.+')?)?" \
		-e "(hand|unread)=[0-9]+ rm -r?f '.+'" -e 'unread=[0-9]+ runs' -e lock=free \
		-e "lock=(held|waiting) label=.+ pid=[0-9]+ child=[0-9]+ alive=yes since=$_gd needs=[a-z,]+( untold=($_gi|unlisted)( hand=$_gi)?)?" \
		-e "waiter=[0-9]+ label=.+ pid=[0-9]+ since=$_gd needs=[a-z,]+" -e 'cpu=([0-9]+|[?]) held=[0-9]+' \
		-e "stale=[A-Za-z0-9-]+ untold=(none|unlisted|$_gi) rm -rf '.+'" -e "bridge-older=$_gd" "${E:?}/$1") || :
	[ -z "$_gx" ] || bad "grammar: $1 has a line of no known form: $_gx"
}
t_lock_status_grammar() {
	fresh grammar
	qfix
	holder H
	start sh "$R/bench.sh" lock run S -- true > "${E:?}/S.out" 2>&1
	_w=$BG
	wait_said 30 "${E:?}/S.out" || bad "grammar: S never waited"
	echo "2026-01-01T00:00:00Z met an older tree's holder in <state>/lock" > "${E:?}/state/bridge.log"
	B lock status > "${E:?}/running" || :
	# (no process group has the ids 999998 and 999999: they are past the
	# highest pid)
	_h=$(sed -n 's/^token=//p' "${E:?}/state/lock/holder")
	mkdir "${E:?}/state/held/dead-1"
	printf 'pid=7\nstart=-\nwritten=x\ntoken=t\nhand=7\n' > "${E:?}/state/held/$_h/untold.7"
	: > "${E:?}/state/held/$_h/untold.999999"
	printf 'pid=999998\nstart=-\nwritten=x\ntoken=t\ngroup=999998\n' > "${E:?}/state/held/dead-1/untold.999998"
	mv "${E:?}/state/lock/holder" "${E:?}/holder.H"
	old_hold "$$"
	printf 'pid=8\nstart=-\nwritten=Thu Jan  1 00:00:00 2026\ntoken=t-9-9-9\nhand=8\n' > "${E:?}/state/lock/untold.8"
	B lock status > "${E:?}/forged" || :
	rm -f "${E:?}/state/lock/untold.8"
	mv -f "${E:?}/holder.H" "${E:?}/state/lock/holder"
	rm -f "${E:?}/state/held/${_h:?}"/untold.*
	: > "${E:?}/release"
	finish grammar "$HOLDER" 0
	finish grammar "$_w" 0
	B lock status > "${E:?}/over" || :
	grammar running "lock=held waiter cpu bridge-older"
	grammar forged "bridge hand lock=waiting hand unread waiter cpu stale bridge-older"
	grammar over "lock=free stale bridge-older"
	[ "$fails" -eq 0 ]
}

# t_lock_hold_ends (FIX493): a hold of this tree that ends after its holder
# file in <state>/lock is read and before its token is tested is no older
# tree's: not waited for as one, logged, passed under, named or shown, by
# each function that asks. The order is made, not waited for: a copy of
# lock.sh calls hold_ends first in bench_lock_token_held, which ends the
# real hold H and sees its grant gone (hold-one-look). In the same place an
# older tree's hold (forged, as in t_lock_bridge_status) writes its holder
# file again, with the same token and its child= filled in, as it does once
# its command runs: it is still an older tree's (hold-same-text).
hold_ends() {
	[ ! -e "${E:?}/release" ] || return 0
	: > "${E:?}/release"
	wait_gone 30 "$HOLDER" || echo "the hold H did not end"
}
hold_mine() {
	BENCH_LOCK_TOKEN=$(sed -n 's/^token=//p' "${E:?}/state/lock/holder")
	bench_lock_old_mine
}
hold_where() {
	bench_lock_old_busy && bench_lock_old_where
}
# hold_look <call>: its status in _hr, its output in look.out
hold_look() {
	_hr=0
	(
		BENCH_ROOT=$R
		. "$R/core/common.sh"
		. "${E:?}/lock.sh"
		bench_lock_init
		$1
	) > "${E:?}/look.out" 2>&1 || _hr=$?
}
# old_hold <child>: the older tree's holder file, put in place by a rename
old_hold() {
	printf 'label=old\npid=%s\nchild=%s\nstart=2026-01-01T00:00:00Z\ntoken=t-9-9-9\n' "$$" "$1" > "${E:?}/state/lock/holder.tmp.x"
	mv -f "${E:?}/state/lock/holder.tmp.x" "${E:?}/state/lock/holder"
}
t_lock_hold_ends() {
	fresh holdends
	qfix
	cp "$R/core/lock.sh" "${E:?}/lock.sh"
	lit "${E:?}/lock.sh" 'bench_lock_token_held() {' 'bench_lock_token_held() { hold_ends;' || bad "hold-ends: bench_lock_token_held is not in lock.sh"
	# <status> <call>: a bound of 0 allows one look
	for _he in '0 bench_lock_old_wait cpu 0 0' '75 bench_lock_old_take 0' '1 hold_mine' '0 hold_where' '0 bench_lock_status'; do
		rm -f "${E:?}/release" "${E:?}/state/bridge.log"
		holder H
		hold_look "${_he#* }"
		[ -e "${E:?}/release" ] || bad "hold-ends: ${_he#* } tested no token, so the order was not made"
		: > "${E:?}/release"
		finish hold-ends "$HOLDER" 0
		[ "$_hr" -eq "${_he%% *}" ] && ! grep -q 'older\|bridge=\|did not end' "${E:?}/look.out" ||
			bad "hold-ends: ${_he#* } took the hold that ended for an older tree's (status $_hr): $(tr '\n' '|' < "${E:?}/look.out")"
		_o=$(B lock status)
		[ "$_o" = lock=free ] || bad "hold-ends: ${_he#* }: lock status is not lock=free after it: $(printf '%s' "$_o" | tr '\n' '|')"
	done
	lit "${E:?}/lock.sh" '{ hold_ends;' '{ old_hold "$$";' || bad "hold-ends: the copy of lock.sh does not call hold_ends"
	mkdir "${E:?}/state/lock"
	for _he in hold_mine bench_lock_old_other; do
		old_hold ''
		hold_look "$_he"
		grep -q "^child=$$\$" "${E:?}/state/lock/holder" || bad "hold-ends: $_he tested no token, so the holder file was not written again"
		[ "$_hr" -eq 0 ] || bad "hold-ends: $_he took an older tree's hold, its holder file written again, for one that has gone (status $_hr): $(tr '\n' '|' < "${E:?}/look.out")"
	done
	[ "$fails" -eq 0 ]
}

t_lock_state_dir() {
	fresh state
	mkdir "${E:?}/home"
	env HOME="${E:?}/home" BENCH_STATE= XDG_CACHE_HOME= sh "$R/bench.sh" lock run d -- true || bad "state: a lock run with the default state directory failed"
	[ -d "${E:?}/home/.cache/bench-state" ] || bad "state: the default is not \$HOME/.cache/bench-state"
	env HOME="${E:?}/home" BENCH_STATE= XDG_CACHE_HOME="${E:?}/xdg" sh "$R/bench.sh" lock run d -- true || bad "state: a lock run under XDG_CACHE_HOME failed"
	[ -d "${E:?}/xdg/bench-state" ] || bad "state: XDG_CACHE_HOME is not honoured"
	[ -d "${E:?}/state" ] && bad "state: BENCH_STATE was used where it was empty"
	B lock run d -- true || bad "state: a lock run with BENCH_STATE failed"
	[ -d "${E:?}/state" ] || bad "state: BENCH_STATE is not honoured"
	_st=0
	env BENCH_STATE="${repo:?}/state" sh "$R/bench.sh" lock status 2> /dev/null || _st=$?
	[ "$_st" -eq 2 ] || bad "state: a state directory inside a repository was not refused"
	[ -e "${repo:?}/state" ] && bad "state: the refused state directory was made"
	_st=0
	(cd "${E:?}" && env BENCH_STATE=relative sh "$R/bench.sh" lock status 2> /dev/null) || _st=$?
	[ "$_st" -eq 2 ] || bad "state: a relative state directory was not refused"
	# The guard fails closed: neither a git ceiling nor a failing git lets
	# a state directory into a repository.
	_st=0
	env GIT_CEILING_DIRECTORIES="${repo:?}" BENCH_STATE="${repo:?}/src/zz/state" sh "$R/bench.sh" lock status > /dev/null 2>&1 || _st=$?
	[ "$_st" -eq 2 ] || bad "state: a state directory inside a repository was accepted under GIT_CEILING_DIRECTORIES (status $_st)"
	[ ! -e "${repo:?}/src/zz" ] || bad "state: the state directory refused under a ceiling was made"
	mkdir "${E:?}/gitshim"
	printf '#!/bin/sh\necho "fatal: zzq" >&2\nexit 128\n' > "${E:?}/gitshim/git"
	chmod +x "${E:?}/gitshim/git"
	_st=0
	env PATH="${E:?}/gitshim:$PATH" sh "$R/bench.sh" lock status > /dev/null 2>&1 || _st=$?
	[ "$_st" -eq 2 ] || bad "state: a failing git was read as 'outside any repository' (status $_st)"
	# A . or .. segment is refused before anything is made: past a missing
	# directory the guard cannot tell where the path ends.
	for _p in "${E:?}/nx/../../zzqrepo/state" "${E:?}/nx/./x" "${E:?}/nx/.."; do
		_st=0
		env BENCH_STATE="$_p" sh "$R/bench.sh" lock status > /dev/null 2>&1 || _st=$?
		[ "$_st" -eq 2 ] || bad "state: a state directory with a . or .. segment was not refused (status $_st)"
	done
	[ ! -e "${repo:?}/state" ] && [ ! -e "${E:?}/nx" ] || bad "state: a state directory with a .. segment was made"
	# A host without git: the .git walk alone decides.
	mkdir "${E:?}/nogit"
	for _d in /bin /usr/bin /usr/sbin /sbin; do
		ln -s "$_d"/* "${E:?}/nogit/" 2> /dev/null || true
	done
	rm -f "${E:?}/nogit/git"
	_st=0
	env PATH="${E:?}/nogit" sh "$R/bench.sh" lock run nogit -- true > /dev/null 2> "${E:?}/nogit.err" || _st=$?
	[ "$_st" -eq 0 ] || bad "state: a host without git cannot take the lock (status $_st)"
	_st=0
	env PATH="${E:?}/nogit" BENCH_STATE="${repo:?}/src/zz/state" sh "$R/bench.sh" lock status > /dev/null 2>&1 || _st=$?
	[ "$_st" -eq 2 ] || bad "state: without git, a state directory inside a work tree was accepted (status $_st)"
	[ "$fails" -eq 0 ]
}

t_store_guard() {
	fresh sguard
	fast_profiler
	cd "${repo:?}" || exit 1
	_st=0
	env BENCH_STORE="${repo:?}/store" sh "$R/bench.sh" baseline put null-sleep "$cA" > /dev/null 2>&1 || _st=$?
	[ "$_st" -eq 2 ] || bad "store guard: a store inside a repository was not refused (status $_st)"
	[ ! -e "${repo:?}/store" ] || bad "store guard: the refused store was made"
	_st=0
	env BENCH_STORE=relstore sh "$R/bench.sh" baseline put null-sleep "$cA" > /dev/null 2>&1 || _st=$?
	[ "$_st" -eq 2 ] || bad "store guard: a relative store was not refused (status $_st)"
	[ ! -e "${repo:?}/relstore" ] || bad "store guard: the refused relative store was made"
	_st=0
	env BENCH_STORE="${E:?}/nx/../../zzqrepo/store" sh "$R/bench.sh" baseline put null-sleep "$cA" > /dev/null 2>&1 || _st=$?
	[ "$_st" -eq 2 ] || bad "store guard: a store with a .. segment was not refused (status $_st)"
	[ ! -e "${repo:?}/store" ] && [ ! -e "${E:?}/nx" ] || bad "store guard: the refused store with a .. segment was made"
	[ "$fails" -eq 0 ]
}

t_host() {
	fresh host
	_a=$(B host)
	_b=$(B host)
	[ "$_a" = "$_b" ] || bad "host: the output changed between two runs"
	[ "$(printf '%s\n' "$_a" | awk 'END { print NR }')" -eq 2 ] || bad "host: not two lines"
	_tok=$(printf '%s\n' "$_a" | sed -n 1p)
	_cls=$(printf '%s\n' "$_a" | sed -n 2p)
	printf '%s\n' "$_tok" | grep -Eq '^h-[0-9a-f]{12}$' || bad "host: the token is not h- and 12 hex digits"
	printf '%s\n' "$_cls" | grep -Eq '^[^,]+, [^,]+ GPU, [^,]+, (physical|vm|unknown)$' || bad "host: the class line is not '<cpu>, <gpu> GPU, <os>, physical|vm'"
	if [ "$(uname -s)" = Darwin ]; then
		printf '%s\n' "$_cls" | grep -q ', macOS [0-9]' || bad "host: the class line names no macOS version"
	fi
	_c=$(cd "${E:?}" && env HOME="${E:?}/elsewhere" sh "$R/bench.sh" host)
	[ "$_c" = "$_a" ] || bad "host: the output depends on HOME or the current directory"
	_f=$(B host --facts)
	printf '%s\n' "$_f" | grep -Eq '^hash=(shasum|cksum)$' || bad "host: --facts does not say the hash tool"
	for _k in cpu gpu mem os build vm; do
		printf '%s\n' "$_f" | grep -q "^$_k=" || bad "host: --facts has no $_k"
	done
	for _w in "$id_host" "$id_user" "$id_home"; do
		[ "${#_w}" -ge 3 ] || continue
		if printf '%s\n%s\n' "$_a" "$_f" | grep -qiF -e "$_w"; then
			bad "host: the token, the class line or the facts hold this machine's identity (value not shown)"
		fi
	done
	_k1=$(env BENCH_HASH=cksum sh "$R/bench.sh" host | sed -n 1p)
	_k2=$(env BENCH_HASH=cksum sh "$R/bench.sh" host | sed -n 1p)
	[ "$_k1" = "$_k2" ] || bad "host: the cksum token is not stable"
	printf '%s\n' "$_k1" | grep -Eq '^h-[0-9a-f]{12}$' || bad "host: the cksum token is not h- and 12 hex digits"
	env BENCH_HASH=cksum sh "$R/bench.sh" host --facts | grep -x 'hash=cksum' > /dev/null || bad "host: --facts does not say cksum"
	_st=0
	env BENCH_HASH=md5 sh "$R/bench.sh" host > /dev/null 2>&1 || _st=$?
	[ "$_st" -eq 2 ] || bad "host: BENCH_HASH=md5 was not refused"
	# The scrub and the salt, on synthetic identity values.
	(
		BENCH_ROOT=$R
		. "$R/core/common.sh"
		. "$R/core/host.sh"
		printf 'zzqbox\nZzqUser\n/home/zzq\nab\n' > "${E:?}/words"
		_s=$(printf 'Apple zzqbox, ZZQUSER GPU, /home/zzq/x, physical ab\n' | bench_scrub "${E:?}/words")
		[ "$_s" = 'Apple ***, *** GPU, ***/x, physical ab' ] || { echo "$me: host: the scrub gave: $_s"; exit 1; }
		BENCH_TMP=${E:?}/ht
		mkdir "${BENCH_TMP:?}"
		bench_host_init
		_t0=$BENCH_HOST_TOKEN
		_w=$(printf '%s\n' "$_t0" | cut -c3-6)
		bench_identity_words() { printf '%s\n' "$_w" > "$1"; }
		BENCH_HOST_TOKEN=
		bench_host_init
		_t1=$BENCH_HOST_TOKEN
		case $_t1 in
		*"$_w"* | "$_t0") echo "$me: host: a token that spells an identity value was not hashed again"; exit 1 ;;
		esac
		BENCH_HOST_TOKEN=
		bench_host_init
		[ "$BENCH_HOST_TOKEN" = "$_t1" ] || { echo "$me: host: the salted token is not stable"; exit 1; }
	) || bad "host: the synthetic identity tests failed"
	[ "$fails" -eq 0 ]
}

t_inputs() {
	fresh inputs
	fast_profiler
	cd "${repo:?}" || exit 1
	# The paths are the adapter's (the null adapter names a make layout).
	_nf=${E:?}/nf.case
	printf 'adapter=null\nruns=1\nmetric=ms\nabs_tol=0\nrel_tol=0\n' > "$_nf"
	_iA=$(B inputs "$cA" "$_nf")
	_iB=$(B inputs "$cB" "$_nf")
	_iC=$(B inputs "$cC" "$_nf")
	_iD=$(B inputs "$cD" "$_nf")
	_iF=$(B inputs "$cF" "$_nf")
	printf '%s\n' "$_iA" | grep -Eq '^i-[0-9a-f]{12}$' || bad "inputs: not i- and 12 hex digits"
	[ "$_iA" = "$_iB" ] || bad "inputs: a documentation-only commit changed the inputs"
	[ "$_iA" != "$_iC" ] || bad "inputs: a src/ edit did not change the inputs"
	[ "$_iC" != "$_iD" ] || bad "inputs: adding third_party/ did not change the inputs"
	[ "$_iD" != "$_iF" ] || bad "inputs: a top-level .make file did not change the inputs"
	_l=$(B inputs --list "$cA" "$_nf")
	printf '%s\n' "$_l" | grep -qx 'path=third_party id=missing' || bad "inputs: a missing path is not the marker 'missing'"
	printf '%s\n' "$_l" | grep -qx "path=src id=$(gitc rev-parse "$cA:src")" || bad "inputs: src is not hashed by its tree id"
	printf '%s\n' "$_l" | grep -Eqx 'hash=(shasum|cksum)' || bad "inputs: --list does not say the hash tool"
	[ "$(printf '%s\n' "$_l" | sed -n '$p')" = "$_iA" ] || bad "inputs: --list does not end with the id"
	B inputs --list "$cF" "$_nf" | grep -x "path=extra.make id=$(gitc rev-parse "$cF:extra.make")" > /dev/null || bad "inputs: a top-level .make file is not listed"
	# Without a case (no adapter, so no list), the whole tree.
	_tA=$(B inputs "$cA")
	B inputs --list "$cA" | grep -x "tree=$(gitc rev-parse "$cA^{tree}")" > /dev/null || bad "inputs: without a case, the whole tree is not hashed"
	[ "$_tA" != "$(B inputs "$cB")" ] || bad "inputs: without a case, a documentation-only commit kept the inputs"
	printf 'adapter=null\nruns=1\nmetric=ms\nabs_tol=0\nrel_tol=0\nbuild_flags=X=1\n' > "${E:?}/f1.case"
	printf 'adapter=null\nruns=1\nmetric=ms\nabs_tol=0\nrel_tol=0\nbuild_flags=X=2\n' > "${E:?}/f2.case"
	_f1=$(B inputs "$cA" "${E:?}/f1.case")
	[ "$_f1" != "$(B inputs "$cA" "${E:?}/f2.case")" ] || bad "inputs: the case's flags are not part of the inputs"
	[ "$_f1" != "$_iA" ] || bad "inputs: flags and no flags gave the same inputs"
	B inputs --list "$cA" "${E:?}/f1.case" | grep -x 'flags=X=1' > /dev/null || bad "inputs: --list does not show the flags"
	_kA=$(env BENCH_HASH=cksum sh "$R/bench.sh" inputs "$cA" "$_nf")
	_kB=$(env BENCH_HASH=cksum sh "$R/bench.sh" inputs "$cB" "$_nf")
	_kC=$(env BENCH_HASH=cksum sh "$R/bench.sh" inputs "$cC" "$_nf")
	printf '%s\n' "$_kA" | grep -Eq '^i-[0-9a-f]{12}$' || bad "inputs: the cksum id is not i- and 12 hex digits"
	[ "$_kA" = "$_kB" ] && [ "$_kA" != "$_kC" ] || bad "inputs: the cksum ids do not follow the rule"
	_st=0
	B inputs no-such-commit 2> /dev/null || _st=$?
	[ "$_st" -eq 2 ] || bad "inputs: an unknown commit was not refused"
	_st=0
	B inputs --output=x 2> /dev/null || _st=$?
	[ "$_st" -eq 2 ] || bad "inputs: an option in place of the commit was not refused"
	# A failing, missing or malformed digest tool is an error, never an
	# empty id.
	mkdir "${E:?}/fail" "${E:?}/junk" "${E:?}/nosha"
	for _t in shasum cksum; do
		printf '#!/bin/sh\nexit 1\n' > "${E:?}/fail/$_t"
		printf '#!/bin/sh\necho "zz%s  -"\n' "$_t" > "${E:?}/junk/$_t"
	done
	chmod +x "${E:?}/fail"/* "${E:?}/junk"/*
	for _d in fail junk; do
		for _t in shasum cksum; do
			for _c in host "inputs $cA $_nf" "case null-sleep"; do
				_st=0
				# shellcheck disable=SC2086 # the command is words
				env PATH="${E:?}/$_d:$PATH" BENCH_HASH="$_t" sh "$R/bench.sh" $_c > "${E:?}/hash.out" 2> /dev/null || _st=$?
				[ "$_st" -eq 2 ] || bad "inputs: $_c with a $_d $_t exited $_st, not 2: $(tr '\n' ' ' < "${E:?}/hash.out")"
			done
		done
	done
	for _d in /bin /usr/bin /usr/sbin /sbin; do
		ln -s "$_d"/* "${E:?}/nosha/" 2> /dev/null || true
	done
	rm -f "${E:?}/nosha/shasum" "${E:?}/nosha/system_profiler"
	ln -s "${E:?}/sp/system_profiler" "${E:?}/nosha/system_profiler"
	_st=0
	env PATH="${E:?}/nosha" BENCH_HASH=shasum sh "$R/bench.sh" host > /dev/null 2>&1 || _st=$?
	[ "$_st" -eq 2 ] || bad "inputs: BENCH_HASH=shasum with no shasum exited $_st, not 2"
	env PATH="${E:?}/nosha" sh "$R/bench.sh" host --facts | grep -x 'hash=cksum' > /dev/null || bad "inputs: with no shasum the hash is not cksum"
	[ "$fails" -eq 0 ]
}

# The bounded path's supervisor (TASK221 slice 2) under a minimal PATH and
# a supervisor that cannot be had. With no shasum on PATH, sv_path keys its
# cache with cksum (as bench_hash does), so a bounded command still runs.
# A refused supervisor exits 2 with its reason on standard error, also
# where the core's caller sends the bounded command's standard error away
# (host.sh, snap.sh): the reason was lost there (the hold of #758).
t_sv_path() {
	parts sv_path digest reason
}
sv_path_digest() {
	fast_profiler
	mkdir "${E:?}/nosha"
	for _d in /bin /usr/bin /usr/sbin /sbin; do
		ln -s "$_d"/* "${E:?}/nosha/" 2> /dev/null || true
	done
	rm -f "${E:?}/nosha/shasum" "${E:?}/nosha/system_profiler"
	ln -s "${E:?}/sp/system_profiler" "${E:?}/nosha/system_profiler"
	_st=0
	env PATH="${E:?}/nosha" SUPERVISE_CACHE="${E:?}/svcache" sh -c '. "$1/supervise.sh" && SV_SRC_DIR=$1 && p=$(sv_path) && "$p" --timeout 5 -- true' \
		sh "$BENCH_SV_LIB" > "${E:?}/sv.out" 2> "${E:?}/sv.err" || _st=$?
	[ "$_st" -eq 0 ] || bad "sv path: with no shasum, sv_path and its supervisor exited $_st: $(tr '\n' ' ' < "${E:?}/sv.err")"
	# The cksum key's answer is checked (#758, review round 5): a cksum
	# that gives no digest is refused, never keyed as zeros, and each CRC
	# is a 32-bit number on its own: no colon, nothing above 4294967295.
	mkdir "${E:?}/crc"
	printf '#!/bin/sh\ncat > /dev/null\ncat "$0.answer"\n' > "${E:?}/crc/cksum"
	chmod +x "${E:?}/crc/cksum"
	for _a in '' '1:2 5' '4294967296 5'; do
		if [ -n "$_a" ]; then printf '%s\n' "$_a"; fi > "${E:?}/crc/cksum.answer"
		_st=0
		env PATH="${E:?}/crc:${E:?}/nosha" SUPERVISE_CACHE="${E:?}/svcache" sh -c '. "$1/supervise.sh" && SV_SRC_DIR=$1 && sv_path' \
			sh "$BENCH_SV_LIB" > "${E:?}/sv.out" 2> "${E:?}/sv.err" || _st=$?
		[ "$_st" -eq 1 ] && grep -qx 'supervise: neither shasum nor cksum gave a digest' "${E:?}/sv.err" ||
			bad "sv path: a cksum answer [$_a] was not refused: exit $_st, [$(tr '\n' '|' < "${E:?}/sv.err")] [$(tr '\n' '|' < "${E:?}/sv.out")]"
	done
	printf '4294967295 5\n' > "${E:?}/crc/cksum.answer"
	_st=0
	_p=$(env PATH="${E:?}/crc:${E:?}/nosha" SUPERVISE_CACHE="${E:?}/svcache" sh -c '. "$1/supervise.sh" && SV_SRC_DIR=$1 && sv_path' sh "$BENCH_SV_LIB" 2> "${E:?}/sv.err") || _st=$?
	[ "$_st" -eq 0 ] && case $_p in */supervise-crc-ffffffffffffffff) ;; *) false ;; esac ||
		bad "sv path: the cksum answer 4294967295 did not name supervise-crc-ffffffffffffffff: exit $_st, [$_p] [$(tr '\n' '|' < "${E:?}/sv.err")]"
	# With shasum on PATH the key is shasum's, never the cksum one.
	if command -v shasum > /dev/null 2>&1; then
		_st=0
		_p=$(env SUPERVISE_CACHE="${E:?}/svcache" sh -c '. "$1/supervise.sh" && SV_SRC_DIR=$1 && sv_path' sh "$BENCH_SV_LIB" 2> "${E:?}/sv.err") || _st=$?
		[ "$_st" -eq 0 ] && printf '%s\n' "$_p" | grep -Eq '/supervise-[0-9a-f]{16}$' ||
			bad "sv path: with shasum on PATH the supervisor is not named supervise- and 16 hex digits: exit $_st, [$_p] [$(tr '\n' '|' < "${E:?}/sv.err")]"
	else
		[ "${CHECK_BENCH_REQUIRE:-0}" != 1 ] || { bad "t_sv_path: CHECK_BENCH_REQUIRE=1 and there is no shasum"; return 1; }
		echo "$me: t_sv_path: the shasum key part skipped: no shasum"
	fi
	if [ "$(uname -s)" != Darwin ]; then
		[ "${CHECK_BENCH_REQUIRE:-0}" != 1 ] || { bad "t_sv_path: CHECK_BENCH_REQUIRE=1 and this is not macOS"; return 1; }
		echo "$me: t_sv_path: the bounded host and snapshot parts skipped: not macOS"
		return
	fi
	_st=0
	env PATH="${E:?}/nosha" SUPERVISE_CACHE="${E:?}/svcache" sh "$R/bench.sh" host --facts > "${E:?}/host.out" 2> "${E:?}/host.err" || _st=$?
	[ "$_st" -eq 0 ] || bad "sv path: with no shasum, host exited $_st: $(tr '\n' ' ' < "${E:?}/host.err")"
	grep -qx 'gpu=Zzq GPU' "${E:?}/host.out" || bad "sv path: with no shasum, host did not read the GPU through the bounded path: $(tr '\n' ' ' < "${E:?}/host.out")"
}
# sv_path_reason [<call>]: each call, or that one
sv_path_reason() {
	[ "$(uname -s)" = Darwin ] || return 0 # sv_path_digest says so
	fast_profiler
	# A refused supervisor (a cache that is not an absolute path): exit 2,
	# and both lines said, at each core call that sends the bounded
	# command's standard error away.
	# notop: the system snapshot on a PATH with no top, so the ioreg
	# call's own bench_sv says the reason; neither: no top and no ioreg,
	# so no bounded call runs and the snapshot reads unknown, exit 0.
	printf 'freq=1\n' > "${E:?}/f.a"
	for _n in notop neither; do
		mkdir "${E:?}/$_n"
		for _d in /bin /usr/bin /usr/sbin /sbin; do
			ln -s "$_d"/* "${E:?}/$_n/" 2> /dev/null || true
		done
		rm -f "${E:?}/$_n/top"
	done
	rm -f "${E:?}/neither/ioreg"
	_rk='host system reader freqinit freqdump freqwindow notop neither'
	for _c in ${1:-$_rk}; do
		case " $_rk " in *" $_c "*) ;; *) no_proof "sv path: no call $_c" ;; esac
		_pa=$PATH
		case $_c in notop | neither) _pa=${E:?}/$_c ;; esac
		_st=0
		env PATH="$_pa" SUPERVISE_CACHE=relative/cache sh -c '
			R=$1
			BENCH_ROOT=$R
			. "$R/core/common.sh" && . "$R/core/host.sh" && . "$R/core/snap.sh" || exit 9
			bench_tmp
			case $2 in
			host) bench_host_init ;;
			system) BENCH_SNAP_READER=; bench_snap gate "$BENCH_TMP/g" ;;
			reader) bench_snap gate "$BENCH_TMP/g" ;;
			freqinit) BENCH_FREQ_PROBE=; bench_freq_init ;;
			freqdump) bench_freq_dump "$BENCH_TMP/d" ;;
			freqwindow) BENCH_FREQ_BIN=$BENCH_FREQ_PROBE; bench_freq_window "$3" "$3" freq ;;
			notop | neither) BENCH_SNAP_READER=; bench_snap gate "$BENCH_TMP/g"; cat "$BENCH_TMP/g" ;;
			esac
			exit 0' sh "$R" "$_c" "${E:?}/f.a" > "${E:?}/r.out" 2> "${E:?}/r.err" || _st=$?
		if [ "$_c" = neither ]; then
			[ "$_st" -eq 0 ] && [ "$(tr '\n' '|' < "${E:?}/r.out")" = 'cpu.busy=unknown|gpu.device=unknown|' ] && ! grep -q '^supervise: ' "${E:?}/r.err" ||
				bad "sv path: the system snapshot with no top or ioreg and a refused supervisor exited $_st, not 0 with unknown readings: [$(tr '\n' '|' < "${E:?}/r.out")] [$(tr '\n' '|' < "${E:?}/r.err")]"
			continue
		fi
		[ "$_st" -eq 2 ] || bad "sv path: $_c with a refused supervisor exited $_st, not 2: $(tr '\n' ' ' < "${E:?}/r.err")"
		grep -qx 'supervise: SUPERVISE_CACHE is not an absolute path' "${E:?}/r.err" &&
			grep -qx 'bench: cannot build the process supervisor' "${E:?}/r.err" ||
			bad "sv path: $_c with a refused supervisor did not say why: [$(tr '\n' '|' < "${E:?}/r.err")]"
	done
}

t_case() {
	fresh case
	_base='adapter=null\nruns=3\nmetric=ms\nabs_tol=0.5\nrel_tol=0.02\n'
	_good='adapter=null|metric=ms|abs_tol=0.5|rel_tol=0.02'
	for _bad in "$_good|runs=3|colour=red" "$_good|runs=3|runs=4" "$_good|runs=0" "$_good|runs=x" \
		"$_good|runs=3|better=sideways" "$_good|runs=3|accept=5" "$_good|runs=3|Runs=3" \
		"$_good|runs=3|no equals sign" "$_good" 'adapter=null|metric=ms|abs_tol=-1|rel_tol=0|runs=1' \
		'adapter=../x|metric=ms|abs_tol=0|rel_tol=0|runs=1'; do
		printf '%s\n' "$_bad" | tr '|' '\n' > "${E:?}/bad.case"
		_st=0
		B case "${E:?}/bad.case" > /dev/null 2> "${E:?}/err" || _st=$?
		[ "$_st" -eq 2 ] || bad "case: '$_bad' was not refused (status $_st)"
	done
	printf '%s|runs=3|colour=red\n' "$_good" | tr '|' '\n' > "${E:?}/bad.case"
	B case "${E:?}/bad.case" > /dev/null 2> "${E:?}/err" || true
	grep -q 'unknown key colour' "${E:?}/err" || bad "case: an unknown key is not named"
	# Values are data: nothing in them runs.
	{ printf '%b' "$_base"; printf 'description=$(touch %s/pwned) `touch %s/pwned2`\nsettings=;touch %s/pwned3\n' "$E" "$E" "$E"; } > "${E:?}/data.case"
	B case "${E:?}/data.case" > "${E:?}/data.out" || bad "case: a case with shell text in its values was refused"
	[ ! -e "${E:?}/pwned" ] && [ ! -e "${E:?}/pwned2" ] && [ ! -e "${E:?}/pwned3" ] || bad "case: a value was evaluated"
	# The hash is of the normalised content.
	printf '# a comment\nadapter = null\n\nrel_tol=0.02\n  metric=ms\nruns=3\nabs_tol=0.5   \n' > "${E:?}/n1.case"
	printf 'adapter=null\nruns=3\nmetric=ms\nabs_tol=0.5\nrel_tol=0.02\n' > "${E:?}/n2.case"
	printf 'adapter=null\nruns=3\nmetric=ms\nabs_tol=0.6\nrel_tol=0.02\n' > "${E:?}/n3.case"
	_h1=$(B case "${E:?}/n1.case" | sed -n '1s/.* hash=//p')
	_h2=$(B case "${E:?}/n2.case" | sed -n '1s/.* hash=//p')
	_h3=$(B case "${E:?}/n3.case" | sed -n '1s/.* hash=//p')
	printf '%s\n' "$_h1" | grep -Eq '^c-[0-9a-f]{12}$' || bad "case: the hash is not c- and 12 hex digits"
	[ "$_h1" = "$_h2" ] || bad "case: comments, blanks or key order changed the hash"
	[ "$_h1" != "$_h3" ] || bad "case: a changed value kept the hash"
	B case null-sleep > /dev/null || bad "case: the null-sleep case is refused"
	_st=0
	printf '%b' "$_base" > "${E:?}/noext"
	B case "${E:?}/noext" > /dev/null 2>&1 || _st=$?
	[ "$_st" -eq 2 ] || bad "case: a case file not named .case was not refused"
	[ "$fails" -eq 0 ]
}

# t_cases: the list has every case file and what it says it is, a file that
# cannot be read ends it, and the error for a case that is not there says how
# to list the cases and how to add one (TASK373).
t_cases() {
	fresh cases
	cp -R "$R" "${E:?}/b"
	printf '  description =  spaced out\n' > "${E:?}/b/cases/odd.case"
	printf '# description=not this\n' > "${E:?}/b/cases/bare.case"
	sh "${E:?}/b/bench.sh" cases > "${E:?}/list" || bad "cases: the list failed"
	(cd "${E:?}/b/cases" && ls) | sed -n 's/\.case$//p' | sort > "${E:?}/names"
	awk '{ print $1 }' "${E:?}/list" | sort | cmp -s - "${E:?}/names" || bad "cases: the list is not the case files, a line each"
	for _w in 'null-sleep +sleeps and reports the values below; measures nothing' 'odd +spaced out' 'bare +\(no description\)'; do
		grep -Eqx "$_w" "${E:?}/list" || bad "cases: no line '$_w'"
	done
	ln -s nowhere "${E:?}/b/cases/gone.case"
	_st=0
	sh "${E:?}/b/bench.sh" cases > /dev/null 2> "${E:?}/err" || _st=$?
	[ "$_st" -eq 2 ] && grep -q 'cannot read the case file .*/gone.case' "${E:?}/err" || bad "cases: a file that cannot be read did not end the list (status $_st)"
	_st=0
	B case no-such-case > /dev/null 2> "${E:?}/err" || _st=$?
	[ "$_st" -eq 2 ] || bad "cases: a case that is not there was not refused (status $_st)"
	for _w in 'the case no-such-case' 'bench.sh cases lists' 'to add one, write scripts/bench/cases/<name>.case'; do
		grep -qF "$_w" "${E:?}/err" || bad "cases: the error for a case that is not there does not say '$_w'"
	done
	[ "$fails" -eq 0 ]
}

t_stats() {
	fresh stats
	_chk() {
		_g=$(printf '%b' "$1" | B stats) || _g="status $?"
		[ "$_g" = "$2" ] || bad "stats: '$1' gave '$_g', wanted '$2'"
	}
	_chk '7\n' 'n=1 median=7 p90=7 min=7 max=7'
	_chk '3\n1\n2\n' 'n=3 median=2 p90=3 min=1 max=3'
	_chk '4\n1\n3\n2\n' 'n=4 median=2.5 p90=4 min=1 max=4'
	_chk '10\n9\n8\n7\n6\n5\n4\n3\n2\n1\n' 'n=10 median=5.5 p90=9 min=1 max=10'
	_chk '6\n11\n1\n10\n2\n9\n3\n8\n4\n7\n5\n' 'n=11 median=6 p90=10 min=1 max=11'
	_chk '10.75\n10.25\n' 'n=2 median=10.5 p90=10.75 min=10.25 max=10.75'
	_chk '-1\n-3\n' 'n=2 median=-2 p90=-1 min=-3 max=-1'
	_chk '0.33333\n2\n' 'n=2 median=1.1667 p90=2 min=0.3333 max=2'
	for _x in 'x\n' '' '1e3\n' '1,5\n'; do
		_st=0
		printf '%b' "$_x" | B stats > /dev/null 2>&1 || _st=$?
		[ "$_st" -eq 2 ] || bad "stats: '$_x' was not refused (status $_st)"
	done
	[ "$fails" -eq 0 ]
}

# store_setup: the host token, the inputs and the case hash the tests expect.
store_setup() {
	cd "${repo:?}" || exit 1
	fast_profiler
	# the real tree gives the same four to every case: asked once (PERF8)
	if [ "$R" = "$REAL" ] && [ -f "${tmp:?}/setup" ]; then
		read -r TOK IA IC CH < "${tmp:?}/setup"
		return 0
	fi
	TOK=$(B host | sed -n 1p)
	IA=$(B inputs "$cA" null-sleep)
	IC=$(B inputs "$cC" null-sleep)
	CH=$(B case null-sleep | sed -n '1s/.* hash=//p')
	[ "$R" != "$REAL" ] || printf '%s\n' "$TOK $IA $IC $CH" > "${tmp:?}/setup"
}

# t_record: the record line that the runner prints is the one that
# scripts/card-acceptance.sh reads (TASK399), in a tree whose null-sleep asks
# for Game Mode, so that every field counts. The stand-ins read the host here:
# the line is refused for that alone, accepted with the real word, and refused
# with any field under another name.
record_asked() {
	printf '## Acceptance criteria\n- [x] measured (bench: null-sleep)\n  %s\n' "$1" > "${E:?}/card"
	_st=0
	_o=$(sh "${_t:?}/card-acceptance.sh" check "${E:?}/card" 2>&1) || _st=$?
}
t_record() {
	fresh record
	store_setup
	_t=${E:?}/tree/scripts
	mkdir -p "$_t" && cp -R "$R" "$_t/bench" && cp "$ACCEPT" "$_t/card-acceptance.sh" || bad "record: cannot make the tree"
	sed 's/^settings=.*/& game_mode=1/' "$R/cases/null-sleep.case" > "$_t/bench/cases/null-sleep.case"
	sh "$_t/bench/bench.sh" baseline put null-sleep "$cA" > /dev/null 2> "${E:?}/err" || bad "record: baseline put failed: $(cat "${E:?}/err")"
	sh "$_t/bench/bench.sh" baseline runs null-sleep "$cA" > "${E:?}/runs" || bad "record: baseline runs found nothing"
	while IFS= read -r _f; do echo pre.game_mode=on >> "$_f"; done < "${E:?}/runs"
	_l=$(sh "$_t/bench/bench.sh" baseline get null-sleep "$cA" | grep '^record ') || bad "record: baseline get printed no record"
	record_asked "$_l"
	[ "$_st" -eq 1 ] && [ "$_o" = 'line 2: - [x] measured (bench: null-sleep) -- ticked, but its record of null-sleep says source=stub: a stand-in read the host' ] ||
		bad "record: the line the runner printed is not refused for its stub alone (status $_st): $_o"
	_l=$(printf '%s\n' "$_l" | sed 's/ source=stub$/ source=system/')
	record_asked "$_l"
	[ "$_st" -eq 0 ] || bad "record: the line of a real run is refused: $_o"
	_n=0
	for _f in $(printf '%s\n' "$_l" | tr ' ' '\n' | sed -n 's/=.*//p'); do
		_n=$((_n + 1))
		record_asked "$(printf '%s\n' "$_l" | sed "s/ $_f=/ ${_f}_x=/")"
		[ "$_st" -eq 1 ] || bad "record: the line with $_f renamed is accepted (status $_st)"
	done
	[ "$_n" -eq 9 ] || bad "record: $_n fields were renamed, not 9"
	[ "$fails" -eq 0 ]
}

t_store() {
	fresh store
	store_setup
	mkdir "${E:?}/home"
	_st=0
	_out=$(env HOME="${E:?}/home" BENCH_STORE= XDG_CACHE_HOME= BENCH_NULL_VALUES=10,12,11 sh "$R/bench.sh" baseline put null-sleep "$cA" 2> "${E:?}/err") || _st=$?
	[ "$_st" -eq 0 ] || bad "store: baseline put failed (status $_st): $(cat "${E:?}/err")"
	_want="baseline=stored case=null-sleep inputs=$IA host=$TOK runs=3
metric=frames n=3 median=3 p90=3 min=3 max=3
metric=ms n=3 median=11 p90=12 min=10 max=12
record case=null-sleep case_hash=$CH commit=$cA runs=3 metric=ms median=11 quiet=yes game_mode=none source=stub"
	[ "$_out" = "$_want" ] || bad "store: put printed: $_out"
	_d=${E:?}/home/.cache/zzqrepo-bench/$TOK/$IA/null-sleep/$CH
	[ "$(ls "${_d:?}/set-1" | grep -c '^r-.*\.run$')" -eq 3 ] || bad "store: not three run files in <store>/<host>/<inputs>/<case>/<case-hash>/set-1/ under \$HOME/.cache/<repo>-bench"
	ls -a "${_d:?}" "${_d:?}/set-1" | grep -q '^\.tmp\.' && bad "store: a temporary file or staging directory was left"
	_want="case case_hash commit inputs host class hash kind index start load.before load.after quiet quiet.reason gpu.after.settle gate.wait snap.source"
	for _k in $SNAP_KEYS; do _want="$_want snap.before.$_k"; done
	for _k in $SNAP_KEYS; do _want="$_want snap.after.$_k"; done
	_want="$_want freq.source freq.gpu.mhz freq.gpu.top freq.gpu.active freq.gpu.max prewarm.target prewarm.seconds prewarm.runs prewarm.stop prewarm.freq prewarm.freq.reason pre.null metric.ms metric.frames "
	for _f in "${_d:?}"/set-1/r-*.run; do
		_keys=$(sed 's/=.*//' "$_f" | tr '\n' ' ')
		[ "$_keys" = "$_want" ] || bad "store: a run file has the keys: $_keys"
		for _l in quiet=yes quiet.reason=none snap.source=stub freq.source=stub snap.before.gpu.device=0 snap.after.top.5='1.0 zzqproc5' freq.gpu.mhz=1000 \
			prewarm.target=0 prewarm.stop=none prewarm.freq=unavailable prewarm.freq.reason=no-prewarm; do
			grep -qx "$_l" "$_f" || bad "store: a run file has no line $_l"
		done
		grep -qx "commit=$cA" "$_f" || bad "store: a run file does not name its commit"
	done
	BENCH_STORE=${E:?}/home/.cache/zzqrepo-bench
	export BENCH_STORE
	B baseline get null-sleep "$cA" > "${E:?}/get" || bad "store: baseline get found nothing"
	[ "$(sed -n 1p "${E:?}/get")" = "baseline=present case=null-sleep inputs=$IA host=$TOK runs=3" ] || bad "store: get printed: $(sed -n 1p "${E:?}/get")"
	grep -qx 'metric=ms n=3 median=11 p90=12 min=10 max=12' "${E:?}/get" || bad "store: get gave other statistics"
	for _f in "${_d:?}"/set-1/r-*.run; do echo pre.game_mode=on >> "$_f"; done
	B baseline get null-sleep "$cA" | grep '^record .* median=11 quiet=yes game_mode=on source=stub$' > /dev/null || bad "store: the record does not say the runs' pre.game_mode"
	B baseline runs null-sleep "$cA" > "${E:?}/runs" || bad "store: baseline runs found nothing"
	for _k in 1 2 3; do printf '%s\n' "${_d:?}"/set-1/r-*-"$_k".run; done | cmp -s - "${E:?}/runs" || bad "store: baseline runs printed: $(cat "${E:?}/runs")"
	_st=0
	B baseline runs null-sleep "$cC" > "${E:?}/runs" 2>&1 || _st=$?
	[ "$_st" -eq 1 ] && [ ! -s "${E:?}/runs" ] || bad "store: baseline runs with no baseline: status $_st: $(cat "${E:?}/runs")"
	B baseline get null-sleep "$cB" > /dev/null || bad "store: the documentation-only commit does not share the baseline"
	_st=0
	B baseline get null-sleep "$cC" > "${E:?}/get" || _st=$?
	[ "$_st" -eq 1 ] && grep -q '^baseline=none' "${E:?}/get" || bad "store: get of a commit with no baseline did not say none and exit 1"
	_st=0
	B baseline put null-sleep "$cA" > /dev/null 2>&1 || _st=$?
	[ "$_st" -eq 1 ] || bad "store: a second put without --replace was not refused"
	# Reads take only r-*.run files of set-<number> directories: not a
	# temporary file, another .run name, a staging directory or another set
	# name, each of which would change the runs or the statistics.
	for _p in set-1/.tmp.r-zzq.run set-1/zzq.run .tmp.999/r-zzq-1.run set-x/r-zzq-1.run set-/r-zzq-1.run; do
		mkdir -p "${_d:?}/${_p%/*}" && printf 'metric.ms=999\n' > "${_d:?}/$_p" || bad "store: cannot plant $_p"
	done
	B baseline get null-sleep "$cA" > "${E:?}/get" || true
	grep -qx 'metric=ms n=3 median=11 p90=12 min=10 max=12' "${E:?}/get" && grep -q 'runs=3$' "${E:?}/get" || bad "store: a read took a file that is not a run of the live set: $(tr '\n' ' ' < "${E:?}/get")"
	rm -rf "${_d:?}/set-1/.tmp.r-zzq.run" "${_d:?}/set-1/zzq.run" "${_d:?}/.tmp.999" "${_d:?}/set-x" "${_d:?}/set-"
	# A store is all or nothing: a failed copy of the second run, or a
	# failed rename of the set into place, leaves the old baseline live and
	# no staging directory.
	mkdir "${E:?}/shim"
	printf '#!/bin/sh\nfor a; do l=$a; done\ncase $l in *.run | */set-*) exit 1 ;; esac\nexec /bin/mv "$@"\n' > "${E:?}/shim/mv"
	mkdir "${E:?}/cpshim"
	printf '#!/bin/sh\nc=%s\nfor a; do l=$a; done\ncase $l in */.tmp.*.run) n=$(($(cat "$c" 2> /dev/null || echo 0) + 1)); echo "$n" > "$c"; [ "$n" -ne 2 ] || exit 1 ;; esac\nexec /bin/cp "$@"\n' "${E:?}/cpshim/count" > "${E:?}/cpshim/cp"
	chmod +x "${E:?}/shim/mv" "${E:?}/cpshim/cp"
	for _sh in cpshim shim; do
		_st=0
		env PATH="${E:?}/$_sh:$PATH" BENCH_NULL_VALUES=20 sh "$R/bench.sh" baseline put --replace null-sleep "$cA" > /dev/null 2>&1 || _st=$?
		[ "$_st" -eq 2 ] || bad "store: a --replace whose store failed ($_sh) exited $_st, not 2"
		B baseline get null-sleep "$cA" > "${E:?}/get" || true
		grep -qx 'metric=ms n=3 median=11 p90=12 min=10 max=12' "${E:?}/get" && grep -q 'runs=3$' "${E:?}/get" || bad "store: a failed --replace ($_sh) did not leave the old baseline live: $(tr '\n' ' ' < "${E:?}/get")"
		ls -a "${_d:?}" | grep -q '^\.tmp\.' && bad "store: a failed store ($_sh) left its staging directory"
	done
	[ "$(cat "${E:?}/cpshim/count")" -ge 2 ] || bad "store: the copy shim never failed a copy"
	_st=0
	env PATH="${E:?}/shim:$PATH" sh "$R/bench.sh" baseline put null-sleep "$cC" > /dev/null 2>&1 || _st=$?
	[ "$_st" -ne 0 ] || bad "store: a put whose rename failed succeeded"
	_st=0
	B baseline get null-sleep "$cC" > /dev/null || _st=$?
	[ "$_st" -eq 1 ] || bad "store: a failed rename left a readable run"
	# A preflight refusal stores nothing.
	_st=0
	env BENCH_NULL_REFUSE=1 sh "$R/bench.sh" baseline put null-sleep "$cC" > /dev/null 2>&1 || _st=$?
	[ "$_st" -eq 3 ] || bad "store: a preflight refusal did not exit 3 (got $_st)"
	_st=0
	B baseline get null-sleep "$cC" > /dev/null || _st=$?
	[ "$_st" -eq 1 ] || bad "store: a refused run was stored"
	# The wall-time bound stops a run that outlives it; a case without a
	# wall gets the default (600 s).
	sed 's/^settings=.*/settings=sleep=30 values=1/; s/^wall=.*/wall=1/; s/^warmup=.*/warmup=0/' "$R/cases/null-sleep.case" > "${E:?}/slow.case"
	_st=0
	env BENCH_STORE="${E:?}/slowstore" sh "$R/bench.sh" baseline put "${E:?}/slow.case" "$cA" > /dev/null 2>&1 || _st=$?
	[ "$_st" -eq 3 ] || bad "store: a run over its wall time did not exit 3 (got $_st)"
	grep -v '^wall=' "$R/cases/null-sleep.case" | sed 's/^runs=.*/runs=1/; s/^warmup=.*/warmup=0/' > "${E:?}/nowall.case"
	_st=0
	env BENCH_STORE="${E:?}/nowallstore" sh "$R/bench.sh" baseline put "${E:?}/nowall.case" "$cA" > /dev/null 2> "${E:?}/err" || _st=$?
	[ "$_st" -eq 0 ] || bad "store: a case without wall= failed (status $_st): $(cat "${E:?}/err")"
	# A case name at the cap (58) measures under the lock (bench.<case> is a
	# label of 64); one longer is refused.
	_n58=$(awk 'BEGIN { while (n++ < 58) printf "c"; print "" }')
	sed 's/^runs=.*/runs=1/; s/^warmup=.*/warmup=0/' "$R/cases/null-sleep.case" > "${E:?}/$_n58.case"
	cp "${E:?}/$_n58.case" "${E:?}/${_n58}d.case"
	_st=0
	env BENCH_STORE="${E:?}/longstore" sh "$R/bench.sh" baseline put "${E:?}/$_n58.case" "$cA" > /dev/null 2> "${E:?}/err" || _st=$?
	[ "$_st" -eq 0 ] || bad "store: a case name of 58 characters could not be measured (status $_st): $(cat "${E:?}/err")"
	_st=0
	B case "${E:?}/${_n58}d.case" > /dev/null 2>&1 || _st=$?
	[ "$_st" -eq 2 ] || bad "store: a case name of 59 characters was not refused (status $_st)"
	# --replace makes a new set live and keeps the old one as it was; the
	# live set is the highest number (set-10 after set-9, not set-9).
	env BENCH_NULL_VALUES=20 sh "$R/bench.sh" baseline put --replace null-sleep "$cA" > "${E:?}/rep" || bad "store: put --replace failed"
	grep -qx 'superseded=set-1' "${E:?}/rep" || bad "store: --replace did not name the set it superseded"
	B baseline get null-sleep "$cA" | grep -x 'metric=ms n=3 median=20 p90=20 min=20 max=20' > /dev/null || bad "store: --replace did not store the new runs"
	[ "$(ls "${_d:?}/set-1" | grep -c '^r-.*\.run$')" -eq 3 ] || bad "store: set-1 does not keep the three superseded runs"
	[ "$(ls "${_d:?}/set-2" | grep -c '^r-.*\.run$')" -eq 3 ] || bad "store: set-2 does not hold the three new runs"
	cp -R "${_d:?}/set-1" "${_d:?}/set-9" || bad "store: cannot copy set-1 to set-9"
	env BENCH_NULL_VALUES=30 sh "$R/bench.sh" baseline put --replace null-sleep "$cA" > /dev/null || bad "store: put --replace after set-9 failed"
	[ -d "${_d:?}/set-10" ] || bad "store: the set after set-9 is not set-10"
	B baseline get null-sleep "$cA" | grep -x 'metric=ms n=3 median=30 p90=30 min=30 max=30' > /dev/null || bad "store: the live set is not the highest number (set-10)"
	# The runs of a set are listed oldest first, by number (2 before 10).
	(
		BENCH_ROOT=$R
		. "$R/core/common.sh"
		. "$R/core/store.sh"
		mkdir "${E:?}/order"
		for _k in 10 2 1; do : > "${E:?}/order/r-20260101T000000Z-7-$_k.run"; done
		_o=$(bench_store_runs "${E:?}/order" | sed 's/.*-//' | tr '\n' ' ')
		[ "$_o" = "1.run 2.run 10.run " ] || { echo "$me: store: the runs are listed as $_o"; exit 1; }
	) || bad "store: the runs of a set are not listed oldest first"
	[ "$fails" -eq 0 ]
}

t_drift() {
	fresh drift
	store_setup
	env BENCH_NULL_VALUES=10,12,11 sh "$R/bench.sh" baseline put null-sleep "$cA" > /dev/null || bad "drift: baseline put failed"
	_d=$BENCH_STORE/$TOK/$IA/null-sleep/$CH
	_runs=$(ls "${_d:?}"/set-*)
	# t = max(0.5, 0.02 * 11) = 0.5, so the range is [9.5, 12.5].
	for _x in 12.3:12.3 12.5:12.5 9.5:9.5; do
		_st=0
		_out=$(env BENCH_NULL_VALUES="${_x%%:*}" sh "$R/bench.sh" drift null-sleep "$cA" 2> "${E:?}/err") || _st=$?
		[ "$_st" -eq 0 ] || bad "drift: status $_st for ${_x%%:*}"
		[ "$_out" = "drift=inside value=${_x#*:} lo=9.5 hi=12.5 t=0.5 median=11 runs=3 metric=ms quiet=yes source=stub baseline.quiet=yes baseline.source=stub" ] || bad "drift: ${_x%%:*} gave: $_out"
	done
	[ "$(ls "${_d:?}"/set-*)" = "$_runs" ] || bad "drift: a run inside the range changed the baseline"
	[ "$(ls "${_d:?}/drift" | grep -c '^r-.*\.run$')" -eq 3 ] || bad "drift: the drift runs are not kept in drift/"
	_out=$(env BENCH_NULL_VALUES=12.51 sh "$R/bench.sh" drift null-sleep "$cA" 2> "${E:?}/err") || bad "drift: an outside run failed"
	printf '%s\n' "$_out" | grep -qx 'drift=outside value=12.51 lo=9.5 hi=12.5 t=0.5 median=11 runs=3 metric=ms quiet=yes source=stub baseline.quiet=yes baseline.source=stub' || bad "drift: 12.51 gave: $(printf '%s\n' "$_out" | sed -n 1p)"
	printf '%s\n' "$_out" | grep -qx "baseline=replaced case=null-sleep inputs=$IA runs=3" || bad "drift: an outside run did not replace the baseline"
	B baseline get null-sleep "$cA" | grep -x 'metric=ms n=3 median=12.51 p90=12.51 min=12.51 max=12.51' > /dev/null || bad "drift: the new baseline is not the re-measured one"
	[ "$(ls "${_d:?}/set-1" | grep -c '^r-.*\.run$')" -eq 3 ] && [ -d "${_d:?}/set-2" ] || bad "drift: the old baseline is not kept as set-1 beside the new set-2"
	# The relative term: t = max(0, 0.1 * 11) = 1.1, so the range is [8.9, 13.1].
	sed 's/^abs_tol=.*/abs_tol=0/; s/^rel_tol=.*/rel_tol=0.1/' "$R/cases/null-sleep.case" > "${E:?}/rel.case"
	env BENCH_NULL_VALUES=10,12,11 sh "$R/bench.sh" baseline put "${E:?}/rel.case" "$cA" > /dev/null || bad "drift: put of the relative case failed"
	_out=$(env BENCH_NULL_VALUES=13.1 sh "$R/bench.sh" drift "${E:?}/rel.case" "$cA")
	[ "$_out" = 'drift=inside value=13.1 lo=8.9 hi=13.1 t=1.1 median=11 runs=3 metric=ms quiet=yes source=stub baseline.quiet=yes baseline.source=stub' ] || bad "drift: 13.1 (relative) gave: $_out"
	_out=$(env BENCH_NULL_VALUES=8.8 sh "$R/bench.sh" drift "${E:?}/rel.case" "$cA" | sed -n 1p)
	[ "$_out" = 'drift=outside value=8.8 lo=8.9 hi=13.1 t=1.1 median=11 runs=3 metric=ms quiet=yes source=stub baseline.quiet=yes baseline.source=stub' ] || bad "drift: 8.8 (relative) gave: $_out"
	_st=0
	B drift null-sleep "$cC" > /dev/null 2>&1 || _st=$?
	[ "$_st" -eq 1 ] || bad "drift: no baseline did not exit 1"
	[ "$fails" -eq 0 ]
}

t_compare() {
	fresh compare
	store_setup
	_cls=$(B host | sed -n 2p)
	env BENCH_NULL_VALUES=10,12,11 sh "$R/bench.sh" baseline put null-sleep "$cA" > /dev/null || bad "compare: put A failed"
	env BENCH_NULL_VALUES=9,9.5,8.5 sh "$R/bench.sh" baseline put null-sleep "$cC" > /dev/null || bad "compare: put C failed"
	_st=0
	B compare null-sleep --before "$cA" --after "$cC" > "${E:?}/out" || _st=$?
	[ "$_st" -eq 0 ] || bad "compare: a passing verdict exited $_st"
	{
		printf 'compare case=null-sleep host=%s class=%s\n' "$TOK" "$_cls"
		printf 'before=%s inputs=%s\nafter=%s inputs=%s\n' "$cA" "$IA" "$cC" "$IC"
		printf 'quiet before=yes after=yes\nsource before=stub after=stub\n'
		printf '%-16s %-6s %4s %12s %12s %12s %12s\n' metric side runs median p90 min max
		printf '%-16s %-6s %4s %12s %12s %12s %12s\n' frames before 3 3 3 3 3
		printf '%-16s %-6s %4s %12s %12s %12s %12s\n' frames after 3 3 3 3 3
		printf '%-16s %-6s %4s %12s %12s %12s %12s\n' ms before 3 11 12 10 12
		printf '%-16s %-6s %4s %12s %12s %12s %12s\n' ms after 3 9 9.5 8.5 9.5
		printf 'verdict=pass metric=ms better=lower before=11 after=9 change=-18.18%% accept=5%%\n'
	} > "${E:?}/want"
	cmp -s "${E:?}/want" "${E:?}/out" || bad "compare: the table differs: $(diff "${E:?}/want" "${E:?}/out" | sed -n '2,6p' | tr '\n' '|')"
	_st=0
	B compare null-sleep --after "$cA" --before "$cC" > "${E:?}/out" || _st=$?
	[ "$_st" -eq 1 ] || bad "compare: a failing verdict exited $_st"
	grep -qx 'verdict=fail metric=ms better=lower before=9 after=11 change=+22.22% accept=5%' "${E:?}/out" || bad "compare: the failing verdict line is: $(sed -n '$p' "${E:?}/out")"
	B compare null-sleep --before "$cA" --after "$cB" > "${E:?}/out" 2>&1 || true
	grep -qx 'note=the two commits have the same inputs, so one baseline' "${E:?}/out" || bad "compare: same inputs are not noted"
	grep -v '^accept=' "$R/cases/null-sleep.case" | sed 's/^runs=.*/runs=1/; s/^warmup=.*/warmup=0/' > "${E:?}/noacc.case"
	env BENCH_NULL_VALUES=10 sh "$R/bench.sh" baseline put "${E:?}/noacc.case" "$cA" > /dev/null || bad "compare: put of the no-acceptance case failed"
	env BENCH_NULL_VALUES=9 sh "$R/bench.sh" baseline put "${E:?}/noacc.case" "$cC" > /dev/null || bad "compare: put of the no-acceptance case failed"
	_st=0
	B compare "${E:?}/noacc.case" --before "$cA" --after "$cC" > "${E:?}/out" || _st=$?
	[ "$_st" -eq 0 ] || bad "compare: without an acceptance it exited $_st"
	grep -q '^verdict=' "${E:?}/out" && bad "compare: a verdict without an acceptance"
	grep -q "^ms  *after  *1  *9 " "${E:?}/out" || bad "compare: the no-acceptance table is wrong"
	_st=0
	B compare null-sleep --before "$cA" --after "$cD" > /dev/null 2>&1 || _st=$?
	[ "$_st" -eq 1 ] || bad "compare: a side without a baseline did not exit 1"
	[ "$fails" -eq 0 ]
}

# ---- TASK166: the quiet evidence. ------------------------------------------

# A copy of the null case with <sed expression> applied, as E/<name>.case.
qcase() {
	sed "$2" "$R/cases/null-sleep.case" > "${E:?}/$1.case"
}

t_quiet_case() {
	fresh qcase
	for _l in prewarm=x prewarm=1.5 gate_gpu=101 gate_cpu=-1 gate_hold=x gate_wait=2.5 gate_settle=2.5 gate_settle=1234567890; do
		printf '%s\n' "$_l" | cat "$R/cases/null-sleep.case" - | grep -v "^${_l%%=*}=0\$" > "${E:?}/bad.case"
		_st=0
		B case "${E:?}/bad.case" > /dev/null 2>&1 || _st=$?
		[ "$_st" -eq 2 ] || bad "case: $_l was not refused (status $_st)"
	done
	qcase ok 's/^gate_hold=.*/gate_hold=2/'
	printf 'gate_gpu=100\ngate_cpu=0\ngate_wait=5\n' >> "${E:?}/ok.case"
	B case "${E:?}/ok.case" > /dev/null || bad "case: the gate keys at their bounds were refused"
	[ "$fails" -eq 0 ]
}

# t_put_refused (TASK258 slice 3b-2, the plan's refusal case): a baseline
# put measured under lock run --quiet, a timing grant (the put passes
# through it), whose quiet check reports quiet=no, stores nothing. Its
# mutant, not-quiet-says-quiet, makes not_quiet say every run was quiet.
t_put_refused() {
	fresh putref
	store_setup
	qcase g 's/^runs=.*/runs=1/; s/^warmup=.*/warmup=0/'
	printf 'gate_wait=1\n' >> "${E:?}/g.case"
	printf '50\n' > "${STUB:?}/gpu.gate"
	_st=0
	B lock run --quiet outer -- sh "$R/bench.sh" baseline put "${E:?}/g.case" "$cA" > /dev/null 2> "${E:?}/err" || _st=$?
	[ "$_st" -eq 1 ] || bad "put-refused: a put under a timing grant whose run was not quiet was not refused (status $_st): $(cat "${E:?}/err")"
	grep -q 'run 1 was not quiet (quiet.reason=gate)' "${E:?}/err" || bad "put-refused: the refusal does not name the run: $(cat "${E:?}/err")"
	_st=0
	B baseline get "${E:?}/g.case" "$cA" > /dev/null 2>&1 || _st=$?
	[ "$_st" -eq 1 ] || bad "put-refused: a set that was not quiet was stored"
	grep -Eq ' granted label=outer needs=timing ' "${E:?}/state/lock.log" || bad "put-refused: the put did not run under a timing grant: $(tr '\n' '|' < "${E:?}/state/lock.log")"
	[ "$(grep -c ' granted ' "${E:?}/state/lock.log")" -eq 1 ] || bad "put-refused: the put did not pass through its holder's grant: $(tr '\n' '|' < "${E:?}/state/lock.log")"
	grep -Eq '^gate [a-z]+ [0-9a-f]{16}$' "${STUB:?}/log" || bad "put-refused: the gate's reading ran under no hold: $(tr '\n' '|' < "${STUB:?}/log")"
	[ "$fails" -eq 0 ]
}

t_gate() {
	parts gate wait bound foreign flag
}
gate_wait() {
	store_setup
	# It waits: the GPU busy for three readings, then quiet; held 1 s.
	qcase g 's/^gate_hold=.*/gate_hold=1/; s/^runs=.*/runs=1/; s/^warmup=.*/warmup=0/'
	printf '50\n50\n50\n0\n' > "${STUB:?}/gpu.gate"
	B baseline put "${E:?}/g.case" "$cA" > /dev/null 2> "${E:?}/err" || bad "gate: a put that waited for a quiet host failed: $(cat "${E:?}/err")"
	_f=$(runfile g)
	[ -n "$_f" ] && grep -qx quiet=yes "$_f" || bad "gate: the run after the wait is not quiet=yes"
	_w=$(sed -n 's/^gate.wait=//p' "${_f:-/dev/null}")
	[ "${_w:-0}" -ge 1 ] || bad "gate: gate.wait=${_w:-none}, shorter than the hold"
	[ "$(cat "${STUB:?}/n.gate")" -ge 5 ] || bad "gate: $(cat "${STUB:?}/n.gate") readings; it did not wait out the busy ones"
}
# gate_case: the case of the parts after it: one run, gate_wait=2
gate_case() {
	store_setup
	qcase g 's/^runs=.*/runs=1/; s/^warmup=.*/warmup=0/'
	printf 'gate_wait=2\n' >> "${E:?}/g.case"
}
gate_bound() {
	# Its bound: never quiet, gate_wait=2; the run starts after about 2 s as
	# quiet=no (gate), and the put stores nothing.
	gate_case
	printf '50\n' > "${STUB:?}/gpu.gate"
	_t0=$(date +%s)
	start sh "$R/bench.sh" baseline put "${E:?}/g.case" "$cA" > /dev/null 2> "${E:?}/err"
	_st=0
	if wait_gone 30 "$BG"; then collect "$BG" || _st=$?; else
		ended 0 "$BG" || true
		bad "gate: the gate waited past its bound of 2 s"
	fi
	_t=$(($(date +%s) - _t0))
	[ "$_t" -ge 2 ] || bad "gate: the bounded wait took $_t s, under its 2"
	[ "$_st" -eq 1 ] || bad "gate: a set with a run outside the gate was not refused (status $_st)"
	grep -q 'run 1 was not quiet (quiet.reason=gate)' "${E:?}/err" || bad "gate: the refusal does not name the run and the gate: $(cat "${E:?}/err")"
	_st=0
	B baseline get "${E:?}/g.case" "$cA" > /dev/null || _st=$?
	[ "$_st" -eq 1 ] || bad "gate: a set that was not quiet was stored"
}
gate_foreign() {
	# Foreign GPU use in the snapshots, with the gate quiet: refused, both named.
	gate_case
	printf 'gate_settle=1\n' >> "${E:?}/g.case"
	printf '0\n50\n' > "${STUB:?}/gpu.gate"
	printf '50\n' > "${STUB:?}/gpu.snap"
	_st=0
	B baseline put "${E:?}/g.case" "$cA" > /dev/null 2> "${E:?}/err" || _st=$?
	[ "$_st" -eq 1 ] && grep -q 'quiet.reason=gpu.before,gpu.after)' "${E:?}/err" || bad "gate: GPU use in the snapshots was not refused (status $_st): $(cat "${E:?}/err")"
}
gate_flag() {
	# drift and compare print the flag.
	gate_case
	printf 'gate_settle=1\n' >> "${E:?}/g.case"
	B baseline put "${E:?}/g.case" "$cA" > /dev/null || bad "gate: a quiet put failed"
	B baseline put "${E:?}/g.case" "$cC" > /dev/null || bad "gate: a quiet put failed"
	rm -f "${STUB:?}"/n.*
	printf '0\n50\n' > "${STUB:?}/gpu.snap"
	printf '0\n50\n' > "${STUB:?}/gpu.gate"
	_st=0
	_out=$(B drift "${E:?}/g.case" "$cA" 2> "${E:?}/err") || _st=$?
	case $_out in
	*' quiet=no quiet.reason=gpu.after source=stub baseline.quiet=yes baseline.source=stub') ;;
	*) bad "drift: the line of a run that was not quiet is: $_out" ;;
	esac
	B compare "${E:?}/g.case" --before "$cA" --after "$cC" > "${E:?}/out" || true
	grep -qx 'quiet before=yes after=yes' "${E:?}/out" || bad "compare: no quiet line: $(tr '\n' '|' < "${E:?}/out")"
	for _f in $(ls "$BENCH_STORE"/*/"$IC"/g/*/set-*/r-*.run); do
		grep -v '^quiet' "$_f" > "$_f.x" && mv "$_f.x" "$_f"
	done
	B compare "${E:?}/g.case" --before "$cA" --after "$cC" > "${E:?}/out" || true
	grep -qx 'quiet before=yes after=unknown' "${E:?}/out" || bad "compare: a set without flags is not unknown: $(grep quiet "${E:?}/out")"
}

# The "after" side of the quiet flag waits for the driver's figure to settle
# (TASK166 round 2): a display-synced run keeps the GPU about 30 % busy, and the
# snapshot read at once after it still shows that. The stub's gpu.snap is the
# snapshots (before, after) and its gpu.gate the gate's reading, then the
# settle's; the case has gate_hold=0, so the gate passes on its first reading.
# The put runs with a sleep on PATH that records each nap's length in $E/naps
# and then naps (FIX126), so a case can read the naps the settle, or the
# gate (t_gate_poll), took instead of timing the put on a host that may be
# loaded.
settle_put() {
	# settle_put <before,after snapshot values> <gate readings, \n-separated> <extra case lines> [<poll>]
	fresh "${E##*/}" # the part's own, emptied
	store_setup
	qcase g 's/^runs=.*/runs=1/; s/^warmup=.*/warmup=0/'
	printf '%s\n' "$3" >> "${E:?}/g.case"
	printf '%s\n' "$1" > "${STUB:?}/gpu.snap"
	printf "$2" > "${STUB:?}/gpu.gate"
	mkdir -p "${E:?}/napbin"
	_sl=/bin/sleep
	[ -x "$_sl" ] || _sl=$(command -v sleep)
	printf '#!/bin/sh\nprintf "%%s\\n" "$1" >> "%s"\nexec "%s" "$@"\n' "${E:?}/naps" "$_sl" > "${E:?}/napbin/sleep"
	chmod +x "${E:?}/napbin/sleep"
	: > "${E:?}/naps"
	_t0=$(date +%s)
	_st=0
	# Bounded: a settle or gate wait without its bound would not end.
	BENCH_GATE_POLL=${4:-0.05}
	export BENCH_GATE_POLL
	start env PATH="${E:?}/napbin:$PATH" sh "$R/bench.sh" baseline put "${E:?}/g.case" "$cA" > /dev/null 2> "${E:?}/err"
	if wait_gone 40 "$BG"; then collect "$BG" || _st=$?; else
		ended 0 "$BG" || true
		_st=99
	fi
	_took=$(($(date +%s) - _t0))
}
t_settle() {
	parts settle fall stays unknown unknown2 atonce nap
}
settle_fall() {
	# No check here bounds the time a put takes (FIX126): a loaded host can
	# take seconds between two of the settle's readings, and a gate run once
	# took 5 s over an unknown reading that ends the settle at once. A
	# reading that falls, or an unknown one, ends the settle long before a
	# gate_settle of 60 s, and the put's own bound (40 s, settle_put) reaps
	# a settle that does not end. The count of readings (n.gate) and the naps
	# taken ($E/naps) say what the settle did. The one wall-clock check left
	# is a lower bound (it waited out gate_settle=2), which load only lengthens.
	# A reading that falls from 30 to 5: quiet, with a settle time; the at-once snapshot stays the record.
	settle_put '0
30' '0\n30\n30\n5\n' 'gate_settle=60'
	[ "$_st" -eq 0 ] || bad "settle: a reading that fell from 30 to 5 was refused (status $_st): $(cat "${E:?}/err")"
	_f=$(runfile g)
	grep -qx quiet=yes "${_f:-/dev/null}" || bad "settle: the settled run is not quiet=yes"
	grep -qx quiet.reason=none "${_f:-/dev/null}" || bad "settle: the settled run has a reason"
	grep -Eqx 'gpu.after.settle=[0-9]+' "${_f:-/dev/null}" || bad "settle: no settle time: $(grep settle "${_f:-/dev/null}")"
	grep -qx snap.after.gpu.device=30 "${_f:-/dev/null}" || bad "settle: the snapshot taken at once is not the record"
}
settle_stays() {
	# A reading that stays at 30: not quiet, gpu.after, unsettled; the wait is gate_settle.
	settle_put '0
30' '0\n30\n' 'gate_settle=2'
	[ "$_st" -eq 1 ] && grep -q 'quiet.reason=gpu.after)' "${E:?}/err" || bad "settle: a reading that stayed at 30 was not refused with gpu.after (status $_st): $(cat "${E:?}/err")"
	[ "$_took" -ge 2 ] || bad "settle: it did not wait out gate_settle=2 ($_took s)"
}
settle_unknown() {
	# An unknown reading: not quiet, at once or while settling.
	settle_put '0
unknown' '0\n5\n' 'gate_settle=60'
	[ "$_st" -eq 1 ] && grep -q 'quiet.reason=gpu.after)' "${E:?}/err" || bad "settle: an unknown reading was not refused (status $_st): $(cat "${E:?}/err")"
	[ "$(cat "${STUB:?}/n.gate")" -eq 1 ] || bad "settle: an unknown reading read the GPU $(cat "${STUB:?}/n.gate") times, the gate's alone is 1"
}
settle_unknown2() {
	settle_put '0
30' '0\nunknown\n5\n' 'gate_settle=60'
	[ "$_st" -eq 1 ] && grep -q 'quiet.reason=gpu.after)' "${E:?}/err" || bad "settle: an unknown reading while settling was not refused (status $_st)"
	[ "$(cat "${STUB:?}/n.gate")" -eq 2 ] || bad "settle: an unknown reading while settling did not end it: $(cat "${STUB:?}/n.gate") readings, the gate's and the unknown one are 2"
}
settle_atonce() {
	# gate_settle=0: today's judgment, at once, with no further reading.
	settle_put '0
30' '0\n5\n' 'gate_settle=0'
	[ "$_st" -eq 1 ] && grep -q 'quiet.reason=gpu.after)' "${E:?}/err" || bad "settle: gate_settle=0 did not judge at once (status $_st)"
	[ "$(cat "${STUB:?}/n.gate")" -eq 1 ] || bad "settle: gate_settle=0 read the GPU $(cat "${STUB:?}/n.gate") times, the gate's alone is 1"
}
settle_nap() {
	# Each wait is cut to the time left: a poll of 20 s with gate_settle=4 naps at most 4 s.
	settle_put '0
30' '0\n30\n' 'gate_settle=4' 20
	[ "$_st" -eq 1 ] || bad "settle: a reading that stayed at 30 with a poll of 20 s was not refused (status $_st)"
	awk '$1 > 4 { exit 1 }' "${E:?}/naps" || bad "settle: a poll of 20 s was not cut to the settle time of 4 s (naps: $(tr '\n' ' ' < "${E:?}/naps"))"
	grep -Eqx '[1-4]' "${E:?}/naps" || bad "settle: the poll of 20 s took no nap"
}

t_prewarm() {
	parts prewarm length thermal
}
prewarm_length() {
	store_setup
	# Its length: prewarm=2 of runs of 0.3 s, in the measured runs' hold.
	qcase p 's/^prewarm=.*/prewarm=2/; s/^settings=.*/settings=sleep=0.3 values=1/; s/^runs=.*/runs=1/; s/^warmup=.*/warmup=0/'
	B baseline put "${E:?}/p.case" "$cA" > /dev/null 2> "${E:?}/err" || bad "prewarm: the put failed: $(cat "${E:?}/err")"
	_f=$(runfile p)
	for _l in prewarm.target=2 prewarm.stop=time prewarm.freq.gpu.mhz=1000; do
		grep -qx "$_l" "${_f:-/dev/null}" || bad "prewarm: no line $_l"
	done
	_s=$(sed -n 's/^prewarm.seconds=//p' "${_f:-/dev/null}")
	_n=$(sed -n 's/^prewarm.runs=//p' "${_f:-/dev/null}")
	[ "${_s:-0}" -ge 2 ] || bad "prewarm: it ran ${_s:-none} s, under its 2"
	# At most 7 pieces of 0.3 s start in 2 s; a loaded host starts fewer (FIX441).
	[ "${_n:-0}" -ge 1 ] && [ "${_n:-0}" -le 7 ] || bad "prewarm: ${_n:-no} pieces of 0.3 s in 2 s, not 1 to 7"
	grep -q '^snap prewarm ' "${STUB:?}/log" || bad "prewarm: no snapshot was read in it"
	[ "$(awk '{ print $3 }' "${STUB:?}/log" | sort -u | grep -c -v '^none$')" -eq 1 ] && ! grep -q ' none$' "${STUB:?}/log" ||
		bad "prewarm: the pre-warm and the runs did not run in one lock hold: $(awk '{ print $2, $3 }' "${STUB:?}/log" | sort | uniq -c | tr '\n' '|')"
	# drift pre-warms too.
	B drift "${E:?}/p.case" "$cA" > /dev/null 2>&1 || bad "prewarm: the drift failed"
	grep -qx prewarm.stop=time "$(ls "$BENCH_STORE"/*/*/p/*/drift/r-*.run | sed -n 1p)" || bad "prewarm: the drift run did not pre-warm"
}
prewarm_thermal() {
	# Its thermal stop: a warning in the third snapshot of prewarm=30.
	store_setup
	qcase p 's/^prewarm=.*/prewarm=30/; s/^settings=.*/settings=sleep=0.2 values=1/; s/^runs=.*/runs=1/; s/^warmup=.*/warmup=0/'
	printf 'none\nnone\n3\n' > "${STUB:?}/thermal"
	B baseline put "${E:?}/p.case" "$cA" > /dev/null 2> "${E:?}/err" || bad "prewarm: the put after a thermal stop failed: $(cat "${E:?}/err")"
	_f=$(runfile p)
	grep -qx prewarm.stop=thermal "${_f:-/dev/null}" && grep -qx prewarm.runs=2 "${_f:-/dev/null}" || bad "prewarm: the thermal stop is not marked: $(grep '^prewarm' "${_f:-/dev/null}" | tr '\n' ' ')"
	grep -q 'the pre-warm stopped after .* a thermal warning' "${E:?}/err" || bad "prewarm: the stop is not said"
}

t_quiet_marker() {
	fresh marker
	_q=${BENCH_STATE:?}/quiet
	# Written before the command starts, with its fields; removed when it
	# exits, with 0 or another status.
	_now=$(date +%s)
	env BENCH_SESSION_ID=zzq-session.1 BENCH_QUIET_TTL=100 sh "$R/bench.sh" lock run --quiet zzqlabel -- \
		sh -c 'cat "$1" > "$2"; printf "%s\n" "$BENCH_LOCK_TOKEN" > "$2.tok"' x "$_q" "${E:?}/seen" || bad "marker: lock run --quiet failed"
	[ "$(sed 's/=.*//' "${E:?}/seen" 2> /dev/null | tr '\n' ' ')" = 'pid session label start expires hold token ' ] || bad "marker: its keys are: $(sed 's/=.*//' "${E:?}/seen" 2> /dev/null | tr '\n' ' ')"
	grep -qx session=zzq-session.1 "${E:?}/seen" && grep -qx label=zzqlabel "${E:?}/seen" || bad "marker: the session or label is wrong"
	grep -qx "hold=$(cat "${E:?}/seen.tok")" "${E:?}/seen" || bad "marker: hold is not the lock's token"
	_x=$(sed -n 's/^expires=//p' "${E:?}/seen")
	[ "${_x:-0}" -ge $((_now + 99)) ] && [ "${_x:-0}" -le $(($(date +%s) + 100)) ] || bad "marker: expires=$_x is not now plus BENCH_QUIET_TTL"
	[ ! -e "$_q" ] || bad "marker: left after the command exited 0"
	_st=0
	env CLAUDE_CODE_SESSION_ID='zzq bad' sh "$R/bench.sh" lock run --quiet zzq -- sh -c 'cp "$1" "$2"; exit 3' x "$_q" "${E:?}/seen" || _st=$?
	[ "$_st" -eq 3 ] || bad "marker: the command's status 3 came back as $_st"
	grep -qx session=none "${E:?}/seen" || bad "marker: a session id with a space was kept"
	[ ! -e "$_q" ] || bad "marker: left after the command exited 3"
	B lock run zzq -- sh -c '[ ! -e "$1" ]' x "$_q" || bad "marker: written without --quiet"
	# A stopped command (74, FIX239): the marker goes with the lock. Then
	# TERM or HUP to the lock shell of a running one.
	start env BENCH_STOP_GRACE=0 sh "$R/bench.sh" lock run --quiet zzqstop -- sh -c 'echo $$ > "$1"; kill -STOP $$' x "${E:?}/qstop.pid" > /dev/null 2>&1
	_h=$BG
	wait_file 30 "${E:?}/qstop.pid" || bad "marker: the stopped command never started"
	_sp=$(cat "${E:?}/qstop.pid" 2> /dev/null) || _sp=
	_st=0
	if ended 30 "$_h" "marker: lock run still waits on a stopped command"; then collect "$_h" || _st=$?; fi
	[ "$_st" -eq 74 ] && [ ! -e "$_q" ] || bad "marker: left after a stopped command (status $_st)"
	[ "$(B lock status)" = lock=free ] || bad "marker: a stopped command's lock was not released"
	outlived "$_sp" "marker: the stopped command outlived its lock shell"
	for _sig in TERM HUP; do
		start sh "$R/bench.sh" lock run --quiet zzqsig -- sleep 600 2> /dev/null
		wait_file 30 "$_q" || bad "marker: not written by a lock shell for $_sig"
		kill -s "$_sig" "$BG" 2> /dev/null || true
		wait_gone 40 "$BG" || {
			ended 0 "$BG" || true
			bad "marker: the lock shell did not end on $_sig"
		}
		[ ! -e "$_q" ] || bad "marker: left after $_sig to the lock shell"
	done
	# Under an outer hold that holds timing (and wrote no marker): written
	# by the inner --quiet call naming the hold, removed by the outer lock
	# shell. Under one that holds cpu alone the inner --quiet call (timing)
	# is refused at once, 69 (TASK258 slice 3b-2).
	_st=0
	B lock run zzqcpu -- sh "$R/bench.sh" lock run --quiet zzqinner -- true 2> /dev/null || _st=$?
	[ "$_st" -eq 69 ] || bad "marker: an inner --quiet call under a cpu hold was not refused with 69 (status $_st)"
	B lock run --needs timing zzqouter -- sh -c 'sh "$1" lock run --quiet zzqinner -- cat "$2" > "$3"; [ -e "$2" ]' x "$R/bench.sh" "$_q" "${E:?}/inner" ||
		bad "marker: the inner call wrote no marker that lasts for the hold"
	grep -qx label=zzqinner "${E:?}/inner" || bad "marker: the inner call's marker is: $(tr '\n' ' ' < "${E:?}/inner")"
	[ ! -e "$_q" ] || bad "marker: the outer lock shell left the inner call's marker"
	# Under an outer hold with a live marker of its own, a nested --quiet call
	# leaves that marker as it is, during its command and after it; one that
	# has expired, or whose process has gone, it replaces (FIX501).
	B lock run --quiet zzqout -- sh -c 'cp "$2" "$3.0"; sh "$1" lock run --quiet zzqin -- cp "$2" "$3.1"; cp "$2" "$3.2"' x "$R/bench.sh" "$_q" "${E:?}/nest" || bad "marker: a lock run --quiet with a nested one failed"
	grep -qx label=zzqout "${E:?}/nest.0" && cmp -s "${E:?}/nest.0" "${E:?}/nest.1" && cmp -s "${E:?}/nest.0" "${E:?}/nest.2" ||
		bad "marker: a nested --quiet call did not leave the outer run's live marker as it was: $(cat "${E:?}"/nest.[012] | grep -e label -e pid | tr '\n' ' ')"
	[ ! -e "$_q" ] || bad "marker: left by an outer run after a nested one"
	for _k in expires=1000000000 pid=999999; do
		B lock run --quiet zzqout -- sh -c 'sed "s/^${4%=*}=.*/$4/" "$2" > "$3" && cp "$3" "$2" && sh "$1" lock run --quiet zzqin -- cp "$2" "$3"' x "$R/bench.sh" "$_q" "${E:?}/nest" "$_k" || bad "marker: a nested --quiet call under a marker with $_k failed"
		grep -qx label=zzqin "${E:?}/nest" || bad "marker: a nested --quiet call did not replace a marker with $_k: $(tr '\n' ' ' < "${E:?}/nest")"
		[ ! -e "$_q" ] || bad "marker: left by an outer run whose marker with $_k was replaced"
	done
	# A measurement holds one while it measures.
	cd "${repo:?}" || exit 1
	fast_profiler
	B baseline put null-sleep "$cA" > /dev/null || bad "marker: the put failed"
	grep -qx label=bench.null-sleep "${STUB:?}/marker.seen" || bad "marker: the measurement held none"
	[ ! -e "$_q" ] || bad "marker: left after the measurement"
	[ "$fails" -eq 0 ]
}

# The frequency probe's arithmetic and its failures, on synthetic dumps;
# skipped (and said) without cc or off macOS.
t_freq() {
	fresh freq
	if [ "$(uname -s)" != Darwin ] || ! command -v cc > /dev/null 2>&1; then
		[ "${CHECK_BENCH_REQUIRE:-0}" != 1 ] || { bad "t_freq: CHECK_BENCH_REQUIRE=1 and there is no cc or this is not macOS"; return 1; }
		echo "$me: t_freq skipped: no cc or not macOS"
		return 0
	fi
	cc -O1 -o "${E:?}/freq" "$R/core/freq.c" -framework CoreFoundation -framework IOKit 2> "${E:?}/cc" || bad "freq: freq.c does not build: $(head -3 "${E:?}/cc")"
	printf 'dump.gpu=100 500:0 1000:0\ndump.ecpu=10 900:5\n' > "${E:?}/a"
	printf 'dump.gpu=200 500:100 1000:300\ndump.ecpu=10 900:5\n' > "${E:?}/b"
	"${E:?}/freq" delta "${E:?}/a" "${E:?}/b" > "${E:?}/out" || bad "freq: delta failed"
	printf 'freq.gpu.mhz=875\nfreq.gpu.top=75.0\nfreq.gpu.active=80.0\nfreq.gpu.max=1000\nfreq.ecpu.mhz=0\nfreq.ecpu.top=0.0\nfreq.ecpu.active=0.0\nfreq.ecpu.max=900\n' |
		cmp -s - "${E:?}/out" || bad "freq: delta printed: $(tr '\n' ' ' < "${E:?}/out")"
	_o=$("${E:?}/freq" delta "${E:?}/b" "${E:?}/a")
	[ "$_o" = 'freq=unavailable reason=counters-went-back' ] || bad "freq: counters that went back gave: $_o"
	_o=$("${E:?}/freq" delta "${E:?}/a" "${E:?}/none")
	[ "$_o" = 'freq=unavailable reason=no-dump' ] || bad "freq: a missing dump gave: $_o"
	_st=0
	"${E:?}/freq" dump > "${E:?}/dump" || _st=$?
	[ "$_st" -eq 0 ] && { grep -q '^dump\.[a-z0-9_]*=[0-9]' "${E:?}/dump" || grep -q '^freq=unavailable reason=' "${E:?}/dump"; } ||
		bad "freq: dump on this host exited $_st with: $(head -2 "${E:?}/dump")"
	[ "$fails" -eq 0 ]
}

# The host's own reader prints the keys the stub prints, a name and no path
# in each top line.
t_snap_system() {
	fresh snapsys
	(
		BENCH_ROOT=$R
		. "$R/core/common.sh"
		. "$R/core/host.sh"
		. "$R/core/snap.sh"
		bench_tmp
		bench_snap_system snap "${E:?}/snap"
		bench_snap_system gate "${E:?}/gate"
		rm -rf "${BENCH_TMP:?}"
	)
	_k=$(sed 's/=.*//' "${E:?}/snap" | tr '\n' ' ')
	[ "$_k" = "$SNAP_KEYS " ] || bad "snap: the host's reader prints the keys: $_k"
	[ "$(sed 's/=.*//' "${E:?}/gate" | tr '\n' ' ')" = 'cpu.busy gpu.device ' ] || bad "snap: the gate's reading is: $(tr '\n' ' ' < "${E:?}/gate")"
	grep '^top\.' "${E:?}/snap" | grep -q / && bad "snap: a top line holds a path"
	awk -F= '/^(load|cpu\.busy|mem\.free|swap\.used|gpu\.[a-z]*)=/ && $2 != "unknown" && $2 !~ /^[0-9]+(\.[0-9]+)?$/ { exit 1 }' "${E:?}/snap" || bad "snap: a value is neither a number nor unknown: $(tr '\n' ' ' < "${E:?}/snap")"
	[ "$fails" -eq 0 ]
}

# Low Power Mode from what a stand-in pmset prints: either name of the line, 1
# is low, another number is not, and with no such line it is unknown (TASK402).
t_snap_lowpower() {
	fresh snaplow
	mkdir -p "${E:?}/bin"
	printf '#!/bin/sh\nexit 0\n' > "${E:?}/bin/top"
	cp "${E:?}/bin/top" "${E:?}/bin/ioreg"
	printf '#!/bin/sh\n[ "$*" != -g ] || cat "$ZZQ_PMSET"\n' > "${E:?}/bin/pmset"
	chmod +x "${E:?}/bin/top" "${E:?}/bin/ioreg" "${E:?}/bin/pmset"
	printf '%s\n' '1 lowpowermode 1' '0 lowpowermode 0' '0 lowpowermode 2' '1 powermode 1' '0 powermode 0' '0 powermode 2' \
		'unknown powermode' 'unknown standby 1' > "${E:?}/want"
	(
		BENCH_ROOT=$R PATH=${E:?}/bin:$PATH ZZQ_PMSET=${E:?}/pmset.out
		export PATH ZZQ_PMSET
		. "$R/core/common.sh"
		. "$R/core/host.sh"
		. "$R/core/snap.sh"
		bench_tmp
		while read -r _w _l; do
			printf 'Currently in use:\n powernap             1\n %s\n displaysleep         10\n' "$_l" > "$ZZQ_PMSET"
			bench_snap_system snap "${E:?}/snap" < /dev/null
			echo "$(sed -n 's/^lowpower=//p' "${E:?}/snap") $_l"
		done < "${E:?}/want" > "${E:?}/got"
		rm -rf "${BENCH_TMP:?}"
	)
	_d=$(diff "${E:?}/want" "${E:?}/got") || bad "snap: Low Power Mode, wanted (<) and read (>): $(printf '%s' "$_d" | grep '^[<>]' | tr '\n' ' ')"
	[ "$fails" -eq 0 ]
}

# A process cannot put an argument into a top line by rewriting its argv[0]
# (TASK166 review round 1): the reader takes the kernel's name for it. A
# stand-in ps points the reader's own columns at one process of this test,
# whose argv[0] carries argument-like words (exec -a); the test ends it by
# its own pid.
t_snap_argv() {
	fresh snapargv
	if ! command -v bash > /dev/null 2>&1 || [ ! -x /bin/ps ]; then
		[ "${CHECK_BENCH_REQUIRE:-0}" != 1 ] || { bad "t_snap_argv: CHECK_BENCH_REQUIRE=1 and there is no bash or no /bin/ps"; return 1; }
		echo "$me: t_snap_argv skipped: no bash for exec -a, or no /bin/ps"
		return 0
	fi
	mkdir -p "${E:?}/ps"
	cat > "${E:?}/ps/ps" << 'EOF'
#!/bin/sh
# The reader's arguments without -A and -r, for the one process ZZQ_PID.
n=$#
while [ "$n" -gt 0 ]; do
	a=$1
	shift
	n=$((n - 1))
	case $a in
	-A | -r) ;;
	*) set -- "$@" "$a" ;;
	esac
done
exec /bin/ps -p "$ZZQ_PID" "$@"
EOF
	chmod +x "${E:?}/ps/ps"
	start bash -c 'exec -a "zzqfake --token=zzqsecret1 zzq@example.invalid" sleep 600'
	_p=$BG
	_n=0
	until /bin/ps -p "$_p" -o comm= 2> /dev/null | grep -q zzqsecret1; do
		[ "$_n" -lt 300 ] || break
		sleep 0.1
		_n=$((_n + 1))
	done
	/bin/ps -p "$_p" -o comm= 2> /dev/null | grep -q zzqsecret1 || bad "snap argv: the process's argv[0] was not rewritten; the test proves nothing"
	(
		ZZQ_PID=$_p
		PATH=${E:?}/ps:$PATH
		export ZZQ_PID PATH
		BENCH_ROOT=$R
		. "$R/core/common.sh"
		. "$R/core/host.sh"
		. "$R/core/snap.sh"
		bench_tmp
		bench_snap_system snap "${E:?}/snap"
		rm -rf "${BENCH_TMP:?}"
	)
	kill "$_p" 2> /dev/null || true
	collect "$_p" 2> /dev/null || true
	grep -q '^top\.1=[0-9.]* sleep$' "${E:?}/snap" || bad "snap argv: the top line is not the kernel's name: $(grep '^top\.1=' "${E:?}/snap")"
	grep '^top\.' "${E:?}/snap" | grep -q 'zzqsecret1\|--token\|zzqfake\|example' && bad "snap argv: a top line holds the rewritten argv[0]: $(grep '^top\.' "${E:?}/snap" | tr '\n' ' ')"
	[ "$fails" -eq 0 ]
}

# A probe that cannot read the host says why in its dump, and the run file
# carries that reason, not the delta's no-dump (TASK166 review round 1).
t_freq_reason() {
	fresh freqwhy
	store_setup
	cat > "${E:?}/whyprobe" << 'EOF'
#!/bin/sh
case $1 in
dump) echo 'freq=unavailable reason=no-table-fits' ;;
delta) echo 'freq=unavailable reason=no-dump' ;;
*) exit 2 ;;
esac
EOF
	chmod +x "${E:?}/whyprobe"
	qcase w 's/^runs=.*/runs=1/; s/^warmup=.*/warmup=0/'
	env BENCH_FREQ_PROBE="${E:?}/whyprobe" sh "$R/bench.sh" baseline put "${E:?}/w.case" "$cA" > /dev/null 2> "${E:?}/err" ||
		bad "freq reason: the put failed: $(cat "${E:?}/err")"
	_f=$(runfile w)
	grep -qx freq=unavailable "${_f:-/dev/null}" && grep -qx freq.reason=no-table-fits "${_f:-/dev/null}" ||
		bad "freq reason: the run file says: $(grep '^freq' "${_f:-/dev/null}" | tr '\n' ' ')"
	[ "$fails" -eq 0 ]
}

# drift's own guard: a re-measured set that was not quiet does not replace
# the baseline (TASK166 review round 1; put's guard is t_gate's).
t_drift_quiet() {
	fresh driftq
	store_setup
	env BENCH_NULL_VALUES=10,12,11 sh "$R/bench.sh" baseline put null-sleep "$cA" > /dev/null || bad "driftq: put failed"
	_d=$BENCH_STORE/$TOK/$IA/null-sleep/$CH
	echo 50 > "${STUB:?}/gpu.snap"
	_st=0
	env BENCH_NULL_VALUES=20 sh "$R/bench.sh" drift null-sleep "$cA" > "${E:?}/out" 2> "${E:?}/err" || _st=$?
	rm -f "${STUB:?}/gpu.snap"
	[ "$_st" -eq 1 ] && [ ! -d "${_d:?}/set-2" ] || bad "drift: a re-measured set that was not quiet replaced the baseline (status $_st)"
	grep -q 'the re-measured set: run 1 was not quiet' "${E:?}/err" || bad "drift: the refusal does not name the re-measured set: $(cat "${E:?}/err")"
	[ "$fails" -eq 0 ]
}

# A stranger (no BENCH_LOCK_TOKEN) is not covered by another hold's timing:
# its drift waits for that hold, then runs (FIX301). The loop's cap only
# ends a hang; nothing here asserts a time.
t_drift_waits() {
	fresh driftw
	store_setup
	env BENCH_NULL_VALUES=10,12,11 sh "$R/bench.sh" baseline put null-sleep "$cA" > /dev/null || bad "driftw: put failed"
	qfix
	holder holderT timing
	start env BENCH_LOCK_WAIT=120 BENCH_NULL_VALUES=10,12,11 sh "$R/bench.sh" drift null-sleep "$cA" > "${E:?}/out" 2> "${E:?}/err"
	_w=$BG
	# The drift's own end stops the wait: a drift that never waits says nothing.
	_dw=0 # not _n: wait_said and wait_gone set it
	while ! wait_said 1 "${E:?}/err" && ! wait_gone 0 "$_w" && [ "$_dw" -lt 60 ]; do _dw=$((_dw + 1)); done
	_wl=no
	grep -q '^bench: waiting for the lock (needs timing) held by holderT ' "${E:?}/err" && _wl=yes
	: > "${E:?}/release"
	finish driftw "$HOLDER" 0
	_st=0
	if ended 60 "$_w" "driftw: the stranger's drift did not end"; then collect "$_w" || _st=$?; fi
	[ "$_wl" = yes ] || bad "drift: a stranger's drift did not wait while another hold had timing (status $_st): $(cat "${E:?}/out" "${E:?}/err" | tr '\n' '|' | cut -c1-600)"
	[ "$_st" -eq 0 ] || bad "drift: the stranger's drift exited $_st after the hold ended: $(tr '\n' '|' < "${E:?}/err" | cut -c1-600)"
	[ "$fails" -eq 0 ]
}

# BENCH_GATE_POLL is refused before anything runs unless it is a number of
# at least 0.01 s, and a nap is cut to the gate's time left (TASK166 review
# round 1).
t_gate_poll() {
	fresh gatepoll
	for _v in x 0 0.001 -1 1e1 08x 1.2345678901234 99999999999999999999; do
		rm -f "${E:?}/ran"
		_st=0
		env BENCH_GATE_POLL="$_v" sh "$R/bench.sh" lock run zzq -- touch "${E:?}/ran" > /dev/null 2> "${E:?}/err" || _st=$?
		[ "$_st" -eq 2 ] && [ ! -e "${E:?}/ran" ] || bad "gate poll: BENCH_GATE_POLL='$_v' was not refused before the command (status $_st)"
		grep -q 'BENCH_GATE_POLL is a number of seconds, at least 0.01' "${E:?}/err" || bad "gate poll: '$_v': the refusal does not name the setting: $(sed -n 1p "${E:?}/err")"
	done
	env BENCH_GATE_POLL=0.01 sh "$R/bench.sh" lock run zzq -- true || bad "gate poll: BENCH_GATE_POLL=0.01 was refused"
	# gate_wait=4 and a GPU that stays busy, so the gate always naps: with a
	# wait of 1 s its first reading could cross a second and end it (FIX111).
	# The naps say whether one was cut, not the put's time, which a loaded
	# host lengthens (FIX441): the uncut nap is 20 s, the cut one at most 4.
	# The readings say that the gate ended in time: the cut nap is all of the
	# whole seconds left, so the reading after it finds gate_wait over and a
	# correct gate cannot take a third.
	settle_put 0 '50\n' 'gate_wait=4' 20
	awk '$1 > 4 { exit 1 }' "${E:?}/naps" || bad "gate poll: a poll of 20 s was not cut to the gate's wait of 4 s (naps: $(tr '\n' ' ' < "${E:?}/naps"))"
	grep -Eqx '[1-4]' "${E:?}/naps" || bad "gate poll: the poll of 20 s took no nap"
	[ "$(cat "${STUB:?}/n.gate")" -eq 2 ] || bad "gate poll: $(cat "${STUB:?}/n.gate") readings; one before the nap and one after it end a wait of 4 s"
	[ "$_st" -eq 1 ] && grep -q 'quiet.reason=gate)' "${E:?}/err" || bad "gate poll: the gate did not end at its wait of 4 s (status $_st): $(cat "${E:?}/err")"
	[ "$fails" -eq 0 ]
}

# The probe is built before the gate's first reading also without a
# pre-warm (TASK166 review round 1): a build between the before snapshot
# and the run would land in the run's window. A stand-in cc logs its call
# beside the snapshot stub's and builds the stub probe; the run file then
# names the built probe (freq.source=system).
t_probe_first() {
	fresh probefirst
	if [ "$(uname -s)" != Darwin ]; then
		[ "${CHECK_BENCH_REQUIRE:-0}" != 1 ] || { bad "t_probe_first: CHECK_BENCH_REQUIRE=1 and this is not macOS"; return 1; }
		echo "$me: t_probe_first skipped: not macOS"
		return 0
	fi
	store_setup
	mkdir -p "${E:?}/cc"
	# The stub stands in for the probe's build only: the bounded path's
	# supervisor (TASK221) asks cc for its version line and builds
	# supervise.c with it, and those go to the real cc, unlogged (#758).
	cat > "${E:?}/cc/cc" << 'EOF'
#!/bin/sh
case " $* " in
*" --version "* | *"/supervise.c "*) exec "$ZZQ_CC" "$@" ;;
esac
echo cc >> "$STUB/log"
while [ "$#" -gt 1 ]; do
	if [ "$1" = -o ]; then cp "$ZZQ_PROBE" "$2"; fi
	shift
done
EOF
	chmod +x "${E:?}/cc/cc"
	qcase c 's/^runs=.*/runs=1/; s/^warmup=.*/warmup=0/'
	ZZQ_CC=$(command -v cc) || { bad "probe first: no cc on PATH"; return 1; }
	(
		unset BENCH_FREQ_PROBE
		ZZQ_PROBE=${tmp:?}/freqstub
		PATH=${E:?}/cc:$PATH
		export ZZQ_PROBE ZZQ_CC PATH
		sh "$R/bench.sh" baseline put "${E:?}/c.case" "$cA" > /dev/null 2> "${E:?}/err"
	) || bad "probe first: the put failed: $(cat "${E:?}/err")"
	[ "$(sed -n 1p "${STUB:?}/log" 2> /dev/null)" = cc ] || bad "probe first: the probe was built after: $(tr '\n' '|' < "${STUB:?}/log")"
	_f=$(runfile c)
	grep -qx freq.source=system "${_f:-/dev/null}" && grep -qx snap.source=stub "${_f:-/dev/null}" && grep -qx freq.gpu.mhz=1000 "${_f:-/dev/null}" ||
		bad "probe first: the run file does not name its readers: $(grep 'source=\|^freq' "${_f:-/dev/null}" | tr '\n' ' ')"
	[ "$fails" -eq 0 ]
}

# A numeric setting is `0` or digits that do not start with 0: shell
# arithmetic reads 08 as a bad octal, so it is refused before any
# arithmetic, with the status and message of any other non-number (2).
# zcase <key> <value>: a case file E/z.case that sets the key to the value.
zcase() {
	{
		printf 'adapter=null\nmetric=ms\nabs_tol=0.5\nrel_tol=0.02\n'
		[ "$1" = runs ] || printf 'runs=3\n'
		printf '%s=%s\n' "$1" "$2"
	} > "${E:?}/z.case"
}
t_leading_zero() {
	fresh zero
	# the one validator, direct: 08 09 010 00 refused, 0 8 10 accepted
	for _v in 08 09 010 00 007; do
		( . "$R/core/common.sh" 2> /dev/null; bench_is_uint "$_v" ) && bad "zero: bench_is_uint accepts $_v"
	done
	for _v in 0 8 10 1000; do
		( . "$R/core/common.sh" 2> /dev/null; bench_is_uint "$_v" ) || bad "zero: bench_is_uint refuses $_v"
	done
	for _v in 08 09 010; do
		# each setting the core reads, with a command that must never run
		for _s in BENCH_STOP_GRACE BENCH_LOCK_WAIT BENCH_QUIET_TTL; do
			rm -f "${E:?}/ran"
			_st=0
			env "$_s=$_v" sh "$R/bench.sh" lock run zero -- touch "${E:?}/ran" > "${E:?}/out" 2> "${E:?}/err" || _st=$?
			[ "$_st" -eq 2 ] || bad "zero: $_s=$_v was not refused with 2 (status $_st)"
			[ ! -e "${E:?}/ran" ] || bad "zero: $_s=$_v let the command run"
			grep -q "$_s is whole seconds" "${E:?}/err" || bad "zero: $_s=$_v: the refusal does not name the setting: $(sed -n 1p "${E:?}/err")"
		done
		# the case keys: runs, warmup, wall
		for _k in runs warmup wall; do
			zcase "$_k" "$_v"
			_st=0
			B case "${E:?}/z.case" > /dev/null 2> "${E:?}/err" || _st=$?
			[ "$_st" -eq 2 ] || bad "zero: the case key $_k=$_v was not refused with 2 (status $_st)"
		done
		# a wall time, through the bound
		_st=0
		( . "$R/core/common.sh" 2> /dev/null; bench_bounded "$_v" true ) > /dev/null 2>&1 || _st=$?
		[ "$_st" -eq 2 ] || bad "zero: a wall time of $_v was not refused with 2 (status $_st)"
	done
	for _v in 0 8 10; do
		for _s in BENCH_LOCK_WAIT BENCH_STOP_GRACE BENCH_QUIET_TTL; do
			_st=0
			env "$_s=$_v" sh "$R/bench.sh" lock run zero -- true > /dev/null 2>&1 || _st=$?
			[ "$_st" -eq 0 ] || bad "zero: $_s=$_v was refused (status $_st)"
		done
		for _k in warmup wall; do
			zcase "$_k" "$_v"
			_st=0
			B case "${E:?}/z.case" > /dev/null 2> "${E:?}/err" || _st=$?
			[ "$_st" -eq 0 ] || bad "zero: the case key $_k=$_v was refused ($(sed -n 1p "${E:?}/err"))"
		done
	done
	for _v in 1 8 10; do
		zcase runs "$_v"
		B case "${E:?}/z.case" > /dev/null 2> "${E:?}/err" || bad "zero: the case key runs=$_v was refused"
	done
	# the card's case end to end: a TERM-ignoring command under BENCH_STOP_GRACE=08
	# is refused at start and never reaches a stop; nothing is left running
	cat > "${E:?}/deaf.sh" <<'DEAF'
#!/bin/sh
trap '' TERM
echo $$ > "$1"
sleep 20
DEAF
	rm -f "${E:?}/deaf.pid"
	_st=0
	env BENCH_STOP_GRACE=08 sh "$R/bench.sh" lock run deaf -- sh "${E:?}/deaf.sh" "${E:?}/deaf.pid" > "${E:?}/deaf.out" 2> "${E:?}/deaf.err" || _st=$?
	[ "$_st" -eq 2 ] || bad "zero: BENCH_STOP_GRACE=08 with a TERM-ignoring command was not refused at start (status $_st)"
	if [ -s "${E:?}/deaf.pid" ]; then
		bad "zero: the TERM-ignoring command was started under BENCH_STOP_GRACE=08"
	fi
	[ "$(B lock status 2> /dev/null)" = lock=free ] || bad "zero: the lock is not free after the refusal"
	[ "$fails" -eq 0 ]
}

# A numeric setting is also at most 9 digits (as the quake2 adapter's own cap is): a
# longer value wraps in shell arithmetic (a grace of 7.8e18 s, or -2) or makes a test
# fail inside its `if`, so a wait never gave up. Refused before any arithmetic, status 2.
t_digit_cap() {
	fresh cap
	for _v in 1234567890 99999999999999999999; do
		( . "$R/core/common.sh" 2> /dev/null; bench_is_uint "$_v" ) && bad "cap: bench_is_uint accepts $_v"
		for _s in BENCH_STOP_GRACE BENCH_LOCK_WAIT; do
			rm -f "${E:?}/ran"
			_st=0
			env "$_s=$_v" sh "$R/bench.sh" lock run cap -- touch "${E:?}/ran" > "${E:?}/out" 2> "${E:?}/err" || _st=$?
			[ "$_st" -eq 2 ] || bad "cap: $_s=$_v was not refused with 2 (status $_st)"
			[ ! -e "${E:?}/ran" ] || bad "cap: $_s=$_v let the command run"
			grep -q "$_s is whole seconds" "${E:?}/err" || bad "cap: $_s=$_v: the refusal does not name the setting"
		done
		# runs: before the cap, a 20-digit value made its 1-to-1000 test error inside the if and pass
		for _k in warmup wall runs; do
			zcase "$_k" "$_v"
			_st=0
			B case "${E:?}/z.case" > /dev/null 2> "${E:?}/err" || _st=$?
			[ "$_st" -eq 2 ] || bad "cap: the case key $_k=$_v was not refused with 2 (status $_st)"
		done
		_st=0
		( . "$R/core/common.sh" 2> /dev/null; bench_bounded "$_v" true ) > /dev/null 2>&1 || _st=$?
		[ "$_st" -eq 2 ] || bad "cap: a wall time of $_v was not refused with 2 (status $_st)"
	done
	( . "$R/core/common.sh" 2> /dev/null; bench_is_uint 999999999 ) || bad "cap: bench_is_uint refuses 999999999"
	for _s in BENCH_STOP_GRACE BENCH_LOCK_WAIT; do
		_st=0
		env "$_s=999999999" sh "$R/bench.sh" lock run cap -- true > /dev/null 2>&1 || _st=$?
		[ "$_st" -eq 0 ] || bad "cap: $_s=999999999 was refused (status $_st)"
	done
	# the lock's grace, twice BENCH_STOP_GRACE, is clamped to the supervisor's
	# largest --grace (9 digits): every accepted grace still runs the command
	for _v in 999999999 999999995; do
		rm -f "${E:?}/ran"
		_st=0
		env BENCH_STOP_GRACE="$_v" sh "$R/bench.sh" lock run cap -- touch "${E:?}/ran" > "${E:?}/out" 2> "${E:?}/err" || _st=$?
		[ "$_st" -eq 0 ] && [ -e "${E:?}/ran" ] || bad "cap: the lock grace for BENCH_STOP_GRACE=$_v is past the supervisor's limit (status $_st): $(sed -n 1p "${E:?}/err")"
	done
	for _k in warmup wall; do
		zcase "$_k" 999999999
		_st=0
		B case "${E:?}/z.case" > /dev/null 2> "${E:?}/err" || _st=$?
		[ "$_st" -eq 0 ] || bad "cap: the case key $_k=999999999 was refused"
	done
	# the cksum fallback reads CRCs of up to 10 digits: the cap is not theirs
	mkdir -p "${E:?}/fakebin"
	printf '#!/bin/sh\ncat > /dev/null\necho "4294967295 3"\n' > "${E:?}/fakebin/cksum"
	chmod +x "${E:?}/fakebin/cksum"
	_h=$(printf 'x\n' | ( PATH="${E:?}/fakebin:$PATH" BENCH_HASH=cksum; export PATH BENCH_HASH; . "$R/core/common.sh" 2> /dev/null; bench_hash ) 2> /dev/null) || _h=
	[ "$_h" = ffffffffffffffff ] || bad "cap: a 10-digit CRC from cksum gave '$_h'"
	[ "$fails" -eq 0 ]
}

# t_cant_tell (FIX179): a negative assertion (outlived) and forget_ended, over
# a live process this case started, with ps failing for every call, so
# pid_running says 2: the check cannot tell. Each counts a failure that says
# so, sends no signal and (forget_ended) keeps the pid on the cleanup list.
t_cant_tell() {
	fresh cant-tell
	for _k in outlived forget; do
		rm -f "${E:?}/c.sig" "${E:?}/c.pid" "${E:?}/w.out"
		_r=0
		(
			start sleep 600
			echo "$BG" > "${E:?}/c.pid"
			kill() { echo "$*" >> "${E:?}/c.sig"; }
			ps() { return 1; }
			_f0=$fails
			case $_k in
			outlived) outlived "$BG" "cant-tell: the sleeper outlived" ;;
			forget) forget_ended "$BG" ;;
			esac
			[ "$fails" -gt "$_f0" ]
		) > "${E:?}/w.out" 2>&1 || _r=$?
		_c=$(cat "${E:?}/c.pid" 2> /dev/null) || _c=
		[ "$_r" -eq 0 ] || bad "cant-tell: $_k: no failure was counted for a live pid ps gave no answer for: $(cat "${E:?}/w.out")"
		grep -q "cannot tell whether pid $_c " "${E:?}/w.out" || bad "cant-tell: $_k: the failure did not say it cannot tell: $(cat "${E:?}/w.out")"
		[ ! -s "${E:?}/c.sig" ] || bad "cant-tell: $_k: a signal was sent: $(cat "${E:?}/c.sig")"
		[ "$_k" != forget ] || grep -q "^$_c " "${tmp:?}/pids" || bad "cant-tell: $_k: the pid was taken off the cleanup list"
		command kill -0 "$_c" 2> /dev/null || bad "cant-tell: $_k: the sleeper was ended"
		command kill -TERM "$_c" 2> /dev/null || true
		wait_gone 30 "$_c" || bad "cant-tell: $_k: pid $_c outlived its TERM"
		forget "$_c"
	done
	[ "$fails" -eq 0 ]
}

# t_workers (PERF8): the runner of the whole check. The w_ functions are the
# items of the short lists it gets here, run by real workers under a scratch
# directory of the part's own.
w_ok() { :; }
w_bad() {
	echo "what w_bad says"
	return 1
}
w_drop() { : > "${tmp:?}/order"; }
# w_left: leaves a process that nothing records, for 30 s after its worker's
# end, or for 6000 naps when a KILL leaves the worker's directory
w_left() {
	sh -c 'n=0 m=0; while [ "$n" -lt 300 ] && [ "$m" -lt 6000 ]; do sleep 0.1; m=$((m + 1)); if [ ! -d "$1" ]; then n=$((n + 1)); fi; done; : > "$2"' x "${tmp:?}/." "${WDIR:?}/left-ended" &
	echo "$!" > "${WDIR:?}/left"
	case ${MAKEFLAGS:-} in *jobserver*) : > "${WDIR:?}/slots" ;; esac
	if (: >&4) 2> /dev/null; then : > "${WDIR:?}/fd4"; fi
}
# w_killed: its worker is killed; the case and the process it started go on,
# each waiting for a writer that never comes
w_killed() {
	mkfifo "${tmp:?}/never"
	start sh -c 'read -r x < "$1"; :' x "${tmp:?}/never"
	echo "$BG $(exec sh -c 'echo "$PPID"')" > "${WDIR:?}/went-on"
	kill -s KILL "$$"
	read -r x < "${tmp:?}/never"
}
# w_deaf: holds a command in a group of its own that ignores TERM
w_deaf() {
	fresh deaf
	grandchild "${E:?}"
	case_start
	set -m
	sh "${E:?}/stubborn.sh" "${E:?}/plant.pid" "${E:?}/log" &
	_pj=$!
	set +m
	wait_file 30 "${E:?}/plant.pid" || return 1
	echo "$_pj $(pid_id "$_pj")" > "${WDIR:?}/deaf"
	wait "$_pj"
}
# w_as <name>: a process with <name> as the start of its arguments
w_as() { exec -a "$1" sleep 600; }
# a test of two parts, the second of which fails by its status alone
w_two() { parts w_two good bad; }
w_two_good() { :; }
w_two_bad() { return 1; }
# w_run <workers> <item>...: the list run; FAILED in _wr, the output in
# $W/said (on one line in _wo) and the phase's directory $W/probe
w_run() {
	W=$(mktemp -d "${E:?}/nest.XXXXXX")
	(
		tmp=$W NWORK=$1
		shift
		: > "${tmp:?}/pids"
		workers probe "$@"
		echo "$FAILED " > "${tmp:?}/failed"
	) > "$W/said" 2>&1
	read -r _wr < "$W/failed" && _wr=" $_wr "
	_wo=$(tr '\n' ' ' < "$W/said")
}
# w_named <word in FAILED> <text>
w_named() {
	case $_wr in
	*" $1 "*) ;;
	*) bad "workers: $2 is not named: it failed for:$_wr and said: $_wo" ;;
	esac
}
t_workers() { parts t_workers list left killed term alone; }
t_workers_list() {
	w_run 2 w_ok w_bad w_ok w_drop
	w_named w_bad "an item that failed"
	w_named 'w_ok(twice)' "a name used twice"
	w_named "a-worker's-list-is-another" "a worker with another list"
	[ "$_wr" = " a-worker's-list-is-another w_ok(twice) w_bad " ] || bad "workers: a short list failed for:$_wr"
	grep -q '^what w_bad says$' "$W/said" || bad "workers: the output of an item is not printed"
}
t_workers_left() {
	w_run 1 w_left 4> "${E:?}/four"
	_wx=
	[ ! -e "$W/probe/left-ended" ] || _wx=1
	_p=$(cat "$W/probe/left")
	if [ -z "$_wx" ]; then # else its pid may be another process's by now
		record "$_p"
		ended 0 "$_p" || :
	fi
	[ -z "$_wx" ] || bad "workers: a process that was left held up the check until its own end, by make's pipe of job slots"
	[ ! -e "$W/probe/slots" ] || bad "workers: make has a pipe of job slots, which a process that is left can hold"
	[ ! -e "$W/probe/fd4" ] || bad "workers: a worker got a descriptor from outside"
	grep -q "at its end: still runs with the scratch path in its arguments: pid $_p: " "$W/said" || bad "workers: a worker did not name pid $_p, which its case left, but said: $_wo"
	[ "$_wr" = " the-workers'-make " ] || bad "workers: a worker that found a process left did not fail the phase: it failed for:$_wr"
}
t_workers_killed() {
	case_start # a signal to the real check ends what is started here
	w_run 2 w_killed w_ok
	_p= _q=
	read -r _p _q < "$W/probe/went-on" || bad "workers: the case of the killed worker did not start: $_wo"
	record "$_p"
	record "$_q"
	# two bystanders that are no worker of this check: one only quotes the
	# command line of one, the other has it, in another process group
	_bc="sh tests/${0##*/} --worker probe $W/probe"
	mkfifo "${E:?}/never"
	start sh -c 'read -r x < "$1"; :' x "${E:?}/never" "$_bc"
	_by=$BG
	set -m
	start w_as "$_bc"
	set +m
	_by="$_by $BG"
	_st=0
	(
		tmp=$W CASE_WAIT=5 _ok=1
		left_none() { :; } # it finds the bystanders: only workers_left may fail this
		trap cleanup EXIT
		exit 0
	) > "${E:?}/end" 2>&1 || _st=$?
	_wx=
	for _pp in "$_p" "$_q"; do
		if pid_running "$_pp"; then _wx="$_wx pid $_pp still ran;"; fi
		ended 0 "$_pp" || :
		grep -q "at its end: TERM to what a worker left: pid .*$_pp " "${E:?}/end" || _wx="$_wx pid $_pp was not named;"
	done
	_wy=
	for _pp in $_by; do
		pid_running "$_pp" || _wy="$_wy pid $_pp"
		{ ended 0 "$_pp" && collect "$_pp"; } 2> /dev/null || :
	done
	[ -z "$_wy" ] || bad "workers: the clean-up after a killed worker ended a process that is none of this check's:$_wy; it said: $(cat "${E:?}/end")"
	[ -z "$_wx" ] && [ "$_st" -eq 1 ] || bad "workers: what a killed worker left was not ended, named and a failure (status $_st):$_wx $(cat "${E:?}/end" 2> /dev/null)"
	w_named w_killed "the item of a killed worker"
	w_named a-worker-ended-early "a worker that ended early"
}
# TERM to the check's group, as the gate sends it, while a case holds a
# command that ignores it: the check ends once its worker has cleaned up
t_workers_term() {
	case_start # a signal to the real check ends what is started here
	W=$(mktemp -d "${E:?}/nest.XXXXXX")
	set -m
	(
		set +m
		tmp=$W NWORK=1 _ok=1
		: > "${tmp:?}/pids"
		trap cleanup EXIT
		on_signal
		workers probe w_deaf
	) > "${E:?}/said" 2>&1 &
	_h=$!
	set +m
	record "$_h"
	_p= _pi= _wx=
	wait_file 30 "$W/probe/deaf" && read -r _p _pi < "$W/probe/deaf" || _wx=" its case did not start;"
	term_group "$_h"
	if ! wait_gone 10 "$_h"; then
		_wx="$_wx it still ran after 10 s;"
		kill -s KILL -- "-$_h"
		wait_gone 5 "$_h" || :
	fi
	_st=0
	collect "$_h" 2> /dev/null || _st=$?
	if pid_same "$_p" "$_pi"; then
		kill -s KILL "$_p" 2> /dev/null || :
		_wx="$_wx the command of its case, pid $_p, still ran;"
	fi
	[ ! -e "$W" ] || _wx="$_wx its scratch directory is left;"
	_wo=$(tr '\n' ' ' < "${E:?}/said")
	case $_wo in
	*"a worker did not clean up"*) bad "workers: after TERM the check did not wait for the clean-up of its worker:$_wx it said: $_wo" ;;
	esac
	[ -z "$_wx" ] && [ "$_st" -eq 143 ] || bad "workers: after TERM (status $_st):$_wx it said: $_wo"
}
# what needs no worker: a part, a mutant's test and an item
t_workers_alone() {
	W=${E:?}/run
	mkdir "$W"
	_o=$(tmp=$W MUTANT= PART= && parts w_two gone 2>&1) && _st=0 || _st=$?
	case $_st:$_o in
	1:*"w_two: there is no function for its part gone"*) ;;
	*) bad "workers: a part with no function was not refused by its name (status $_st)" ;;
	esac
	if (tmp=$W MUTANT= PART= && w_two) > "$W/out" 2>&1; then bad "workers: a part's own status is not read"; fi
	if (tmp=$W MUTANT=1 PART= && mutant_test w_two:good) > "$W/out" 2>&1; then bad "workers: a mutant that its part passes is not refused by its whole test"; fi
	_o=$(tmp=$W && caught_by w_two:good)
	[ "$_o" = "w_two, and not by its part good" ] || bad "workers: the line of a mutant that its part passed says: $_o"
	(tmp=$W MUTANT=1 PART= && mutant_test w_two:none) > "$W/out" 2>&1 || bad "workers: a part that does not exist counts as a mutant refused"
	# make sends its child a TERM of its own, after the group's
	_o=$(
		trap 'kill -s TERM "$_s"; echo cleaned' EXIT
		on_signal
		_s=$(exec sh -c 'echo "$PPID"')
		kill -s TERM "$_s"
		:
	) || :
	[ "$_o" = cleaned ] || bad "workers: a second TERM cuts the clean-up off"
	_o=$(tmp=$W/none WDIR=$W && item one w_ok && echo went on) || :
	[ "$_o" = "$me: cannot put one on this worker's list" ] || bad "workers: an item that cannot be put on the list did not end the worker, which said: $_o"
	_o=$(tmp=$W WDIR=$W/none && item two w_ok && echo went on) || :
	[ "$_o" = "$me: cannot make the directory of two" ] || bad "workers: an item that cannot be taken did not end the worker, which said: $_o"
}

# ---- The real tree. ---------------------------------------------------
# (the two longest first: a worker is not left alone with one at the end)
all="t_store t_settle t_hygiene t_generic t_cleanup_id t_reap_id t_reap_wait t_decoy_term t_lock_exclusion t_lock_tokens t_lock_needs t_lock_cpu_idle t_lock_cpu_overlap t_lock_stop t_lock_stop_first t_lock_release_signal t_lock_release_fifo t_lock_tostop t_lock_stop_end t_stopped t_end_look t_spawn_stderr t_lock_defer t_bounded t_core_id t_lock_giveup t_lock_queue_status t_lock_status_grammar t_lock_bridge t_lock_bridge_zero t_lock_bridge_status t_lock_bridge_log t_lock_bridge_dead_records t_lock_hold_ends t_lock_state_dir t_store_guard t_host t_inputs t_sv_path t_case t_cases t_record t_stats t_drift t_compare t_leading_zero t_quiet_case t_gate t_put_refused t_prewarm t_quiet_marker t_freq t_snap_system t_snap_lowpower t_snap_argv t_freq_reason t_drift_quiet t_drift_waits t_gate_poll t_probe_first t_digit_cap t_cant_tell t_workers"
only=
if [ "$#" -gt 0 ]; then
	all=$*
	only=1
fi
if [ -n "$WORKER" ]; then only=; fi
# every t_ function is in that list (TASK320)
if [ -z "$only$WORKER" ]; then
	. tests/lib/cases.sh
	cases_called tests/check-bench.sh t_ "$all" || exit 1
fi
run_case() {
	(cd "$REAL/../.." && "$1" && _ok=1)
}

# ---- The whole check: its workers (PERF8). -----------------------------
# Most of a case's time is a wait, so the check runs its cases, then its
# mutants, in up to three workers: each is this file again (--worker), a
# process with a scratch directory of its own (below the check's, so the
# check's own cleanup covers it), its own cleanup list and its own throwaway
# repository. make starts them and waits for them (docs/decisions/0016, point
# 1). Each worker goes through the whole list of the phase and does the items
# that it is the first to take (item).
# item <name> <command...>: runs it when no other worker took <name>, with
# its output and its status in $WDIR/<name>; its status is the command's.
# An item that cannot be put on the list, or not be taken, ends the worker.
item() {
	_iw=${WDIR:?}/$1
	{ echo "$1" >> "${tmp:?}/order"; } 2> /dev/null || { echo "$me: cannot put $1 on this worker's list"; exit 1; }
	if ! mkdir "${_iw:?}" 2> /dev/null; then
		[ ! -d "$_iw" ] || return 0
		echo "$me: cannot make the directory of $1"
		exit 1
	fi
	shift
	_is=0
	"$@" > "${_iw:?}/out" 2>&1 || _is=$?
	echo "$_is" > "${_iw:?}/status"
	return "$_is"
}
# items_end: this worker's list, for the check to compare
items_end() {
	cp "${tmp:?}/order" "${WDIR:?}/order.$$" || exit 1
}
# workers <phase> [<case>...]: runs the phase and prints each item's output in
# the order of the list. The names of the items that failed, that wrote no
# status or that are twice in the list are in FAILED; a worker that failed, or
# whose list is not that of <case>... (of the first worker, when none is
# named), is one too, so no item is left out unseen. What a worker says itself
# goes straight to the check's output.
#
# WORKER_JOBS, WORKER_FDS: make may not wait for a process that a case or a
# killed worker left. With a number after -j, make 3.81 hands every process
# the write end of its pipe of job slots, and reads that pipe to its end
# before it ends itself. With none it makes no pipe; there is one target for
# each worker. Nor does a worker get any other descriptor from outside. The
# exec makes the worker make's own child: a shell between the two would end at
# a TERM to the group, and make with it, while the worker still cleans up.
WORKER_JOBS=-j
WORKER_FDS='3>&- 4>&- 5>&- 6>&- 7>&- 8>&- 9>&-'
NWORK=$(getconf _NPROCESSORS_ONLN 2> /dev/null) || NWORK=
case $NWORK in
'' | *[!0-9]* | 1 | 2) NWORK=1 ;;
3 | 4) NWORK=2 ;;
*) NWORK=3 ;;
esac
workers() {
	WDIR=${tmp:?}/$1 _wh=$1
	shift
	mkdir "${WDIR:?}"
	FAILED=
	_wn=1 _wl=
	while [ "$_wn" -le "$NWORK" ]; do
		_wl="$_wl w$_wn"
		_wn=$((_wn + 1))
	done
	printf '.PHONY: all%s\nall:%s\n%s:\n\t@exec sh "$$CB_SELF" --worker "$$CB_PHASE" "$$CB_DIR" $$CB_CASES < /dev/null %s\n' "$_wl" "$_wl" "$_wl" "$WORKER_FDS" > "${WDIR:?}/workers.mk"
	nitem=0 _ws=0
	(
		unset MAKEFLAGS GNUMAKEFLAGS MFLAGS MAKEFILES
		CB_SELF=tests/${0##*/} CB_PHASE=$_wh CB_DIR=$WDIR CB_CASES=$* TMPDIR=$WDIR
		export CB_SELF CB_PHASE CB_DIR CB_CASES TMPDIR
		exec make -k "$WORKER_JOBS" -f "${WDIR:?}/workers.mk"
	) 2>&1 || _ws=$?
	if [ "$#" -gt 0 ]; then
		printf '%s\n' "$@" > "${WDIR:?}/list"
	else
		_wo=$(ls "${WDIR:?}"/order.* 2> /dev/null | sed -n 1p)
		cat "${_wo:-/dev/null}" > "${WDIR:?}/list"
	fi
	for _wf in "${WDIR:?}"/order.*; do
		cmp -s "${WDIR:?}/list" "$_wf" || FAILED="$FAILED a-worker's-list-is-another"
	done
	# a name used twice would be run once
	for _wd in $(sort "${WDIR:?}/list" | uniq -d); do FAILED="$FAILED $_wd(twice)"; done
	[ "$(($(ls "${WDIR:?}" | grep -c '^order\.')))" -eq "$NWORK" ] || FAILED="$FAILED a-worker-ended-early"
	while read -r _wi; do
		nitem=$((nitem + 1))
		cat "${WDIR:?}/$_wi/out" 2> /dev/null || :
		[ "$(cat "${WDIR:?}/$_wi/status" 2> /dev/null)" = 0 ] || FAILED="$FAILED $_wi"
	done < "${WDIR:?}/list"
	[ "$_ws" -eq 0 ] || [ -n "$FAILED" ] || FAILED=" the-workers'-make"
}
if [ -n "$only" ]; then
	failed=
	for _t in $all; do
		run_case "$_t" || failed="$failed $_t"
	done
	if [ -n "$failed" ]; then
		echo "$me: failed:$failed"
		exit 1
	fi
	echo "$me: ok ($all; no mutants)"
	_ok=1
	exit 0
fi
if [ "$WORKER" = cases ]; then
	for _t in $all; do item "$_t" run_case "$_t" || :; done
	items_end
	_ok=1
	exit 0
fi

# ---- Mutants: each must fail the test that targets it. -----------------
mskip=
if [ "${CHECK_BENCH_MUTANTS:-}" = 0 ]; then mskip=1; fi
if [ -z "$WORKER" ]; then
	# shellcheck disable=SC2086 # a list of names
	workers cases $all
	ncase=$nitem
	if [ -n "$FAILED" ]; then
		echo "$me: failed:$FAILED"
		exit 1
	fi
	workers mutants
	if [ -n "$FAILED" ]; then
		echo "$me: mutants failed:$FAILED"
		exit 1
	fi
	# --mutant-inputs names exactly the files the mutants edit. edits_listed
	# <list>: <list> is the set of files the mutants below recorded
	edits_listed() {
		_me=$(sort -u "${WDIR:?}/edits" | tr '\n' ' ')
		# shellcheck disable=SC2086 # a list of names
		_md=$(printf '%s\n' $1 | sort -u | tr '\n' ' ')
		[ "$_me" = "$_md" ] && return 0
		echo "$me: MUTANT_EDITS (--mutant-inputs) is not the set of files the mutants edit: $_md, not $_me"
		return 1
	}
	edits_listed "$MUTANT_EDITS" || exit 1
	# the comparison itself (review round, I3): MUTANT_EDITS without core/freq.c,
	# which the frequency mutants still edit, is refused. It runs with
	# CHECK_BENCH_MUTANTS=0 too, since each mutant is still made and recorded
	# shellcheck disable=SC2086 # a list of names
	if _o=$(edits_listed "$(printf '%s\n' $MUTANT_EDITS | grep -vx core/freq.c)"); then
		echo "$me: mutant edits-dropped: MUTANT_EDITS without core/freq.c is accepted"
		exit 1
	fi
	case $_o in
	*"is not the set of files the mutants edit"*) echo "$me: mutant edits-dropped: caught by the list's comparison (${_o#"$me: "})" ;;
	*)
		echo "$me: mutant edits-dropped refused, but not by the list's comparison: $_o"
		exit 1
		;;
	esac

	if [ -n "$mskip" ]; then
		nskip=$(($(wc -l < "${WDIR:?}/skipped")))
		echo "$me: ok (every test; $nskip mutants made and not run: CHECK_BENCH_MUTANTS=0, no file they edit changed)"
		_ok=1
		exit 0
	fi
	# counted from what each said, and the comparison of the edits
	nref=$(($(grep -l "^$me: mutant .*: caught by " "${WDIR:?}"/*/out | wc -l) + 1))
	echo "$me: ok ($ncase cases, $nref mutants refused)"
	_ok=1
	exit 0
fi
# mutant <name> <file under scripts/bench> <old> <new> <test>[:<part>]
# [<old2> <new2>]: the test must refuse it, that part of it first (parts);
# <old> empty appends <new> as a line; <old2> <new2>, a second change in the
# same file. A file under ../lib/ is changed in a copy of scripts/lib, which
# the test then finds through BENCH_SV_LIB. mutant_next <next> <args...>
# makes the first change only on the line followed by a line holding <next>.
mutant_next() {
	_mx=$1
	shift
	mutant "$@"
}
mutant() {
	echo "$2" >> "${WDIR:?}/edits"
	_mst=0
	item "$1" mutant_run "$@" || _mst=1
	_mx= _mwhy=
	return "$_mst"
}
mutant_run() {
	_mn=${_mx:-}
	_m=${tmp:?}/mutant.$1
	cp -R "$REAL" "$_m"
	_ml=$BENCH_SV_LIB
	case $2 in
	../lib/*)
		_ml=$_m.lib
		cp -R "$BENCH_SV_LIB" "$_ml"
		_mf=$_ml/${2#../lib/}
		;;
	*) _mf=$_m/$2 ;;
	esac
	if [ -n "$3" ]; then
		lit "${_mf:?}" "$3" "$4" "$_mn" || { echo "$me: mutant $1 does not apply to $2"; return 1; }
	else
		printf '%s\n' "$4" >> "${_mf:?}"
	fi
	if [ "$#" -ge 7 ]; then
		lit "${_mf:?}" "$6" "$7" || { echo "$me: mutant $1 (second change) does not apply to $2"; return 1; }
	fi
	# the mutants left out: made, and not run
	if [ -n "$mskip" ]; then
		echo "$1" >> "${WDIR:?}/skipped"
		return 0
	fi
	if [ -n "${_mwhy:-}" ]; then
		echo "$me: $_mwhy, so the mutant $1, which only $5 can catch, is made and not run"
		return 0
	fi
	if (R=$_m BENCH_SV_LIB=$_ml MUTANT=1 && mutant_test "$5") > "${tmp:?}/mutant.$1.out" 2>&1; then
		echo "$me: mutant $1 passed $5; the test does not catch it"
		return 1
	fi
	rm -rf "${_m:?}" "${_m:?}.lib"
	# what refused it: the first failure the test said, else its first line
	echo "$me: mutant $1: caught by $(caught_by "$5") ($({ grep "^$me: " "${tmp:?}/mutant.$1.out" || cat "${tmp:?}/mutant.$1.out"; } | sed -n "1s/^$me: //;1p"))"
}
mfail=0 _mx= _mwhy=
# The mutants that end only at a wait's bound (20 to 40 s) first, for the
# same reason as the two longest cases; what each is stands below, with the
# others of its test.
mutant settle-no-bound core/snap.sh '[ "$_st_left" -gt 0 ] || return 0' ':' t_settle:stays || mfail=1
mutant prewarm-no-thermal-stop core/measure.sh 'if [ -n "$_pw_w" ]; then' 'if false; then' t_prewarm:thermal || mfail=1
mutant gate-no-bound core/snap.sh 'if [ $((_gt_now - _gt_t0)) -ge "$_gt_wait" ]; then' 'if false; then' t_gate:bound || mfail=1
mutant gate-ends-late core/snap.sh 'if [ $((_gt_now - _gt_t0)) -ge "$_gt_wait" ]; then' 'if [ $((_gt_now - _gt_t0)) -ge "$((_gt_wait + 15))" ]; then' t_gate_poll || mfail=1
mutant gate-nap-uncut core/snap.sh 'then _gt_nap=$_gt_left; fi' 'then :; fi' t_gate_poll || mfail=1
# The test's own fixture (FIX83): gc.sh with its standard error left open
# prints the job notice of a grandchild that TERM ends before it.
gc_notice() {
	if [ -n "$mskip" ]; then
		echo gc-notice >> "${WDIR:?}/skipped"
	elif (GC_QUIET=: MUTANT=1 && cd "$REAL/../.." && t_lock_stop) > "${tmp:?}/mutant.gc-notice.out" 2>&1; then
		echo "$me: mutant gc-notice passed t_lock_stop; the test does not catch it"
		return 1
	else
		echo "$me: mutant gc-notice: caught by t_lock_stop ($(grep -v "^$me:   " "${tmp:?}/mutant.gc-notice.out" | sed -n 1p | sed "s/^$me: //"))"
	fi
}
item gc-notice gc_notice || mfail=1
# FIX354: the clean-up of t_lock_stop, of this file too: dropped, without
# its KILL, the scan for what is left seeing nothing, a signal on an older
# walk's word, and the scan not made.
# own_mutant <name> <function that makes it> <test> <text of the failure>
# [<text the same line holds too>]
own_mutant() {
	item "$1" own_run "$@"
}
own_run() {
	if [ -n "$mskip" ]; then
		echo "$1" >> "${WDIR:?}/skipped"
		("$2") || { echo "$me: mutant $1 does not apply"; return 1; }
		return 0
	fi
	if (MUTANT=1 && "$2" && mutant_test "$3") > "${tmp:?}/mutant.$1.out" 2>&1; then
		echo "$me: mutant $1 passed $3; the test does not catch it"
		return 1
	fi
	if ! grep -F -- "$4" "${tmp:?}/mutant.$1.out" | grep -qF -- "${5:-$4}"; then
		echo "$me: mutant $1 failed $3 for another reason: $(sed -n 1p "${tmp:?}/mutant.$1.out")"
		return 1
	fi
	echo "$me: mutant $1: caught by $(caught_by "$3") ($(grep -F -- "$4" "${tmp:?}/mutant.$1.out" | grep -F -- "${5:-$4}" | sed -n "1s/^$me: //p"))"
}
end_dropped() { CASE_SIGS=; }
end_no_kill() { CASE_SIGS=TERM; }
scan_blind() { left_over() { return 1; }; }
stale_walk() { case_live() { case_walk || :; }; }
look_dropped() { left_none() { :; }; }
other_unasked() { other_lives() { return 0; }; }
own_mutant end-dropped end_dropped t_lock_stop_end 'still runs with the scratch path in its arguments: pid' || mfail=1
own_mutant end-no-kill end_no_kill t_lock_stop_end 'still runs with the scratch path in its arguments: pid' || mfail=1
own_mutant stale-walk stale_walk t_end_look "on an older walk's word" || mfail=1
own_mutant look-dropped look_dropped t_end_look "the check's cleanup did not fail" || mfail=1
own_mutant scan-blind scan_blind t_lock_stop_end 'the scan for what is left does not see pid' || mfail=1
# FIX492: a process of another user that ended judged as one that runs.
own_mutant other-not-asked other_unasked t_lock_bridge_dead_records:kept=eperm0 'bridge-dead (eperm0): pid' 'exited 0, not 75' || mfail=1
# The runner (PERF8): each of its rules dropped in turn.
# self_mutant <name> <function> <old> <new> <test> <text of the failure>: an
# own mutant that is <function> of this file with one text change
self_mutant() {
	_sf=$2 _so=$3 _sw=$4
	own_mutant "$1" self_edit "$5" "$6"
}
self_edit() {
	sed -n "/^$_sf() {\$/,/^}\$/p" "tests/${0##*/}" > "${tmp:?}/self.sh"
	lit "${tmp:?}/self.sh" "$_so" "$_sw" || { echo "$me: $_sf does not hold the text to change"; return 1; }
	. "${tmp:?}/self.sh"
}
# FIX459: what case_end finds left does not fail the case
self_mutant case-end-unread case_end '"${E##*/}" $_cm || _ce=1' '"${E##*/}" $_cm || :' t_end_look 'case_end did not fail (status 0)' || mfail=1
# FIX354: the long waits kept after a signal, by the check that t_stopped
# stops alone: this one's own clean-up has the gate's 10 s too (FIX499).
self_mutant long-waits stop_soon '	CASE_WAIT=2' '	case $tmp in *-sub) return 0 ;; esac; CASE_WAIT=2' t_stopped 'still ran; the scratch directory is left;' || mfail=1
jobs_counted() { WORKER_JOBS=-j3; }
fds_kept() { WORKER_FDS=; }
pipe_kept() { jobs_counted; fds_kept; }
left_unended() { workers_left() { :; }; }
wide_match() {
	worker_shells() {
		left_over 0 || :
		printf '%s\n' "$LEFT" | sed -n 's/^pid \([0-9]*\): .* --worker .*/\1/p'
	}
}
self_mutant runner-status-unread workers '[ "$(cat "${WDIR:?}/$_wi/status" 2> /dev/null)" = 0 ] ||' ': ||' t_workers:list 'an item that failed is not named' || mfail=1
self_mutant runner-twice-unseen workers 'FAILED="$FAILED $_wd(twice)"' ':' t_workers:list 'a name used twice is not named' || mfail=1
self_mutant runner-lists-uncompared workers 'cmp -s "${WDIR:?}/list" "$_wf" ||' ': ||' t_workers:list 'a worker with another list is not named' || mfail=1
self_mutant runner-early-unseen workers 'FAILED="$FAILED a-worker-ended-early"' ':' t_workers:killed 'a worker that ended early is not named' || mfail=1
self_mutant runner-make-unread workers '[ "$_ws" -eq 0 ] ||' ': ||' t_workers:left 'a worker that found a process left did not fail the phase' || mfail=1
own_mutant runner-pipe-kept pipe_kept t_workers:left 'pipe of job slots' || mfail=1
own_mutant runner-jobs-counted jobs_counted t_workers:left 'pipe of job slots' || mfail=1
own_mutant runner-fds-kept fds_kept t_workers:left 'a descriptor from outside' || mfail=1
own_mutant runner-left-unended left_unended t_workers:killed 'what a killed worker left' || mfail=1
self_mutant runner-left-unfailed workers_left '_ok=' ':' t_workers:killed 'named and a failure (status 0)' || mfail=1
self_mutant runner-second-term end_by "trap '' HUP INT TERM" ':' t_workers:alone 'a second TERM cuts the clean-up off' || mfail=1
self_mutant runner-no-exec workers '@exec sh' '@sh' t_workers:term 'did not wait for the clean-up of its worker' || mfail=1
own_mutant runner-wide-match wide_match t_workers:killed "ended a process that is none of this check's" || mfail=1
self_mutant runner-any-group left_over 'g[i] != group ||' '' t_workers:killed "ended a process that is none of this check's" || mfail=1
self_mutant part-missing-unsaid parts 'command -v "${_pt}_$_pn" > /dev/null ||' ': ||' t_workers:alone 'a part with no function' || mfail=1
self_mutant part-status-unread parts '${_pa:+"$_pa"} &&' '${_pa:+"$_pa"};' t_workers:alone "a part's own status is not read" || mfail=1
self_mutant part-only mutant_test '	"${1%%:*}"' '	:' t_workers:alone 'is not refused by its whole test' || mfail=1
self_mutant no-proof-unread mutant_test '[ ! -e "${tmp:?}/no-proof" ] ||' ': ||' t_workers:alone 'counts as a mutant refused' || mfail=1
self_mutant item-unlisted item '>> "${tmp:?}/order"; } 2> /dev/null ||' '>> "${tmp:?}/order"; } 2> /dev/null || : ||' t_workers:alone 'not be put on the list' || mfail=1
self_mutant item-untaken item '[ ! -d "$_iw" ] || return 0' 'return 0' t_workers:alone 'not be taken' || mfail=1
mutant drift-no-t core/stats.sh 'lo = mn - t; hi = mx + t' 'lo = mn; hi = mx' t_drift || mfail=1
mutant core-names-game core/common.sh '' '# the Quake II adapter' t_generic || mfail=1
# (The FIX172, FIX196 and FIX83 fork mutants went with the shell watch,
# spawn and poll in TASK221 slice 3; docs/runbook/TASK221.md lists them.)
# FIX184: the record written and the lock shell's release waiting for it
# are tests/check-bounded-run.sh's 126 case since TASK221; since TASK258
# slice 3b-1 no waiter reads a record, so alive-no-record and
# status-unwritten-no-record are gone. The release removing its records
# directory: release-hold-kept.
mutant release-hold-kept core/lock.sh '		rmdir "${BENCH_LOCK_HOLD:?}" 2> /dev/null || true' '		:' t_core_id || mfail=1
# TASK258 slice 3b-2: lock run on the grant. Re-entry by
# BENCH_LOCK_TOKEN alone (a caller's GRANT_TOKEN kept lets a call with no
# hold pass through a live one), and a pass-through taken as a hold of its
# own (a second granted row).
mutant grant-token-kept core/lock.sh '		unset GRANT_TOKEN' '		:' t_lock_tokens || mfail=1
# FIX301: the token test of the older arm takes any token as the caller's own
mutant bridge-any-token core/lock.sh '		if [ "$_ob_t" = "${BENCH_LOCK_TOKEN:-}" ]; then' '		if [ -n "${BENCH_LOCK_TOKEN:-}" ]; then' t_lock_tokens || mfail=1
mutant passthrough-as-hold core/lock.sh 'if [ -n "${BENCH_LOCK_TOKEN:-}" ] && [ "$GRANT_TOKEN" = "$BENCH_LOCK_TOKEN" ]; then' 'if false; then' t_lock_tokens || mfail=1
# FIX314: the lock shell's ignore of TTOU kept by a pass-through's command,
# and not made. t_lock_tostop skips where script(1) does not work, so there
# its mutant is made, so a stale pattern still fails, and not run.
mutant passthrough-ttou core/lock.sh '		trap - TTOU' '		:' t_lock_tokens || mfail=1
script -q /dev/null true < /dev/null > /dev/null 2>&1 || _mwhy='no working script(1) here'
mutant tostop-stops core/lock.sh "	trap '' TTOU" '	:' t_lock_tostop || mfail=1
# What lock run asks for: --quiet without timing, BENCH_LOCK_CPU not
# passed (no 78 for another count), a word that is none of the five passed
# on (the grant's 64, not 2).
mutant quiet-no-timing core/lock.sh 'if [ -n "$_ru_quiet" ]; then _ru_set=timing; fi' ':' t_lock_needs || mfail=1
mutant cpu-not-passed core/lock.sh '_ru_co=--cpu _ru_cpu=$BENCH_LOCK_CPU' '_ru_co=--cpu-default _ru_cpu=$BENCH_LOCK_CPU' t_lock_needs || mfail=1
# FIX323: the cpu count belongs to the holds. The grant's permanent record
# back (the record is in force while no cpu unit is held), the grant's
# refusal of another count beside a running hold off (it takes a second
# unit), and lock run passing --cpu with BENCH_LOCK_CPU unset.
mutant cpu-permanent ../lib/grant.c '	if (held == 0 && (rec == 0 || !cpu_waiters(ticket)))' '	if (held == 0 && rec == 0 && (rec == 0 || !cpu_waiters(ticket)))' t_lock_cpu_idle || mfail=1
mutant cpu-adopts ../lib/grant.c '	else if (rec != mine)' '	else if (0)' t_lock_cpu_overlap || mfail=1
mutant cpu-always-given core/lock.sh '	_ru_co=--cpu-default _ru_cpu=1' '	_ru_co=--cpu _ru_cpu=1' t_lock_cpu_overlap || mfail=1
mutant needs-unchecked core/lock.sh '*) bench_die 2 "--needs names timing, display, simulator, cpu or exclusive, not $_ru_w" ;;' '*) ;;' t_lock_needs || mfail=1
# lock status: label= read from its last match, so a label holding
# " label=" loses its head.
mutant status-label-last core/lock.sh 'i = index($0, " label=")' 'i = index($0, " label="); while ((k = index(substr($0, i + 1), " label=")) > 0) i += k' t_lock_needs || mfail=1
# A records directory with no live grant not listed by lock status.
# bench.sh's INT trap gone: an INT to the lock shell alone kills it with
# no release (correctness N1; the group INT may take the TERM trap).
# Only t_lock_stop's INT tests reach that trap, and they are skipped where
# this check started with SIGINT ignored (INT_OK empty): a background job
# of a script without job control, as FIX347's parallel runs were, though
# not the gate's, whose supervisor gives each check SIGINT at its default.
# There the lock shell inherits the ignore, and the mutant is made, so a
# stale pattern still fails, and not run (FIX393, docs/runbook/FIX393.md).
[ -n "$INT_OK" ] || _mwhy='SIGINT is ignored where this check runs'
# FIX239: a command that stays stopped frees the lock with 74: the
# supervisor never looking at a stop, and lock run without --stopped. Under
# either the stopped command holds the lock, and t_lock_stop's bound fails it.
mutant sv-ignores-stop ../lib/supervise.c '				sv_restopped = sv_phase == PH_RUN' '				sv_restopped = 0' t_lock_stop || mfail=1
mutant lock-no-stopped core/lock.sh '	BENCH_BOUNDED_STOPPED=$BENCH_LOCK_STOPPED' '	BENCH_BOUNDED_STOPPED=' t_lock_stop || mfail=1
# FIX553: whatever waitid reports taken for the command's end
mutant sv-stop-is-end ../lib/supervise.c '		else if (si->si_code == CLD_EXITED ||' '		else if (si->si_code != 0 ||' t_lock_stop_first || mfail=1
mutant int-trap-gone bench.sh "trap 'bench_on_signal 130' INT" ':' t_lock_stop || mfail=1
# FIX499: the ignore of the signals gone, in the release and in bench.sh's
# EXIT trap.
mutant release-signalled core/lock.sh "	trap '' INT TERM HUP" '	:' t_lock_release_signal || mfail=1
mutant_next '	bench_lock_release' exit-signalled bench.sh "	trap '' INT TERM HUP" '	:' t_lock_release_signal || mfail=1
# FIX499 review round 1: the marker, lock.log or a record opened whatever
# its type (a FIFO hangs the release).
mutant release-marker-any core/lock.sh '	if [ ! -f "${BENCH_STATE_DIR:?}/quiet" ] || [ -h "${BENCH_STATE_DIR:?}/quiet" ]; then return 0; fi' '	:' t_lock_release_fifo:open=quiet || mfail=1
mutant release-set-e core/lock.sh '	set +e' '	:' t_lock_release_fifo:noid || mfail=1
mutant marker-live-any core/lock.sh '	if [ ! -f "$1" ] || [ -h "$1" ]; then return 1; fi' '	:' t_lock_release_fifo:nested || mfail=1
mutant release-log-any core/lock.sh '	if [ -h "${BENCH_LOCK_LOG:?}" ] || { [ -e "$BENCH_LOCK_LOG" ] && [ ! -f "$BENCH_LOCK_LOG" ]; }; then' '	if false; then' t_lock_release_fifo:open=lock.log || mfail=1
mutant release-record-any core/lock.sh '[ -e "$_lu_f" ] && [ ! -f "$_lu_f" ]' 'false' t_lock_release_fifo:record=fifo || mfail=1
# A link there read, and frees the lock by what it names; a record that
# cannot be seen taken for a hand record; a directory's removal without -r,
# which removes nothing, and a link's with it.
mutant release-record-link core/lock.sh '		if [ -h "$_lu_f" ] || {' '		if {' t_lock_release_fifo:record=link || mfail=1
mutant record-unseen-hand core/lock.sh '[ -e "$_lu_f" ] && [ ! -f "$_lu_f" ]' '[ ! -f "$_lu_f" ]' t_core_id || mfail=1
mutant hand-rm-directory core/lock.sh '	if [ -d "$_lh_f" ] && [ ! -h "$_lh_f" ]; then _lh_o=-rf; fi' '	:' t_lock_release_fifo:record=directory || mfail=1
mutant hand-rm-link core/lock.sh '	if [ -d "$_lh_f" ] && [ ! -h "$_lh_f" ]; then' '	if [ -d "$_lh_f" ]; then' t_lock_release_fifo:record=dirlink || mfail=1
# The bridge's leading-zero guard (review round 1, security I1): an older
# holder's child= of 00 or 01 taken for a process group, so it is live for
# ever. It needs no older tree, so it runs everywhere.
mutant bridge-zero-accepted core/lock.sh "	'' | 0* | 1 | *[!0-9]*) return 1 ;;" "	'' | 1 | *[!0-9]*) return 1 ;;" t_lock_bridge_zero || mfail=1
# lock status and the bridge (FIX324), with no older tree: an older tree's
# holder not shown (lock=free); a lock shell waiting in bench_lock_old_take
# shown as lock=held; one that holds <state>/lock shown as waiting; the
# lock shell's give-up line not naming this tree's lock shell.
mutant status-no-bridge core/lock.sh '	if bench_lock_old_other; then' '	if false; then' t_lock_bridge_status || mfail=1
mutant status-waiting-as-held core/lock.sh '			[ "$_ls_a" = "$_ls_bt" ] || _ls_w=waiting' '			:' t_lock_bridge_status || mfail=1
mutant status-held-as-waiting core/lock.sh '			[ "$_ls_a" = "$_ls_bt" ] || _ls_w=waiting' '			_ls_w=waiting' t_lock_bridge_status || mfail=1
mutant giveup-says-older core/lock.sh '	if bench_lock_token_held "$(bench_kv "$BENCH_LOCK_OLDH" token)"; then' '	if false; then' t_lock_bridge_status || mfail=1
# The bridge's removal trigger (FIX324): a meeting with an older holder not
# logged; its date not shown; a holder of this tree logged as an older one.
mutant bridge-not-logged core/lock.sh "	printf \"%s met an older tree's holder" "	: \"%s met an older tree's holder" t_lock_bridge_status || mfail=1
mutant status-no-trigger core/lock.sh '	if [ -n "$_ls_o" ]; then' '	if false; then' t_lock_bridge_status || mfail=1
mutant bridge-logs-own core/lock.sh '		elif bench_lock_old_elder; then' '		elif :; then' t_lock_bridge_status || mfail=1
# TASK320: bridge-older= printed before the grants, and a line of a kind of
# its own
mutant status-older-first bench.sh 'bench_lock_status ;;' "bench_lock_status | awk '/^bridge-older=/ { print; next } { a[++n] = \$0 } END { for (i = 1; i <= n; i++) print a[i] }' ;;" t_lock_status_grammar || mfail=1
mutant status-unknown-kind core/lock.sh '_ls_cpu="cpu=$_ls_a' '_ls_cpu="units=$_ls_a' t_lock_status_grammar || mfail=1
# FIX493: the second look at the holder, once its token names no hold,
# gone; or it compares the whole text.
mutant hold-one-look core/lock.sh '	[ -z "$BENCH_LOCK_OLDH" ] || [ "$(bench_kv "$(bench_lock_old_holder)" token)" = "$(bench_kv "$BENCH_LOCK_OLDH" token)" ]' '	:' t_lock_hold_ends || mfail=1
mutant hold-same-text core/lock.sh '	[ -z "$BENCH_LOCK_OLDH" ] || [ "$(bench_kv "$(bench_lock_old_holder)" token)" = "$(bench_kv "$BENCH_LOCK_OLDH" token)" ]' '	[ "$(bench_lock_old_holder)" = "$BENCH_LOCK_OLDH" ]' t_lock_hold_ends || mfail=1
# FIX324 review round 1: a lock run that passes through under an older
# tree's hold logs no meeting (correctness I1).
mutant bridge-passthrough-unlogged core/lock.sh '	bench_lock_old_met # under that hold: met it' '	:' t_lock_bridge_log:passthrough || mfail=1
# FIX324 review round 1, security I1 (FIX106's queue-fifo-status is the
# precedent): <state>/bridge.log read by lock status, or appended to by a
# lock run, whatever its type (a FIFO hangs either; a link is followed).
mutant bridge-log-read-any core/lock.sh '	if [ -f "$_ls_f" ] && [ ! -h "$_ls_f" ]; then' '	if :; then' t_lock_bridge_log:fifo || mfail=1
mutant bridge-log-append-any core/lock.sh '	if [ -h "$_om_f" ] || { [ -e "$_om_f" ] && [ ! -f "$_om_f" ]; }; then' '	if false; then' t_lock_bridge_log:fifo || mfail=1
# FIX324 review round 2, security I1: <state>/lock/holder read whatever its
# type (a FIFO there hangs lock status; a link is followed).
mutant bridge-holder-read-any core/lock.sh '	if [ -f "$_oh_f" ] && [ ! -h "$_oh_f" ]; then' '	if :; then' t_lock_bridge_log:holder || mfail=1
# FIX336: a dead older holder whose records are dead, with no older tree:
# the reclaim refusing while any record is there (the lock run gives up);
# a record whose liveness cannot be proven (unreadable, a link, an events
# file with no spawned line) taken as gone.
mutant dead-records-refused core/lock.sh '! bench_lock_old_live "$_or_h" && ! bench_lock_old_kept; then' '! bench_lock_old_live "$_or_h" && ! bench_lock_old_records; then' t_lock_bridge_dead_records:gone || mfail=1
mutant dead-records-unproven-gone core/lock.sh '			BENCH_LOCK_OLDBAD="${BENCH_LOCK_OLDBAD:+$BENCH_LOCK_OLDBAD,}$_rl_b"' '			BENCH_LOCK_OLDNONE="${BENCH_LOCK_OLDNONE:+$BENCH_LOCK_OLDNONE }$_rl_b"' t_lock_bridge_dead_records:kept=unreadable || mfail=1
# Review round 1: an empty untold.<digits> kept (spec I1); the name guards
# dropped, an untold.tmp.* record or a name with a blank taken as gone
# (correctness I1); another user's process taken as gone (security N1);
# an events file judged by its last spawned group alone (security N2); the
# give-up line of a reclaim that cannot finish naming the dead holder as
# the holder (correctness I2).
mutant dead-records-empty-kept core/lock.sh '	if [ -z "$_op_h" ] && [ -n "$_op_n" ]; then' '	if false; then' t_lock_bridge_dead_records:empty || mfail=1
# Round 3's own-name test rejects an untold.tmp.* record too, so
# dead-records-tmpname drops it as well.
mutant dead-records-tmpname core/lock.sh "		'' | 0* | 1 | *[!0-9]*) return 1 ;;" '' t_lock_bridge_dead_records:kept=tmpname 'if (c["pid"] != 1 || p "" != n "") exit 1' 'if (c["pid"] != 1) exit 1' || mfail=1
mutant dead-records-oddname core/lock.sh '	*[!A-Za-z0-9._-]*) return 1 ;;' '' t_lock_bridge_dead_records:kept=oddname || mfail=1
mutant dead-records-eperm-gone core/lock.sh "		*'not permitted'*) return 0 ;;" "		*'not permitted'*) ;;" t_lock_bridge_dead_records:kept=eperm1,eperm2,eperm3 || mfail=1
mutant dead-records-last-spawned core/lock.sh '		for _rl_p in $_op_i; do' '		for _rl_p in ${_op_i##* }; do' t_lock_bridge_dead_records:kept=twospawn || mfail=1
mutant dead-records-reclaim-unnamed core/lock.sh '			BENCH_LOCK_OLDKEEP="a reclaim that cannot finish' '			_ot_x="a reclaim that cannot finish' t_lock_bridge_dead_records:guard || mfail=1
# Review round 2's dead-records-untold-blank (a pid= with a blank judged by
# a blank-tolerant test, its ids never tested) has no counterpart since
# round 4: the liveness test tests every word the one parse gives, and the
# grammar refuses the blank (docs/runbook/FIX336.md, "Review round 4").
# Review round 3 (security I1): an untold.* record that names two ids
# judged by its first pid= line alone. Round 3's
# dead-records-spawned-dupfield (two pgid= fields, each reader taking
# another) has no counterpart since round 4: a line with two is not one
# the writer writes (dead-records-unknown-line), and no second reader is
# left to take the other.
mutant dead-records-untold-dup core/lock.sh 'if (c["pid"] != 1 || p "" != n "") exit 1' 'if (0) exit 1' t_lock_bridge_dead_records:kept=dup2 || mfail=1
# Review round 4: a NUL dropped, not refused (nulsplit: a live id and
# digits behind a NUL read as one dead id); the liveness test re-reading an
# events file by path, which can disagree with the parse only on bytes
# the NUL test refuses, so that test goes too (nulfield: awk stops at the
# NUL and tests nothing); the one-pid= test alone (dup2b); the group= test
# (grpother); the unknown-line rejection (svlead).
mutant dead-records-nul core/lock.sh "tr '\\\\000' '!'" "tr -d '\\\\000'" t_lock_bridge_dead_records:kept=nulfield || mfail=1
mutant dead-records-reread core/lock.sh "tr '\\\\000' '!'" "tr -d '\\\\000'" t_lock_bridge_dead_records:kept=nulfield '		for _rl_p in $_op_i; do' '		for _rl_p in $(if [ "$_op_k" = s ]; then awk '"'"'$1 == "spawned" { print substr($3, 6) }'"'"' "$_rl_f"; else echo "$_op_i"; fi); do' || mfail=1
mutant dead-records-untold-pidcount core/lock.sh 'if (c["pid"] != 1 || p "" != n "") exit 1' 'if (p "" != n "") exit 1' t_lock_bridge_dead_records:kept=dup2b || mfail=1
mutant dead-records-untold-group core/lock.sh 'if (g != "" && g != p) exit 1' 'if (0) exit 1' t_lock_bridge_dead_records:kept=grpother || mfail=1
mutant dead-records-unknown-line core/lock.sh '		{ bad = 1 }' '		{ next }' t_lock_bridge_dead_records:kept=svlead || mfail=1
# Review round 4 (correctness I1): start=? refused, so a plain pid record
# that d93444d38 wrote when ps gave no start keeps the lock (start=?).
mutant dead-records-start-unknown core/lock.sh 'n != "" && /^start=[A-Za-z0-9: ?-]*$/' 'n != "" && /^start=[A-Za-z0-9: -]*$/' t_lock_bridge_dead_records:start || mfail=1
# The bridge to the older tree's mkdir lock (security I1): lock run asking
# the grant at once while the older tree holds; the lock shell writing no
# old-format holder. Run only where git gives the older tree: elsewhere
# the case skips, and they could not fail.
if bridge_old "${tmp:?}/bridge-old" 2> /dev/null; then
	mutant bridge-no-prewait core/lock.sh '	bench_lock_old_wait "$_ru_set" "$_ru_wait" "$_ru_t0"' '	:' t_lock_bridge:hold || mfail=1
	mutant bridge-no-holder core/lock.sh '	bench_lock_old_take $(($(date +%s) - $(bench_lock_since "$_lh_asked") + _lh_wait)) || _lh_st=$?' '	: || _lh_st=$?' t_lock_bridge:hold || mfail=1
	# Review round 2: a call under the older tree's hold sent to the grant,
	# which replaces BENCH_LOCK_TOKEN; the caller's own older holder not
	# told apart; a dead older holder not reclaimed; the grant given the
	# whole BENCH_LOCK_WAIT again after the pre-wait.
	mutant bridge-token-replaced core/lock.sh '	if bench_lock_old_mine; then' '	if false; then' t_lock_bridge:nest || mfail=1
	mutant bridge-no-oldown core/lock.sh '			BENCH_LOCK_OLDOWN=1' '			:' t_lock_bridge:nest || mfail=1
	mutant bridge-no-reclaim core/lock.sh '			if bench_lock_old_reclaim "$(bench_kv "$BENCH_LOCK_OLDH" token)"; then continue; fi' '			:' t_lock_bridge:dead || mfail=1
	mutant covers-no-old-hold core/lock.sh '	bench_lock_token_held "${BENCH_LOCK_TOKEN:-}" || return 0' '	bench_lock_token_held "${BENCH_LOCK_TOKEN:-}" || return 1' t_lock_bridge:drift || mfail=1
	mutant record-no-old-hold core/lock.sh '	elif bench_lock_caller_holds; then' '	elif bench_lock_token_held "${BENCH_LOCK_TOKEN:-}"; then' t_lock_bridge:record || mfail=1
	mutant bridge-made-unmarked core/lock.sh '			BENCH_LOCK_BRIDGE=made' '			:' t_lock_bridge:made || mfail=1
	mutant bridge-token-before-live core/lock.sh '		if ! bench_lock_old_live "$BENCH_LOCK_OLDH"; then' '		if ! bench_lock_old_live "$BENCH_LOCK_OLDH" && [ "$_ob_t" != "${BENCH_LOCK_TOKEN:-}" ]; then' t_lock_bridge:deadmine || mfail=1
	mutant_next '--events 9' bridge-wait-twice core/lock.sh '--wait "$_ru_left"' '--wait "$_ru_wait"' t_lock_bridge:bound || mfail=1
	# FIX324: a pre-3b-1 tree's dead holder whose records live, taken as
	# dead (the grant is asked, with no waiting line); and that with the
	# reclaim's own records test dropped (its holder file is deleted). Run
	# only where git gives that tree too.
	if bridge_pre "${tmp:?}/bridge-pre" 2> /dev/null; then
		mutant bridge-records-ignored core/lock.sh '			bench_lock_old_kept || return 1' '			return 1' t_lock_bridge:records || mfail=1
		mutant bridge-records-reclaimed core/lock.sh '			bench_lock_old_kept || return 1' '			return 1' t_lock_bridge:records '! bench_lock_old_live "$_or_h" && ! bench_lock_old_kept; then' '! bench_lock_old_live "$_or_h"; then' || mfail=1
		# Review round 1 (security N1, correctness N2): the bridge=held
		# line's rm -rf shown whatever runs, a live recorded group included.
		mutant bridge-rm-beside-live core/lock.sh '		if [ "$_sb_a" = no ] && [ "$_sb_u" = none ]; then' '		if :; then' t_lock_bridge:records || mfail=1
	else
		item no-pre-3b1-tree echo "$me: git gives no tree older than 3b-1, so the mutants bridge-records-ignored, bridge-records-reclaimed and bridge-rm-beside-live are not run"
	fi
else
	item no-mkdir-tree echo "$me: git gives no tree with the mkdir lock, so the mutants bridge-no-prewait, bridge-no-holder, bridge-token-replaced, bridge-no-oldown, bridge-no-reclaim, covers-no-old-hold, record-no-old-hold, bridge-made-unmarked, bridge-token-before-live and bridge-wait-twice are not run"
fi
# The waiting-line watcher on kill -0 again, which a zombie grant
# answers: a caller that reads to EOF before it reaps waits for ever.
mutant watch-zombie-alive core/lock.sh '	while bench_pid_running "$1" && [ "$(date +%s)" -le "$_lw_end" ]; do' '	while bench_pid_alive "$1"; do' t_lock_needs || mfail=1
mutant stale-unlisted core/lock.sh '		[ -d "$_ls_d" ] && [ ! -h "$_ls_d" ] || continue' '		continue' t_lock_needs || mfail=1
# A held/ entry whose name bench_lock_hold refuses listed raw (security
# N2: a newline in it forges a status line).
mutant stale-raw-name core/lock.sh '		bench_lock_hold "$_ls_y" || continue' '		bench_lock_hold "$_ls_y" || :' t_lock_needs || mfail=1
# The waiting line never said; the lock.log rows not written.
mutant watch-silent core/lock.sh 'bench_note "waiting for the lock (needs $2)$_lw_w; at most $3 s"' ':' t_lock_exclusion || mfail=1
mutant log-no-granted core/lock.sh 'bench_lock_log "granted label=' ': "granted label=' t_lock_queue_status || mfail=1
mutant log-no-freed core/lock.sh 'bench_lock_log "freed label=' ': "freed label=' t_lock_queue_status || mfail=1
# The grant's --dir ending in / (the grant refuses it, 64).
mutant grant-dir-slash core/lock.sh 'BENCH_LOCK_GRANT=${_li_p%/}/grant' 'BENCH_LOCK_GRANT=${_li_p%/}/grant/' t_lock_exclusion || mfail=1
# The refusal case: not_quiet that always says quiet.
mutant not-quiet-says-quiet bench.sh '	[ -n "$_nq_bad" ]' '	false' t_put_refused || mfail=1
# TASK258 slice 3b-1 rework: bench_lock_hold takes any non-empty token,
# so ../esc names a directory outside <state>/held: hold-any-token.
mutant hold-any-token core/lock.sh "	'' | *[!A-Za-z0-9-]*) return 1 ;;" "	'') return 1 ;;" t_core_id || mfail=1
# FIX184, round 1: a group record expires once ps shows a process with its
# id that started after the record was written: the reader ignoring
# written=, and the record written without it.
mutant record-ignores-written core/lock.sh 'if bench_lock_untold_reused "$_lu_p" "$(bench_kv "$_lu_h" written)"; then continue; fi' ':' t_core_id || mfail=1
mutant record-no-written core/lock.sh '_lk_w=$(bench_lock_now)' '_lk_w=' t_core_id || mfail=1
# FIX184, round 2: every start time and written= is in UTC, whatever the
# caller's TZ: the start time read in the caller's zone, and written=
# written in it.
mutant start-read-local core/lock.sh '_ur_n=$(LC_ALL=C TZ=UTC0 ps ' '_ur_n=$(LC_ALL=C ps ' t_core_id || mfail=1
mutant written-local core/lock.sh "$(printf '\t\t')TZ=UTC0" "$(printf '\t\t'):" t_core_id || mfail=1
# Review round 2: a failed or empty ps reads as dead (the helper, or the
# head check back to bench_pid_running), at the temporaries, in lock
# status for a zombie, and a link read as a ticket.
# A maker that backs off (three tabs: the arrival's own enqueue has one), and a waiter whose ticket is gone, take a new key.
mutant leading-zero-accepted core/common.sh "'' | *[!0-9]* | 0?*) return 1 ;;" "'' | *[!0-9]*) return 1 ;;" t_leading_zero || mfail=1
# TASK166: the quiet evidence.
mutant gate-no-hold core/snap.sh '[ $((_gt_now - _gt_since)) -lt "$_gt_hold" ] || break' 'break' t_gate:wait || mfail=1
mutant gate-no-reading core/snap.sh "'BEGIN { exit !(g <= lg && c <= lc) }'" "'BEGIN { exit 0 }'" t_gate:bound || mfail=1
mutant foreign-gpu-ignored core/snap.sh "'BEGIN { exit !(g > l) }'" "'BEGIN { exit 1 }'" t_gate:foreign || mfail=1
mutant cases-no-description bench.sh '"${_cs_d:-(no description)}"' '""' t_cases || mfail=1
mutant cases-unread bench.sh '|| bench_die 2 "cannot read the case file $_cs_f"' '|| :' t_cases || mfail=1
mutant case-error-bare core/case.sh ': bench.sh cases lists the cases; to add one,' ';' t_cases || mfail=1
# one field renamed on one side, and refused for that field (TASK399)
record_runner() {
	R=${tmp:?}/mutant.record-runner
	cp -R "$REAL" "$R" && lit "$R/bench.sh" 'quiet=%s game_mode=' 'quiet_runs=%s game_mode='
}
record_reader() {
	ACCEPT=${tmp:?}/mutant.record-reader
	cp "$REAL/../card-acceptance.sh" "$ACCEPT" && lit "$ACCEPT" 'f["quiet"]' 'f["quiet_runs"]'
}
own_mutant record-runner record_runner t_record 'the line the runner printed is not refused for its stub alone' 'does not say quiet=yes' || mfail=1
own_mutant record-reader record_reader t_record 'the line the runner printed is not refused for its stub alone' 'does not say quiet=yes' || mfail=1
mutant put-not-quiet bench.sh 'if not_quiet "${BENCH_TMP:?}/new" new; then' 'if false; then' t_gate:bound || mfail=1
# FIX301: every caller covered, a stranger's drift runs beside a timing hold
mutant covers-any-caller core/lock.sh '	bench_lock_caller_holds || return 1' '	:' t_drift_waits || mfail=1
mutant drift-not-quiet bench.sh 'if not_quiet "${BENCH_TMP:?}/new" re-measured; then' 'if false; then' t_drift_quiet || mfail=1
mutant compare-flag-unknown bench.sh "do printf '%s" "do : '%s" t_gate:flag || mfail=1
mutant prewarm-not-run core/measure.sh '[ "$_pw_left" -gt 0 ] || break' 'break' t_prewarm:length || mfail=1
mutant drift-no-prewarm bench.sh '	bench_prewarm' '	:' t_prewarm:length || mfail=1
mutant no-snapshot core/measure.sh "sed 's/^/snap.before./'" ": sed 's/^/snap.before./'" t_store || mfail=1
mutant no-freq core/measure.sh 'bench_freq_window "${BENCH_TMP:?}/freq.before"' ': "${BENCH_TMP:?}/freq.before"' t_store || mfail=1
mutant marker-not-written core/lock.sh 'if [ -n "$_lh_quiet" ]; then bench_quiet_mark "$_lh_label" "$$"; fi' ':' t_quiet_marker || mfail=1
mutant marker-expires-9 core/lock.sh '	bench_is_uint_max "${_ql_e:-x}" 10' '	bench_is_uint "${_ql_e:-x}"' t_quiet_marker || mfail=1
mutant marker-not-removed core/lock.sh '	bench_quiet_release' '	:' t_quiet_marker || mfail=1
mutant freq-unweighted core/freq.c 'wsum += r * y->mhz[k];' 'wsum += r;' t_freq || mfail=1
mutant snap-key-drift core/snap.sh "'lowpower=%s" "'lowpwr=%s" t_snap_system || mfail=1
mutant snap-powermode-lost core/snap.sh ' || $1 == "powermode"' '' t_snap_lowpower || mfail=1
# Review round 1 (TASK166).
mutant top-argv core/snap.sh 'ps -A -r -o pcpu= -o ucomm=' 'ps -A -r -o pcpu= -o comm=' t_snap_argv || mfail=1
mutant freq-reason-lost core/snap.sh 'if [ -n "$_fw_r" ]; then' 'if false; then' t_freq_reason || mfail=1
mutant gate-poll-unchecked bench.sh 'bench_die 2 "BENCH_GATE_POLL is a number of seconds, at least 0.01"' ':' t_gate_poll || mfail=1
mutant ttl-unchecked bench.sh 'bench_is_uint "${BENCH_QUIET_TTL:-3600}" ||' 'true ||' t_leading_zero || mfail=1
mutant probe-after-gate core/measure.sh '	bench_freq_init' '	:' t_probe_first || mfail=1
mutant snap-source-lost core/snap.sh 'if [ -n "${BENCH_SNAP_READER:-}" ]; then echo stub; else echo system; fi' 'echo system' t_store || mfail=1
mutant source-stub-lost bench.sh '{ st = 1 }' '{ st = 0 }' t_drift || mfail=1
mutant settle-no-poll core/snap.sh 'bench_snap gate "${BENCH_TMP:?}/settle"' ': > "${BENCH_TMP:?}/settle"' t_settle:fall || mfail=1
mutant settle-not-flagged core/snap.sh '[ "$BENCH_SETTLE" != unsettled ] ||' 'true ||' t_settle:stays || mfail=1
mutant settle-nap-uncut core/snap.sh 'then _st_nap=$_st_left; fi' 'then :; fi' t_settle:nap || mfail=1
mutant settle-zero-polls core/measure.sh '	bench_settle "${BENCH_TMP:?}/snap.after"' '	BENCH_SETTLE=0' t_settle:stays || mfail=1
mutant settle-no-nap core/snap.sh '		bench_nap "$_st_nap"' '		:' t_settle:nap || mfail=1
mutant poll-digits-unbounded core/common.sh '[ "${#1}" -le 12 ]' 'true' t_gate_poll || mfail=1
mutant bounded-grace-lost core/common.sh '	bench_bounded_run "$1" "${BENCH_STOP_GRACE:-10}"' '	bench_bounded_run "$1" 10' t_bounded || mfail=1
mutant digit-cap-dropped core/common.sh '	bench_is_uint_max "$1" 9' '	bench_is_uint_max "$1" 99' t_digit_cap || mfail=1
mutant digit-cap-crc core/common.sh '! bench_is_uint_max "$_bh_a" 10' '! bench_is_uint_max "$_bh_a" 9' t_digit_cap || mfail=1
# the lock grace unclamped: twice a 9-digit BENCH_STOP_GRACE is 10 digits, which the supervisor refuses
mutant lock-grace-unclamped core/lock.sh '	if [ "$_lg_g" -ge 500000000 ]; then' '	if false; then' t_digit_cap || mfail=1
# The TASK221 slice 2 hold (#758): a refused supervisor's reason is said
# where the bounded command's standard error is sent away.
mutant sv-reason-host core/host.sh '		bench_sv' '		:' t_sv_path:reason=host || mfail=1
# Each snap.sh call site alone (review round 5): the line before its
# bounded call.
mutant_next 'bench_bounded 15 top' sv-reason-top core/snap.sh 'bench_sv' ':' t_sv_path:reason=system || mfail=1
mutant_next 'bench_bounded 15 ioreg' sv-reason-ioreg core/snap.sh 'bench_sv' ':' t_sv_path:reason=notop || mfail=1
mutant_next 'bench_bounded 30 "$BENCH_SNAP_READER"' sv-reason-reader core/snap.sh 'bench_sv' ':' t_sv_path:reason=reader || mfail=1
mutant_next 'bench_bounded 120 cc' sv-reason-freqinit core/snap.sh 'bench_sv' ':' t_sv_path:reason=freqinit || mfail=1
mutant_next '"$BENCH_FREQ_BIN" dump' sv-reason-freqdump core/snap.sh 'bench_sv' ':' t_sv_path:reason=freqdump || mfail=1
mutant_next '"$BENCH_FREQ_BIN" delta' sv-reason-freqwindow core/snap.sh 'bench_sv' ':' t_sv_path:reason=freqwindow || mfail=1
# Review round 5: the cksum key's refusal never matching, and the cksum key
# taken with shasum on PATH.
mutant novalid ../lib/supervise.sh 'if ! sv_crc "$_sv_a" || ! sv_crc "$_sv_b"; then' 'if false; then' t_sv_path:digest || mfail=1
mutant alwayscrc ../lib/supervise.sh 'if command -v shasum > /dev/null 2>&1; then' 'if false; then' t_sv_path:digest || mfail=1
# Review round 5: each CRC's range unchecked, so a 10-digit value above
# 4294967295 names a 9-hex half.
mutant crc-no-range ../lib/supervise.sh '[ "${#1}" -le 10 ] && [ "$1" -le 4294967295 ]' '[ "${#1}" -le 10 ]' t_sv_path:digest || mfail=1
# Last: it writes into the throwaway repository's work tree.
mutant store-in-repo core/store.sh 'bench_outside_repo "$BENCH_STORE_ROOT" "the store (BENCH_STORE)"' ':' t_store_guard || mfail=1
items_end
[ "$mfail" -eq 0 ] || exit 1
_ok=1
exit 0
