# scripts/bench/core/lock.sh: the host lock, one heavy job at a time.
#
# The lock is the grant (scripts/lib/grant.c, built on first use by
# scripts/lib/grant.sh; TASK258 slice 3b-2, record 0017). bench.sh lock
# run [--quiet] [--needs WORDS] asks it for a set of resources (timing,
# display, simulator, cpu, exclusive; no --needs asks for cpu, --quiet adds
# timing), with --cpu "$BENCH_LOCK_CPU" when it is set, else --cpu-default
# 1 (FIX323: the count in force, or 1 when no cpu unit is held and no
# older tree's call waits for one), and --wait
# "$BENCH_LOCK_WAIT" (default 3600), in the grant's state directory
# <state>/grant (mode
# 0700, made by bench_lock_init). The grant holds each unit by an flock of
# its own process, so the kernel frees it when the grant ends, however it
# ends: there is no holder directory, no queue of the shell's, no reclaim,
# and no pid is read. Its waiters are served in arrival order; a set is
# granted whole or not at all. The state directory is $BENCH_STATE, else
# $XDG_CACHE_HOME/bench-state, else $HOME/.cache/bench-state: per user,
# the same for every repository and worktree, and refused inside a git
# work tree.
#
# lock run becomes (exec) the grant, so the lock run's pid is the grant's,
# and the grant runs the internal command "bench.sh lock held" once the
# set is granted: the lock shell. It first takes <state>/lock (the bridge,
# below), and then, before its command, waits while a process group that an
# earlier hold recorded still has a member (a hold ended by KILL: Signals,
# below; FIX425), within what is left of the wait, then 75; the one such
# group it does not wait for is the group it was itself called from (that
# of an ancestor: the command of a KILLed hold that calls lock run). It
# writes a lock.log row (granted, with
# the label, the needs and the seconds waited), the quiet marker with
# --quiet, and runs the command under the process supervisor, which starts
# it as "bench.sh lock command": that records the command's process group
# in the hold's records directory and then becomes the command (70, with
# the command not started, when the record cannot be written or when the
# holder in <state>/lock is no longer this hold's); its release
# (once the command is over; the EXIT trap's when a signal or an error
# ends the shell first) waits for the hold's live records, removes the quiet
# marker and the records directory, and writes the freed row (the label
# and the seconds held). The grant frees the set once the lock shell is
# reaped. Its status is the lock shell's: the command's own, 75 when the
# wait ran out, 74 when the command stayed stopped (FIX239), 125 when the
# supervisor could not empty its group, 127
# when the command cannot be run, and the grant's own 69 (a nested call
# that needs more than its holder holds, refused at once), 70 (the grant's
# state cannot be used; the lock's own 70 for a <state>/held that is a
# link, which lock status gets too) and 78 (BENCH_LOCK_CPU differs from the count of
# the holds of cpu units running now, which lock status's cpu= line shows,
# or of an older tree's call waiting for cpu units: run it again once they
# end, or leave BENCH_LOCK_CPU unset), which pass through.
#
# Waiting: the grant's events go to a file in TMPDIR, unlinked at once and
# read by a small watcher (bench_lock_watch) that the grant cannot block
# (a regular file never stalls a write). At the first decision that did
# not grant it prints one "waiting for the lock" line naming the needs and
# the holders (lock status's view) and ends; it also ends at the grant's
# first other event, or when the grant is gone. Past the wait the grant
# says "grant: the wait bound passed" and exits 75.
#
# Re-entry: the lock shell exports BENCH_LOCK_TOKEN, the grant's token, to
# its command. lock run passes it to the grant as GRANT_TOKEN (and no
# GRANT_TOKEN of the caller's), so a nested call whose set lies inside its
# holder's runs at once (the grant's pass-through), one that needs more is
# refused (69), and a stale or forged token asks like any caller. The lock
# shell of a pass-through writes the quiet marker with --quiet (only when
# no live one is there) and becomes the command.
#
# Signals: the grant runs the lock shell in a process group of its own
# (FIX314), so a signal to the caller's process group (a terminal's Ctrl-C
# or Ctrl-\) reaches only the grant. The grant sends INT, QUIT, TERM and
# HUP on to the lock shell as TERM (each unless it was ignored when lock
# run started: the grant keeps that ignore, and the signal does nothing), and exits
# with the lock shell's status: 143 (a stop that reaches the grant's child
# before it leaves the caller's group gives that signal's own, 130 say: the
# header of grant.c). A lock shell that is stopped then is continued, and
# not KILLed however long its own stop takes (--self-stop); but a HUP, a
# Ctrl-C or a Ctrl-\ to a lock run that was started with TERM ignored (a
# TERM does nothing then) is a KILL of the lock shell (137, unless it had
# already ended), which frees the lock without the release below (the header of
# grant.c, the stop of cmd). A signal that comes once the release has
# begun is ignored: the command is over, and the status is its own (or
# 125), not 143. The lock shell's INT, TERM and HUP traps
# stop the command (bench_stop_group: the stop to the supervisor, which sends
# the group TERM and CONT, KILL after bench_lock_grace) and wait for the
# supervisor's "reaped" event before the release. The supervisor is in the
# lock shell's group. A KILL of the lock shell: the grant stops that group
# before it frees the units (TERM, its --grace of bench_lock_grace plus 5,
# then KILL), so the supervisor, which takes the TERM (or sees its parent
# go), finishes its own stop of the command's group (KILL after
# bench_lock_grace) first. A KILL of the grant alone (the lock run's pid,
# or a KILL to the caller's group, which the lock shell has left) frees the
# grant at once, and the grant's watcher, a member of the lock shell's
# group, KILLs that group: the lock shell and its supervisor end, and the
# command, in a group of its own, runs on. A TERM to that group ends the
# watcher first, whoever sent it, and a KILL of the grant after that does
# not reach a member that ignores TERM (the header of grant.c).
# No command of this tree starts beside one that such a KILL left running,
# but one that it calls itself, by a lock run of its own or of a
# descendant's (bench_lock_left: the group of an ancestor is not waited
# for, as a nested call under a live hold passes through)
# (FIX425, docs/runbook/FIX425.md): the command's group is on record from
# before its start (cmd.<pgid>, below), a KILLed lock shell removes no
# record, and the next lock shell waits while a recorded group of an
# earlier hold has a member (bench_lock_left), saying "waiting for the lock
# ... while process group <id> still runs", then 75. That holds for a KILL
# of the lock shell in its release too, while it waits for a record. And
# for a KILL that comes before the record is there: the command's process
# starts the command only while the holder in <state>/lock is its own
# hold's, read after its record is in place, and the next lock shell writes
# its holder there before it reads the records, so one of the two sees the
# other (bench_lock_command). A tree
# from before FIX425 reads no record of another hold and starts its command;
# for that, record 0016 rests the lock's guarantee on each run's quiet
# evidence, so the overlap costs at most a measurement that refuses itself
# (docs/runbook/TASK258.md).
#
# The command: the lock shell runs it under the process supervisor
# (scripts/lib/supervise.c, through bench_bounded_run), with no wall time:
# it leads a process group of its own, with every signal at its default,
# and the supervisor owns its reap. Its standard input is the caller's, or
# /dev/null when that is a terminal. The group is in the background: a
# command that uses the terminal (reads it, sets it with stty, or writes to
# it under stty tostop) is stopped by it. A command whose own process is stopped
# never holds the lock without end (FIX239): the supervisor runs with --stopped
# BENCH_LOCK_STOPPED (2 s), so a command that a terminal or a stop signal
# (STOP, TSTP, TTIN, TTOU) stopped, and that nobody continued within that
# time, is said, its group stopped as on a signal (TERM and CONT, KILL
# after bench_lock_grace, so no member is left for the next hold to wait
# for), and lock run exits 74 with the lock freed, as before TASK221 slice
# 3. One that is continued within the time runs on. Only the command's own
# stop is seen (the leader's), as the shell watch saw it; a terminal stops
# the whole group. A Ctrl-Z at the terminal does not reach the command: it
# stops the grant alone (the header of grant.c), and the command runs on
# under the lock until fg or bg continues the grant. The supervisor's
# events file is in TMPDIR, like any bounded run's. If the supervisor
# alone is KILLed, the lock shell finds its "spawned" event with no
# "reaped" one and takes it as the supervisor's 126 (bench_bounded_lost):
# the group is recorded, the release waits while it has a member, and the
# lock run exits 125.
#
# Commands that could not be stopped (FIX184, TASK221): a supervisor that
# could not empty its command's process group (its 126, "could not stop"),
# under the lock or in a bench.sh under it, has the group recorded in the
# hold's records directory before anything is freed (bench_bounded_untold), and the
# lock run exits 125 and says so.
#
# The bridge to the mkdir lock, for the switch only (TASK258 slice 3b-2
# review, security I1; its removal is a card of its own, once no tree on
# the host runs the mkdir lock). A tree on an older commit takes the lock
# by making the directory <state>/lock with a holder file in it, and never
# looks at the grant; so the two generations exclude each other through
# that directory. The lock shell keeps an old-format holder there for the
# life of its hold (bench_lock_old_take, before the "granted" row):
#   label=<label> pid=<the lock shell> child=<the grant> start=<UTC>
#   token=<the grant's token>
# made as the older tree makes it (mkdir, then a holder file written to a
# temporary name and linked into place), which an older tree takes as held
# while either pid lives; the release removes it, with the directory.
# Under an older tree's hold (<state>/lock holds a live holder whose
# token= is the caller's BENCH_LOCK_TOKEN and names no grant hold:
# bench_lock_old_mine), lock run passes straight through, as the older
# tree does, without asking the grant, so BENCH_LOCK_TOKEN keeps the outer
# token all the way down. Otherwise, before it asks the grant, lock run
# waits, at most BENCH_LOCK_WAIT
# seconds, then 75, while <state>/lock holds a live holder that is not its
# own (its token= is not the caller's BENCH_LOCK_TOKEN) and is no lock
# shell's (its token names no live grant hold; bench_lock_old_wait),
# by the older tree's rules (bench_lock_old_live: pid= or child= answers
# kill -0, or child= names a process group with a member; a directory with
# no holder file yet counts as held for 10 s from when it is first seen).
# That wait starts the one bound: the grant gets what is left of it.
# The lock shell then takes the directory, waiting until the same bound
# for a live holder (the older tree may take it in between), and removes a
# dead holder's directory as the older tree does (bench_lock_old_reclaim:
# under the guard <state>/reclaim.<token>, and a "reclaimed a stale lock"
# row in lock.log). So while the bridge lasts, two grants (a display and a
# cpu one, say) do not run at once either: the second waits for the
# first's holder in <state>/lock.
# A tree older than 3b-1 keeps its records (untold.*, and its supervisor's
# events files bench-sv.*) in <state>/lock and holds the lock while they
# live, its holder's pids dead or not. Such an entry keeps <state>/lock
# held, dead holder or none, until each is proven gone by that tree's rules
# (bench_lock_old_kept, FIX336): a regular file this process can read once,
# every line of it one its writer writes, that names a command by a valid
# id, which no longer runs (bench_lock_old_parse). One that cannot be read,
# a link, a hand record, one that names no command, or one with any other
# byte or line keeps it for as long as it is there (FIX324: fail closed). With the holder dead and every
# record proven gone, the reclaim removes them with the holder; lock status
# shows the recorded commands that may still run, and the removal for a
# person to run once none does (bench_lock_old_recs_live).
# The holder file is read only while it is a regular file and not a link
# (bench_lock_old_holder; FIX324 review round 2, security I1: an open of a
# FIFO there blocks); one of another type keeps <state>/lock held for as
# long as it is there (fail closed), and lock status shows it.
# The bridge leaves on a trigger (FIX324, record 0017): each lock run or
# lock shell that meets an older tree's holder (waits for it, or runs
# under it) appends one dated line to <state>/bridge.log
# (bench_lock_old_met), lock status prints the last date as
# "bridge-older=<UTC>" (no such line: never), and a card of its own
# removes the bridge once that shows no older holder for 7 days and no
# checkout or extract on the host still runs a lock.sh from before 3b-2:
# the file records meetings only, not every use, and its absence is no
# evidence (review round 1, security I2).
#
# The records directory of a hold is <state>/held/<token> (TASK258 slice
# 3b-1), <token> the hold's BENCH_LOCK_TOKEN, made mode 0700 by the first
# record; <state>/held is made by bench_lock_init, mode 0700. The hold's
# own release and lock status read it, and the release removes it; the
# directory of a hold that was ended by KILL stays, and each later lock
# shell reads it before its command starts (bench_lock_left, FIX425). That
# lock shell removes the cmd.* records of commands that have ended, and the
# directory with them when it holds nothing else; one with an untold.*
# record stays until a person removes it (lock status's stale= line).
#
# The command's own record (FIX425) is <state>/held/<token>/cmd.<pgid>,
# with a group record's lines (below), written by the command's process
# itself before it becomes the command (bench_lock_command), so no KILL
# leaves a running command without one; with its record in place it reads
# the holder in <state>/lock, and starts nothing unless that is its own
# hold's. It is live by a group record's
# rules. The release removes it once its group is gone, as it is after the
# supervisor's reap, and leaves it, with the directory, when it comes while
# the group still has a member; lock
# status shows it only for a stale directory, among its untold= ids, and
# shows no line for a directory that holds nothing but the cmd.* records of
# commands that have ended. A tree
# from before FIX425 neither writes nor reads the name: its release and its
# lock status read untold.* alone.
#
# A group record (TASK221) is written under the group's id <pgid>, as
# <state>/held/<token>/untold.<pgid>:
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
# a group with no leader left, keeps the lock. The lock shell's release
# waits for every live record (bench_lock_untold_live), saying so, with
# INT, TERM and HUP ignored, before it frees the lock and its quiet
# marker; lock status shows them. A record from an older harness, with neither
# group= nor hand=, holds the lock while its pid answers kill -0.
#
# A record that cannot be read, or that names no valid id, tells nothing of
# its command (FIX329), so it holds the lock, by the id in its name, until a
# later read or a person: lock status adds "unread=<id> runs" while a group
# of that id has a member, else "unread=<id> rm -f '<path>'", to be run once
# the command has ended. A records directory that cannot be
# listed holds it too, shown as untold=unlisted.
#
# A hand record (TASK221, review round 2) is written for a bounded command
# whose supervisor could not empty its group (its 126) but named no group
# (no "spawned" event: a failed events write, or its "cannot watch the
# command"), under the supervisor's pid <id> (the bounding shell's when
# there is none), as <state>/held/<token>/untold.<id>:
#   pid=<id> start=- written=<when the record is written>
#   token=<the hold> hand=<id>
# Nothing tells when such a command is gone, so it holds the lock until a
# person removes the record (rm -f <state>/held/<token>/untold.<id>); the
# lock shell's release waits for that. What is at a record's name and is no
# regular file (a FIFO, a link, a directory) is not opened and holds it in
# the same way (FIX499; a directory's removal is rm -rf). Each line that
# shows a hand record names it as one, with that rm, its path in single quotes
# (bench_lock_hand_rm), since the record's own line can be lost (a caller
# that sends its standard error to /dev/null, as snap.sh and host.sh do;
# review round 3): the line bench_lock_record prints, the release's keep
# note, and lock status ("hand=<ids>" on the lock line, then
# "hand=<id> rm -f '<path>'", or rm -rf, for each).

BENCH_STATE_DIR=
BENCH_LOCK_GRANT=
BENCH_LOCK_HELD=
BENCH_LOCK_HOLD=
BENCH_LOCK_LOG=
BENCH_LOCK_OWNED=
BENCH_LOCK_MINE=
BENCH_LOCK_LABEL=
# the seconds a command under the lock may stay stopped (FIX239): long
# enough that a STOP and CONT sent one after the other (a test, a tool
# that looks at a process) end nothing, short beside any hold; not a
# setting, so the environment's value is not read
BENCH_LOCK_STOPPED=2
BENCH_LOCK_T1=
BENCH_GRANT=
BENCH_LOCK_OLD=
BENCH_LOCK_OLDH=
BENCH_LOCK_OLDOWN=
BENCH_LOCK_OLDODD=
BENCH_LOCK_OLDBARE=
# Load-bearing: bench_lock_old_free removes the path BENCH_LOCK_OLDTMP names
# and frees <state>/lock by BENCH_LOCK_BRIDGE, so neither may come in from
# the environment; only bench_lock_old_take sets them, OLDTMP from mktemp
# (review round 3, security N5).
BENCH_LOCK_BRIDGE=
BENCH_LOCK_OLDTMP=
BENCH_LOCK_OLDWAITED=
BENCH_LOCK_OLDMET=
BENCH_LOCK_OLDREC=0
BENCH_LOCK_OLDLIVE=
BENCH_LOCK_OLDKEEP=
BENCH_LOCK_OLDGONE=
BENCH_LOCK_OLDBAD=
BENCH_LOCK_OLDNONE=
BENCH_LOCK_GUARD=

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
	BENCH_LOCK_LOG=${BENCH_STATE_DIR:?}/lock.log
	# the grant's state (mode 0700): an absolute path built here, whose
	# last component is "grant", never one that ends in /, . or ..
	_li_p=$(cd "${BENCH_STATE_DIR:?}" 2> /dev/null && pwd -P) || _li_p=
	case $_li_p in
	/*) ;;
	*) bench_die 2 "cannot resolve the lock state directory" ;;
	esac
	BENCH_LOCK_GRANT=${_li_p%/}/grant
	if [ ! -d "${BENCH_LOCK_GRANT:?}" ]; then
		mkdir -m 700 "${BENCH_LOCK_GRANT:?}" 2> /dev/null || [ -d "${BENCH_LOCK_GRANT:?}" ] || bench_die 2 "cannot make the lock's grant directory"
	fi
	# the older tree's lock directory, which the bridge keeps (see the top)
	BENCH_LOCK_OLD=${BENCH_STATE_DIR:?}/lock
	# the holds' records (see the top), one directory per hold
	BENCH_LOCK_HELD=${BENCH_STATE_DIR:?}/held
	if [ ! -d "${BENCH_LOCK_HELD:?}" ]; then
		mkdir -m 700 "${BENCH_LOCK_HELD:?}" 2> /dev/null || [ -d "${BENCH_LOCK_HELD:?}" ] || bench_die 2 "cannot make the lock's records directory"
	fi
	# never a link (FIX425 review round 2, security N2): records are removed
	# there by name, and a link would have that done elsewhere; the grant
	# refuses its own directory the same way (70)
	[ ! -h "${BENCH_LOCK_HELD:?}" ] || bench_die 70 "the lock's records directory, <state>/held, is a link: remove it"
}

# bench_lock_hold <token>: sets BENCH_LOCK_HOLD to the records directory
# of the hold <token>, <state>/held/<token>; empty, and false, for a token
# that is empty or not of A-Z a-z 0-9 and -.
bench_lock_hold() {
	BENCH_LOCK_HOLD=
	case ${1:-} in
	'' | *[!A-Za-z0-9-]*) return 1 ;;
	esac
	BENCH_LOCK_HOLD=${BENCH_LOCK_HELD:?}/$1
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
# writer is alive. One that is not a regular file is no marker, and is not
# opened (bench_quiet_release).
bench_quiet_live() {
	if [ ! -f "$1" ] || [ -h "$1" ]; then return 1; fi
	_ql_h=$(cat "$1" 2> /dev/null) || return 1
	_ql_e=$(bench_kv "$_ql_h" expires)
	bench_is_uint_max "${_ql_e:-x}" 10 || return 1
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
# One that is not a regular file is no marker of this harness's: it is left
# and not opened, since the release takes no signal and an open of a FIFO
# blocks (FIX499).
bench_quiet_release() {
	[ -n "${BENCH_STATE_DIR:-}" ] || return 0
	if [ ! -f "${BENCH_STATE_DIR:?}/quiet" ] || [ -h "${BENCH_STATE_DIR:?}/quiet" ]; then return 0; fi
	_qx_h=$(cat "${BENCH_STATE_DIR:?}/quiet" 2> /dev/null) || return 0
	if { [ -n "$BENCH_QUIET_MINE" ] && [ "$(bench_kv "$_qx_h" token)" = "$BENCH_QUIET_MINE" ]; } ||
		{ { [ "${BENCH_LOCK_OWNED:-}" = 1 ] || [ "${1:-}" = owned ]; } && [ "$(bench_kv "$_qx_h" hold)" = "$BENCH_LOCK_MINE" ]; }; then
		rm -f "${BENCH_STATE_DIR:?}/quiet"
	fi
	BENCH_QUIET_MINE=
}

# bench_lock_release: removes the quiet marker this process wrote; in the
# lock shell, waits for the hold's live records, then removes the marker
# that names its hold and the hold's records directory, and writes the
# lock.log row "freed". The grant frees the set once this process ends.
bench_lock_release() {
	if [ -n "${BENCH_LOCK_GUARD:-}" ]; then
		rmdir "${BENCH_LOCK_GUARD:?}" 2> /dev/null || true
		BENCH_LOCK_GUARD=
	fi
	if [ "${BENCH_LOCK_OWNED:-}" != 1 ]; then
		bench_quiet_release
		bench_lock_old_free
		return 0
	fi
	# A command under the lock that could not be stopped may still run
	# (FIX184): the lock stays held, and said, until no record of this
	# hold is live. This release is the records' only waiter while the
	# hold lasts (TASK258 slice 3b-1): no signal ends the wait, and a KILL
	# of this shell frees the grant, which reads no record; only the next
	# lock shell then waits for them (bench_lock_left, FIX425). So nothing
	# else may end this
	# shell before the wait is over (FIX329): no signal (its trap exits) and
	# no command that fails (set -e). What still can, a fork that fails, runs
	# the EXIT trap, whose release starts again, since the hold is given up
	# only after the wait.
	trap '' INT TERM HUP
	set +e
	bench_lock_hold "${BENCH_LOCK_MINE:-}" || :
	if bench_lock_untold_live; then
		_rl_n=
		if [ -n "$BENCH_LOCK_HAND" ]; then _rl_n="; $(bench_lock_hand_note)"; fi
		bench_note "keeping the lock while recorded pid $BENCH_LOCK_UNTOLD may run: a command under it that could not be stopped$_rl_n${BENCH_LOCK_UNREAD:+; the record of $BENCH_LOCK_UNREAD could not be read: lock status shows its removal once its group is gone}"
		while bench_lock_untold_live; do bench_nap 1; done
		bench_note "the recorded commands have ended, or their pids are no longer theirs; freeing the lock"
	fi
	BENCH_LOCK_OWNED=
	# The quiet marker goes after that wait, with the lock (FIX184, round
	# 1): other sessions hold their work while the command may still run.
	bench_quiet_release owned
	# then this hold's records
	if [ -n "$BENCH_LOCK_HOLD" ]; then
		rm -f "${BENCH_LOCK_HOLD:?}"/untold.*
		# The command's own record (FIX425) goes only once its group is gone,
		# as it is when the supervisor has reaped it. A release that comes
		# while the group has a member (this shell ended by an error under a
		# running command) frees the lock as before and leaves the record,
		# and so the directory: the next lock shell waits for that group
		# (bench_lock_left).
		bench_lock_cmd_gone || :
		rmdir "${BENCH_LOCK_HOLD:?}" 2> /dev/null || true
	fi
	bench_lock_old_free
	_rl_h=$(bench_lock_since "${BENCH_LOCK_T1:-}")
	bench_lock_log "freed label=$BENCH_LOCK_LABEL held=$_rl_h token=$BENCH_LOCK_MINE"
	return 0
}

# bench_lock_log <text>: appends "<UTC> <text>" to <state>/lock.log; a
# failed write is no error. A lock.log that is there and is not a regular
# file is left, and the row said instead (FIX499, as bench_lock_old_met).
bench_lock_log() {
	if [ -h "${BENCH_LOCK_LOG:?}" ] || { [ -e "$BENCH_LOCK_LOG" ] && [ ! -f "$BENCH_LOCK_LOG" ]; }; then
		bench_note "not logged: <state>/lock.log is not a regular file (a link, a FIFO or another type): $1"
		return 0
	fi
	printf '%s %s\n' "$(bench_utc)" "$1" >> "${BENCH_LOCK_LOG:?}" 2> /dev/null || true
}

# bench_lock_since <seconds since the epoch>: the whole seconds from then
# to now; 0 for a time that is not 1 to 12 digits or lies ahead.
bench_lock_since() {
	case ${1:-} in
	'' | 0* | *[!0-9]*) echo 0; return 0 ;;
	esac
	[ "${#1}" -le 12 ] || { echo 0; return 0; }
	_ss_n=$(date +%s)
	if [ "$_ss_n" -ge "$1" ]; then echo $((_ss_n - $1)); else echo 0; fi
}

# bench_lock_old_live <holder text>: the older tree's holder is live, by
# its own rules (bench_lock_alive of TASK258 slice 3b-1): its lock shell
# (pid=) or its child= answers kill -0, or child= names a process group
# that still has a member (a holder of an older harness still, whose
# child= was the command).
bench_lock_old_live() {
	_ol_c=$(bench_kv "$1" child)
	bench_pid_alive "$(bench_kv "$1" pid)" && return 0
	bench_pid_alive "$_ol_c" && return 0
	case $_ol_c in
	'' | 0* | 1 | *[!0-9]*) return 1 ;;
	esac
	kill -0 -- "-$_ol_c" 2> /dev/null # bounded-run: allowed: the lock bridge: the holder group of an older tree still has a member; it signals none
}

# bench_lock_old_records: <state>/lock holds a pre-3b-1 tree's records
# (FIX324): any entry named untold.* or bench-sv.*, of any type. Such a
# tree (the 3870daf-era lock.sh) keeps its group and hand records and its
# supervisor's events files there and holds the lock while they live, by
# rules this tree does not read, even once its holder's pid= and child=
# are gone; no tree from 3b-1 on writes them there. So they keep the
# directory held until each is proven gone (bench_lock_old_kept, FIX336;
# fail closed). BENCH_LOCK_OLDREC is their count.
bench_lock_old_records() {
	BENCH_LOCK_OLDREC=0
	for _oc_f in "${BENCH_LOCK_OLD:?}"/untold.* "${BENCH_LOCK_OLD:?}"/bench-sv.*; do
		if [ -e "$_oc_f" ] || [ -h "$_oc_f" ]; then BENCH_LOCK_OLDREC=$((BENCH_LOCK_OLDREC + 1)); fi
	done
	[ "$BENCH_LOCK_OLDREC" -gt 0 ]
}

# bench_lock_old_parse <record> (FIX336 review round 4): reads a pre-3b-1
# tree's record once and parses that one text by the grammar its writer
# follows (the 3870daf-era bench_lock_record and the supervisor's events,
# scripts/lib/supervise.c; docs/runbook/FIX336.md, "Review round 4"). It
# fails, the record not proven, when the record is not a regular file, is
# a link, has a name of other than plain characters (an untold.* one not
# untold.<a valid id>), cannot be read, holds a NUL, ends in a line cut
# short, has a line that is not one its writer writes, or names a key that
# carries an id twice or by anything but one valid id: an untold.<id>
# record has one pid=, the <id> of its name, and a group= that is empty or
# that id; an events file's "spawned" lines name the one id twice (pid=,
# pgid=). Else _op_k is its kind (e an empty untold.<id> record, which
# names no command; h a hand record; g a group record; p an older pid
# record; s an events file, which names one spawned group at least), _op_i
# the ids it names, one blank apart, and _op_w a group record's written=.
# bench_lock_old_recs_live tests those ids, and never reads the record
# again.
bench_lock_old_parse() {
	_op_k= _op_i= _op_w=
	if [ ! -f "$1" ] || [ -h "$1" ]; then return 1; fi
	_op_b=${1##*/}
	case $_op_b in
	*[!A-Za-z0-9._-]*) return 1 ;;
	untold.*)
		_op_n=${_op_b#untold.}
		case $_op_n in
		'' | 0* | 1 | *[!0-9]*) return 1 ;;
		esac
		;;
	*) _op_n= ;;
	esac
	# the one read: a NUL becomes a byte no line of the grammar has, and the
	# "." after the text keeps its last newline
	_op_h=$(LC_ALL=C tr '\000' '!' < "$1" 2> /dev/null && echo .) || return 1
	case $_op_h in
	*.) _op_h=${_op_h%.} ;;
	*) return 1 ;;
	esac
	if [ -z "$_op_h" ] && [ -n "$_op_n" ]; then
		# the older tree writes a record to a temporary file, then renames
		# it to untold.<pid>, so this one is no write in progress (FIX336
		# review round 1, spec I1)
		_op_k=e
		return 0
	fi
	case $_op_h in
	*'
') ;;
	*) return 1 ;;
	esac
	_op_r=$(printf '%s' "$_op_h" | LC_ALL=C awk -v n="$_op_n" '
		n != "" && /^pid=[0-9]+$/ { if (!c["pid"]++) p = substr($0, 5); next }
		n != "" && /^group=[0-9]*$/ { if (!c["group"]++) g = substr($0, 7); next }
		n != "" && /^hand=[0-9]+$/ { if (!c["hand"]++) h = substr($0, 6); next }
		n != "" && /^start=[A-Za-z0-9: ?-]*$/ { c["start"]++; next }
		n != "" && /^written=[A-Za-z0-9: -]*$/ { if (!c["written"]++) w = substr($0, 9); next }
		n != "" && /^token=[A-Za-z0-9._-]*$/ { c["token"]++; next }
		n == "" && /^spawned pid=[0-9]+ pgid=[0-9]+$/ { if (substr($2, 5) != substr($3, 6)) bad = 1; s = s " " substr($3, 6); next }
		n == "" && /^((exited|reaped) status=-?[0-9]+|(signal|ignored|term-sent) name=(INT|TERM|HUP|[?])|(escaped|parent-gone|parent-hold) pid=[0-9]+|group-left count=[0-9]+|deadline|grace-end|kill-sent|group-empty|probe|held|held-recheck|held-stop)$/ { next }
		{ bad = 1 }
		END {
			if (bad) exit 1
			if (n != "") {
				if (c["pid"] != 1 || p "" != n "") exit 1
				if (c["start"] > 1 || c["written"] > 1 || c["token"] > 1 || c["group"] > 1 || c["hand"] > 1) exit 1
				if (g != "" && g != p) exit 1
				if (c["hand"]) { if (h != p || c["group"]) exit 1; t = "h" } else t = (g == p ? "g" : "p")
				s = " " p
			} else t = "s"
			if (s == "") exit 1
			k = split(s, a, " ")
			for (i = 1; i <= k; i++) if (a[i] !~ /^[1-9][0-9]*$/ || a[i] == "1") exit 1
			print t "|" w "|" substr(s, 2)
		}') || return 1
	_op_k=${_op_r%%|*}
	_op_r=${_op_r#*|}
	_op_w=${_op_r%%|*}
	_op_i=${_op_r#*|}
}

# bench_lock_old_recs_live: reads each of a pre-3b-1 tree's records in
# <state>/lock once (bench_lock_old_parse) and tests the ids that parse
# gives by that tree's rules (the 3870daf-era bench_lock_untold_live and
# bench_lock_group_live): a group record's group with a member (or its
# leader there) and no later group under its id, a hand record, an older
# pid record that answers kill -0, and an events file's spawned groups
# while one has a member (bench_lock_old_live, which reads each as a
# child=); any of them that kill -0 refuses as not permitted is another
# user's, there still (FIX336 review round 1, security N1). For lock
# status (FIX324 review round 1, security N1) and bench_lock_old_kept.
# BENCH_LOCK_OLDLIVE is those ids, one blank apart, BENCH_LOCK_HAND the hand
# records' among them; BENCH_LOCK_OLDBAD is the names of the records not
# proven (the parse failed), a comma apart, and BENCH_LOCK_OLDNONE those
# of the records that name no command that may still run, one blank apart.
# It only reads, and signals nothing.
bench_lock_old_recs_live() {
	BENCH_LOCK_OLDLIVE= BENCH_LOCK_HAND= BENCH_LOCK_OLDBAD= BENCH_LOCK_OLDNONE=
	for _rl_f in "${BENCH_LOCK_OLD:?}"/untold.* "${BENCH_LOCK_OLD:?}"/bench-sv.*; do
		if [ ! -e "$_rl_f" ] && [ ! -h "$_rl_f" ]; then continue; fi
		_rl_b=${_rl_f##*/}
		if ! bench_lock_old_parse "$_rl_f"; then
			BENCH_LOCK_OLDBAD="${BENCH_LOCK_OLDBAD:+$BENCH_LOCK_OLDBAD,}$_rl_b"
			continue
		fi
		_rl_n=
		for _rl_p in $_op_i; do
			case $_op_k in
			h) BENCH_LOCK_HAND="${BENCH_LOCK_HAND:+$BENCH_LOCK_HAND }$_rl_p" ;;
			g) { bench_lock_old_live "child=$_rl_p" && ! bench_lock_untold_reused "$_rl_p" "$_op_w"; } || bench_lock_old_eperm "$_rl_p" || continue ;;
			p) bench_pid_alive "$_rl_p" || bench_lock_old_eperm "$_rl_p" || continue ;;
			*) bench_lock_old_live "child=$_rl_p" || bench_lock_old_eperm "$_rl_p" || continue ;;
			esac
			_rl_n=1
			case " $BENCH_LOCK_OLDLIVE " in
			*" $_rl_p "*) continue ;;
			esac
			BENCH_LOCK_OLDLIVE="${BENCH_LOCK_OLDLIVE:+$BENCH_LOCK_OLDLIVE }$_rl_p"
		done
		if [ -z "$_rl_n" ]; then BENCH_LOCK_OLDNONE="${BENCH_LOCK_OLDNONE:+$BENCH_LOCK_OLDNONE }$_rl_b"; fi
	done
	[ -n "$BENCH_LOCK_OLDLIVE" ]
}

# bench_lock_old_eperm <id> (FIX336 review round 1, security N1): kill -0
# refuses the process <id> or the process group <id> as not permitted, so
# it is there, another user's, and a pre-3b-1 tree's record naming it may
# still run (fail closed). Read for those records alone (bench_pid_alive
# counts it gone, as its other callers want). It signals nothing.
bench_lock_old_eperm() {
	case $1 in
	'' | 0* | 1 | *[!0-9]*) return 1 ;;
	esac
	for _oe_i in "$1" "-$1"; do
		_oe_e=$(LC_ALL=C kill -0 -- "$_oe_i" 2>&1) && continue # bounded-run: allowed: the lock bridge: a record of an older tree names a process of another user; it signals none
		case $_oe_e in
		*'not permitted'*) return 0 ;;
		esac
	done
	return 1
}

# bench_lock_old_kept (FIX336): a pre-3b-1 tree's records in <state>/lock
# (bench_lock_old_records) keep it held: one is there and the commands they
# name are not all proven gone. A record is proven gone only on positive
# proof from one parse of one read of it (bench_lock_old_parse, review
# round 4) whose ids bench_lock_old_recs_live, by the older tree's own
# rules, finds none of that may still run; a hand record, whose command
# nothing tells gone, never is. Anything else keeps it (fail closed,
# FIX324). BENCH_LOCK_OLDKEEP says what keeps it, for the waiting lines
# (bench_lock_old_who); BENCH_LOCK_OLDGONE is the names of the records
# proven gone, one blank apart, which the reclaim removes. It only reads,
# and signals nothing.
bench_lock_old_kept() {
	BENCH_LOCK_OLDKEEP= BENCH_LOCK_OLDGONE=
	bench_lock_old_records || return 1
	if bench_lock_old_recs_live; then
		BENCH_LOCK_OLDKEEP="recorded commands that may still run, untold=$(printf '%s' "$BENCH_LOCK_OLDLIVE" | tr ' ' ,)"
	fi
	if [ -n "$BENCH_LOCK_OLDBAD" ]; then
		# a name is shown with any character but a plain one as ?
		BENCH_LOCK_OLDKEEP="${BENCH_LOCK_OLDKEEP:+$BENCH_LOCK_OLDKEEP; }records not proven gone, $(printf '%s' "$BENCH_LOCK_OLDBAD" | LC_ALL=C tr -c 'A-Za-z0-9._,-' '?')"
	fi
	if [ -z "$BENCH_LOCK_OLDKEEP" ]; then
		BENCH_LOCK_OLDGONE=$BENCH_LOCK_OLDNONE
		return 1
	fi
	BENCH_LOCK_OLDKEEP="a pre-3b-1 tree's records ($BENCH_LOCK_OLDKEEP)"
	return 0
}

# bench_lock_old_holder: prints the holder file of <state>/lock, read only
# while it is a regular file and not a link (FIX324 review round 2,
# security I1: an open of a FIFO there blocks lock status for ever, and a
# link would be read from elsewhere); nothing when there is none. 1, with
# nothing printed, when one is there of another type (a link, a FIFO or
# another type), which is never opened. Every read of that file goes here.
bench_lock_old_holder() {
	_oh_f=${BENCH_LOCK_OLD:?}/holder
	if [ -f "$_oh_f" ] && [ ! -h "$_oh_f" ]; then
		cat "$_oh_f" 2> /dev/null || :
		return 0
	fi
	[ ! -e "$_oh_f" ] && [ ! -h "$_oh_f" ]
}

# bench_lock_old_busy: <state>/lock is held by a holder that is not this
# process's own: a holder file whose token= is not BENCH_LOCK_TOKEN and
# that is live (bench_lock_old_live), a pre-3b-1 tree's records there
# (bench_lock_old_records: with a dead holder or none, and never the
# caller's own; FIX324), a holder file that is not a regular file
# (bench_lock_old_holder: never read, so held for as long as it is there,
# never the caller's own; review round 2, security I1: fail closed), or
# the directory with no holder file with a token yet, for 10 s from when
# this process first saw it so (the older tree's BENCH_LOCK_GRACE
# default). BENCH_LOCK_OLDH is the holder file's text, BENCH_LOCK_OLDOWN 1
# when it is live and its token is BENCH_LOCK_TOKEN, BENCH_LOCK_OLDODD 1
# when it is not a regular file.
bench_lock_old_busy() {
	BENCH_LOCK_OLDH= BENCH_LOCK_OLDOWN= BENCH_LOCK_OLDODD= BENCH_LOCK_OLDKEEP=
	if [ ! -d "${BENCH_LOCK_OLD:?}" ]; then
		BENCH_LOCK_OLDBARE=
		return 1
	fi
	BENCH_LOCK_OLDH=$(bench_lock_old_holder) || {
		BENCH_LOCK_OLDH=
		BENCH_LOCK_OLDODD=1
	}
	_ob_t=$(bench_kv "$BENCH_LOCK_OLDH" token)
	if [ -n "$_ob_t" ]; then
		BENCH_LOCK_OLDBARE=
		if ! bench_lock_old_live "$BENCH_LOCK_OLDH"; then
			# a dead holder that left a pre-3b-1 tree's records there is
			# held, never the caller's own, until each is proven gone
			# (FIX324: fail closed; FIX336)
			bench_lock_old_kept || return 1
			return 0
		fi
		# a live holder of the caller's own hold (a stale token, whose holder
		# is dead, is no hold: it is reclaimed like any dead one)
		if [ "$_ob_t" = "${BENCH_LOCK_TOKEN:-}" ]; then
			BENCH_LOCK_OLDOWN=1
			return 1
		fi
		return 0
	fi
	# no holder file with a token: held while one that is not a regular
	# file is there (review round 2) or a pre-3b-1 tree's records are, not
	# all proven gone (FIX324, FIX336), else for 10 s from when it was
	# first seen
	if [ -n "$BENCH_LOCK_OLDODD" ]; then
		BENCH_LOCK_OLDBARE=
		return 0
	fi
	bench_lock_old_kept && return 0
	_ob_n=$(date +%s)
	: "${BENCH_LOCK_OLDBARE:=$_ob_n}"
	[ $((_ob_n - BENCH_LOCK_OLDBARE)) -lt 10 ]
}

# bench_lock_old_who: "<label> (pid <pid>, since <start>)" of the holder
# in BENCH_LOCK_OLDH, or what stands for it when there is none. When
# something else keeps <state>/lock (BENCH_LOCK_OLDKEEP: a pre-3b-1 tree's
# records, set by bench_lock_old_busy, or a reclaim that cannot finish, set
# by bench_lock_old_take), it is named, and the holder as a dead one
# (FIX336): a dead pid is never called the holder.
bench_lock_old_who() {
	if [ -n "$BENCH_LOCK_OLDKEEP" ]; then
		if [ -n "$BENCH_LOCK_OLDH" ]; then
			printf '%s, left by the dead holder %s (pid %s, since %s),\n' "$BENCH_LOCK_OLDKEEP" "$(bench_kv "$BENCH_LOCK_OLDH" label)" "$(bench_kv "$BENCH_LOCK_OLDH" pid)" "$(bench_kv "$BENCH_LOCK_OLDH" start)"
		else
			printf '%s, with no holder file,\n' "$BENCH_LOCK_OLDKEEP"
		fi
	elif [ -n "$BENCH_LOCK_OLDH" ]; then
		printf '%s (pid %s, since %s)\n' "$(bench_kv "$BENCH_LOCK_OLDH" label)" "$(bench_kv "$BENCH_LOCK_OLDH" pid)" "$(bench_kv "$BENCH_LOCK_OLDH" start)"
	elif [ -n "$BENCH_LOCK_OLDODD" ]; then
		echo "a holder file that is not a regular file (a link, a FIFO or another type), which is not read,"
	else
		echo "a holder that has not written its holder file yet"
	fi
}

# bench_lock_old_where: where the holder in BENCH_LOCK_OLDH holds
# <state>/lock, for the lock shell's give-up line (FIX324): as a lock shell
# of this tree (its token names a live grant hold), or as an older tree's
# (bench_lock_old_elder); neither for one that has gone meanwhile (FIX493).
bench_lock_old_where() {
	if bench_lock_token_held "$(bench_kv "$BENCH_LOCK_OLDH" token)"; then
		echo "the bridge's lock directory, <state>/lock, as a lock shell of this tree"
	elif bench_lock_old_elder; then
		echo "an older tree's lock directory, <state>/lock,"
	else
		echo "<state>/lock"
	fi
}

# bench_lock_old_elder (FIX493): the holder just read into BENCH_LOCK_OLDH
# is an older tree's: its token names no live grant hold
# (bench_lock_token_held) and, read again after that, the holder there has
# the same token. A lock shell's release frees <state>/lock before its
# grant's hold ends, so a hold of this tree that ended between the read and
# the test has gone by then, or another holder has its place. Not so for a
# lock shell ended by KILL: it frees nothing, and its holder is still taken
# for an older tree's. The token names the hold and the text does not: an
# older tree writes its holder file again, with the same token, once its
# command has a pid. With no holder file read there is no second look: an
# older tree's may just have come.
bench_lock_old_elder() {
	! bench_lock_token_held "$(bench_kv "$BENCH_LOCK_OLDH" token)" || return 1
	[ -z "$BENCH_LOCK_OLDH" ] || [ "$(bench_kv "$(bench_lock_old_holder)" token)" = "$(bench_kv "$BENCH_LOCK_OLDH" token)" ]
}

# bench_lock_old_other: <state>/lock is busy (bench_lock_old_busy) with
# an older tree's holder (bench_lock_old_elder). A lock shell's holder is
# waited for in the grant's own queue.
bench_lock_old_other() {
	bench_lock_old_busy && bench_lock_old_elder
}

# bench_lock_old_mine: <state>/lock holds a live holder of an older
# tree's whose token= is the caller's BENCH_LOCK_TOKEN (bench_lock_old_busy
# sets BENCH_LOCK_OLDOWN) and names no grant hold: the caller runs under
# an older tree's hold. A lock shell's holder carries its grant's token,
# whose nested calls go to the grant (its pass-through or its 69).
# Running under it, the caller has met that older tree's holder, so it
# logs the meeting (bench_lock_old_met; FIX324 review round 1,
# correctness I1): lock run's pass-through and every caller of
# bench_lock_caller_holds.
bench_lock_old_mine() {
	bench_lock_old_busy || :
	[ -n "$BENCH_LOCK_OLDOWN" ] && bench_lock_old_elder || return 1
	bench_lock_old_met # under that hold: met it
	return 0
}

# bench_lock_caller_holds: the caller holds a lock of either generation:
# the grant hold BENCH_LOCK_TOKEN names (bench_lock_token_held), or an
# older tree's live hold in <state>/lock whose token= is the caller's
# (bench_lock_old_mine). An older hold covers every resource: the old lock
# is the whole host. Every "does the caller hold a lock" test goes here
# (review round 3: the one predicate for the class of correctness B1 and
# I1); a test of "this exact grant hold" calls bench_lock_token_held.
bench_lock_caller_holds() {
	bench_lock_token_held "${BENCH_LOCK_TOKEN:-}" || bench_lock_old_mine
}

# bench_lock_old_met: the bridge's removal trigger (FIX324, record 0017).
# Called when <state>/lock has just been found busy (bench_lock_old_busy),
# or held by the caller's own older hold (bench_lock_old_mine, review round
# 1), with an older tree's holder (bench_lock_old_elder): when there is one
# (a holder file with a token, or a pre-3b-1 tree's records; a directory
# with neither has no holder to tell), appends one line "<UTC> met an older
# tree's holder in <state>/lock" to <state>/bridge.log, once per process.
# The line names no holder, host or account; lock status shows the last
# date. A failed write is no error. It appends only while bridge.log is
# absent or a regular file and not a link (review round 1, security I1:
# an open of a FIFO there blocks, past BENCH_LOCK_WAIT, and a link would
# write elsewhere); anything else is left as it is, with one line on
# standard error.
bench_lock_old_met() {
	[ -z "$BENCH_LOCK_OLDMET" ] || return 0
	[ -n "$(bench_kv "$BENCH_LOCK_OLDH" token)" ] || bench_lock_old_records || return 0
	BENCH_LOCK_OLDMET=1
	_om_f=${BENCH_STATE_DIR:?}/bridge.log
	if [ -h "$_om_f" ] || { [ -e "$_om_f" ] && [ ! -f "$_om_f" ]; }; then
		bench_note "not logged: <state>/bridge.log is not a regular file (a link, a FIFO or another type), so this meeting with an older tree's holder in <state>/lock is not in it"
		return 0
	fi
	printf "%s met an older tree's holder in <state>/lock\n" "$(bench_utc)" >> "$_om_f" 2> /dev/null || true
}

# bench_lock_old_wait <needs> <wait> <asked>: lock run's wait, before it
# asks the grant, while an older tree holds <state>/lock
# (bench_lock_old_other): one waiting line, then 75 once <wait> seconds
# have passed since <asked> (seconds since the epoch).
bench_lock_old_wait() {
	bench_lock_old_other || return 0
	bench_lock_old_met
	BENCH_LOCK_OLDWAITED=1
	_ow_t0=$3
	bench_note "waiting for the lock (needs $1) held by $(bench_lock_old_who) in an older tree's lock directory, <state>/lock; at most $2 s"
	while bench_lock_old_other; do
		if [ $(($(date +%s) - _ow_t0)) -ge "$2" ]; then
			bench_note "the lock is still held by $(bench_lock_old_who) in an older tree's lock directory after $2 s; giving up"
			exit 75
		fi
		bench_nap 0.2
	done
}

# bench_lock_old_take <until>: the lock shell takes <state>/lock for its
# hold (see the top), waiting while it is busy until <until> (seconds
# since the epoch); 0 once taken (BENCH_LOCK_BRIDGE=1) or when the holder
# there is the caller's own (a hold of an older tree's, under which this
# runs: nothing is written), 75 past <until>. Exits 70 when the directory
# cannot be made or its holder file not written.
bench_lock_old_take() {
	_ot_miss=0
	while :; do
		if mkdir "${BENCH_LOCK_OLD:?}" 2> /dev/null; then
			# made: from here a signal's release frees it (bench_lock_old_free;
			# review round 2, N3), the holder file once it is linked
			BENCH_LOCK_BRIDGE=made
			BENCH_LOCK_OLDTMP=$(mktemp "${BENCH_LOCK_OLD:?}/holder.tmp.XXXXXX" 2> /dev/null) || BENCH_LOCK_OLDTMP=
			if [ -n "$BENCH_LOCK_OLDTMP" ] && printf 'label=%s\npid=%s\nchild=%s\nstart=%s\ntoken=%s\n' \
				"$BENCH_LOCK_LABEL" "$$" "$PPID" "$(bench_utc)" "$BENCH_LOCK_MINE" > "$BENCH_LOCK_OLDTMP" 2> /dev/null &&
				ln "$BENCH_LOCK_OLDTMP" "${BENCH_LOCK_OLD:?}/holder" 2> /dev/null; then
				BENCH_LOCK_BRIDGE=1
				rm -f "${BENCH_LOCK_OLDTMP:?}"
				BENCH_LOCK_OLDTMP=
				return 0
			fi
			bench_lock_old_free
			bench_die 70 "cannot write the holder file of the older tree's lock directory, <state>/lock"
		fi
		if ! bench_lock_old_busy; then
			# Not reached from a normal flow: lock run passes straight through
			# under the caller's own older hold before the grant runs this
			# lock shell. Kept for a holder that appears in between, which
			# needs the caller's own hold to be made later (review round 3,
			# correctness N5).
			[ -z "$BENCH_LOCK_OLDOWN" ] || return 0
			if [ ! -d "${BENCH_LOCK_OLD:?}" ]; then
				# freed meanwhile: try again at once, unless mkdir keeps failing
				_ot_miss=$((_ot_miss + 1))
				[ "$_ot_miss" -lt 50 ] || bench_die 70 "cannot make the older tree's lock directory, <state>/lock"
				continue
			fi
			if bench_lock_old_reclaim "$(bench_kv "$BENCH_LOCK_OLDH" token)"; then continue; fi
			_ot_t=$(bench_kv "$BENCH_LOCK_OLDH" token)
			# the holder is dead and no record keeps the directory, but the
			# reclaim cannot finish: the give-up line says so (FIX336 review
			# round 1, correctness I2)
			BENCH_LOCK_OLDKEEP="a reclaim that cannot finish (a reclaim guard <state>/reclaim.$(printf '%s' "${_ot_t:-noholder}" | LC_ALL=C tr -c 'A-Za-z0-9-' '?') left, or an entry in <state>/lock that rmdir cannot remove)"
		elif bench_lock_old_elder; then
			bench_lock_old_met
		fi
		_ot_miss=0
		[ "$(date +%s)" -lt "$1" ] || return 75
		bench_nap 0.2
	done
}

# bench_lock_old_reclaim <token>: removes <state>/lock left by the dead
# holder that carried <token> (empty: a directory with no holder file), as
# the older tree does: under the guard directory <state>/reclaim.<token>
# (reclaim.noholder), with the holder read again under it; logged on
# standard error and in lock.log. 0 when it removed the directory.
bench_lock_old_reclaim() {
	case $1 in
	*[!A-Za-z0-9-]*) return 1 ;;
	esac
	BENCH_LOCK_GUARD=${BENCH_STATE_DIR:?}/reclaim.${1:-noholder}
	if ! mkdir "${BENCH_LOCK_GUARD:?}" 2> /dev/null; then
		BENCH_LOCK_GUARD=
		return 1
	fi
	_or_st=1
	_or_h=$(bench_lock_old_holder) || _or_h=
	# A pre-3b-1 tree's records keep the directory (FIX324) until each is
	# proven gone (bench_lock_old_kept, FIX336): nothing is removed while
	# one keeps it, and only the records proven gone are removed, by name,
	# so one that comes between the test and the rmdir stays, with the
	# directory.
	if [ -n "$1" ]; then
		if [ "$(bench_kv "$_or_h" token)" = "$1" ] && ! bench_lock_old_live "$_or_h" && ! bench_lock_old_kept; then
			rm -f "${BENCH_LOCK_OLD:?}/holder" "${BENCH_LOCK_OLD:?}"/holder.tmp.*
			for _or_g in $BENCH_LOCK_OLDGONE; do rm -f "${BENCH_LOCK_OLD:?}/$_or_g"; done
			if rmdir "${BENCH_LOCK_OLD:?}" 2> /dev/null; then _or_st=0; fi
		fi
	elif [ -d "${BENCH_LOCK_OLD:?}" ] && [ ! -e "${BENCH_LOCK_OLD:?}/holder" ] && ! bench_lock_old_kept; then
		rm -f "${BENCH_LOCK_OLD:?}"/holder.tmp.*
		for _or_g in $BENCH_LOCK_OLDGONE; do rm -f "${BENCH_LOCK_OLD:?}/$_or_g"; done
		if rmdir "${BENCH_LOCK_OLD:?}" 2> /dev/null; then _or_st=0; fi
	fi
	rmdir "${BENCH_LOCK_GUARD:?}" 2> /dev/null || true
	BENCH_LOCK_GUARD=
	if [ "$_or_st" -eq 0 ]; then
		_or_l=$(bench_kv "$_or_h" label)
		_or_p=$(bench_kv "$_or_h" pid)
		_or_r=
		if [ -n "$BENCH_LOCK_OLDGONE" ]; then _or_r=" records=$(printf '%s' "$BENCH_LOCK_OLDGONE" | tr ' ' ,) (gone)"; fi
		bench_note "reclaimed a stale lock: label=${_or_l:-none} pid=${_or_p:-none} (gone)$_or_r by pid=$$"
		bench_lock_log "reclaimed a stale lock: label=${_or_l:-none} pid=${_or_p:-none} (gone)$_or_r by pid=$$"
	fi
	return "$_or_st"
}

# bench_lock_old_free: the release's part of the bridge: removes the
# holder this lock shell wrote in <state>/lock (while it still carries
# this hold's token) and its own temporary file, then the directory. A
# directory this lock shell made whose holder file is not linked yet
# (BENCH_LOCK_BRIDGE=made: a signal between the mkdir and the ln) loses
# only that temporary file, then goes when it is empty; a holder file
# that is not this hold's is never removed.
bench_lock_old_free() {
	_of_b=${BENCH_LOCK_BRIDGE:-}
	[ -n "$_of_b" ] || return 0
	BENCH_LOCK_BRIDGE=
	_of_h=$(bench_lock_old_holder) || _of_h=
	if [ -n "$BENCH_LOCK_MINE" ] && [ "$(bench_kv "$_of_h" token)" = "$BENCH_LOCK_MINE" ]; then
		rm -f "${BENCH_LOCK_OLD:?}/holder"
	elif [ "$_of_b" != made ] || [ -e "${BENCH_LOCK_OLD:?}/holder" ]; then
		BENCH_LOCK_OLDTMP=
		return 0
	fi
	if [ -n "${BENCH_LOCK_OLDTMP:-}" ]; then rm -f "${BENCH_LOCK_OLDTMP:?}"; fi
	BENCH_LOCK_OLDTMP=
	rmdir "${BENCH_LOCK_OLD:?}" 2> /dev/null || true
}

# bench_lock_token_held <token>: the grant has a holder file for <token>
# (16 hex digits), a regular file and not a link: the hold BENCH_LOCK_TOKEN
# names is here (the grant removes the file when it frees the set).
bench_lock_token_held() {
	case ${1:-} in
	'' | *[!0-9a-f]*) return 1 ;;
	esac
	[ "${#1}" -eq 16 ] || return 1
	[ -f "${BENCH_LOCK_GRANT:?}/h.$1" ] && [ ! -h "${BENCH_LOCK_GRANT:?}/h.$1" ]
}

# bench_lock_record <id> group|hand: records in the lock state (see the
# top) a group or hand record for a command whose supervisor could not
# empty its group (its 126), in the hold's records directory
# <state>/held/<token> (made here, mode 0700). Only under a lock: the one
# this process holds, or the one its BENCH_LOCK_TOKEN names (the state
# directory is resolved here when this process has not done so).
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
	if [ -z "${BENCH_LOCK_GRANT:-}" ]; then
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
	elif bench_lock_caller_holds; then
		# a grant hold, or an older tree's hold: <state>/held/<its t- token>,
		# the directory its release waits on (review round 3, correctness I1)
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
	_lk_t=
	if bench_lock_hold "$_lk_k" && { mkdir -m 700 "${BENCH_LOCK_HOLD:?}" 2> /dev/null || [ -d "${BENCH_LOCK_HOLD:?}" ]; }; then
		_lk_t=$(mktemp "${BENCH_LOCK_HOLD:?}/untold.tmp.XXXXXX" 2> /dev/null) || _lk_t=
	fi
	if [ -n "$_lk_t" ] && printf 'pid=%s\nstart=%s\nwritten=%s\ntoken=%s\n%s' "$1" "$_lk_s" "$_lk_w" "$_lk_k" "$_lk_g" > "$_lk_t" 2> /dev/null &&
		mv -f "$_lk_t" "${BENCH_LOCK_HOLD:?}/untold.$1" 2> /dev/null; then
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
BENCH_LOCK_UNREAD=

# bench_lock_hand_rm <id>: the command that removes the hand record <id>
# by hand (rm -rf for a directory at its name, FIX499), its path in single
# quotes, a ' in it written '\'' (review round 3, security N2), so a copied
# line cannot break; in the release, where a failed command ends nothing,
# the path as it is when the sed fails
bench_lock_hand_rm() {
	_lh_f=${BENCH_LOCK_HOLD:?}/untold.$1 _lh_o=-f
	if [ -d "$_lh_f" ] && [ ! -h "$_lh_f" ]; then _lh_o=-rf; fi
	_lh_p=$(printf '%s' "$_lh_f" | sed "s/'/'\\\\''/g")
	[ -n "$_lh_p" ] || _lh_p=$_lh_f
	printf "rm %s '%s'" "$_lh_o" "$_lh_p"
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

# bench_lock_kv <text> <key>: sets _kv_v to the value of the first "<key>="
# line of <text>, as bench_kv prints it, with no process that could fail
bench_lock_kv() {
	_kv_v="
$1"
	case $_kv_v in
	*"
$2="*)
		_kv_v=${_kv_v#*"
$2="}
		_kv_v=${_kv_v%%"
"*}
		;;
	*) _kv_v= ;;
	esac
}

# bench_lock_untold_live [cmd]: a command recorded in the records directory
# BENCH_LOCK_HOLD (bench_lock_record; with "cmd", the hold's own command,
# its cmd.<pgid> records, bench_lock_command, FIX425) may still run: a group record whose group still has
# a member and no later group has its id, a hand record, or a record of an
# older harness (neither group= nor hand=) whose pid answers kill -0. Sets
# BENCH_LOCK_UNTOLD to those pids, one blank apart, and BENCH_LOCK_HAND to
# the hand records among them. Only regular files are read, never a link:
# what is there of another type is not opened and is live as a hand record is
# (FIX499: fail closed).
# Only what a record says makes it gone (FIX329): one whose read fails (its
# cat was killed, or could not run), or that names no valid id, counts as
# live by the id in its name, in BENCH_LOCK_UNTOLD and BENCH_LOCK_UNREAD (the
# writer renames whole records into place, so none is ever half written);
# and a directory that cannot be listed, or whose listing names a record
# that the shell's pattern does not find, counts as the live record
# "unlisted". The directory is there only once a record was written.
bench_lock_untold_live() {
	BENCH_LOCK_UNTOLD=
	BENCH_LOCK_HAND=
	BENCH_LOCK_UNREAD=
	_lu_x=${1:-untold}
	if [ -z "${BENCH_LOCK_HOLD:-}" ] || [ ! -d "${BENCH_LOCK_HOLD:?}" ]; then return 1; fi
	_lu_l=$(ls "${BENCH_LOCK_HOLD:?}" 2> /dev/null) || _lu_l=$_lu_x.0
	case $_lu_l in *"$_lu_x".[0-9]*) ;; *) return 1 ;; esac
	for _lu_f in "${BENCH_LOCK_HOLD:?}/$_lu_x".[0-9]*; do
		case $_lu_f in
		*'.[0-9]*')
			BENCH_LOCK_UNTOLD=unlisted
			break
			;;
		esac
		if [ -h "$_lu_f" ] || { [ -e "$_lu_f" ] && [ ! -f "$_lu_f" ]; }; then
			_lu_p=${_lu_f##*/untold.}
			_lu_h=hand=$_lu_p
		else
			_lu_h=$(cat "$_lu_f" 2> /dev/null) || _lu_h=
			bench_lock_kv "$_lu_h" pid
			_lu_p=$_kv_v
		fi
		# a leading zero is no id: kill -0 -- -01 is kill(-1, 0) (review
		# round 2, security N1)
		case $_lu_p in
		'' | 0* | 1 | *[!0-9]*)
			_lu_p=${_lu_f##*/"$_lu_x".}
			case $_lu_p in 0* | 1 | *[!0-9]*) continue ;; esac
			BENCH_LOCK_UNTOLD="${BENCH_LOCK_UNTOLD:+$BENCH_LOCK_UNTOLD }$_lu_p"
			BENCH_LOCK_UNREAD="${BENCH_LOCK_UNREAD:+$BENCH_LOCK_UNREAD }$_lu_p"
			continue
			;;
		esac
		# a hand record (TASK221, review round 2): no group to watch, so it
		# is live until it is removed by hand
		bench_lock_kv "$_lu_h" hand
		if [ "$_kv_v" = "$_lu_p" ]; then
			BENCH_LOCK_UNTOLD="${BENCH_LOCK_UNTOLD:+$BENCH_LOCK_UNTOLD }$_lu_p"
			BENCH_LOCK_HAND="${BENCH_LOCK_HAND:+$BENCH_LOCK_HAND }$_lu_p"
			continue
		fi
		# a group record (TASK221): no process takes a group's id while the
		# group has a member, so no ps is asked
		bench_lock_kv "$_lu_h" group
		if [ "$_kv_v" = "$_lu_p" ]; then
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

# bench_lock_left (FIX425): a process group that an earlier hold recorded
# still has a member: a hold whose lock shell was ended by KILL, alone or by
# the watcher of a KILLed grant, so that nothing waited for its records. It
# reads every records directory under <state>/held but this hold's own
# (the lock shell calls it once it has <state>/lock, so no other hold runs a
# command or waits in its release then; when the bridge leaves, a directory
# whose token names a live grant hold must be left out here), the group and
# pid records of bench_lock_record and the cmd.<pgid> records of
# bench_lock_command alike, by bench_lock_untold_live's rules: a group whose
# leader started after its record was written (another boot, or a number
# used again) is no longer the recorded one. So that no record holds every
# later lock run for ever, only a group with a member counts: a record that
# cannot be read counts by the id in its name while a group of that id has
# one; a hand record, which names no group, and a directory that cannot be
# listed do not count. BENCH_LOCK_LEFT is those groups' ids, one blank
# apart. It signals nothing. It removes what such a hold left of a command
# that has ended, which nothing else would: the cmd.* records of a directory
# once none of them is live, then the directory when nothing is left in it
# (one that still holds an untold.* record, and one that never held a cmd.*
# record, stay for a person, as before).
# One group is left out (review round 2, correctness I1): the process group
# of an ancestor of this lock shell (bench_lock_ancestry). A command that
# outlived the KILL of its hold and then calls lock run, itself or through
# a child in a group of its own, would else wait for its own group for the
# whole wait, holding <state>/lock, and get 75. Only that id is left out,
# not its directory, whose other records still count. The key is the
# ancestry, never the BENCH_LOCK_TOKEN the caller inherited: a process
# outside the group can carry that variable.
bench_lock_left() {
	BENCH_LOCK_LEFT=
	for _lf_d in "${BENCH_LOCK_HELD:?}"/*; do
		[ -d "$_lf_d" ] && [ ! -h "$_lf_d" ] || continue
		_lf_k=${_lf_d##*/}
		[ "$_lf_k" != "${BENCH_LOCK_MINE:-}" ] && bench_lock_hold "$_lf_k" || continue
		for _lf_x in untold cmd; do
			# no record of this kind: no process is started to learn so
			set -- "${_lf_d:?}/$_lf_x".[0-9]*
			[ -e "$1" ] || [ -h "$1" ] || continue
			bench_lock_untold_live "$_lf_x" || continue
			for _lf_i in $BENCH_LOCK_UNTOLD; do
				case " $BENCH_LOCK_HAND " in *" $_lf_i "*) continue ;; esac
				case $_lf_i in *[!0-9]*) continue ;; esac
				case " $BENCH_LOCK_LEFT " in *" $_lf_i "*) continue ;; esac
				kill -0 -- "-$_lf_i" 2> /dev/null || continue # bounded-run: allowed: the lock: a group that an earlier hold recorded still has a member; it signals none
				# not the group this lock shell was itself called from
				bench_lock_ancestry
				case " $BENCH_LOCK_ANC " in *" $_lf_i "*) continue ;; esac
				BENCH_LOCK_LEFT="${BENCH_LOCK_LEFT:+$BENCH_LOCK_LEFT }$_lf_i"
			done
		done
		if bench_lock_cmd_gone; then rmdir "${_lf_d:?}" 2> /dev/null || :; fi
	done
	BENCH_LOCK_HOLD=
	[ -n "$BENCH_LOCK_LEFT" ]
}

# bench_lock_ancestry: sets BENCH_LOCK_ANC, once per process and only when
# bench_lock_left has found a live recorded group, to the process group ids
# of this process's parent (the grant, for the lock shell, which is in the
# group of lock run's caller) and of each of its ancestors up to pid 1, one
# blank apart, from one snapshot of the process table. Empty, so nothing is
# left out and the lock shell waits, when ps gives no answer or the chain
# reaches a pid that the snapshot does not hold.
BENCH_LOCK_ANC=
BENCH_LOCK_ANCREAD=
bench_lock_ancestry() {
	[ -z "$BENCH_LOCK_ANCREAD" ] || return 0
	BENCH_LOCK_ANCREAD=1
	BENCH_LOCK_ANC=$(ps -A -o pid= -o ppid= -o pgid= 2> /dev/null | awk -v p="$PPID" '
		{ pp[$1] = $2; pg[$1] = $3 }
		END {
			while (p != 1 && p != 0) {
				if (!(p in pp) || ++n > 4096) exit 1
				out = out " " pg[p]
				p = pp[p]
			}
			print out
		}') || BENCH_LOCK_ANC=
}

# bench_lock_cmd_gone (FIX425): removes the cmd.* entries of the records
# directory BENCH_LOCK_HOLD once none of its cmd.<pgid> records is live
# (bench_lock_untold_live cmd); false when it has no such entry. The names
# are listed before that check and only those are removed, never a second
# listing (review round 1, security I1): a record that bench_lock_command
# renames into place after the check was not among them and stays, and the
# temporary file it was, when that is removed first, makes that rename fail,
# so that command is not started (its 70). An entry that is a directory,
# which no writer makes, is left as it is, and lock status then shows the
# records directory for a person. Only the names its writer makes are
# listed, cmd.<digits...> and cmd.tmp.* (review round 2, security N2): any
# other cmd.* name is left, and shown the same way.
bench_lock_cmd_gone() {
	set -- "${BENCH_LOCK_HOLD:?}"/cmd.[0-9]* "${BENCH_LOCK_HOLD:?}"/cmd.tmp.*
	_cg_n=
	for _cg_f in "$@"; do
		if [ -e "$_cg_f" ] || [ -h "$_cg_f" ]; then
			_cg_n=1
			break
		fi
	done
	[ -n "$_cg_n" ] || return 1
	if bench_lock_untold_live cmd; then return 0; fi
	for _cg_f in "$@"; do
		if [ -d "$_cg_f" ] && [ ! -h "$_cg_f" ]; then continue; fi
		rm -f "$_cg_f"
	done
	return 0
}

# bench_lock_command -- <command...> (FIX425): the internal command "bench.sh
# lock command", as which the lock shell's supervisor starts the hold's
# command. This process leads the command's process group (the supervisor
# makes it so), so its pid is the group's id: it writes the record
# <state>/held/<token>/cmd.<pgid>, <token> the hold's BENCH_LOCK_TOKEN, with
# a group record's lines (see the top), to a temporary file renamed into
# place, and only then becomes the command (exec). The record is there
# before the command can run, whatever is KILLed and when: a KILL of this
# process before the rename leaves no command. With no record written it
# exits 70 and starts nothing; so it does, its record removed, when the
# holder in <state>/lock does not carry BENCH_LOCK_TOKEN (below; a call
# with a token that names no hold starts nothing either, and a lock shell
# that runs under a holder of the caller's that appeared after lock run
# looked, bench_lock_old_take's case that no normal flow reaches, gets
# that 70 for its command). A command that cannot be found exits 127.
bench_lock_command() {
	if [ "$#" -lt 2 ] || [ "$1" != -- ]; then
		bench_die 2 "lock command is the lock shell's own command: use bench.sh lock run"
	fi
	shift
	bench_lock_init
	_lc_t=
	# (never a records directory that is a link: bench_lock_left reads none,
	# so a record behind one would be no record; review round 3, security N1)
	if bench_lock_hold "${BENCH_LOCK_TOKEN:-}" && { mkdir -m 700 "${BENCH_LOCK_HOLD:?}" 2> /dev/null || [ -d "${BENCH_LOCK_HOLD:?}" ]; } &&
		[ ! -h "${BENCH_LOCK_HOLD:?}" ]; then
		_lc_t=$(mktemp "${BENCH_LOCK_HOLD:?}/cmd.tmp.XXXXXX" 2> /dev/null) || _lc_t=
	fi
	if [ -z "$_lc_t" ] || ! printf 'pid=%s\nstart=-\nwritten=%s\ntoken=%s\ngroup=%s\n' "$$" "$(bench_lock_now)" "$BENCH_LOCK_TOKEN" "$$" > "$_lc_t" 2> /dev/null ||
		! mv -f "$_lc_t" "${BENCH_LOCK_HOLD:?}/cmd.$$" 2> /dev/null ||
		[ ! -f "${BENCH_LOCK_HOLD:?}/cmd.$$" ] || [ -h "${BENCH_LOCK_HOLD:?}/cmd.$$" ]; then
		# (the last test: a directory planted under the record's name takes
		# the renamed file inside it, and no record is in place; review
		# round 2, security N3)
		if [ -n "$_lc_t" ]; then rm -f "$_lc_t" "${BENCH_LOCK_HOLD:?}/cmd.$$/${_lc_t##*/}" 2> /dev/null || :; fi
		bench_die 70 "cannot record the command's process group in the lock state: the command is not started"
	fi
	# Only the hold that has <state>/lock starts its command (review round
	# 1, spec I1). The lock shell took <state>/lock, with its token in the
	# holder file, before it started this; when it was ended by KILL since,
	# the next lock shell takes <state>/lock (the holder file is then its
	# own) before it reads the records. So the record above is written
	# before the holder is read here, and that lock shell writes its holder
	# before it reads the records: either it finds this record, and waits
	# for this group, or this finds its holder, and starts nothing.
	_lc_h=$(bench_lock_old_holder) || _lc_h=
	if [ "$(bench_kv "$_lc_h" token)" != "$BENCH_LOCK_TOKEN" ]; then
		rm -f "${BENCH_LOCK_HOLD:?}/cmd.$$"
		rmdir "${BENCH_LOCK_HOLD:?}" 2> /dev/null || :
		bench_die 70 "the hold of this command no longer has the lock (the holder in <state>/lock is not its own): the command is not started"
	fi
	command -v -- "$1" > /dev/null 2>&1 || bench_die 127 "cannot run the command: no $1 that can be run"
	exec "$@"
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


# bench_grant: builds the grant on first use (scripts/lib/grant.sh, beside
# supervise.sh), once per shell: BENCH_GRANT is its path. Exits 2 when it
# cannot. Sourcing grant.sh sources supervise.sh again, which resets its
# SV_* state, so it is called before any bounded run of this shell, and
# bench_sv sources supervise.sh afresh after it.
bench_grant() {
	[ -z "$BENCH_GRANT" ] || return 0
	case $BENCH_SV_DIR in
	/*) [ -r "$BENCH_SV_DIR/grant.sh" ] || bench_die 2 "cannot read the lock's grant, scripts/lib/grant.sh" ;;
	*) bench_die 2 "cannot find the lock's grant, scripts/lib/grant.sh" ;;
	esac
	# shellcheck source=../../lib/grant.sh
	. "$BENCH_SV_DIR/grant.sh"
	GR_SRC_DIR=$BENCH_SV_DIR
	BENCH_SV=
	BENCH_GRANT=$(gr_path) || bench_die 2 "cannot build the lock's grant"
}

# bench_lock_utc <seconds since the epoch>: that time in UTC, as bench_utc
# prints it; the number itself when date cannot read it.
bench_lock_utc() {
	date -u -r "$1" +%Y-%m-%dT%H:%M:%SZ 2> /dev/null || printf '%s\n' "$1"
}

# bench_lock_rows: the grant's --status (within 30 s), one line per live
# holder file, then one per live ticket in grant order, as rows of fields
# a tab apart: "held", token, needs, pid, child, since, label; "waiter",
# seq, needs, pid, -, since, label; then, while cpu units are held, "cpu",
# the count in force, the units held. label= is the rest of the line (it may
# hold any byte but the controls, which the grant shows as ?, and need not
# be valid UTF-8); every other field is its first match before it. Exits
# with the grant's status when that fails.
bench_lock_rows() {
	_lr_st=0
	_lr_o=$("${BENCH_GRANT:?}" --dir "${BENCH_LOCK_GRANT:?}" --status --wait 30) || _lr_st=$?
	[ "$_lr_st" -eq 0 ] || exit "$_lr_st"
	[ -n "$_lr_o" ] || return 0
	printf '%s\n' "$_lr_o" | awk '
		function f(k,  i, n, a) {
			n = split(pre, a, " ")
			for (i = 1; i <= n; i++) if (index(a[i], k "=") == 1) return substr(a[i], length(k) + 2)
			return ""
		}
		{
			if ($0 ~ /^cpu=([0-9]+|[?]) held=[0-9]+$/) {
				split($0, c, /[= ]/)
				printf "cpu\t%s\t%s\n", c[2], c[4]
				next
			}
			i = index($0, " label=")
			if (i == 0) next
			pre = substr($0, 1, i - 1)
			lab = substr($0, i + 7)
			if (index(pre, "held ") == 1)
				printf "held\t%s\t%s\t%s\t%s\t%s\t%s\n", f("token"), f("needs"), f("pid"), f("child"), f("since"), lab
			else if (index(pre, "waiter=") == 1)
				printf "waiter\t%s\t%s\t%s\t-\t%s\t%s\n", f("waiter"), f("needs"), f("pid"), f("since"), lab
		}'
}

# bench_lock_watch <grant pid> <needs> <wait>: the waiting line. Reads the
# grant's events from its standard input (a regular file, already
# unlinked: no write of the grant's can stall on it). At the first
# "waiting" it prints "waiting for the lock (needs <needs>) held by
# <label> (pid <pid>, since <UTC>)[, behind <n> earlier waiters]; at most
# <wait> s" and ends; it ends silently at any other first event, when the
# grant is gone, and <wait> + 30 s after it started. It sends no signal.
# The grant counts as gone once it has exited (bench_pid_running: a
# zombie, or a ps that gives no answer, is gone): the grant exits with no
# event on 64, 70 and 78 and on an early signal, and its parent may reap
# it only once this watcher has closed the output they share (a caller
# that reads to EOF first, as $(...) under dash and Python's
# capture_output do).
bench_lock_watch() {
	trap - EXIT HUP TERM
	_lw_b=
	_lw_end=$(($(date +%s) + $3 + 30))
	while bench_pid_running "$1" && [ "$(date +%s)" -le "$_lw_end" ]; do
		_lw_b=$_lw_b$(cat)
		case $_lw_b in
		*waiting*)
			_lw_r=$(bench_lock_rows 2> /dev/null | awk -F '\t' '
				$1 == "held" && h == "" { h = $7 "\t" $4 "\t" $6 }
				$1 == "waiter" { n++ }
				END { printf "%s\t%d\n", (h == "" ? "-\t-\t-" : h), n }') || _lw_r=
			_lw_w=
			IFS=$(printf '\t') read -r _lw_l _lw_p _lw_s _lw_n << EOW || :
$_lw_r
EOW
			if [ -n "$_lw_r" ] && [ "$_lw_p" != - ]; then
				_lw_w=" held by $_lw_l (pid $_lw_p, since $(bench_lock_utc "$_lw_s"))"
			fi
			case ${_lw_n:-0} in
			'' | *[!0-9]* | 0 | 1) ;;
			2) _lw_w="$_lw_w, behind 1 earlier waiter" ;;
			*) _lw_w="$_lw_w, behind $((_lw_n - 1)) earlier waiters" ;;
			esac
			bench_note "waiting for the lock (needs $2)$_lw_w; at most $3 s"
			return 0
			;;
		*granted* | *passthrough* | *refused* | *timeout* | *freed*) return 0 ;;
		esac
		bench_nap 0.1
	done
}

# bench_lock_covers <needs>: this process runs under a hold of its own
# (bench_lock_caller_holds) that holds every resource in <needs>: an older
# tree's hold, which holds the whole host, or a grant hold the grant,
# asked with that token and --wait 0 to run true, passes through (its
# "passthrough" event, read back from a regular file). Returns 0 then; 69,
# with the grant's line, when the hold lacks one of them; 1 when there is
# no such hold (review round 3, correctness B1: under an older hold,
# need_lock's lock run passed straight through to need_lock again).
bench_lock_covers() {
	bench_lock_caller_holds || return 1
	bench_lock_token_held "${BENCH_LOCK_TOKEN:-}" || return 0
	bench_grant
	_lc_ev=$(mktemp "${TMPDIR:-/tmp}/bench-grant.XXXXXX" 2> /dev/null) || bench_die 2 "cannot make a temporary file"
	_lc_st=0
	_lc_co=--cpu-default _lc_cpu=1
	if [ -n "${BENCH_LOCK_CPU:-}" ]; then _lc_co=--cpu _lc_cpu=$BENCH_LOCK_CPU; fi
	GRANT_TOKEN=$BENCH_LOCK_TOKEN "$BENCH_GRANT" --dir "$BENCH_LOCK_GRANT" --needs "$1" "$_lc_co" "$_lc_cpu" --wait 0 \
		--events 9 -- true 9>> "$_lc_ev" || _lc_st=$?
	_lc_e=$(cat "$_lc_ev" 2> /dev/null) || _lc_e=
	rm -f "${_lc_ev:?}"
	case $_lc_e in
	passthrough*) [ "$_lc_st" -eq 0 ] && return 0 ;;
	refused*) return 69 ;;
	esac
	return 1
}

# bench_lock_run [--quiet] [--needs WORDS] <label> -- <command...>: asks
# the grant for the set (WORDS from timing, display, simulator, cpu and
# exclusive; none asks for cpu; --quiet adds timing, and the quiet marker
# is written once the set is held, before the command starts), then
# becomes the grant (exec), which runs the lock shell (bench_lock_held)
# under it. Exits with the lock shell's status (see the top), 75 when the
# wait ran out, 2 for a usage or setting error.
bench_lock_run() {
	_ru_quiet= _ru_needs=
	while :; do
		case ${1:-} in
		--quiet)
			_ru_quiet=1
			shift
			;;
		--needs)
			[ "$#" -ge 2 ] || bench_die 2 "usage: bench.sh lock run [--quiet] [--needs WORDS] <label> -- <command> [args...]"
			_ru_needs="$_ru_needs $2"
			shift 2
			;;
		*) break ;;
		esac
	done
	if [ "$#" -lt 3 ] || [ "$2" != -- ]; then
		bench_die 2 "usage: bench.sh lock run [--quiet] [--needs WORDS] <label> -- <command> [args...]"
	fi
	_ru_label=$1
	shift 2
	bench_is_label "$_ru_label" || bench_die 2 "a lock label is 1 to 64 of A-Z a-z 0-9 . _ : @ + -"
	case $_ru_needs in
	*[!a-z\ ]*) bench_die 2 "--needs names timing, display, simulator, cpu or exclusive, a blank apart" ;;
	esac
	_ru_set=
	if [ -n "$_ru_quiet" ]; then _ru_set=timing; fi
	for _ru_w in $_ru_needs; do
		case $_ru_w in
		timing | display | simulator | cpu | exclusive) ;;
		*) bench_die 2 "--needs names timing, display, simulator, cpu or exclusive, not $_ru_w" ;;
		esac
		case " $_ru_set " in
		*" $_ru_w "*) ;;
		*) _ru_set="${_ru_set:+$_ru_set }$_ru_w" ;;
		esac
	done
	[ -n "$_ru_set" ] || _ru_set=cpu
	_ru_wait=${BENCH_LOCK_WAIT:-3600}
	bench_is_uint "$_ru_wait" || bench_die 2 "BENCH_LOCK_WAIT is whole seconds"
	# The count of cpu units (FIX323): a BENCH_LOCK_CPU that is set is a
	# count named on purpose, --cpu, which the grant refuses (78) while the
	# holds of cpu units running now, or an older tree's call waiting for
	# cpu units, count another; unset, --cpu-default 1: the count in force,
	# or 1 while no cpu unit is held and no older tree's call waits for one
	# (however many calls of this tree's grant wait), never 78.
	_ru_co=--cpu-default _ru_cpu=1
	if [ -n "${BENCH_LOCK_CPU:-}" ]; then
		_ru_co=--cpu _ru_cpu=$BENCH_LOCK_CPU
		if ! bench_is_uint "$_ru_cpu" || [ "$_ru_cpu" -lt 1 ] || [ "$_ru_cpu" -gt 16 ]; then
			bench_die 2 "BENCH_LOCK_CPU is a whole number of cpu units, 1 to 16"
		fi
	fi
	bench_lock_init
	# A hold of an older tree's, under which this runs: pass straight
	# through, as the older tree does, before the grant is asked, so
	# BENCH_LOCK_TOKEN keeps the outer token for every call nested under
	# this one, of either tree (review round 2: correctness I1, security
	# I1).
	if bench_lock_old_mine; then
		if [ -n "$_ru_quiet" ]; then bench_quiet_mark "$_ru_label" "$$"; fi
		BENCH_QUIET_MINE=
		exec "$@"
	fi
	bench_grant
	# The older tree's lock directory, while the bridge lasts (see the top).
	# One bound: the pre-wait starts the clock (the "asked" time), and the
	# grant gets what is left of BENCH_LOCK_WAIT (review round 2, N1).
	# A pre-wait that did not wait leaves the whole wait (whole seconds: a
	# second that ticks over meanwhile is not taken from it); one that did
	# leaves at least 1 s, since it gave up (75) once the wait had passed.
	_ru_t0=$(date +%s)
	_ru_left=$_ru_wait
	BENCH_LOCK_OLDWAITED=
	bench_lock_old_wait "$_ru_set" "$_ru_wait" "$_ru_t0"
	if [ -n "$BENCH_LOCK_OLDWAITED" ]; then
		_ru_left=$((_ru_wait - ($(date +%s) - _ru_t0)))
		[ "$_ru_left" -ge 1 ] || _ru_left=1
	fi
	# Re-entry goes by the hold's token alone, never a GRANT_TOKEN of the
	# caller's.
	if [ -n "${BENCH_LOCK_TOKEN:-}" ]; then
		GRANT_TOKEN=$BENCH_LOCK_TOKEN
		export GRANT_TOKEN
	else
		unset GRANT_TOKEN
	fi
	_ru_q=
	if [ -n "$_ru_quiet" ]; then _ru_q=--quiet; fi
	# The grant's events: a file in TMPDIR, unlinked once the grant's
	# descriptor (9) and the watcher's (its standard input) are open.
	# A nested call (the hold its token names is here) never waits: the
	# grant passes it through or refuses it at once, so it has no watcher,
	# which would outlive its command by a nap.
	# The grant's grace between its TERM to the lock shell's group and its
	# KILL (FIX314): the lock's own grace plus 5, so the supervisor in that
	# group finishes its stop (TERM, bench_lock_grace, KILL) before the
	# grant's KILL could end it (at most 999999999, the grant's cap).
	# --self-stop: after a stop the lock shell bounds the command's stop
	# itself (the supervisor), and may then keep the lock for a command that
	# could not be stopped (bench_lock_release), so the grant continues it
	# when it is stopped but does not KILL it for passing this grace (a
	# caller that ignored TERM still gets its stop as a KILL: Signals, above).
	_ru_gr=$(bench_lock_grace)
	if [ "$_ru_gr" -ge 999999995 ]; then _ru_gr=999999999; else _ru_gr=$((_ru_gr + 5)); fi
	if bench_lock_token_held "${BENCH_LOCK_TOKEN:-}"; then
		exec "$BENCH_GRANT" --dir "$BENCH_LOCK_GRANT" --needs "$_ru_set" "$_ru_co" "$_ru_cpu" --wait "$_ru_left" --grace "$_ru_gr" --self-stop \
			--label "$_ru_label" -- sh "$BENCH_SELF" lock held $_ru_q "$_ru_label" "$_ru_set" "$_ru_t0" -- "$@"
	fi
	_ru_ev=$(mktemp "${TMPDIR:-/tmp}/bench-grant.XXXXXX" 2> /dev/null) || bench_die 2 "cannot make a temporary file"
	exec 9>> "$_ru_ev" 7< "$_ru_ev"
	rm -f "${_ru_ev:?}"
	bench_lock_watch "$$" "$_ru_set" "$_ru_left" 0<&7 7<&- 9>&- &
	exec 7<&-
	exec "$BENCH_GRANT" --dir "$BENCH_LOCK_GRANT" --needs "$_ru_set" "$_ru_co" "$_ru_cpu" --wait "$_ru_left" --grace "$_ru_gr" --self-stop \
		--label "$_ru_label" --events 9 -- sh "$BENCH_SELF" lock held $_ru_q "$_ru_label" "$_ru_set" "$_ru_t0" -- "$@"
}

# bench_lock_held [--quiet] <label> <needs> <asked> -- <command...>: the
# lock shell, the internal command the grant runs once the set is held
# (GRANT_TOKEN, 16 hex digits, is its token; <asked> is when lock run
# asked, in seconds since the epoch). Under the grant's pass-through
# (GRANT_TOKEN is the caller's BENCH_LOCK_TOKEN) it writes the quiet
# marker with --quiet, when no live one is there, and becomes the command.
# Otherwise it holds the lock: it exports BENCH_LOCK_TOKEN, writes the
# lock.log row "granted", the quiet marker with --quiet, and runs the
# command under the supervisor (bench_bounded_run, no wall time), then the
# release (bench_lock_release). Exits with the command's status, 74 when
# the command stayed stopped (FIX239), 125 when
# the supervisor could not empty its group, 127 when it cannot be run.
bench_lock_held() {
	# The lock shell is in a background group (FIX314), where a terminal set
	# to "stty tostop" stops a writer: with TTOU ignored its notes, and its
	# supervisor's, are written as they were in the caller's group. The
	# command does not get the ignore: the supervisor sets every signal to
	# its default, and the pass-through below gives the caller's back.
	trap '' TTOU
	_lh_quiet=
	if [ "${1:-}" = --quiet ]; then
		_lh_quiet=1
		shift
	fi
	if [ "$#" -lt 5 ] || [ "$4" != -- ]; then
		bench_die 2 "lock held is lock run's own command: use bench.sh lock run"
	fi
	case ${GRANT_TOKEN:-} in
	'' | *[!0-9a-f]*) bench_die 2 "lock held runs only under lock run's grant" ;;
	esac
	[ "${#GRANT_TOKEN}" -eq 16 ] || bench_die 2 "lock held runs only under lock run's grant"
	_lh_label=$1 _lh_set=$2 _lh_asked=$3
	shift 4
	bench_lock_init
	if [ -n "${BENCH_LOCK_TOKEN:-}" ] && [ "$GRANT_TOKEN" = "$BENCH_LOCK_TOKEN" ]; then
		# The command becomes this process, so the marker names this pid and
		# the hold; the lock shell of that hold removes it.
		if [ -n "$_lh_quiet" ]; then bench_quiet_mark "$_lh_label" "$$"; fi
		BENCH_QUIET_MINE=
		trap - TTOU
		exec "$@"
	fi
	BENCH_LOCK_MINE=$GRANT_TOKEN
	BENCH_LOCK_LABEL=$_lh_label
	# The older tree's lock directory, while the bridge lasts (see the
	# top): taken before the hold is counted, waiting at most what is left
	# of BENCH_LOCK_WAIT since lock run asked.
	_lh_wait=${BENCH_LOCK_WAIT:-3600}
	bench_is_uint "$_lh_wait" || bench_die 2 "BENCH_LOCK_WAIT is whole seconds"
	_lh_st=0
	bench_lock_old_take $(($(date +%s) - $(bench_lock_since "$_lh_asked") + _lh_wait)) || _lh_st=$?
	if [ "$_lh_st" -ne 0 ]; then
		bench_note "the lock is still held by $(bench_lock_old_who) in $(bench_lock_old_where) after $_lh_wait s; giving up"
		exit 75
	fi
	# No command starts beside one that an earlier hold left running
	# (FIX425): a hold whose lock shell was ended by KILL freed the grant and
	# left a dead holder in <state>/lock, which the take above has reclaimed,
	# while its command, in a group of its own, may run on. Its records are
	# still there, so this waits, within the same bound, while a group they
	# name has a member, the group that this lock shell was itself called
	# from excepted (bench_lock_left); the EXIT trap frees <state>/lock
	# when it gives up.
	_lh_until=$(($(date +%s) - $(bench_lock_since "$_lh_asked") + _lh_wait))
	if bench_lock_left; then
		bench_note "waiting for the lock (needs $_lh_set) while process group $BENCH_LOCK_LEFT still runs, which an earlier hold recorded and did not see end (lock status shows its stale= line); at most $_lh_wait s"
		while bench_lock_left; do
			if [ "$(date +%s)" -ge "$_lh_until" ]; then
				bench_note "process group $BENCH_LOCK_LEFT, which an earlier hold recorded, still runs after $_lh_wait s; giving up"
				exit 75
			fi
			bench_nap 0.2
		done
	fi
	BENCH_LOCK_T1=$(date +%s)
	BENCH_LOCK_OWNED=1
	BENCH_LOCK_TOKEN=$GRANT_TOKEN
	export BENCH_LOCK_TOKEN
	_lh_w=$(bench_lock_since "$_lh_asked")
	bench_lock_log "granted label=$_lh_label needs=$(printf '%s' "$_lh_set" | tr ' ' ,) waited=$_lh_w token=$BENCH_LOCK_MINE"
	if [ -n "$_lh_quiet" ]; then bench_quiet_mark "$_lh_label" "$$"; fi
	# Under the supervisor (bench_bounded_run, no wall time), in a process
	# group of its own. The lock shell waits for the supervisor with the
	# wait builtin (sv_wait), so a TERM to the lock shell (the grant's, which
	# is how a terminal's Ctrl-C reaches it, FIX314) runs bench.sh's trap at once, which
	# stops the supervisor (bench_stop_group) and waits for it. A 126 is
	# recorded (bench_bounded_untold) and exits 125, and the release keeps
	# the lock while the group has a member.
	_lh_in=-
	if [ -t 0 ]; then _lh_in=/dev/null; fi
	_lh_st=0
	BENCH_BOUNDED_QUIT= BENCH_BOUNDED_UNTIL=
	# a command that stays stopped is ended, and the lock freed with 74
	# (FIX239): never a wait without end
	BENCH_BOUNDED_STOPPED=$BENCH_LOCK_STOPPED
	bench_bounded_run "" "$(bench_lock_grace)" "$_lh_in" - sh "$BENCH_SELF" lock command -- "$@" || _lh_st=$?
	BENCH_BOUNDED_STOPPED=
	# before the EXIT trap, in which an exit (a signal's, a failed fork's)
	# ends this shell with no release; the EXIT trap then finds it done, or
	# does it again when it was cut short
	bench_lock_release
	_ok=1
	exit "$_lh_st"
}

# bench_lock_word <text>: <text> for a line of lock status, each byte that
# is not A-Z a-z 0-9 . _ : @ + - shown as ?, so a holder file's value can
# neither forge a line nor break one; none when it is empty.
bench_lock_word() {
	if [ -z "$1" ]; then
		echo none
		return 0
	fi
	printf '%s' "$1" | LC_ALL=C tr -c 'A-Za-z0-9._:@+-' '?'
	echo
}

# bench_lock_status_bridge: lock status's line for an older tree's holder
# in <state>/lock (bench_lock_old_other has just read it into
# BENCH_LOCK_OLDH): "bridge=held label=<label> pid=<pid> child=<child>
# since=<start> alive=<yes|no|unknown>", each value as the holder file
# gives it (bench_lock_word); alive=no for a directory with no holder file
# yet, or a holder whose pid= and child= are gone. A holder file that is
# not a regular file (a link, a FIFO or another type;
# bench_lock_old_holder) is not read: its fields are none, and the line
# has "alive=unknown holder=not-regular" and never the removal. It holds
# <state>/lock for as long as it is there, and a person looks at it
# (review round 2, security I1: fail closed, so no lock=free either).
# When a pre-3b-1 tree's records keep it (bench_lock_old_records),
# " records=<n> untold=<ids>", <ids> the recorded commands that may still
# run (bench_lock_old_recs_live), a comma apart, or none, as the stale=
# line shows a hold's, with " hand=<ids>" for the hand records among
# them and, after the line, a line "hand=<id> rm -f '<path>'" for each, as
# a lock=held row has (review round 2, correctness N1); and only with
# alive=no and untold=none the removal, " rm -rf '<state>/lock'", for a
# person to run: nothing else frees it (review round 1, security N1 and
# correctness N2: it was shown beside a live recorded group).
bench_lock_status_bridge() {
	_sb_h=$BENCH_LOCK_OLDH
	_sb_a=no
	if [ -n "$(bench_kv "$_sb_h" token)" ] && bench_lock_old_live "$_sb_h"; then _sb_a=yes; fi
	_sb_x=
	if [ -n "$BENCH_LOCK_OLDODD" ]; then
		_sb_a=unknown
		_sb_x=" holder=not-regular"
	fi
	_sb_d=
	if bench_lock_old_records; then
		_sb_u=none
		if bench_lock_old_recs_live; then
			_sb_u=$(printf '%s' "$BENCH_LOCK_OLDLIVE" | tr ' ' ,)
			_sb_d=$BENCH_LOCK_HAND
		fi
		_sb_x="$_sb_x records=$BENCH_LOCK_OLDREC untold=$_sb_u"
		if [ -n "$_sb_d" ]; then _sb_x="$_sb_x hand=$(printf '%s' "$_sb_d" | tr ' ' ,)"; fi
		# the removal only once neither a holder pid nor a recorded command
		# may still run
		if [ "$_sb_a" = no ] && [ "$_sb_u" = none ]; then
			_sb_x="$_sb_x rm -rf '$(printf '%s' "$BENCH_LOCK_OLD" | sed "s/'/'\\\\''/g")'"
		fi
	fi
	printf 'bridge=held label=%s pid=%s child=%s since=%s alive=%s%s\n' \
		"$(bench_lock_word "$(bench_kv "$_sb_h" label)")" "$(bench_lock_word "$(bench_kv "$_sb_h" pid)")" \
		"$(bench_lock_word "$(bench_kv "$_sb_h" child)")" "$(bench_lock_word "$(bench_kv "$_sb_h" start)")" "$_sb_a" "$_sb_x"
	# each hand record's removal, its path under <state>/lock
	for _sb_y in $_sb_d; do printf 'hand=%s %s\n' "$_sb_y" "$(BENCH_LOCK_HOLD=$BENCH_LOCK_OLD && bench_lock_hand_rm "$_sb_y")"; done
}

# bench_lock_status: prints "lock=free", or one line per grant held:
# "lock=held label=<label> pid=<the grant> child=<the lock shell>
# alive=yes since=<UTC> needs=<a,b>", with " untold=<pids>" and
# " hand=<ids>" for the hold's live records and a line "hand=<id> rm -f
# '<path>'" (rm -rf for a directory) for each hand record, and "unread=<id>
# rm -f '<path>'" for each
# record that could not be read ("unread=<id> runs" while a group of that id
# has a member); then a line for each live waiter, in the
# order they get the lock: "waiter=<n> label=<label> pid=<pid>
# since=<UTC> needs=<a,b>"; then, while cpu units are held, "cpu=<the
# count in force> held=<units held>" (FIX323); then, for each records
# directory under
# <state>/held whose token no live grant holds (a hold whose lock shell
# was KILLed, or one of an older harness), "stale=<token> untold=<the
# recorded pids that may still run, or none> rm -rf '<path>'": each lock
# shell waits, before its command, while a group among them has a member,
# the group that it was itself called from excepted
# (bench_lock_left, FIX425; that lock shell shows as lock=held meanwhile,
# with its command not started), and nothing removes an untold.* record,
# so a person removes the directory once its
# commands are gone (the ids include the group of the hold's own command,
# its cmd.<pgid> record, while it runs; a directory that holds only the
# records of such commands that have ended is not shown, and the next lock
# shell removes it, FIX425). The grant's own status when --status fails.
# The bridge (FIX324): first, while <state>/lock holds an older tree's
# holder that every lock run waits for (bench_lock_old_other), a line
# "bridge=held label=<label> pid=<pid> child=<child> since=<start>
# alive=<yes|no|unknown>" (bench_lock_status_bridge), and no lock=free;
# and a grant whose lock shell has not taken <state>/lock (it waits in
# bench_lock_old_take, so its command has not started; or it has just
# freed it on its way out) is "lock=waiting ..." with the fields of
# lock=held, not "lock=held". Last, "bridge-older=<UTC>": the last time a
# lock run or lock shell met an older tree's holder (bench_lock_old_met),
# when one ever did on this state.
bench_lock_status() {
	bench_lock_init
	bench_grant
	_ls_st=0
	_ls_r=$(bench_lock_rows) || _ls_st=$?
	[ "$_ls_st" -eq 0 ] || exit "$_ls_st"
	_ls_t=$(printf '\t')
	_ls_h= _ls_i=0 _ls_live= _ls_cpu=
	# The bridge (FIX324): an older tree's holder in <state>/lock, which
	# every lock run waits for, comes first, and then there is no lock=free.
	if bench_lock_old_other; then
		_ls_h=1
		bench_lock_status_bridge
	fi
	# the token of the holder file there: the grant hold whose lock shell
	# has taken <state>/lock (bench_lock_old_take); any other runs nothing
	# yet
	_ls_bt=$(bench_kv "$BENCH_LOCK_OLDH" token)
	while IFS=$_ls_t read -r _ls_k _ls_a _ls_n _ls_p _ls_c _ls_s _ls_l; do
		case $_ls_k in
		held)
			_ls_h=1
			_ls_live="$_ls_live $_ls_a "
			_ls_w=held
			[ "$_ls_a" = "$_ls_bt" ] || _ls_w=waiting
			# The hold's recorded commands that may still run (FIX184), when
			# any, and the hand records among them: "hand=<ids>" on the lock
			# line, then a line "hand=<id> rm -f '<path>'" for each (review
			# round 3)
			_ls_u= _ls_x= _ls_z=
			if bench_lock_hold "$_ls_a" && bench_lock_untold_live; then
				_ls_u=" untold=$(printf '%s' "$BENCH_LOCK_UNTOLD" | tr ' ' ,)"
				_ls_x=$BENCH_LOCK_HAND
				_ls_z=$BENCH_LOCK_UNREAD
			fi
			if [ -n "$_ls_x" ]; then _ls_u="$_ls_u hand=$(printf '%s' "$_ls_x" | tr ' ' ,)"; fi
			printf 'lock=%s label=%s pid=%s child=%s alive=yes since=%s needs=%s%s\n' \
				"$_ls_w" "$_ls_l" "$_ls_p" "$_ls_c" "$(bench_lock_utc "$_ls_s")" "$_ls_n" "$_ls_u"
			for _ls_y in $_ls_x; do printf 'hand=%s %s\n' "$_ls_y" "$(bench_lock_hand_rm "$_ls_y")"; done
			for _ls_y in $_ls_z; do
				_ls_m=runs
				kill -0 -- "-$_ls_y" 2> /dev/null || _ls_m=$(bench_lock_hand_rm "$_ls_y") # bounded-run: allowed: lock status: the group of a record that could not be read still has a member; it signals none
				printf 'unread=%s %s\n' "$_ls_y" "$_ls_m"
			done
			;;
		waiter)
			[ -n "$_ls_h" ] || echo lock=free
			_ls_h=1
			_ls_i=$((_ls_i + 1))
			printf 'waiter=%s label=%s pid=%s since=%s needs=%s\n' "$_ls_i" "$_ls_l" "$_ls_p" "$(bench_lock_utc "$_ls_s")" "$_ls_n"
			;;
		cpu) _ls_cpu="cpu=$_ls_a held=$_ls_n" ;;
		esac
	done << EOR
$_ls_r
EOR
	[ -n "$_ls_h" ] || echo lock=free
	[ -z "$_ls_cpu" ] || printf '%s\n' "$_ls_cpu"
	for _ls_d in "${BENCH_LOCK_HELD:?}"/*; do
		[ -d "$_ls_d" ] && [ ! -h "$_ls_d" ] || continue
		_ls_y=${_ls_d##*/}
		case $_ls_live in
		*" $_ls_y "*) continue ;;
		esac
		# only a name bench_lock_hold takes (A-Z a-z 0-9 -), never printed
		# raw otherwise: a name with a newline would forge a status line
		bench_lock_hold "$_ls_y" || continue
		# with the hold's own command (its cmd.<pgid> record, FIX425), once
		_ls_u=
		if bench_lock_untold_live; then _ls_u=$BENCH_LOCK_UNTOLD; fi
		if bench_lock_untold_live cmd; then
			for _ls_x in $BENCH_LOCK_UNTOLD; do
				case " $_ls_u " in *" $_ls_x "*) ;; *) _ls_u="${_ls_u:+$_ls_u }$_ls_x" ;; esac
			done
		fi
		# A directory with a cmd.* entry, no untold.* entry and no live
		# record holds only what a KILLed hold left of a command that has
		# ended: it asks nothing of a person, the next lock shell removes
		# it (bench_lock_left), and it is not shown.
		if [ -z "$_ls_u" ]; then
			set -- "$_ls_d"/untold.*
			if [ ! -e "$1" ] && [ ! -h "$1" ]; then
				# (an entry that bench_lock_cmd_gone never removes, a
				# directory or another name, keeps the directory shown)
				_ls_k=
				for _ls_x in "$_ls_d"/*; do
					case ${_ls_x##*/} in
					cmd.[0-9]* | cmd.tmp.*)
						if [ -h "$_ls_x" ] || [ -f "$_ls_x" ]; then
							_ls_k=${_ls_k:-1}
						elif [ -e "$_ls_x" ]; then
							_ls_k=0
						fi
						;;
					'*') ;;
					*) _ls_k=0 ;;
					esac
				done
				[ "$_ls_k" != 1 ] || continue
			fi
		fi
		_ls_u=$(printf '%s' "${_ls_u:-none}" | tr ' ' ,)
		printf "stale=%s untold=%s rm -rf '%s'\n" "$_ls_y" "$_ls_u" "$(printf '%s' "$_ls_d" | sed "s/'/'\\\\''/g")"
	done
	# The bridge's removal trigger (FIX324, record 0017): the last time a
	# lock run or lock shell met an older tree's holder (bench_lock_old_met),
	# the last well-formed date in <state>/bridge.log; no line: never. Read
	# only when it is a regular file and not a link (review round 1,
	# security I1: a read of a FIFO there blocks for ever).
	_ls_o=
	_ls_f=${BENCH_STATE_DIR:?}/bridge.log
	if [ -f "$_ls_f" ] && [ ! -h "$_ls_f" ]; then
		_ls_o=$(awk '$1 ~ /^[0-9][0-9][0-9][0-9]-[0-9][0-9]-[0-9][0-9]T[0-9][0-9]:[0-9][0-9]:[0-9][0-9]Z$/ { d = $1 } END { print d }' "$_ls_f" 2> /dev/null) || _ls_o=
	fi
	if [ -n "$_ls_o" ]; then printf 'bridge-older=%s\n' "$_ls_o"; fi
}
