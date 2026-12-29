#!/bin/bash
# scripts/supervise-ready.sh -- has the process supervisor
# (scripts/lib/supervise.c) earned its promotion? (TASK232,
# docs/runbook/TASK232.md). bash 3.2.
#
# Usage: scripts/supervise-ready.sh [--mark]
#
# Prints one line about the run ledger, to which the supervisor adds a line for
# each run (supervise-ledger in the tool cache, or the file SUPERVISE_LEDGER
# names; the header of supervise.c has the format):
#   READY   (exit 0) with want_ok "ok" runs, from want_callers labels, on
#           want_days calendar days (UTC), and no anomaly.
#   NOT-READY <ok>/500 callers <n>/3 days <n>/7 anomalies <n>   (exit 1)
#           In brackets, with an anomaly: the kinds, how many of each, and the
#           latest line; else why the ledger tells nothing more.
# A line that has not the supervisor's form, with a day of the calendar and a
# newline, is an anomaly too (malformed); its place is said, not its text. A
# line of that form is taken as it is. A wrong use is exit 2.
#
# --mark (scripts/test.sh): at READY, the marker supervise-ready is written
# beside the ledger, once: the time and the line. One that cannot be written
# changes nothing.
set -eu
LC_ALL=C
export LC_ALL
want_ok=500
want_callers=3
want_days=7
# where the supervisor stops taking "ok" lines (SV_LEDGER_MAX), less the longest one
full=$((4 * 1024 * 1024 - 89))

[ "$#" -eq 0 ] || { [ "$#" -eq 1 ] && [ "$1" = --mark ]; } || {
	echo "usage: scripts/supervise-ready.sh [--mark]" >&2
	exit 2
}

# nothing <why>: a ledger that tells nothing
nothing() {
	echo "NOT-READY 0/$want_ok callers 0/$want_callers days 0/$want_days anomalies 0 ($1)"
	exit 1
}

ledger=${SUPERVISE_LEDGER:-}
if [ -z "$ledger" ]; then
	# shellcheck source=scripts/lib/supervise.sh
	. "$(dirname "$0")/lib/supervise.sh" && ledger=$(sv_cache 2> /dev/null)/supervise-ledger || nothing "there is no tool cache"
fi
case $ledger in /*) ;; *) nothing "SUPERVISE_LEDGER is not an absolute path" ;; esac
[ -h "$ledger" ] || [ -e "$ledger" ] || nothing "there is no ledger"
[ ! -h "$ledger" ] && [ -f "$ledger" ] || nothing "the ledger is no regular file"
[ -r "$ledger" ] || nothing "the ledger cannot be read"

# (awk ends a line at a NUL byte: each becomes a byte that no line has. The byte
# 1 after the end is a line of its own, unless the last line has no newline)
line=$({ tr '\000\001' '??' < "$ledger" && printf '\001'; } | awk -v want_ok="$want_ok" -v want_callers="$want_callers" -v want_days="$want_days" -v full="$full" '
	function note(kind, text) { odd++; if (!count[kind]++) kinds[++nkinds] = kind; latest = text }
	function days_in(y, m) { return m == 2 ? 28 + (y % 4 == 0 && (y % 100 != 0 || y % 400 == 0)) : 30 + (m + int(m / 8)) % 2 }
	$0 == "\001" { next }
	{ size += length($0) + 1 }
	!/^[0-9][0-9][0-9][0-9]-(0[1-9]|1[0-2])-(0[1-9]|[12][0-9]|3[01])T([01][0-9]|2[0-3]):[0-5][0-9]:[0-5][0-9]Z [A-Za-z0-9._:@+-]+ (ok|anomaly:[a-z]+)$/ ||
	/^0000/ || substr($1, 9, 2) + 0 > days_in(substr($1, 1, 4), substr($1, 6, 2) + 0) || length($2) > 64 { note("malformed", "line " NR " is malformed"); next }
	$3 != "ok" { note(substr($3, 9), $0); next }
	{ ok++; callers += !caller[$2]++; days += !day[substr($1, 1, 10)]++ }
	END {
		if (ok >= want_ok && callers >= want_callers && days >= want_days && odd == 0) { print "READY"; exit }
		printf "NOT-READY %d/%d callers %d/%d days %d/%d anomalies %d", ok, want_ok, callers, want_callers, days, want_days, odd
		for (i = 1; i <= nkinds; i++) printf "%s%s %d", (i > 1 ? ", " : " ("), kinds[i], count[kinds[i]]
		if (odd) printf "; the latest: %s)", latest
		else if (size > full) printf " (the ledger is full)"
		print ""
	}') || line=
case $line in
READY) ;;
"NOT-READY "*) echo "$line" || :; exit 1 ;; # also where it cannot be printed: no marker
*) nothing "the ledger cannot be read" ;;
esac
if [ "${1:-}" = --mark ]; then
	# (noclobber: only where there is none)
	(set -C && echo "$(date -u +%Y-%m-%dT%H:%M:%SZ) $line" > "${ledger%/*}/supervise-ready") 2> /dev/null || :
fi
echo "$line"
