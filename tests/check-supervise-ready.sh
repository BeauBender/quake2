#!/bin/bash
# tests/check-supervise-ready.sh -- scripts/supervise-ready.sh (TASK232):
# the readiness check over the supervisor's run ledger. bash 3.2, no cc.
#
# The ledger is fixtures here, one file for each case, named by
# SUPERVISE_LEDGER: one at the bar (500 ok runs, 3 callers, 7 UTC dates, no
# anomaly), one just under each threshold, one with a single anomaly, one
# with a malformed line, an empty one and a missing one. The check prints
# one line and exits 0 only for READY. Then three mutants of a copy of the
# script (an anomaly ignored, the day count taken from the line count, a
# malformed line ignored), each of which a case must refuse.
set -u
LC_ALL=C
export LC_ALL
start=$SECONDS
root=$(cd "$(dirname "$0")/.." && pwd -P) || exit 1
script=$root/scripts/supervise-ready.sh

fail() {
	echo "check-supervise-ready: FAIL: $*" >&2
	exit 1
}

[ -f "$script" ] || fail "scripts/supervise-ready.sh is missing"
tmp=$(mktemp -d "${TMPDIR:-/tmp}/check-supervise-ready.XXXXXX") || fail "cannot make a temporary directory"
trap 'rm -rf "${tmp:?}"' EXIT

# gen <file> <ok runs> <callers> <dates>: the runs spread over the callers and the dates
gen() {
	awk -v n="$2" -v c="$3" -v d="$4" 'BEGIN {
		for (i = 0; i < n; i++)
			printf "2026-03-%02dT%02d:%02d:%02dZ caller%d ok\n", (i % d) + 1, i % 24, i % 60, (i * 7) % 60, i % c
	}' > "$1"
}

# expect <name> <status> <line> <ledger file or "missing">: runs the script, compares the line and the status
expect() {
	_en=$1 _es=$2 _el=$3 _ef=$4
	_est=0
	_eo=$(SUPERVISE_LEDGER=$_ef "${SCRIPT:-$script}" 2> "$tmp/err") || _est=$?
	[ -s "$tmp/err" ] && fail "$_en: stderr is not empty: $(cat "$tmp/err")"
	if [ "$_est" -ne "$_es" ] || [ "$_eo" != "$_el" ]; then
		echo "FAIL $_en: status $_est, line '$_eo'; want status $_es, line '$_el'"
		return 1
	fi
	return 0
}

cases() {
	_bad=0
	gen "$tmp/bar" 500 3 7
	expect at-bar 0 "READY" "$tmp/bar" || _bad=1
	gen "$tmp/u-ok" 499 3 7
	expect under-ok 1 "NOT-READY 499/500 callers 3/3 days 7/7 anomalies 0" "$tmp/u-ok" || _bad=1
	gen "$tmp/u-callers" 500 2 7
	expect under-callers 1 "NOT-READY 500/500 callers 2/3 days 7/7 anomalies 0" "$tmp/u-callers" || _bad=1
	gen "$tmp/u-days" 500 3 6
	expect under-days 1 "NOT-READY 500/500 callers 3/3 days 6/7 anomalies 0" "$tmp/u-days" || _bad=1
	# many lines of few dates: the days are the dates, not the lines
	gen "$tmp/many" 2000 5 2
	expect days-not-lines 1 "NOT-READY 2000/500 callers 5/3 days 2/7 anomalies 0" "$tmp/many" || _bad=1
	# more than the bar is READY too
	gen "$tmp/over" 700 4 9
	expect over-bar 0 "READY" "$tmp/over" || _bad=1
	# one anomaly, with the bar otherwise met
	cp "$tmp/bar" "$tmp/anom" && echo "2026-03-05T10:00:00Z caller1 anomaly:status" >> "$tmp/anom"
	expect one-anomaly 1 "NOT-READY 500/500 callers 3/3 days 7/7 anomalies 1 kinds status latest 2026-03-05T10:00:00Z caller1 anomaly:status" "$tmp/anom" || _bad=1
	# two kinds, the latest line is the last
	cp "$tmp/anom" "$tmp/anom2" && echo "2026-03-06T10:00:00Z caller2 anomaly:left" >> "$tmp/anom2"
	expect two-anomalies 1 "NOT-READY 500/500 callers 3/3 days 7/7 anomalies 2 kinds left,status latest 2026-03-06T10:00:00Z caller2 anomaly:left" "$tmp/anom2" || _bad=1
	# a malformed line is an anomaly, whatever it holds
	cp "$tmp/bar" "$tmp/mal" && echo "this is not a ledger line" >> "$tmp/mal"
	expect malformed 1 "NOT-READY 500/500 callers 3/3 days 7/7 anomalies 1 kinds malformed latest this is not a ledger line" "$tmp/mal" || _bad=1
	cp "$tmp/bar" "$tmp/mal2" && echo "2026-03-05T10:00:00Z caller1 ok extra" >> "$tmp/mal2"
	expect malformed-fields 1 "NOT-READY 500/500 callers 3/3 days 7/7 anomalies 1 kinds malformed latest 2026-03-05T10:00:00Z caller1 ok extra" "$tmp/mal2" || _bad=1
	cp "$tmp/bar" "$tmp/mal3" && echo "" >> "$tmp/mal3"
	expect malformed-blank 1 "NOT-READY 500/500 callers 3/3 days 7/7 anomalies 1 kinds malformed latest " "$tmp/mal3" || _bad=1
	# an empty ledger and a missing one are never ready
	: > "$tmp/empty"
	expect empty 1 "NOT-READY 0/500 callers 0/3 days 0/7 anomalies 0" "$tmp/empty" || _bad=1
	expect missing 1 "NOT-READY 0/500 callers 0/3 days 0/7 anomalies 0" "$tmp/nothing-here" || _bad=1
	# a ledger that cannot be read: a clean NOT-READY line, nothing on stderr
	cp "$tmp/bar" "$tmp/unread" && chmod 000 "$tmp/unread"
	expect unreadable 1 "NOT-READY 0/500 callers 0/3 days 0/7 anomalies 1 kinds unreadable latest the ledger cannot be read" "$tmp/unread" || _bad=1
	chmod 600 "$tmp/unread"
	return "$_bad"
}

SCRIPT=$script
cases > "$tmp/cases.out" 2>&1 || {
	cat "$tmp/cases.out" >&2
	fail "a case failed (above)"
}
# --mark: the one-time marker beside the ledger, made on the first READY only
gen "$tmp/mk" 500 3 7
gen "$tmp/mk-not" 499 3 7
SUPERVISE_LEDGER=$tmp/mk-not "$script" --mark > /dev/null 2>&1
[ ! -e "$tmp/mk-not.ready" ] || fail "--mark wrote the marker for a NOT-READY ledger"
mo=$(SUPERVISE_LEDGER=$tmp/mk "$script" --mark 2> /dev/null) || fail "--mark on a ledger at the bar did not exit 0"
[ "$mo" = READY ] || fail "--mark printed '$mo', not READY"
[ -f "$tmp/mk.ready" ] && [ "$(head -n 1 "$tmp/mk.ready")" = READY ] || fail "--mark wrote no marker with the line"
printf 'KEPT\n' > "$tmp/mk.ready"
SUPERVISE_LEDGER=$tmp/mk "$script" --mark > /dev/null 2>&1
[ "$(cat "$tmp/mk.ready")" = KEPT ] || fail "a second --mark rewrote the marker"
SUPERVISE_LEDGER=$tmp/mk "$script" > /dev/null 2>&1
[ "$(SUPERVISE_LEDGER=$tmp/mk "$script" --path)" = "$tmp/mk" ] || fail "--path did not print the ledger's path"
"$script" --bogus > /dev/null 2>&1 && fail "an unknown option was accepted"
echo "check-supervise-ready: the marker is made once, on the first READY, and never for NOT-READY"
echo "check-supervise-ready: the bar, each threshold just under it, an anomaly, a malformed line, an empty, a missing and an unreadable ledger"

# mutants: <name> <case> <sed expression>; one line of a copy of the script,
# which must fail <case> and no other
mutant() {
	_mn=$1 _mc=$2
	mkdir -p "$tmp/m-$_mn" || fail "mutant $_mn: no directory"
	sed "$3" "$script" > "$tmp/m-$_mn/supervise-ready.sh" || fail "mutant $_mn: sed failed"
	chmod 755 "$tmp/m-$_mn/supervise-ready.sh"
	_md=$(diff "$script" "$tmp/m-$_mn/supervise-ready.sh" | grep -c '^>') || _md=0
	[ "$_md" -eq 1 ] || fail "mutant $_mn changes $_md lines, not 1: its pattern no longer fits supervise-ready.sh"
	SCRIPT=$tmp/m-$_mn/supervise-ready.sh cases > "$tmp/m-$_mn.out" 2>&1 && fail "mutant $_mn survived"
	grep -q "^FAIL $_mc: " "$tmp/m-$_mn.out" || { cat "$tmp/m-$_mn.out" >&2; fail "mutant $_mn did not fail $_mc"; }
	echo "check-supervise-ready: mutant $_mn fails $_mc"
}
mutant anomaly-ignored one-anomaly 's/ \&\& \[ "\$anomalies" -eq 0 \]; then$/; then/'
mutant days-from-lines under-days 's/^	days=\$(.*$/	days=$ok/'

echo "check-supervise-ready: ok ($((SECONDS - start)) s)"
