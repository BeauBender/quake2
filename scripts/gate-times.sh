#!/bin/sh
# The gate's own record (TASK312): scripts/test.sh appends one JSON line per
# run to gate-times.jsonl in the git common directory (git rev-parse
# --git-common-dir: one file for every worktree of the repository, outside
# the tracked tree), and this script reads it. The fields are described in
# doc/085_unittests.md ("The gate's record").
#
# Usage: scripts/gate-times.sh --since <time>
#   <time> is YYYY-MM-DD (midnight UTC) or YYYY-MM-DDTHH:MM:SSZ (UTC). For
#   the runs whose ts is at or after it, prints the count, the median and the
#   maximum wall seconds of each outcome (pass, fail, signal, and short, a pass
#   of the short check of a change of text, PERF16), then
#   how often one tree was gated again (PERF8), then how many
#   lines it skipped because they do not parse. A malformed or missing
#   <time> is refused with status 2 and nothing on standard output; a record
#   path that is not a regular file, status 1. No record yet: 0 runs.
#
# scripts/gate-times.sh record <outcome> <status> <t0> <load0> <checks> <step> <selection>
#   The writer, run by scripts/test.sh once per run (its EXIT trap):
#   <outcome> pass, fail, signal or short; <status> the gate's exit status (empty:
#   unknown); <t0> its start, in epoch seconds;
#   <load0> sysctl -n vm.loadavg at start; <checks> the scheduler's
#   per-check lines ("ok|fail <seconds> <name>", scripts/gate-checks.sh,
#   GATE_TIMES), or empty; <step> the step that ran last (checks, or the
#   make), or empty, named in "failed" when a fail line names no check;
#   <selection> the selection lines test.sh printed, one per line. It
#   writes only when the record is absent, or is a regular file that is not
#   a symbolic link and can be written, and only in the top directory of a
#   git work tree. Anything else (a FIFO, a link, a directory, a file it
#   cannot write, no git directory) gets one warning line on standard error,
#   no write, and status 1, which test.sh ignores: the record never changes
#   the gate's outcome. So does a line the reader would skip: a <t0> that is
#   not whole seconds, or a clock that cannot be read or reads before <t0>
#   (no wall seconds, no ts). The line is appended with one printf of the whole
#   line. Every string is escaped for JSON byte by byte (a quote, a
#   backslash, and a byte below 32 or above 126 as \u00XX), so any value
#   gives a line that parses. No host or account name is written.
#
# POSIX sh (bash 3.2 as /bin/sh on macOS), awk, git, date and sysctl.
set -u
_ok=0
trap '_rc=$?; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
export LC_ALL=C

gt_usage() {
	echo "gate-times: $1 (usage: scripts/gate-times.sh --since YYYY-MM-DD[THH:MM:SSZ])" >&2
	exit 2
}

# gt_warn <why>: the writer's one warning line, then status 1
gt_warn() {
	printf 'gate-times: warning: %s; the gate record was not written\n' "$1" >&2
	exit 1
}

# gt_file: the record's path, in the git common directory, in gt_f. A
# message names it as gt_name, never by that path: in a linked worktree the
# path is absolute, and a gate log may be pasted where everyone can read it
gt_name="gate-times.jsonl in the git common directory"
gt_file() {
	gt_gc=$(git rev-parse --git-common-dir 2> /dev/null) && [ -n "$gt_gc" ] || return 1
	gt_f=$gt_gc/gate-times.jsonl
}

gt_record() {
	[ $# -eq 7 ] || gt_warn "record takes 7 arguments, not $#"
	case $1 in pass | fail | signal | short) ;; *) gt_warn "no such outcome" ;; esac
	gt_file || gt_warn "no git directory here"
	gt_top=$(git rev-parse --show-toplevel 2> /dev/null) && [ -n "$gt_top" ] &&
		[ "$(cd "$gt_top" 2> /dev/null && pwd -P)" = "$(pwd -P)" ] ||
		gt_warn "this directory is not the top of a git work tree"
	if [ -L "$gt_f" ]; then
		gt_warn "$gt_name is a symbolic link"
	elif [ -e "$gt_f" ] && [ ! -f "$gt_f" ]; then
		gt_warn "$gt_name is not a regular file"
	elif [ -e "$gt_f" ] && [ ! -w "$gt_f" ]; then
		gt_warn "$gt_name cannot be written"
	fi
	GT_OUTCOME=$1 GT_STATUS=$2 GT_LOAD0=$4 GT_STEP=$6 GT_SEL=$7
	# the reader (gt_read) skips a line with no wall seconds or no ts, so
	# none is written
	GT_WALL=
	gt_now=$(date +%s 2> /dev/null) || gt_now=
	# the start and the clock each checked alone, so that only digits with
	# no leading zero (read as octal), or 0, reach the arithmetic: one
	# pattern over both, joined by a colon, let a colon in the start through
	# (a shell error that names this script's path, not the warning)
	case $3 in '' | *[!0-9]* | 0?*) ;; *) case $gt_now in '' | *[!0-9]* | 0?*) ;; *) GT_WALL=$((gt_now - $3)) ;; esac ;; esac
	case $GT_WALL in '' | -*) gt_warn "no wall time: the start time is not whole seconds, or the clock cannot be read or reads before it" ;; esac
	GT_TS=$(date -u +%Y-%m-%dT%H:%M:%SZ 2> /dev/null) || GT_TS=
	case $GT_TS in
		[0-9][0-9][0-9][0-9]-[0-9][0-9]-[0-9][0-9]T[0-9][0-9]:[0-9][0-9]:[0-9][0-9]Z) ;;
		*) gt_warn "the clock cannot be read (UTC)" ;;
	esac
	GT_HEAD=$(git rev-parse -q --verify HEAD 2> /dev/null) || GT_HEAD=
	GT_TREE=$(git rev-parse -q --verify 'HEAD^{tree}' 2> /dev/null) || GT_TREE=
	# (untracked files count, whatever the configuration says of them)
	if gt_st=$(git --no-optional-locks status --porcelain --untracked-files=normal 2> /dev/null); then
		GT_DIRTY=${gt_st:+true}
		GT_DIRTY=${GT_DIRTY:-false}
	else
		GT_DIRTY=null
	fi
	GT_LOAD1=$(sysctl -n vm.loadavg 2> /dev/null) || GT_LOAD1=
	GT_JOBS=${GATE_JOBS-} GT_JOBS_SET=${GATE_JOBS+1}
	GT_LOCK=${BENCH_LOCK-} GT_LOCK_SET=${BENCH_LOCK+1}
	# merge-gate.sh exports no marker (docs/runbook/TASK312.md): its
	# worktree's path is the only sign, and a direct run is never proven
	case $(pwd -P) in */devloop-merge-gate.*/wt) GT_MG=yes ;; *) GT_MG=unknown ;; esac
	export GT_OUTCOME GT_STATUS GT_LOAD0 GT_STEP GT_SEL GT_WALL GT_TS GT_HEAD GT_TREE GT_DIRTY GT_LOAD1 \
		GT_JOBS GT_JOBS_SET GT_LOCK GT_LOCK_SET GT_MG
	gt_ck=/dev/null
	[ -z "$5" ] || [ ! -f "$5" ] || [ ! -r "$5" ] || gt_ck=$5
	gt_line=$(awk '
		function js(s,   o, i, n, c, k) {
			o = ""
			n = length(s)
			for (i = 1; i <= n; i++) {
				c = substr(s, i, 1)
				k = ord[c]
				if (c == q) o = o bs q
				else if (c == bs) o = o bs bs
				else if (k < 32 || k > 126) o = o sprintf("\\u%04x", k)
				else o = o c
			}
			return q o q
		}
		function num(s) {
			if (s !~ /^[0-9]+$/) return "null"
			sub(/^0+/, "", s)
			return s == "" ? "0" : s
		}
		function hex(s) { return s ~ /^[0-9a-f]+$/ ? "\"" s "\"" : "null" }
		function opt(set, s) { return set == "1" ? js(s) : "null" }
		function load(s,   a, n, i, o) {
			gsub(/[{}]/, " ", s)
			if (split(s, a, " ") != 3) return "null"
			o = "["
			for (i = 1; i <= 3; i++) {
				if (a[i] !~ /^(0|[1-9][0-9]*)(\.[0-9]+)?$/) return "null"
				o = o (i > 1 ? "," : "") a[i]
			}
			return o "]"
		}
		BEGIN {
			for (i = 1; i < 256; i++) ord[sprintf("%c", i)] = i
			q = sprintf("%c", 34)
			bs = sprintf("%c", 92)
		}
		/^(ok|fail) [0-9]+ / {
			st = $1
			sec = $2
			match($0, /^[a-z]+ [0-9]+ /)
			nm = substr($0, RLENGTH + 1)
			ck = ck (ck == "" ? "" : ",") js(nm) ":" num(sec)
			if (st == "fail") fl = fl (fl == "" ? "" : ",") js(nm)
		}
		END {
			E["o"] = ENVIRON["GT_OUTCOME"]
			if (fl == "" && E["o"] == "fail" && ENVIRON["GT_STEP"] != "") fl = js(ENVIRON["GT_STEP"])
			n = split(ENVIRON["GT_SEL"], sl, "\n")
			sel = ""
			for (i = 1; i <= n; i++) if (sl[i] != "") sel = sel (sel == "" ? "" : ",") js(sl[i])
			ts = ENVIRON["GT_TS"]
			printf "{\"v\":1,\"ts\":%s,\"head\":%s,\"tree\":%s,\"outcome\":%s,\"status\":%s,\"wall_s\":%s,", \
				"\"" ts "\"", hex(ENVIRON["GT_HEAD"]), hex(ENVIRON["GT_TREE"]), \
				js(E["o"]), num(ENVIRON["GT_STATUS"]), num(ENVIRON["GT_WALL"])
			printf "\"dirty\":%s,", ENVIRON["GT_DIRTY"]
			printf "\"failed\":[%s],\"selection\":[%s],\"gate_jobs\":%s,\"bench_lock\":%s,", \
				fl, sel, opt(ENVIRON["GT_JOBS_SET"], ENVIRON["GT_JOBS"]), opt(ENVIRON["GT_LOCK_SET"], ENVIRON["GT_LOCK"])
			printf "\"load_start\":%s,\"load_end\":%s,\"merge_gate\":%s,\"checks\":{%s}}\n", \
				load(ENVIRON["GT_LOAD0"]), load(ENVIRON["GT_LOAD1"]), js(ENVIRON["GT_MG"]), ck
		}' "$gt_ck") && [ -n "$gt_line" ] || gt_warn "the line could not be made"
	{ printf '%s\n' "$gt_line" >> "$gt_f"; } 2> /dev/null || gt_warn "$gt_name cannot be written"
}

# gt_since <time>: the time as YYYY-MM-DDTHH:MM:SSZ in gt_s, or refused
gt_since() {
	case $1 in
		[0-9][0-9][0-9][0-9]-[0-9][0-9]-[0-9][0-9]) gt_s=${1}T00:00:00Z ;;
		[0-9][0-9][0-9][0-9]-[0-9][0-9]-[0-9][0-9]T[0-9][0-9]:[0-9][0-9]:[0-9][0-9]Z) gt_s=$1 ;;
		*) gt_usage "--since $1 is not YYYY-MM-DD or YYYY-MM-DDTHH:MM:SSZ" ;;
	esac
	gt_mo=${gt_s#????-}
	gt_mo=${gt_mo%%-*}
	gt_dd=${gt_s#????-??-}
	gt_dd=${gt_dd%%T*}
	gt_hh=${gt_s#*T}
	gt_hh=${gt_hh%%:*}
	gt_mi=${gt_s#*T??:}
	gt_mi=${gt_mi%%:*}
	gt_ss=${gt_s#*T??:??:}
	gt_ss=${gt_ss%Z}
	[ "$gt_mo" -ge 1 ] && [ "$gt_mo" -le 12 ] && [ "$gt_dd" -ge 1 ] && [ "$gt_dd" -le 31 ] &&
		[ "$gt_hh" -le 23 ] && [ "$gt_mi" -le 59 ] && [ "$gt_ss" -le 59 ] ||
		gt_usage "--since $1 is not a time"
}

gt_read() {
	gt_since "$1"
	gt_file || { echo "gate-times: no git directory here" >&2; exit 1; }
	if [ -e "$gt_f" ] && [ ! -f "$gt_f" ]; then
		echo "gate-times: $gt_name is not a regular file" >&2
		exit 1
	fi
	gt_in=$gt_f
	[ -e "$gt_f" ] || gt_in=/dev/null
	awk -v since="$gt_s" '
		/^[{]"v":1,"ts":"[0-9][0-9][0-9][0-9]-[0-9][0-9]-[0-9][0-9]T[0-9][0-9]:[0-9][0-9]:[0-9][0-9]Z","head":(null|"[0-9a-f]*"),"tree":(null|"[0-9a-f]*"),"outcome":"(pass|fail|signal|short)","status":(null|[0-9]+),"wall_s":[0-9]+,/ {
			if (substr($0, 14, 20) < since) next
			o = substr($0, index($0, ",\"outcome\":\"") + 12)
			o = substr(o, 1, index(o, "\"") - 1)
			w = substr($0, index($0, ",\"wall_s\":") + 10)
			s = substr(w, index(w, ",") + 1)
			w = substr(w, 1, index(w, ",") - 1) + 0
			t = substr($0, index($0, ",\"tree\":") + 8)
			t = substr(t, 1, index(t, ",") - 1)
			if (s ~ /^"dirty":true,/) dirty++
			else if (t == "null" || s !~ /^"dirty":(true|false),/) unknown++
			else {
				if (t in green) {
					if (!again[t]++) trees++
					rep[green[t]]++
					sec[green[t]] += w
				}
				# (what the next run of this tree comes after)
				green[t] = o == "pass" || o == "short"
			}
			k = ++n[o]
			# insertion sort, ascending
			while (k > 1 && v[o, k - 1] > w) { v[o, k] = v[o, k - 1]; k-- }
			v[o, k] = w
			runs++
			next
		}
		{ bad++; next }
		END {
			printf "gate-times: since %s: %d runs\n", since, runs
			split("pass fail signal short", os, " ")
			for (j = 1; j <= 4; j++) {
				o = os[j]
				c = n[o] + 0
				if (c == 0) { printf "%s: 0 runs\n", o; continue }
				if (c % 2) m = v[o, (c + 1) / 2]
				else m = (v[o, c / 2] + v[o, c / 2 + 1]) / 2
				printf "%s: %d runs, median %s s, max %d s\n", o, c, m, v[o, c]
			}
			printf "same tree again: %d trees, %d runs beyond the first, %d s: %d after a green run, %d s; %d after a red or stopped one, %d s\n", \
				trees, rep[1] + rep[0], sec[1] + sec[0], rep[1], sec[1], rep[0], sec[0]
			printf "same tree again, not compared: %d runs with uncommitted changes, %d unknown (no tree, or no field \"dirty\")\n", dirty, unknown
			printf "gate-times: %d lines skipped: they do not parse\n", bad
		}' "$gt_in"
}

case ${1:-} in
	record)
		shift
		gt_record "$@"
		;;
	--since)
		[ $# -eq 2 ] || gt_usage "--since takes one time"
		gt_read "$2"
		;;
	*) gt_usage "no --since" ;;
esac && _ok=1
