#!/bin/bash
# scripts/supervise-ready.sh -- has the native supervisor earned promotion to
# the loop tooling? (TASK232). It reads the supervisor's run ledger
# (scripts/lib/supervise.c writes one line per run) and prints one line:
#
#   READY                                              exit 0
#   NOT-READY <ok>/<500> callers <n>/3 days <n>/7 anomalies <n>   exit 1
#       [kinds <k,k> latest <the last anomalous line>]
#
# READY is: at least MIN_OK "ok" runs, from at least MIN_CALLERS distinct
# caller labels, on at least MIN_DAYS distinct UTC dates, and no anomaly.
# The days are the distinct dates of the "ok" lines, never their number. A
# line that is not "<utc> <label> ok" or "<utc> <label> anomaly:<kind>" (a
# blank one, a third word, a bad date) is an anomaly of kind malformed, so a
# damaged ledger fails closed. A missing or empty ledger is NOT-READY, and
# one that cannot be read is an anomaly of kind unreadable.
#
# The ledger is $SUPERVISE_LEDGER, else supervise-ledger in the tool cache
# (scripts/lib/supervise.sh, sv_cache).
#
#   supervise-ready.sh          print the line
#   supervise-ready.sh --mark   the same, and on the first READY write the
#                               one-time marker <ledger>.ready (the line, and
#                               the time) for the loop to read; later runs
#                               leave it as it is
#   supervise-ready.sh --path   print the ledger's path
#
# The exit status is 0 for READY and 1 for anything else, 2 for a usage
# error; --mark never fails because the marker could not be written (it says
# so on standard error). bash 3.2 and BSD awk; no network.
set -u
LC_ALL=C
export LC_ALL

# the bar: thresholds, one place
MIN_OK=500
MIN_CALLERS=3
MIN_DAYS=7

here=$(cd "$(dirname "$0")" && pwd -P) || exit 2

mark=0
case ${1:-} in
'') ;;
--mark) mark=1 ;;
--path) mark=2 ;;
*)
	echo "supervise-ready: usage: supervise-ready.sh [--mark|--path]" >&2
	exit 2
	;;
esac

ledger=${SUPERVISE_LEDGER:-}
if [ -z "$ledger" ]; then
	# shellcheck source=lib/supervise.sh
	. "$here/lib/supervise.sh" || exit 2
	dir=$(sv_cache) || exit 2
	ledger=$dir/supervise-ledger
fi
if [ "$mark" -eq 2 ]; then
	printf '%s\n' "$ledger"
	exit 0
fi

# a ledger line that is well formed: three words, a UTC time, a label, a verdict
valid='function v() { return ($0 ~ /^[^ ]+ [^ ]+ [^ ]+$/ && $1 ~ /^[0-9][0-9][0-9][0-9]-[0-9][0-9]-[0-9][0-9]T[0-9][0-9]:[0-9][0-9]:[0-9][0-9]Z$/ && $2 ~ /^[A-Za-z0-9._-]+$/ && ($3 == "ok" || $3 ~ /^anomaly:[a-z]+$/)) }'

ok=0 callers=0 days=0 anomalies=0 kinds="" latest=""
if [ -s "$ledger" ] && [ -f "$ledger" ] && ! { : < "$ledger"; } 2> /dev/null; then
	# a ledger that cannot be read fails closed, on the one line
	anomalies=1 kinds=unreadable latest="the ledger cannot be read"
elif [ -s "$ledger" ] && [ -f "$ledger" ]; then
	ok=$(awk "$valid"' v() && $3 == "ok" { n++ } END { print n + 0 }' "$ledger")
	callers=$(awk "$valid"' v() && $3 == "ok" && !($2 in c) { c[$2] = 1; n++ } END { print n + 0 }' "$ledger")
	days=$(awk "$valid"' v() && $3 == "ok" && !(substr($1, 1, 10) in d) { d[substr($1, 1, 10)] = 1; n++ } END { print n + 0 }' "$ledger")
	anomalies=$(awk "$valid"' !v() || $3 != "ok" { n++ } END { print n + 0 }' "$ledger")
	kinds=$(awk "$valid"' !v() { print "malformed"; next } $3 != "ok" { print substr($3, 9) }' "$ledger" | sort -u | tr '\n' ',' | sed 's/,$//')
	latest=$(awk "$valid"' !v() || $3 != "ok" { l = $0 } END { print l }' "$ledger" | tr -cd '[:print:]' | cut -c 1-160)
fi

ready=0
if [ "$ok" -ge "$MIN_OK" ] && [ "$callers" -ge "$MIN_CALLERS" ] && [ "$days" -ge "$MIN_DAYS" ] && [ "$anomalies" -eq 0 ]; then
	ready=1
fi

if [ "$ready" -eq 1 ]; then
	line=READY
else
	line="NOT-READY $ok/$MIN_OK callers $callers/$MIN_CALLERS days $days/$MIN_DAYS anomalies $anomalies"
	if [ "$anomalies" -gt 0 ]; then
		line="$line kinds $kinds latest $latest"
	fi
fi
printf '%s\n' "$line"

if [ "$ready" -eq 1 ] && [ "$mark" -eq 1 ] && [ ! -e "$ledger.ready" ]; then
	# the one-time marker: made once, never rewritten, never through a link
	if ! (set -o noclobber && printf '%s\n%s\n' "$line" "$(date -u +%Y-%m-%dT%H:%M:%SZ)" > "$ledger.ready") 2> /dev/null; then
		echo "supervise-ready: cannot write the marker" >&2
	fi
fi
[ "$ready" -eq 1 ]
