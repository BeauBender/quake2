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
#     refused by its own case: a plain kill in place of the supervisor (the
#     stopped target survives), --events dropped (no events), the escaped
#     scan dropped (the pid is not named). (h) is inconclusive, not failed,
#     where the kernel's SIGHUP for an orphaned group ended its target (the
#     group's anchor saw that HUP); IMGDEC_SELFTEST_STRICT=1 fails it (the
#     check's own CHECK_IMAGE_DECODER_REQUIRE is not read for (h): CI sets it
#     for the whole group).
# (k) the self-test itself interrupted (TERM) in its escape case: no escaped
#     helper outlives it.
# (l) a TERM to the check's own pid alone: the check ends, and its
#     supervised run ends with it, well before its own deadline, through
#     the supervisor's parent watch (parent-gone, TASK221 slice 3); nothing
#     outlives the run.
# (n) to (q) the anchor run_apart puts at the head of (h)'s group, on a
#     stand-in check (FIX205), each refusing a mutant of this self-test:
#     (n) an unrelated process-group leader outlives end_apart and the
#     cleanup's group step (end_apart signalling the group by number);
#     (o) the anchor's parent SIGKILLed while its target is stopped leaves
#     nothing behind (the HUP's KILL dropped); (p) a byte sent while the
#     check still runs ends the group at once, before the backstop (the old
#     waitpid-then-read order; the byte's KILL dropped); (q) with no byte
#     and no HUP the backstop ends the group (the backstop's KILL dropped).
# The hanging stubs block on a fifo nobody writes, and the supervisor ends
# them; the self-test ends any that is left.
# Off Darwin the check runs no leaks(1); there the hanging stub must leave
# the check passing.
set -eu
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

tmp=$(mktemp -d "${TMPDIR:-/tmp}/image-decoder-selftest.XXXXXX")
# ends a process this self-test started, if it still runs the program named
end_own()
{
	_c=$(ps -o comm= -p "$1" 2>/dev/null || :)
	if [ -n "$_c" ] && [ "${_c##*/}" = "$2" ]; then
		kill -KILL "$1" 2>/dev/null || :
	fi
}
# end_group [fifo]: writes one byte to the fifo an anchor reads
# (${tmp}/apart.end, run_apart's, unless named), and the anchor ends its own
# group on it (FIX205). This self-test never signals that group by number:
# the shell reaps an exited anchor at once, so its pid could be reused. The
# open does not block and creates nothing: with the anchor gone there is no
# reader and nothing to do.
end_group()
{
	perl -MFcntl -e 'sysopen(F, shift, O_WRONLY | O_NONBLOCK) or exit 0; syswrite(F, "x"); exit 0' "${1:-${tmp:?}/apart.end}" 2>/dev/null || :
}
# end_groups: end_group for every anchor's fifo this self-test made
end_groups()
{
	for _f in "${tmp:?}"/*.end; do
		if [ -p "$_f" ]; then
			end_group "$_f"
		fi
	done
}
cleanup()
{
	if [ -f "${tmp:?}/pids" ]; then
		while read -r _p _n; do
			end_own "$_p" "$_n"
		done < "${tmp:?}/pids"
	fi
	# the groups the anchors made, if the self-test ends before their end
	end_groups
	# a target a stub stopped, whichever program it was (a red run leaves one)
	for _f in "${tmp:?}/stop.pids" "${tmp:?}/late.pids"; do
		[ -f "$_f" ] || continue
		while read -r _p; do
			end_own "$_p" leakprobe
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
# under an alarm of $secs seconds (120 unless set); its output in
# ${tmp}/out, its status in $rc
secs=120
run()
{
	_d=$1
	shift
	rc=0
	env PATH="${tmp:?}/$_d:$PATH" IMGDEC_CHECK_SECONDS=8 IMGDEC_LEAKS_PROBE_SECONDS=2 CHECK_IMAGE_DECODER_REQUIRE=1 "$@" \
		perl -e 'alarm shift; exec @ARGV' "$secs" sh "$check" > "${tmp:?}/out" 2>&1 || rc=$?
}

# the anchor of run_apart (and of cases (n) to (q)):
# perl anchor.pl <secs> <ctl> <hup> <end> <backstop> <command...>
cat > "${tmp:?}/anchor.pl" << 'EOF'
use Fcntl;
use POSIX qw(WNOHANG);
setpgrp(0, 0) or exit 125;
my ($secs, $ctl, $hup, $end, $back) = splice(@ARGV, 0, 5);
$SIG{ALRM} = sub {
	if (open(my $b, ">", $back)) {
		print $b "the backstop ended the group at " . time . "\n";
		close $b;
	}
	kill KILL => -$$;	# the backstop's KILL
	exit 137;
};
# before the fork: a HUP between the fork and the wait still ends the
# group, and the check's exec resets the handler in the child
$SIG{HUP} = sub {
	if (open(my $h, ">", $hup)) {
		print $h "the anchor got SIGHUP at " . time . "\n";
		close $h;
	}
	kill KILL => -$$;	# the HUP's KILL
	exit 129;
};
alarm 2 * $secs;
sysopen(my $e, $end, O_RDWR) or exit 125;
my $c = fork;
defined $c or exit 125;
if ($c == 0) { exec @ARGV; exit 127; }
# watch the fifo while the check runs, not only after it: a byte from
# end_group ends the group at once, whether or not the check has ended
my $done = 0;
for (;;) {
	if (!$done && waitpid($c, WNOHANG) == $c) {
		$done = 1;
		my $st = ($? & 127) ? 128 + ($? & 127) : $? >> 8;
		open(my $w, ">", $ctl) or exit 125;
		print $w "$st\n";
		close $w;
	}
	my $rin = '';
	vec($rin, fileno($e), 1) = 1;
	select(my $rout = $rin, undef, undef, $done ? undef : 0.2) > 0 or next;
	sysread($e, my $x, 1) or next;
	kill KILL => -$$;	# the byte's KILL
	exit 0;
}
EOF
# run_apart <stub> [VAR=value...]: run, for a run that leaves a target
# stopped (case (h)), with the check in a process group of its own. A
# process group that holds a stopped member gets SIGHUP and SIGCONT from the
# kernel when it becomes orphaned (POSIX): in this self-test's own group that
# HUP would end the self-test, and in an orphaned group of the run's the CONT
# would let the target run on. So the group's leader, an anchor whose parent
# is this self-test, outlives the check until end_apart ends the whole group
# at once: the group is never orphaned while it holds a stopped member. Its
# status in $rc, the group (the anchor's pid) in $apart. Nothing in this
# self-test sends SIGHUP, so a HUP the anchor gets is the kernel's, for its
# group orphaned, or one from outside: the anchor records it in
# ${tmp}/apart.hup, KILLs its group and exits. The anchor ends its own group
# (a KILL to -$$) on a byte from end_group, which it watches for while the
# check still runs as well as after, and its backstop alarm does the same
# once it has recorded ${tmp}/apart.backstop, so a self-test that was
# SIGKILLed leaves nothing stopped (FIX205; cases (n) to (q)).
run_apart()
{
	_d=$1
	shift
	rm -f "${tmp:?}/apart.ctl" "${tmp:?}/apart.hup" "${tmp:?}/apart.end" "${tmp:?}/apart.backstop"
	mkfifo "${tmp:?}/apart.ctl" "${tmp:?}/apart.end"
	env PATH="${tmp:?}/$_d:$PATH" IMGDEC_CHECK_SECONDS=8 IMGDEC_LEAKS_PROBE_SECONDS=2 CHECK_IMAGE_DECODER_REQUIRE=1 "$@" \
		perl "${tmp:?}/anchor.pl" "$secs" "${tmp:?}/apart.ctl" "${tmp:?}/apart.hup" "${tmp:?}/apart.end" "${tmp:?}/apart.backstop" \
		perl -e 'alarm shift; exec @ARGV' "$secs" sh "$check" > "${tmp:?}/out" 2>&1 &
	apart=$!
	rc=$(perl -e 'alarm shift; open(F, "<", shift) or exit 2; print scalar <F>' "$((secs + 10))" "${tmp:?}/apart.ctl") || rc=
	[ -n "$rc" ] || rc=125
}

# end_apart: has the anchor end the group run_apart made, every process in
# it at once (the anchor, and any target the run left stopped), and reaps
# the anchor; its status in $apart_st (137 when the anchor's KILL ended it)
end_apart()
{
	end_group
	apart_st=0
	{ wait "$apart"; } 2>/dev/null || apart_st=$?
}

# gone <pidfile> <name>: every PID the stub recorded no longer runs <name>
gone()
{
	[ -s "$1" ] || return 1
	while read -r _p; do
		printf '%s %s\n' "$_p" "$2" >> "${tmp:?}/pids"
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

# the stop stub: spawns its target suspended, as leaks(1) does, stops it,
# records its PID and hangs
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
printf '#include <unistd.h>\nint main(void){pause();return 0;}\n' > "${tmp:?}/decoy.c"
mkdir -p "${tmp:?}/decoy"
cc=${CC:-cc}
if ! $cc -o "${tmp:?}/spawnstop" "${tmp:?}/spawnstop.c" ||
	! $cc -o "${tmp:?}/decoy/imgdecode_plain" "${tmp:?}/decoy.c"; then
	echo "$me: the stub helpers do not build"
	exit 1
fi
cp "${tmp:?}/decoy/imgdecode_plain" "${tmp:?}/decoy/other"

stub stop "while [ \"\$#\" -gt 0 ] && [ \"\$1\" != -- ]; do shift; done
shift
exec \"${tmp:?}/spawnstop\" \"${tmp:?}/stop.pids\" \"\$@\""
stub late "while [ \"\$#\" -gt 0 ] && [ \"\$1\" != -- ]; do shift; done
shift
case \${1##*/} in
leakprobe) \"\$@\"; exit 0 ;;
esac
exec \"${tmp:?}/spawnstop\" \"${tmp:?}/late.pids\" \"\$@\""

# the escape stub: its helper leaves the process group (setsid), records its
# pid in ${tmp}/esc.pids and blocks on the fifo nobody writes. With
# IMGDEC_SELFTEST_INTERRUPT (case (k)) the helper first opens that fifo for
# writing, writes its pid there and keeps it open across its exec, so the
# reader at the other end sees end of file once the helper has ended.
cat > "${tmp:?}/escape.pl" << 'EOF'
use POSIX qw(setsid);
use Fcntl qw(F_SETFD);
if (defined $ARGV[2] && length $ARGV[2]) {
	-p $ARGV[2] or exit 2;
	open(H, ">", $ARGV[2]) or exit 2;
	fcntl(H, F_SETFD, 0) or exit 2;
	syswrite(H, "$$\n");
}
$SIG{ALRM} = 'DEFAULT';
alarm 120;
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
gone "${tmp:?}/stop.pids" leakprobe || fail "(b) the probe's stopped target is still there (or was never started)"

# (m) FIX289: a hanging leaks(1) without CHECK_IMAGE_DECODER_REQUIRE=1 is a skip
# with one line, and a pass
run hang CHECK_IMAGE_DECODER_REQUIRE=0
if [ "$rc" -ne 0 ] || ! grep -qF 'check-image-decoder: leaks skipped: leaks(1) cannot inspect a process here' "${tmp:?}/out" ||
	! grep -qx 'check-image-decoder: ok' "${tmp:?}/out"; then
	cat "${tmp:?}/out"
	fail "(m) a hanging leaks(1) without CHECK_IMAGE_DECODER_REQUIRE=1: the check did not skip with one line and pass (status $rc)"
fi

# (c)
"${tmp:?}/decoy/imgdecode_plain" &
decoy=$!
printf '%s imgdecode_plain\n' "$decoy" >> "${tmp:?}/pids"
run late
if [ "$rc" -eq 0 ] || ! grep -qF 'leaks(1) outlived its 8 s bound' "${tmp:?}/out"; then
	cat "${tmp:?}/out"
	fail "(c) a leaks(1) that stops the leak run's target: the check did not fail at the leak run's bound (status $rc)"
fi
gone "${tmp:?}/late.pids" imgdecode_plain || fail "(c) the leak run's stopped target is still there (or was never started)"
kill -0 "$decoy" 2>/dev/null || fail "(c) an unrelated imgdecode_plain was killed"
end_own "$decoy" imgdecode_plain
{ wait "$decoy"; } 2>/dev/null || :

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

# (h) a plain kill of the run's own pid in place of the supervisor: the
# target leaks(1) started and stopped survives, which case (b) refuses
if mutant plainkill 's|^[[:space:]]*"\$sv" --timeout .*$|( "$@" \& _p=$!; ( sleep "$limit"; kill "$_p" 2>/dev/null ) \& wait "$_p" ) \|\| rc=$?|' h; then
	check=${tmp:?}/plainkill/tests/check-image-decoder.sh
	rm -f "${tmp:?}/stop.pids"
	run_apart stop
	check=$real
	# the positive control: a mutant that never reached its probe would
	# leave no stop.pids, which gone reads as "not gone"
	if [ ! -s "${tmp:?}/stop.pids" ]; then
		cat "${tmp:?}/out"
		fail "(h) the mutant never started its target: the case proves nothing (status $rc)"
	elif gone "${tmp:?}/stop.pids" leakprobe; then
		# the target gone with a HUP at the anchor: the run's group was
		# orphaned (as on the CI runner, FIX201), and the kernel's HUP
		# ended the target, not the check. Inconclusive there, unless
		# IMGDEC_SELFTEST_STRICT=1 asks for every case proved (the check's own variable is not read here: CI sets it for the whole group).
		if [ -f "${tmp:?}/apart.hup" ] && [ "${IMGDEC_SELFTEST_STRICT:-0}" != 1 ]; then
			echo "$me: (h) inconclusive here: the mutant's process group was orphaned and the kernel's SIGHUP ended its target; the case is proved where groups are not orphaned"
		elif [ -f "${tmp:?}/apart.hup" ]; then
			fail "(h) inconclusive and IMGDEC_SELFTEST_STRICT=1: the mutant's process group was orphaned and the kernel's SIGHUP ended its target"
		else
			fail "(h) a plain kill in place of the supervisor was not refused: the probe's stopped target is gone"
		fi
	fi
	# the mutant leaves its targets stopped, and a process group that
	# holds a stopped member gets SIGHUP and SIGCONT from the kernel when
	# it becomes orphaned (POSIX): in the self-test's own group that HUP
	# ends the self-test (status 129 in CI, FIX201). So no stopped target
	# may be in the self-test's own group.
	_own=$(ps -o pgid= -p $$ | tr -d ' ')
	while read -r _p; do
		_g=$(ps -o pgid= -p "$_p" 2>/dev/null | tr -d ' ')
		if [ -n "$_g" ] && [ "$_g" = "$_own" ]; then
			fail "(h) the mutant's stopped target (pid $_p) is in the self-test's own process group"
		fi
	done < "${tmp:?}/stop.pids"
	end_apart
	# right after the anchor's KILL, before its backstop could act: the
	# anchor ended by its own KILL (137) on end_group's byte, not by the
	# backstop, and no target outlived it (FIX205). A HUP the anchor got
	# ended it earlier, the inconclusive case above.
	if [ -f "${tmp:?}/apart.backstop" ]; then
		fail "(h) the anchor's backstop, not end_apart, ended the mutant's group"
	elif [ ! -f "${tmp:?}/apart.hup" ] && [ "$apart_st" -ne 137 ]; then
		fail "(h) the anchor did not KILL its group on end_apart's byte (status $apart_st)"
	fi
	while read -r _p; do
		_c=$(ps -o comm= -p "$_p" 2>/dev/null || :)
		case ${_c##*/} in
			leakprobe | imgdecode_plain) fail "(h) the mutant's stopped target (pid $_p) outlived the end of its group" ;;
		esac
	done < "${tmp:?}/stop.pids"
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
# no helper behind. The helper holds the fifo ${tmp}/hold open; the reader
# sees end of file only once every holder has ended, so the case waits on
# that end, under an alarm, with no sleep and no ps poll.
mkfifo "${tmp:?}/hold"
perl -e '$| = 1; alarm shift; open(F, "<", shift) or exit 2; print while <F>; exit 0' \
	"$secs" "${tmp:?}/hold" > "${tmp:?}/k.pids" &
rdr=$!
krc=0
{ env IMGDEC_SELFTEST_INTERRUPT="${tmp:?}/hold" perl -e 'alarm shift; exec @ARGV' "$secs" \
	sh tests/check-image-decoder-selftest.sh > "${tmp:?}/k.out" 2>&1; } 2>/dev/null || krc=$?
rdrc=0
{ wait "$rdr"; } 2>/dev/null || rdrc=$?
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
# stub inherit. The stub writes "start <s>" there, and "term <s>" when the
# group stop reaches it; the self-test reads until end of file, which comes
# once every holder has ended, under an alarm. The check's scratch directory
# is under ${tmp}/l.tmp, and the stub links the supervisor's events file
# there to ${tmp}/l.events before it says start, since the check's EXIT trap
# removes that directory when the TERM ends it: the events must show
# parent-gone and no deadline.
mkdir -p "${tmp:?}/termwait" "${tmp:?}/l.tmp"
cat > "${tmp:?}/termwait/leaks" << EOF
#!/bin/sh
echo \$\$ >> "${tmp:?}/hang.pids"
trap 'echo "term \$(date +%s)" >&7; exit 0' TERM
read _x < "${tmp:?}/never" &
echo \$! >> "${tmp:?}/hang.pids"
ln "${tmp:?}"/l.tmp/image-decoder.*/events "${tmp:?}/l.events" 2>/dev/null || :
echo "start \$(date +%s)" >&7
wait \$!
EOF
chmod +x "${tmp:?}/termwait/leaks"
mkfifo "${tmp:?}/hold.l"
lbound=4
env TMPDIR="${tmp:?}/l.tmp" PATH="${tmp:?}/termwait:$PATH" IMGDEC_CHECK_SECONDS=8 IMGDEC_LEAKS_PROBE_SECONDS=$lbound \
	perl -e 'alarm shift; exec @ARGV' "$secs" sh "$check" > "${tmp:?}/out" 2>&1 7> "${tmp:?}/hold.l" &
chk=$!
exec 8< "${tmp:?}/hold.l"
_w=
_start=
read -r _w _start <&8 || :
lrc=0
if [ "$_w" = start ]; then
	kill -TERM "$chk"
fi
{ wait "$chk"; } 2>/dev/null || lrc=$?
rdrc=0
perl -e 'alarm shift; print while <STDIN>; exit 0' 30 <&8 > "${tmp:?}/l.rest" 2>/dev/null || rdrc=$?
exec 8<&-
_term=$(sed -n 's/^term //p' "${tmp:?}/l.rest" | head -n 1)
if [ "$_w" != start ]; then
	cat "${tmp:?}/out"
	fail "(l) the stub never started: the case proves nothing (status $lrc)"
elif [ "$lrc" -ne 143 ]; then
	cat "${tmp:?}/out"
	fail "(l) a TERM to the check's pid did not end the check by that TERM (status $lrc)"
elif [ "$rdrc" -ne 0 ]; then
	fail "(l) after a TERM to the check's pid, its run outlived the read's 30 s alarm"
elif [ -z "$_term" ]; then
	fail "(l) after a TERM to the check's pid, the run ended without the supervisor's stop reaching it"
elif [ ! -s "${tmp:?}/l.events" ]; then
	fail "(l) the stub could not link the supervisor's events: the case proves nothing"
elif ! grep -q '^parent-gone pid=' "${tmp:?}/l.events" || grep -q '^deadline$' "${tmp:?}/l.events"; then
	fail "(l) the run was not stopped by the supervisor's parent watch: the documented behaviour changed (update docs/runbook/FIX201.md): $(tr '\n' ' ' < "${tmp:?}/l.events")"
elif [ $((_term - _start)) -ge $((lbound - 1)) ]; then
	fail "(l) the run ended $((_term - _start)) s after it started, near its $lbound s deadline and not at the check's TERM: the documented behaviour changed (update docs/runbook/FIX201.md)"
fi

# (n) to (q) FIX205: the anchor itself, on a stand-in check, with secs
# small. The stand-in (standin.pl) holds ${tmp}/<tag>.hold open, starts a
# target that ignores SIGHUP and inherits the hold, stops it, waits until it
# is stopped, then writes its pid to ${tmp}/<tag>.ready and blocks. A reader
# of the hold sees end of file once both are gone, under an alarm; that is
# how each case waits for the end of the group, with no sleep and no ps poll.
# Each case names the mutant of this self-test (anchor.pl or end_apart) it
# refuses.
cp "${tmp:?}/decoy/imgdecode_plain" "${tmp:?}/apartee"
cat > "${tmp:?}/standin.pl" << 'EOF'
use Fcntl qw(F_SETFD);
use POSIX qw(WUNTRACED);
my ($holdp, $ready, $pids, $target, $never) = @ARGV;
$SIG{HUP} = 'IGNORE';
open(my $h, ">", $holdp) or exit 2;
fcntl($h, F_SETFD, 0) or exit 2;
pipe(my $r, my $w) or exit 2;
my $t = fork;
defined $t or exit 2;
if ($t == 0) { close $r; exec $target; exit 127; }
close $w;
1 while sysread($r, my $x, 1);
kill STOP => $t;
waitpid($t, WUNTRACED) == $t or exit 2;
open(my $p, ">>", $pids) or exit 2;
print $p "$$ perl\n$t apartee\n";
close $p;
open(my $o, ">", $ready) or exit 2;
print $o "$t\n";
close $o;
open(my $n, "<", $never) or exit 2;
<$n>;
EOF
# apart_stand <tag> <secs> [launcher...]: an anchor of its own with the
# stand-in as its check; the anchor's pid (or the launcher's) in $anc, the
# hold's reader in $rdr, the stopped target in $tgt (empty if it never
# stopped)
apart_stand()
{
	_t=$1
	_s=$2
	shift 2
	mkfifo "${tmp:?}/$_t.ctl" "${tmp:?}/$_t.end" "${tmp:?}/$_t.hold" "${tmp:?}/$_t.ready"
	perl -e 'alarm shift; open(F, "<", shift) or exit 2; 1 while <F>; exit 0' "$((4 * _s + 10))" "${tmp:?}/$_t.hold" &
	rdr=$!
	"$@" perl "${tmp:?}/anchor.pl" "$_s" "${tmp:?}/$_t.ctl" "${tmp:?}/$_t.hup" "${tmp:?}/$_t.end" "${tmp:?}/$_t.backstop" \
		perl "${tmp:?}/standin.pl" "${tmp:?}/$_t.hold" "${tmp:?}/$_t.ready" "${tmp:?}/pids" "${tmp:?}/apartee" "${tmp:?}/never" > /dev/null 2>&1 &
	anc=$!
	tgt=$(perl -e 'alarm shift; open(F, "<", shift) or exit 2; print scalar <F>' 20 "${tmp:?}/$_t.ready") || tgt=
}

# (n) an unrelated process-group leader, as if it had been given the pid of
# an anchor that has ended: end_apart and the cleanup's group step
# (end_groups) leave it running. Refuses the mutant that has end_apart
# signal the recorded group by number (kill -KILL -- -$apart, the shape
# before FIX205).
# The leader is detached into a group of its own and blocks on a fifo that
# nothing writes, so a self-test killed with SIGKILL would leave it running
# for good. It bounds itself with an alarm of 120 s, far above case (n)'s
# normal run (a few seconds: the pid read is under a 20 s alarm), so it
# ends on its own when nobody releases it (TASK307).
cat > "${tmp:?}/leader.pl" << 'EOF'
$SIG{ALRM} = 'DEFAULT';
setpgrp(0, 0) or exit 2;
alarm 120;
open(F, ">", $ARGV[0]) or exit 2;
print F "$$\n";
close F;
open(N, "<", $ARGV[1]) or exit 2;
<N>;
EOF
mkfifo "${tmp:?}/n.ready"
sh -c 'perl "$1" "$2" "$3" < /dev/null > /dev/null 2>&1 &' sh "${tmp:?}/leader.pl" "${tmp:?}/n.ready" "${tmp:?}/never"
unrel=$(perl -e 'alarm shift; open(F, "<", shift) or exit 2; print scalar <F>' 20 "${tmp:?}/n.ready") || unrel=
if [ -z "$unrel" ]; then
	fail "(n) the unrelated group leader never started: the case proves nothing"
else
	printf '%s perl\n' "$unrel" >> "${tmp:?}/pids"
	if [ "$(ps -o pgid= -p "$unrel" | tr -d ' ')" != "$unrel" ]; then
		fail "(n) the unrelated process is not a group leader: the case proves nothing"
	fi
	_keep=${apart:-}
	apart=$unrel
	end_apart
	apart=$_keep
	end_groups
	_c=$(ps -o comm= -p "$unrel" 2>/dev/null || :)
	if [ "${_c##*/}" != perl ]; then
		fail "(n) end_apart or the cleanup's group step ended an unrelated process-group leader (mutant: end_apart signals the group by number)"
	fi
	end_own "$unrel" perl
fi

# (o) the stand-in parent of an anchor SIGKILLed while the anchor's target
# is stopped: the group is orphaned, and the anchor's HUP handler (or its
# backstop, should no HUP come) ends it, so nothing is left stopped or
# running. The target ignores SIGHUP, so the kernel's HUP and CONT alone
# would leave it running. Refuses the mutant that drops the HUP's KILL.
apart_stand o 2 sh -c '"$@" & wait' sh
if [ -n "$tgt" ]; then
	kill -KILL "$anc"
else
	end_group "${tmp:?}/o.end"
fi
{ wait "$anc"; } 2>/dev/null || :
orc=0
{ wait "$rdr"; } 2>/dev/null || orc=$?
if [ -z "$tgt" ]; then
	fail "(o) the stand-in never stopped its target: the case proves nothing"
elif [ "$orc" -ne 0 ]; then
	fail "(o) the anchor's parent SIGKILLed: its stopped target outlived the group (mutant: the HUP's KILL dropped)"
elif [ ! -f "${tmp:?}/o.hup" ] && [ ! -f "${tmp:?}/o.backstop" ]; then
	fail "(o) the anchor's parent SIGKILLed: the group ended with neither the HUP nor the backstop path"
fi

# (p) a byte sent while the check still runs: the anchor ends its group at
# once, well before its backstop (2 x 3 s). Refuses two mutants: the old
# order (waitpid for the check, only then read the fifo) and the byte's KILL
# dropped.
apart_stand p 3
_t0=$(date +%s)
end_group "${tmp:?}/p.end"
pst=0
{ wait "$anc"; } 2>/dev/null || pst=$?
_t1=$(date +%s)
prc=0
{ wait "$rdr"; } 2>/dev/null || prc=$?
if [ -z "$tgt" ]; then
	fail "(p) the stand-in never stopped its target: the case proves nothing"
elif [ -f "${tmp:?}/p.backstop" ] || [ $((_t1 - _t0)) -ge 3 ]; then
	fail "(p) a byte sent while the check runs did not end its group: the anchor ended $((_t1 - _t0)) s later (mutant: the old waitpid-then-read order)"
elif [ "$pst" -ne 137 ]; then
	fail "(p) the anchor did not KILL its group on a byte sent while the check runs (status $pst; mutant: the byte's KILL dropped)"
elif [ "$prc" -ne 0 ]; then
	fail "(p) a byte sent while the check runs: the stopped target outlived its group"
fi

# (q) no byte and no HUP: the backstop (2 x 1 s) ends the group, target and
# all. Refuses the mutant that drops the backstop's KILL.
apart_stand q 1
{ wait "$anc"; } 2>/dev/null || :
qrc=0
{ wait "$rdr"; } 2>/dev/null || qrc=$?
if [ -z "$tgt" ]; then
	fail "(q) the stand-in never stopped its target: the case proves nothing"
elif [ ! -f "${tmp:?}/q.backstop" ]; then
	fail "(q) with no byte and no HUP the backstop did not run"
elif [ "$qrc" -ne 0 ]; then
	fail "(q) the backstop ran but the stopped target outlived it (mutant: the backstop's KILL dropped)"
fi

if [ "$fails" -ne 0 ]; then
	echo "$me: $fails case(s) failed"
	exit 1
fi
echo "$me: ok (17 cases: a hang, a hang that passes without REQUIRE, a stopped probe target, a stopped leak-run target, a good leaks(1), a bad probe bound, the staged hang on events, an escaped helper, three mutants of the check, the self-test interrupted in its escape case, a TERM to the check's pid ending its run through the supervisor's parent watch, an unrelated group leader left running, an anchor's parent SIGKILLed, a byte while the check runs, the backstop)"
_ok=1
