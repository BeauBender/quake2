# scripts/bench/core/lock.sh: the host lock, one heavy job at a time.
#
# The lock is the directory <state>/lock, made with mkdir (atomic: of two
# callers, exactly one makes it). Its holder file, <state>/lock/holder,
# carries
#   label=<label> pid=<lock shell> child=<supervisor> start=<UTC> token=<token>
# one per line (child= is the command's supervisor since TASK221 slice 3;
# an older harness wrote the command itself there). The maker writes it to a temporary name and links it into
# place (ln, which fails when a holder file is there already, so it never
# replaces another maker's), then checks that the lock directory is still
# the one it made (its inode, read right after the mkdir) and still carries
# its token; otherwise it takes its holder back out and waits like any
# caller. So a maker that stalls between the mkdir and the write for longer
# than the grace below, while a waiter reclaims the directory and a third
# caller makes it again, backs off instead of holding the lock with it. The
# holder then rewrites the file with the supervisor's pid by a rename. The
# state directory is $BENCH_STATE, else $XDG_CACHE_HOME/bench-state, else
# $HOME/.cache/bench-state: per user, the same for every repository and
# worktree, and refused inside a git work tree.
#
# Waiting: a caller that finds the lock held polls every BENCH_LOCK_POLL
# seconds (default 2; at least 0.01, and a poll longer than the whole wait
# is cut to it), in the foreground, for at most BENCH_LOCK_WAIT seconds
# (default 3600), then exits 75 naming the holder's label.
#
# The queue (FIX106): waiters are served in arrival order. On arrival a
# waiter makes a ticket in <state>/queue with mktemp (tmp.<pid>.XXXXXX),
# writes pid=, label= and since= (UTC) into it, and renames it to
# w.<time>.<pid>.<random>: the time from Time::HiRes, zero-padded to
# 12.6 digits (whole seconds from date when perl fails), the pid to 10, so
# the names sort by arrival. Only the waiter whose ticket sorts first among
# the live ones tries the mkdir, and the reclaims below; every other one
# naps. A ticket (or temporary) whose waiter is gone
# (bench_lock_waiter_running on its pid: kill -0 fails, or ps succeeds with
# a state starting with Z, a zombie, KILLed and not yet reaped; a failed or
# empty ps keeps it) is removed by whichever waiter sees it (and left out
# of lock status), and so is a ticket that carries the
# waiter's own pid but is not its own (stale: a dead waiter's pid, reused
# by this one), so a waiter killed while queued holds up the next one for
# one poll. A waiter takes its ticket out the moment its mkdir succeeds,
# and the EXIT trap takes it out on every other exit (giving up, TERM,
# INT, HUP); a maker that backs off puts it back under its first key, so
# it keeps its place. A holder that releases and asks again so gets a
# later ticket than every waiter. Only regular files in the queue are
# read, never a link: anything else with a ticket's name (a FIFO would
# block whoever opens it) is skipped and left in place, by the waiters
# and by lock status.
#
# Re-entry: the holder exports BENCH_LOCK_TOKEN to its command. A nested
# call passes straight through only when that variable equals the token in
# the holder file; any other value (empty, stale or forged) waits like any
# caller.
#
# Reclaim: a lock whose holder pid and child pid are both gone (kill -0
# fails), and whose command's process group (as its supervisor named it in
# the lock directory, or, from an older harness, child=) has no member left, is
# reclaimed and the reclaim is logged, on standard error and in
# <state>/lock.log. Two waiters that see the same dead holder race for the
# guard directory <state>/reclaim.<token> (mkdir again): the winner reads
# the holder again under the guard and removes the lock only if it still
# carries that token and its pids are still gone; then every waiter goes
# back to mkdir, so exactly one gets the lock. A lock directory that has no
# holder file for BENCH_LOCK_GRACE seconds (default 10; its maker died
# between mkdir and the write) is reclaimed the same way, by rmdir, which
# fails if a slow maker wrote its holder meanwhile. A caller killed with
# SIGKILL in the middle of a reclaim leaves its guard behind and blocks that
# one reclaim; remove the reclaim.* directory by hand.
#
# The command: lock run runs it under the process supervisor
# (scripts/lib/supervise.c, through bench_bounded_run, TASK221 slice 3),
# with no wall time: it leads a process group of its own, with every
# signal at its default (its own traps run), and the supervisor owns its
# reap. Its standard input is the caller's, or /dev/null when that is a
# terminal. The group is in the background: a command that uses the
# terminal (sets it with stty, or writes to it under stty tostop) is
# stopped by the terminal. The supervisor runs with --on-stop end
# (BENCH_BOUNDED_ONSTOP, FIX239): it watches SIGCHLD and asks the leader
# with waitid(WSTOPPED), so it sees such a stop, or any stop signal to the
# leader: it says so ("stopped"), stops the group as on a signal (TERM and
# CONT, KILL after the lock's grace), and lock run exits 74 with the lock
# freed, as before TASK221 slice 3. A stop of another member of the
# group is seen too, at the supervisor's tick of a second (FIX275). A
# terminal's Ctrl-C reaches the lock shell, not the command. The holder file's child= is the supervisor's pid. The
# supervisor shares the lock shell's process group, so neither pid stands
# for the command's group: the supervisor's events file is kept in the lock
# directory (<state>/lock/bench-sv.<pid>.<random>, BENCH_BOUNDED_EVDIR),
# and its "spawned ... pgid=<pgid>" line, which the supervisor writes just
# after the spawn, before it watches the group, names that group to the
# waiters (bench_lock_group_live). The window left is from posix_spawnp's
# return to that write, a few instructions: a KILL of the lock shell's
# whole group that lands there leaves the command running with no group
# named, and the lock can then be reclaimed while it runs. A KILL of the
# supervisor alone has the same window (137 with no "spawned" and no
# "reaped": the events file is removed and the lock freed while the
# command runs). The file goes
# with the bounded run's end, and with the lock's release or reclaim.
#
# Release: the EXIT, INT, TERM and HUP traps of bench.sh call
# bench_lock_release, which removes the lock only while the holder file
# still carries this process's token. On INT, TERM or HUP the lock shell
# first stops the command (bench_stop_group: TERM to the supervisor, which
# sends the group TERM and CONT, KILL after bench_lock_grace, twice
# BENCH_STOP_GRACE and at least BENCH_STOP_GRACE + 5 s, clamped to
# 999999999 s, so that a nested
# bench.sh stopping a group of its own with that grace finishes first) and
# waits for the supervisor: the lock is never freed before its "reaped"
# event. When the command exits, what it left running in its group is
# stopped the same way by the supervisor before it returns. So nothing
# left in the command's process group outlives the lock. If the lock shell
# itself is KILLed, the supervisor sees its parent go and stops the group
# (parent-gone). If the supervisor alone is KILLed, the lock shell finds
# its "spawned" event with no "reaped" one and takes it as the
# supervisor's 126 (bench_bounded_lost, review round 2, security B1): the
# group is recorded, the release waits while it has a member, and the
# lock run exits 125. Whatever kills the lock shell or the supervisor
# after the "spawned" line (a KILL of the lock shell's whole process group
# takes both; a supervisor that then cannot empty the group exits 126 with
# no shell left to record it), the waiters take the lock as alive while
# the group named in the lock directory has a member
# (bench_lock_group_live), and reclaim it once the group is empty; only
# the window before that line, above, is open. A pid that leads a new
# group under the same id before the reclaim keeps the lock until it
# ends, as child= did before.
#
# Commands that could not be stopped (FIX184, TASK221): a supervisor that
# could not empty its command's process group (its 126, "could not stop"),
# under the lock or in a bench.sh under it, has the group recorded in the
# lock directory before anything is freed (bench_bounded_untold), and the
# lock run exits 125 and says so.
#
# A group record (TASK221) is written under the group's id <pgid>, as
# <state>/lock/untold.<pgid>:
#   pid=<pgid> start=- written=<when the record is written>
#   token=<the hold> group=<pgid>
# one per line (bench_lock_record; written= is in ps's form of a start
# time, lstart in UTC and the C locale), written to a temporary file mktemp
# makes (untold.tmp.XXXXXX) and renamed into place. It holds the lock while
# kill -0 -- -<pgid> answers (no process takes a group's id while the
# group has a member, so no ps is asked), unless ps shows a process with
# the pid <pgid> that started later than written=
# (bench_lock_untold_reused): the group emptied, and a process that took
# the id after the record was written leads a new group under it, which
# then holds nothing (security I2, round 1). A ps that gives no answer, or
# a group with no leader left, keeps the lock. bench_lock_alive, for
# waiters and lock status, takes the lock as alive while a record is live
# (bench_lock_untold_live); the lock shell's release waits for every live
# record, saying so, with INT, TERM and HUP ignored, before it frees the
# lock and its quiet marker. A record from an older harness, with neither
# group= nor hand=, holds the lock while its pid answers kill -0.
#
# A hand record (TASK221, review round 2) is written for a bounded command
# whose supervisor could not empty its group (its 126) but named no group
# (no "spawned" event: a failed events write, or its "cannot watch the
# command"), under the supervisor's pid <id> (the bounding shell's when
# there is none), as <state>/lock/untold.<id>:
#   pid=<id> start=- written=<when the record is written>
#   token=<the hold> hand=<id>
# Nothing tells when such a command is gone, so it holds the lock until a
# person removes the record (rm -f <state>/lock/untold.<id>); the lock
# shell's release waits for that, and so do the waiters. Each line that
# shows the lock names a hand record as one, with that rm -f, its path in
# single quotes (bench_lock_hand_rm), since the record's own line can be
# lost (a caller that sends its standard error to /dev/null, as snap.sh and
# host.sh do; review round 3): the line bench_lock_record prints, the
# release's keep note, the waiters' line, and lock status ("hand=<ids>" on
# the lock line, then "hand=<id> rm -f '<path>'" for each).

BENCH_STATE_DIR=
BENCH_LOCK_DIR=
BENCH_LOCK_LOG=
BENCH_LOCK_OWNED=
BENCH_LOCK_MINE=
BENCH_LOCK_SINCE=
BENCH_LOCK_GUARD=
BENCH_LOCK_QUEUE=
BENCH_LOCK_KEY=
BENCH_LOCK_QSINCE=
BENCH_LOCK_TICKET=
BENCH_LOCK_TICKET_TMP=
BENCH_LOCK_AHEAD=0

# bench_lock_init: resolves and makes the state directory.
bench_lock_init() {
	if [ -n "${BENCH_STATE:-}" ]; then
		BENCH_STATE_DIR=$BENCH_STATE
	else
		BENCH_STATE_DIR=$(bench_cache_home) || bench_die 2 "set BENCH_STATE or HOME: no per-user directory for the lock"
		BENCH_STATE_DIR=${BENCH_STATE_DIR:?}/bench-state
	fi
	bench_outside_repo "$BENCH_STATE_DIR" "the lock state directory (BENCH_STATE)"
	mkdir -p "${BENCH_STATE_DIR:?}" || bench_die 2 "cannot make the lock state directory"
	BENCH_LOCK_DIR=${BENCH_STATE_DIR:?}/lock
	BENCH_LOCK_LOG=${BENCH_STATE_DIR:?}/lock.log
	BENCH_LOCK_QUEUE=${BENCH_STATE_DIR:?}/queue
}

# bench_lock_enqueue <label>: puts this waiter's ticket in the queue (see
# the top), under the key it took first (BENCH_LOCK_KEY: the time and the
# pid; the random part after it is new), so a ticket put back keeps its
# place.
bench_lock_enqueue() {
	if [ -z "$BENCH_LOCK_KEY" ]; then
		_lq_t=$(perl -MTime::HiRes=time -e 'printf "%019.6f", time' 2> /dev/null) || _lq_t=
		case $_lq_t in
		[0-9][0-9][0-9][0-9][0-9][0-9][0-9][0-9][0-9][0-9][0-9][0-9].[0-9][0-9][0-9][0-9][0-9][0-9]) ;;
		*) _lq_t=$(printf '%012d.000000' "$(date +%s)") ;;
		esac
		BENCH_LOCK_KEY=$_lq_t.$(printf '%010d' "$$")
		BENCH_LOCK_QSINCE=$(bench_utc)
	fi
	mkdir -p "${BENCH_LOCK_QUEUE:?}" 2> /dev/null || bench_die 2 "cannot make the lock queue in the state directory"
	BENCH_LOCK_TICKET_TMP=$(mktemp "${BENCH_LOCK_QUEUE:?}/tmp.$$.XXXXXX" 2> /dev/null) || BENCH_LOCK_TICKET_TMP=
	if [ -z "$BENCH_LOCK_TICKET_TMP" ] ||
		! printf 'pid=%s\nlabel=%s\nsince=%s\n' "$$" "$1" "$BENCH_LOCK_QSINCE" > "$BENCH_LOCK_TICKET_TMP" 2> /dev/null; then
		bench_die 2 "cannot write a ticket in the lock queue"
	fi
	# Named before the rename, so the EXIT trap removes it from then on.
	BENCH_LOCK_TICKET=${BENCH_LOCK_QUEUE:?}/w.$BENCH_LOCK_KEY.${BENCH_LOCK_TICKET_TMP##*.}
	mv -f "$BENCH_LOCK_TICKET_TMP" "$BENCH_LOCK_TICKET" 2> /dev/null || bench_die 2 "cannot write a ticket in the lock queue"
	BENCH_LOCK_TICKET_TMP=
}

# bench_lock_unqueue: takes this process's ticket (and its temporary) out
# of the queue.
bench_lock_unqueue() {
	if [ -n "$BENCH_LOCK_TICKET" ]; then rm -f "${BENCH_LOCK_TICKET:?}"; fi
	if [ -n "$BENCH_LOCK_TICKET_TMP" ]; then rm -f "${BENCH_LOCK_TICKET_TMP:?}"; fi
	BENCH_LOCK_TICKET=
	BENCH_LOCK_TICKET_TMP=
	return 0
}

# bench_lock_waiter_running <pid>: the waiter of a ticket or a temporary is
# still there. Dead only when kill -0 fails, or ps succeeds with a state
# that starts with Z (a zombie: KILLed, not yet reaped, which still answers
# kill -0). A ps that fails (not on PATH, a fork failure, a sandbox) leaves
# the answer to kill -0, asked again; a ps that succeeds and prints nothing
# is no Z, so running. So a reader whose ps is broken never removes a live
# waiter's ticket.
bench_lock_waiter_running() {
	bench_pid_alive "$1" || return 1
	_wr_s=$(ps -o stat= -p "$1" 2> /dev/null) || { bench_pid_alive "$1"; return; }
	case $_wr_s in Z*) return 1 ;; esac
	return 0
}

# bench_lock_head <label>: this waiter's ticket comes first among the live
# ones. Puts the ticket back when it is gone; removes every ticket and
# temporary whose waiter is gone, and a ticket with this process's pid
# that is not its own; counts the live tickets ahead of this one
# (BENCH_LOCK_AHEAD). The glob sorts by name (bench.sh sets LC_ALL=C).
bench_lock_head() {
	if [ -z "$BENCH_LOCK_TICKET" ] || [ ! -e "$BENCH_LOCK_TICKET" ]; then bench_lock_enqueue "$1"; fi
	BENCH_LOCK_AHEAD=0
	_lh_mine=${BENCH_LOCK_TICKET##*/}
	_lh_past=
	for _lh_f in "${BENCH_LOCK_QUEUE:?}"/*; do
		_lh_n=${_lh_f##*/}
		case $_lh_n in
		"$_lh_mine") _lh_past=1 ;;
		w.*)
			# A regular file only, never a link: a FIFO would block the read.
			if [ ! -f "$_lh_f" ] || [ -h "$_lh_f" ]; then continue; fi
			_lh_h=$(cat "$_lh_f" 2> /dev/null) || continue
			_lh_p=$(bench_kv "$_lh_h" pid)
			# Gone: kill -0 fails, or a zombie (KILLed, not yet reaped); or
			# stale: this process's own pid on a ticket that is not its own
			# (a dead waiter's pid, reused by this one).
			if [ "$_lh_p" = "$$" ] || ! bench_lock_waiter_running "$_lh_p"; then
				rm -f "$_lh_f"
			elif [ -z "$_lh_past" ]; then
				BENCH_LOCK_AHEAD=$((BENCH_LOCK_AHEAD + 1))
			fi
			;;
		tmp.*)
			_lh_p=${_lh_n#tmp.}
			bench_lock_waiter_running "${_lh_p%%.*}" || rm -f "$_lh_f"
			;;
		esac
	done
	[ "$BENCH_LOCK_AHEAD" -eq 0 ]
}

# bench_lock_holder: the holder file's text, empty when there is none.
bench_lock_holder() {
	cat "${BENCH_LOCK_DIR:?}/holder" 2> /dev/null || true
}

# bench_lock_mine: this process runs under the lock already, through the
# token its holder exported.
bench_lock_mine() {
	[ -n "${BENCH_LOCK_TOKEN:-}" ] || return 1
	[ "$(bench_kv "$(bench_lock_holder)" token)" = "$BENCH_LOCK_TOKEN" ]
}

# bench_lock_write <label> <child> [new]: writes the holder file, whole, to
# a temporary name, then into place: with "new" by a hard link, which fails
# when there is a holder file already; else by a rename, which replaces
# this process's own.
bench_lock_write() {
	# A temporary file mktemp makes (a name no other process knows ahead, so
	# none can plant a link there; FIX184, round 1).
	_lw_t=$(mktemp "${BENCH_LOCK_DIR:?}/holder.tmp.XXXXXX" 2> /dev/null) || return 1
	if ! printf 'label=%s\npid=%s\nchild=%s\nstart=%s\ntoken=%s\n' \
		"$1" "$$" "$2" "$BENCH_LOCK_SINCE" "$BENCH_LOCK_MINE" > "$_lw_t" 2> /dev/null; then
		rm -f "$_lw_t"
		return 1
	fi
	if [ "${3:-}" = new ]; then
		_lw_st=0
		ln "$_lw_t" "${BENCH_LOCK_DIR:?}/holder" 2> /dev/null || _lw_st=1
		rm -f "$_lw_t"
		return "$_lw_st"
	fi
	mv -f "$_lw_t" "${BENCH_LOCK_DIR:?}/holder" 2> /dev/null && return 0
	rm -f "$_lw_t"
	return 1
}

# bench_dir_id <dir>: the inode of <dir>, empty when it is gone.
bench_dir_id() {
	ls -di "$1" 2> /dev/null | awk '{ print $1 }'
}

# bench_lock_reclaim <token>: removes the lock left by the dead holder that
# carried <token> (empty: a lock with no holder file). Returns 0 when it
# removed the lock.
bench_lock_reclaim() {
	case $1 in
	*[!A-Za-z0-9-]*) return 1 ;;
	esac
	BENCH_LOCK_GUARD=${BENCH_STATE_DIR:?}/reclaim.${1:-noholder}
	if ! mkdir "${BENCH_LOCK_GUARD:?}" 2> /dev/null; then
		BENCH_LOCK_GUARD=
		return 1
	fi
	_lr_st=1
	_lr_h=$(bench_lock_holder)
	_lr_tok=$(bench_kv "$_lr_h" token)
	if [ -n "$1" ]; then
		if [ "$_lr_tok" = "$1" ] && ! bench_lock_alive "$_lr_h"; then
			rm -f "${BENCH_LOCK_DIR:?}/holder" "${BENCH_LOCK_DIR:?}"/holder.tmp.* "${BENCH_LOCK_DIR:?}"/untold.* "${BENCH_LOCK_DIR:?}"/bench-sv.*
			if rmdir "${BENCH_LOCK_DIR:?}" 2> /dev/null; then _lr_st=0; fi
		fi
	elif [ -d "${BENCH_LOCK_DIR:?}" ] && [ ! -e "${BENCH_LOCK_DIR:?}/holder" ] && ! bench_lock_untold_live && ! bench_lock_group_live; then
		rm -f "${BENCH_LOCK_DIR:?}"/holder.tmp.* "${BENCH_LOCK_DIR:?}"/untold.* "${BENCH_LOCK_DIR:?}"/bench-sv.*
		if rmdir "${BENCH_LOCK_DIR:?}" 2> /dev/null; then _lr_st=0; fi
	fi
	rmdir "${BENCH_LOCK_GUARD:?}" 2> /dev/null || true
	BENCH_LOCK_GUARD=
	if [ "$_lr_st" -eq 0 ]; then
		_lr_l=$(bench_kv "$_lr_h" label)
		_lr_p=$(bench_kv "$_lr_h" pid)
		_lr_line="reclaimed a stale lock: label=${_lr_l:-none} pid=${_lr_p:-none} (gone) by pid=$$"
		bench_note "$_lr_line"
		printf '%s %s\n' "$(bench_utc)" "$_lr_line" >> "${BENCH_LOCK_LOG:?}" 2> /dev/null || true
	fi
	return "$_lr_st"
}

# bench_lock_acquire <label>: takes the lock, waiting as described above.
# Returns 0 with the lock held (BENCH_LOCK_OWNED=1), 75 when the wait ran
# out, 2 on a bad setting.
bench_lock_acquire() {
	_la_label=$1
	_la_wait=${BENCH_LOCK_WAIT:-3600}
	_la_poll=${BENCH_LOCK_POLL:-2}
	_la_grace=${BENCH_LOCK_GRACE:-10}
	bench_is_uint "$_la_wait" || bench_die 2 "BENCH_LOCK_WAIT is whole seconds"
	bench_is_uint "$_la_grace" || bench_die 2 "BENCH_LOCK_GRACE is whole seconds"
	if ! bench_is_num "$_la_poll" || ! awk -v p="$_la_poll" 'BEGIN { exit !(p >= 0.01) }'; then
		bench_die 2 "BENCH_LOCK_POLL is a number of seconds, at least 0.01"
	fi
	if [ "$_la_wait" -gt 0 ] && awk -v p="$_la_poll" -v w="$_la_wait" 'BEGIN { exit !(p > w) }'; then
		_la_poll=$_la_wait
	fi
	_la_t0=$(date +%s)
	_la_rand=$(od -An -N6 -tx1 /dev/urandom 2> /dev/null | tr -dc '0-9a-f') || _la_rand=
	BENCH_LOCK_MINE=t-$$-$_la_t0-${_la_rand:-0}
	_la_said=
	_la_bare=
	BENCH_LOCK_KEY=
	bench_lock_enqueue "$_la_label"
	while :; do
		_la_head=
		if bench_lock_head "$_la_label"; then _la_head=1; fi
		if [ -z "$_la_head" ]; then
			# Behind an earlier waiter: nap below.
			_la_bare=
		elif mkdir "${BENCH_LOCK_DIR:?}" 2> /dev/null; then
			# Out of the queue the moment the directory is made, so the next
			# waiter comes first; a maker that backs off below puts its ticket
			# back under its first key.
			bench_lock_unqueue
			_la_id=$(bench_dir_id "$BENCH_LOCK_DIR")
			BENCH_LOCK_OWNED=1
			BENCH_LOCK_SINCE=$(bench_utc)
			if bench_lock_write "$_la_label" "" new; then
				if [ -n "$_la_id" ] && [ "$(bench_dir_id "$BENCH_LOCK_DIR")" = "$_la_id" ] &&
					[ "$(bench_kv "$(bench_lock_holder)" token)" = "$BENCH_LOCK_MINE" ]; then
					return 0
				fi
				# The holder landed in a directory this process did not make
				# (a waiter reclaimed this one during a stall, and another
				# caller made it again): take it back out.
				if [ "$(bench_kv "$(bench_lock_holder)" token)" = "$BENCH_LOCK_MINE" ]; then
					rm -f "${BENCH_LOCK_DIR:?}/holder"
				fi
			fi
			# A reclaimer took the directory before the holder file landed.
			BENCH_LOCK_OWNED=
			bench_lock_enqueue "$_la_label"
		fi
		_la_h=$(bench_lock_holder)
		_la_tok=$(bench_kv "$_la_h" token)
		if [ -z "$_la_head" ]; then
			:
		elif [ -n "$_la_tok" ]; then
			_la_bare=
			if ! bench_lock_alive "$_la_h"; then
				if bench_lock_reclaim "$_la_tok"; then continue; fi
			fi
		elif [ -d "${BENCH_LOCK_DIR:?}" ]; then
			_la_now=$(date +%s)
			if [ -z "$_la_bare" ]; then
				_la_bare=$_la_now
			elif [ $((_la_now - _la_bare)) -ge "$_la_grace" ]; then
				_la_bare=
				if bench_lock_reclaim ""; then continue; fi
			fi
		else
			# Released meanwhile: try again at once, unless mkdir itself keeps
			# failing (the state directory is not writable).
			_la_miss=$((${_la_miss:-0} + 1))
			[ "$_la_miss" -ge 50 ] && bench_die 2 "cannot make the lock directory in the state directory"
			continue
		fi
		_la_miss=0
		if [ -n "$_la_h" ]; then
			_la_who="held by $(bench_kv "$_la_h" label) (pid $(bench_kv "$_la_h" pid), since $(bench_kv "$_la_h" start))"
		elif [ -d "${BENCH_LOCK_DIR:?}" ] && bench_lock_untold_live; then
			_la_who="held by a command under it that could not be stopped (recorded pid $BENCH_LOCK_UNTOLD)"
		elif [ -d "${BENCH_LOCK_DIR:?}" ]; then
			_la_who="held by a holder that has not written its holder file yet"
		else
			_la_who=free
		fi
		# a hand record holds it however the holder stands: named, with
		# its removal (review round 3)
		if [ "$_la_who" != free ] && [ -d "${BENCH_LOCK_DIR:?}" ] && bench_lock_untold_live && [ -n "$BENCH_LOCK_HAND" ]; then
			_la_who="$_la_who; $(bench_lock_hand_note)"
		fi
		_la_q=
		if [ "$BENCH_LOCK_AHEAD" -gt 0 ]; then
			_la_q=", behind $BENCH_LOCK_AHEAD earlier waiter"
			[ "$BENCH_LOCK_AHEAD" -eq 1 ] || _la_q=${_la_q}s
		fi
		if [ $(($(date +%s) - _la_t0)) -ge "$_la_wait" ]; then
			bench_note "the lock is still $_la_who after $_la_wait s$_la_q; giving up"
			bench_lock_unqueue; return 75
		fi
		if [ -z "$_la_said" ]; then
			if [ "$_la_who" = free ]; then
				bench_note "waiting for the lock$_la_q; at most $_la_wait s"
			else
				bench_note "waiting for the lock $_la_who$_la_q; at most $_la_wait s"
			fi
			_la_said=1
		fi
		bench_nap "$_la_poll"
	done
}

# The quiet marker: <state>/quiet, written by lock run --quiet while it
# holds the lock (and by a measuring command under a hold of its own), so
# that the tools of other sessions on the host can hold their work while
# something is measured. key=value lines:
#   pid=<the writer's pid>  session=<id or none>  label=<lock label>
#   start=<UTC>  expires=<seconds since the epoch>  hold=<the lock's token>
#   token=<the marker's own token>
# A reader honours it only while expires is in the future and pid is alive.
# The session is BENCH_SESSION_ID, else CLAUDE_CODE_SESSION_ID: up to 128
# of A-Z a-z 0-9 . _ : -, else none. expires is now plus BENCH_QUIET_TTL
# seconds (default 3600; bench.sh checks it before the lock is taken). It
# is written whole to a temporary file mktemp makes in the state directory
# and renamed into place, and removed by bench_lock_release on every exit of
# its writer (the EXIT, INT, TERM and HUP traps), and by the lock shell
# whose hold it names.

BENCH_QUIET_MINE=

# bench_quiet_live <file>: the marker <file> is there, unexpired, and its
# writer is alive.
bench_quiet_live() {
	_ql_h=$(cat "$1" 2> /dev/null) || return 1
	_ql_e=$(bench_kv "$_ql_h" expires)
	bench_is_uint "${_ql_e:-x}" || return 1
	[ "$_ql_e" -gt "$(date +%s)" ] || return 1
	bench_pid_alive "$(bench_kv "$_ql_h" pid)"
}

# bench_quiet_mark <label> <pid>: writes the marker for <pid>. The lock
# shell that has just taken the lock writes it whatever is there; under a
# hold of its own (a token, not this process's lock) a caller writes it
# only when no live marker is there.
bench_quiet_mark() {
	_qm_f=${BENCH_STATE_DIR:?}/quiet
	if [ "${BENCH_LOCK_OWNED:-}" != 1 ] && bench_quiet_live "$_qm_f"; then
		return 0
	fi
	_qm_ttl=${BENCH_QUIET_TTL:-3600}
	bench_is_uint "$_qm_ttl" || bench_die 2 "BENCH_QUIET_TTL is whole seconds"
	_qm_s=${BENCH_SESSION_ID:-${CLAUDE_CODE_SESSION_ID:-}}
	case $_qm_s in
	'' | *[!A-Za-z0-9._:-]*) _qm_s=none ;;
	esac
	[ "${#_qm_s}" -le 128 ] || _qm_s=none
	_qm_now=$(date +%s)
	_qm_r=$(od -An -N6 -tx1 /dev/urandom 2> /dev/null | tr -dc '0-9a-f') || _qm_r=
	BENCH_QUIET_MINE=q-$$-$_qm_now-${_qm_r:-0}
	# A temporary file mktemp makes (a name no other process knows ahead, so
	# none can plant a link there), renamed into place.
	_qm_t=$(mktemp "${BENCH_STATE_DIR:?}/quiet.tmp.XXXXXX" 2> /dev/null) || _qm_t=
	if [ -z "$_qm_t" ] || ! printf 'pid=%s\nsession=%s\nlabel=%s\nstart=%s\nexpires=%s\nhold=%s\ntoken=%s\n' \
		"$2" "$_qm_s" "$1" "$(bench_utc)" "$((_qm_now + _qm_ttl))" "${BENCH_LOCK_TOKEN:-none}" "$BENCH_QUIET_MINE" > "$_qm_t" 2> /dev/null ||
		! mv -f "$_qm_t" "$_qm_f" 2> /dev/null; then
		if [ -n "$_qm_t" ]; then rm -f "$_qm_t"; fi
		BENCH_QUIET_MINE=
		bench_note "cannot write the quiet marker in the lock state directory"
	fi
}

# bench_quiet_release [owned]: removes the marker when it is the one this
# process wrote, or, in the lock shell, one that names this process's hold
# ("owned": the lock shell's release, which has cleared BENCH_LOCK_OWNED).
bench_quiet_release() {
	[ -n "${BENCH_STATE_DIR:-}" ] || return 0
	_qx_h=$(cat "${BENCH_STATE_DIR:?}/quiet" 2> /dev/null) || return 0
	if { [ -n "$BENCH_QUIET_MINE" ] && [ "$(bench_kv "$_qx_h" token)" = "$BENCH_QUIET_MINE" ]; } ||
		{ { [ "${BENCH_LOCK_OWNED:-}" = 1 ] || [ "${1:-}" = owned ]; } && [ "$(bench_kv "$_qx_h" hold)" = "$BENCH_LOCK_MINE" ]; }; then
		rm -f "${BENCH_STATE_DIR:?}/quiet"
	fi
	BENCH_QUIET_MINE=
}

# bench_lock_release: takes this process's ticket out of the queue (a
# waiter that gave up, or a signal while it waited), removes the quiet
# marker this process wrote, then the lock if this process holds it.
bench_lock_release() {
	if [ -n "${BENCH_LOCK_TICKET:-}${BENCH_LOCK_TICKET_TMP:-}" ]; then bench_lock_unqueue; fi
	if [ "${BENCH_LOCK_OWNED:-}" != 1 ]; then
		bench_quiet_release
		return 0
	fi
	BENCH_LOCK_OWNED=
	_rl_m=
	if [ "$(bench_kv "$(bench_lock_holder)" token)" = "$BENCH_LOCK_MINE" ]; then _rl_m=1; fi
	# A command under the lock that could not be stopped may still run
	# (FIX184): the lock stays held, and said, until no record is live.
	# No signal ends this wait: a KILL leaves the lock to the waiters,
	# which take it as alive (bench_lock_alive) while a record is.
	if [ -n "$_rl_m" ] && bench_lock_untold_live; then
		trap '' INT TERM HUP
		_rl_n=
		if [ -n "$BENCH_LOCK_HAND" ]; then _rl_n="; $(bench_lock_hand_note)"; fi
		bench_note "keeping the lock while recorded pid $BENCH_LOCK_UNTOLD may run: a command under it that could not be stopped$_rl_n"
		while bench_lock_untold_live; do bench_nap 1; done
		bench_note "the recorded commands have ended, or their pids are no longer theirs; freeing the lock"
	fi
	# The quiet marker goes after that wait, with the lock (FIX184, round
	# 1): other sessions hold their work while the command may still run.
	bench_quiet_release owned
	if [ -n "$_rl_m" ]; then
		rm -f "${BENCH_LOCK_DIR:?}/holder" "${BENCH_LOCK_DIR:?}"/holder.tmp.* "${BENCH_LOCK_DIR:?}"/untold.* "${BENCH_LOCK_DIR:?}"/bench-sv.*
		rmdir "${BENCH_LOCK_DIR:?}" 2> /dev/null || true
	fi
	return 0
}

# bench_lock_record <id> group|hand: records in the lock state (see the
# top) a group or hand record for a command whose supervisor could not
# empty its group (its 126). Only under a lock: the one this process holds,
# or the one its BENCH_LOCK_TOKEN names (the lock directory is resolved
# here when this process has not done so).
bench_lock_record() {
	case ${2:-} in
	group | hand) ;;
	*)
		bench_note "bench_lock_record: a record is group or hand, not ${2:-none}"
		return 0
		;;
	esac
	# group: a bounded command's process group its supervisor could not
	# empty (TASK221), live while the group has a member; hand: one whose
	# supervisor named no group, live until it is removed by hand
	# (bench_lock_untold_live)
	_lk_g="$2=$1
"
	_lk_s=-
	if [ -z "${BENCH_LOCK_DIR:-}" ]; then
		[ -n "${BENCH_LOCK_TOKEN:-}" ] || return 0
		# A subshell asks first: bench_lock_init dies on a bad setting.
		if ! (bench_lock_init) > /dev/null 2>&1; then
			bench_note "cannot record pid $1 in the lock state: the lock state directory cannot be resolved; the lock may be freed while it still runs"
			return 0
		fi
		bench_lock_init
	fi
	if [ "${BENCH_LOCK_OWNED:-}" = 1 ]; then
		_lk_k=$BENCH_LOCK_MINE
	elif bench_lock_mine; then
		_lk_k=$BENCH_LOCK_TOKEN
	else
		if [ -n "${BENCH_LOCK_TOKEN:-}" ]; then
			bench_note "cannot record pid $1 in the lock state: the lock BENCH_LOCK_TOKEN names is not held here; the lock may be freed while it still runs"
		fi
		return 0
	fi
	# When it is written, in ps's lstart form (C locale, UTC): a process
	# ps shows started later is not the recorded command (FIX184, round 1).
	_lk_w=$(bench_lock_now)
	# A temporary file mktemp makes (a name no other process knows ahead, so
	# none can plant a link there), renamed into place.
	_lk_t=$(mktemp "${BENCH_LOCK_DIR:?}/untold.tmp.XXXXXX" 2> /dev/null) || _lk_t=
	if [ -n "$_lk_t" ] && printf 'pid=%s\nstart=%s\nwritten=%s\ntoken=%s\n%s' "$1" "$_lk_s" "$_lk_w" "$_lk_k" "$_lk_g" > "$_lk_t" 2> /dev/null &&
		mv -f "$_lk_t" "${BENCH_LOCK_DIR:?}/untold.$1" 2> /dev/null; then
		if [ "${2:-}" = hand ]; then
			bench_note "recorded pid $1 in the lock state with no process group to watch: the lock is kept until the record is removed by hand: $(bench_lock_hand_rm "$1")"
		else
			bench_note "recorded pid $1 in the lock state: the lock is kept while it may still run"
		fi
		return 0
	fi
	if [ -n "$_lk_t" ]; then rm -f "$_lk_t"; fi
	bench_note "cannot record pid $1 in the lock state"
}

# bench_lock_now: the time now, in ps's lstart form of a start time in the
# C locale: its words one blank apart, in UTC (TZ=UTC0) as
# bench_lock_untold_reused reads them, whatever the caller's TZ (FIX184,
# round 2).
bench_lock_now() {
	(
		LC_ALL=C
		export LC_ALL
		TZ=UTC0
		export TZ
		set -f
		# shellcheck disable=SC2046 # split into words; globbing is off
		set -- $(date '+%a %b %e %H:%M:%S %Y')
		printf '%s' "$*"
	)
}

# bench_lock_later <a> <b>: start time <a> is later than <b>, both in
# ps's lstart form in the C locale ("Sun Nov 22 09:45:08 2026", UTC, to
# the second; runs of blanks count as one). False when either is not in
# that form.
bench_lock_later() {
	awk -v a="$1" -v b="$2" '
		function key(s,  f, m) {
			if (split(s, f, " ") != 5) return ""
			m = index("JanFebMarAprMayJunJulAugSepOctNovDec", f[2])
			if (length(f[2]) != 3 || m == 0 || (m - 1) % 3 != 0) return ""
			if (f[3] !~ /^[0-9]+$/ || f[4] !~ /^[0-9][0-9]:[0-9][0-9]:[0-9][0-9]$/ || f[5] !~ /^[0-9][0-9][0-9][0-9]$/) return ""
			gsub(":", "", f[4])
			return sprintf("%s%02d%02d%s", f[5], (m + 2) / 3, f[3], f[4])
		}
		BEGIN { x = key(a); y = key(b); exit !(x != "" && y != "" && x > y) }'
}

# bench_lock_untold_reused <pid> <written>: a group record written at
# <written> (bench_lock_now), whose <pid> ps shows started later than
# that: the process is not the recorded group's leader, which started
# before its record was written, and leads a new group under its id. The
# start time is read in UTC and the C locale, as written= is, whatever the
# caller's TZ. False when ps gives no answer, or either time is not known.
bench_lock_untold_reused() {
	[ -n "$2" ] || return 1
	_ur_n=$(LC_ALL=C TZ=UTC0 ps -o lstart= -p "$1" 2> /dev/null) || return 1
	bench_lock_later "$_ur_n" "$2"
}

BENCH_LOCK_UNTOLD=
BENCH_LOCK_HAND=

# bench_lock_hand_rm <id>: the command that removes the hand record <id>
# by hand, its path in single quotes, a ' in it written '\'' (review round
# 3, security N2), so a copied line cannot break
bench_lock_hand_rm() {
	_lh_p=$(printf '%s' "${BENCH_LOCK_DIR:?}/untold.$1" | sed "s/'/'\\\\''/g")
	printf "rm -f '%s'" "$_lh_p"
}

# bench_lock_hand_note: names each hand record in BENCH_LOCK_HAND (set by
# bench_lock_untold_live) with its removal, "; " apart, for the lines that
# show the lock (review round 3, spec I1 and security I1)
bench_lock_hand_note() {
	_ln_o=
	for _ln_i in $BENCH_LOCK_HAND; do
		_ln_o="${_ln_o:+$_ln_o; }hand record $_ln_i, held until it is removed by hand: $(bench_lock_hand_rm "$_ln_i")"
	done
	printf '%s' "$_ln_o"
}

# bench_lock_untold_live: a command recorded in the lock directory
# (bench_lock_record) may still run: a group record whose group still has
# a member and no later group has its id, a hand record, or a record of an
# older harness (neither group= nor hand=) whose pid answers kill -0. Sets
# BENCH_LOCK_UNTOLD to those pids, one blank apart, and BENCH_LOCK_HAND to
# the hand records among them. Only regular files are read, never a link.
bench_lock_untold_live() {
	BENCH_LOCK_UNTOLD=
	BENCH_LOCK_HAND=
	[ -n "${BENCH_LOCK_DIR:-}" ] || return 1
	for _lu_f in "${BENCH_LOCK_DIR:?}"/untold.[0-9]*; do
		if [ ! -f "$_lu_f" ] || [ -h "$_lu_f" ]; then continue; fi
		_lu_h=$(cat "$_lu_f" 2> /dev/null) || continue
		_lu_p=$(bench_kv "$_lu_h" pid)
		# a leading zero is no id: kill -0 -- -01 is kill(-1, 0) (review
		# round 2, security N1)
		case $_lu_p in
		'' | 0* | 1 | *[!0-9]*) continue ;;
		esac
		# a hand record (TASK221, review round 2): no group to watch, so it
		# is live until it is removed by hand
		if [ "$(bench_kv "$_lu_h" hand)" = "$_lu_p" ]; then
			BENCH_LOCK_UNTOLD="${BENCH_LOCK_UNTOLD:+$BENCH_LOCK_UNTOLD }$_lu_p"
			BENCH_LOCK_HAND="${BENCH_LOCK_HAND:+$BENCH_LOCK_HAND }$_lu_p"
			continue
		fi
		# a group record (TASK221): no process takes a group's id while the
		# group has a member, so no ps is asked
		if [ "$(bench_kv "$_lu_h" group)" = "$_lu_p" ]; then
			kill -0 -- "-$_lu_p" 2> /dev/null || continue # bounded-run: allowed: the lock: a recorded group still has a member; it signals none
			# a later group under the same id: its leader started after the
			# record was written (security I2, round 1)
			if bench_lock_untold_reused "$_lu_p" "$(bench_kv "$_lu_h" written)"; then continue; fi
			BENCH_LOCK_UNTOLD="${BENCH_LOCK_UNTOLD:+$BENCH_LOCK_UNTOLD }$_lu_p"
			continue
		fi
		# an older harness's pid record (TASK221 slice 3 reads no start time)
		bench_pid_alive "$_lu_p" || continue
		BENCH_LOCK_UNTOLD="${BENCH_LOCK_UNTOLD:+$BENCH_LOCK_UNTOLD }$_lu_p"
	done
	[ -n "$BENCH_LOCK_UNTOLD" ]
}

# bench_lock_grace: prints the seconds the lock gives the command's process
# group between TERM and KILL, on a signal and for what the command left
# running alike: twice BENCH_STOP_GRACE (default 10), and at least
# BENCH_STOP_GRACE + 5. The floor lets a nested bench.sh stop its own
# bounded group, which takes up to its grace and 2 s after its KILL, before
# this KILL ends it. The grace is clamped to 999999999 s, the supervisor's
# largest --grace (9 digits): BENCH_STOP_GRACE is at most 9 digits
# (bench_is_uint), so from 500000000 s on twice it would be 10 and the
# supervisor would refuse it. The test comes before any product or sum, so
# no arithmetic here passes 9 digits (the floor then gives way for a
# BENCH_STOP_GRACE above 999999994 s).
bench_lock_grace() {
	_lg_g=${BENCH_STOP_GRACE:-10}
	if [ "$_lg_g" -ge 500000000 ]; then
		_lg_l=999999999
	else
		_lg_l=$((2 * _lg_g))
		[ "$_lg_l" -ge $((_lg_g + 5)) ] || _lg_l=$((_lg_g + 5))
	fi
	printf '%s\n' "$_lg_l"
}

# bench_lock_group_live: the command under the lock may still run: an
# events file of its supervisor in the lock directory (bench-sv.<pid>.*,
# the lock run's BENCH_BOUNDED_EVDIR) names its process group in a
# "spawned" line, and that group still has a member. The supervisor
# writes that line itself just after the spawn (review round 2), so from
# then on the lock is held while the group runs whatever kills the lock
# shell or the supervisor (review round 1, security B1); the window from
# posix_spawnp's return to the write is the one left. An id with a
# leading zero is none. Only regular files are read, never a link or a
# FIFO (the tap's).
bench_lock_group_live() {
	[ -n "${BENCH_LOCK_DIR:-}" ] || return 1
	for _gl_f in "${BENCH_LOCK_DIR:?}"/bench-sv.*; do
		if [ ! -f "$_gl_f" ] || [ -h "$_gl_f" ]; then continue; fi
		_gl_p=$(awk '$1 == "spawned" { for (i = 2; i <= NF; i++) if (index($i, "pgid=") == 1) v = substr($i, 6) } END { print v }' "$_gl_f" 2> /dev/null) || continue
		# a leading zero is no id: kill -0 -- -00 is this shell's own group
		case $_gl_p in
		'' | 0* | 1 | *[!0-9]*) continue ;;
		esac
		kill -0 -- "-$_gl_p" 2> /dev/null && return 0 # bounded-run: allowed: the lock: the group its supervisor named still has a member; it signals none
	done
	return 1
}

# bench_lock_alive <holder text>: the holder's lock shell or its child (the
# command's supervisor) is alive, a command recorded as one that could not
# be stopped may still run (bench_lock_untold_live, FIX184), the command's
# process group, as its supervisor named it in the lock directory, still
# has a member (bench_lock_group_live), or, for a holder an older harness
# wrote (child= the command itself, its group's leader), the group child=
# names still has a member.
bench_lock_alive() {
	_lv_c=$(bench_kv "$1" child)
	bench_pid_alive "$(bench_kv "$1" pid)" && return 0
	bench_pid_alive "$_lv_c" && return 0
	bench_lock_untold_live && return 0
	bench_lock_group_live && return 0
	case $_lv_c in
	'' | 0* | 1 | *[!0-9]*) return 1 ;;
	esac
	kill -0 -- "-$_lv_c" 2> /dev/null # bounded-run: allowed: the lock: its holder group still has a member; it signals none
}

# bench_lock_run [--quiet] <label> -- <command...>: runs the command under
# the lock and exits with its status (75 when the wait ran out; 74 when the
# command stopped, FIX239; 125 when its
# supervisor could not empty its group, with the lock kept while the group
# has a member; 127 when it cannot be run). With --quiet the quiet marker
# is written once the lock is held, before the command starts.
bench_lock_run() {
	_ru_quiet=
	if [ "${1:-}" = --quiet ]; then
		_ru_quiet=1
		shift
	fi
	if [ "$#" -lt 3 ] || [ "$2" != -- ]; then
		bench_die 2 "usage: bench.sh lock run [--quiet] <label> -- <command> [args...]"
	fi
	_ru_label=$1
	shift 2
	bench_is_label "$_ru_label" || bench_die 2 "a lock label is 1 to 64 of A-Z a-z 0-9 . _ : @ + -"
	bench_lock_init
	if bench_lock_mine; then
		# The command becomes this process, so the marker names this pid and
		# the hold; the lock shell of that hold removes it.
		if [ -n "$_ru_quiet" ]; then bench_quiet_mark "$_ru_label" "$$"; fi
		BENCH_QUIET_MINE=
		exec "$@"
	fi
	_ru_st=0
	bench_lock_acquire "$_ru_label" || _ru_st=$?
	[ "$_ru_st" -eq 0 ] || exit "$_ru_st"
	BENCH_LOCK_TOKEN=$BENCH_LOCK_MINE
	export BENCH_LOCK_TOKEN
	if [ -n "$_ru_quiet" ]; then bench_quiet_mark "$_ru_label" "$$"; fi
	# Under the supervisor (bench_bounded_run, no wall time), in a process
	# group of its own; the holder names the supervisor once it has started
	# (bench_lock_started). The lock shell waits for the supervisor with the
	# wait builtin (sv_wait), so a TERM to the lock shell alone, or a signal
	# to its process group (Ctrl-C), runs bench.sh's trap at once, which
	# stops the supervisor (bench_stop_group) and waits for it. A 126 is
	# recorded (bench_bounded_untold) and exits 125, and the release keeps
	# the lock while the group has a member.
	_ru_in=-
	if [ -t 0 ]; then _ru_in=/dev/null; fi
	BENCH_LOCK_LABEL=$_ru_label
	BENCH_BOUNDED_STARTED=bench_lock_started
	BENCH_BOUNDED_QUIT= BENCH_BOUNDED_UNTIL=
	# the supervisor's events go to the lock directory, where its "spawned"
	# line names the command's group to the waiters (bench_lock_group_live)
	BENCH_BOUNDED_EVDIR=$BENCH_LOCK_DIR
	# a stopped command is said, its group stopped, and the lock freed with
	# 74 (FIX239): never a wait without end
	BENCH_BOUNDED_ONSTOP=end
	bench_bounded_run "" "$(bench_lock_grace)" "$_ru_in" - "$@" || _ru_st=$?
	BENCH_BOUNDED_STARTED= BENCH_BOUNDED_EVDIR= BENCH_BOUNDED_ONSTOP=
	exit "$_ru_st"
}

BENCH_LOCK_LABEL=

# bench_lock_started <pid>: the holder file names the supervisor of the
# command under the lock as its child
bench_lock_started() {
	bench_lock_write "$BENCH_LOCK_LABEL" "$1" || true
}

# bench_lock_status: prints "lock=free", or "lock=held" with the holder;
# then a line for each live waiter, in the order they get the lock:
# "waiter=<n> label=<label> pid=<pid> since=<UTC>".
bench_lock_status() {
	bench_lock_init
	if [ ! -d "${BENCH_LOCK_DIR:?}" ]; then
		echo lock=free
	else
		_ls_h=$(bench_lock_holder)
		# The recorded commands that may still run (FIX184), when any, and
		# the hand records among them: "hand=<ids>" on the lock line, then
		# a line "hand=<id> rm -f '<path>'" for each (review round 3)
		_ls_u= _ls_k=
		if bench_lock_untold_live; then
			_ls_u=" untold=$(printf '%s' "$BENCH_LOCK_UNTOLD" | tr ' ' ,)"
			_ls_k=$BENCH_LOCK_HAND
		fi
		if [ -n "$_ls_k" ]; then _ls_u="$_ls_u hand=$(printf '%s' "$_ls_k" | tr ' ' ,)"; fi
		if [ -z "$_ls_h" ]; then
			# Held only by a recorded command that may still run (FIX184,
			# round 1), when any.
			echo "lock=held label=none holder=unwritten$_ls_u"
		else
			_ls_p=$(bench_kv "$_ls_h" pid)
			_ls_c=$(bench_kv "$_ls_h" child)
			_ls_a=no
			if bench_lock_alive "$_ls_h"; then _ls_a=yes; fi
			printf 'lock=held label=%s pid=%s child=%s alive=%s since=%s%s\n' \
				"$(bench_kv "$_ls_h" label)" "$_ls_p" "${_ls_c:-none}" "$_ls_a" "$(bench_kv "$_ls_h" start)" "$_ls_u"
		fi
		for _ls_x in $_ls_k; do printf 'hand=%s %s\n' "$_ls_x" "$(bench_lock_hand_rm "$_ls_x")"; done
	fi
	_ls_i=0
	for _ls_f in "${BENCH_LOCK_QUEUE:?}"/w.*; do
		if [ ! -f "$_ls_f" ] || [ -h "$_ls_f" ]; then continue; fi
		_ls_q=$(cat "$_ls_f" 2> /dev/null) || continue
		bench_lock_waiter_running "$(bench_kv "$_ls_q" pid)" || continue
		_ls_i=$((_ls_i + 1))
		printf 'waiter=%s label=%s pid=%s since=%s\n' "$_ls_i" \
			"$(bench_kv "$_ls_q" label)" "$(bench_kv "$_ls_q" pid)" "$(bench_kv "$_ls_q" since)"
	done
}
