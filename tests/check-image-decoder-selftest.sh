#!/bin/sh
# Invariant: tests/check-image-decoder.sh fails fast, and leaves no stopped
# process behind, when leaks(1) cannot inspect a process (FIX149).
#
# Runs the whole check with a stub leaks(1) first on PATH, in scratch, each
# case with its own verdict:
# (a) a stub that hangs: the check fails at its probe, within
#     IMGDEC_LEAKS_PROBE_SECONDS, with the line naming the cause (Developer
#     Mode or an unlocked session), not at the leak run's bound;
# (b) a stub that starts its target suspended, stops it (SIGSTOP) and
#     hangs: the check fails at the probe and the probe's target is gone;
# (c) a stub that passes the probe and does (b) to the leak run's target:
#     the check fails at the leak run's bound and that target is gone, while
#     an unrelated process of the same name, started here, still runs;
# (d) a stub that behaves: the check passes;
# (e) IMGDEC_LEAKS_PROBE_SECONDS that is not a whole number, or is 0, is
#     refused;
# (f) the staged case (FIX201): a hanging stub is bounded by the supervisor
#     (scripts/lib/supervise.sh) and leaves nothing behind, checked on the
#     supervisor's events (IMGDEC_SELFTEST_EVENTS): deadline, group-empty and
#     reaped, and no escaped;
# (g) a stub whose two helpers leave the process group: the check fails and names
#     every escaped pid from the events.
# (h) (i) (j) the mutants, each the check with one guard taken out and
#     refused by its own case: a plain bound on the run's own pid in place of
#     the supervisor (the stopped target is left, case (b)), --events dropped
#     (no events), the escaped scan dropped (the pid is not named).
# (k) the self-test itself interrupted (TERM) in its escape case: no escaped
#     helper outlives it.
# (l) a TERM to the check's own pid alone: the check ends, and its
#     supervised run ends with it, well before its own deadline, through
#     the supervisor's parent watch (parent-gone, TASK221 slice 3); nothing
#     outlives the run.
# Each run of the check but (l)'s is the command of a supervisor of this
# self-test's own (run, below), whose events say whether the check left a process in its group.
# The hanging stubs block on a fifo nobody writes, and the supervisor ends
# them; the self-test ends any that is left.
# Off Darwin the check runs no leaks(1); there the hanging stub must leave
# the check passing.
set -eu
export SUPERVISE_LEDGER=/dev/null # what this check starts is no use of the supervisor (TASK232)
cd "$(dirname "$0")/.."
me=check-image-decoder-selftest
check=tests/check-image-decoder.sh
# IMGDEC_SELFTEST_INTERRUPT is case (k)'s inner run, which names its own
# fifo: anything else from the environment is ignored, so no helper opens
# (and truncates) a path the environment chose (FIX205)
if [ -n "${IMGDEC_SELFTEST_INTERRUPT:-}" ] && [ ! -p "$IMGDEC_SELFTEST_INTERRUPT" ]; then
	echo "$me: IMGDEC_SELFTEST_INTERRUPT names no fifo; ignored" >&2
	IMGDEC_SELFTEST_INTERRUPT=
fi

. scripts/lib/supervise.sh
sv=$(sv_path) || { echo "$me: no process supervisor"; exit 1; }
tmp=$(mktemp -d "${TMPDIR:-/tmp}/image-decoder-selftest.XXXXXX")
# ends a process this self-test started, if it still runs the program named
end_own()
{
	_c=$(ps -o comm= -p "$1" 2>/dev/null || :)
	if [ -n "$_c" ] && [ "${_c##*/}" = "$2" ]; then
		kill -KILL "$1" 2>/dev/null || :
	fi
}
cleanup()
{
	# a target a stub stopped (a red run leaves one)
	for _f in "${tmp:?}/stop.pids" "${tmp:?}/late.pids"; do
		[ -f "$_f" ] || continue
		while read -r _p; do
			end_own "$_p" imgdecode_plain
		done < "$_f"
	done
	# a hang stub the check left, an escaped helper (it left the group, so
	# no group signal reaches it, and it blocks on a fifo the rm below takes
	# away), and the helper case (k) saw
	for _f in "${tmp:?}/hang.pids" "${tmp:?}/esc.pids" "${tmp:?}/k.pids"; do
		[ -f "$_f" ] || continue
		while read -r _p; do
			end_own "$_p" sh
		done < "$_f"
	done
	rm -rf "${tmp:?}"
}
_ok=0
trap '_rc=$?; cleanup; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT

fails=0
fail()
{
	echo "$me: $1"
	fails=$((fails + 1))
}

# stub <name> <body>: a leaks(1) stub in its own PATH directory
stub()
{
	mkdir -p "${tmp:?}/$1"
	printf '#!/bin/sh\n%s\n' "$2" > "${tmp:?}/$1/leaks"
	chmod +x "${tmp:?}/$1/leaks"
}

# run <stub> [VAR=value...]: runs the check with that stub first on PATH,
# strict (CHECK_IMAGE_DECODER_REQUIRE=1) unless a VAR says otherwise (FIX289),
# as the command of a supervisor with a deadline of $secs seconds; its output
# in ${tmp}/out, the supervisor's events in ${tmp}/ev, its status in $rc
secs=120
run()
{
	_d=$1
	shift
	rc=0
	"$sv" --timeout "$secs" --name "$me" --events 9 -- \
		env PATH="${tmp:?}/$_d:$PATH" IMGDEC_CHECK_SECONDS=8 IMGDEC_LEAKS_PROBE_SECONDS=2 CHECK_IMAGE_DECODER_REQUIRE=1 "$@" \
		sh "$check" > "${tmp:?}/out" 2>&1 9> "${tmp:?}/ev" || rc=$?
}

# left: the last run's check ended by itself and left a process in its own
# group. The supervisor sends TERM after the leader's exit only when a member
# of the group still runs; with none, group-empty follows the exit.
left()
{
	case $(sed -n '/^exited /,$p' "${tmp:?}/ev" | tr '\n' ' ') in
		'exited '*' term-sent name=TERM '*) return 0 ;;
	esac
	return 1
}

# gone <pidfile> <name>: every PID the stub recorded no longer runs <name>
gone()
{
	[ -s "$1" ] || return 1
	while read -r _p; do
		_c=$(ps -o comm= -p "$_p" 2>/dev/null || :)
		if [ -n "$_c" ] && [ "${_c##*/}" = "$2" ]; then
			return 1
		fi
	done < "$1"
	return 0
}

cause='leaks(1) could not inspect a process within 2 s'

# a stub that hangs on a fifo nobody writes and records its PID in
# ${tmp}/hang.pids, which cleanup reads
mkfifo "${tmp:?}/never"
hangbody="echo \$\$ >> \"${tmp:?}/hang.pids\"
read _x < \"${tmp:?}/never\""
stub hang "$hangbody"
stub good 'while [ "$#" -gt 0 ] && [ "$1" != -- ]; do shift; done
shift
"$@"
echo "Process 1: 0 leaks for 0 total leaked bytes."'

if [ "$(uname -s)" != Darwin ]; then
	run hang
	[ "$rc" -eq 0 ] || { cat "${tmp:?}/out"; fail "off Darwin, the check failed with a hanging leaks(1) on PATH (status $rc)"; }
	[ "$fails" -eq 0 ] || exit 1
	echo "$me: ok (off Darwin: the check passes with a hanging leaks(1) on PATH)"
	_ok=1
	exit 0
fi

# the stop stub: spawns a target suspended, as leaks(1) does, stops it,
# records its PID and hangs. The target is not the program the check named but
# a stand-in that reads its standard input to the end, which never comes, and
# that ignores SIGHUP: when the check ends, the kernel sends SIGHUP and
# SIGCONT to a group that is orphaned with a stopped member (POSIX), and a
# target that they end would hide from the supervisor that it was left.
cat > "${tmp:?}/spawnstop.c" << 'EOF'
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <unistd.h>
extern char **environ;
int
main(int argc, char **argv)
{
	posix_spawnattr_t a;
	pid_t pid;
	FILE *f;

	if (argc < 3 || posix_spawnattr_init(&a) != 0 ||
		posix_spawnattr_setflags(&a, POSIX_SPAWN_START_SUSPENDED) != 0 ||
		posix_spawn(&pid, argv[2], NULL, &a, argv + 2, environ) != 0)
		return 2;
	kill(pid, SIGSTOP);
	if ((f = fopen(argv[1], "a")) == NULL)
		return 2;
	fprintf(f, "%d\n", (int)pid);
	fclose(f);
	for (;;)
		pause();
}
EOF
printf '#include <unistd.h>\nint main(void){char c;while(read(0,&c,1)>0){}return 0;}\n' > "${tmp:?}/decoy.c"
mkdir -p "${tmp:?}/decoy"
cc=${CC:-cc}
if ! $cc -o "${tmp:?}/spawnstop" "${tmp:?}/spawnstop.c" ||
	! $cc -o "${tmp:?}/decoy/imgdecode_plain" "${tmp:?}/decoy.c"; then
	echo "$me: the stub helpers do not build"
	exit 1
fi

# stopper <name>: the body that starts and stops the target, its PID in ${tmp}/<name>.pids
stopper()
{
	echo "trap '' HUP
exec \"${tmp:?}/spawnstop\" \"${tmp:?}/$1.pids\" \"${tmp:?}/decoy/imgdecode_plain\" 0<> \"${tmp:?}/never\""
}
stub stop "$(stopper stop)"
stub late "while [ \"\$#\" -gt 0 ] && [ \"\$1\" != -- ]; do shift; done
shift
case \${1##*/} in
leakprobe) \"\$@\"; exit 0 ;;
esac
$(stopper late)"

# the escape stub: its helper leaves the process group (setsid), records its
# pid in ${tmp}/esc.pids and blocks on the fifo nobody writes. With
# IMGDEC_SELFTEST_INTERRUPT (case (k)) the helper first opens that fifo for
# writing, writes its pid there and keeps it open across its exec, so the
# reader at the other end sees end of file once the helper has ended.
cat > "${tmp:?}/escape.pl" << 'EOF'
use POSIX qw(setsid);
use Fcntl qw(F_SETFD);
# it leaves the group, so no supervisor ends it: if the self-test is KILLed it
# ends by itself, well after the 30 s of case (k)'s reader
$SIG{ALRM} = 'DEFAULT';
alarm 120;
if (defined $ARGV[2] && length $ARGV[2]) {
	-p $ARGV[2] or exit 2;
	open(H, ">", $ARGV[2]) or exit 2;
	fcntl(H, F_SETFD, 0) or exit 2;
	syswrite(H, "$$\n");
}
setsid();
open(F, ">>", $ARGV[0]) or exit 2;
print F "$$\n";
close(F);
exec "sh", "-c", 'read x < "$1"', "sh", $ARGV[1];
EOF
stub escape "echo \$\$ >> \"${tmp:?}/hang.pids\"
perl \"${tmp:?}/escape.pl\" \"${tmp:?}/esc.pids\" \"${tmp:?}/never\" \"${IMGDEC_SELFTEST_INTERRUPT:-}\" &
perl \"${tmp:?}/escape.pl\" \"${tmp:?}/esc.pids\" \"${tmp:?}/never\" \"${IMGDEC_SELFTEST_INTERRUPT:-}\" &
read _x < \"${tmp:?}/never\""

# the inner run of case (k): case (g) alone, then the self-test is
# interrupted (TERM) while the escaped helper still runs
if [ -n "${IMGDEC_SELFTEST_INTERRUPT:-}" ]; then
	: > "${tmp:?}/ev.g"
	run escape IMGDEC_SELFTEST_EVENTS="${tmp:?}/ev.g"
	kill -TERM $$
fi

# (a)
run hang
if [ "$rc" -eq 0 ] || ! grep -qF "$cause" "${tmp:?}/out" ||
	! grep -qF 'Developer Mode (DevToolsSecurity -enable)' "${tmp:?}/out" ||
	grep -qF 'outlived its 8 s bound' "${tmp:?}/out"; then
	cat "${tmp:?}/out"
	fail "(a) a hanging leaks(1): the check did not fail at its probe with the cause (status $rc)"
fi

# (b)
run stop
if [ "$rc" -eq 0 ] || ! grep -qF "$cause" "${tmp:?}/out"; then
	cat "${tmp:?}/out"
	fail "(b) a leaks(1) that stops its target: the check did not fail at its probe (status $rc)"
fi
gone "${tmp:?}/stop.pids" imgdecode_plain || fail "(b) the probe's stopped target is still there (or was never started)"
! left || fail "(b) the check left a process in its own group"

# (m) FIX289: a hanging leaks(1) without CHECK_IMAGE_DECODER_REQUIRE=1 is a skip
# with one line, and a pass
run hang CHECK_IMAGE_DECODER_REQUIRE=0
if [ "$rc" -ne 0 ] || ! grep -qF 'check-image-decoder: leaks skipped: leaks(1) cannot inspect a process here' "${tmp:?}/out" ||
	! grep -qx 'check-image-decoder: ok' "${tmp:?}/out"; then
	cat "${tmp:?}/out"
	fail "(m) a hanging leaks(1) without CHECK_IMAGE_DECODER_REQUIRE=1: the check did not skip with one line and pass (status $rc)"
fi

# (c)
# the unrelated process: a supervisor of its own runs it until its standard
# input ends, so its exit is 0 only when nothing ended it before
mkfifo "${tmp:?}/c.in" "${tmp:?}/c.ev"
"$sv" --name "$me" --events 9 -- "${tmp:?}/decoy/imgdecode_plain" < "${tmp:?}/c.in" 9> "${tmp:?}/c.ev" &
exec 4> "${tmp:?}/c.in" 5< "${tmp:?}/c.ev"
read -r _w <&5 || :
run late 4>&- 5<&-
if [ "$rc" -eq 0 ] || ! grep -qF 'leaks(1) outlived its 8 s bound' "${tmp:?}/out"; then
	cat "${tmp:?}/out"
	fail "(c) a leaks(1) that stops the leak run's target: the check did not fail at the leak run's bound (status $rc)"
fi
gone "${tmp:?}/late.pids" imgdecode_plain || fail "(c) the leak run's stopped target is still there (or was never started)"
! left || fail "(c) the check left a process in its own group"
exec 4>&-
_ev=$(tr '\n' ' ' <&5)
exec 5<&-
[ "$_ev" = 'exited status=0 group-empty reaped status=0 ' ] ||
	fail "(c) an unrelated imgdecode_plain did not run to its own end: $_w $_ev"

# (d)
run good
if [ "$rc" -ne 0 ] || ! grep -qx 'check-image-decoder: ok' "${tmp:?}/out"; then
	cat "${tmp:?}/out"
	fail "(d) a leaks(1) that behaves: the check failed (status $rc)"
fi

# (e)
for v in abc 0; do
	run good IMGDEC_LEAKS_PROBE_SECONDS="$v"
	if [ "$rc" -eq 0 ] || ! grep -q '^check-image-decoder: IMGDEC_LEAKS_PROBE_SECONDS ' "${tmp:?}/out"; then
		cat "${tmp:?}/out"
		fail "(e) IMGDEC_LEAKS_PROBE_SECONDS='$v' was not refused (status $rc)"
	fi
done

# (f) the staged case: a hanging stub, bounded and left nothing behind
: > "${tmp:?}/ev.f"
run hang IMGDEC_SELFTEST_EVENTS="${tmp:?}/ev.f"
if [ "$rc" -eq 0 ] || ! grep -qF "$cause" "${tmp:?}/out"; then
	cat "${tmp:?}/out"
	fail "(f) a hanging leaks(1): the check did not fail at its probe with the cause (status $rc)"
fi
for _e in '^deadline$' '^group-empty$' '^reaped status='; do
	grep -q "$_e" "${tmp:?}/ev.f" || fail "(f) the supervisor's events lack $_e"
done
if grep -q '^escaped ' "${tmp:?}/ev.f"; then
	fail "(f) the supervisor's events name an escaped process"
fi
gone "${tmp:?}/hang.pids" sh || fail "(f) the hanging stub is still there (or was never started)"

# (g) a stub whose helper leaves the process group: the check names it. The
# supervisor reports an escape when it ends the group, at the deadline, so
# this case ends at the probe's 2 s bound (the status is 124 there; the pid
# must be named whatever the status).
: > "${tmp:?}/ev.g"
run escape IMGDEC_SELFTEST_EVENTS="${tmp:?}/ev.g"
_esc=$(sed -n 's/^escaped pid=//p' "${tmp:?}/ev.g" | tr '\n' ' ' | sed 's/ $//')
if [ "$(grep -c '^escaped pid=' "${tmp:?}/ev.g")" -lt 2 ]; then
	cat "${tmp:?}/out" "${tmp:?}/ev.g"
	fail "(g) the supervisor did not report both escaped helpers: the case proves nothing (status $rc)"
elif [ "$rc" -eq 0 ] || ! grep -qF "escaped pid $_esc" "${tmp:?}/out"; then
	cat "${tmp:?}/out" "${tmp:?}/ev.g"
	fail "(g) two helpers that left the group: the check did not fail naming every escaped pid (status $rc)"
fi
end_esc()
{
	if [ -f "${tmp:?}/esc.pids" ]; then
		while read -r _p; do
			end_own "$_p" sh
		done < "${tmp:?}/esc.pids"
		rm -f "${tmp:?}/esc.pids"
	fi
}
end_esc

# (h) (i) (j) the mutants: the check with one guard taken out, each refused
# by its own case. A mutant is a copy of the check in a tree that links
# the real src, scripts, tests/image and tests/lib.
# mutant <name> <sed script>: ${tmp}/<name>/tests/check-image-decoder.sh
mutant()
{
	mkdir -p "${tmp:?}/$1/tests"
	ln -s "$PWD/src" "${tmp:?}/$1/src"
	ln -s "$PWD/scripts" "${tmp:?}/$1/scripts"
	ln -s "$PWD/tests/image" "${tmp:?}/$1/tests/image"
	ln -s "$PWD/tests/lib" "${tmp:?}/$1/tests/lib"
	sed "$2" "$check" > "${tmp:?}/$1/tests/check-image-decoder.sh"
	if cmp -s "$check" "${tmp:?}/$1/tests/check-image-decoder.sh"; then
		fail "($3) the mutation did not change the check"
		return 1
	fi
}
real=$check

# (h) a plain bound on the run's own pid in place of the supervisor: the
# target that leaks(1) started and stopped is left, which case (b) refuses
if mutant plainkill 's|^[[:space:]]*"\$sv" --timeout .*$|perl -e "alarm shift; exec @ARGV" "$limit" "$@" \|\| rc=$?|' h; then
	check=${tmp:?}/plainkill/tests/check-image-decoder.sh
	rm -f "${tmp:?}/stop.pids"
	run stop
	check=$real
	# the positive control: a mutant that never reached its probe leaves no
	# stop.pids
	if [ ! -s "${tmp:?}/stop.pids" ]; then
		cat "${tmp:?}/out"
		fail "(h) the mutant never started its target: the case proves nothing (status $rc)"
	elif ! left; then
		fail "(h) a plain bound in place of the supervisor was not refused: no stopped target was left: $(tr '\n' ' ' < "${tmp:?}/ev")"
	fi
	gone "${tmp:?}/stop.pids" imgdecode_plain || fail "(h) the mutant's stopped target outlived the end of its group"
fi

# (i) --events dropped: the escaped helper is not named, which case (g) refuses
if mutant noevents 's| --events 9||' i; then
	check=${tmp:?}/noevents/tests/check-image-decoder.sh
	: > "${tmp:?}/ev.i"
	run escape IMGDEC_SELFTEST_EVENTS="${tmp:?}/ev.i"
	check=$real
	# the positive control: the escape stub ran and its helper started (end_esc
	# removed (g)'s esc.pids), so the empty events are the mutant's, not a
	# mutant that never reached its probe
	if [ ! -s "${tmp:?}/esc.pids" ]; then
		cat "${tmp:?}/out"
		fail "(i) the mutant never started the escape stub: the case proves nothing (status $rc)"
	elif [ -s "${tmp:?}/ev.i" ] || grep -qF 'escaped pid ' "${tmp:?}/out"; then
		fail "(i) --events dropped was not refused: the supervisor's events or the escaped pid still show"
	fi
	end_esc
fi

# (j) the escaped scan dropped: the events are there, the pid is not named
if mutant noscan "s|grep -q '^escaped pid='|grep -q '^escaped-not-scanned='|" j; then
	check=${tmp:?}/noscan/tests/check-image-decoder.sh
	: > "${tmp:?}/ev.j"
	run escape IMGDEC_SELFTEST_EVENTS="${tmp:?}/ev.j"
	check=$real
	if ! grep -q '^escaped pid=' "${tmp:?}/ev.j"; then
		fail "(j) the escape was not reported by the supervisor: the case proves nothing"
	elif grep -qF 'escaped pid ' "${tmp:?}/out"; then
		fail "(j) the escaped scan dropped was not refused: the pid is still named"
	fi
	end_esc
fi

# (k) the self-test interrupted in its own escape case: a TERM to the
# self-test after case (g)'s run, while the escaped helper still runs, leaves
# no helper behind. The helper holds the fifo ${tmp}/hold open; the read ends
# only once every holder has ended, under an alarm. The reading end is opened
# first, through a descriptor that is open both ways, so that neither open
# waits for the other.
mkfifo "${tmp:?}/hold"
exec 8<> "${tmp:?}/hold"
exec 6< "${tmp:?}/hold" 8>&-
krc=0
"$sv" --timeout "$secs" --name "$me" -- env IMGDEC_SELFTEST_INTERRUPT="${tmp:?}/hold" \
	sh tests/check-image-decoder-selftest.sh > "${tmp:?}/k.out" 2>&1 6<&- || krc=$?
rdrc=0
perl -e '$| = 1; alarm shift; print while <STDIN>; exit 0' 30 <&6 > "${tmp:?}/k.pids" 2>/dev/null || rdrc=$?
exec 6<&-
if [ "$krc" -ne 143 ]; then
	cat "${tmp:?}/k.out"
	fail "(k) the interrupted self-test did not end by its TERM (status $krc)"
elif [ ! -s "${tmp:?}/k.pids" ]; then
	fail "(k) the escaped helper never opened the hold: the case proves nothing"
elif [ "$rdrc" -ne 0 ]; then
	fail "(k) an escaped helper outlived the interrupted self-test: pid $(tr '\n' ' ' < "${tmp:?}/k.pids")"
fi

# (l) FIX201, docs/runbook/FIX201.md: a TERM to the check's own pid, not its
# group, ends the check at once. The check has no trap; its supervisor
# watches its parent (TASK221 slice 3), sees the check go (parent-gone) and
# stops the run's group as on a TERM, so the run ends with the check, well
# before its deadline, and nothing outlives it. The check runs with the
# write end of the fifo ${tmp}/hold.l on fd 7, which the supervisor and the
# stub inherit. The stub writes "start" there, and "term" when the
# group stop reaches it; the self-test reads until end of file, which comes
# once every holder has ended, under an alarm. The check's scratch directory
# is under ${tmp}/l.tmp, and the stub links the supervisor's events file
# there to ${tmp}/l.events before it says start, since the check's EXIT trap
# removes that directory when the TERM ends it: the events must show
# parent-gone and no deadline. No supervisor of this self-test's own runs the
# check here: it would stop the check's supervisor, a member of the check's
# group, as soon as the check ends, and hide the parent watch.
mkdir -p "${tmp:?}/termwait" "${tmp:?}/l.tmp"
cat > "${tmp:?}/termwait/leaks" << EOF
#!/bin/sh
echo \$\$ >> "${tmp:?}/hang.pids"
trap 'echo term >&7; exit 0' TERM
read _x < "${tmp:?}/never" &
echo \$! >> "${tmp:?}/hang.pids"
ln "${tmp:?}"/l.tmp/image-decoder.*/events "${tmp:?}/l.events" 2>/dev/null || :
echo start >&7
wait \$!
EOF
chmod +x "${tmp:?}/termwait/leaks"
mkfifo "${tmp:?}/hold.l"
{
	_rc=0
	env TMPDIR="${tmp:?}/l.tmp" PATH="${tmp:?}/termwait:$PATH" IMGDEC_CHECK_SECONDS=8 IMGDEC_LEAKS_PROBE_SECONDS=4 \
		sh -c 'echo "$$" >&7; exec perl -e "alarm shift; exec @ARGV" "$@"' sh "$secs" sh "$check" > "${tmp:?}/out" 2>&1 || _rc=$?
	echo "ended $_rc" >&7
} 7> "${tmp:?}/hold.l" 2>/dev/null &
exec 8< "${tmp:?}/hold.l"
_p=
_w=
read -r _p <&8 || :
read -r _w <&8 || :
if [ "$_w" = start ]; then
	kill -TERM "$_p"
fi
rdrc=0
perl -e '$| = 1; alarm shift; print while <STDIN>; exit 0' 30 <&8 > "${tmp:?}/l.rest" 2>/dev/null || rdrc=$?
exec 8<&-
lrc=$(sed -n 's/^ended //p' "${tmp:?}/l.rest")
if [ "$_w" != start ]; then
	cat "${tmp:?}/out"
	fail "(l) the stub never started: the case proves nothing (status $lrc)"
elif [ "$lrc" != 143 ]; then
	cat "${tmp:?}/out"
	fail "(l) a TERM to the check's pid did not end the check by that TERM (status $lrc)"
elif [ "$rdrc" -ne 0 ]; then
	fail "(l) after a TERM to the check's pid, its run outlived the read's 30 s alarm"
elif ! grep -qx term "${tmp:?}/l.rest"; then
	fail "(l) after a TERM to the check's pid, the run ended without the supervisor's stop reaching it"
elif [ ! -s "${tmp:?}/l.events" ]; then
	fail "(l) the stub could not link the supervisor's events: the case proves nothing"
elif ! grep -q '^parent-gone pid=' "${tmp:?}/l.events" || grep -q '^deadline$' "${tmp:?}/l.events"; then
	fail "(l) the run was not stopped by the supervisor's parent watch: the documented behaviour changed (update docs/runbook/FIX201.md): $(tr '\n' ' ' < "${tmp:?}/l.events")"
fi

if [ "$fails" -ne 0 ]; then
	echo "$me: $fails case(s) failed"
	exit 1
fi
echo "$me: ok (13 cases: a hang, a hang that passes without REQUIRE, a stopped probe target, a stopped leak-run target, a good leaks(1), a bad probe bound, the staged hang on events, an escaped helper, three mutants of the check, the self-test interrupted in its escape case, a TERM to the check's pid ending its run through the supervisor's parent watch)"
_ok=1
