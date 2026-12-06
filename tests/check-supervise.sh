#!/bin/bash
# tests/check-supervise.sh -- the harness's native process supervisor
# (TASK218): scripts/lib/supervise.c and its build helper
# scripts/lib/supervise.sh. bash 3.2; needs cc and nothing else.
#
# The parts, in order:
#
#   builds    supervise.c, its test build (-DSUPERVISE_TEST, the test clock),
#             the test build with a watch table of 8 (-DSV_MAXPIDS=8), the
#             two test programs and the held fake (-DFAKE_HOLD) build clean
#             with -Wall -Wextra -Werror.
#   helper    sv_path builds the binary on first use into the tool cache
#             (SUPERVISE_CACHE here, a scratch directory), keyed by the
#             source's hash; a second call builds nothing, and a source that
#             does not build is a failure with no path printed.
#   refusals  a parent of the cache writable by others (refused unless
#             sticky), an allow ACL on the cache or the binary (refused),
#             and a cache named through a symbolic link (the path printed
#             is the physical one); then two one-line mutants of a copy of
#             supervise.sh, each failing its own case.
#   cases     tests/supervise/supervise_test.c runs every case against the
#             test build, with /bin/bash (3.2) and then /bin/sh as the
#             caller shell, the cases that need no test clock against the
#             release build, every case against the table of 8, and every
#             case against the held fake (FIX225), which stops just after
#             each hello until the runner writes to it again or closes it, so a
#             signal sent in that window finds the fake as a loaded host
#             could leave it: the hello must mean the fake is ready.
#   sanitizer the same cases built with -fsanitize=address,undefined.
#   mutants   seventeen one-line changes to a copy of supervise.c, each built
#             as the test build (no-forget and no-relist with the table of
#             8): each must fail its own case, for its own reason (the
#             runner's FAIL line names both). Then one line of a copy of
#             fake.c moved, built as the held fake: late-arm, which sets
#             the handlers after the hello, must fail int-ignored.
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
start=$SECONDS
root=$(cd "$(dirname "$0")/.." && pwd -P) || exit 1
src=$root/scripts/lib/supervise.c
helper=$root/scripts/lib/supervise.sh
tdir=$root/tests/supervise

fail() {
	echo "check-supervise: FAIL: $*" >&2
	exit 1
}

command -v cc > /dev/null 2>&1 || fail "cc is not on PATH"
for f in "$src" "$helper" "$tdir/supervise_test.c" "$tdir/fake.c"; do
	[ -f "$f" ] || fail "${f#"$root"/} is missing"
done
tmp=$(mktemp -d "${TMPDIR:-/tmp}/check-supervise.XXXXXX") || fail "cannot make a temporary directory"
trap 'rm -rf "${tmp:?}"' EXIT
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
	# a source that does not build: the helper's copy beside a broken one
	mkdir -p "$tmp/broken" || exit 1
	cp "$helper" "$tmp/broken/supervise.sh" || exit 1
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
	SV_SRC_DIR=$root/scripts/lib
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

# cases
for sh in /bin/bash /bin/sh; do
	"$tmp/runner" "$tmp/supervise-test" "$tmp/fake" "$sh" || fail "a case failed with $sh as the caller"
done
"$tmp/runner" --no-clock "$tmp/supervise" "$tmp/fake" /bin/bash || fail "a case failed against the release build"
"$tmp/runner" "$tmp/supervise-cap" "$tmp/fake" /bin/bash || fail "a case failed against the build with a watch table of 8"
"$tmp/runner" "$tmp/supervise-test" "$tmp/fake-hold" /bin/bash || fail "a case failed against the held fake"

# ledger (TASK232): every run that was spawned appends one line to the run
# ledger, "<utc> <label> ok" or "<utc> <label> anomaly:<kind>", through one
# O_APPEND write; the path is SUPERVISE_LEDGER, else supervise-ledger beside
# the binary (the tool cache's directory, for the cached one). A failed write
# says one supervise: line and never changes the exit status. The cases run
# against a build, and print "FAIL <case>: <why>" for each one that fails.
lre='^[0-9]{4}-[0-9]{2}-[0-9]{2}T[0-9]{2}:[0-9]{2}:[0-9]{2}Z '
# _escaped_real <build> <dir>: the escaped case with no fault switch. The
# member and this case talk through two FIFOs, the events come through a
# third, and the timers are bytes on the test clock; no step waits on time,
# and each read is bounded (read -t 20) only so that a broken build cannot
# hang the check. Prints "FAIL escaped-real: <why>" and returns 1 when it
# fails.
_escaped_real() (
	_b=$1 _e=$2/escr
	mkdir "${_e:?}" && mkfifo "${_e:?}/clk" "${_e:?}/go" "${_e:?}/said" "${_e:?}/ev" ||
		{ echo "FAIL escaped-real: no setup"; exit 1; }
	exec 7<> "${_e:?}/clk" 5<> "${_e:?}/go" 6<> "${_e:?}/said" 4<> "${_e:?}/ev" ||
		{ echo "FAIL escaped-real: no FIFOs"; exit 1; }
	# the member: its own group, says out; on go, back into the leader's group, says back
	printf '%s\n' '$| = 1;' \
		'open(my $s, ">", "$ARGV[0]/said") or die; open(my $g, "<", "$ARGV[0]/go") or die;' \
		'select((select($s), $| = 1)[0]);' \
		'setpgrp(0, 0) or die "setpgrp: $!"; print $s "out\n";' \
		'defined(<$g>) or exit 1;' \
		'setpgrp(0, getppid()) or die "setpgrp back: $!"; print $s "back\n";' \
		'<$g>;' > "${_e:?}/esc.pl"
	SUPERVISE_TEST_CLOCK_FD=7 SUPERVISE_LEDGER=$_e/ledger "$_b" --name escreal --timeout 1 --events 8 -- \
		/bin/sh -c 'trap "" TERM; /usr/bin/perl "$0/esc.pl" "$0" & wait' "$_e" 8>&4 4>&- 5>&- 6>&- 2> "$_e/err" &
	_p=$!
	_why= _seen=
	if ! read -t 20 -r _l <&6 || [ "$_l" != out ]; then
		_why="the member never left the group"
	else
		printf D >&7
		while read -t 20 -r _l <&4; do
			_seen="$_seen$_l|"
			case $_l in term-sent*) break ;; esac
		done
		case $_seen in
		*term-sent*) ;;
		*) _why="no term-sent after the deadline" ;;
		esac
		case $_seen in
		*'escaped pid='*) ;;
		*) [ -n "$_why" ] || _why="the member was not named escaped" ;;
		esac
		if [ -z "$_why" ]; then
			printf 'go\n' >&5
			{ read -t 20 -r _l <&6 && [ "$_l" = back ]; } || _why="the member did not come back to the group"
		fi
	fi
	printf GA >&7
	wait "$_p"
	if [ -n "$_why" ]; then
		echo "FAIL escaped-real: $_why: $_seen $(tr '\n' '|' < "$_e/err")"
		exit 1
	fi
	if [ "$(wc -l < "$_e/ledger" | tr -d ' ')" != 1 ] || ! grep -Eq "${lre}escreal anomaly:escaped\$" "$_e/ledger"; then
		echo "FAIL escaped-real: the ledger is not one 'escreal anomaly:escaped' line: $(tr '\n' '|' < "$_e/ledger")"
		exit 1
	fi
)
ledger_cases() {
	_b=$1
	_d=$(mktemp -d "$tmp/led.XXXXXX") || { echo "FAIL setup: no directory"; return 1; }
	_bad=0
	# one case's whole ledger must be exactly <label> <verdict>
	_only() { # <case> <file> <label> <verdict>
		if [ ! -f "$2" ] || [ "$(wc -l < "$2" | tr -d ' ')" != 1 ] || ! grep -Eq "${lre}$3 $4\$" "$2"; then
			echo "FAIL $1: the ledger is not one '$3 $4' line: $([ -f "$2" ] && tr '\n' '|' < "$2")"
			_bad=1
		fi
	}
	_st=0
	SUPERVISE_LEDGER=$_d/ok "$_b" --name okcase -- /usr/bin/true 2> "$_d/ok.err" || _st=$?
	[ "$_st" -eq 0 ] || { echo "FAIL ok: status $_st"; _bad=1; }
	_only ok "$_d/ok" okcase ok
	_m=$(stat -f %Lp "$_d/ok" 2> /dev/null)
	[ "$_m" = 600 ] || { echo "FAIL mode: the ledger is mode '$_m', not 600"; _bad=1; }
	_st=0
	SUPERVISE_LEDGER=$_d/st3 "$_b" --name st3case -- /bin/sh -c 'exit 3' 2> /dev/null || _st=$?
	[ "$_st" -eq 3 ] || { echo "FAIL ok-status: status $_st, want 3"; _bad=1; }
	_only ok-status "$_d/st3" st3case ok
	SUPERVISE_LEDGER=$_d/un "$_b" -- /usr/bin/true 2> /dev/null
	_only unnamed "$_d/un" unnamed ok
	SUPERVISE_LEDGER=$_d/san "$_b" --name 'a:b@c+d' -- /usr/bin/true 2> /dev/null
	_only sanitized "$_d/san" 'a_b_c_d' ok
	_st=0
	SUPERVISE_TEST_FAULT=status SUPERVISE_LEDGER=$_d/flt "$_b" --name faultcase -- /bin/sh -c 'exit 3' 2> /dev/null || _st=$?
	[ "$_st" -eq 3 ] || { echo "FAIL anomaly-status: the fault changed the exit status to $_st"; _bad=1; }
	_only anomaly-status "$_d/flt" faultcase anomaly:status
	# the other two kinds, through the same test-only switch: the order of the events, a named member signalled
	SUPERVISE_TEST_FAULT=order SUPERVISE_LEDGER=$_d/ord "$_b" --name ordercase -- /usr/bin/true 2> /dev/null
	_only anomaly-order "$_d/ord" ordercase anomaly:order
	SUPERVISE_TEST_FAULT=escaped SUPERVISE_LEDGER=$_d/esc "$_b" --name esccase -- /usr/bin/true 2> /dev/null
	_only anomaly-escaped "$_d/esc" esccase anomaly:escaped
	SUPERVISE_LEDGER=$_d/left "$tmp/runner" "$_b" "$tmp/fake" /bin/bash stuck > "$_d/left.out" 2>&1 ||
		{ echo "FAIL anomaly-left: the stuck case failed: $(tail -n 2 "$_d/left.out" | tr '\n' '|')"; _bad=1; }
	_only anomaly-left "$_d/left" stuck-case anomaly:left
	# concurrent runs: no line is torn or lost
	_i=0
	while [ "$_i" -lt 24 ]; do
		SUPERVISE_LEDGER=$_d/conc "$_b" --name "conc$_i" -- /usr/bin/true 2> /dev/null &
		_i=$((_i + 1))
	done
	wait
	_n=$(wc -l < "$_d/conc" 2> /dev/null | tr -d ' ')
	_g=$(grep -Ec "${lre}conc[0-9]+ ok\$" "$_d/conc" 2> /dev/null)
	_u=$(awk '{print $2}' "$_d/conc" 2> /dev/null | sort -u | wc -l | tr -d ' ')
	{ [ "$_n" = 24 ] && [ "$_g" = 24 ] && [ "$_u" = 24 ]; } || { echo "FAIL concurrent: $_n lines, $_g whole, $_u labels, want 24 each"; _bad=1; }
	# the default path: supervise-ledger beside the binary
	mkdir -p "$_d/bin" && cp "$_b" "$_d/bin/supervise" || { echo "FAIL setup: no copy"; return 1; }
	env -u SUPERVISE_LEDGER "$_d/bin/supervise" --name dflt -- /usr/bin/true 2> /dev/null
	_only default-path "$_d/bin/supervise-ledger" dflt ok
	# a failed write: one supervise: line, the command's own status
	_st=0
	SUPERVISE_LEDGER=$_d/nodir/ledger "$_b" --name nowrite -- /bin/sh -c 'exit 3' 2> "$_d/nw.err" || _st=$?
	[ "$_st" -eq 3 ] || { echo "FAIL write-fails: the exit status is $_st, want 3"; _bad=1; }
	[ "$(grep -c '^supervise: ' "$_d/nw.err")" = 1 ] && [ "$(grep -vc '^supervise: ' "$_d/nw.err")" = 0 ] ||
		{ echo "FAIL write-fails: stderr is not one supervise: line: $(tr '\n' '|' < "$_d/nw.err")"; _bad=1; }
	# a symbolic link where the ledger should be is refused, the target untouched
	ln -s "$_d/target" "$_d/link"
	_st=0
	SUPERVISE_LEDGER=$_d/link "$_b" --name linked -- /bin/sh -c 'exit 3' 2> "$_d/ln.err" || _st=$?
	[ "$_st" -eq 3 ] && [ ! -e "$_d/target" ] && [ "$(grep -c '^supervise: ' "$_d/ln.err")" = 1 ] ||
		{ echo "FAIL symlink: status $_st, target made: $([ -e "$_d/target" ] && echo yes || echo no), stderr: $(tr '\n' '|' < "$_d/ln.err")"; _bad=1; }
	# a command that exits 126 by itself is its own status, not a fatal run
	_st=0
	SUPERVISE_LEDGER=$_d/c126 "$_b" --name c126 -- /bin/sh -c 'exit 126' 2> /dev/null || _st=$?
	[ "$_st" -eq 126 ] || { echo "FAIL c126: status $_st, want 126"; _bad=1; }
	_only c126 "$_d/c126" c126 ok
	# the order detector itself, with no fault switch: a spawned line before the real one
	SUPERVISE_TEST_TRACE='spawned pid=0' SUPERVISE_LEDGER=$_d/ordr "$_b" --name orderreal -- /usr/bin/true 2> /dev/null
	_only order-real "$_d/ordr" orderreal anomaly:order
	# the escaped detector itself, with no fault switch: a member leaves the
	# group before the deadline (named escaped), comes back during the grace,
	# and is in the group when the KILL is sent
	_escaped_real "$_b" "$_d" || _bad=1
	# a FIFO where the ledger should be: refused at once, the command's status
	# kept, one supervise: line; bounded by the release build's own --timeout
	mkfifo "$_d/fifo" || { echo "FAIL setup: no fifo"; return 1; }
	_st=0
	SUPERVISE_LEDGER=$_d/fifo-outer "$tmp/supervise" --timeout 10 --grace 1 --after-kill 1 -- \
		/usr/bin/env SUPERVISE_LEDGER="$_d/fifo" "$_b" --name fifo -- /bin/sh -c 'exit 3' 2> "$_d/fifo.err" || _st=$?
	[ "$_st" -eq 3 ] && [ "$(grep -c '^supervise: ' "$_d/fifo.err")" = 1 ] && [ "$(grep -vc '^supervise: ' "$_d/fifo.err")" = 0 ] ||
		{ echo "FAIL fifo: status $_st (124 is a hang), stderr: $(tr '\n' '|' < "$_d/fifo.err")"; _bad=1; }
	return "$_bad"
}
ledger_cases "$tmp/supervise-test" > "$tmp/ledger.out" 2>&1 || {
	cat "$tmp/ledger.out" >&2
	fail "the run ledger cases (above)"
}
echo "check-supervise: the run ledger: ok, a command's own 126, anomaly:status, anomaly:left, the order and escaped detectors, concurrent appends, the path override and the default, a failed write, a FIFO"
# ledger mutants: <name> <case> <sed expression>; one line of a copy of supervise.c
lmutant() {
	_ln=$1 _lc=$2
	sed "$3" "$src" > "$tmp/lm-$_ln.c" || fail "ledger mutant $_ln: sed failed"
	_ld=$(diff "$src" "$tmp/lm-$_ln.c" | grep -c '^>') || _ld=0
	[ "$_ld" -eq 1 ] || fail "ledger mutant $_ln changes $_ld lines, not 1: its pattern no longer fits supervise.c"
	# shellcheck disable=SC2086
	cc -O1 $W -DSUPERVISE_TEST -o "$tmp/lm-$_ln" "$tmp/lm-$_ln.c" > "$tmp/lm-$_ln.cc" 2>&1 ||
		{ cat "$tmp/lm-$_ln.cc" >&2; fail "ledger mutant $_ln does not build"; }
	ledger_cases "$tmp/lm-$_ln" > "$tmp/lm-$_ln.out" 2>&1 && fail "ledger mutant $_ln survived"
	grep -q "^FAIL $_lc: " "$tmp/lm-$_ln.out" || { cat "$tmp/lm-$_ln.out" >&2; fail "ledger mutant $_ln did not fail $_lc"; }
	echo "check-supervise: ledger mutant $_ln fails $_lc"
}
lmutant write-changes-status write-fails 's/^	return st;$/	return sv_ledger_failed ? 126 : st;/'
lmutant no-order-detector order-real 's/^		sv_order_bad = 1;$//'
lmutant no-escaped-detector escaped-real 's/^				sv_esc_signalled = 1;$//'
lmutant fatal-by-status c126 's/^	else if (sv_fatal)$/	else if (st == 126)/'
lmutant ledger-blocks fifo 's/O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK, 0600/O_CLOEXEC | O_NOFOLLOW, 0600/'

# sanitizer
# shellcheck disable=SC2086
{
	cc -O1 $W $SAN -DSUPERVISE_TEST -o "$tmp/supervise-san" "$src" &&
		cc -O1 $W $SAN -o "$tmp/fake-san" "$tdir/fake.c" &&
		cc -O1 $W $SAN -o "$tmp/runner-san" "$tdir/supervise_test.c"
} > "$tmp/san.log" 2>&1 || {
	cat "$tmp/san.log" >&2
	fail "the sanitizer build failed"
}
ASAN_OPTIONS=detect_leaks=0:abort_on_error=0 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
	"$tmp/runner-san" "$tmp/supervise-san" "$tmp/fake-san" /bin/bash ||
	fail "a case failed under -fsanitize=address,undefined"
echo "check-supervise: the cases pass under -fsanitize=address,undefined"

# mutants: <name> <case> <reason> <sed expression> [cc flags]; each
# expression must change exactly one line of the source
mutant() {
	_mn=$1 _mc=$2 _mr=$3 _ms=$4 _mf=${5:-}
	sed "$_ms" "$src" > "$tmp/m-$_mn.c" || fail "mutant $_mn: sed failed"
	_md=$(diff "$src" "$tmp/m-$_mn.c" | grep -c '^>') || _md=0
	[ "$_md" -eq 1 ] || fail "mutant $_mn changes $_md lines, not 1: its pattern no longer fits supervise.c"
	# shellcheck disable=SC2086
	cc -O1 $W -DSUPERVISE_TEST $_mf -o "$tmp/m-$_mn" "$tmp/m-$_mn.c" > "$tmp/m-$_mn.cc" 2>&1 ||
		{ cat "$tmp/m-$_mn.cc" >&2; fail "mutant $_mn does not build"; }
	_mst=0
	"$tmp/runner" "$tmp/m-$_mn" "$tmp/fake" /bin/bash "$_mc" > "$tmp/m-$_mn.out" 2>&1 || _mst=$?
	[ "$_mst" -ne 0 ] || { cat "$tmp/m-$_mn.out" >&2; fail "mutant $_mn survived case $_mc"; }
	grep -F "FAIL $_mc (/bin/bash): $_mr" "$tmp/m-$_mn.out" > /dev/null ||
		{ cat "$tmp/m-$_mn.out" >&2; fail "mutant $_mn failed case $_mc, but not for its reason ($_mr)"; }
	echo "check-supervise: mutant $_mn fails $_mc: $_mr"
}
mutant drop-kill term-ignored "a member that ignores TERM was alive after kill-sent" \
	's/sv_group(SIGKILL, "kill-sent")/sv_group(0, "kill-sent")/'
mutant reap-early leader-first "the leader was reaped while a member of its group was alive" \
	's/if (sv_exited && live == 0)$/if (sv_exited)/'
mutant no-forward-term signal-term "TERM to the supervisor was not forwarded" \
	's/^static const int sv_watch\[\] = { SIGINT, SIGTERM, SIGHUP };$/static const int sv_watch[] = { SIGINT, SIGHUP };/'
# FIX240: the stop's TERM not sent to the group (a KILL in its place), so
# the supervisor ends with its events all as they should be: the held case,
# which reads them to their end first, refuses it by the leader's line. (A
# supervisor that never ends, as no-forward-term, would hold it for ever.)
mutant stop-kills signal-term-late "the leader said nothing (it exited), want sig=TERM" \
	's/^	sv_group(sig, NULL);$/	sv_group(SIGKILL, NULL);/'
mutant timeout-zero deadline "status 0, want 124" \
	's/^\([[:space:]]*\)return 124;$/\1return 0;/'
mutant no-wnowait leader-first "no reaped line: the leader was reaped before its group was empty" \
	's/WEXITED | WNOWAIT/WEXITED/'
# No mutant removes the SIGCHLD reset: on macOS exec keeps an ignored
# SIGCHLD ignored but clears its no-wait, so without the reset the leader
# is still left to waitid, and the case chld-ignored passes either way.
mutant no-forget cap "the last member's exit woke nothing" \
	's/^	return sv_known\[k\] != sv_leader \&\& sv_gone\[k\]/	return 0 \&\& sv_gone[k]/' -DSV_MAXPIDS=8
mutant no-relist untracked "group-empty came while the child of an unwatched member ran" \
	's/more |= j == nseen;/more |= 0;/' -DSV_MAXPIDS=8
# TASK221 slice 3: the caller's exit not watched, and seen but not acted
# on, each refused by its own line (review round 1, security N4); a caller
# gone already (re-parented, ppid 1) watched as launchd and run again (the
# round's "> 1"), and a caller gone between the read of its pid and the
# watch run anyway (correctness N1)
mutant no-parent-watch parent-gone "the caller's death was not seen" \
	's/EV_SET(&ev, sv_parent, EVFILT_PROC, EV_ADD,/EV_SET(\&ev, sv_parent, EVFILT_PROC, EV_ADD | EV_DISABLE,/'
mutant parent-no-stop parent-gone "the caller's death sent the group no TERM" \
	's/^\(						\)sv_why = 128 + SIGTERM;$/\1;/'
mutant orphan-runs orphan "a supervisor whose caller is gone ran its command" \
	's/^	if (sv_parent <= 1)$/	if (sv_parent < 1)/'
mutant parent-race-runs parent-race "a supervisor whose caller is gone ran its command" \
	'/the caller %d is gone, or cannot be watched/{n;s/return 125;/;/;}'
# TASK221 slice 3 round 7: a zombie taken to run, so the EPERM of a group
# whose stop's TERM ended every member before its CONT is said (the CI
# runner's t_lock_stop line)
mutant zombie-runs term-race "the supervisor said something of a group whose members had all exited" \
	's/^	return kp->kp_proc.p_stat == SZOMB || (kp->kp_proc.p_flag \& P_WEXIT) != 0;$/	return 0;/' -Wno-unused-parameter
# Round 8 (review round 7, I1): the other side, a refusal from a group
# that still runs excused. eperm-live refuses both: every EPERM excused,
# and sv_zombies taken as true at once. The first leaves sv_recheck
# uncalled, so it is built with -Wno-unused-function.
mutant eperm-excused eperm-live "a refused signal to a group that runs was not said" \
	's/if (e != EPERM || !sv_recheck(desc, sizeof(desc)))/if (e != EPERM)/' -Wno-unused-function
mutant zombies-true eperm-live "a refused signal to a group that runs was not said" \
	'/^sv_zombies(char \*desc, size_t size)$/,/^}$/s/^	n = proc_listpgrppids(sv_leader, list, (int)sizeof(list));$/	return 1;/'
# Round 10 (the CI runner's t_lock_stop again): every member taken as
# exiting (P_WEXIT), which eperm-live refuses as it does the two above;
# and the re-check's bound cut to its first read, which eperm-exiting
# refuses: the member that exits in the hold is read too late.
mutant wexit-live eperm-live "a refused signal to a group that runs was not said" \
	's/^	return kp->kp_proc.p_stat == SZOMB || (kp->kp_proc.p_flag \& P_WEXIT) != 0;$/	return 1;/' -Wno-unused-parameter
mutant recheck-once eperm-exiting "a refused signal to a group whose members had exited within the bound was said" \
	's/^	long long end = sv_now() + SV_RECHECK_MS;$/	long long end = sv_now();/'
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
"$tmp/runner" "$tmp/supervise-test" "$tmp/fm-late-arm" /bin/bash int-ignored > "$tmp/fm-late-arm.out" 2>&1 || _fst=$?
[ "$_fst" -ne 0 ] || { cat "$tmp/fm-late-arm.out" >&2; fail "fake mutant late-arm survived case int-ignored"; }
grep -F "FAIL int-ignored (/bin/bash): $_fr" "$tmp/fm-late-arm.out" > /dev/null ||
	{ cat "$tmp/fm-late-arm.out" >&2; fail "fake mutant late-arm failed case int-ignored, but not for its reason ($_fr)"; }
echo "check-supervise: fake mutant late-arm fails int-ignored: $_fr"

# shape: no wait on time in the cases. The words are put together so that
# this line does not match itself.
s1=sle s2=ep
pat="(^|[^A-Za-z_])(u|nano)?$s1$s2 *\\(|(^|[^A-Za-z_])$s1$s2 +[0-9]|(^|[^A-Za-z_./-])(/bin/)?p""s +-|/bin/p""s([^A-Za-z]|$)"
if grep -nE "$pat" "$tdir/supervise_test.c" "$tdir/fake.c" "$0"; then
	fail "a test waits on time or polls ps (above)"
fi

echo "check-supervise: ok ($((SECONDS - start)) s)"
