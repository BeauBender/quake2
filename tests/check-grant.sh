#!/bin/bash
# tests/check-grant.sh -- the heavy-job lock's grant of declared resources
# (TASK258 slice 2, record 0017): scripts/lib/grant.c. bash 3.2; needs cc.
#
# The parts, in order:
#
#   builds    grant.c builds clean with -Wall -Wextra -Werror, and with
#             -fsanitize=address,undefined.
#   cases     the cases of record 0017, section 5, slice 2, against the
#             build and then against the sanitizer build:
#               cpu-together    two cpu jobs are granted together
#               timing-drains   a timing job waits for two cpu jobs to end,
#                               and a cpu job asked after it waits for it
#               display-serial  two display jobs are serialized
#               undeclared-cpu  a job with no --needs takes cpu: a third
#                               waits while two hold cpu
#               nested-pass     a nested call inside its grant passes
#                               through
#               nested-refused  a nested call that needs more is refused
#                               at once
#               kill-frees      a holder ended with KILL frees its grant,
#                               though the command it started still runs
#               order           an earlier waiter keeps its place: one that
#                               wants display and cpu, waiting on a busy
#                               display, holds back a later cpu-only job
#                               (rule 3)
#   mutants   one one-line change to a copy of grant.c per case, each of
#             which must fail its own case for its own reason.
#   shape     no case waits on time: this file holds no sleep and no ps.
#
# Every case synchronises on the grant's own event lines (--events, a fifo
# per job) and on the end of a job's command, which reads one line from a
# fifo this file holds open: closing it ends the job. Every read of an
# event is bounded (read -t, CHECK_GRANT_BOUND seconds, 60), and every
# grant is given the same bound as its --wait. The check needs no lock.
set -u
LC_ALL=C
export LC_ALL
start=$SECONDS
root=$(cd "$(dirname "$0")/.." && pwd -P) || exit 1
src=$root/scripts/lib/grant.c
BOUND=${CHECK_GRANT_BOUND:-60}

fail() {
	echo "check-grant: FAIL: $*" >&2
	exit 1
}

command -v cc > /dev/null 2>&1 || fail "cc is not on PATH"
[ -f "$src" ] || fail "scripts/lib/grant.c is missing"
tmp=$(mktemp -d "${TMPDIR:-/tmp}/check-grant.XXXXXX") || fail "cannot make a temporary directory"
trap 'rm -rf "${tmp:?}"' EXIT
tmp=$(cd "${tmp:?}" && pwd -P) || fail "cannot read the temporary directory's physical path"

W="-Wall -Wextra -Werror"
SAN="-g -fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=undefined"

# The jobs of one case: slot k (1 to 4) is a grant whose events come on
# fd k+2 (a fifo, $cd/ek), and whose command by default reads one line from
# the fifo $cd/ck: opening that fifo for writing and closing it ends the
# command. (bash 3.2 keeps descriptors of its own from 10 up, so the slots
# use 3 to 6, and the kill case's ready fifo 7.)
# shellcheck disable=SC2034 # pids is read by the cleanup
pids=()
escaped=

# job <slot> <needs or -> [cmd args...]: starts a grant on the slot
job() {
	_s=$1 _n=$2
	shift 2
	mkfifo "${cd:?}/e$_s" "${cd:?}/c$_s" || fail "cannot make the fifos of job $_s"
	[ $# -gt 0 ] || set -- /bin/sh -c 'read x < "$0"' "${cd:?}/c$_s"
	if [ "$_n" = - ]; then
		"$G" --dir "${cd:?}/state" --wait "$BOUND" --events 3 -- "$@" 3> "${cd:?}/e$_s" < /dev/null &
	else
		"$G" --dir "${cd:?}/state" --needs "$_n" --wait "$BOUND" --events 3 -- "$@" 3> "${cd:?}/e$_s" < /dev/null &
	fi
	pids[$_s]=$!
	case $_s in
	1) exec 3< "${cd:?}/e1" ;;
	2) exec 4< "${cd:?}/e2" ;;
	3) exec 5< "${cd:?}/e3" ;;
	4) exec 6< "${cd:?}/e4" ;;
	esac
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

# end <slot>: ends the slot's command (it is running: the slot was
# granted); then its "freed"
end() {
	: > "${cd:?}/c$1"
	ev "$1" freed "job $1 did not free its grant when its command ended"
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

# the end of a case, pass or fail: TERM to each grant this case started
# that is still waited for (a holder sends it on to its command), and the
# end of the command the kill case left running
cleanup() {
	for _p in "${pids[@]:-}"; do
		[ -n "$_p" ] || continue
		kill -s TERM "$_p" 2> /dev/null
		wait "$_p" 2> /dev/null
	done
	[ -z "$escaped" ] || : > "${cd:?}/c1"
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
	job 2 cpu
	ev 2 "granted cpu" "a second cpu job was not granted beside the first"
	job 3 timing
	ev 3 "waiting busy" "the timing job did not wait for the cpu jobs"
	job 4 cpu
	ev 4 "waiting behind" "a cpu job asked after the timing job did not wait behind it"
	end 1
	end 2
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
	mkfifo "${cd:?}/up" || fail "cannot make the ready fifo"
	job 1 display /bin/sh -c 'echo up > "$1"; read x < "$0"' "${cd:?}/c1" "${cd:?}/up"
	ev 1 "granted display" "a display job was not granted"
	exec 7< "${cd:?}/up"
	IFS= read -r -t "$BOUND" _l <&7 && [ "$_l" = up ] || bad "the display job's command did not start"
	escaped=1
	kill -s KILL "${pids[1]}"
	wait "${pids[1]}" 2> /dev/null
	pids[1]=
	# its command still runs, reading $cd/c1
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

CASES="cpu-together timing-drains display-serial undeclared-cpu nested-pass nested-refused kill-frees order"

# cases <grant binary> [case]: runs the cases (or one), each in a subshell
# with a state of its own; prints PASS or FAIL lines, status 1 on a FAIL
cases() {
	G=$1
	_rc=0
	for cname in ${2:-$CASES}; do
		cd=$tmp/case-$cname-$$-$RANDOM
		mkdir "${cd:?}" || fail "cannot make $cd"
		(
			trap cleanup EXIT
			"c_$(printf '%s' "$cname" | tr - _)"
			echo "PASS $cname"
		) || _rc=1
	done
	return "$_rc"
}

# builds
# shellcheck disable=SC2086 # the flag lists
{
	cc -O2 $W -o "$tmp/grant" "$src" &&
		cc -O1 $W $SAN -o "$tmp/grant-san" "$src"
} > "$tmp/cc.log" 2>&1 || {
	cat "$tmp/cc.log" >&2
	fail "a build is not clean with $W"
}
echo "check-grant: grant.c builds clean with $W, and with -fsanitize=address,undefined"

cases "$tmp/grant" > "$tmp/cases.out" 2>&1 || { cat "$tmp/cases.out" >&2; fail "a case failed"; }
echo "check-grant: $(grep -c '^PASS ' "$tmp/cases.out") cases pass"
ASAN_OPTIONS=detect_leaks=0:abort_on_error=0 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
	cases "$tmp/grant-san" > "$tmp/san.out" 2>&1 || { cat "$tmp/san.out" >&2; fail "a case failed under -fsanitize=address,undefined"; }
echo "check-grant: $(grep -c '^PASS ' "$tmp/san.out") cases pass under -fsanitize=address,undefined"

# mutants: <name> <case> <reason> <sed expression>; each expression must
# change exactly one line of grant.c
mutant() {
	_mn=$1 _mc=$2 _mr=$3 _ms=$4
	sed "$_ms" "$src" > "$tmp/m-$_mn.c" || fail "mutant $_mn: sed failed"
	_md=$(diff "$src" "$tmp/m-$_mn.c" | grep -c '^>') || _md=0
	[ "$_md" -eq 1 ] || fail "mutant $_mn changes $_md lines, not 1: its pattern no longer fits grant.c"
	# shellcheck disable=SC2086
	cc -O1 $W -o "$tmp/m-$_mn" "$tmp/m-$_mn.c" > "$tmp/m-$_mn.cc" 2>&1 ||
		{ cat "$tmp/m-$_mn.cc" >&2; fail "mutant $_mn does not build"; }
	_mst=0
	cases "$tmp/m-$_mn" "$_mc" > "$tmp/m-$_mn.out" 2>&1 || _mst=$?
	[ "$_mst" -ne 0 ] || { cat "$tmp/m-$_mn.out" >&2; fail "mutant $_mn survived case $_mc"; }
	grep -F "FAIL $_mc: $_mr" "$tmp/m-$_mn.out" > /dev/null ||
		{ cat "$tmp/m-$_mn.out" >&2; fail "mutant $_mn failed case $_mc, but not for its reason ($_mr)"; }
	echo "check-grant: mutant $_mn fails $_mc: $_mr"
}
if [ "${CHECK_GRANT_MUTANTS:-1}" != 0 ]; then
	mutant cpu-one cpu-together "a second cpu job was not granted beside the first" \
		's/^	{ "cpu", R_CPU, 2 },$/	{ "cpu", R_CPU, 1 },/'
	mutant timing-partial timing-drains "the timing job did not wait for the cpu jobs" \
		's/^	return (m & (R_TIMING | R_EXCLUSIVE)) ? R_ALL : m;$/	return (m \& (R_TIMING | R_EXCLUSIVE)) ? (R_ALL \& ~R_CPU) : m;/'
	mutant display-shared display-serial "a second display job did not wait for the first" \
		's/^	{ "display", R_DISPLAY, 1 },$/	{ "display", R_DISPLAY, 2 },/'
	mutant no-default undeclared-cpu "an undeclared job was not granted cpu" \
		's/^		need = R_CPU;$/		need = 0;/'
	mutant no-pass nested-pass "the nested call inside its grant was not passed through" \
		's/^		if ((need & ~expand(held)) == 0)$/		if (0)/'
	mutant refuse-waits nested-refused "the nested call that needs more was not refused at once" \
		's/^		return refuse(need & ~expand(held));$/		(void)refuse;/'
	mutant no-cloexec kill-frees "a display job waited after the holder was ended with KILL" \
		's/^	return open(p, flags | O_NOFOLLOW | O_CLOEXEC, 0600);$/	return open(p, flags | O_NOFOLLOW, 0600);/'
	mutant no-order order "a later cpu job was not held back by an earlier display and cpu waiter" \
		's/^		if (seq < mine && (expand(m) & expand(need)) != 0 && !found)$/		if (seq < mine \&\& 0 \&\& (expand(m) \& expand(need)) != 0 \&\& !found)/'
else
	echo "check-grant: mutants skipped (CHECK_GRANT_MUTANTS=0)"
fi

# shape: no wait on time in the cases. The words are put together so that
# this line does not match itself.
s1=sle s2=ep
pat="(^|[^A-Za-z_])(u|nano)?$s1$s2 *\\(|(^|[^A-Za-z_])$s1$s2 +[0-9]|(^|[^A-Za-z_./-])(/bin/)?p""s +-|/bin/p""s([^A-Za-z]|$)"
if grep -nE "$pat" "$0"; then
	fail "a case waits on time or polls ps (above)"
fi

echo "check-grant: ok ($((SECONDS - start)) s)"
