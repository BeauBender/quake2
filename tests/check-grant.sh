#!/bin/bash
# tests/check-grant.sh -- the heavy-job lock's grant of declared resources
# (TASK258 slices 2 and 3a, record 0017): scripts/lib/grant.c. bash 3.2; needs cc.
#
# The parts, in order:
#
#   builds    grant.c builds clean with -Wall -Wextra -Werror, and with
#             -fsanitize=address,undefined.
#   cases     the cases of record 0017, section 5, slice 2, against the
#             build and then against the sanitizer build:
#               cpu-together    two cpu jobs are granted together
#               timing-drains   a timing job asked while one of two cpu
#                               jobs still runs waits for it to end (its
#                               command writes "2 ends" on the timing
#                               job's event stream, before "granted
#                               timing"), and a cpu job asked after it
#                               waits behind it, though a cpu unit is free
#               display-serial  two display jobs are serialized
#               undeclared-cpu  a job with no --needs takes cpu: a third
#                               waits while two hold cpu
#               nested-pass     a nested call inside its grant passes
#                               through
#               nested-refused  a nested call that needs more is refused
#                               at once
#               kill-frees      a holder ended with KILL frees its grant,
#                               though a process its command started in a
#                               group of its own still runs, and that
#                               process's nested call, with the
#                               dead holder's token, is granted as any
#                               other call, not passed through
#               order           an earlier waiter keeps its place: one that
#                               wants display and cpu, waiting on a busy
#                               display, holds back a later cpu-only job
#                               (rule 3)
#               dead-waiter     a waiter ended with KILL does not keep its
#                               place: a later display job is granted once
#                               the holder ends
#               burst           10 rounds of 16 cpu calls at once (started
#                               by one write on a fifo), with 16 cpu units:
#                               every one exits 0 (the guard)
#               wait-bound      a display call with --wait 1, behind a
#                               display holder, says timeout and exits 75
#               guard-bound     a call with --wait 1, while a helper holds
#                               the guard, says timeout and exits 75
#               cpu-mismatch    two --cpu counts on one idle state both
#                               run (FIX323); while a hold of 4 runs,
#                               another --cpu is refused (78) and says how
#                               to recover, and no --cpu takes the 4
#               cpu-overlap     beside a hold of count 1, --cpu 2 is
#                               refused and takes no second unit, and no
#                               --cpu waits for the one unit; --status
#                               ends with cpu=1 held=1
#               cpu-requeue     a waiter that decided its count on an idle
#                               state decides again when woken: it takes
#                               the count an earlier waiter was granted
#                               under, and waits
#               cpu-older       an older tree's grant (grant.c at
#                               $OLD_GRANT, which reads the count once,
#                               when it asks) waits with count 1 behind a
#                               --cpu 2 waiter on an idle state: the --cpu
#                               2 is refused (78) rather than recording 2
#                               under it, so the older hold of count 1
#                               never runs beside a hold of count 2 (a
#                               call with no --cpu waits for its one unit)
#               cpu-stale       the count a hold that has ended left in
#                               the state binds no one: on a record of 2,
#                               two --cpu-default 1 calls that queue
#                               together behind a display hold count 1
#                               and run one after the other
#               cpu-junk        junk as the state's cpu count while a hold
#                               of count 1 runs: --cpu-default 1 is refused
#                               (70), and --status ends with cpu=? held=1
#             and those of slice 3a:
#               fifo-planted    fifos planted as a ticket and as the holder
#                               file of the call's GRANT_TOKEN are skipped:
#                               the call is granted, and they stay
#               token-hex       a live holder file whose name is not 16 hex
#                               digits does not let a call pass through
#               wait-zero       --wait 0 behind a holder is one try: timeout,
#                               75, at once
#               wait-cap        --wait 1000000000 is refused (64), 999999999
#                               is not
#               first-decision  a call's "timeout" (--wait 0) waits on a full
#                               event fifo: its ticket is gone and the guard
#                               is free meanwhile (FIX315)
#               decision-guarded  a call's first decision is made under the
#                               guard (a copy of the grant stops inside it)
#               burst-mixed     5 rounds of 16 timing, display and cpu calls
#                               at once: every one exits 0, and the commands
#                               show no timing job beside another job and no
#                               two display jobs together
#               alarm-blocked   a call started with SIGALRM blocked keeps its
#                               --wait bound
#               alarm-ignored   a call started with SIGALRM ignored keeps it
#               chld-ignored    a call started with SIGCHLD ignored returns
#                               its command's status
#               int-kept        an inherited ignore on INT is kept for the
#                               command; a default INT stays default
#               ttou-kept       the same for TTOU, which the grant changes
#                               only in the command's child (the gate
#                               ignores it: FIX313)
#               hup-kept        the same for HUP (nohup), and a holder
#                               started with HUP ignored catches no HUP
#               quit-kept       the same for QUIT
#               passthrough-signals  a command the grant starts and one a
#                               nested call passes through both get their
#                               caller's ignored set and mask (USR1 and
#                               TERM blocked; PIPE not ignored), but for
#                               TERM, unblocked in the started command
#                               alone
#               dir-link        a state directory given as a link is refused
#               status          --status lists the holder (pid, command pid,
#                               since) and the live waiters in queue order,
#                               and no dead ticket or holder file
#             and those of the slice 3a review panel:
#               dir-dot         a state directory named with a last
#                               component . or .. is refused (64), and
#                               nothing is written there
#               term-blocked    a call started with TERM blocked passes a
#                               TERM on to its command
#               term-ignored    a call started with TERM ignored, sent a
#                               HUP while its command runs, ends that
#                               command (KILL) and exits 137
#               label-c1        a C1 control in a label, as a stray byte or
#                               as UTF-8, shows as '?' in --status
#               seq-hardlink    a hard link planted as seq is refused (70),
#                               and the file it links to is left alone
#             and those of FIX315:
#               refusal-blocked  a call refused with 78 whose message waits
#                               on a full fifo has left the queue and freed
#                               the guard
#               error-blocked   the same for a call that fails (70) once it
#                               has taken its units, which are free too
#               status-blocked  --status whose reader stops after one line
#                               does not hold the guard
#               seq-corrupt     a counter that is not plain digits in 1 to
#                               LLONG_MAX-1 is refused (70) and not changed;
#                               an empty one starts at 1
#               ticket-names    live files named q.01, q.+1 and the like are
#                               no tickets: they hold no call back, bind no
#                               cpu count and are not shown
#               status-hostile  --status shows a holder file only by a name of
#                               16 hex digits, a pid and a time only as
#                               digits, and a label with no control byte
#               reaped          a TERM that comes once the command is reaped
#                               is not sent on to its pid (a copy of the
#                               grant sends it to itself there)
#             and that of FIX314 (the rule by which the group is stopped
#             and is gone, which the supervisor shares, has its cases and
#             its mutants in tests/check-supervise.sh, TASK372):
#               escapee         a timing job whose command leaves a process
#                               behind it (which ignores TERM and holds a
#                               lock) frees its grant only once that
#                               process is gone: a second timing job, asked
#                               while the first holds, finds the lock free
#               supervised-escapee  a timing job (--grace 30) whose command
#                               runs the supervisor (supervise.c, --grace
#                               3) over a process that ignores TERM and
#                               holds a lock, and is then KILLed: the
#                               supervisor's KILL ends the process before
#                               the grant's KILL ends the supervisor, so a
#                               second timing job finds the lock free
#               stopped         a command that is stopped and then
#                               continued keeps its cpu unit until it
#                               ends, and the grant exits with the
#                               command's own status (3)
#               quit-group      a timing job in a process group of its
#                               own, QUIT at its default (a terminal's
#                               Ctrl-\ to the caller's group): its command
#                               holds a lock; a second timing job, asked
#                               meanwhile, finds the lock free, and the
#                               grant exits 143 with its command gone
#               kill-group      a KILL to the grant alone: its watcher
#                               KILLs its command's group, so the locks
#                               the command and a process it started in
#                               that group hold are free within the bound
#               watcher-drops   the watcher holds none of the grant's
#                               descriptors once the command runs: with
#                               the command's group stopped (the watcher
#                               with it), a KILL to the grant frees its
#                               display unit at once
#               watcher-missing a command never runs without its watcher:
#                               at the highest open-file limit that leaves
#                               the command unrun, one descriptor short of
#                               the watcher's pipe, the grant says it
#                               cannot watch the group, runs nothing and
#                               exits 127
#               watcher-readdir the same as watcher-drops with a copy of the
#                               grant whose list of open descriptors ends
#                               in an error: the watcher closes the table
#               watcher-stopped TTIN, TTOU and TSTP to the command's group
#                               (what a terminal sends the group of a
#                               background read or write) do not stop the
#                               watcher (a copy of the grant whose watcher
#                               sends them), and a KILL to the grant then
#                               ends the group, though its command ignores
#                               HUP
#               start-stop      a terminal's stop to the caller's group that
#                               lands in the command, or in the watcher,
#                               before it has left that group (a copy of the
#                               grant sends it there, so the window is
#                               certain): once continued, the grant runs its
#                               command and ends
#               start-end       INT, TERM, HUP or QUIT to the caller's group
#                               in the watcher's window: the grant exits 143,
#                               its command's TERM, not 127
#               stop-stopped    a TERM to a grant whose command, which
#                               handles TERM, is stopped with the child it
#                               waits for: both are continued, the handler
#                               runs, and the unit is free
#               stop-again      the same with a command whose handler stops
#                               it again after each CONT: its handler runs,
#                               and it is KILLed after the --grace (137)
#               stop-ignored    the same with a command that runs and goes
#                               on after a TERM: KILLed after the --grace,
#                               and never sent a CONT
#               self-stop       the same under --self-stop: the command is
#                               not KILLed, and keeps the unit until it ends
#               tostop-unrun    a command that cannot be run, on a terminal
#                               set to "stty tostop": its child's message
#                               is written, and the grant exits 127
#   mutants   one one-line change to a copy of grant.c per case, each of
#             which must fail its own case for its own reason (the two of
#             the burst cases in one of up to four runs, see mutant).
#   helper    scripts/lib/grant.sh builds the grant into a scratch tool
#             cache, finds it there again, builds another when the shared
#             header changed, and refuses a cache that group or others may
#             write.
#   shape     no case waits on time: this file holds no sleep and no ps.
#
# Every case synchronises on the grant's own event lines (--events, a fifo
# per job) and on the end of a job's command, which reads one line from a
# fifo. This file opens every fifo read-write (<>), which never blocks, so
# no open can hang or be cut short by a signal (bash 3.2 does not restart
# an open that a signal interrupts), and a line written stays in the fifo
# until it is read. Every read of an event is bounded (read -t,
# CHECK_GRANT_BOUND seconds, 60; CHECK_GRANT_MUTANT_BOUND, 10, for the
# mutants), and every grant is given the same bound as its --wait. The
# check needs no lock.
set -u
export SUPERVISE_LEDGER=/dev/null # what this check starts is no use of the supervisor (TASK232)
LC_ALL=C
export LC_ALL
start=$SECONDS
root=$(cd "$(dirname "$0")/.." && pwd -P) || exit 1
# a sanitizer's report names no frame, so it never waits for atos (FIX358)
. "$root/tests/lib/sanitize.sh"
src=$root/scripts/lib/grant.c
BOUND=${CHECK_GRANT_BOUND:-60}
# part: the part of the check that runs now. An exit with a status that is
# not 0 and no FAIL line of this shell's own names it (the EXIT trap), so no
# failure is silent (FIX335).
part=start
said=

fail() {
	said=1
	echo "check-grant: FAIL: $*" >&2
	exit 1
}

command -v cc > /dev/null 2>&1 || fail "cc is not on PATH"
[ -f "$src" ] || fail "scripts/lib/grant.c is missing"
tmp=$(mktemp -d "${TMPDIR:-/tmp}/check-grant.XXXXXX") || fail "cannot make a temporary directory"
_ok=0
trap '_x=$?; [ "$_x" -ne 0 ] || [ "$_ok" = 1 ] || _x=1; [ "$_x" -eq 0 ] || [ -n "$said" ] || echo "check-grant: FAIL: exited $_x during $part" >&2; rm -rf "${tmp:?}"; [ "$_x" -eq 0 ] || exit "$_x"' EXIT
tmp=$(cd "${tmp:?}" && pwd -P) || fail "cannot read the temporary directory's physical path"

W="-Wall -Wextra -Werror"
SAN="-g -fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=undefined"
# the older grant of the cpu-older case: the last grant.c (before FIX323)
# that reads the state's cpu count once, when it takes its ticket. A
# shallow clone lacks it, and the case fails (CI checks out the full
# history).
OLD_GRANT=f4e1638685e2c4c201fb563aedb90134e43ac04d

# The jobs of one case: slot k (1 to 4) is a grant whose events come on
# fd k+2 (the fifo $cd/ek, opened read-write before the grant starts), and
# whose command by default reads one line from the fifo $cd/ck. (bash 3.2
# keeps descriptors of its own from 10 up, so the slots use 3 to 6, and the
# cases 7 and 8.) JW, when set, is the job's --wait instead of the bound;
# JP, when set, the helper's signal set-up the grant is started under (it
# execs the grant, so the job's pid is the grant's); JC and JD, when set,
# its --cpu and its --cpu-default; JG, when set, its --grace; JS, when set,
# gives it --self-stop.
# shellcheck disable=SC2034 # pids is read by the cleanup
pids=()
escaped=
stopped=
JW=
JP=
JG=
JS=

# job <slot> <needs or -> [cmd args...]: starts a grant on the slot
job() {
	_s=$1 _n=$2 _w=${JW:-$BOUND}
	shift 2
	mkfifo "${cd:?}/e$_s" "${cd:?}/c$_s" || fail "cannot make the fifos of job $_s"
	case $_s in
	1) exec 3<> "${cd:?}/e1" ;;
	2) exec 4<> "${cd:?}/e2" ;;
	3) exec 5<> "${cd:?}/e3" ;;
	4) exec 6<> "${cd:?}/e4" ;;
	esac
	[ $# -gt 0 ] || set -- /bin/sh -c 'read x < "$0"' "${cd:?}/c$_s"
	if [ "$_n" = - ]; then
		"$LH" sig "${JP:-none}" "$G" --dir "${cd:?}/state" --wait "$_w" ${JC:+--cpu "$JC"} ${JD:+--cpu-default "$JD"} ${JG:+--grace "$JG"} ${JS:+--self-stop} --events 3 -- "$@" 3> "${cd:?}/e$_s" 4<&- 5<&- 6<&- 7<&- 8<&- < /dev/null &
	else
		"$LH" sig "${JP:-none}" "$G" --dir "${cd:?}/state" --needs "$_n" --wait "$_w" ${JC:+--cpu "$JC"} ${JD:+--cpu-default "$JD"} ${JG:+--grace "$JG"} ${JS:+--self-stop} --events 3 -- "$@" 3> "${cd:?}/e$_s" 4<&- 5<&- 6<&- 7<&- 8<&- < /dev/null &
	fi
	pids[$_s]=$!
}

# ev <slot> <line> <reason>: the slot's next event is <line>
ev() {
	_l=
	case $1 in
	1) IFS= read -r -t "$BOUND" _l <&3 ;;
	2) IFS= read -r -t "$BOUND" _l <&4 ;;
	3) IFS= read -r -t "$BOUND" _l <&5 ;;
	4) IFS= read -r -t "$BOUND" _l <&6 ;;
	esac || _l="(no event within ${BOUND} s)"
	[ "$_l" = "$2" ] || bad "$3 (job $1 said '$_l', want '$2')"
}

# line7 <want> <reason>: the next line on fd 7 is <want>
line7() {
	IFS= read -r -t "$BOUND" _l <&7 || _l="(no line within ${BOUND} s)"
	[ "$_l" = "$1" ] || bad "$2 (it said '$_l', want '$1')"
}

# end <slot>: ends the slot's command (it is running: the slot was
# granted) with a line on its fifo, which stays open until its "freed"
end() {
	exec 8<> "${cd:?}/c$1"
	printf 'x\n' >&8
	ev "$1" freed "job $1 did not free its grant when its command ended"
	exec 8>&-
	wait "${pids[$1]}" 2> /dev/null
	pids[$1]=
}

# fin <slot>: the slot's command ended on its own; its status in _st
fin() {
	ev "$1" freed "job $1 did not free its grant when its command ended"
	_st=0
	wait "${pids[$1]}" 2> /dev/null || _st=$?
	pids[$1]=
}

bad() {
	echo "FAIL $cname: $*"
	exit 1
}

# the end of a case, pass or fail: TERM to each process this case started
# that is still waited for (a holder sends it on to its command), and a
# "stop" line to the command the kill case left running. The file "seen"
# first: without it a grant of late_grace's never ends its command
cleanup() {
	: > "${cd:?}/seen"
	for _p in "${pids[@]:-}"; do
		[ -n "$_p" ] || continue
		kill -s TERM "$_p" 2> /dev/null
		wait "$_p" 2> /dev/null
	done
	[ -z "$escaped" ] || printf 'stop\n' 1<> "${cd:?}/c1"
	[ -z "$stopped" ] || kill -s KILL -- "-$stopped" 2> /dev/null
}

# the command of the nested cases: the grant again, inside the job's own
# grant, with <needs> and its events on fd 5, the file $cd/nested
NEST='exec "$0" --dir "$1" --needs "$2" --events 5 -- /usr/bin/true 5> "$3"'

c_cpu_together() {
	job 1 cpu
	ev 1 "granted cpu" "a cpu job was not granted"
	job 2 cpu
	ev 2 "granted cpu" "a second cpu job was not granted beside the first"
	end 1
	end 2
}

c_timing_drains() {
	job 1 cpu
	ev 1 "granted cpu" "a cpu job was not granted"
	job 2 cpu /bin/sh -c 'read x < "$0"; echo "2 ends" > "$1"' "${cd:?}/c2" "${cd:?}/e3"
	ev 2 "granted cpu" "a second cpu job was not granted beside the first"
	# the timing job asks once job 1 has ended: its first decision sees one
	# cpu unit free and one held, at a known point
	end 1
	job 3 timing
	ev 3 "waiting busy" "the timing job did not wait for the cpu job that still runs"
	job 4 cpu
	ev 4 "waiting behind" "a cpu job asked after the timing job did not wait behind it"
	end 2
	ev 3 "2 ends" "the timing job was granted before both cpu jobs had ended"
	ev 3 "granted timing" "the timing job was not granted once both cpu jobs ended"
	end 3
	ev 4 "granted cpu" "the cpu job was not granted once the timing job ended"
	end 4
}

c_display_serial() {
	job 1 display
	ev 1 "granted display" "a display job was not granted"
	job 2 display
	ev 2 "waiting busy" "a second display job did not wait for the first"
	end 1
	ev 2 "granted display" "the second display job was not granted once the first ended"
	end 2
}

c_undeclared_cpu() {
	job 1 -
	ev 1 "granted cpu" "an undeclared job was not granted cpu"
	job 2 -
	ev 2 "granted cpu" "a second undeclared job was not granted cpu"
	job 3 -
	ev 3 "waiting busy" "a third undeclared job did not wait while two held cpu"
	end 1
	ev 3 "granted cpu" "the third undeclared job was not granted once a cpu job ended"
	end 2
	end 3
}

c_nested_pass() {
	job 1 "display cpu" /bin/sh -c "$NEST" "$G" "${cd:?}/state" cpu "${cd:?}/nested"
	ev 1 "granted display cpu" "the outer job was not granted"
	fin 1
	[ "$(cat "${cd:?}/nested")" = "passthrough cpu" ] ||
		bad "the nested call inside its grant was not passed through (it said '$(tr '\n' ' ' < "$cd/nested")')"
	[ "$_st" -eq 0 ] || bad "the outer job exited $_st, want 0"
}

c_nested_refused() {
	job 1 cpu /bin/sh -c "$NEST" "$G" "${cd:?}/state" display "${cd:?}/nested"
	ev 1 "granted cpu" "the outer job was not granted"
	fin 1
	[ "$(cat "${cd:?}/nested")" = "refused display" ] ||
		bad "the nested call that needs more was not refused at once (it said '$(tr '\n' ' ' < "$cd/nested")')"
	[ "$_st" -eq 69 ] || bad "the outer job exited $_st, want 69 (the refusal)"
}

c_kill_frees() {
	mkfifo "${cd:?}/up" "${cd:?}/on" || fail "cannot make the fifos of the kill case"
	exec 7<> "${cd:?}/up"
	# the command starts a process in a group of its own (lockhold's
	# pg-INT), which the grant's watcher does not KILL with the command's
	# group (FIX314): its fifo opened read-write, "up", then a line; on
	# "go" the nested call, with the token of the holder that is gone by then
	job 1 display /bin/sh -c '"$0" sig pg-INT /bin/sh -c "$1" "$2" "$3" "$4" "$5" "$6" "$7" & wait' "$LH" \
		'exec 9<> "$0"; echo up > "$1"; read x <&9; [ "$x" = go ] || exit 0
		exec "$2" --dir "$3" --needs display --wait "$4" --events 8 -- /usr/bin/true 8> "$5"' \
		"${cd:?}/c1" "${cd:?}/up" "$G" "${cd:?}/state" "$BOUND" "${cd:?}/on"
	ev 1 "granted display" "a display job was not granted"
	line7 up "the display job's command did not start"
	escaped=1
	kill -s KILL "${pids[1]}"
	wait "${pids[1]}" 2> /dev/null
	pids[1]=
	# the process its command started still runs, reading its fifo
	"$LH" -n "${cd:?}/state/u.display.0" ||
		bad "the display unit was still held after the holder was ended with KILL"
	exec 7<> "${cd:?}/on"
	printf 'go\n' 1<> "${cd:?}/c1"
	escaped=
	line7 "granted display" "the nested call with a dead holder's token was not granted as any other call"
	line7 freed "the nested call with a dead holder's token did not free its grant"
	job 2 display
	ev 2 "granted display" "a display job waited after the holder was ended with KILL"
	end 2
}

c_order() {
	job 1 display
	ev 1 "granted display" "a display job was not granted"
	job 2 "display cpu"
	ev 2 "waiting busy" "a display and cpu job did not wait for the display"
	job 3 cpu
	ev 3 "waiting behind" "a later cpu job was not held back by an earlier display and cpu waiter"
	end 1
	ev 2 "granted display cpu" "the display and cpu job was not granted once the display was free"
	ev 3 "granted cpu" "the held-back cpu job was not granted beside the display and cpu job"
	end 2
	end 3
}

c_dead_waiter() {
	job 1 display
	ev 1 "granted display" "a display job was not granted"
	job 2 display
	ev 2 "waiting busy" "a second display job did not wait for the first"
	kill -s KILL "${pids[2]}"
	wait "${pids[2]}" 2> /dev/null
	pids[2]=
	end 1
	job 3 display
	ev 3 "granted display" "a waiter ended with KILL kept its place in the queue"
	end 3
}

# each round's 16 calls start on one line each from one fifo, all written
# in one write, so they ask at nearly the same moment
c_burst() {
	_r=0
	while [ "$_r" -lt 10 ]; do
		mkfifo "${cd:?}/go$_r" || fail "cannot make the fifo of burst round $_r"
		exec 8<> "${cd:?}/go$_r"
		_k=10
		while [ "$_k" -lt 26 ]; do
			/bin/sh -c 'read x < "$0"; exec "$1" --dir "$2" --needs cpu --cpu 16 --wait "$3" -- /usr/bin/true' \
				"${cd:?}/go$_r" "$G" "${cd:?}/state" "$BOUND" 2>> "${cd:?}/burst.err" < /dev/null 8<&- &
			pids[$_k]=$!
			_k=$((_k + 1))
		done
		printf '\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n' >&8
		_k=10
		while [ "$_k" -lt 26 ]; do
			_st=0
			wait "${pids[$_k]}" || _st=$?
			pids[$_k]=
			[ "$_st" -eq 0 ] ||
				bad "a grant in a burst of 16 exited $_st, not 0 (round $_r: $(head -1 "${cd:?}/burst.err"))"
			_k=$((_k + 1))
		done
		exec 8>&-
		_r=$((_r + 1))
	done
}

c_wait_bound() {
	job 1 display
	ev 1 "granted display" "a display job was not granted"
	JW=1
	job 2 display
	JW=
	ev 2 "waiting busy" "a second display job did not wait for the first"
	ev 2 timeout "a display job with --wait 1 did not time out behind a display holder"
	_st=0
	wait "${pids[2]}" 2> /dev/null || _st=$?
	pids[2]=
	[ "$_st" -eq 75 ] || bad "the timed-out display job exited $_st, want 75"
	end 1
}

c_guard_bound() {
	mkdir -m 700 "${cd:?}/state" && mkfifo "${cd:?}/gh" "${cd:?}/gc" ||
		fail "cannot make the state and the fifos of the guard case"
	exec 7<> "${cd:?}/gh"
	exec 8<> "${cd:?}/gc"
	"$LH" "${cd:?}/state/guard" < "${cd:?}/gc" > "${cd:?}/gh" 7<&- 8<&- &
	pids[5]=$!
	line7 held "the helper did not take the guard"
	JW=1
	job 1 cpu /usr/bin/true
	JW=
	ev 1 timeout "a job with --wait 1 did not time out while the guard was held"
	_st=0
	wait "${pids[1]}" 2> /dev/null || _st=$?
	pids[1]=
	[ "$_st" -eq 75 ] || bad "the job that timed out on the guard exited $_st, want 75"
	printf 'x\n' >&8
	wait "${pids[5]}" 2> /dev/null
	pids[5]=
}

c_cpu_mismatch() {
	"$G" --dir "${cd:?}/state" --cpu 4 --wait "$BOUND" -- /usr/bin/true < /dev/null ||
		bad "the first call, with --cpu 4, failed"
	# the count belongs to the holds (FIX323): on the idle state, another runs
	_st=0
	"$G" --dir "${cd:?}/state" --cpu 2 --wait "$BOUND" -- /usr/bin/true < /dev/null 2> "${cd:?}/err" || _st=$?
	[ "$_st" -eq 0 ] ||
		bad "a call with --cpu 2 on an idle state that last counted 4 did not run (it exited $_st: $(cat "${cd:?}/err"))"
	# while a hold of 4 runs, another --cpu is refused and says how to recover
	JC=4 job 1 cpu
	ev 1 "granted cpu" "a cpu job with --cpu 4 was not granted on the idle state"
	_st=0
	"$G" --dir "${cd:?}/state" --cpu 2 --wait "$BOUND" -- /usr/bin/true < /dev/null 2> "${cd:?}/err" || _st=$?
	[ "$_st" -eq 78 ] || bad "a call with a different --cpu beside a running hold was not refused (it exited $_st, want 78)"
	grep -q 'the holds running now count 4 cpu units; run it again once they end' "${cd:?}/err" ||
		bad "the refusal does not name the count in force and how to recover (it said '$(cat "${cd:?}/err")')"
	# no --cpu: the count in force, 4, so three cpu jobs together
	job 2 cpu
	ev 2 "granted cpu" "a second cpu job was not granted"
	job 3 cpu
	ev 3 "granted cpu" "a third cpu job was not granted with the 4 cpu units in force"
	end 1
	end 2
	end 3
}

# a hold of count 1 runs: a call naming 2 is refused (78) and never takes a
# second unit beside it; a call with no --cpu takes the count 1 and waits
# for the one unit; --status ends with the count in force (FIX323)
c_cpu_overlap() {
	JC=1 job 1 cpu
	ev 1 "granted cpu" "a cpu job with --cpu 1 was not granted"
	_st=0
	"$G" --dir "${cd:?}/state" --cpu 2 --wait "$BOUND" -- /usr/bin/true < /dev/null 2> "${cd:?}/err" || _st=$?
	[ "$_st" -eq 78 ] && [ ! -e "${cd:?}/state/u.cpu.1" ] ||
		bad "a call naming --cpu 2 beside a hold of count 1 was not refused (it exited $_st)"
	job 2 cpu
	ev 2 "waiting busy" "a call with no --cpu beside a hold of count 1 did not wait for its one unit"
	"$G" --dir "${cd:?}/state" --status --wait "$BOUND" > "${cd:?}/st" || bad "--status failed"
	[ "$(sed -n '$p' "${cd:?}/st")" = "cpu=1 held=1" ] ||
		bad "--status did not end with the count in force ($(tr '\n' '|' < "$cd/st"))"
	end 1
	ev 2 "granted cpu" "the waiting cpu job was not granted once the hold of 1 ended"
	end 2
}

# the count is decided at every decision: a waiter that first decided
# while no cpu unit was held (counting 2, the default), woken by the grant
# of an earlier waiter's count 1, takes count 1 and waits for the one unit,
# never granted beside it (FIX323). Its grant here says "busy" at the first
# two decisions it makes once that earlier waiter has left the queue, the
# second one GRANT_TICK_MS after the first at the latest (FIX501).
c_cpu_requeue() {
	widen 's/^		if (first)$/		static int l; if (why[1] == 117 \&\& l++ < 2) ev("busy"); if (first)/'
	job 1 display
	ev 1 "granted display" "a display job was not granted"
	JC=1 job 2 "display cpu"
	ev 2 "waiting busy" "a display and cpu job with --cpu 1 did not wait for the display"
	G=${cd:?}/w.bin job 3 cpu
	ev 3 "waiting behind" "a cpu job did not wait behind the display and cpu job"
	end 1
	ev 2 "granted display cpu" "the display and cpu job was not granted once the display was free"
	ev 3 busy "a waiter that first decided on an idle state was granted beside a hold of another count"
	ev 3 busy "a waiter that did not take a held cpu unit at once was granted it later, beside the hold"
	end 2
	ev 3 "granted cpu" "the waiting cpu job was not granted once the hold of 1 ended"
	end 3
}

# trees on different commits run different grants on one state (grant.sh
# names its binary after its source). The older one (slot 3, --cpu 1, the
# only form an older lock.sh passes) reads the count once, when it asks:
# it records 1 on the fresh state and waits behind a --cpu 2 waiter (slot
# 2, display cpu, whose command ends at once) that waits for the display.
# The --cpu 2 may not record 2 under the older waiter: it is refused (78)
# at its next decision, and the older one is granted under 1. A call
# with no --cpu (slot 4) then takes 1 and waits for the one unit; granted,
# it would hold a second unit by a count of 2 beside the hold of count 1.
# The older grant reads the --cpu 2 waiter's ticket, which carries this
# grant's mark (FIX323), as before: its own --status shows that waiter's
# set, and it waits behind it (it read its set). The --status is read
# before the older call asks: until then the --cpu 2 waiter stays until the
# display is free, but from then on its next decision, one tick (200 ms)
# away at most, ends it, whether or not the --status has run (FIX422).
c_cpu_older() {
	git -C "$root" show "$OLD_GRANT:scripts/lib/grant.c" > "${cd:?}/grant-old.c" 2> "${cd:?}/git.err" ||
		fail "cpu-older: cannot read grant.c at $OLD_GRANT (a shallow clone?): $(cat "${cd:?}/git.err")"
	# shellcheck disable=SC2086 # the flag list
	cc -O2 $W -o "${cd:?}/grant-old" "${cd:?}/grant-old.c" > "${cd:?}/cc-old.log" 2>&1 ||
		fail "cpu-older: the older grant.c does not build: $(cat "${cd:?}/cc-old.log")"
	job 1 display
	ev 1 "granted display" "a display job was not granted"
	JC=2 job 2 "display cpu" /usr/bin/true 2> "${cd:?}/err2"
	ev 2 "waiting busy" "a display and cpu job with --cpu 2 did not wait for the display"
	"${cd:?}/grant-old" --dir "${cd:?}/state" --status --wait "$BOUND" > "${cd:?}/st-old" || bad "the older grant's --status failed"
	sed -n 2p "${cd:?}/st-old" | grep -Eq "^waiter=[0-9]+ needs=display,cpu pid=${pids[2]} since=[0-9]+ label=\$" ||
		bad "the older grant's --status did not read a marked ticket's set ($(tr '\n' '|' < "${cd:?}/st-old"))"
	G=${cd:?}/grant-old JC=1 job 3 cpu
	ev 3 "waiting behind" "the older grant's cpu job did not wait behind the --cpu 2 waiter"
	end 1
	ev 3 "granted cpu" "the older grant's cpu job was not granted once the --cpu 2 waiter had gone"
	job 4 cpu
	_l=
	IFS= read -r -t "$BOUND" _l <&6 || _l="(no event within ${BOUND} s)"
	if [ "$_l" != "waiting busy" ]; then
		"$G" --dir "${cd:?}/state" --status --wait "$BOUND" > "${cd:?}/st" 2>&1
		bad "an older tree's hold of count 1 ran beside a hold of count 2 (job 4 said '$_l', want 'waiting busy'; the state's cpu file says $(tr -d '\n' < "${cd:?}/state/cpu"); --status: $(tr '\n' '|' < "${cd:?}/st"))"
	fi
	_st=0
	wait "${pids[2]}" 2> /dev/null || _st=$?
	pids[2]=
	[ "$_st" -eq 78 ] && grep -q "an older tree's call waits for cpu units by a count of 1" "${cd:?}/err2" ||
		bad "the --cpu 2 waiter beside an older waiter of count 1 was not refused (it exited $_st, want 78: $(cat "${cd:?}/err2"))"
	"$G" --dir "${cd:?}/state" --status --wait "$BOUND" > "${cd:?}/st" || bad "--status failed"
	[ "$(sed -n '$p' "${cd:?}/st")" = "cpu=1 held=1" ] ||
		bad "--status beside the older hold did not end with cpu=1 held=1 ($(tr '\n' '|' < "$cd/st"))"
	end 3
	ev 4 "granted cpu" "the call with no --cpu was not granted once the older hold ended"
	end 4
}

# the count a hold that has ended left in the file "cpu" binds no one
# (FIX323, review round 2): a --cpu 2 run has ended, so the record says 2.
# Two calls with --cpu-default 1 (what bench.sh lock run passes with
# BENCH_LOCK_CPU unset) queue together behind a display hold: slot 2 wants
# display and cpu, slot 3 cpu. Neither ticket is an older tree's, so each
# decides as on an idle state: slot 2 is granted under 1 and records it
# (--status: cpu=1 held=1), and slot 3 waits for the one unit until slot
# 2 has ended; its command's own --status shows it alone, under 1. Taking
# each other's tickets as binding the record, both would count the stale
# 2 and run side by side.
c_cpu_stale() {
	"$G" --dir "${cd:?}/state" --cpu 2 --wait "$BOUND" -- /usr/bin/true < /dev/null ||
		bad "the seed call, with --cpu 2, failed"
	job 1 display
	ev 1 "granted display" "a display job was not granted"
	JD=1 job 2 "display cpu"
	ev 2 "waiting busy" "a display and cpu job with --cpu-default 1 did not wait for the display"
	JD=1 job 3 cpu /bin/sh -c 'exec "$0" --dir "$1" --status --wait "$2" > "$3"' "$G" "${cd:?}/state" "$BOUND" "${cd:?}/st3"
	ev 3 "waiting behind" "a cpu job with --cpu-default 1 did not wait behind the display and cpu job"
	end 1
	ev 2 "granted display cpu" "the display and cpu job was not granted once the display was free"
	"$G" --dir "${cd:?}/state" --status --wait "$BOUND" > "${cd:?}/st" || bad "--status failed"
	[ "$(sed -n '$p' "${cd:?}/st")" = "cpu=1 held=1" ] ||
		bad "two --cpu-default 1 calls that queued together took the count 2 of a hold that has ended (the state's cpu file says $(tr -d '\n' < "${cd:?}/state/cpu"); --status: $(tr '\n' '|' < "${cd:?}/st"))"
	end 2
	ev 3 "granted cpu" "the second --cpu-default 1 call was not granted once the first had ended"
	_p3=${pids[3]}
	fin 3
	[ "$_st" -eq 0 ] && [ "$(grep -c . "${cd:?}/st3")" -eq 2 ] &&
		grep -Eq "^held .* needs=cpu pid=$_p3 " "${cd:?}/st3" && [ "$(sed -n 2p "${cd:?}/st3")" = "cpu=1 held=1" ] ||
		bad "the second --cpu-default 1 call did not run alone under the count 1 (it exited $_st; its --status: $(tr '\n' '|' < "${cd:?}/st3"))"
}

# junk as the state's cpu count while a hold of count 1 runs: a call is
# refused (70) at its first decision, never counting by the junk (--wait 0,
# so a call that did would time out at once), and --status shows the count
# as '?' (FIX323)
c_cpu_junk() {
	JC=1 job 1 cpu
	ev 1 "granted cpu" "a cpu job with --cpu 1 was not granted"
	printf 'x\n' > "${cd:?}/state/cpu" || fail "cannot plant junk as the state's cpu count"
	_st=0
	"$G" --dir "${cd:?}/state" --cpu-default 1 --wait 0 -- /usr/bin/true < /dev/null 2> "${cd:?}/err" || _st=$?
	[ "$_st" -eq 70 ] && grep -q "the state's cpu count is not 1 to 16" "${cd:?}/err" ||
		bad "a call beside a hold, with junk as the state's cpu count, was not refused (it exited $_st, want 70: $(cat "${cd:?}/err"))"
	"$G" --dir "${cd:?}/state" --status --wait "$BOUND" > "${cd:?}/st" || bad "--status failed"
	[ "$(sed -n '$p' "${cd:?}/st")" = "cpu=? held=1" ] ||
		bad "--status with junk as the state's cpu count did not end with cpu=? held=1 ($(tr '\n' '|' < "$cd/st"))"
	end 1
}

# the token of the planted files: 16 hex digits, so only the file type
# keeps the call from reading it
c_fifo_planted() {
	mkdir -m 700 "${cd:?}/state" && mkfifo "${cd:?}/state/q.9" "${cd:?}/state/h.0123456789abcdef" ||
		fail "cannot plant the fifos"
	GRANT_TOKEN=0123456789abcdef
	export GRANT_TOKEN
	job 1 cpu
	ev 1 "granted cpu" "a call with a fifo planted as a ticket and as its token's holder file was not granted"
	end 1
	[ -p "${cd:?}/state/q.9" ] && [ -p "${cd:?}/state/h.0123456789abcdef" ] ||
		bad "a fifo planted as a ticket or a holder file was removed, not skipped"
}

c_token_hex() {
	mkdir -m 700 "${cd:?}/state" && mkfifo "${cd:?}/gh" "${cd:?}/gc" &&
		printf '31\n' > "${cd:?}/state/h.zzzzzzzzzzzzzzzz" || fail "cannot make the holder file of the token case"
	exec 7<> "${cd:?}/gh"
	exec 8<> "${cd:?}/gc"
	"$LH" "${cd:?}/state/h.zzzzzzzzzzzzzzzz" < "${cd:?}/gc" > "${cd:?}/gh" 7<&- 8<&- &
	pids[5]=$!
	line7 held "the helper did not lock the holder file"
	GRANT_TOKEN=zzzzzzzzzzzzzzzz
	export GRANT_TOKEN
	job 1 cpu
	ev 1 "granted cpu" "a live holder file whose name is not 16 hex digits let a call pass through"
	end 1
}

c_wait_zero() {
	job 1 display
	ev 1 "granted display" "a display job was not granted"
	_st=0
	"$G" --dir "${cd:?}/state" --needs display --wait 0 --events 7 -- /usr/bin/true 7> "${cd:?}/w0" < /dev/null 2> /dev/null || _st=$?
	[ "$_st" -eq 75 ] && [ "$(cat "${cd:?}/w0")" = timeout ] ||
		bad "a display call with --wait 0 behind a display holder did not time out at once (it exited $_st, said '$(tr '\n' ' ' < "$cd/w0")')"
	end 1
}

c_wait_cap() {
	_st=0
	"$G" --dir "${cd:?}/state" --wait 1000000000 -- /usr/bin/true < /dev/null 2> /dev/null || _st=$?
	[ "$_st" -eq 64 ] || bad "a --wait past 999999999 was not refused (it exited $_st, want 64)"
	"$G" --dir "${cd:?}/state" --wait 999999999 -- /usr/bin/true < /dev/null ||
		bad "--wait 999999999 was not taken"
}

# full: the fifo $cd/full, on fd 7, with no room for one more byte
full() {
	mkfifo "${cd:?}/full" || fail "cannot make the fifo of the $cname case"
	exec 7<> "${cd:?}/full"
	"$LH" fill "${cd:?}/full" || fail "the helper could not fill the fifo"
}

# guard_free <reason>: a helper that waits for the guard gets it
guard_free() {
	mkfifo "${cd:?}/gf" || fail "cannot make the helper's fifo of the $cname case"
	exec 9<> "${cd:?}/gf"
	"$LH" "${cd:?}/state/guard" < /dev/null > "${cd:?}/gf" 7<&- 9<&- &
	pids[5]=$!
	IFS= read -r -t "$BOUND" _l <&9 || _l=
	[ "$_l" = held ] || bad "$1"
	wait "${pids[5]}" 2> /dev/null
	pids[5]=
	exec 9<&-
}

# status2 <want> <reason>: the full fifo is read, and slot 2 then exits <want>
status2() {
	"$LH" drain "${cd:?}/full"
	_st=0
	wait "${pids[2]}" 2> /dev/null || _st=$?
	pids[2]=
	[ "$_st" -eq "$1" ] || bad "$2 exited $_st, want $1"
}

# the call's "timeout" (--wait 0, its first decision) waits on a full fifo;
# the helper sees its ticket made and gone (kqueue on the state, bounded),
# and the guard can be had then, though nobody reads the event (FIX315)
c_first_decision() {
	job 1 display
	ev 1 "granted display" "a display job was not granted"
	full
	"$G" --dir "${cd:?}/state" --needs display --wait 0 --events 8 -- /usr/bin/true 8> "${cd:?}/full" < /dev/null 2> /dev/null 7<&- &
	pids[2]=$!
	"$LH" gap "${cd:?}/state" 2 "$BOUND" || bad "the call with --wait 0 did not make and remove its ticket"
	guard_free "a call held the guard while nobody read its timeout"
	[ ! -e "${cd:?}/state/q.2" ] || bad "a call kept its place in the queue while nobody read its timeout"
	status2 75 "the call with --wait 0"
	end 1
}

# the grant under test here says "deciding" once it has decided, and waits
# for a byte before it goes on: the guard must be held meanwhile
c_decision_guarded() {
	widen 's/^		if (sg_now() >= deadline)$/		char c; ev("deciding"); (void)!read(open(getenv("Q"), O_RDONLY), \&c, 1); if (sg_now() >= deadline)/'
	job 1 display
	ev 1 "granted display" "a display job was not granted"
	mkfifo "${cd:?}/cue" || fail "cannot make the fifo of the decision-guarded case"
	exec 7<> "${cd:?}/cue"
	G=${cd:?}/w.bin JW=0 Q=${cd:?}/cue job 2 display /usr/bin/true
	ev 2 deciding "a display job did not reach its first decision"
	_st=0
	"$LH" -n "${cd:?}/state/guard" || _st=$?
	printf 'x' >&7
	[ "$_st" -eq 1 ] || bad "the guard was free during a call's first decision"
	ev 2 timeout "a display job with --wait 0 did not time out"
	wait "${pids[2]}" 2> /dev/null
	pids[2]=
	end 1
}

# a hold of count 1 runs, and --cpu 2 is refused (78): its message waits on
# a full fifo, and neither its ticket nor the guard waits with it (FIX315)
c_refusal_blocked() {
	JC=1 job 1 cpu
	ev 1 "granted cpu" "a cpu job with --cpu 1 was not granted"
	full
	"$G" --dir "${cd:?}/state" --cpu 2 --wait "$BOUND" -- /usr/bin/true 2> "${cd:?}/full" < /dev/null 7<&- &
	pids[2]=$!
	"$LH" gap "${cd:?}/state" 2 "$BOUND" || bad "the refused call did not make and remove its ticket"
	guard_free "a call held the guard while nobody read its refusal"
	status2 78 "the refused call"
	end 1
}

# a fifo planted as the state's cpu count: the call takes its cpu unit and
# then cannot record the count (70). Nobody reads its message, and its
# ticket, its unit and the guard are free all the same (FIX315)
c_error_blocked() {
	mkdir -m 700 "${cd:?}/state" && mkfifo "${cd:?}/state/cpu" || fail "cannot plant the fifo"
	full
	"$G" --dir "${cd:?}/state" --wait "$BOUND" -- /usr/bin/true 2> "${cd:?}/full" < /dev/null 7<&- &
	pids[2]=$!
	# until the counter is written: the call has the guard then (its ticket is looked at below)
	"$LH" gap "${cd:?}/state" 1 "$BOUND" || :
	guard_free "a call that failed held the guard while nobody read its message"
	[ ! -e "${cd:?}/state/q.1" ] || bad "a call that failed kept its place in the queue while nobody read its message"
	"$LH" -n "${cd:?}/state/u.cpu.0" || bad "a call that failed kept its unit while nobody read its message"
	status2 70 "the call that failed"
}

# 160 live tickets with long labels are more than a fifo or a buffer holds:
# once the first line is read --status is writing, and nobody reads on
c_status_blocked() {
	mkdir -m 700 "${cd:?}/state" && mkfifo "${cd:?}/out" "${cd:?}/gh" "${cd:?}/gc" || fail "cannot make the state of the status-blocked case"
	_lab=$(printf '%0400d' 0) _k=1000
	while [ "$_k" -lt 1160 ]; do
		printf '8 recounts\n1\n1\n%s\n' "$_lab" > "${cd:?}/state/q.$_k" || fail "cannot plant a ticket"
		_k=$((_k + 1))
	done
	exec 7<> "${cd:?}/gh" 8<> "${cd:?}/gc"
	"$LH" locks "${cd:?}"/state/q.* < "${cd:?}/gc" > "${cd:?}/gh" 7<&- 8<&- &
	pids[1]=$!
	line7 held "the helper did not lock the tickets"
	exec 7<> "${cd:?}/out"
	"$G" --dir "${cd:?}/state" --status --wait "$BOUND" > "${cd:?}/out" 7<&- 8<&- &
	pids[2]=$!
	_k=1000
	line7 "waiter=$_k needs=cpu pid=1 since=1 label=$_lab" "--status did not show the first ticket"
	guard_free "--status held the guard while nobody read its output"
	while [ "$_k" -lt 1159 ]; do
		_k=$((_k + 1))
		line7 "waiter=$_k needs=cpu pid=1 since=1 label=$_lab" "--status did not show a ticket"
	done
	_st=0
	wait "${pids[2]}" 2> /dev/null || _st=$?
	pids[2]=
	[ "$_st" -eq 0 ] || bad "--status exited $_st, want 0"
	printf 'x' >&8
	wait "${pids[1]}" 2> /dev/null
	pids[1]=
}

# each counter as the state holds it (FIX315); the two bounds are LLONG_MAX
# and LLONG_MAX-1, whose next ticket is the last
c_seq_corrupt() {
	mkdir -m 700 "${cd:?}/state" || fail "cannot make the state of the seq-corrupt case"
	for _c in 'x' '-5\n' '+5\n' ' 5\n' '05\n' '0\n' '5x\n' '5 \n' '5\n\n' '\n' '5\0\n' '9223372036854775807\n' '9223372036854775808\n' \
		'10000000000000000000000000000000000000000\n'; do
		# shellcheck disable=SC2059 # the counter's bytes, as printf escapes
		printf -- "$_c" > "${cd:?}/want" && cp "${cd:?}/want" "${cd:?}/state/seq" || fail "cannot plant the counter"
		_st=0
		"$G" --dir "${cd:?}/state" --wait "$BOUND" -- /usr/bin/true < /dev/null 2> "${cd:?}/err" || _st=$?
		[ "$_st" -eq 70 ] && grep -q "^grant: the queue's counter" "${cd:?}/err" && cmp -s "${cd:?}/want" "${cd:?}/state/seq" ||
			bad "a counter that is no plain number was taken ('$_c': it exited $_st, want 70; the counter is now '$(tr '\0\n' '@|' < "${cd:?}/state/seq")'; $(cat "${cd:?}/err"))"
	done
	for _c in ':1' '7:8' '7\n:8' '9223372036854775806\n:9223372036854775807'; do
		# shellcheck disable=SC2059
		printf -- "${_c%:*}" > "${cd:?}/state/seq" || fail "cannot plant the counter"
		"$G" --dir "${cd:?}/state" --wait "$BOUND" -- /usr/bin/true < /dev/null 2> "${cd:?}/err" ||
			bad "the counter '${_c%:*}' was refused ($(cat "${cd:?}/err"))"
		[ "$(cat "${cd:?}/state/seq")" = "${_c#*:}" ] || bad "the counter '${_c%:*}' became '$(cat "${cd:?}/state/seq")', want '${_c#*:}'"
	done
}

# live files (locked by the helper) whose names are no ticket's, each with a
# set that wants every resource and no mark. The counter says 5, so read as
# numbers most of them come before the call; the recorded count is 1, so
# one taken for an older tree's waiter would have --cpu 2 refused (FIX315)
c_ticket_names() {
	mkdir -m 700 "${cd:?}/state" && mkfifo "${cd:?}/gh" "${cd:?}/gc" && printf '5\n' > "${cd:?}/state/seq" &&
		printf '1\n' > "${cd:?}/state/cpu" || fail "cannot make the state of the ticket-names case"
	for _n in '' 0 01 +1 -1 ' 1' 1x '1 ' 0x1 99999999999999999999; do
		printf '31\n1\n1\nno ticket\n' > "${cd:?}/state/q.$_n" || fail "cannot plant a file"
	done
	exec 7<> "${cd:?}/gh" 8<> "${cd:?}/gc"
	"$LH" locks "${cd:?}"/state/q.* < "${cd:?}/gc" > "${cd:?}/gh" 7<&- 8<&- &
	pids[5]=$!
	line7 held "the helper did not lock the files"
	"$G" --dir "${cd:?}/state" --status --wait "$BOUND" > "${cd:?}/st" || bad "--status failed"
	[ ! -s "${cd:?}/st" ] || bad "--status showed a file that is no ticket ($(tr '\n' '|' < "${cd:?}/st"))"
	JC=2 job 1 cpu /usr/bin/true 2> "${cd:?}/err"
	ev 1 "granted cpu" "a file that is no ticket held a call back"
	fin 1
	printf 'x' >&8
	wait "${pids[5]}" 2> /dev/null
	pids[5]=
}

# live holder files and a live ticket with hostile bytes in their names and
# fields; one sound holder file beside them is shown as it is (FIX315)
c_status_hostile() {
	mkdir -m 700 "${cd:?}/state" && mkfifo "${cd:?}/gh" "${cd:?}/gc" || fail "cannot make the state of the status-hostile case"
	_h=${cd:?}/state/h.
	printf '8\n12\n34\n56\na b\303\251\n' > "${_h}00000000000000aa" &&
		printf '8\n1 child=2\n\033[2J\n-5\na\033]b\302\233c\233\r\n' > "${_h}0123456789abcdef" &&
		printf '8\n\n12a\nl\033m\n' > "${cd:?}/state/q.7" || fail "cannot plant the files"
	for _n in "$(printf '\033[31m')" FEDCBA9876543210 0123456789abcde 0123456789abcdef0 '0123456789 pid=1'; do
		printf '8\n12\n34\n56\nno token\n' > "$_h$_n" || fail "cannot plant a holder file"
	done
	exec 7<> "${cd:?}/gh" 8<> "${cd:?}/gc"
	"$LH" locks "${cd:?}"/state/[hq].* < "${cd:?}/gc" > "${cd:?}/gh" 7<&- 8<&- &
	pids[5]=$!
	line7 held "the helper did not lock the files"
	"$G" --dir "${cd:?}/state" --status --wait "$BOUND" > "${cd:?}/st" || bad "--status failed"
	printf 'held token=00000000000000aa needs=cpu pid=12 child=34 since=56 label=a b\303\251\n%s\n%s\n' \
		'held token=0123456789abcdef needs=cpu pid=? child=? since=? label=a?]b?c??' \
		'waiter=7 needs=cpu pid=? since=? label=l?m' > "${cd:?}/want"
	sort "${cd:?}/st" | cmp -s - "${cd:?}/want" ||
		bad "--status showed bytes of a state file as they came ($(sort "${cd:?}/st" | cat -v | tr '\n' '|'))"
	printf 'x' >&8
	wait "${pids[5]}" 2> /dev/null
	pids[5]=
}

# the grant under test here sends itself a TERM between the reap of its
# command and the clear of its pid: its handler, which would send it on to
# that pid, must not run there (FIX315; the trace is FIX314's)
c_reaped() {
	widen 's/^		g_child = 0;$/		raise(SIGTERM); ev(g_stop ? "sent on" : "kept"); g_child = 0;/'
	G=${cd:?}/w.bin job 1 cpu /usr/bin/true
	ev 1 "granted cpu" "a cpu job was not granted"
	ev 1 kept "a TERM was sent on to the pid of a command that was reaped"
	fin 1
	[ "$_st" -eq 0 ] || bad "a TERM after the command's end changed the status to $_st, want 0"
}

# each round's 16 calls start on one write to one fifo; every command writes
# "in N" and "out N" to the round's log
MIX='echo "in $0" >> "$1"; echo "out $0" >> "$1"'
c_burst_mixed() {
	_r=0
	while [ "$_r" -lt 5 ]; do
		mkfifo "${cd:?}/go$_r" || fail "cannot make the fifo of mixed round $_r"
		exec 8<> "${cd:?}/go$_r"
		_k=10
		for _n in timing display cpu cpu display cpu timing cpu display cpu cpu display cpu cpu cpu cpu; do
			/bin/sh -c 'read x < "$0"; exec "$1" --dir "$2" --needs "$3" --cpu 4 --wait "$4" -- /bin/sh -c "$5" "$3" "$6"' \
				"${cd:?}/go$_r" "$G" "${cd:?}/state" "$_n" "$BOUND" "$MIX" "${cd:?}/log$_r" 2>> "${cd:?}/mix.err" < /dev/null 8<&- &
			pids[$_k]=$!
			_k=$((_k + 1))
		done
		printf '\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n' >&8
		_k=10
		while [ "$_k" -lt 26 ]; do
			_st=0
			wait "${pids[$_k]}" || _st=$?
			pids[$_k]=
			[ "$_st" -eq 0 ] || bad "a mixed burst: a grant exited $_st, not 0 (round $_r: $(head -1 "${cd:?}/mix.err"))"
			_k=$((_k + 1))
		done
		exec 8>&-
		_l=$(awk '$1 == "in" { if (t || (n && $2 == "timing") || (d && $2 == "display")) { print NR; exit }
			n++; t += $2 == "timing"; d += $2 == "display" }
			$1 == "out" { n--; t -= $2 == "timing"; d -= $2 == "display" }' "${cd:?}/log$_r")
		[ -z "$_l" ] || bad "a mixed burst ran a timing job beside another job, or two display jobs together (round $_r, line $_l)"
		_r=$((_r + 1))
	done
}

# a display holder; a display call with --wait 1, started under the
# helper's signal set-up $1, must still time out
alarm_case() {
	job 1 display
	ev 1 "granted display" "a display job was not granted"
	JP=$1 JW=1
	job 2 display
	JP= JW=
	ev 2 "waiting busy" "a second display job did not wait for the first"
	ev 2 timeout "$2"
	_st=0
	wait "${pids[2]}" 2> /dev/null || _st=$?
	pids[2]=
	[ "$_st" -eq 75 ] || bad "$2 (it exited $_st, want 75)"
	end 1
}
c_alarm_blocked() { alarm_case block-alrm "a call started with SIGALRM blocked did not time out"; }
c_alarm_ignored() { alarm_case ign-alrm "a call started with SIGALRM ignored did not time out"; }

c_chld_ignored() {
	_st=0
	"$LH" sig ign-chld "$G" --dir "${cd:?}/state" --wait "$BOUND" -- /bin/sh -c 'exit 3' < /dev/null 2> /dev/null || _st=$?
	[ "$_st" -eq 3 ] || bad "a call started with SIGCHLD ignored did not return its command's status (it exited $_st, want 3)"
}

# kept <NAME>: an ignore on NAME given to the grant is kept for its
# command, and a default NAME stays default
kept() {
	_o=$("$LH" sig "ign-$1" "$G" --dir "${cd:?}/state" --wait "$BOUND" -- "$LH" show "$1" < /dev/null)
	[ "$_o" = ign ] || bad "an inherited ignore on $1 was not kept for the command (it saw '$_o')"
	_o=$("$LH" sig "dfl-$1" "$G" --dir "${cd:?}/state" --wait "$BOUND" -- "$LH" show "$1" < /dev/null)
	[ "$_o" = dfl ] || bad "a default $1 was not default for the command (it saw '$_o')"
}
c_int_kept() { kept INT; }
c_ttou_kept() { kept TTOU; }
c_quit_kept() { kept QUIT; }

# and a holder started with HUP ignored has no handler on HUP, so a HUP
# sent to it is never sent on to its command as a TERM (read from the
# kernel while the command runs, so the handlers are in place)
c_hup_kept() {
	kept HUP
	mkfifo "${cd:?}/up" || fail "cannot make the fifo of the HUP case"
	exec 7<> "${cd:?}/up"
	JP=ign-HUP
	job 1 display /bin/sh -c 'echo up > "$1"; read x < "$0"' "${cd:?}/c1" "${cd:?}/up"
	JP=
	ev 1 "granted display" "a display job was not granted"
	line7 up "the display job's command did not start"
	_o=$("$LH" caught "${pids[1]}" HUP)
	[ "$_o" = no ] || bad "a call started with HUP ignored put a handler over it (caught: '$_o')"
	end 1
}

# the caller's state (USR1 and TERM blocked), as its own probe sees it;
# then that of a command the grant starts, which is the caller's but for
# TERM, unblocked (_e, a caller that blocks USR1 alone), and of one a
# nested call passes through, which is its caller's own: TERM blocked
# (blocked again in the outer command, which the outer grant started with
# TERM unblocked)
c_passthrough_signals() {
	_c=$("$LH" sig block-USR1 "$LH" sig block-TERM "$LH" state < /dev/null)
	_e=$("$LH" sig block-USR1 "$LH" state < /dev/null)
	_s=$("$LH" sig block-USR1 "$LH" sig block-TERM "$G" --dir "${cd:?}/state" --needs display --wait "$BOUND" -- "$LH" state < /dev/null)
	_p=$("$LH" sig block-USR1 "$LH" sig block-TERM "$G" --dir "${cd:?}/state" --needs display --wait "$BOUND" -- \
		"$LH" sig block-TERM "$G" --dir "${cd:?}/state" --needs display --wait "$BOUND" --events 3 -- "$LH" state 3> "${cd:?}/pt" < /dev/null)
	[ "$(cat "${cd:?}/pt")" = "passthrough display" ] || bad "the nested call was not passed through ($(cat "$cd/pt"))"
	[ -n "$_c" ] && [ -n "$_e" ] && [ "$_c" != "$_e" ] || bad "the probe did not see TERM blocked (caller '$_c', without TERM '$_e')"
	[ "$_s" = "$_e" ] || bad "a command the grant started did not get its caller's signal state, TERM unblocked (caller '$_c', command '$_s', want '$_e')"
	[ "$_p" = "$_c" ] || bad "a passed-through command did not get its caller's signal state (caller '$_c', command '$_p')"
}

c_dir_link() {
	mkdir -m 700 "${cd:?}/real" && ln -s "${cd:?}/real" "${cd:?}/link" || fail "cannot make the link"
	_st=0
	"$G" --dir "${cd:?}/link" --wait "$BOUND" -- /usr/bin/true < /dev/null 2> /dev/null || _st=$?
	[ "$_st" -eq 70 ] || bad "a state directory given as a symbolic link was not refused (it exited $_st, want 70)"
}

c_status() {
	mkfifo "${cd:?}/up" || fail "cannot make the fifo of the status case"
	exec 7<> "${cd:?}/up"
	job 1 display /bin/sh -c 'echo $$ > "$1"; read x < "$0"' "${cd:?}/c1" "${cd:?}/up"
	ev 1 "granted display" "a display job was not granted"
	IFS= read -r -t "$BOUND" _kid <&7 || bad "the display job's command did not start"
	job 2 "display cpu"
	ev 2 "waiting busy" "a display and cpu job did not wait for the display"
	job 3 timing
	ev 3 "waiting behind" "a timing job did not wait behind the display and cpu job"
	# the holder records its command's pid once it has started it, and no
	# event says so: waited for, and judged by the --status below (FIX422)
	"$LH" child "${cd:?}"/state/h.* "$_kid" "$BOUND"
	"$G" --dir "${cd:?}/state" --status --wait "$BOUND" > "${cd:?}/st" || bad "--status failed"
	{
		sed -n 1p "${cd:?}/st" | grep -Eq "^held token=[0-9a-f]{16} needs=display pid=${pids[1]} child=$_kid since=[0-9]+ label=\$" &&
			sed -n 2p "${cd:?}/st" | grep -Eq "^waiter=[0-9]+ needs=display,cpu pid=${pids[2]} since=[0-9]+ label=\$" &&
			sed -n 3p "${cd:?}/st" | grep -Eq "^waiter=[0-9]+ needs=timing pid=${pids[3]} since=[0-9]+ label=\$" &&
			[ "$(grep -c . "${cd:?}/st")" -eq 3 ]
	} || bad "--status did not show the holder, its command and the waiters in order ($(tr '\n' '|' < "$cd/st"))"
	end 1
	ev 2 "granted display cpu" "the display and cpu job was not granted once the display was free"
	end 2
	ev 3 "granted timing" "the timing job was not granted once the others ended"
	# no waiter scans now; a dead ticket and a dead holder file must not show
	printf '8\n' > "${cd:?}/state/q.99" && printf '2\n' > "${cd:?}/state/h.00000000000000ff" ||
		fail "cannot plant the dead files"
	"$G" --dir "${cd:?}/state" --status --wait "$BOUND" > "${cd:?}/st" || bad "--status failed"
	# (and the timing hold's two cpu units, by the default count: FIX323)
	[ "$(grep -c . "${cd:?}/st")" -eq 2 ] && grep -Eq "^held .* needs=timing pid=${pids[3]} " "${cd:?}/st" &&
		[ "$(sed -n 2p "${cd:?}/st")" = "cpu=2 held=2" ] ||
		bad "--status listed a dead ticket or holder file ($(tr '\n' '|' < "$cd/st"))"
	end 3
}

# a link's target named through "<link>/." or "<link>/..": refused (64),
# and nothing is written there
c_dir_dot() {
	mkdir -m 700 "${cd:?}/real" "${cd:?}/real/sub" && ln -s "${cd:?}/real/sub" "${cd:?}/link" || fail "cannot make the link"
	for _d in "${cd:?}/link/." "${cd:?}/link/.."; do
		_st=0
		"$G" --dir "$_d" --wait "$BOUND" -- /usr/bin/true < /dev/null 2> /dev/null || _st=$?
		[ "$_st" -eq 64 ] && [ -z "$(ls "${cd:?}/real/sub")" ] && [ "$(ls "${cd:?}/real")" = sub ] ||
			bad "a state directory ending in . or .. was not refused ($_d: it exited $_st, want 64)"
	done
}

# a holder started with TERM blocked: a TERM sent to it reaches its command
# (default TERM, so it ends, 143). If it does not, the command is ended
# with its line, so the holder can be reaped.
c_term_blocked() {
	mkfifo "${cd:?}/up" || fail "cannot make the fifo of the TERM case"
	exec 7<> "${cd:?}/up"
	JP=block-term
	job 1 display /bin/sh -c 'echo up > "$1"; read x < "$0"' "${cd:?}/c1" "${cd:?}/up"
	JP=
	ev 1 "granted display" "a display job was not granted"
	line7 up "the display job's command did not start"
	kill -s TERM "${pids[1]}"
	IFS= read -r -t "$BOUND" _l <&3 || _l=
	if [ "$_l" != freed ]; then
		printf 'x\n' 1<> "${cd:?}/c1"
		bad "a call started with TERM blocked did not pass TERM on to its command (it said '$_l')"
	fi
	_st=0
	wait "${pids[1]}" 2> /dev/null || _st=$?
	pids[1]=
	[ "$_st" -eq 143 ] || bad "a call started with TERM blocked did not pass TERM on to its command (it exited $_st, want 143)"
}

# a holder started with TERM ignored, its command too: a HUP still ends
# the command (the grant sends it KILL, the one signal it cannot ignore),
# and the grant's status says a stop came (137). Its --grace is longer than
# any bound here, so only a KILL sent at once ends the command in time
c_term_ignored() {
	mkfifo "${cd:?}/up" || fail "cannot make the fifo of the TERM-ignored case"
	exec 7<> "${cd:?}/up"
	JP=ign-TERM JG=999999999
	job 1 display /bin/sh -c 'echo up > "$1"; read x < "$0"' "${cd:?}/c1" "${cd:?}/up"
	JP= JG=
	ev 1 "granted display" "a display job was not granted"
	line7 up "the display job's command did not start"
	kill -s HUP "${pids[1]}"
	IFS= read -r -t "$BOUND" _l <&3 || _l=
	if [ "$_l" != freed ]; then
		printf 'x\n' 1<> "${cd:?}/c1"
		bad "a HUP to a call started with TERM ignored did not end its command (it said '$_l')"
	fi
	_st=0
	wait "${pids[1]}" 2> /dev/null || _st=$?
	pids[1]=
	[ "$_st" -eq 137 ] || bad "a HUP to a call started with TERM ignored did not end its command (it exited $_st, want 137)"
}

# a label with U+009B as UTF-8 and a stray 0x9b byte; U+00E9 stays
c_label_c1() {
	mkfifo "${cd:?}/e1" "${cd:?}/c1" || fail "cannot make the fifos of the label case"
	exec 3<> "${cd:?}/e1"
	"$G" --dir "${cd:?}/state" --needs display --wait "$BOUND" --label "$(printf 'a\302\233b\233c\303\251d')" --events 3 \
		-- /bin/sh -c 'read x < "$0"' "${cd:?}/c1" 3> "${cd:?}/e1" 4<&- 5<&- 6<&- 7<&- 8<&- < /dev/null &
	pids[1]=$!
	ev 1 "granted display" "a display job was not granted"
	"$G" --dir "${cd:?}/state" --status --wait "$BOUND" > "${cd:?}/st" || bad "--status failed"
	[ "$(sed -n 's/.* label=//p' "${cd:?}/st")" = "$(printf 'a?b?c\303\251d')" ] ||
		bad "a C1 control in a label was not shown as '?' ($(od -An -c "$cd/st" | tr -s ' \n' ' '))"
	end 1
}

# a hard link planted as seq: refused (70), and the file it names keeps
# its bytes (a sound counter, so only the link is a reason to refuse it)
c_seq_hardlink() {
	mkdir -m 700 "${cd:?}/state" && printf '7\n' > "${cd:?}/victim" && ln "${cd:?}/victim" "${cd:?}/state/seq" ||
		fail "cannot plant the hard link"
	_st=0
	"$G" --dir "${cd:?}/state" --wait "$BOUND" -- /usr/bin/true < /dev/null 2> /dev/null || _st=$?
	[ "$_st" -eq 70 ] && [ "$(cat "${cd:?}/victim")" = 7 ] ||
		bad "a hard link planted as seq was written through (it exited $_st, want 70; the file holds '$(cat "$cd/victim")')"
}

# a command that leaves a process behind it and exits (FIX314): the
# process ignores TERM, holds the lock of $cd/held and keeps it until a line
# comes on its fifo; the command exits once it says "held". The grant must
# stop the command's process group (TERM, then KILL after its grace) before
# it frees the timing unit, so the second timing job, which waits for that
# unit, finds the lock free: its command, "lockhold -n", exits 0.
c_escapee() {
	mkfifo "${cd:?}/hq" || fail "cannot make the fifo of the escapee case"
	escaped=1
	job 1 timing /bin/sh -c 'exec 9<> "$3"; "$0" sig ign-term "$0" "$1" 0<> "$2" >&9 & IFS= read -r x <&9; [ "$x" = held ]' \
		"$LH" "${cd:?}/held" "${cd:?}/c1" "${cd:?}/hq"
	ev 1 "granted timing" "a timing job was not granted"
	job 2 timing "$LH" -n "${cd:?}/held"
	ev 1 freed "the timing job did not free its grant when its command ended"
	_st=0
	wait "${pids[1]}" 2> /dev/null || _st=$?
	pids[1]=
	[ "$_st" -eq 0 ] || bad "the timing job exited $_st, want 0 (its command's status)"
	_st=0
	wait "${pids[2]}" 2> /dev/null || _st=$?
	pids[2]=
	[ "$_st" -eq 0 ] || bad "a second timing job ran while the first one's escaped process still held its lock (it exited $_st, want 0)"
	escaped=
}

# the lock's shape (FIX314): the command (the lock shell) runs the
# supervisor in its own group, over a process that ignores TERM, holds the
# lock of $cd/held and keeps it until a line comes on its fifo; once it
# says "held" the command KILLs itself. The grant stops the group: the
# supervisor takes the TERM and starts its own stop (TERM, its --grace of
# 3 s, KILL). Given --grace 30, the grant's KILL comes after the
# supervisor's, so the process is gone before the timing unit is freed and
# the second timing job, "lockhold -n", exits 0. A grant that KILLs the
# group at 2 s ends the supervisor in its grace and the process runs on.
c_supervised_escapee() {
	mkfifo "${cd:?}/hq" || fail "cannot make the fifo of the supervised-escapee case"
	escaped=1
	JG=30 job 1 timing /bin/sh -c 'exec 9<> "$4"; "$0" --grace 3 -- "$1" sig ign-term "$1" "$2" 0<> "$3" >&9 2> /dev/null & IFS= read -r x <&9; [ "$x" = held ] && kill -KILL $$' \
		"$SV" "$LH" "${cd:?}/held" "${cd:?}/c1" "${cd:?}/hq"
	ev 1 "granted timing" "a timing job was not granted"
	job 2 timing "$LH" -n "${cd:?}/held"
	ev 1 freed "the timing job did not free its grant when its command was KILLed"
	_st=0
	wait "${pids[1]}" 2> /dev/null || _st=$?
	pids[1]=
	[ "$_st" -eq 137 ] || bad "the timing job exited $_st, want 137 (its command was KILLed)"
	_st=0
	wait "${pids[2]}" 2> /dev/null || _st=$?
	pids[2]=
	[ "$_st" -eq 0 ] || bad "a second timing job ran while the supervised process still held its lock (it exited $_st, want 0)"
	escaped=
}

# a command that is stopped and then continued (FIX314): XNU's waitid
# reports the stop though the grant asks only for an exit. The grant here
# says "looked" at the first report it takes for no end (FIX501), and only
# then does the case continue the command, which exits 3: continued
# sooner, the command could end before the grant sees a stop at all. The
# grant must not free its unit before that end and must exit 3, the
# command's own status.
c_stopped() {
	widen 's/^			memset(&si2, 0, sizeof(si2));$/			{ static int l; if (!l++) ev("looked"); }&/'
	G=${cd:?}/w.bin
	mkfifo "${cd:?}/hq" || fail "cannot make the fifo of the stopped case"
	exec 9<> "${cd:?}/hq"
	job 1 cpu /bin/sh -c 'exec 9<> "$0"; echo $$ >&9; kill -STOP $$; exit 3' "${cd:?}/hq"
	ev 1 "granted cpu" "a cpu job was not granted"
	ev 1 looked "a grant took its command's stop for the command's end"
	IFS= read -r -t "$BOUND" _p <&9 || bad "the stopped job's command did not say its pid"
	kill -CONT "$_p" 2> /dev/null
	ev 1 freed "the stopped job did not free its grant once continued and ended"
	_st=0
	wait "${pids[1]}" 2> /dev/null || _st=$?
	pids[1]=
	[ "$_st" -eq 3 ] || bad "a job whose command was stopped and continued exited $_st, want 3 (a stop is not an end)"
	exec 9<&-
}

# a Ctrl-\ at a terminal (FIX314): QUIT to the caller's process group,
# where the grant is alone, since its command is in a group of its own.
# The grant (in a group of its own here, QUIT at its default, as a
# terminal's foreground job has it) holds timing; its command holds the
# lock of $cd/held until a line comes on its fifo. A second timing job
# waits; then QUIT goes to the first grant's group. The grant must stop
# its command before it frees the unit, so the second job's command,
# "lockhold -n", finds the lock free, and the grant exits with its
# command's status, 143 (TERM), its command gone.
c_quit_group() {
	mkfifo "${cd:?}/up" || fail "cannot make the fifo of the QUIT case"
	exec 7<> "${cd:?}/up"
	escaped=1
	JP=pg-QUIT
	job 1 timing /bin/sh -c 'exec "$0" "$1" 0<> "$2" > "$3"' "$LH" "${cd:?}/held" "${cd:?}/c1" "${cd:?}/up"
	JP=
	ev 1 "granted timing" "a timing job was not granted"
	line7 held "the timing job's command did not take its lock"
	job 2 timing "$LH" -n "${cd:?}/held"
	ev 2 "waiting busy" "a second timing job did not wait for the first"
	kill -s QUIT -- "-${pids[1]}" || bad "cannot send QUIT to the timing job's group"
	_st=0
	wait "${pids[2]}" 2> /dev/null || _st=$?
	pids[2]=
	[ "$_st" -eq 0 ] || bad "a QUIT to the caller's group let a second timing job run while the first command still held its lock (it exited $_st, want 0)"
	_st=0
	wait "${pids[1]}" 2> /dev/null || _st=$?
	pids[1]=
	"$LH" -n "${cd:?}/held" || bad "a QUIT to the caller's group let a second timing job run while the first command still held its lock (held after the grant exited)"
	[ "$_st" -eq 143 ] || bad "a QUIT to the caller's group: the timing job exited $_st, want 143 (its command's TERM)"
	escaped=
}

# a KILL to the grant alone (FIX314), which runs nothing as it ends: its
# command (the lock shell's place) and a process that command started in
# its group (the supervisor's place) each hold a lock, $cd/held and
# $cd/held2, until a byte comes on their fifo. Once both say "held", the
# grant is KILLed. Its watcher, a member of the command's group that holds
# the read end of a pipe whose write end only the grant held, sees the
# pipe's end at once and KILLs that group, so a process that then waits
# for both locks takes them (within the bound).
c_kill_group() {
	mkfifo "${cd:?}/up" "${cd:?}/w" || fail "cannot make the fifos of the kill-group case"
	exec 7<> "${cd:?}/up"
	escaped=1
	job 1 timing /bin/sh -c '"$0" "$2" 0<> "$3" > "$4" & exec "$0" "$1" 0<> "$3" > "$4"' \
		"$LH" "${cd:?}/held" "${cd:?}/held2" "${cd:?}/c1" "${cd:?}/up"
	ev 1 "granted timing" "a timing job was not granted"
	line7 held "the timing job's command did not take its lock"
	line7 held "the process the timing job's command started did not take its lock"
	kill -s KILL "${pids[1]}"
	wait "${pids[1]}" 2> /dev/null
	pids[1]=
	exec 7<> "${cd:?}/w"
	/bin/sh -c '"$0" "$1" < /dev/null && "$0" "$2" < /dev/null' "$LH" "${cd:?}/held" "${cd:?}/held2" > "${cd:?}/w" &
	pids[2]=$!
	_l= _l2=
	IFS= read -r -t "$BOUND" _l <&7 && IFS= read -r -t "$BOUND" _l2 <&7
	[ "$_l" = held ] && [ "$_l2" = held ] ||
		bad "a KILL to the grant alone left its command's group running (it said '$_l' '$_l2' within ${BOUND} s, want 'held' 'held')"
	wait "${pids[2]}" 2> /dev/null
	pids[2]=
	escaped=
}

# the watcher's descriptors (FIX314): the command starts only once the
# watcher has joined its group and closed every descriptor of the grant,
# so once the command says its pid, which is its group's id, a STOP to that
# group stops the watcher with it, and a KILL to the grant then leaves
# nothing that holds the display unit: "lockhold -n" finds it free at once.
# A watcher that kept the grant's descriptors would hold the unit there,
# stopped, until the case KILLs the group. A process of this shell joins
# the group first (lockhold's join), so the group is not orphaned when the
# grant ends: the kernel sends HUP and CONT to an orphaned group that has a
# stopped member, and the watcher, continued, would KILL the group before
# the unit is read.
c_watcher_drops() {
	mkfifo "${cd:?}/up" || fail "cannot make the fifo of the watcher-drops case"
	exec 7<> "${cd:?}/up"
	job 1 display /bin/sh -c 'echo $$ > "$0"; read x < "$1"' "${cd:?}/up" "${cd:?}/c1"
	ev 1 "granted display" "a display job was not granted"
	IFS= read -r -t "$BOUND" _c <&7 || bad "the display job's command did not say its pid"
	case $_c in '' | 0 | 1 | *[!0-9]*) bad "the display job's command said '$_c', not its pid" ;; esac
	stopped=$_c
	"$LH" join "$_c" /bin/sh -c 'echo in > "$0"; read x < "$1"' "${cd:?}/up" "${cd:?}/c1" &
	pids[2]=$!
	line7 in "a process of the case did not join the display job's command group"
	kill -s STOP -- "-$_c" || bad "cannot stop the display job's command group"
	kill -s KILL "${pids[1]}"
	wait "${pids[1]}" 2> /dev/null
	pids[1]=
	"$LH" -n "${cd:?}/state/u.display.0" ||
		bad "the display unit was still held after the holder was ended with KILL and its command's group stopped (the watcher kept the grant's descriptors)"
	kill -s KILL -- "-$_c" 2> /dev/null
	wait "${pids[2]}" 2> /dev/null
	pids[2]=
	stopped=
}

# the command waits for the watcher (FIX314): the grant is run under open-file
# limits from 3 up, each with a state of its own, until its command runs.
# Under the limit just below that one, the grant had every descriptor but
# the last for the watcher's pipe: the command must not have run, and the
# grant must say it cannot watch the command's group and exit 127. A command that does
# not wait for the watcher runs there, with none (and the limit below says
# only that the command cannot run).
c_watcher_missing() {
	_n=2 _ran= _st=
	while [ -z "$_ran" ] && [ "$_n" -lt 64 ]; do
		_n=$((_n + 1)) _lst=$_st _st=0
		mkdir -m 700 "${cd:?}/s$_n" || fail "cannot make a state of the watcher-missing case"
		(ulimit -n "$_n" && exec "$G" --dir "${cd:?}/s$_n" --needs display --wait "$BOUND" -- /bin/sh -c 'echo ran') \
			> "${cd:?}/o$_n" 2>&1 < /dev/null 4<&- 5<&- 6<&- 7<&- 8<&- || _st=$?
		! grep -qx ran "${cd:?}/o$_n" || _ran=1
	done
	[ -n "$_ran" ] || bad "the command did not run under an open-file limit of 64 (it said '$(tr '\n' ' ' < "${cd:?}/o$_n")')"
	_l=$((_n - 1))
	grep -q "^grant: cannot watch the command's group, so it is not run$" "${cd:?}/o$_l" ||
		bad "a command ran without its watcher: under the open-file limit $_l, one below the lowest that runs it, the grant did not refuse it for want of a watcher (it said '$(tr '\n' ' ' < "${cd:?}/o$_l")')"
	[ "$_lst" -eq 127 ] || bad "a grant that refused its command for want of a watcher exited $_lst, want 127"
}

# widen <sed expression>: builds $cd/w.bin from the source of the grant under
# test (GS, with its flags GF), changed in one line, so that what a case
# needs to happen inside a window of the start always happens there
widen() {
	sed "$1" "$GS" > "${cd:?}/w.c" || fail "$cname: sed failed"
	[ "$(diff "$GS" "${cd:?}/w.c" | grep -c '^>')" -eq 1 ] || fail "$cname: its pattern no longer fits grant.c"
	# shellcheck disable=SC2086 # the flag lists
	cc -O1 $W $GF -I "${src%/*}" -o "${cd:?}/w.bin" "${cd:?}/w.c" > "${cd:?}/w.cc" 2>&1 || { cat "${cd:?}/w.cc"; fail "$cname: its copy of grant.c does not build"; }
}

# the watcher's list of descriptors (/dev/fd) ends in an error, not at its
# end (FIX314): it closes the whole table, and watcher-drops holds as ever
c_watcher_readdir() {
	widen 's/(e = readdir(d))/(errno = EIO, e = NULL)/'
	G=${cd:?}/w.bin
	c_watcher_drops
}

# a stop of the command's group by the terminal (FIX314): a background
# read or write sends TTIN or TTOU to the whole group, the watcher
# included, whatever the reader's own disposition. The command ignores
# them, TSTP and HUP, and holds a lock. The watcher of the grant under test
# here then sends the three to its group itself, on a line from the case: a
# process that a signal of its own stops is stopped before its kill
# returns, so it says "sent" only if none of them stopped it. (Sent from
# outside, they could still be on their way at the KILL below.) A KILL to
# the grant must then end the group as ever: a stopped watcher would be
# ended there by the HUP the kernel sends an orphaned group with a stopped
# member, and the command would keep its lock.
c_watcher_stopped() {
	mkfifo "${cd:?}/up" "${cd:?}/cue" "${cd:?}/w" || fail "cannot make the fifos of the watcher-stopped case"
	exec 7<> "${cd:?}/up" 9<> "${cd:?}/cue"
	widen 's/^		close(go);$/		close(go); go = open(getenv("Q"), O_RDWR); read(go, \&c, 1); kill(0, SIGTTIN); kill(0, SIGTTOU); kill(0, SIGTSTP); dprintf(open(getenv("U"), O_WRONLY), "sent\\n");/'
	G=${cd:?}/w.bin
	escaped=1
	Q=${cd:?}/cue U=${cd:?}/up job 1 display /bin/sh -c 'trap "" HUP TSTP TTIN TTOU; exec "$0" "$1" 0<> "$2" > "$3"' \
		"$LH" "${cd:?}/held" "${cd:?}/c1" "${cd:?}/up"
	ev 1 "granted display" "a display job was not granted"
	line7 held "the display job's command did not take its lock"
	printf 'x' >&9
	line7 sent "a terminal's stop of the command's group stopped the watcher"
	kill -s KILL "${pids[1]}"
	wait "${pids[1]}" 2> /dev/null
	pids[1]=
	exec 7<> "${cd:?}/w"
	"$LH" "${cd:?}/held" < /dev/null > "${cd:?}/w" &
	pids[2]=$!
	line7 held "a KILL to the grant after a terminal's stop of its command's group left the command running"
	wait "${pids[2]}" 2> /dev/null
	pids[2]=
	escaped=
	exec 9<&-
}

# fgend: the end of the "lockhold fg" just started, its status in _st. It
# writes a line to $cd/end (fd 9) when its job has ended; with no line within
# the bound, a TERM makes it KILL the job's group and exit 99
fgend() {
	pids[1]=$!
	IFS= read -r -t "$BOUND" _l <&9 || kill -s TERM "${pids[1]}"
	_st=0
	wait "${pids[1]}" 2> /dev/null || _st=$?
	pids[1]=
}

# a terminal's stop (Ctrl-Z, or a background read or write of another
# process of the caller's group) while the grant starts its command
# (FIX314): the command's child, and the watcher, are in the caller's group
# until their own setpgid, with every signal blocked, so a stop that lands
# there stays pending in them, and the CONT, sent to the caller's group,
# never reaches them. The grant under test here sends the three stops
# itself: the command's child to its group before its setpgid; the watcher
# to itself and to the group it has just left, with its mask still closed,
# so the CONT cannot come while it is still in that group and take the stop
# back. "lockhold fg" is the job-control shell: it continues the grant's
# group each time the grant stops. The grant must then run its command and
# end.
c_start_stop() {
	mkfifo "${cd:?}/end" || fail "cannot make the fifo of the start-stop case"
	exec 9<> "${cd:?}/end"
	for _w in command watcher; do
		case $_w in
		command) widen 's/^		setpgid(0, 0);$/		kill(0, SIGTTIN); kill(0, SIGTTOU); kill(0, SIGTSTP); setpgid(0, 0);/' ;;
		watcher) widen 's/^		if (setpgid(0, pgid) != 0)$/		w = getpgrp(); if (setpgid(0, pgid) != 0 || kill(getpid(), SIGTTIN) != 0 || kill(getpid(), SIGTTOU) != 0 || kill(getpid(), SIGTSTP) != 0 || kill(-w, SIGTSTP) != 0)/' ;;
		esac
		"$LH" fg "${cd:?}/end" "${cd:?}/w.bin" --dir "${cd:?}/state" --needs display --wait "$BOUND" -- /bin/sh -c 'echo ran' < /dev/null > "${cd:?}/fg.out" &
		fgend
		_o=$(cat "${cd:?}/fg.out")
		[ "$_st" -eq 0 ] && [ "$_o" = ran ] ||
			bad "a terminal's stop that reached the $_w before it left the caller's group: once continued, the grant did not run its command and end (it exited $_st and said '$_o', want 0 and 'ran'; 99 is no end within ${BOUND} s)"
	done
	exec 9<&-
}

# an end instead of a stop in the watcher's window (FIX314): INT, TERM, HUP
# or QUIT to the caller's group. The grant sends it on to its command as
# TERM, so it exits 143; a watcher that it ended would leave the command
# unrun and the grant with 127.
c_start_end() {
	mkfifo "${cd:?}/in" "${cd:?}/end" || fail "cannot make the fifos of the start-end case"
	exec 7<> "${cd:?}/in" 9<> "${cd:?}/end"
	widen 's/^		if (setpgid(0, pgid) != 0)$/		if (kill(0, atoi(getenv("S"))), setpgid(0, pgid) != 0)/'
	for _s in 1 2 3 15; do
		S=$_s "$LH" fg "${cd:?}/end" "${cd:?}/w.bin" --dir "${cd:?}/state" --needs display --wait "$BOUND" -- /bin/sh -c 'read x' <&7 2> "${cd:?}/err" &
		fgend
		[ "$_st" -eq 143 ] ||
			bad "signal $_s to the caller's group before the watcher left it: the grant exited $_st, want 143, its command's TERM (it said '$(cat "${cd:?}/err")'; 99 is no end within ${BOUND} s)"
	done
	exec 9<&-
}

# upstop: reads the command's pid and "up" on fd 7 (job 1's
# command, "lockhold on" or a shell over it), so it runs and handles its
# signals; _c is its pid, which is its group's id
upstop() {
	IFS= read -r -t "$BOUND" _c <&7 || bad "the job's command did not say its pid"
	case $_c in '' | 0 | 1 | *[!0-9]*) bad "the job's command said '$_c', not its pid" ;; esac
	line7 up "the job's command did not start"
}

# stopend <status> <reason>: job 1, sent a stop, frees its unit within the
# bound and exits with <status>. One that does not has its command's group
# KILLed, which ends it, so nothing of the case is left running.
stopend() {
	_l=
	IFS= read -r -t "$BOUND" _l <&3 || :
	if [ "$_l" != freed ]; then
		kill -s KILL -- "-$_c" "$_c" 2> /dev/null
		bad "$2: its unit was not free within ${BOUND} s of the stop (it said '$_l', want 'freed')"
	fi
	_st=0
	wait "${pids[1]}" 2> /dev/null || _st=$?
	pids[1]=
	[ "$_st" -eq "$1" ] || bad "$2: the grant exited $_st, want $1"
}

# a stop to a grant whose command is stopped (FIX314): a terminal stops a
# background command that reads it, or writes to it under tostop, with
# every process of its group. The command here is a shell that handles TERM
# and waits for a child that ends only when it is continued ("lockhold
# cont"); a STOP to the group, which nothing can ignore, stops both. The
# TERM must then reach the shell's handler, whose exit status is 3 (with a
# --grace the handler does not need, however busy the host: FIX501).
c_stop_stopped() {
	mkfifo "${cd:?}/up" || fail "cannot make the fifo of the stop-stopped case"
	exec 7<> "${cd:?}/up"
	JG=$((BOUND / 2)) job 1 cpu /bin/sh -c 'trap "exit 3" TERM; echo $$ > "$1"; "$0" cont > "$1"; exit 5' "$LH" "${cd:?}/up"
	ev 1 "granted cpu" "a cpu job was not granted"
	upstop
	kill -s STOP -- "-$_c" || bad "cannot stop the job's command group"
	kill -s TERM "${pids[1]}"
	stopend 3 "a stopped command that handles TERM did not run its handler"
}

# late_grace: the grant that job 1 starts next counts its --grace from the
# moment the case makes the file $T, so a command has its handler run
# before the KILL, however busy the host is (FIX501); after 400 looks, 80 s
# at least and more than BOUND, it counts all the same: a signal that ends
# the check takes the folder away, and nobody is left to make $T
late_grace() {
	widen 's/^	if (end == 0)$/	static int looks; if (end == 0 || (looks++ < 400 \&\& access(getenv("T"), F_OK) != 0))/'
	G=${cd:?}/w.bin T=${cd:?}/seen
	export T
}

# the same with a command that its own handler stops again after every CONT
# ("lockhold on again"), as a write to the terminal under tostop does: the
# handler has run ("term"), and the --grace ends it
c_stop_again() {
	late_grace
	mkfifo "${cd:?}/up" || fail "cannot make the fifo of the stop-again case"
	exec 7<> "${cd:?}/up"
	JG=1
	job 1 cpu /bin/sh -c 'echo $$ > "$1"; exec "$0" on again > "$1"' "$LH" "${cd:?}/up"
	JG=
	ev 1 "granted cpu" "a cpu job was not granted"
	upstop
	kill -s STOP -- "-$_c" || bad "cannot stop the job's command group"
	kill -s TERM "${pids[1]}"
	line7 term "a command stopped again after its CONT did not run its TERM handler first"
	: > "$T"
	stopend 137 "a command stopped again after its CONT was not ended"
}

# the same with a command that is not stopped, and goes on after its TERM:
# the --grace ends it, and it was sent nothing but the TERM (the next line
# on the fifo is this case's own)
c_stop_ignored() {
	late_grace
	mkfifo "${cd:?}/up" || fail "cannot make the fifo of the stop-ignored case"
	exec 7<> "${cd:?}/up"
	JG=1
	job 1 cpu /bin/sh -c 'echo $$ > "$1"; exec "$0" on < "$2" > "$1"' "$LH" "${cd:?}/up" "${cd:?}/c1"
	JG=
	exec 8<> "${cd:?}/c1"
	ev 1 "granted cpu" "a cpu job was not granted"
	upstop
	kill -s TERM "${pids[1]}"
	line7 term "a running command did not get the stop's TERM"
	: > "$T"
	stopend 137 "a running command that goes on after a TERM was not ended"
	echo end >&7
	line7 end "a command that was not stopped was sent a signal besides the TERM"
	exec 8>&-
}

# the same command under --self-stop: a second job, asked once the first has
# its TERM, times out after 3 s, three times the first one's --grace, so the
# unit was still held; a line on its fifo then ends the command (4)
c_self_stop() {
	mkfifo "${cd:?}/up" || fail "cannot make the fifo of the self-stop case"
	exec 7<> "${cd:?}/up"
	JG=1 JS=1
	job 1 timing /bin/sh -c 'echo $$ > "$1"; exec "$0" on < "$2" > "$1"' "$LH" "${cd:?}/up" "${cd:?}/c1"
	JG= JS=
	exec 8<> "${cd:?}/c1"
	ev 1 "granted timing" "a timing job was not granted"
	upstop
	kill -s TERM "${pids[1]}"
	line7 term "a running command did not get the stop's TERM"
	JW=3
	job 2 timing
	JW=
	ev 2 "waiting busy" "a second timing job did not wait for the first"
	ev 2 timeout "a command under --self-stop was ended by the grant"
	wait "${pids[2]}" 2> /dev/null
	pids[2]=
	printf 'x' >&8
	stopend 4 "a command under --self-stop did not end by itself"
	echo end >&7
	line7 end "a command that was not stopped was sent a signal besides the TERM"
	exec 8>&-
}

# a command that cannot be run, on a terminal set to "stty tostop" (FIX314):
# its child has left the terminal's foreground group and has its caller's
# TTOU back when it says so, and a write that the terminal stops would keep
# it from its exit, and the grant with its unit
c_tostop_unrun() {
	mkfifo "${cd:?}/end" || fail "cannot make the fifo of the tostop-unrun case"
	exec 9<> "${cd:?}/end"
	"$LH" tostop "${cd:?}/end" "$G" --dir "${cd:?}/state" --needs display --wait "$BOUND" -- "${cd:?}/none" < /dev/null > "${cd:?}/tty.out" &
	fgend
	_o=$(tr -d '\r' < "${cd:?}/tty.out" | tr '\n' ' ')
	[ "$_st" -eq 127 ] && [ "$_o" = "grant: cannot run the command " ] ||
		bad "a command that cannot be run, on a terminal set to tostop: the grant did not say so and exit 127 (it exited $_st and said '$_o'; 99 is no end within ${BOUND} s)"
	exec 9<&-
}

CASES="cpu-together timing-drains display-serial undeclared-cpu nested-pass nested-refused kill-frees order dead-waiter burst wait-bound guard-bound cpu-mismatch cpu-overlap cpu-requeue cpu-older cpu-stale cpu-junk fifo-planted token-hex wait-zero wait-cap first-decision decision-guarded refusal-blocked error-blocked status-blocked seq-corrupt ticket-names status-hostile reaped burst-mixed alarm-blocked alarm-ignored chld-ignored int-kept ttou-kept hup-kept quit-kept passthrough-signals dir-link status dir-dot term-blocked term-ignored label-c1 seq-hardlink escapee supervised-escapee stopped quit-group kill-group watcher-drops watcher-missing watcher-readdir watcher-stopped start-stop start-end stop-stopped stop-again stop-ignored self-stop tostop-unrun"
# and every case is in that list (TASK320)
. "$root/tests/lib/cases.sh"
cases_called "$root/tests/check-grant.sh" c_ "$(printf 'c_%s ' $CASES | tr - _)" || fail "a case is not in CASES"

# cases <grant binary> [case]: runs the cases (or one; with FIRST_FAIL=1 up
# to the first that fails), each in a subshell
# with a state of its own; prints PASS or FAIL lines, status 1 on a FAIL.
# It runs in a subshell of its own: its output goes to a file, and a fail
# here (say, a case directory that cannot be made) must end only this call,
# for its caller to print that file, not the check with the message in a
# file the EXIT trap removes (FIX335). GS is the source of <grant binary>
# and GF its extra flags, for the cases that build a changed copy (widen).
GS=$src
GF=
cases() (
	G=$1
	_rc=0
	for cname in ${2:-$CASES}; do
		cd=$(mktemp -d "${tmp:?}/case-$cname.XXXXXX") || fail "cannot make a directory for case $cname"
		(
			_ok=0
			trap '_rc=$?; cleanup; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
			"c_$(printf '%s' "$cname" | tr - _)"
			echo "PASS $cname" && _ok=1
		) || _rc=1
		[ "$_rc" = 0 ] || [ "${FIRST_FAIL:-0}" = 0 ] || break
	done
	return "$_rc"
)

# builds. The helper: "lockhold FILE" locks FILE (LOCK_EX), says "held"
# and keeps it until a byte comes on its input; "lockhold -n FILE" exits 0
# when FILE's lock is free, 1 when it is held; "locks FILE..." is
# "lockhold FILE" for several files; "fill FIFO" writes to FIFO
# (which this file holds open) until it is full, "drain FIFO" reads it
# empty; "gap DIR SEQ BOUND" waits (kqueue on DIR, at most BOUND s between
# its changes) until DIR/seq says SEQ and DIR/q.SEQ is not there; "child
# FILE PID BOUND" waits the same way until the holder file FILE names the
# command PID; "sig MODE
# cmd..." execs cmd with one signal ignored, default or blocked (MODE
# ign-NAME, dfl-NAME or block-NAME, NAME one of the table's in either
# case; pg-NAME for a process group of its own with NAME at its default,
# since a background job of this shell starts with INT and QUIT ignored;
# none for no change); "show NAME" says whether NAME is ignored (ign)
# or not (dfl); "state" prints its own ignored set and mask, as two words of hex
# bits (bit n-1 for signal n); "caught PID NAME" says whether the process
# PID catches NAME (yes or no), as the kernel reports it; "join PGID
# cmd..." execs cmd in the process group PGID; "cont" says "up" and ends
# once it is sent a CONT; "on [again]" says "up", then "term" and "cont" for
# each TERM and CONT it is sent, stops itself again and again in its first
# TERM's handler with "again", and exits 4 once a byte comes on its input;
# "fg FIFO cmd..." runs cmd
# as a job-control shell runs a job, in a process group of its own with
# the terminal's signals at their default, sends CONT to that group each
# time cmd stops, writes a line to FIFO once cmd has ended and exits with
# cmd's status (128+n for signal n), or KILLs that group and exits 99 on a
# TERM; "tostop FIFO cmd..." does the same with cmd at the foreground of a
# terminal of its own (a pty) set to "stty tostop", whose output it copies
# to its own.
LH=$tmp/lockhold
SV=$tmp/supervise
cat > "$tmp/lockhold.c" << 'EOF' || fail "cannot write the helper"
#include <sys/event.h>
#include <sys/file.h>
#include <sys/sysctl.h>
#include <sys/wait.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <termios.h>
#include <unistd.h>
#include <util.h>
static const struct { const char *n; int s; } sigs[] = {
	{ "ALRM", SIGALRM }, { "CHLD", SIGCHLD }, { "HUP", SIGHUP }, { "INT", SIGINT }, { "PIPE", SIGPIPE },
	{ "QUIT", SIGQUIT }, { "TERM", SIGTERM }, { "TTOU", SIGTTOU }, { "USR1", SIGUSR1 },
};
static int signo(const char *n) {
	size_t i;
	for (i = 0; i < sizeof(sigs) / sizeof(sigs[0]); i++) if (strcasecmp(sigs[i].n, n) == 0) return sigs[i].s;
	return 0;
}
static void late(int s) { (void)s; }
static int again;
static void on(int s) {
	(void)!write(1, s == SIGTERM ? "term\n" : "cont\n", 5);
	while (again) kill(getpid(), SIGSTOP);
}
int main(int argc, char **argv) {
	char c, buf[4096], want[32], q[64], s[32];
	int fd, d, kq, n, nb = argc == 3 && strcmp(argv[1], "-n") == 0;
	struct sigaction o;
	struct kevent ke;
	struct timespec ts;
	sigset_t set;
	if (argc == 3 && strcmp(argv[1], "show") == 0) {
		if ((n = signo(argv[2])) == 0) return 64;
		sigaction(n, NULL, &o);
		printf("%s\n", o.sa_handler == SIG_IGN ? "ign" : "dfl");
		return 0;
	}
	if (argc == 2 && strcmp(argv[1], "state") == 0) {
		unsigned ign = 0, blk = 0;
		sigprocmask(SIG_BLOCK, NULL, &set);
		for (n = 1; n < 32; n++) {
			if (sigaction(n, NULL, &o) == 0 && o.sa_handler == SIG_IGN) ign |= 1u << (n - 1);
			if (sigismember(&set, n) == 1) blk |= 1u << (n - 1);
		}
		printf("ign=%08x blk=%08x\n", ign, blk);
		return 0;
	}
	if (argc == 4 && strcmp(argv[1], "caught") == 0) {
		struct kinfo_proc kp;
		size_t len = sizeof(kp);
		int mib[4] = { CTL_KERN, KERN_PROC, KERN_PROC_PID, atoi(argv[2]) };
		if ((n = signo(argv[3])) == 0 || sysctl(mib, 4, &kp, &len, NULL, 0) != 0 || len != sizeof(kp)) return 70;
		printf("%s\n", (kp.kp_proc.p_sigcatch & (1u << (n - 1))) ? "yes" : "no");
		return 0;
	}
	if (argc >= 4 && strcmp(argv[1], "join") == 0) {
		if (setpgid(0, atoi(argv[2])) != 0) return 70;
		execv(argv[3], argv + 3);
		return 127;
	}
	if (argc == 2 && strcmp(argv[1], "cont") == 0) {
		memset(&o, 0, sizeof(o));
		o.sa_handler = late;
		sigaction(SIGCONT, &o, NULL);
		sigemptyset(&set);
		sigaddset(&set, SIGCONT);
		sigprocmask(SIG_BLOCK, &set, NULL);
		printf("up\n"); fflush(stdout);
		sigemptyset(&set);
		sigsuspend(&set);
		return 0;
	}
	if ((argc == 2 || argc == 3) && strcmp(argv[1], "on") == 0) {
		memset(&o, 0, sizeof(o));
		o.sa_handler = on;
		sigfillset(&o.sa_mask); /* one line at a time, in the order they came */
		sigaction(SIGTERM, &o, NULL);
		if (argc == 2) sigaction(SIGCONT, &o, NULL);
		again = argc == 3;
		printf("up\n"); fflush(stdout);
		if (again) for (;;) pause();
		while (read(0, &c, 1) < 0 && errno == EINTR) {}
		return 4;
	}
	if (argc >= 4 && (strcmp(argv[1], "fg") == 0 || strcmp(argv[1], "tostop") == 0)) {
		const int tty[] = { SIGHUP, SIGINT, SIGQUIT, SIGTERM, SIGTSTP, SIGTTIN, SIGTTOU };
		int m = -1, pty = argv[1][0] == 't', cut = 0;
		struct termios t;
		/* a pty's child makes a session of its own: a setpgid here could come first, and refuse it that */
		pid_t kid = pty ? forkpty(&m, NULL, NULL, NULL) : fork();
		if (kid < 0) return 70;
		if (kid == 0) {
			if (!pty) setpgid(0, 0);
			else {
				if (tcgetattr(0, &t) != 0) _exit(70);
				t.c_lflag |= TOSTOP;
				if (tcsetattr(0, TCSANOW, &t) != 0) _exit(70);
			}
			for (n = 0; n < 7; n++) signal(tty[n], SIG_DFL);
			execv(argv[3], argv + 3);
			_exit(127);
		}
		if (!pty) setpgid(kid, kid);
		memset(&o, 0, sizeof(o));
		o.sa_handler = late;
		sigaction(SIGTERM, &o, NULL);
		/* the terminal's output, until its last writer is gone or a TERM comes */
		while (pty && (n = read(m, buf, sizeof(buf))) != 0 && !(cut = n < 0)) (void)!write(1, buf, n);
		while (!cut && waitpid(kid, &n, WUNTRACED) == kid) {
			if (WIFEXITED(n) || WIFSIGNALED(n)) {
				if ((fd = open(argv[2], O_WRONLY)) < 0 || write(fd, "end\n", 4) != 4) return 70;
				return WIFEXITED(n) ? WEXITSTATUS(n) : 128 + WTERMSIG(n);
			}
			kill(-kid, SIGCONT);
		}
		kill(-kid, SIGKILL);
		waitpid(kid, &n, 0);
		return 99;
	}
	if (argc >= 4 && strcmp(argv[1], "sig") == 0) {
		sigemptyset(&set);
		if (strcmp(argv[2], "none") == 0) {}
		else if (strncmp(argv[2], "ign-", 4) == 0 && (n = signo(argv[2] + 4)) != 0) signal(n, SIG_IGN);
		else if (strncmp(argv[2], "dfl-", 4) == 0 && (n = signo(argv[2] + 4)) != 0) signal(n, SIG_DFL);
		else if (strncmp(argv[2], "pg-", 3) == 0 && (n = signo(argv[2] + 3)) != 0) { if (setpgid(0, 0) != 0) return 70; signal(n, SIG_DFL); }
		else if (strncmp(argv[2], "block-", 6) == 0 && (n = signo(argv[2] + 6)) != 0) { sigaddset(&set, n); sigprocmask(SIG_BLOCK, &set, NULL); }
		else return 64;
		execv(argv[3], argv + 3);
		return 127;
	}
	if (argc == 3 && strcmp(argv[1], "fill") == 0) {
		if ((fd = open(argv[2], O_WRONLY | O_NONBLOCK)) < 0) return 70;
		memset(buf, 'f', sizeof(buf));
		while (write(fd, buf, sizeof(buf)) > 0) {}
		while (write(fd, buf, 1) > 0) {}
		return errno == EAGAIN ? 0 : 70;
	}
	if (argc == 3 && strcmp(argv[1], "drain") == 0) {
		if ((fd = open(argv[2], O_RDONLY | O_NONBLOCK)) < 0) return 70;
		while (read(fd, buf, sizeof(buf)) > 0) {}
		return 0;
	}
	if (argc == 5 && strcmp(argv[1], "gap") == 0) {
		ts.tv_sec = atoi(argv[4]);
		ts.tv_nsec = 0;
		if ((d = open(argv[2], O_RDONLY | O_DIRECTORY)) < 0 || (kq = kqueue()) < 0) return 70;
		EV_SET(&ke, d, EVFILT_VNODE, EV_ADD | EV_CLEAR, NOTE_WRITE, 0, NULL);
		if (kevent(kq, &ke, 1, NULL, 0, NULL) < 0) return 70;
		snprintf(want, sizeof(want), "%s\n", argv[3]);
		snprintf(q, sizeof(q), "q.%s", argv[3]);
		for (;;) {
			n = (fd = openat(d, "seq", O_RDONLY)) < 0 ? 0 : read(fd, s, sizeof(s) - 1);
			if (fd >= 0) close(fd);
			s[n > 0 ? n : 0] = '\0';
			if (strcmp(s, want) == 0 && faccessat(d, q, F_OK, 0) != 0) return 0;
			if (kevent(kq, NULL, 0, &ke, 1, &ts) <= 0) return 1;
		}
	}
	if (argc == 5 && strcmp(argv[1], "child") == 0) {
		ts.tv_sec = atoi(argv[4]);
		ts.tv_nsec = 0;
		if ((fd = open(argv[2], O_RDONLY)) < 0 || (kq = kqueue()) < 0) return 70;
		EV_SET(&ke, fd, EVFILT_VNODE, EV_ADD | EV_CLEAR, NOTE_WRITE, 0, NULL);
		if (kevent(kq, &ke, 1, NULL, 0, NULL) < 0) return 70;
		snprintf(want, sizeof(want), "\n%s\n", argv[3]);
		for (;;) {
			n = pread(fd, buf, sizeof(buf) - 1, 0);
			buf[n > 0 ? n : 0] = '\0';
			if (strstr(buf, want) != NULL) return 0;
			if (kevent(kq, NULL, 0, &ke, 1, &ts) <= 0) return 1;
		}
	}
	if (argc >= 3 && strcmp(argv[1], "locks") == 0) {
		for (n = 2; n < argc; n++) if ((fd = open(argv[n], O_RDWR)) < 0 || flock(fd, LOCK_EX) != 0) return 70;
		printf("held\n"); fflush(stdout);
		return read(0, &c, 1) < 0;
	}
	if (argc != 2 + nb) return 64;
	if ((fd = open(argv[1 + nb], O_RDWR | O_CREAT, 0600)) < 0) return 70;
	if (nb) return flock(fd, LOCK_EX | LOCK_NB) == 0 ? 0 : 1;
	if (flock(fd, LOCK_EX) != 0) return 70;
	printf("held\n"); fflush(stdout);
	return read(0, &c, 1) < 0;
}
EOF
part=builds
# shellcheck disable=SC2086 # the flag lists
{
	cc -O2 $W -o "$tmp/grant" "$src" &&
		cc -O1 $W $SAN -o "$tmp/grant-san" "$src" &&
		cc -O2 $W -o "$LH" "$tmp/lockhold.c" &&
		cc -O2 $W -o "$SV" "${src%/grant.c}/supervise.c"
} > "$tmp/cc.log" 2>&1 || {
	cat "$tmp/cc.log" >&2
	fail "a build is not clean with $W"
}
echo "check-grant: grant.c builds clean with $W, and with -fsanitize=address,undefined"

part="a case directory name already taken"
# A name the old scheme (case-<name>-<pid>-<RANDOM>) could make, with RANDOM
# held at one value, is there before the pass: the pass must still run (FIX380).
(
	unset RANDOM
	RANDOM=77
	mkdir "${tmp:?}/case-status-$$-$RANDOM" || fail "cannot plant a taken case directory"
	cases "$tmp/grant" status
) > "$tmp/taken.out" 2>&1 || { cat "$tmp/taken.out" >&2; fail "a taken case directory name stopped a pass"; }
part=cases
cases "$tmp/grant" > "$tmp/cases.out" 2>&1 || { cat "$tmp/cases.out" >&2; fail "a case failed"; }
echo "check-grant: $(grep -c '^PASS ' "$tmp/cases.out") cases pass"
part="cases under -fsanitize=address,undefined"
# A grant that dies of a sanitizer error sends no event, and each wait for one
# lasts BOUND: one plain call, with events, first, whose status says it at
# once, and then no case after the first that fails (FIX358).
mkdir -m 700 "$tmp/san-state" || fail "cannot make the state of the first sanitizer call"
ASAN_OPTIONS=symbolize=0:detect_leaks=0:abort_on_error=0 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
	"$tmp/grant-san" --dir "$tmp/san-state" --cpu 1 --wait "$BOUND" --events 3 -- /usr/bin/true 3<> /dev/null < /dev/null > "$tmp/san.out" 2>&1 ||
	{ cat "$tmp/san.out" >&2; fail "a plain call failed under -fsanitize=address,undefined"; }
FIRST_FAIL=1 ASAN_OPTIONS=symbolize=0:detect_leaks=0:abort_on_error=0 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
	GF=$SAN cases "$tmp/grant-san" > "$tmp/san.out" 2>&1 || { cat "$tmp/san.out" >&2; fail "a case failed under -fsanitize=address,undefined"; }
echo "check-grant: $(grep -c '^PASS ' "$tmp/san.out") cases pass under -fsanitize=address,undefined"

# mutants: <name> <case> <reason> <sed expression> [runs]; each expression
# must change exactly one line of grant.c. A mutant of a burst case, which
# fails only when two calls race, is run up to <runs> times (1 when not
# given) and must fail its case, for its reason, in one of them: unguarded,
# the burst-mixed case passed 8 of 150 runs (3 of 30 alone, 5 of 120 four at
# a time, load 7 to 15), the burst case 1 of 150 (FIX335). Four runs leave
# about 1 in 10000 at the worst rate seen, 1 in 10.
mutant() {
	_mn=$1 _mc=$2 _mr=$3 _ms=$4 _mruns=${5:-1}
	part="mutant $_mn (case $_mc)"
	sed "$_ms" "$src" > "$tmp/m-$_mn.c" || fail "mutant $_mn: sed failed"
	_md=$(diff "$src" "$tmp/m-$_mn.c" | grep -c '^>') || _md=0
	[ "$_md" -eq 1 ] || fail "mutant $_mn changes $_md lines, not 1: its pattern no longer fits grant.c"
	# shellcheck disable=SC2086
	cc -O1 $W -I "${src%/*}" -o "$tmp/m-$_mn" "$tmp/m-$_mn.c" > "$tmp/m-$_mn.cc" 2>&1 ||
		{ cat "$tmp/m-$_mn.cc" >&2; fail "mutant $_mn does not build"; }
	_ob=$BOUND
	BOUND=${CHECK_GRANT_MUTANT_BOUND:-10}
	_mrun=0
	while :; do # retry-loop: a burst mutant fails only when two calls race (FIX335)
		_mst=0
		GS="$tmp/m-$_mn.c" cases "$tmp/m-$_mn" "$_mc" > "$tmp/m-$_mn.out" 2>&1 || _mst=$?
		_mrun=$((_mrun + 1))
		[ "$_mst" -eq 0 ] && [ "$_mrun" -lt "$_mruns" ] || break
	done
	BOUND=$_ob
	[ "$_mst" -ne 0 ] || { cat "$tmp/m-$_mn.out" >&2; fail "mutant $_mn survived case $_mc ($_mrun runs)"; }
	grep -F "FAIL $_mc: $_mr" "$tmp/m-$_mn.out" > /dev/null ||
		{ cat "$tmp/m-$_mn.out" >&2; fail "mutant $_mn failed case $_mc, but not for its reason ($_mr)"; }
	echo "check-grant: mutant $_mn fails $_mc: $_mr"
}
NOREG="a call with a fifo planted as a ticket and as its token's holder file was not granted"
mskip=
if [ "${CHECK_GRANT_MUTANTS:-}" = 0 ]; then mskip=1; fi
if [ -z "$mskip" ]; then
	mutant cpu-one cpu-together "a second cpu job was not granted beside the first" \
		's/^	{ "cpu", R_CPU, 2 },$/	{ "cpu", R_CPU, 1 },/'
	mutant timing-partial timing-drains "the timing job did not wait for the cpu job that still runs" \
		's/^	return (m & (R_TIMING | R_EXCLUSIVE)) ? R_ALL : m;$/	return (m \& (R_TIMING | R_EXCLUSIVE)) ? (R_ALL \& ~R_CPU) : m;/'
	mutant display-shared display-serial "a second display job did not wait for the first" \
		's/^	{ "display", R_DISPLAY, 1 },$/	{ "display", R_DISPLAY, 2 },/'
	mutant no-default undeclared-cpu "an undeclared job was not granted cpu" \
		's/^		need = R_CPU;$/		need = 0;/'
	mutant no-pass nested-pass "the nested call inside its grant was not passed through" \
		's/^		if ((need & ~expand(held)) == 0)$/		if (0)/'
	mutant refuse-waits nested-refused "the nested call that needs more was not refused at once" \
		's/^		return refuse(need & ~expand(held));$/		(void)refuse;/'
	mutant no-cloexec kill-frees "the display unit was still held after the holder was ended with KILL" \
		's/^		fd = openat(g_dfd, n, flags | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK, 0600);$/		fd = openat(g_dfd, n, flags | O_NOFOLLOW | O_NONBLOCK, 0600);/'
	mutant no-order order "a later cpu job was not held back by an earlier display and cpu waiter" \
		's/^		if (seq < mine && (expand(m) & expand(need)) != 0 && !found)$/		if (seq < mine \&\& 0 \&\& (expand(m) \& expand(need)) != 0 \&\& !found)/'
	mutant timing-one-cpu timing-drains "the timing job did not wait for the cpu job that still runs" \
		's/^	int all = (need & (R_TIMING | R_EXCLUSIVE)) != 0;$/	int all = 0;/'
	mutant stale-token kill-frees "the nested call with a dead holder's token was not granted as any other call" \
		's/^	m = gone(fd) ? 0 : read_set(fd);$/	m = read_set(fd);/'
	mutant dead-ticket dead-waiter "a waiter ended with KILL kept its place in the queue" \
		's/^		if (gone(fd))$/		if (0)/'
	mutant no-guard burst "a grant in a burst of 16 exited" \
		's/^		if (flock(g_guard, LOCK_EX | LOCK_NB) == 0)$/		if (1)/' 4
	mutant no-deadline wait-bound "a display job with --wait 1 did not time out behind a display holder" \
		's/^		if (sg_now() >= deadline)$/		if (0)/'
	mutant blocking-guard guard-bound "a job with --wait 1 did not time out while the guard was held" \
		's/^		if (flock(g_guard, LOCK_EX | LOCK_NB) == 0)$/		if (flock(g_guard, LOCK_EX) == 0)/'
	mutant cpu-permanent cpu-mismatch "a call with --cpu 2 on an idle state that last counted 4 did not run" \
		's/^	if (held == 0 \&\& (rec == 0 || !cpu_waiters(ticket)))$/	if (held == 0 \&\& rec == 0 \&\& (rec == 0 || !cpu_waiters(ticket)))/'
	# the live-ticket test dropped (cpu_waiters stays referenced, or -Werror refuses it unused)
	mutant cpu-lone cpu-older "an older tree's hold of count 1 ran beside a hold of count 2" \
		's/^	if (held == 0 \&\& (rec == 0 || !cpu_waiters(ticket)))$/	if (held == 0 \&\& (1 || !cpu_waiters(ticket)))/'
	# the mark ignored, as it is read (marked stays referenced) and as it is written
	mutant cpu-mark-ignored cpu-stale "two --cpu-default 1 calls that queued together took the count 2 of a hold that has ended" \
		's/^		found = (expand(read_set(fd)) \& R_CPU) != 0 \&\& !marked(fd);$/		found = (expand(read_set(fd)) \& R_CPU) != 0 \&\& (1 || !marked(fd));/'
	mutant cpu-mark-unwritten cpu-stale "two --cpu-default 1 calls that queued together took the count 2 of a hold that has ended" \
		's/dprintf(tfd, "%d " GRANT_MARK "\\n%ld/dprintf(tfd, "%d\\n%ld/'
	mutant cpu-junk-taken cpu-junk "a call beside a hold, with junk as the state's cpu count, was not refused" \
		's/^	if (rec <= 0)$/	if (rec == 0)/'
	mutant cpu-junk-shown cpu-junk "--status with junk as the state's cpu count did not end with cpu=? held=1" \
		's/^		if (rec > 0)$/		if (1)/'
	mutant cpu-adopts cpu-overlap "a call naming --cpu 2 beside a hold of count 1 was not refused" \
		's/^	else if (rec != mine)$/	else if (0)/'
	mutant cpu-once cpu-requeue "a waiter that first decided on an idle state was granted beside a hold of another count" \
		's/^		idle = cpu_units(cpu_given, cpu_mine, need, p);$/		idle = first ? cpu_units(cpu_given, cpu_mine, need, p) : idle;/'
	mutant no-nonblock fifo-planted "a call with a fifo planted as a ticket and as its token's holder file was not granted" \
		's/^		fd = openat(g_dfd, n, flags | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK, 0600);$/		fd = openat(g_dfd, n, flags | O_NOFOLLOW | O_CLOEXEC, 0600);/'
	mutant no-regular fifo-planted "$NOREG" \
		's/^	if (fd >= 0 \&\& (fstat(fd, \&st) != 0 || !S_ISREG(st.st_mode)))$/	if (fd >= 0 \&\& 0 \&\& (fstat(fd, \&st) != 0 || !S_ISREG(st.st_mode)))/'
	mutant no-hex token-hex "a live holder file whose name is not 16 hex digits let a call pass through" \
		's/ \&\& strspn(tok, "0123456789abcdef") == 16;$/;/'
	mutant zero-refused wait-zero "a display call with --wait 0 behind a display holder did not time out at once" \
		"s/(s\\[0\\] < '0' /(s[0] < '1' /"
	mutant uncapped wait-cap "a --wait past 999999999 was not refused" \
		's/ || v > GRANT_MAXWAIT)$/)/'
	mutant timeout-guarded first-decision "a call held the guard while nobody read its timeout" \
		's/^	let_go(); \/\* before the event \*\/$/	unlinkat(g_dfd, g_ticket, 0);/'
	mutant refusal-guarded refusal-blocked "a call held the guard while nobody read its refusal" \
		's/^		let_go();$/		unlinkat(g_dfd, ticket, 0);/'
	mutant error-guarded error-blocked "a call that failed held the guard while nobody read its message" \
		's/^	let_go();$/	(void)0;/'
	mutant error-ticket error-blocked "a call that failed kept its place in the queue while nobody read its message" \
		's/^	if (g_ticket\[0\])$/	if (0)/'
	mutant error-units error-blocked "a call that failed kept its unit while nobody read its message" \
		's/^	if (g_child == 0)$/	if (0)/'
	mutant status-guarded status-blocked "--status held the guard while nobody read its output" \
		's/^	out = open_memstream(&text, &len);$/	out = stdout;/'
	mutant seq-any seq-corrupt "a counter that is no plain number was taken" \
		's/^		if (seq < 0)$/		if (0)/'
	mutant seq-last seq-corrupt "a counter that is no plain number was taken ('9223372036854775807" \
		's/seq == 0 || seq == LLONG_MAX ? -1/seq == 0 ? -1/'
	mutant seq-nul seq-corrupt "a counter that is no plain number was taken ('5\\0" \
		's/^		if (n > 0 \&\& strlen(buf) == (size_t)n)$/		if (n > 0)/'
	mutant ticket-any ticket-names "--status showed a file that is no ticket" \
		"s/^	return s\[0\] < '1' .*\$/	return errno != 0 ? 0 : v;/"
	mutant ticket-behind ticket-names "a file that is no ticket held a call back" \
		's/^		if ((seq = ticket_seq(de->d_name)) == 0 \&\& /		if ((seq = strncmp(de->d_name, "q.", 2) == 0 ? 1 : 0) == 0 \&\& /'
	mutant ticket-cpu ticket-names "a file that is no ticket held a call back" \
		's/^		if (ticket_seq(de->d_name) == 0 || strcmp/		if (strncmp(de->d_name, "q.", 2) != 0 || strcmp/'
	mutant status-name status-hostile "--status showed bytes of a state file as they came" \
		's/ \&\& is_token(de->d_name + 2) \&\& / \&\& /'
	mutant status-digits status-hostile "--status showed bytes of a state file as they came" \
		's/^			f\[k\] = "?";$/			(void)0;/'
	mutant status-label status-hostile "--status showed bytes of a state file as they came" \
		's/^	clean_label(f\[nf - 1\], lab, sizeof(lab));$/	strlcpy(lab, f[nf - 1], sizeof(lab));/'
	mutant reap-open reaped "a TERM was sent on to the pid of a command that was reaped" \
		's/^		sigprocmask(SIG_BLOCK, &stops, &was);$/		sigprocmask(SIG_BLOCK, NULL, \&was);/'
	mutant first-unguarded decision-guarded "the guard was free during a call's first decision" \
		's/^	close(sfd);$/	close(sfd); unguard();/'
	mutant burst-no-guard burst-mixed "a mixed burst: a grant exited" \
		's/^		if (flock(g_guard, LOCK_EX | LOCK_NB) == 0)$/		if (1)/' 4
	mutant alrm-blocked alarm-blocked "a call started with SIGALRM blocked did not time out" \
		's/^	sigaddset(&unblk, SIGALRM);$/	(void)0;/'
	mutant alrm-ignored alarm-ignored "a call started with SIGALRM ignored did not time out" \
		's/^	signal_set(SIGALRM, on_tick);$/	(void)on_tick;/'
	# chld-ignored has no mutant: macOS drops the auto-reaping of an
	# inherited SIGCHLD ignore at exec, so without the reset it passes too;
	# the reset is for kernels that keep it
	mutant int-caught int-kept "an inherited ignore on INT was not kept for the command" \
		's/^		sigaction(i, NULL, &g_entry\[i\]);$/		if (i != SIGINT) sigaction(i, NULL, \&g_entry[i]);/'
	# the command gets every signal at its default, as before FIX313
	mutant reset-all-ttou ttou-kept "an inherited ignore on TTOU was not kept for the command" \
		's/^		if (sigismember(&g_changed, i) == 1)$/		if (i != SIGKILL \&\& i != SIGSTOP \&\& (g_entry[i].sa_handler = SIG_DFL) == SIG_DFL)/'
	mutant reset-all-quit quit-kept "an inherited ignore on QUIT was not kept for the command" \
		's/^		if (sigismember(&g_changed, i) == 1)$/		if (i != SIGKILL \&\& i != SIGSTOP \&\& (g_entry[i].sa_handler = SIG_DFL) == SIG_DFL)/'
	mutant hup-caught hup-kept "a call started with HUP ignored put a handler over it" \
		's/^		signal_stop(sg_forward\[k\]);$/		if (sg_forward[k] == SIGHUP) signal_set(SIGHUP, on_stop); else signal_stop(sg_forward[k]);/'
	mutant passthrough-raw passthrough-signals "a passed-through command did not get its caller's signal state" \
		'/ev("passthrough/,/execvp/s/^			signals_for_cmd(0);$/			(void)0;/'
	mutant spawn-raw passthrough-signals "a command the grant started did not get its caller's signal state" \
		's/^		signals_for_cmd(1);$/		(void)0;/'
	mutant dir-follow dir-link "a state directory given as a symbolic link was not refused" \
		's/^	if ((g_dfd = open(g_dir, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC)) < 0)$/	if ((g_dfd = open(g_dir, O_RDONLY | O_DIRECTORY | O_CLOEXEC)) < 0)/'
	mutant status-dead status "--status listed a dead ticket or holder file" \
		's/^	live = !gone(fd);$/	live = 1;/'
	mutant no-child status "--status did not show the holder, its command and the waiters in order" \
		's/^		(void)holder_write(hfd, need, pid, since, lab);$/		(void)0;/'
	mutant dir-dot dir-dot "a state directory ending in . or .. was not refused" \
		's/^	if (strcmp(strrchr(g_dir, .\/.) + 1, ".") == 0 || .*$/	if (0)/'
	mutant term-kept term-blocked "a call started with TERM blocked did not pass TERM on to its command" \
		's/^		sigaddset(&unblk, sg_forward\[i\]);$/		if (sg_forward[i] != SIGTERM) sigaddset(\&unblk, sg_forward[i]);/'
	mutant cmd-term-blocked term-blocked "a call started with TERM blocked did not pass TERM on to its command" \
		's/^		sigdelset(&mask, SIGTERM);$/		(void)0;/'
	mutant stop-term term-ignored "a HUP to a call started with TERM ignored did not end its command" \
		's/ ? SIGKILL : SIGTERM);$/ ? SIGTERM : SIGTERM);/'
	mutant c1-utf8 label-c1 "a C1 control in a label was not shown as '?'" \
		's/^		if (n == 2 \&\& u\[i\] == 0xc2 \&\& u\[i + 1\] <= 0x9f)$/		if (0)/'
	mutant c1-stray label-c1 "a C1 control in a label was not shown as '?'" \
		's/ || (u\[i\] >= 0x80 \&\& u\[i\] <= 0x9f)) ? /) ? /'
	mutant nlink-ok seq-hardlink "a hard link planted as seq was written through" \
		's/ \&\& st\.st_nlink != 1)$/ \&\& 0)/'
	mutant release-first escapee "a second timing job ran while the first one's escaped process still held its lock" \
		's/^	stop_group(pgid);$/	release(); stop_group(pgid);/' 2
	mutant grace-ignored supervised-escapee "a second timing job ran while the supervised process still held its lock" \
		's/^			g_grace_ms = parse_grace(argv\[i + 1\]);$/			(void)parse_grace(argv[i + 1]);/'
	mutant stop-ends stopped "a grant took its command's stop for the command's end" \
		's/^			if (si.si_code == CLD_EXITED || si.si_code == CLD_KILLED || si.si_code == CLD_DUMPED)$/			if (1)/'
	# a grant that QUIT ends frees the unit at once and its watcher KILLs
	# the command (FIX314): the second job may then find the lock free, and
	# the grant's status (131, not 143) is what is left to tell
	mutant quit-unhandled quit-group "a QUIT to the caller's group" \
		's/^		signal_stop(sg_forward\[k\]);$/		if (sg_forward[k] != SIGQUIT) signal_stop(sg_forward[k]);/'
	mutant no-watcher kill-group "a KILL to the grant alone left its command's group running" \
		's/^		kill(-pgid, SIGKILL);$/		(void)0;/'
	mutant watcher-keeps watcher-drops "the display unit was still held after the holder was ended with KILL and its command's group stopped" \
		's/^		if (fd != a \&\& fd != b \&\& fd != dirfd(d))$/		if (fd == -1)/'
	mutant no-go-wait watcher-missing "a command ran without its watcher" \
		's/^		while ((gn = read(go\[0\], \&gc, 1)) < 0 \&\& errno == EINTR)$/		while ((gn = sizeof(gc)) < 0 \&\& errno == EINTR)/'
	mutant unwatched-zero watcher-missing "a grant that refused its command for want of a watcher exited 0, want 127" \
		's/^			_exit(127);$/			_exit(0);/'
	mutant readdir-error watcher-readdir "the display unit was still held after the holder was ended with KILL and its command's group stopped" \
		's/^			listed = errno == 0;$/			listed = 1;/'
	mutant watcher-stoppable watcher-stopped "a terminal's stop of the command's group stopped the watcher" \
		's/^		sigaddset(&term, SIGTERM);$/		sigfillset(\&term);/'
	mutant watcher-stops start-stop "a terminal's stop that reached the watcher before it left the caller's group" \
		's/^		sigaddset(&term, SIGTERM);$/		sigfillset(\&term);/'
	mutant command-stops start-stop "a terminal's stop that reached the command before it left the caller's group" \
		's/^		signal_set(SIGTSTP, SIG_IGN);$/		(void)0;/'
	mutant command-ttin start-stop "a terminal's stop that reached the command before it left the caller's group" \
		's/^		signal_set(SIGTTIN, SIG_IGN);$/		(void)0;/'
	mutant command-ttou start-stop "a terminal's stop that reached the command before it left the caller's group" \
		's/^		signal_set(SIGTTOU, SIG_IGN);$/		(void)0;/'
	mutant stop-ignore-leaks passthrough-signals "a command the grant started did not get its caller's signal state" \
		's/^		signal_set(SIGTSTP, SIG_IGN);$/		signal(SIGTSTP, SIG_IGN);/'
	mutant watcher-ends start-end "signal 1 to the caller's group before the watcher left it: the grant exited 127" \
		's/^		sigaddset(&term, SIGTERM);$/		sigfillset(\&term); signal(SIGHUP, SIG_DFL);/'
	mutant watcher-term-kept start-end "signal 15 to the caller's group before the watcher left it: the grant exited 127" \
		's/^		signal(SIGTERM, SIG_IGN);$/		(void)0;/'
	mutant no-cont stop-stopped "a stopped command that handles TERM did not run its handler: the grant exited 137, want 3" \
		's/^			if (kp\[i\].kp_proc.p_stat == SSTOP)$/			if (0)/'
	# the command alone continued, not the child it waits for
	mutant cont-command stop-stopped "a stopped command that handles TERM did not run its handler: the grant exited 137, want 3" \
		's/^			if (kp\[i\].kp_proc.p_stat == SSTOP)$/			if (kp[i].kp_proc.p_pid == pgid)/'
	mutant no-stop-kill stop-again "a command stopped again after its CONT was not ended: its unit was not free" \
		's/^	if (!killed \&\& !g_self_stop \&\& over(W_GRACE, end))$/	if (0 \&\& !g_self_stop \&\& over(W_GRACE, end))/'
	mutant no-stop-tick stop-ignored "a running command that goes on after a TERM was not ended: its unit was not free" \
		's/^		tick(1); \/\* the stop.s own \*\/$/		(void)0;/'
	# (its case goes red before it makes the file "seen": cleanup must end it)
	mutant stop-no-term stop-ignored "a running command did not get the stop's TERM" \
		's/^		kill(g_child, g_entry\[SIGTERM\].sa_handler == SIG_IGN ? SIGKILL : SIGTERM);$/		kill(g_child, g_entry[SIGTERM].sa_handler == SIG_IGN ? SIGKILL : 0);/'
	mutant cont-running stop-ignored "a command that was not stopped was sent a signal besides the TERM" \
		's/^			if (kp\[i\].kp_proc.p_stat == SSTOP)$/			if (1)/'
	mutant self-stop-killed self-stop "a command under --self-stop was ended by the grant" \
		's/^	if (!killed \&\& !g_self_stop \&\& over(W_GRACE, end))$/	if (!killed \&\& over(W_GRACE, end))/'
	mutant unrun-stops tostop-unrun "a command that cannot be run, on a terminal set to tostop: the grant did not say so and exit 127" \
		's/^		signal(SIGTTOU, SIG_IGN);$/		(void)0;/'
else
	echo "check-grant: the mutants are neither made nor run (CHECK_GRANT_MUTANTS=0)"
fi

# helper: scripts/lib/grant.sh, in a subshell with a scratch tool cache
part=helper
(
	SUPERVISE_CACHE=$tmp/cache
	export SUPERVISE_CACHE
	. "$root/scripts/lib/grant.sh" || fail "scripts/lib/grant.sh cannot be sourced"
	_g=$(gr_path) && [ -x "$_g" ] && [ "${_g#"$tmp/cache/grant-"}" != "$_g" ] ||
		fail "grant.sh did not build the grant into the tool cache"
	"$_g" --dir "$tmp/cache/no-state" --status || fail "the grant grant.sh built does not run"
	[ "$(gr_path)" = "$_g" ] || fail "grant.sh did not find its binary again"
	chmod 777 "$tmp/cache"
	gr_path > "$tmp/gr.out" 2> "$tmp/gr.err" && fail "grant.sh took a tool cache that others may write"
	chmod 700 "$tmp/cache"
	grep -q '^grant: the tool cache is refused' "$tmp/gr.err" || fail "grant.sh refused the cache without saying why"
	# the shared header is part of the source: another one, another binary; a
	# line moved from its start to the end of grant.c, another again; none, a refusal
	mkdir "$tmp/other" && cp "$src" "$tmp/other/" &&
		{ echo '/* another */' && cat "${src%/*}/supervise_group.h"; } > "$tmp/other/supervise_group.h" ||
		fail "cannot copy the grant's source"
	GR_SRC_DIR=$tmp/other
	_o=$(gr_path) && [ "$_o" != "$_g" ] || fail "grant.sh built no new binary for a changed supervise_group.h"
	cp "${src%/*}/supervise_group.h" "$tmp/other/" && echo '/* another */' >> "$tmp/other/${src##*/}" || fail "cannot copy the grant's source"
	[ "$(gr_path)" != "$_o" ] || fail "grant.sh built no new binary for a line moved from supervise_group.h to grant.c"
	rm -f "${tmp:?}/other/supervise_group.h"
	gr_path > /dev/null 2>&1 && fail "grant.sh took a source with no supervise_group.h beside it"
	:
) || exit 1
echo "check-grant: scripts/lib/grant.sh builds the grant once, finds it again, and refuses a tool cache others may write"

# shape: no wait on time in the cases. The words are put together so that
# this line does not match itself.
part=shape
s1=sle s2=ep
pat="(^|[^A-Za-z_])(u|nano)?$s1$s2 *\\(|(^|[^A-Za-z_])$s1$s2 +[0-9]|(^|[^A-Za-z_./-])(/bin/)?p""s +-|/bin/p""s([^A-Za-z]|$)"
if grep -nE "$pat" "$0"; then
	fail "a case waits on time or polls ps (above)"
fi

echo "check-grant: ok ($((SECONDS - start)) s)" && _ok=1
