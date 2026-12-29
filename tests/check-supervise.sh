#!/bin/bash
# tests/check-supervise.sh -- the harness's native process supervisor
# (TASK218): scripts/lib/supervise.c and its build helper
# scripts/lib/supervise.sh; and the one rule for the stop of a command's
# process group that it shares with the heavy-job lock's grant
# (scripts/lib/grant.c): scripts/lib/supervise_group.h, TASK372. bash 3.2;
# needs cc and nothing else.
#
# The parts, in order:
#
#   builds    supervise.c, its test build (-DSUPERVISE_TEST, the test clock),
#             the test build with a watch table of 8 (-DSV_MAXPIDS=8),
#             grant.c, its test build, the two test programs and the held
#             fake (-DFAKE_HOLD) build clean with -Wall -Wextra -Werror.
#   helper    sv_path builds the binary on first use into the tool cache
#             (SUPERVISE_CACHE here, a scratch directory), keyed by the
#             hash of the source and its header; a second call builds
#             nothing, a changed header builds another binary, a line moved
#             from the header to the source too, and a source that does not
#             build, or has no header beside it, is a failure with no path
#             printed.
#   refusals  a parent of the cache writable by others (refused unless
#             sticky), an allow ACL on the cache or the binary (refused),
#             and a cache named through a symbolic link (the path printed
#             is the physical one); then two one-line mutants of a copy of
#             supervise.sh, each failing its own case.
#   held      a stop sent while the forked child is still a copy of its
#             caller (FIX550), through sv_term, a trap's sv_stop and the
#             gate's own sv_send, and one between the supervisor's watch of
#             its signals and its block of them: the command does not run;
#             then three mutants of supervise.sh.
#   cases     tests/supervise/supervise_test.c runs every case against the
#             test build, with /bin/bash (3.2) and then /bin/sh as the
#             caller shell, the cases that need no test clock against the
#             release build, every case against the table of 8, and every
#             case against the held fake (FIX225), which stops just after
#             each hello until the runner writes to it again or closes it, so a
#             signal sent in that window finds the fake as a loaded host
#             could leave it: the hello must mean the fake is ready. Then
#             the cases of the shared rule (INT, TERM, HUP and QUIT, a
#             refused signal, a member and a command that outlive the KILL,
#             a late fork, a stopped member, a group that cannot be listed or
#             read) against the grant: its test build, with both fakes, and
#             its release build, each grant with a state directory of its
#             own. The "-first" cases (FIX553) hold the moment between the
#             command's start and the supervisor's first look at it.
#   sanitizer the same cases built with -fsanitize=address,undefined.
#   mutants   one-line changes to a copy of supervise.c, of grant.c or of
#             the shared header, each built as the test build of the
#             supervisor or of the grant (no-forget and no-relist with the
#             table of 8): each must fail its own case, for its own reason
#             (the runner's FAIL line names both). Then one line of a copy of
#             fake.c moved, built as the held fake: late-arm, which sets
#             the handlers after the hello, must fail int-ignored.
#   ledger    the line that each run leaves about itself (TASK232): an "ok",
#             each anomaly from a fault of the test build, where the file is, one
#             that cannot be written, its bound, 40 runs that end together; the
#             lines that the cases above left; then eleven mutants.
#   guard     a stop of a group id of 0 or 1, or of the caller's own group,
#             signals nothing: a program of a few lines over the header, with
#             a stand-in for kill(2), and a mutant for each half of the test.
#   ends      the two waits that no case can hold open, the one at the
#             kernel's exit event and the reap (FIX553): waitid is a stand-in
#             that first reports a stop or a continue, or that gives an end by
#             a signal as a core dump; two mutants.
#   left      none of the processes that the runners started still runs, each
#             known by its pid and its start time; first, that a process left
#             on purpose is found, and ended.
#   shape     no case waits on time: the test programs and this file hold
#             no sleep call or sleep command and no ps.
#
# Every case synchronises on the supervisor's events (--events) or on the
# fake command's private channel, and a timeout is a byte written to the
# test clock (SUPERVISE_TEST_CLOCK_FD), so no verdict depends on the host's
# speed. The check prints its wall time; it needs no lock.
set -u
LC_ALL=C
export LC_ALL
unset SUPERVISE_LEDGER # (each ledger here is a case's, or is beside a binary of this check)
start=$SECONDS
root=$(cd "$(dirname "$0")/.." && pwd -P) || exit 1
# a sanitizer's report names no frame, so it never waits for atos (FIX358)
. "$root/tests/lib/sanitize.sh"
lib=$root/scripts/lib
src=$lib/supervise.c
gsrc=$lib/grant.c
helper=$root/scripts/lib/supervise.sh
tdir=$root/tests/supervise

fail() {
	echo "check-supervise: FAIL: $*" >&2
	exit 1
}

command -v cc > /dev/null 2>&1 || fail "cc is not on PATH"
for f in "$src" "$gsrc" "$lib/supervise_group.h" "$helper" "$tdir/supervise_test.c" "$tdir/fake.c"; do
	[ -f "$f" ] || fail "${f#"$root"/} is missing"
done
tmp=$(mktemp -d "${TMPDIR:-/tmp}/check-supervise.XXXXXX") || fail "cannot make a temporary directory"
# at the end, however it comes: what the runners started and did not end is ended by its pid
at_exit() {
	if [ -s "${tmp:?}/pids" ]; then "${tmp:?}/runner" --bound 5 --left "${tmp:?}/pids" > "${tmp:?}/left" || cat "${tmp:?}/left" >&2; fi
	rm -rf "${tmp:?}"
}
_ok=0
trap '_rc=$?; at_exit; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
# its physical path: sv_path prints the physical path of the binary
rtmp=$(cd "$tmp" && pwd -P) || fail "cannot read the temporary directory's physical path"

W="-Wall -Wextra -Werror"
SAN="-g -fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=undefined"

# builds
# shellcheck disable=SC2086 # the flag lists
{
	cc -O2 $W -o "$tmp/supervise" "$src" &&
		cc -O1 $W -DSUPERVISE_TEST -o "$tmp/supervise-test" "$src" &&
		cc -O1 $W -DSUPERVISE_TEST -DSV_MAXPIDS=8 -o "$tmp/supervise-cap" "$src" &&
		cc -O2 $W -o "$tmp/grant" "$gsrc" &&
		cc -O1 $W -DSUPERVISE_TEST -o "$tmp/grant-test" "$gsrc" &&
		cc -O1 $W -o "$tmp/fake" "$tdir/fake.c" &&
		cc -O1 $W -DFAKE_HOLD -o "$tmp/fake-hold" "$tdir/fake.c" &&
		cc -O1 $W -o "$tmp/runner" "$tdir/supervise_test.c"
} > "$tmp/cc.log" 2>&1 || {
	cat "$tmp/cc.log" >&2
	fail "a build is not clean with $W"
}
[ -s "$tmp/cc.log" ] && {
	cat "$tmp/cc.log" >&2
	fail "a build printed diagnostics"
}
echo "check-supervise: builds clean with $W"

# helper
(
	SUPERVISE_CACHE=$tmp/cache
	export SUPERVISE_CACHE
	# shellcheck source=../scripts/lib/supervise.sh
	. "$helper"
	p=$(sv_path) || exit 1
	[ -x "$p" ] || { echo "sv_path printed $p, which is no program" >&2; exit 1; }
	case $p in "$rtmp/cache/"*) ;; *) echo "sv_path built outside the cache: $p" >&2; exit 1 ;; esac
	i1=$(ls -i "$p") || exit 1
	q=$(sv_path) || exit 1
	[ "$q" = "$p" ] || { echo "a second sv_path named another binary: $q" >&2; exit 1; }
	i2=$(ls -i "$q") || exit 1
	[ "$i1" = "$i2" ] || { echo "a second sv_path built again" >&2; exit 1; }
	"$p" -- /usr/bin/true || { echo "supervise -- true gave $?" >&2; exit 1; }
	st=0
	"$p" -- /bin/sh -c 'exit 3' || st=$?
	[ "$st" -eq 3 ] || { echo "supervise -- sh -c 'exit 3' gave $st" >&2; exit 1; }
	# refused <what>: sv_path fails, prints no path, and says why in supervise: lines that name no path
	refused() {
		st=0
		out=$(sv_path 2> "$tmp/refused.err") || st=$?
		[ "$st" -ne 0 ] || { echo "sv_path accepted $1: $out" >&2; return 1; }
		[ -z "$out" ] || { echo "sv_path printed a path for $1: $out" >&2; return 1; }
		grep -q '^supervise: ' "$tmp/refused.err" || { echo "sv_path said nothing for $1" >&2; return 1; }
		if grep -v '^supervise: ' "$tmp/refused.err" | grep -q . || grep -qF -e "$tmp" -e "$rtmp" "$tmp/refused.err"; then
			echo "sv_path printed a line that is not its own, or a path, for $1" >&2
			return 1
		fi
	}
	m=$(ls -ld "$tmp/cache") || exit 1
	case $m in drwx------*) ;; *) echo "the tool cache was made as $m, not mode 0700" >&2; exit 1 ;; esac
	# a binary planted in a cache directory that others can write, then a group-writable one
	SUPERVISE_CACHE=$tmp/c777
	p7=$(sv_path) || exit 1
	chmod 777 "$tmp/c777" || exit 1
	printf '#!/bin/sh\necho PLANTED-RAN\n' > "$p7" || exit 1
	refused "a binary in a directory of mode 0777" || exit 1
	chmod 700 "$tmp/c777" && chmod 775 "$p7" || exit 1
	refused "a group-writable binary" || exit 1
	# a symbolic link where the binary should be
	SUPERVISE_CACHE=$tmp/clink
	pl=$(sv_path) || exit 1
	mv "$pl" "$pl.real" && ln -s "$pl.real" "$pl" || exit 1
	refused "a symbolic link in place of the binary" || exit 1
	# a relative SUPERVISE_CACHE is refused; a relative XDG_CACHE_HOME is ignored, as the XDG spec says
	mkdir "$tmp/cwd" || exit 1
	(
		cd "$tmp/cwd" || exit 1
		SUPERVISE_CACHE=rel
		refused "a relative SUPERVISE_CACHE" || exit 1
		unset SUPERVISE_CACHE
		XDG_CACHE_HOME=rel HOME=$tmp/home
		export XDG_CACHE_HOME HOME
		px=$(sv_path) || exit 1
		case $px in "$rtmp/home/.cache/quake2-tools/"*) ;; *) echo "a relative XDG_CACHE_HOME gave $px" >&2; exit 1 ;; esac
	) || exit 1
	[ -z "$(ls "$tmp/cwd")" ] || { echo "a relative cache path made a directory" >&2; exit 1; }
	SUPERVISE_CACHE=$tmp/cache
	# another header beside the same source: another binary; the same line at
	# the end of the source and not at the start of the header: another again;
	# and no header: a failure
	mkdir -p "$tmp/other" || exit 1
	SV_SRC_DIR=$tmp/other
	cp "$helper" "$src" "$tmp/other/" && { echo '/* another */' && cat "$lib/supervise_group.h"; } > "$tmp/other/supervise_group.h" || exit 1
	q=$(sv_path) || exit 1
	[ "$q" != "$p" ] || { echo "a changed supervise_group.h built no new binary" >&2; exit 1; }
	cp "$lib/supervise_group.h" "$tmp/other/" && echo '/* another */' >> "$tmp/other/supervise.c" || exit 1
	i1=$(sv_path) || exit 1
	[ "$i1" != "$q" ] || { echo "a line moved from supervise_group.h to supervise.c built no new binary" >&2; exit 1; }
	rm -f "${tmp:?}/other/supervise_group.h"
	refused "a source with no supervise_group.h beside it" || exit 1
	# a source that does not build: the helper's copy beside a broken one
	mkdir -p "$tmp/broken" || exit 1
	cp "$helper" "$lib/supervise_group.h" "$tmp/broken/" || exit 1
	printf 'this is not C\n' > "$tmp/broken/supervise.c" || exit 1
	SUPERVISE_CACHE=$tmp/cache2
	. "$tmp/broken/supervise.sh"
	st=0
	out=$(sv_path 2> "$tmp/broken.err") || st=$?
	[ "$st" -ne 0 ] || { echo "sv_path over a broken source succeeded" >&2; exit 1; }
	[ -z "$out" ] || { echo "sv_path over a broken source printed a path: $out" >&2; exit 1; }
	grep -q '^supervise: ' "$tmp/broken.err" || { echo "sv_path over a broken source said nothing" >&2; exit 1; }
	[ ! -e "$tmp/cache2" ] || [ -z "$(ls "$tmp/cache2")" ] || { echo "a failed build left a file in the cache" >&2; exit 1; }
) || fail "the build helper (scripts/lib/supervise.sh)"
echo "check-supervise: the helper builds on first use, once, and fails closed"

# refusals (TASK221 slice 2, review round 1, security I1 and I3): the
# cache's parents and the ACLs. Each case has a directory of its own
# under $tmp; a cache the case expects to be accepted is seeded with the
# binary built above, so nothing is built again. ACLs are set with chmod
# +a on files and directories under $tmp only.
# sv_refusals <helper>: runs each case with the helper <helper> (a copy of
# supervise.sh, beside which no source need be: SV_SRC_DIR is the real
# one); prints "ok <case>" or "FAIL <case>: <why>" for each, and returns 1
# when one failed
sv_refusals() (
	# shellcheck source=../scripts/lib/supervise.sh
	. "$1"
	SV_SRC_DIR=$lib
	SUPERVISE_CACHE=$tmp/cache
	export SUPERVISE_CACHE
	bin=$(sv_path) || { echo "FAIL setup: no binary in the cache"; exit 1; }
	name=${bin##*/}
	d=$(mktemp -d "$tmp/ref.XXXXXX") || exit 1
	bad=0
	# seed <dir>: a cache directory <dir> of mode 0700 holding the binary
	seed() { mkdir -p "$1" && chmod 700 "$1" && cp "$bin" "$1/$name" && chmod 755 "$1/$name"; }
	# verdict <case> refused|accepted [<real dir>]: sv_path's answer for the
	# cache SUPERVISE_CACHE names; an accepted path must be in <real dir>
	verdict() {
		st=0
		out=$(sv_path 2> "$d/err") || st=$?
		case $2:$st in
		refused:0) echo "FAIL $1: accepted: $out"; bad=1 ;;
		refused:*)
			if [ -n "$out" ] || ! grep -q '^supervise: ' "$d/err"; then echo "FAIL $1: refused without its line, or with a path"; bad=1; else echo "ok $1: refused"; fi
			;;
		accepted:0)
			if [ "${out%/*}" = "$3" ] && [ -x "$out" ]; then echo "ok $1: accepted in the real directory"; else echo "FAIL $1: accepted as $out, not in $3"; bad=1; fi
			;;
		accepted:*) echo "FAIL $1: refused: $(tr '\n' ' ' < "$d/err")"; bad=1 ;;
		esac
	}
	# a parent writable by others and not sticky
	mkdir -p "$d/p777" && chmod 777 "$d/p777" && seed "$d/p777/cache" || exit 1
	SUPERVISE_CACHE=$d/p777/cache
	verdict parent-0777 refused
	# a sticky parent writable by others, as /tmp is
	mkdir -p "$d/p1777" && chmod 1777 "$d/p1777" && seed "$d/p1777/cache" || exit 1
	SUPERVISE_CACHE=$d/p1777/cache
	verdict parent-1777 accepted "$(cd "$d/p1777/cache" && pwd -P)"
	# an allow ACL on the cache directory
	seed "$d/cacl" && chmod +a "everyone allow list" "$d/cacl" || exit 1
	SUPERVISE_CACHE=$d/cacl
	verdict acl-cache refused
	# an allow ACL on the binary
	seed "$d/bacl" && chmod +a "everyone allow read" "$d/bacl/$name" || exit 1
	SUPERVISE_CACHE=$d/bacl
	verdict acl-binary refused
	# the cache named through a symbolic link in a directory that others
	# can write (mode 0777, not sticky), whose link they could swap: the
	# path given is in the real directory, never through the link
	mkdir -p "$d/open" "$d/safe" && chmod 777 "$d/open" && seed "$d/safe/c" && ln -s "$d/safe/c" "$d/open/cache" || exit 1
	SUPERVISE_CACHE=$d/open/cache
	verdict symlink-parent accepted "$(cd "$d/safe/c" && pwd -P)"
	exit "$bad"
)
sv_refusals "$helper" > "$tmp/refusals.out" 2>&1 || {
	cat "$tmp/refusals.out" >&2
	fail "the helper's refusals (above)"
}
sed 's/^/check-supervise: refusal: /' "$tmp/refusals.out"
# helper mutants: <name> <case> <sed expression>; the expression must
# change exactly one line of a copy of supervise.sh, and the copy must
# fail <case>
hmutant() {
	_hn=$1 _hc=$2
	mkdir -p "$tmp/hm-$_hn" || fail "helper mutant $_hn: no directory"
	sed "$3" "$helper" > "$tmp/hm-$_hn/supervise.sh" || fail "helper mutant $_hn: sed failed"
	_hd=$(diff "$helper" "$tmp/hm-$_hn/supervise.sh" | grep -c '^>') || _hd=0
	[ "$_hd" -eq 1 ] || fail "helper mutant $_hn changes $_hd lines, not 1: its pattern no longer fits supervise.sh"
	sv_refusals "$tmp/hm-$_hn/supervise.sh" > "$tmp/hm-$_hn.out" 2>&1 && { cat "$tmp/hm-$_hn.out" >&2; fail "helper mutant $_hn survived"; }
	grep -q "^FAIL $_hc: " "$tmp/hm-$_hn.out" || { cat "$tmp/hm-$_hn.out" >&2; fail "helper mutant $_hn did not fail $_hc"; }
	echo "check-supervise: helper mutant $_hn fails $_hc"
}
hmutant parents-ok parent-0777 's/^	_sp_d=\$1$/	return 0/'
hmutant acl-unread acl-cache 's/^	\[ "\${_sv_n:-0}" -eq 1 \]$/	:/'

# held (FIX550): a stop sent while the forked child is still a copy of the
# caller. sv_held <directory of scripts> <caller shell> <form>: a copy of
# the directory's supervise.sh (or gate-checks.sh) whose fork has one word
# more, $(held). The shell expands it in the child, before the exec, with the
# caller's signal handlers in place: held says so on a FIFO and waits there
# until the stop has been sent, so the moment is open each time. The command
# leaves a file, so a lost stop is seen by the file, not by a time.
cat > "$tmp/held.sh" << 'HELD' || fail "cannot write the held caller"
set -eu
form=$1 d=$2 sv=$3
. "$d/lib/supervise.sh"
exec 7<> "$d/go" 8<> "$d/in"
held() { echo in >&8; read -r -t 60 _x <&7 || :; }
# each signal sent is noted, and what the child waits for follows it
kill() { case "$*" in "-0 "*) ;; *) echo "sent $2" >> "$d/log"; esac; command kill "$@"; _k=$?; case "$*" in "-0 "*) ;; *) echo go >&7 ;; esac; return "$_k"; }
trap 'echo "exit $?" >> "$d/log"' EXIT
# the child says it is there, or the test build does, between its watch and its block
there() { read -r -t 60 _l <&8 || { echo "no child" >> "$d/log"; exit 9; }; }
case $form in
term | stdin3)
	trap : TERM
	exec 3< /dev/null
	[ "$form" = term ] || SV_STDIN3=1
	sv_start "$sv" --grace 1 -- /usr/bin/touch "$d/ran"
	there
	sv_term
	sv_wait
	;;
trap | window)
	# the trap runs once sv_start has returned (trap), or between its fork and its store of the
	# pid (window, where sv_held puts the TERM); its second stop finds nothing to do
	trap '_s=0; sv_stop || _s=$?; sv_stop || _s=2; exit "$_s"' TERM
	sv_start "$sv" --grace 1 -- /usr/bin/touch "$d/ran"
	there
	command kill -s TERM "$$"
	sv_wait
	;;
start)
	trap : TERM
	SUPERVISE_TEST_PARENT_HOLD=7
	export SUPERVISE_TEST_PARENT_HOLD
	sv_start "$sv" --events 8 --grace 1 -- /usr/bin/touch "$d/ran"
	there
	sv_term
	sv_wait
	;;
esac
HELD
held_n=0
sv_held() {
	held_n=$((held_n + 1))
	_hd=$rtmp/held-$held_n _hv=$tmp/supervise
	mkdir "$_hd" "$_hd/lib" && mkfifo "$_hd/go" "$_hd/in" && : > "$_hd/log" || fail "held: no directory"
	cp "$1/lib/supervise.c" "$1/lib/supervise_group.h" "$1/lib/supervise.sh" "$_hd/lib/" || fail "held: no copy"
	_hw=143
	case $3 in
	start) _hv=$tmp/supervise-test _hn=0 ;;
	gate)
		mkdir -p "$_hd/bench/core" && cp "$1/bench/core/common.sh" "$_hd/bench/core/" || fail "held: no copy"
		# the child tells the gate to stop, and waits until the stop has been sent
		sed -e 's/^\(	"\$gate_sv" .* -- "\$_gsc"\) < /\1 $(command kill -s TERM "$$"; read -r -t 60 _x <\&7 || :) < /' \
			-e 's/^gate_last() {$/kill() { command kill "$@" || :; case $1 in -0) ;; *) echo "sent $2" >> "$HELD_D\/log"; echo go >\&7 ;; esac; }\
&/' "$1/gate-checks.sh" > "$_hd/gate-checks.sh" || fail "held: sed failed"
		_hn=$(diff "$1/gate-checks.sh" "$_hd/gate-checks.sh" | grep -c '^>') || _hn=0
		[ "$_hn" -eq 2 ] || fail "held: $_hn lines of gate-checks.sh changed, not 2: the pattern no longer fits"
		printf '#!/bin/sh\n: > "%s/ran"\n' "$_hd" > "$_hd/check-a.sh" && chmod 755 "$_hd/check-a.sh" || fail "held: no check"
		;;
	*)
		_hx=2 _he=
		[ "$3" != window ] || _hx=3 _he='s/^	SV_PID=\$!$/	command kill -s TERM "$$"; SV_PID=$!/'
		sed -e "$_he" -e 's/^\(		"\$_ss_b" "\$@"\)\( .*\)\{0,1\} &$/\1 $(held)\2 \&/' "$1/lib/supervise.sh" > "$_hd/lib/supervise.sh" || fail "held: sed failed"
		_hn=$(diff "$1/lib/supervise.sh" "$_hd/lib/supervise.sh" | grep -c '^>') || _hn=0
		[ "$_hn" -eq "$_hx" ] || fail "held: $_hn lines of supervise.sh changed, not $_hx: the pattern no longer fits"
		;;
	esac
	_hs=0
	if [ "$3" = gate ]; then
		HELD_D=$_hd GATE_JOBS=1 SUPERVISE_CACHE=$tmp/cache "$2" "$_hd/gate-checks.sh" "" "" "$_hd/check-a.sh" 7<> "$_hd/go" > "$_hd/out" 2>&1 || _hs=$?
	else
		"$2" "$tmp/held.sh" "$3" "$_hd" "$_hv" > "$_hd/out" 2>&1 || _hs=$?
	fi
	held_why=
	if [ -e "$_hd/ran" ]; then
		held_why="the stop was lost: the command ran (status $_hs)"
	elif [ "$_hs" -ne "$_hw" ]; then
		held_why="status $_hs, want $_hw: $(cat "$_hd/log" "$_hd/out")"
	elif [ "$(grep -c '^sent ' "$_hd/log")" -ne 1 ]; then
		held_why="not one signal sent: $(cat "$_hd/log")"
	fi
	[ -z "$held_why" ]
}
for sh in /bin/sh /bin/bash; do
	for form in start term stdin3 trap window gate; do
		sv_held "$root/scripts" "$sh" "$form" || fail "held $form ($sh): $held_why"
	done
done
# its mutants, each in the shared sv_send or beside it: the stop is a TERM
# again, the status of a child that the stop ended is not a TERM's, and a
# collected child is found again in the fork window
held_mutant() {
	mkdir -p "$tmp/hs-$1/lib" && cp "$lib/supervise.c" "$lib/supervise_group.h" "$tmp/hs-$1/lib/" &&
		sed "$2" "$helper" > "$tmp/hs-$1/lib/supervise.sh" && cp "$root/scripts/gate-checks.sh" "$tmp/hs-$1/" &&
		mkdir -p "$tmp/hs-$1/bench/core" && cp "$root/scripts/bench/core/common.sh" "$tmp/hs-$1/bench/core/" || fail "held mutant $1: no copy"
	_hd=$(diff "$helper" "$tmp/hs-$1/lib/supervise.sh" | grep -c '^>') || _hd=0
	[ "$_hd" -eq 1 ] || fail "held mutant $1 changes $_hd lines, not 1: its pattern no longer fits supervise.sh"
	shift
	_hr=$2
	shift 2
	for form; do
		sv_held "$tmp/hs-$_hm" /bin/sh "$form" && fail "held mutant $_hm survived $form"
		case $held_why in "$_hr"*) ;; *) fail "held mutant $_hm failed $form, but not for its reason: $held_why" ;; esac
	done
	echo "check-supervise: held mutant $_hm fails $*: $_hr"
}
_hm=term-lost
held_mutant "$_hm" 's/^	kill -s PROF /	kill -s TERM /' "the stop was lost: the command ran" term stdin3 trap gate
_hm=status-155
held_mutant "$_hm" 's/^		\[ -z "\$SV_SENT" \] .* _sw_r=143$/		:/' "status 155, want 143" term stdin3 trap start
_hm=fork-kept
held_mutant "$_hm" 's/^\(		SV_STATUS=\$_sw_r\) SV_FORK=$/\1/' "status 2, want 143" window
echo "check-supervise: a stop sent before the forked child is the supervisor ends it, and the command does not run"

# cases: each process that a runner starts is added to $tmp/pids (left, below)
run() { "$tmp/runner" --pids "$tmp/pids" "$@"; }
for sh in /bin/bash /bin/sh; do
	run "$tmp/supervise-test" "$tmp/fake" "$sh" || fail "a case failed with $sh as the caller"
done
run --no-clock "$tmp/supervise" "$tmp/fake" /bin/bash || fail "a case failed against the release build"
run "$tmp/supervise-cap" "$tmp/fake" /bin/bash || fail "a case failed against the build with a watch table of 8"
run "$tmp/supervise-test" "$tmp/fake-hold" /bin/bash || fail "a case failed against the held fake"
# the shared rule's cases against the grant
mkdir "$tmp/g-test" "$tmp/g-hold" "$tmp/g-rel" "$tmp/g-san" || fail "cannot make the grants' directories"
run --grant "$rtmp/g-test" "$tmp/grant-test" "$tmp/fake" /bin/bash || fail "a case failed against the grant"
run --grant "$rtmp/g-hold" "$tmp/grant-test" "$tmp/fake-hold" /bin/bash || fail "a case failed against the grant with the held fake"
run --no-clock --grant "$rtmp/g-rel" "$tmp/grant" "$tmp/fake" /bin/bash || fail "a case failed against the grant's release build"

# sanitizer
# shellcheck disable=SC2086
{
	cc -O1 $W $SAN -DSUPERVISE_TEST -o "$tmp/supervise-san" "$src" &&
		cc -O1 $W $SAN -DSUPERVISE_TEST -o "$tmp/grant-san" "$gsrc" &&
		cc -O1 $W $SAN -o "$tmp/fake-san" "$tdir/fake.c" &&
		cc -O1 $W $SAN -o "$tmp/runner-san" "$tdir/supervise_test.c"
} > "$tmp/san.log" 2>&1 || {
	cat "$tmp/san.log" >&2
	fail "the sanitizer build failed"
}
ASAN_OPTIONS=symbolize=0:detect_leaks=0:abort_on_error=0 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
	"$tmp/runner-san" --pids "$tmp/pids" "$tmp/supervise-san" "$tmp/fake-san" /bin/bash ||
	fail "a case failed under -fsanitize=address,undefined"
ASAN_OPTIONS=symbolize=0:detect_leaks=0:abort_on_error=0 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
	"$tmp/runner-san" --pids "$tmp/pids" --grant "$rtmp/g-san" "$tmp/grant-san" "$tmp/fake-san" /bin/bash ||
	fail "a case of the grant failed under -fsanitize=address,undefined"
echo "check-supervise: the cases pass under -fsanitize=address,undefined"

# mutants: <name> <file> <case> <reason> <sed expression> [cc flags]; each
# expression must change exactly one line of the file of scripts/lib. The
# program is the grant for a name that starts with "g-", the supervisor for
# the others.
mutant() {
	_mn=$1 _mf=$2 _mc=$3 _mr=$4 _ms=$5 _mo=${6:-}
	_md=$tmp/m-$_mn _mp=supervise
	case $_mn in g-*) _mp=grant ;; esac
	mkdir "$_md" && cp "$src" "$gsrc" "$lib/supervise_group.h" "$_md/" && sed "$_ms" "$lib/$_mf" > "$_md/$_mf" ||
		fail "mutant $_mn: cannot make its copy"
	_mk=$(diff "$lib/$_mf" "$_md/$_mf" | grep -c '^>') || _mk=0
	[ "$_mk" -eq 1 ] || fail "mutant $_mn changes $_mk lines, not 1: its pattern no longer fits $_mf"
	# shellcheck disable=SC2086
	cc -O1 $W -DSUPERVISE_TEST $_mo -o "$_md/bin" "$_md/$_mp.c" > "$_md/cc.log" 2>&1 ||
		{ cat "$_md/cc.log" >&2; fail "mutant $_mn does not build"; }
	set -- "$_md/bin" "$tmp/fake" /bin/bash "$_mc"
	[ "$_mp" = supervise ] || set -- --grant "$rtmp/m-$_mn" "$@"
	_mst=0
	run "$@" > "$_md/out" 2>&1 || _mst=$?
	[ "$_mst" -ne 0 ] || { cat "$_md/out" >&2; fail "mutant $_mn survived case $_mc"; }
	grep -F "FAIL $_mc (/bin/bash): $_mr" "$_md/out" > /dev/null ||
		{ cat "$_md/out" >&2; fail "mutant $_mn failed case $_mc, but not for its reason ($_mr)"; }
	echo "check-supervise: mutant $_mn fails $_mc: $_mr"
}
mutant drop-kill supervise.c term-ignored "a member that ignores TERM was alive after kill-sent" \
	's/^		sg_group(sv_leader, SIGKILL);$/		(void)0;/'
mutant reap-early supervise.c leader-first "the leader was reaped while a member of its group was alive" \
	's/if (sv_exited && live == 0)$/if (sv_exited)/'
mutant no-forward-term supervise_group.h signal-term "TERM to the supervisor was not forwarded" \
	's/^static const int sg_forward\[\] = { SIGINT, SIGTERM, SIGHUP, SIGQUIT };$/static const int sg_forward[] = { SIGINT, SIGHUP, SIGQUIT };/'
mutant no-forward-quit supervise_group.h signal-quit "QUIT to the supervisor was not forwarded" \
	's/^static const int sg_forward\[\] = { SIGINT, SIGTERM, SIGHUP, SIGQUIT };$/static const int sg_forward[] = { SIGINT, SIGTERM, SIGHUP };/'
mutant prof-untaken supervise.c signal-prof "TERM to the supervisor was not forwarded" \
	's/^#define SV_STOP SIGPROF$/#define SV_STOP SIGUSR2/'
mutant stop-anew supervise.c stop-again "a later stop changed the first one" \
	'/^sv_signal(int sig)$/,/^}$/s/^	if (sv_phase == PH_RUN \&\& !sv_exited \&\& sv_why == 0)$/	sv_phase = PH_RUN;/'
mutant g-no-forward-quit supervise_group.h signal-quit "QUIT to the grant was not sent on" \
	's/^static const int sg_forward\[\] = { SIGINT, SIGTERM, SIGHUP, SIGQUIT };$/static const int sg_forward[] = { SIGINT, SIGTERM, SIGHUP };/'
# FIX240: the stop's TERM not sent to the group (a KILL in its place), so
# the supervisor ends with its events all as they should be: the held case,
# which reads them to their end first, refuses it by the leader's line. (A
# supervisor that never ends, as no-forward-term, would hold it for ever.)
mutant stop-kills supervise_group.h signal-term-late "the leader said nothing (it exited), want sig=TERM" \
	's/^	sg_group(pgid, sig);$/	sg_group(pgid, SIGKILL);/' -Wno-unused-parameter
mutant timeout-zero supervise.c deadline "status 0, want 124" \
	's/^\([[:space:]]*\)return 124;$/\1return 0;/'
mutant no-wnowait supervise.c leader-first "no reaped line: the leader was reaped before its group was empty" \
	's/WEXITED | WNOWAIT/WEXITED/'
# No mutant removes the SIGCHLD reset: on macOS exec keeps an ignored
# SIGCHLD ignored but clears its no-wait, so without the reset the leader
# is still left to waitid, and the case chld-ignored passes either way.
mutant no-forget supervise.c cap "the last member's exit woke nothing" \
	's/^	return sv_known\[k\] != sv_leader \&\& sv_gone\[k\]/	return 0 \&\& sv_gone[k]/' -DSV_MAXPIDS=8
mutant no-relist supervise.c untracked "group-empty came while the child of an unwatched member ran" \
	's/more |= j == nseen;/more |= 0;/' -DSV_MAXPIDS=8
# TASK221 slice 3: the caller's exit not watched, and seen but not acted
# on, each refused by its own line (review round 1, security N4); a caller
# gone already (re-parented, ppid 1) watched as launchd and run again (the
# round's "> 1"), and a caller gone between the read of its pid and the
# watch run anyway (correctness N1)
mutant no-parent-watch supervise.c parent-gone "the caller's death was not seen" \
	's/EV_SET(&ev, sv_parent, EVFILT_PROC, EV_ADD,/EV_SET(\&ev, sv_parent, EVFILT_PROC, EV_ADD | EV_DISABLE,/'
mutant parent-no-stop supervise.c parent-gone "the caller's death sent the group no TERM" \
	's/^\(						\)sv_why = 128 + SIGTERM;$/\1;/'
mutant orphan-runs supervise.c orphan "a supervisor whose caller is gone ran its command" \
	's/^	if (sv_parent <= 1)$/	if (sv_parent < 1)/'
mutant parent-race-runs supervise.c parent-race "a supervisor whose caller is gone ran its command" \
	'/the caller %d is gone, or cannot be watched/{n;s/return 125;/;/;}'
# FIX239, --stopped: a stopped leader ended at the first look, with no time
# for a CONT; one ended when the time ends though it was continued; the
# time begun at the first stop only, so a later stop is waited for without
# end; and the time on with no --stopped
mutant stopped-at-once supervise.c stopped-end "a stopped leader was ended before the --stopped time" \
	's/^		sv_arm(T_STOPPED);$/		sv_fired[T_STOPPED] = 1;/'
mutant stopped-no-look supervise.c stopped-continued "a leader continued within the --stopped time was stopped" \
	's/(sig = sv_stopped()) != 0)$/(sig = SIGSTOP) != 0)/'
mutant stopped-once supervise.c stopped-again "a leader that stopped again after a CONT was not said" \
	's/^		sv_arm(T_STOPPED);$/		{ static int once; if (once++ == 0) sv_arm(T_STOPPED); }/'
mutant stopped-always supervise.c stopped-off "a stopped leader was ended without --stopped" \
	's/^static long long sv_ms\[T_COUNT\] = { 0, 10000, 2000, 0 };$/static long long sv_ms[T_COUNT] = { 0, 10000, 2000, 1 };/'
# FIX553: whatever waitid reports taken for the end
mutant stop-is-end supervise.c stopped-off-first "a leader that was only stopped was said to have ended" \
	's/^		else if (si->si_code == CLD_EXITED || .*$/		else if (si->si_code != 0)/'
# TASK221 slice 3 round 7: a zombie taken to run, so the EPERM of a group
# whose stop's TERM ended every member before its CONT is said (the CI
# runner's t_lock_stop line)
mutant zombie-runs supervise_group.h term-race "the supervisor said something of a group whose members had all exited" \
	's/^	return kp->kp_proc.p_stat == SZOMB || (kp->kp_proc.p_flag \& P_WEXIT) != 0;$/	return 0;/' -Wno-unused-parameter
# Round 8 (review round 7, I1): the other side, a refusal from a group
# that still runs excused. eperm-live refuses both: every EPERM excused,
# and the group taken as gone at once. The first leaves sg_recheck
# uncalled, so it is built with -Wno-unused-function.
mutant eperm-excused supervise_group.h eperm-live "a refused signal to a group that runs was not said" \
	's/^	if (e == EPERM \&\& sg_recheck(pgid, desc, sizeof(desc)))$/	if (e == EPERM)/' -Wno-unused-function
mutant zombies-true supervise_group.h eperm-live "a refused signal to a group that runs was not said" \
	's/^		if (sg_left(pgid, NULL, desc, size) == 0)$/		if (sg_left(pgid, NULL, desc, size) >= 0)/'
# Round 10 (the CI runner's t_lock_stop again): every member taken as
# exiting (P_WEXIT), which eperm-live refuses as it does the two above;
# and the re-check's bound cut to its first read, which eperm-exiting
# refuses: the member that exits in the hold is read too late.
mutant wexit-live supervise_group.h eperm-live "a refused signal to a group that runs was not said" \
	's/^	return kp->kp_proc.p_stat == SZOMB || (kp->kp_proc.p_flag \& P_WEXIT) != 0;$/	return 1;/' -Wno-unused-parameter
mutant recheck-once supervise_group.h eperm-exiting "a refused signal to a group whose members had exited within the bound was said" \
	's/^	long long end = sg_now() + SG_RECHECK_MS;$/	long long end = sg_now();/'
# TASK372, both programs: a stop with no CONT; a group that cannot be listed
# (for the supervisor as before TASK372: proc_listpgrppids gives 0 then, not
# -1), and a process that cannot be read, taken to have ended
for g in "" g-; do
	mutant "${g}no-cont" supervise_group.h stopped-member "a stopped member was not continued by the stop" \
		's/^	sg_group(pgid, SIGCONT);$/	(void)0;/'
	mutant "${g}unlisted-gone" supervise_group.h unlisted "a group that cannot be listed was taken to have ended" \
		's/^	return sg_blind ? -1 : n;$/	return n;/'
	mutant "${g}unread-gone" supervise_group.h unread "a process that cannot be read was taken to have ended" \
		's/^				left++;$/				(void)0;/'
done
# and the grant: a refused signal taken for the end of the group; a member
# that outlived the KILL let go, not said, and not KILLed again; a command
# that outlived it let go; a member that outlived the KILL after the command
# did said again, and not said when only then the process table cannot be
# read; a group whose listing has all ended taken as gone at once; and a
# zombie taken to run, with which the grant never ends by itself
mutant g-eperm-gone grant.c eperm-member "a refused signal was taken for the end of the group: a member still ran" \
	's/^	sg_stop(pgid, SIGTERM);$/	if (sg_send(-pgid, SIGTERM) != 0) return;/' -Wno-unused-function
mutant g-left-freed grant.c kill-member "the units were freed while a process that outlived the KILL ran" \
	's/^	} while (group_left(pgid, W_AFTER, GRANT_TICK_MS) > 0);$/	} while (0);/'
mutant g-left-unsaid grant.c kill-member "what outlived the KILL was not said" \
	's/^	survived(pgid, left);$/	return;/'
mutant g-one-kill grant.c kill-member "a member that outlived the KILL was not KILLed again" \
	's/^		(void)sg_send(-pgid, SIGKILL);$/		(void)0;/'
mutant g-said-twice grant.c kill-leader "what outlived the KILL was said twice for one hold" \
	's/^	if (g_said > sg_blind)$/	if (0)/'
mutant g-blind-unsaid grant.c leader-unread "that the process table cannot be read was not said" \
	's/^	if (g_said > sg_blind)$/	if (g_said)/'
mutant g-leader-freed grant.c kill-leader "the program ended beside what outlived the KILL" \
	's/^		survived(pid, 1);$/		exit(0);/'
mutant g-one-listing supervise_group.h fork-late "a process forked after the listing still ran" \
	's/^			more |= j == nended;$/			more |= 0;/'
mutant g-zombie-holds supervise_group.h signal-term "a group whose processes had all ended was taken to run" \
	's/^	return kp->kp_proc.p_stat == SZOMB || (kp->kp_proc.p_flag \& P_WEXIT) != 0;$/	return 0;/' -Wno-unused-parameter
# ledger (TASK232): the line that each run leaves about itself. Every case
# has a directory and a ledger of its own. lcase <program> <test build>
# <case>: 1 with $lwhy when it fails.
utc='[0-9]\{4\}-[01][0-9]-[0-3][0-9]T[0-2][0-9]:[0-5][0-9]:[0-6][0-9]Z'
ledger_n=0
lcase() {
	ledger_n=$((ledger_n + 1))
	ld=$tmp/ledger-$ledger_n lwhy=
	mkdir "$ld" || fail "ledger: no directory"
	SUPERVISE_LEDGER=$ld/ledger
	export SUPERVISE_LEDGER
	"l_$3" "$1" "$2" || [ -n "$lwhy" ] || lwhy="it failed"
	unset SUPERVISE_LEDGER
	[ -z "$lwhy" ]
}
# lrun <want> <program> <option or -->...: a run with the status <want>, its standard error in $ld/err
lrun() {
	_lw=$1 _ls=0
	shift
	"$@" 2> "$ld/err" || _ls=$?
	[ "$_ls" -eq "$_lw" ] || { lwhy="the exit status changed: $_ls, want $_lw"; return 1; }
}
# lhas <file> <text>...: the file has these lines, each after its time, and nothing else
lhas() {
	_lf=$1
	shift
	[ -f "$_lf" ] || { lwhy="there is no ledger"; return 1; }
	[ "$(wc -l < "$_lf")" -eq $# ] || { lwhy="$(wc -l < "$_lf" | tr -d ' ') lines, want $#: $(cat "$_lf")"; return 1; }
	for _lt; do
		grep -qx "$utc $_lt" "$_lf" || { lwhy="no line \"<utc> $_lt\": $(cat "$_lf")"; return 1; }
	done
}
# lquiet: nothing on standard error; lsaid: one line there, the supervisor's own, that names no path
lquiet() { [ ! -s "$ld/err" ] || { lwhy="it said: $(cat "$ld/err")"; return 1; }; }
lsaid() {
	[ "$(grep -c '^supervise: sh: cannot write the run ledger: ' "$ld/err")" -eq 1 ] && [ "$(wc -l < "$ld/err")" -eq 1 ] &&
		! grep -qF "$tmp" "$ld/err" || { lwhy="not one line of its own, or one with a path: $(cat "$ld/err")"; return 1; }
}
three='exit 3'
l_line() { lrun 3 "$1" --name gate-a -- /bin/sh -c "$three" && lrun 0 "$1" -- /usr/bin/true && lquiet && lhas "$ld/ledger" "gate-a ok" "unnamed ok" &&
	{ case $(ls -l "$ld/ledger") in -rw-------*) ;; *) lwhy="its mode is $(ls -l "$ld/ledger")"; return 1 ;; esac; }; }
# with no SUPERVISE_LEDGER, or an empty one, the file is beside the program; /dev/null is no ledger
l_beside() {
	mkdir "$ld/bin" && cp "$1" "$ld/bin/sv" && ln -s bin "$ld/link" || return 1
	(unset SUPERVISE_LEDGER && "$ld/link/sv" --name one -- /usr/bin/true) && SUPERVISE_LEDGER='' "$ld/bin/sv" --name two -- /usr/bin/true &&
		SUPERVISE_LEDGER=/dev/null "$ld/bin/sv" -- /usr/bin/true && [ ! -e "$ld/ledger" ] && lhas "$ld/bin/supervise-ledger" "one ok" "two ok"
}
# no command was started: the usage, a label that is refused, a command that is not there
l_nothing() {
	lrun 125 "$1" --nothing 1 -- /usr/bin/true && lrun 125 "$1" --name "a b" -- /usr/bin/true && lrun 125 "$1" -- /no/such/program || return 1
	[ ! -e "$ld/ledger" ] || { lwhy="a run that started nothing left a line: $(cat "$ld/ledger")"; return 1; }
}
# the anomalies, each staged by a fault of the test build
l_order() { SUPERVISE_TEST_FAULT=order lrun 0 "$2" -- /usr/bin/true && lhas "$ld/ledger" "unnamed anomaly:order"; }
l_status() { SUPERVISE_TEST_FAULT=status lrun 1 "$2" -- /usr/bin/true && lhas "$ld/ledger" "unnamed anomaly:status"; }
# a member that waits at a FIFO is left at the reap; it ends when the FIFO has a writer
l_left() {
	mkfifo "$ld/hold" && SUPERVISE_TEST_FAULT=left lrun 0 "$2" -- /bin/sh -c '(: < "$1") > /dev/null 2>&1 & exit 0' sh "$ld/hold"
	{ : > "$ld/hold"; } &
	wait "$!"
	[ -z "$lwhy" ] && lhas "$ld/ledger" "unnamed anomaly:left"
}
# two stops, and a signal to a member that left the group, in the runner's cases
l_runner() {
	SUPERVISE_TEST_FAULT=$1 run "$2" "$tmp/fake" /bin/bash "$3" > "$ld/out" 2>&1
	[ -s "$ld/ledger" ] || { lwhy="no line: $(cat "$ld/out")"; return 1; }
}
l_stops() { l_runner stops "$2" term-trap && lhas "$ld/ledger" "unnamed anomaly:order"; }
l_escaped() { l_runner escaped "$2" escaped && lhas "$ld/ledger" "unnamed anomaly:escaped"; }
# a ledger that cannot be written: the status stays, nothing waits, one line is said and the target is as it was
l_link() { : > "$ld/target" && ln -s target "$ld/ledger" && lrun 3 "$1" -- /bin/sh -c "$three" && lsaid && [ ! -s "$ld/target" ]; }
l_folder() { mkdir "$ld/ledger" && lrun 3 "$1" -- /bin/sh -c "$three" && lsaid; }
l_hardlink() { : > "$ld/target" && ln "$ld/target" "$ld/ledger" && lrun 3 "$1" -- /bin/sh -c "$three" && lsaid && [ ! -s "$ld/target" ]; }
l_fifo() {
	mkfifo "$ld/ledger" && lrun 3 "$1" -- /bin/sh -c "$three" && lsaid || return 1
	# and with a reader there
	exec 9<> "$ld/ledger"
	lrun 3 "$1" -- /bin/sh -c "$three" && lsaid
	_lm=$?
	exec 9>&-
	return "$_lm"
}
l_readonly() { : > "$ld/ledger" && chmod 400 "$ld/ledger" && lrun 3 "$1" -- /bin/sh -c "$three" && lsaid && [ ! -s "$ld/ledger" ]; }
l_nodir() { SUPERVISE_LEDGER=$ld/none/ledger lrun 3 "$1" -- /bin/sh -c "$three" && lsaid; }
l_relative() { (cd "$ld" && SUPERVISE_LEDGER=ledger lrun 3 "$1" -- /bin/sh -c "$three" && lsaid && [ ! -e ledger ]) || { lwhy="a relative name: $(cat "$ld/err")"; return 1; }; }
# an anomaly that cannot be written is in the line that is said
l_lost() {
	mkdir "$ld/ledger" && SUPERVISE_TEST_FAULT=status lrun 1 "$2" -- /usr/bin/true || return 1
	grep -qx "supervise: true: cannot write the run ledger (anomaly:status): .*" "$ld/err" || { lwhy="the anomaly is lost: $(cat "$ld/err")"; return 1; }
}
# a caller that lets no file grow: the write gives an error, and no signal ends the supervisor
l_fsize() {
	: > "$ld/ledger" && mkfifo "$ld/said" || return 1
	cat < "$ld/said" > "$ld/err" &
	_ls=0
	(ulimit -f 0 && exec "$1" -- /bin/sh -c "$three") 2> "$ld/said" || _ls=$?
	wait "$!"
	[ "$_ls" -eq 3 ] || { lwhy="the exit status changed: $_ls, want 3"; return 1; }
	lsaid && [ ! -s "$ld/ledger" ]
}
# the bound, 4 MiB: an "ok" that just fits goes in, the next one does not, an anomaly still does, up to 64 KiB more
l_full() {
	_lo=$((4 * 1024 * 1024)) _ll=$((20 + 1 + 7 + 1 + 2 + 1)) _la=$((20 + 1 + 7 + 1 + 14 + 1))
	lsize() { [ "$(wc -c < "$ld/ledger" | tr -d ' ')" -eq "$1" ] || { lwhy="$2: $(wc -c < "$ld/ledger" | tr -d ' ') bytes, want $1"; return 1; }; }
	lfill() { dd if=/dev/zero of="$ld/ledger" bs="$1" count=1 2> /dev/null; }
	lfill "$((_lo - _ll))" && lrun 3 "$1" -- /bin/sh -c "$three" && lquiet && lsize "$_lo" "an ok that fits" &&
		lrun 3 "$1" -- /bin/sh -c "$three" && lquiet && lsize "$_lo" "an ok past the bound" &&
		SUPERVISE_TEST_FAULT=status lrun 1 "$2" -- /usr/bin/true && lsize "$((_lo + _la))" "an anomaly past the bound of ok" &&
		lfill "$((_lo + 65536 - _la + 1))" && SUPERVISE_TEST_FAULT=status lrun 1 "$2" -- /usr/bin/true && lquiet &&
		lsize "$((_lo + 65536 - _la + 1))" "an anomaly past the last bound"
}
# 40 runs that end together: a member of none waits, and each line is whole
l_many() {
	mkfifo "$ld/go" || return 1
	_li=0 _lp=
	while [ "$_li" -lt 40 ]; do
		"$1" --name "run-$_li" -- /bin/sh -c ': < "$1"' sh "$ld/go" &
		_lp="$_lp $!" _li=$((_li + 1))
	done
	exec 9<> "$ld/go"
	for _lj in $_lp; do wait "$_lj" || lwhy="a run gave $?"; done
	exec 9>&-
	set --
	while [ "$_li" -gt 0 ]; do _li=$((_li - 1)) && set -- "$@" "run-$_li ok"; done
	[ -z "$lwhy" ] && lhas "$ld/ledger" "$@"
}
ledger_all="line beside nothing order stops status left escaped link folder hardlink fifo readonly nodir relative lost fsize full many"
for c in $ledger_all; do
	lcase "$tmp/supervise" "$tmp/supervise-test" "$c" || fail "ledger case $c: $lwhy"
done
echo "check-supervise: the ledger's cases pass:" $ledger_all
# the runners' cases above wrote beside their program: a stop of each kind,
# a KILL that a member outlived (126) among them, is no anomaly
grep -v "^$utc [a-z-]* ok\$" "$tmp/supervise-ledger" >&2 && fail "a run of the cases above left a line that is no ok (above)"
_ln=$(wc -l < "$tmp/supervise-ledger" | tr -d ' ')
[ "$_ln" -ge 150 ] || fail "the cases above left only $_ln lines"
echo "check-supervise: the $_ln runs of the cases above each left an ok"
# lmutant <name> <case> <reason> <sed expression>: one line of supervise.c, the test build for both programs
lmutant() {
	mkdir "$tmp/lm-$1" && cp "$lib/supervise_group.h" "$tmp/lm-$1/" && sed "$4" "$src" > "$tmp/lm-$1/supervise.c" || fail "ledger mutant $1: no copy"
	_lk=$(diff "$src" "$tmp/lm-$1/supervise.c" | grep -c '^>') || _lk=0
	[ "$_lk" -eq 1 ] || fail "ledger mutant $1 changes $_lk lines, not 1: its pattern no longer fits supervise.c"
	# shellcheck disable=SC2086
	cc -O1 $W -Wno-unused-variable -Wno-unused-but-set-variable -Wno-unused-parameter -DSUPERVISE_TEST -o "$tmp/lm-$1/bin" "$tmp/lm-$1/supervise.c" > "$tmp/lm-$1/cc.log" 2>&1 ||
		{ cat "$tmp/lm-$1/cc.log" >&2; fail "ledger mutant $1 does not build"; }
	lcase "$tmp/lm-$1/bin" "$tmp/lm-$1/bin" "$2" && fail "ledger mutant $1 survived case $2"
	case $lwhy in "$3"*) ;; *) fail "ledger mutant $1 failed case $2, but not for its reason: $lwhy" ;; esac
	echo "check-supervise: ledger mutant $1 fails $2: $3"
}
lmutant write-counts link "the exit status changed: 125, want 3" 's/^		(void)sv_ledger(sv_verdict(st));$/		if (sv_ledger(sv_verdict(st)) < 0) st = 125;/'
lmutant xfsz-kills fsize "the exit status changed: 153, want 3" 's/^	signal(SIGXFSZ, SIG_IGN);$//'
lmutant follows-link link "not one line of its own" 's/ | O_NOFOLLOW | / | /'
lmutant no-order order 'no line "<utc> unnamed anomaly:order"' 's/^	if (sv_disorder || .*$/	if (0)/'
lmutant any-order stops 'no line "<utc> unnamed anomaly:order"' 's/^			sv_disorder |= (sv_order\[i\]\.after .*$//'
lmutant no-status status 'no line "<utc> unnamed anomaly:status"' 's/^	if (st != (sv_at == AT_LEFT .*$/	if (0)/'
lmutant no-left left 'no line "<utc> unnamed anomaly:left"' 's/^	sv_remained = sg_left(.*$//'
lmutant no-escaped escaped 'no line "<utc> unnamed anomaly:escaped"' 's/^	sv_astray |= to != -sv_leader;$//'
lmutant relative-taken relative "a relative name: " 's/^	else if (env\[0\] != .*$/	else if (0)/'
lmutant anomaly-lost lost "the anomaly is lost: " 's/^		sv_say("cannot write the run ledger%s.*$/		sv_say("cannot write the run ledger: %s", why);/'
lmutant no-bound full "an ok past the bound: " 's/^	if (why == NULL && st.st_size + len <= most)$/	if (why == NULL)/'
# guard: a stop of a group id of 0 or 1 or of the caller's own group signals
# nothing. kill(2) is a stand-in here, so what drops the guard signals
# nothing either; that the header calls the stand-in is shown first, with
# another group and the signal 0, and no other id is tried when it does not.
cat > "$tmp/guard.c" << 'EOC'
#include <signal.h>
#include <stdio.h>
#include <sys/types.h>
static int calls;
static int
no_kill(pid_t to, int sig)
{
	(void)sig;
	printf(" %s", to == 0 ? "0" : to == -1 ? "every process" : to == -7 ? "the group 7" : "its own group");
	calls++;
	return 0;
}
#define kill no_kill
#define SG_SAY printf
#define SG_EMIT printf
#include "supervise_group.h"
int
main(void)
{
	printf("signalled");
	sg_group(7, 0);
	if (calls != 1)
	{
		printf(" with something other than kill\n");
		return 2;
	}
	sg_stop(0, SIGTERM);
	sg_stop(1, SIGTERM);
	sg_stop(getpgrp(), SIGTERM);
	printf("\n");
	return calls != 1;
}
EOC
# guarded <directory of supervise_group.h>: builds and runs it
guarded() {
	# shellcheck disable=SC2086
	cc -O1 $W -Wno-unused-function -Wno-unused-const-variable -I "$1" -o "$tmp/guard" "$tmp/guard.c" > "$tmp/guard.log" 2>&1 ||
		{ cat "$tmp/guard.log" >&2; fail "the guard's program does not build"; }
	"$tmp/guard" > "$tmp/guard.out"
}
guarded "$lib" || { cat "$tmp/guard.out" >&2; fail "a stop of a group id of 0, 1 or its own signalled something"; }
for g in 'pgid <= 1' 'pgid == getpgrp()'; do
	mkdir -p "$tmp/m-guard" && sed "s/^	if ($g || /	if (/;s/ || $g || sg_send/ || sg_send/" "$lib/supervise_group.h" > "$tmp/m-guard/supervise_group.h" ||
		fail "guard mutant $g: cannot make its copy"
	_gk=$(diff "$lib/supervise_group.h" "$tmp/m-guard/supervise_group.h" | grep -c '^>') || _gk=0
	[ "$_gk" -eq 1 ] || fail "guard mutant $g changes $_gk lines, not 1: its pattern no longer fits supervise_group.h"
	_gs=0
	guarded "$tmp/m-guard" || _gs=$?
	[ "$_gs" -eq 1 ] || { cat "$tmp/guard.out" >&2; fail "guard mutant $g gave $_gs, not 1"; }
	echo "check-supervise: with no \"$g\" a stop would have $(cat "$tmp/guard.out")"
done
# ends (FIX553): the first look sees nothing, so the end is read at the exit
# event and again by the reap, and each of the two is told of $ENDS first.
cat > "$tmp/ends.c" << 'EOC'
#include <sys/wait.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static int told[2];
static int
a_wait(idtype_t type, id_t id, siginfo_t *si, int options)
{
	const char *kind = getenv("ENDS");
	int r;

	if ((options & WEXITED) && (options & WNOHANG))
	{
		memset(si, 0, sizeof(*si));
		return 0;
	}
	if ((options & WEXITED) && strcmp(kind, "dumped") != 0 && told[(options & WNOWAIT) == 0]++ == 0)
	{
		si->si_pid = (pid_t)id;
		si->si_code = strcmp(kind, "stopped") == 0 ? CLD_STOPPED : CLD_CONTINUED;
		si->si_status = strcmp(kind, "stopped") == 0 ? SIGSTOP : SIGCONT;
		return 0;
	}
	r = waitid(type, id, si, options);
	if (strcmp(kind, "dumped") == 0 && si->si_code == CLD_KILLED)
	{
		si->si_code = CLD_DUMPED;
	}
	return r;
}
static void __attribute__((destructor))
at_end(void)
{
	siginfo_t si;

	printf("told at the event %d, at the reap %d; %s\n", told[0] > 0, told[1] > 0,
		waitid(P_ALL, 0, &si, WEXITED | WNOHANG) < 0 ? "reaped" : "not reaped");
}
#define waitid a_wait
#include "supervise.c"
EOC
# ends <directory of supervise.c> <kind> <told: 0 or 1> <status> <command>: 1 with $ewhy when it fails
ends() {
	# shellcheck disable=SC2086
	cc -O1 $W -I "$1" -o "$tmp/ends" "$tmp/ends.c" > "$tmp/ends.log" 2>&1 || { cat "$tmp/ends.log" >&2; fail "the program of ends does not build"; }
	_es=0
	ENDS=$2 SUPERVISE_LEDGER=/dev/null "$tmp/ends" --events 3 -- /bin/sh -c "$5" 3> "$tmp/ends.ev" > "$tmp/ends.out" || _es=$?
	ewhy="status $_es, $(sed 1d "$tmp/ends.ev" | tr '\n' ',') $(cat "$tmp/ends.out")"
	[ "$ewhy" = "status $4, exited status=$4,group-empty,reaped status=$4, told at the event $3, at the reap $3; reaped" ]
}
for k in stopped continued; do ends "$lib" "$k" 1 3 'exit 3' || fail "ends: a report of \"$k\" was taken for the end: $ewhy"; done
ends "$lib" dumped 0 137 'kill -KILL $$' || fail "ends: a core dump: $ewhy"
echo "check-supervise: a stop or a continue reported at the exit event or at the reap is no end, and a core dump is one"
# emutant <name> <reason> <sed expression>
emutant() {
	mkdir "$tmp/em-$1" && cp "$lib/supervise_group.h" "$tmp/em-$1/" && sed "$3" "$src" > "$tmp/em-$1/supervise.c" || fail "ends mutant $1: no copy"
	[ "$(diff "$src" "$tmp/em-$1/supervise.c" | grep -c '^>')" = 1 ] || fail "ends mutant $1 does not change one line: its pattern no longer fits supervise.c"
	ends "$tmp/em-$1" stopped 1 3 'exit 3' && fail "ends mutant $1 survived"
	case $ewhy in *"$2"*) ;; *) fail "ends mutant $1 failed, but not for its reason: $ewhy" ;; esac
	echo "check-supervise: ends mutant $1 fails: $ewhy"
}
emutant event-any "status 145, exited status=145," 's/^	int ended = sv_ended(&si, WEXITED | WNOWAIT | options);$/	int ended = waitid(P_PID, (id_t)sv_leader, \&si, WEXITED | WNOWAIT | options) < 0 ? -1 : si.si_code != 0;/'
emutant reap-any "; not reaped" 's/^	if (sv_ended(&si, WEXITED) < 0)$/	if (waitid(P_PID, (id_t)sv_leader, \&si, WEXITED) < 0)/'
# The fake's mutant (FIX225): the handlers and the channel set after the
# hello, not before. It moves one line of a copy of fake.c, built as the
# held fake, and int-ignored must refuse it with the line the merge gate
# saw: the leader, signalled once its hello was read, said nothing.
_fr="the leader said nothing (it exited), want sig=TERM"
sed '/^	arm(sp\[0\]);$/{h;d;};/^	tell(\&mh, sp);$/G' "$tdir/fake.c" > "$tmp/fm-late-arm.c" || fail "fake mutant late-arm: sed failed"
_fa=$(diff "$tdir/fake.c" "$tmp/fm-late-arm.c" | grep -c '^>') || _fa=0
_fd=$(diff "$tdir/fake.c" "$tmp/fm-late-arm.c" | grep -c '^<') || _fd=0
[ "$_fa" -eq 1 ] && [ "$_fd" -eq 1 ] ||
	fail "fake mutant late-arm moves $_fa/$_fd lines, not 1: its pattern no longer fits fake.c"
# shellcheck disable=SC2086
cc -O1 $W -DFAKE_HOLD -o "$tmp/fm-late-arm" "$tmp/fm-late-arm.c" > "$tmp/fm-late-arm.cc" 2>&1 ||
	{ cat "$tmp/fm-late-arm.cc" >&2; fail "fake mutant late-arm does not build"; }
_fst=0
run "$tmp/supervise-test" "$tmp/fm-late-arm" /bin/bash int-ignored > "$tmp/fm-late-arm.out" 2>&1 || _fst=$?
[ "$_fst" -ne 0 ] || { cat "$tmp/fm-late-arm.out" >&2; fail "fake mutant late-arm survived case int-ignored"; }
grep -F "FAIL int-ignored (/bin/bash): $_fr" "$tmp/fm-late-arm.out" > /dev/null ||
	{ cat "$tmp/fm-late-arm.out" >&2; fail "fake mutant late-arm failed case int-ignored, but not for its reason ($_fr)"; }
echo "check-supervise: fake mutant late-arm fails int-ignored: $_fr"

# left: no process that a runner started is left, each known by its pid and
# its start time. That this can fail is shown first, with a runner that
# KILLs no process at the end of a case that failed, and the grant that a
# zombie holds, which nothing else ends: --left says that one, and ends it.
sed 's/^			(void)kill(r->pr\[i\]\.pid, SIGKILL);$/			(void)0;/' "$tdir/supervise_test.c" > "$tmp/leaves.c" || fail "the runner that leaves: sed failed"
_lk=$(diff "$tdir/supervise_test.c" "$tmp/leaves.c" | grep -c '^>') || _lk=0
[ "$_lk" -eq 1 ] || fail "the runner that leaves changes $_lk lines, not 1: its pattern no longer fits supervise_test.c"
# shellcheck disable=SC2086
cc -O1 $W -o "$tmp/leaves" "$tmp/leaves.c" > "$tmp/leaves.cc" 2>&1 || { cat "$tmp/leaves.cc" >&2; fail "the runner that leaves does not build"; }
"$tmp/leaves" --pids "$tmp/pids" --bound 1 --grant "$rtmp/m-g-zombie-holds" "$tmp/m-g-zombie-holds/bin" "$tmp/fake" /bin/bash signal-term > "$tmp/leaves.out" 2>&1 &&
	{ cat "$tmp/leaves.out" >&2; fail "the runner that leaves passed a mutant"; }
"$tmp/runner" --bound 1 --left "$tmp/pids" > "$tmp/left.out" && { cat "$tmp/leaves.out" "$tmp/left.out" >&2; fail "a process that a case left was not found"; }
[ "$(grep -c '^left: the process [0-9]* still runs$' "$tmp/left.out")" -eq 1 ] && [ "$(wc -l < "$tmp/left.out")" -eq 1 ] ||
	{ cat "$tmp/left.out" >&2; fail "not one process left, but these"; }
echo "check-supervise: a process that a case leaves is found and ended"
"$tmp/runner" --bound 10 --left "$tmp/pids" > "$tmp/left.out" || { cat "$tmp/left.out" >&2; fail "the cases left a process running"; }
sed 's/^/check-supervise: /' "$tmp/left.out"

# shape: no wait on time in the cases. The words are put together so that
# this line does not match itself.
s1=sle s2=ep
pat="(^|[^A-Za-z_])(u|nano)?$s1$s2 *\\(|(^|[^A-Za-z_])$s1$s2 +[0-9]|(^|[^A-Za-z_./-])(/bin/)?p""s +-|/bin/p""s([^A-Za-z]|$)"
if grep -nE "$pat" "$tdir/supervise_test.c" "$tdir/fake.c" "$0"; then
	fail "a test waits on time or polls ps (above)"
fi

echo "check-supervise: ok ($((SECONDS - start)) s)" && _ok=1
