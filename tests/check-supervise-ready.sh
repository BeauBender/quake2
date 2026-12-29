#!/bin/bash
# tests/check-supervise-ready.sh -- scripts/supervise-ready.sh, which says
# from the supervisor's run ledger whether it has earned its promotion, and
# the line that scripts/test.sh prints from it (TASK232,
# docs/runbook/TASK232.md). bash 3.2; needs cc for the supervisor.
#
# The parts: "ledgers", one at the bar and one under each threshold, one with
# an anomaly, a malformed line, no ledger or one that cannot be read, and the
# marker of --mark; their mutants; "gate", a copy of scripts/test.sh in a
# scratch tree whose status, green and red, is the same with no script, one
# that fails, one that never ends, NOT-READY and READY, and which has its line
# each time, but none when TERM stops it; "own", a check that names a way to the
# supervisor sets a ledger of its own.
set -u
LC_ALL=C
export LC_ALL
me=check-supervise-ready
cd "$(dirname "$0")/.." || exit 1
unset GIT_DIR GIT_WORK_TREE GIT_INDEX_FILE GIT_COMMON_DIR SUPERVISE_LEDGER SUPERVISE_CACHE
fail() {
	echo "$me: FAIL: $*" >&2
	exit 1
}
ready=scripts/supervise-ready.sh
[ -f "$ready" ] || fail "there is no $ready"
tmp=$(mktemp -d "${TMPDIR:-/tmp}/$me.XXXXXX") || fail "cannot make a temporary directory"
_ok=0
trap '_rc=$?; rm -rf "${tmp:?}"; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT

# ledger <file> <ok lines> <callers> <days>: that many, the callers and the days in turn
ledger() {
	awk -v n="$2" -v c="$3" -v d="$4" 'BEGIN {
		for (i = 0; i < n; i++)
			printf "2026-11-%02dT%02d:%02d:%02dZ caller-%d ok\n", 1 + i % d, i / 3600 % 24, i / 60 % 60, i % 60, i % c }' > "$1"
}
prog=$ready
# says <status> <line> [<option>]: $prog on the ledger $tmp/l
says() {
	_ss=0
	_so=$(SUPERVISE_LEDGER=$tmp/l bash "$prog" ${3:+"$3"} 2>&1) || _ss=$?
	[ "$_ss" -eq "$1" ] && [ "$_so" = "$2" ] && return 0
	why="status $_ss, want $1; it said \"$_so\", want \"$2\""
	return 1
}

# ledgers
c_bar() { ledger "$tmp/l" 500 3 7 && says 0 READY; }
c_runs() { ledger "$tmp/l" 499 3 7 && says 1 "NOT-READY 499/500 callers 3/3 days 7/7 anomalies 0"; }
c_callers() { ledger "$tmp/l" 500 2 7 && says 1 "NOT-READY 500/500 callers 2/3 days 7/7 anomalies 0"; }
c_days() { ledger "$tmp/l" 500 3 6 && says 1 "NOT-READY 500/500 callers 3/3 days 6/7 anomalies 0"; }
c_anomaly() {
	ledger "$tmp/l" 500 3 7 && echo "2026-11-08T10:00:00Z lock anomaly:left" >> "$tmp/l" &&
		says 1 "NOT-READY 500/500 callers 3/3 days 7/7 anomalies 1 (left 1; the latest: 2026-11-08T10:00:00Z lock anomaly:left)" || return 1
	{ echo "2026-11-08T10:00:01Z gate anomaly:status" && echo "2026-11-08T10:00:02Z gate anomaly:left" && echo "2026-11-08T10:00:03Z gate ok"; } >> "$tmp/l"
	says 1 "NOT-READY 501/500 callers 4/3 days 8/7 anomalies 3 (left 2, status 1; the latest: 2026-11-08T10:00:02Z gate anomaly:left)"
}
# an anomaly counts for no caller and no day
c_alone() {
	ledger "$tmp/l" 500 2 6 && echo "2026-11-08T10:00:00Z lock anomaly:order" >> "$tmp/l"
	says 1 "NOT-READY 500/500 callers 2/3 days 6/7 anomalies 1 (order 1; the latest: 2026-11-08T10:00:00Z lock anomaly:order)"
}
# each line that the supervisor does not write is an anomaly, and is not printed
c_malformed() {
	_long=$(printf '%065d' 0)
	while IFS= read -r _bad; do
		ledger "$tmp/l" 500 3 7 && printf "$_bad" "$_long" >> "$tmp/l"
		says 1 "NOT-READY 500/500 callers 3/3 days 7/7 anomalies 1 (malformed 1; the latest: line 501 is malformed)" ||
			{ why="the line \"$_bad\": $why"; return 1; }
	done << 'EOF'
\n
ok\n
2026-11-08T10:00:00Z lock\n
2026-11-08T10:00:00Z lock ok ok\n
2026-11-08T10:00:00Z lock okay\n
2026-11-08T10:00:00Z lock ok\r\n
2026-11-08T10:00:00Z lock ok\000 no\n
2026-11-08T10:00:00Z lo/ck ok\n
2026-11-08T10:00:00Z lock anomaly:\n
2026-11-08T10:00:00Z lock anomaly:LEFT\n
2026-11-08T10:00:00Z  ok\n
2026-11-08 10:00:00Z lock ok\n
2026-13-08T10:00:00Z lock ok\n
2026-11-32T10:00:00Z lock ok\n
2026-11-08T24:00:00Z lock ok\n
2026-11-08T10:00:00Z lock ok2026-11-08T10:00:00Z lock ok\n
2026-11-08T10:00:00Z %s ok\n
2026-11-08T10:00:60Z lock ok\n
0000-01-01T00:00:00Z lock ok\n
2026-02-29T10:00:00Z lock ok\n
2028-02-30T10:00:00Z lock ok\n
2100-02-29T10:00:00Z lock ok\n
2026-04-31T10:00:00Z lock ok\n
2026-11-08T10:00:00Z lock ok
\001\n
EOF
}
# the last day of each month, and a leap year's
c_calendar() {
	ledger "$tmp/l" 500 3 7 && for _d in 01-31 02-28 03-31 04-30 05-31 06-30 07-31 08-31 09-30 10-31 11-30 12-31; do echo "2026-${_d}T23:59:59Z lock ok"; done >> "$tmp/l"
	{ echo "2028-02-29T00:00:00Z lock ok" && echo "2000-02-29T00:00:00Z lock ok"; } >> "$tmp/l" && says 0 READY
}
none="NOT-READY 0/500 callers 0/3 days 0/7 anomalies 0"
c_empty() { : > "$tmp/l" && says 1 "$none"; }
c_missing() { rm -f "${tmp:?}/l" && says 1 "$none (there is no ledger)"; }
c_unread() {
	ledger "$tmp/target" 500 3 7 && rm -f "${tmp:?}/l" && ln -s target "$tmp/l" && says 1 "$none (the ledger is no regular file)" &&
		rm -f "${tmp:?}/l" && mkdir "$tmp/l" && says 1 "$none (the ledger is no regular file)" && rmdir "${tmp:?}/l" &&
		mkfifo "$tmp/l" && says 1 "$none (the ledger is no regular file)" && rm -f "${tmp:?}/l" || return 1
	[ "$(id -u)" -ne 0 ] || { why="run as root, for which every file can be read"; return 1; }
	ledger "$tmp/l" 500 3 7 && chmod 000 "$tmp/l" && says 1 "$none (the ledger cannot be read)" && chmod 600 "$tmp/l" || return 1
	why="a relative name is taken" && [ "$(cd "$tmp" && SUPERVISE_LEDGER=l bash "$OLDPWD/$ready")" = "$none (SUPERVISE_LEDGER is not an absolute path)" ]
}
# at its bound the ledger takes no more ok lines, so a day that is missing stays missing: the line says so
c_full() {
	grep -qx '#define SV_LEDGER_MAX (4 \* 1024 \* 1024)' scripts/lib/supervise.c || { why="the bound in supervise.c is another one"; return 1; }
	ledger "$tmp/l" 127096 3 6 && says 1 "NOT-READY 127096/500 callers 3/3 days 6/7 anomalies 0" &&
		ledger "$tmp/l" 127099 3 6 && says 1 "NOT-READY 127099/500 callers 3/3 days 6/7 anomalies 0 (the ledger is full)"
}
# marker
c_marker() {
	rm -f "${tmp:?}/supervise-ready"
	ledger "$tmp/l" 499 3 7 && says 1 "NOT-READY 499/500 callers 3/3 days 7/7 anomalies 0" --mark && [ ! -e "$tmp/supervise-ready" ] || return 1
	# nor where the line cannot be printed
	_ms=0
	SUPERVISE_LEDGER=$tmp/l bash "$prog" --mark >&- 2> /dev/null || _ms=$?
	[ "$_ms" -eq 1 ] && [ ! -e "$tmp/supervise-ready" ] || { why="with a closed standard output: status $_ms, or there is a marker"; return 1; }
	ledger "$tmp/l" 500 3 7 && says 0 READY && [ ! -e "$tmp/supervise-ready" ] || { why="with no --mark there is a marker; ${why:-}"; return 1; }
	says 0 READY --mark && grep -qx '20[0-9-]*T[0-9:]*Z READY' "$tmp/supervise-ready" || { why="no marker at the first READY; ${why:-}"; return 1; }
	echo first > "$tmp/supervise-ready" && says 0 READY --mark && [ "$(cat "$tmp/supervise-ready")" = first ] || { why="the marker was written again"; return 1; }
	# a place where it cannot be written changes nothing
	rm -f "${tmp:?}/supervise-ready" && ln -s none/there "$tmp/supervise-ready" && says 0 READY --mark && rm -f "${tmp:?}/supervise-ready"
}
for c in bar runs callers days anomaly alone malformed calendar empty missing unread full marker; do
	why=
	"c_$c" || fail "case $c: $why"
	echo "$me: ok $c"
done

# mutants: <name> <case> <text> <its replacement>: on the one line that holds the text
mutant() {
	prog=$tmp/mutant-$1.sh why=
	awk -v o="$3" -v n="$4" '{ p = index($0, o); if (p) { c++; $0 = substr($0, 1, p - 1) n substr($0, p + length(o)) } print } END { exit c != 1 }' "$ready" |
		sed 's|\$(dirname "\$0")/|'"$PWD"'/scripts/|' > "$prog" && [ "${PIPESTATUS[0]}" -eq 0 ] || fail "mutant $1 does not apply"
	"c_$2" && fail "mutant $1 survived case $2"
	echo "$me: mutant $1 fails $2: $why"
	prog=$ready
}
mutant anomaly-ignored anomaly 'odd == 0' '1'
mutant malformed-ignored malformed 'note("malformed"' '0 \&\& note("malformed"'
mutant any-day malformed '30 + (m + int(m / 8)) % 2' '31'
mutant no-leap calendar 'y % 4 == 0' '0'
mutant cut-line malformed '< "$ledger" && printf' '< "$ledger" && :'
mutant days-from-lines days 'days += !day[substr($1, 1, 10)]++' 'days++'
mutant callers-from-lines callers 'callers += !caller[$2]++' 'callers++'
mutant exit-after-echo marker '|| :; exit 1' '\&\& exit 1'

# gate: the tree has the script to try as scripts/supervise-ready.sh, and a
# ledger of its own; its checks and its make are stand-ins
t=$tmp/tree
export SUPERVISE_CACHE="$tmp/cache"
. scripts/lib/supervise.sh
SV_SRC_DIR=$PWD/scripts/lib
sv=$(sv_path) || fail "there is no process supervisor"
mkdir -p "$t/scripts/bench/core" "$t/scripts/lib" "$t/tests" "$tmp/bin" "$tmp/td" || fail "no scratch tree"
cp scripts/gate-checks.sh "$t/scripts/" && cp scripts/bench/core/common.sh "$t/scripts/bench/core/" &&
	cp scripts/lib/supervise.sh scripts/lib/supervise.c scripts/lib/supervise_group.h "$t/scripts/lib/" || fail "no copy of the gate"
printf '#!/bin/sh\n. "%s/make"\n' "$tmp" > "$tmp/bin/make"
for c in $(sed -n 's/^gate_first="\(.*\)"$/\1/p' scripts/test.sh); do printf '#!/bin/sh\nexit 0\n' > "$t/tests/$c"; done
printf '#!/bin/sh\n. "%s/check"\n' "$tmp" > "$t/tests/check-zz.sh"
chmod +x "$tmp/bin/make" "$t"/tests/check-*.sh
grep -q 'sv_run --timeout 10 --grace 1 --name supervise-ready --' scripts/test.sh || fail "scripts/test.sh does not bound the script at 10 s"
sed 's/sv_run --timeout 10 --grace 1 --name supervise-ready/sv_run --timeout 1 --grace 1 --name supervise-ready/' scripts/test.sh > "$tmp/test.sh" || fail "no copy of test.sh"
# gate_says <status> <line, a pattern> [<what a check does> [<what make does>]]:
# the gate's status, by default that of its checks, and the line, once ("": none). Its pid is in $tmp/pid.
gate_says() {
	echo "${3:-exit $1}" > "$tmp/check" && echo "${4:-exit 0}" > "$tmp/make"
	cp "${gate:-$tmp/test.sh}" "$t/scripts/test.sh" || return 1
	_gs=0
	(cd "$t" && env -u BENCH_LOCK_ENTRY -u BENCH_LOCK_TOKEN GATE_JOBS=4 BENCH_LOCK=0 GATE_ALL=1 SUPERVISE_LEDGER="$tmp/l" \
		PATH="$tmp/bin:$PATH" TMPDIR="$tmp/td" "$sv" --timeout 100 -- bash -c 'echo "$$" > "$1" && exec bash scripts/test.sh' sh "$tmp/pid") > "$tmp/out" 2>&1 || _gs=$?
	[ "$_gs" -eq "$1" ] || { why="the gate's status is $_gs, want $1: $(tail -n 4 "$tmp/out")"; return 1; }
	# shellcheck disable=SC2254 # a pattern; two lines do not fit it
	case $(sed -n 's/^test\.sh: the process supervisor: //p' "$tmp/out") in
	$2) ;;
	*) why="not the one line \"$2\": $(tail -n 4 "$tmp/out")"; return 1 ;;
	esac
}
no_answer="no answer from scripts/supervise-ready.sh"
g_none() { rm -f "${t:?}/scripts/supervise-ready.sh" && gate_says "$1" "$no_answer"; }
g_fails() { printf 'echo oops\nexit 7\n' > "$t/scripts/supervise-ready.sh" && gate_says "$1" "$no_answer"; }
g_hangs() { printf 'echo oops\nread -r x <> "%s"\n' "$tmp/never" > "$t/scripts/supervise-ready.sh" && gate_says "$1" "$no_answer"; }
g_notready() { cp "$ready" "$t/scripts/" && ledger "$tmp/l" 100 3 5 && gate_says "$1" "NOT-READY 1[0-9][0-9]/500 callers [0-9]*/3 days 6/7 anomalies 0"; } # (and the runs of the gate itself, today)
g_ready() {
	cp "$ready" "$t/scripts/" && rm -f "${tmp:?}/supervise-ready" && ledger "$tmp/l" 500 3 7 && gate_says "$1" READY || return 1
	[ -s "$tmp/supervise-ready" ] || { why="the gate wrote no marker"; return 1; }
}
mkfifo "$tmp/never" || fail "no FIFO"
for c in none fails hangs notready ready; do
	for red in 0 1; do
		why=
		"g_$c" "$red" || fail "gate, $c, with a check that gives $red: $why"
	done
	echo "$me: ok gate $c"
done
sed 's/^\(		sv_run --timeout 1 .*\) || :$/\1 || exit 3/' "$tmp/test.sh" > "$tmp/test-mutant.sh"
[ "$(diff "$tmp/test.sh" "$tmp/test-mutant.sh" | grep -c '^>')" -eq 1 ] || fail "the gate's mutant does not apply"
gate=$tmp/test-mutant.sh why=
g_fails 0 && fail "a gate whose status takes the script's survived"
echo "$me: mutant status-taken fails gate: ${why%%:*}"
# a gate that TERM stops, in its checks (a trap) and in a make (none), has the signal's status and no line
stop="kill -s TERM \"\$(cat '$tmp/pid')\""
g_stopped() { gate_says 143 "" "$stop && read -r x <> '$tmp/never'" && gate_says 143 "" "exit 0" "$stop"; }
gate= why=
g_stopped || fail "gate, stopped: $why"
for n in 1 2; do
	awk -v n="$n" '$0 == "\t\t_gr=" && ++c == n { next } { print } END { exit c != 2 }' "$tmp/test.sh" > "$tmp/test-mutant.sh" || fail "the mutant line-after-stop-$n does not apply"
	gate=$tmp/test-mutant.sh why=
	g_stopped && fail "a gate that has the line after a signal survived ($n)"
	case $why in "not the one line"*) echo "$me: mutant line-after-stop-$n fails gate: a line after a signal" ;; *) fail "the mutant line-after-stop-$n: $why" ;; esac
done
echo "$me: ok gate stopped"

# own: a check's own runs stay out of the machine's ledger: one that names a way to the supervisor sets
# SUPERVISE_LEDGER. The ways are the scripts that name supervise.sh, those
# that name one of them, and so on (whole-line comments left out).
code() { grep -v '^[[:space:]]*#' "$1"; }
ways=supervise.sh new=1
while [ -n "$new" ]; do
	new= pat="(^|[/\"' ])($(printf '%s' "$ways" | sed 's/\./\\./g' | tr ' ' '|'))([^A-Za-z0-9._-]|\$)"
	for f in $(find scripts .claude/hooks -type f \( -name '*.sh' -o -name '*.py' \) | sort); do
		case " $ways $new " in *" ${f##*/} "*) continue ;; esac
		if code "$f" | grep -Eq "$pat"; then new="$new ${f##*/}"; fi
	done
	ways="$ways$new"
done
# these name a way and start no supervisor: a run of each left nothing of its own in the ledger
start_none=" allowed-drift card-acceptance ci-parity coverage-floor doc-names evidence memory-rules outpath-refusal pin-chars pins-latch readers-of removed-deps script-imports tool-builds wallclock-selftests workflow-pins "
# kept_out <check>: why it is refused, or nothing
kept_out() {
	_kn=${1##*/check-} _kw=
	if code "$1" | grep -Eq "$pat"; then _kw=1; fi
	case "$start_none" in
	*" ${_kn%.sh} "*) [ -n "$_kw" ] || echo "${1##*/} names no way to the supervisor: take it out of start_none" ;;
	*) [ -z "$_kw" ] || code "$1" | grep -q 'SUPERVISE_LEDGER=' || echo "${1##*/} can start the supervisor and does not set SUPERVISE_LEDGER: its runs would go into the machine's ledger" ;;
	esac
}
for f in $(find tests -name 'check-*.sh' | sort); do kept_out "$f"; done > "$tmp/kept"
[ ! -s "$tmp/kept" ] || fail "$(cat "$tmp/kept")"
printf '# scripts/gate-checks.sh\nsh scripts/lane-checks.sh\n' > "$tmp/check-zz.sh" && [ -n "$(kept_out "$tmp/check-zz.sh")" ] || fail "a check that runs lane-checks.sh with the machine's ledger passes"
printf '# scripts/gate-checks.sh\n' > "$tmp/check-zz.sh" && [ -z "$(kept_out "$tmp/check-zz.sh")" ] || fail "a comment counts as a way"
printf 'exit 0\n' > "$tmp/check-evidence.sh" && [ -n "$(kept_out "$tmp/check-evidence.sh")" ] || fail "a stale name in start_none passes"
echo "$me: ok own: $(for f in tests/check-*.sh; do if code "$f" | grep -Eq "$pat"; then echo "$f"; fi; done | wc -l | tr -d ' ') checks name one of $(echo $ways | wc -w | tr -d ' ') ways to the supervisor, and each keeps out of the machine's ledger"

echo "$me: ok" && _ok=1
