#!/bin/sh
# tests/check-bounded-run.sh -- one bounded-run primitive in the harness
# (FIX122, finding AR-14 of docs/reviews/2026-11-17-fork-window.md).
#
# bench_bounded and bench_stop_group (scripts/bench/core/common.sh), over
# the process supervisor (scripts/lib/supervise.c, TASK221), are meant to
# be the only code under scripts/ that runs a command with a wall time and
# stops it with TERM, a grace period and KILL; the gate's scheduler
# (scripts/gate-checks.sh) runs its checks under the supervisor too. This
# check holds
# that in three parts:
#
#   guard   a lint over the common spellings, which a reviewer keeps
#           honest; it is no trust boundary. Every line of every file
#           under scripts/ is read, here-doc bodies, strings and comments
#           included (a file it cannot read is a failure). A line the rules
#           below refuse passes only with the marker comment
#           "# bounded-run: allowed: <reason>" at its end, and MARKED pins
#           each file's reasons, by their exact text, unique in the file.
#           Each caller (pins.sh, ios-sim.sh, ios-device.sh, the quake2
#           adapter) must run its commands through the primitive: the three
#           scripts source it, none of the four defines a bench_* function
#           of its own (bench_on_signal, the primitive's hook, aside), and
#           none sends a signal itself (any kill, pkill or killall,
#           unmarked). A file that copies the primitive into a tree (a cp
#           or copy line naming common.sh) names its supervisor too
#           (supervise.sh, or BENCH_SV_LIB), or the copy's bounded runs
#           stop (TASK221).
#   mutants each one literal change to a copy of scripts/ must be refused,
#           in its own file and for its own rule.
#   pyprobe the same for the Python helper, scripts/lib/bounded.py, and ten
#           mutants of it, each failing its own case (part 4 below).
#   probe   the disposition probe, the behavioural proof: each caller runs
#           a stand-in (a child that starts a grandchild; both live while a
#           flag file exists, so no verdict depends on the host's speed),
#           and the caller gets TERM, INT or KILL, or its wall time runs
#           out; and ios-sim gets a second TERM in its cleanup's late
#           bounded call. What is left running is read once the caller has
#           exited, then the flag is removed and the stand-ins end by
#           themselves.
#
# What the guard matches. It reads logical lines: a shell line that ends
# in an odd number of backslashes goes on (a whole-line comment does not),
# and a Python line goes on while a parenthesis is open (50 lines at most; a
# whole-line comment inside it does not end the join, and is read on its
# own). A bench_* definition is matched at the start of a logical line or
# after ; & | ( ) { or }. Each is lowered and its " and ' deleted, so kill -s "KILL" is kill -s
# kill. A number may have leading zeros (-09, -00). A KILL is kill, pkill
# or killall with -9, -KILL, -SIGKILL, -s KILL, -s 9, -n 9 or --signal
# KILL (or 9), and timeout with -s KILL (or 9), any prefix of --signal
# naming KILL or 9 (--sig=KILL), -k, or any prefix of --kill-after
# (--kill=1). In a .py file a KILL is also the word SIGKILL (signal.SIGKILL,
# signal.Signals.SIGKILL, from signal import SIGKILL), .kill() (Popen),
# Signals(9), send_signal(9), and kill or killpg (os.kill, os.killpg) with
# 9 as the last argument (a trailing comma allowed), through one level of
# nested parentheses; and subprocess.run, call, check_call or check_output
# with a timeout= on the logical line, whose KILL on the timeout goes to the
# direct child only (FIX186, slice 2): every Python command with a time
# limit goes through scripts/lib/bounded.py, which stops its process group
# TERM first, and whose one KILL is the one marked Python line. A liveness test is kill -0, kill -s 0, kill -n 0,
# kill -EXIT or kill -s EXIT on a shell line that is not a whole-line
# comment. A variable signal is kill, pkill or killall whose first argument
# is a parameter or a command substitution ($ or a backtick), alone or
# after - or -SIG (kill -"$sig", kill -$sig, kill -SIG"$sig", kill
# -`cmd`, kill $flag "$p", kill "$@", and so kill "$pid" too), or with -s,
# -n or --signal followed by one, a SIG prefix allowed (kill -s "$sig",
# kill -s "${sig}", kill -s SIG"$sig", kill -s `cmd`), anywhere on a shell
# line, comments included: the guard cannot trace what the variable holds,
# and it can hold KILL (card FIX186, #699), so every one outside the
# primitive is refused unless marked. The word is matched wherever it
# stands, so a KILL passed to a function (signal_it KILL "$p") is refused
# too. A group after --
# (kill -s TERM -- "-$pgid") is no signal; pkill's -s (a session) is
# refused too.
# A marker followed by a quote is in a string, so it is no marker;
# a marked line holds one kill, pkill, killall or timeout word or Python
# KILL form at most.
#
# What the pinned reasons guarantee: every marked line carries a reason
# the check lists for its file, each listed reason is on exactly one line,
# and each marked line refuses something. So a marker with a new reason
# needs an edit to MARKED, and so does one taken away. They do not tell
# which line a reason is on: a KILL removed and another added elsewhere
# with the same reason passes, and it is the reviewer who reads the diff.
#
# What the guard does not see, and so does not claim: a variable signal
# to timeout (timeout -s "$sig"); a liveness test through a
# function (bench_pid_alive); a subprocess function imported under another
# name (from subprocess import run), and Popen.kill() reached through
# subprocess.run's own cleanup on an exception (a run with no timeout);
# other languages (Perl, Ruby); Python inside a shell -c string; eval'd or
# constructed text; a backslash inside the command word (k\ill); gtimeout;
# a parenthesis inside a Python string, which the join counts. The source
# rule below ignores order and dead code: an assignment after the source,
# or inside if false, passes.
#
# A source of the primitive is a line . "$<var>/scripts/bench/core/common.sh",
# or . "$<v>" where the name <v> occurs once in the whole file other than
# as $<v> or ${<v>}, in the line <v>="$<var>/scripts/bench/core/common.sh"
# (export, local or readonly before it allowed). A line in a here-doc body
# is no source and no such assignment. Here-docs are tracked for this rule
# alone: a << whose word cannot be read (an odd quote, nothing after it)
# ends the search for a source in that file (fails closed), and a source
# line inside a multi-line quoted string is not told from code.
#
# CHECK_BOUNDED_RUN_MUTANTS=0 (TASK257) runs the guard, the probes and the
# supervisor cases and leaves out the mutants' runs (the guard's, the
# supervisor cases' and the Python helper's): each mutant is still made in
# its copy, and one that no longer applies still fails. Unset, or any other
# value, every mutant runs. Only the gate's selection sets it
# (scripts/test.sh and scripts/ci-checks.sh, from the "mutants" lines of
# tests/ci-map.txt), when no file the mutants edit changed; a push to main
# and the nightly run never set it.
#
# Usage: tests/check-bounded-run.sh            the three parts, on this tree
#        tests/check-bounded-run.sh guard <root>   the guard alone on <root>
#        tests/check-bounded-run.sh probe <root>   the probe alone on <root>,
#                                                  printed, not judged
#        tests/check-bounded-run.sh pyprobe <root> the Python helper probe
#                                                  alone, printed, not judged
# POSIX sh (dash, bash 3.2). Needs python3 (SIGINT reset), perl-free.
set -u
LC_ALL=C
export LC_ALL
me=check-bounded-run
here=$(cd "$(dirname "$0")/.." && pwd -P) || exit 1
mskip=
if [ "${CHECK_BOUNDED_RUN_MUTANTS:-}" = 0 ]; then mskip=1; fi
nskip=0

# The marked lines ("# bounded-run: allowed: <reason>" at the end of the
# line): one per entry, the file and the exact reason text after the
# marker, which is unique within its file. A file not listed holds none.
# A marker whose reason is not listed, a listed reason no line carries, a
# reason on two lines, and a marker on a line no rule refuses each fail.
# There is no whole-file entry.
MARKED='
scripts/bench/core/common.sh the primitive: bench_pid_alive
scripts/bench/core/lock.sh the lock: its holder group still has a member; it signals none
scripts/bench/core/lock.sh the lock: a recorded group still has a member; it signals none
scripts/bench/core/lock.sh the lock: the group its supervisor named still has a member; it signals none
scripts/lib/supervise.sh sv_wait: its own supervisor is there
scripts/test.sh the gate parent watch: it polls the caller, and sends TERM only
scripts/ios-sim.sh selftest: the fake xcrun terminate, only the app it started
scripts/ios-sim.sh selftest: ends the fake hung call it checked
scripts/ios-sim.sh selftest: a hung call ps cannot name
scripts/ios-sim.sh selftest: waits for the fake hung read
scripts/ios-sim.sh selftest: sends the signal under test
scripts/ios-sim.sh selftest: waits for the script under test
scripts/ios-sim.sh selftest: the script under test outlived the signal
scripts/ios-sim.sh selftest: ends the script under test that hung
scripts/ios-sim.sh selftest: ends the fake hung launcher read it checked
scripts/ios-sim.sh selftest: a hung launcher read ps cannot name
scripts/ios-sim.sh selftest: ends the decoy it checked
scripts/ios-sim.sh selftest: a decoy ps cannot name
scripts/ios-sim.sh selftest: the term mutant signals the decoy the fake started
scripts/ios-sim.sh selftest: waits for a wrongly sent signal to show
scripts/ios-sim.sh selftest: the stale pid must still run
scripts/ios-sim.sh selftest: ends its own sleep
scripts/ios-device.sh selftest: sends INT under test to the group of the script
scripts/ios-device.sh selftest: sends the signal under test
scripts/ios-device.sh selftest: waits for the script under test
scripts/ios-device.sh selftest: the script under test outlived the signal
scripts/ios-device.sh selftest: ends the script under test that hung
scripts/ios-device.sh selftest: the fake hanging step outlived the script
scripts/ios-device.sh selftest: ends the fake hanging step
scripts/lib/bounded.py the helper: stop, the KILL after the grace
'

W=
cleanup() { if [ -n "$W" ]; then chmod -R u+rwx "$W" 2> /dev/null; rm -rf "$W"; fi; }
trap cleanup EXIT
trap 'cleanup; exit 130' INT
trap 'cleanup; exit 143' TERM
trap 'cleanup; exit 129' HUP
W=$(mktemp -d "${TMPDIR:-/tmp}/check-bounded-run.XXXXXX") || exit 1

# pinned <rel>: the marker reasons MARKED pins for <rel>, one per line
pinned() {
	printf '%s\n' "$MARKED" | awk -v f="$1" '$1 == f { sub(/^[^ ]+ /, ""); print }'
}

# scan_file <root> <rel>: one line per finding, "<rel>:<line>: <rule>"
scan_file() {
	PINNED=$(pinned "$2") awk -v rel="$2" '
	BEGIN {
		py = (rel ~ /\.py$/)
		caller = (rel ~ /^scripts\/((pins|ios-sim|ios-device)\.sh|bench\/adapters\/quake2\.sh)$/)
		src = (rel ~ /^scripts\/(pins|ios-sim|ios-device)\.sh$/)
		S = "[ \t,]"
		K = "(sig)?kill"
		N9 = "0*9"
		KILLRE = "(^|[^a-z0-9_.-])(kill|pkill|killall)" S "+[^;&|]*(-" N9 "|-" K "|-[sn]" S "*(" K "|" N9 ")|--signal" S "*=?" S "*(" K "|" N9 "))([^a-z0-9_]|$)"
		# any prefix of --signal that names KILL, any prefix of --kill-after
		TOSRE = "(^|[^a-z0-9_.-])timeout" S "+[^;&|]*(-s" S "*(" K "|" N9 ")|--s(i(g(n(a(l)?)?)?)?)?" S "*=?" S "*(" K "|" N9 "))([^a-z0-9_]|$)"
		TOKRE = "(^|[^a-z0-9_.-])timeout" S "+[^;&|]*(-k|--k(i(l(l(-(a(f(t(e(r)?)?)?)?)?)?)?)?)?)([^a-z_-]|$)"
		ZERORE = "(^|[^a-z0-9_.-])kill[ \t]+(-0+|-[sn][ \t]*0+|--signal[ \t=]*0+|-(sig)?exit|-s[ \t]*(sig)?exit)([^a-z0-9_]|$)"
		# a signal through a variable or a command substitution ($ or a
		# backtick, a SIG prefix allowed): the first argument -$v, -sig$v
		# or $v itself, or -s, -n or --signal and $v anywhere on the line
		# (after -- it is a group, not this)
		VARSIG1 = "(^|[^a-z0-9_.-])(kill|pkill|killall)" S "+(-(sig)?)?[$`]"
		VARSIG2 = "(^|[^a-z0-9_.-])(kill|pkill|killall)" S "+([^;&|]*" S ")?(-[sn]" S "*|--signal" S "*=?" S "*)(sig)?[$`]"
		ANYRE = "(^|[^a-z0-9_.-])(kill|pkill|killall)([^a-z0-9_-]|$)"
		WORDRE = "(^|[^a-z0-9_.-])(kill|pkill|killall|timeout)([^a-z0-9_-]|$)"
		PY1 = "(^|[^a-z0-9_])sigkill([^a-z0-9_]|$)"
		PY2 = "\\.kill[ \t]*\\([ \t]*\\)"
		PY3 = "signals[ \t]*\\([ \t]*0*9[ \t]*,?[ \t]*\\)"
		PY4 = "send_signal[ \t]*\\([^)0-9]*0*9[ \t]*,?[ \t]*\\)"
		PY5 = "(^|[^a-z0-9_])kill(pg)?[ \t]*\\(([^()]|\\([^()]*\\))*,[ \t]*0*9[ \t]*,?[ \t]*\\)"
		# a subprocess call with a timeout: on the timeout it KILLs the direct child only
		PY6 = "(^|[^a-z0-9_])subprocess[ \t]*\\.[ \t]*(run|call|check_call|check_output)[ \t]*\\(.*(^|[^a-z0-9_])timeout[ \t]*="
		BDEF = "(^|[;&|(){}])[ \t]*bench_[A-Za-z0-9_]*[ \t]*\\(\\)"
		LIT = "\"\\$[A-Za-z_][A-Za-z0-9_]*/scripts/bench/core/common\\.sh\""
		hn = 0; hi = 0; lost = 0; acc = ""; depth = 0
		np = split(ENVIRON["PINNED"], PR, "\n")
		for (i = 1; i <= np; i++) if (PR[i] != "") PIN[PR[i]] = 1
	}
	function say(what, ln) { hit = 1; if (!mk) printf "%s:%d: %s\n", rel, ln, what }
	# count(s, re): how many times re matches in s, a boundary character shared
	function count(s, re,    n) {
		n = 0
		while (match(s, re)) { n++; s = substr(s, RSTART + (RLENGTH > 1 ? RLENGTH - 1 : 1)) }
		return n
	}
	function lower(s) { s = tolower(s); gsub(/["\047]/, "", s); return s }
	# bdefs(s): 1 if s defines a bench_* function other than bench_on_signal,
	# the hook of the primitive; every definition on the line is looked at
	function bdefs(s,    t) {
		while (match(s, BDEF)) {
			t = substr(s, RSTART, RLENGTH)
			sub(/^[^b]*/, "", t)
			sub(/[ \t]*\(\)$/, "", t)
			if (t != "bench_on_signal") return 1
			s = substr(s, RSTART + RLENGTH)
		}
		return 0
	}
	# check(line, ln): the rules on one logical line, which starts at line ln
	function check(line, ln,    lc, t, nw) {
		mk = 0
		hit = 0
		if (match(line, /# bounded-run: allowed: [^ \t#][^#]*$/)) {
			t = substr(line, RSTART + 24)
			sub(/[ \t]+$/, "", t)
			if (t ~ /["\047`]/) printf "%s:%d: a bounded-run marker followed by a quote (in a string, not a comment)\n", rel, ln
			else {
				mk = 1
				R[t]++
				RL[t] = ln
				nw = count(lower(substr(line, 1, RSTART - 1)), WORDRE)
				if (py) nw += count(lower(substr(line, 1, RSTART - 1)), PY1) + count(lower(substr(line, 1, RSTART - 1)), PY2) + count(lower(substr(line, 1, RSTART - 1)), PY3) + count(lower(substr(line, 1, RSTART - 1)), PY4) + count(lower(substr(line, 1, RSTART - 1)), PY5) + count(lower(substr(line, 1, RSTART - 1)), PY6)
				if (nw > 1) printf "%s:%d: a marked line with %d kill, pkill, killall or timeout words or Python KILL forms (a marker covers one)\n", rel, ln, nw
			}
		}
		lc = lower(line)
		if (lc ~ KILLRE || lc ~ TOSRE || lc ~ TOKRE) say("a KILL outside the bounded-run primitive", ln)
		else if (py && (lc ~ PY1 || lc ~ PY2 || lc ~ PY3 || lc ~ PY4 || lc ~ PY5))
			say("a KILL outside the bounded-run primitive", ln)
		if (py && lc ~ PY6) say("a subprocess call with a timeout outside the bounded-run primitive (its KILL goes to the direct child only; use scripts/lib/bounded.py)", ln)
		if (!py && (lc ~ VARSIG1 || lc ~ VARSIG2)) say("a signal named through a variable outside the bounded-run primitive (it can hold KILL)", ln)
		if (!py && line !~ /^[ \t]*#/ && lc ~ ZERORE) say("a kill -0 liveness test outside the bounded-run primitive (the shape of a polling loop)", ln)
		if (caller && lc ~ ANYRE) say("a caller that sends a signal itself, not through the primitive", ln)
		if (mk && !hit) printf "%s:%d: a bounded-run marker on a line no rule refuses\n", rel, ln
		if (caller && line !~ /^[ \t]*#/ && bdefs(line))
			printf "%s:%d: a caller that defines a bench_* function of its own\n", rel, ln
		if (caller && line !~ /^[ \t]*#/ && line ~ /(^|[^A-Za-z0-9_])bench_bounded([ \t]|$)/) uses = 1
	}
	{
		line = $0
		L[NR] = line
		# the logical line: a shell line that ends in an odd number of
		# backslashes goes on (a whole-line comment does not), and so does
		# a Python line inside an open parenthesis (counted with quotes
		# deleted, a whole-line comment not counted), for 50 lines at most
		if (acc == "") an = NR
		bs = line
		cont = (match(bs, /\\+$/) && RLENGTH % 2 == 1 && !(acc == "" && !py && line ~ /^[ \t]*#/))
		if (cont) bs = substr(bs, 1, length(bs) - 1)
		if (py && line ~ /^[ \t]*#/ && depth > 0) {
			# a whole-line comment inside an open parenthesis does not end the
			# join; it is read on its own and not joined
			if (NR - an < 50) { check(line, NR); next }
			depth = 0
		}
		if (py && line !~ /^[ \t]*#/) {
			t = lower(line)
			depth += gsub(/\(/, "", t)
			t = lower(line)
			depth -= gsub(/\)/, "", t)
			if (depth < 0) depth = 0
			if (depth > 0 && NR - an < 50) cont = 1
			else depth = 0
		}
		if (cont) acc = acc bs " "
		else { check(acc line, an); acc = "" }
		if (!src) next
		# the source rule: here-doc bodies tracked, for this rule alone
		IB[NR] = 0
		if (hn > 0) {
			IB[NR] = 1
			t = line
			if (hs[hi]) sub(/^\t+/, "", t)
			if (t == hw[hi]) { hi++; if (hi > hn) { hn = 0; hi = 0 } }
			next
		}
		if (!lost && line ~ ("^[ \t]*\\.[ \t]+" LIT "[ \t]*$")) sourced = 1
		if (!lost && match(line, /^[ \t]*\.[ \t]+"\$[A-Za-z_][A-Za-z0-9_]*"[ \t]*$/)) {
			v = line; sub(/^[ \t]*\.[ \t]+"\$/, "", v); sub(/"[ \t]*$/, "", v); via[v] = NR
		}
		s = line
		while ((p = index(s, "<<")) > 0) {
			s = substr(s, p + 2)
			if (substr(s, 1, 1) == "<") { s = substr(s, 2); continue }
			dash = 0
			if (substr(s, 1, 1) == "-") { dash = 1; s = substr(s, 2) }
			sub(/^[ \t]*/, "", s)
			if (!match(s, /^[^ \t;&|<>()]+/)) { lost = 1; break }
			w = substr(s, 1, RLENGTH); s = substr(s, RLENGTH + 1)
			q1 = w; q2 = w
			if (gsub(/\047/, "", q1) % 2 || gsub(/"/, "", q2) % 2) { lost = 1; break }
			gsub(/["\047\\]/, "", w)
			if (w == "") { lost = 1; break }
			hn++; hw[hn] = w; hs[hn] = dash
			if (hi == 0) hi = 1
		}
	}
	END {
		if (acc != "") check(acc, an)
		for (t in R) {
			if (!(t in PIN)) printf "%s:%d: a bounded-run marker whose reason the check does not pin: %s\n", rel, RL[t], t
			else if (R[t] > 1) printf "%s:%d: the marker reason \"%s\" is on %d lines; a pinned reason marks one\n", rel, RL[t], t, R[t]
		}
		for (t in PIN) if (!(t in R)) printf "%s:0: the check pins the marker reason \"%s\", and no line carries it\n", rel, t
		if (rel == "scripts/bench/adapters/quake2.sh" && !uses) printf "%s:0: the adapter does not run the engine through bench_bounded\n", rel
		if (!src) exit
		for (v in via) {
			n = 0; good = 0
			for (i = 1; i <= NR; i++) {
				r = L[i]; off = 0
				while (match(r, "(^|[^A-Za-z0-9_])" v "([^A-Za-z0-9_]|$)")) {
					b = (RSTART == 1 && substr(r, 1, length(v)) == v) ? RSTART : RSTART + 1
					pre = substr(r, 1, b - 1); post = substr(r, b + length(v))
					if (!(pre ~ /\$$/ || (pre ~ /\$\{$/ && post ~ /^\}/))) {
						n++
						if (!IB[i] && r ~ ("^[ \t]*((export|local|readonly)[ \t]+)?" v "=" LIT "[ \t]*$")) good = 1
					}
					r = substr(r, b + length(v))
				}
			}
			if (n == 1 && good) sourced = 1
			else printf "%s:%d: a source through $%s, a name not assigned exactly once, to the literal path of the primitive (%d uses other than $%s)\n", rel, via[v], v, n, v
		}
		if (!sourced) printf "%s:0: a caller that does not source the bounded-run primitive (scripts/bench/core/common.sh)\n", rel
	}' "$1/$2"
}

# guard <root>: every finding under <root>/scripts; false when there is one.
# find runs on its own: a status other than 0, or anything on its standard
# error (a directory it cannot read), is a failure (fails closed)
guard() {
	_g_bad=0
	_g_raw=$W/files.raw.$$
	_g_err=$W/files.err.$$
	_g_list=$W/files.$$
	_g_fs=0
	(cd "$1" && exec find scripts -type f) > "$_g_raw" 2> "$_g_err" || _g_fs=$?
	if [ "$_g_fs" -ne 0 ] || [ -s "$_g_err" ]; then
		echo "scripts:0: cannot list every file (find exited $_g_fs: $(head -n 1 "$_g_err")) (the guard fails closed)"
		_g_bad=1
	fi
	sort "$_g_raw" > "$_g_list" || return 1
	[ -s "$_g_list" ] || { echo "$me: no files under $1/scripts"; return 1; }
	while IFS= read -r _g_f; do
		if [ ! -r "$1/$_g_f" ]; then
			echo "$_g_f:0: cannot be read (the guard fails closed)"
			_g_bad=1
			continue
		fi
		_g_o=$(scan_file "$1" "$_g_f") || { echo "$_g_f:0: the scan failed"; _g_bad=1; continue; }
		if [ -n "$_g_o" ]; then
			printf '%s\n' "$_g_o"
			_g_bad=1
		fi
		_g_o=$(copies_sv "$1" "$_g_f") || { echo "$_g_f:0: the copy scan failed"; _g_bad=1; continue; }
		if [ -n "$_g_o" ]; then
			printf '%s\n' "$_g_o"
			_g_bad=1
		fi
	done < "$_g_list"
	return "$_g_bad"
}

# copies_sv <root> <file>: a file that copies the primitive into a tree (a
# line, not a whole-line comment, that names common.sh and cp or copy)
# names its supervisor too (supervise.sh, or BENCH_SV_LIB, on a line that is
# not a whole-line comment): bench_bounded finds scripts/lib/supervise.sh
# beside the copy, and without it the tree's every bounded run stops,
# "cannot find the process supervisor" (TASK221, gate round 1: the stub
# tree of scripts/pins/rtvar.py's selftest)
copies_sv() {
	awk -v rel="$2" '
	/^[ \t]*#/ { next }
	/common\.sh/ && /(cp |copy)/ { if (!at) at = FNR }
	/supervise\.sh|BENCH_SV_LIB/ { sv = 1 }
	END { if (at && !sv) printf "%s:%d: a tree copy of the bounded-run primitive without its supervisor, scripts/lib/supervise.sh\n", rel, at }' "$1/$2"
}

# mutant <name> <file> <expected rule> <old> <new> [<old2> <new2>]: a copy
# of scripts/ with one change (two edits at most); the guard must refuse it
# with a finding in <file> that holds <expected rule>, so a refusal for any
# other reason (a standing failure) never counts
nmut=0
fails=
mutant() {
	_m_n=$1 _m_f=$2 _m_x=$3
	shift 3
	_m_d=$W/m-$_m_n
	rm -rf "$_m_d"
	mkdir -p "$_m_d" && cp -R "$here/scripts" "$_m_d/scripts" || { fails="$fails $_m_n"; return; }
	case $_m_n in
	unreadable) chmod 000 "$_m_d/$_m_f" ;;
	unreadable-dir)
		mkdir -p "$_m_d/scripts/zz-hidden" && printf 'kill -9 "$$"\n' > "$_m_d/scripts/zz-hidden/x.sh" && chmod 000 "$_m_d/scripts/zz-hidden"
		;;
	*)
		python3 -I -c 'import sys
p = sys.argv[1]
s = open(p).read()
a = sys.argv[2:]
for old, new in zip(a[0::2], a[1::2]):
    if old == "": s = s + new; continue
    if s.count(old) != 1: sys.exit("the mutant does not apply: %d" % s.count(old))
    s = s.replace(old, new)
open(p, "w").write(s)' "$_m_d/$_m_f" "$@" || { echo "$me: FAIL: mutant $_m_n does not apply"; fails="$fails $_m_n"; return; }
		;;
	esac
	# the mutants left out: made, and not run
	if [ -n "$mskip" ]; then
		chmod -R u+rwx "$_m_d" 2> /dev/null
		nskip=$((nskip + 1))
		return
	fi
	_m_o=$(guard "$_m_d" 2>&1) && { echo "$me: FAIL: mutant $_m_n was not refused"; fails="$fails $_m_n"; }
	chmod -R u+rwx "$_m_d" 2> /dev/null
	_m_hit=$(printf '%s\n' "$_m_o" | grep -F -e "$_m_f:" | grep -F -e "$_m_x" | head -n 1)
	if [ -z "$_m_hit" ]; then
		echo "$me: FAIL: mutant $_m_n was not refused for \"$_m_x\" in $_m_f; the guard said: $(printf '%s\n' "$_m_o" | head -n 2 | tr '\n' ' ')"
		fails="$fails $_m_n"
		return
	fi
	nmut=$((nmut + 1))
	echo "$me: mutant $_m_n: refused ($_m_hit)"
}

# ---- the disposition probe ----------------------------------------------

# standin <dir>: the stand-in command: records its pid, starts a grandchild
# that records its own, and both live while <dir>/flag exists; with
# PROBE_TAG, the pid files are <tag>child.pid and <tag>gc.pid
mk_standin() {
	cat > "$1" << 'EOF'
#!/bin/sh
d=${PROBE_DIR:?}
t=${PROBE_TAG:-}
echo $$ > "$d/${t}child.pid"
sh -c 'echo $$ > "$1/$2gc.pid"; while [ -e "$1/flag" ]; do sleep 0.1; done' gc "$d" "$t" &
while [ -e "$d/flag" ]; do sleep 0.1; done
wait
EOF
	chmod +x "$1"
}

# verdict <pid file>: "runs" or "gone"
verdict() {
	_v=$(cat "$1" 2> /dev/null) || { echo none; return; }
	if kill -0 "$_v" 2> /dev/null; then echo runs; else echo gone; fi
}

# settle <pid file> <ticks>: waits, at most <ticks> tenths of a second,
# while the pid answers kill -0: an exited process answers until it is
# reaped (FIX216); one that was not stopped runs on to the bound
settle() {
	_st_n=0
	while [ "$(verdict "$1")" = runs ] && [ "$_st_n" -lt "$2" ]; do
		sleep 0.1
		_st_n=$((_st_n + 1))
	done
}

# reaped <pid file> <ticks>: waits, at most <ticks> tenths of a second,
# while the pid is a process that has exited and is not yet reaped (ps
# says Z), so that kill -0 then reads it gone (FIX277). A live process is
# not waited for: where a stand-in left running is the expected failure (the
# Python helper's mutants), the read costs nothing, where settle would wait
# its whole bound.
reaped() {
	_rp_n=0
	while [ "$_rp_n" -lt "$2" ]; do
		_rp_p=$(cat "$1" 2> /dev/null) || return 0
		case $(ps -o stat= -p "$_rp_p" 2> /dev/null | tr -d ' ') in Z*) ;; *) return 0 ;; esac
		sleep 0.1
		_rp_n=$((_rp_n + 1))
	done
}

# mk_slowstandin <file> [<tag>]: a stand-in whose grandchild a slow reaper
# makes (FIX216, FIX277): it records its pid in <tag>child.pid, asks the
# reaper (<tag>reap.req, its process group) for the grandchild, and lives
# while the flag exists
mk_slowstandin() {
	printf '%s\n' '#!/bin/sh' 'd=${PROBE_DIR:?}' "t=${2:-}" \
		'echo $$ > "$d/${t}child.pid"' \
		'ps -o pgid= -p $$ | tr -d " " > "$d/${t}reap.tmp" && mv "$d/${t}reap.tmp" "$d/${t}reap.req"' \
		'while [ -e "$d/flag" ]; do sleep 0.1; done' > "$1"
	chmod +x "$1"
}

# mk_reaper <file>: the slow reaper, run as python3 -I <file> <dir> <tag>
# [own]. Once <dir>/<tag>reap.req names a process group, it forks the
# grandchild, which joins that group, records its pid in <tag>gc.pid and
# lives while <dir>/flag exists. It waits for the grandchild's exit (kqueue
# NOTE_EXIT, no reap) and reaps it only 2 s later, as a slow launchd would:
# until then the exited grandchild still answers kill -0. With "own" (the
# reaper is a stand-in's child, in the stand-in's session: bounded.py starts
# its command in a session of its own) it first leaves for a group of its
# own, so a signal to the stand-in's group does not reach it, and the
# grandchild writes each TERM to <dir>/gc.rec and exits 143.
mk_reaper() {
	cat > "$1" << 'EOF'
import os, select, signal, sys, time
d, tag = sys.argv[1], sys.argv[2]
own = sys.argv[3:] == ["own"]
if own:
    os.setpgid(0, 0)
req = d + "/" + tag + "reap.req"
while os.path.exists(d + "/flag") and not os.path.exists(req):
    time.sleep(0.05)
if not os.path.exists(req):
    sys.exit(0)
pg = int(open(req).read())
pid = os.fork()
if pid == 0:
    try:
        if own:
            def rec(signum, frame):
                with open(d + "/gc.rec", "a") as f:
                    f.write("TERM\n")
                os._exit(143)
            signal.signal(signal.SIGTERM, rec)
        os.setpgid(0, pg)
        with open(d + "/" + tag + "gc.tmp", "w") as f:
            f.write("%d\n" % os.getpid())
        os.rename(d + "/" + tag + "gc.tmp", d + "/" + tag + "gc.pid")
        while os.path.exists(d + "/flag"):
            time.sleep(0.1)
    finally:
        os._exit(0)
kq = select.kqueue()
kq.control([select.kevent(pid, select.KQ_FILTER_PROC, select.KQ_EV_ADD, select.KQ_NOTE_EXIT)], 0)
kq.control(None, 1)
time.sleep(2)
os.waitpid(pid, 0)
EOF
}

# leak <ticks>: a real leak (FIX277): the stand-in started by this shell and
# stopped by nothing, read through settle (<ticks>) and reaped (300) as the
# probes read theirs. Both live while the flag exists, so the line must be
# "leak: child runs; grandchild runs" at any bound: neither wait calls a
# live process gone (the settle-gone and reaped-gone mutants, in
# docs/runbook/FIX277.md).
leak() {
	_lk_d=$W/leak
	rm -rf "$_lk_d"
	mkdir -p "$_lk_d" || return 1
	: > "$_lk_d/flag"
	mk_standin "$_lk_d/standin"
	PROBE_DIR=$_lk_d "$_lk_d/standin" < /dev/null > /dev/null 2>&1 &
	_lk_c=$!
	_lk_n=0
	while { [ ! -s "$_lk_d/child.pid" ] || [ ! -s "$_lk_d/gc.pid" ]; } && [ "$_lk_n" -lt 600 ]; do
		sleep 0.1
		_lk_n=$((_lk_n + 1))
	done
	settle "$_lk_d/child.pid" "$1"
	settle "$_lk_d/gc.pid" "$1"
	reaped "$_lk_d/child.pid" 300
	reaped "$_lk_d/gc.pid" 300
	printf 'leak: child %s; grandchild %s\n' "$(verdict "$_lk_d/child.pid")" "$(verdict "$_lk_d/gc.pid")"
	rm -f "$_lk_d/flag"
	wait "$_lk_c" 2> /dev/null
}

# probe_one <root> <caller> <case> [<variant> [<ticks>]]: one line: the
# caller's exit, the child's and the grandchild's state once it has exited.
# Each stand-in is read once it has ended, waited for (settle) up to <ticks>
# tenths of a second (300): the grandchild's parent is gone once the group
# is stopped, so launchd reaps it at its own pace, and an exited, unreaped
# grandchild still answers kill -0 (FIX277, as FIX216 for the late probe).
# One that was not stopped lives while the flag exists, so it still runs at
# the bound. With <variant> "slow" the grandchild is made and reaped 2 s
# after its exit by a reaper outside the group (mk_reaper); its line is
# "<caller> <case> slow: ...". With ticks 0 that is the read before FIX277,
# which must see the grandchild run (the settle-one mutant).
probe_one() {
	_p_v=${4:-} _p_k=${5:-300} _p_r=
	_p_d=$W/p-$2-$3${_p_v:+-$_p_v}-$(basename "$1")
	rm -rf "$_p_d"
	mkdir -p "$_p_d/bin" "$_p_d/gd/baseq2" "$_p_d/store" "$_p_d/tmp" || return 1
	: > "$_p_d/flag"
	if [ "$_p_v" = slow ]; then
		mk_slowstandin "$_p_d/bin/standin"
		mk_reaper "$_p_d/reaper.py"
		python3 -I "$_p_d/reaper.py" "$_p_d" "" < /dev/null > "$_p_d/reaper.log" 2>&1 &
		_p_r=$!
	else
		mk_standin "$_p_d/bin/standin"
	fi
	_p_lim=600
	[ "$3" = wall ] && _p_lim=2
	case $2 in
	pins)
		set -- "$1" "$2" "$3" env BENCH_LOCK=0 PINS_BIN="$_p_d/bin/standin" PINS_BASEDIR="$_p_d/gd" PINS_STORE="$_p_d/store" \
			PINS_TIMEOUT="$_p_lim" /bin/bash "$1/scripts/pins.sh" record gl1 world
		;;
	ios-device)
		cp "$_p_d/bin/standin" "$_p_d/bin/xcrun"
		_p_a=$_p_d/Quake2.app
		mkdir -p "$_p_a/_CodeSignature" && : > "$_p_a/quake2" && : > "$_p_a/embedded.mobileprovision" && : > "$_p_a/_CodeSignature/CodeResources"
		printf '%s\n' '<?xml version="1.0" encoding="UTF-8"?>' '<plist version="1.0"><dict><key>CFBundleIdentifier</key><string>org.example.probe</string></dict></plist>' > "$_p_a/Info.plist"
		set -- "$1" "$2" "$3" env PATH="$_p_d/bin:$PATH" TMPDIR="$_p_d/tmp" IOS_DEVICE_INSTALL_SECONDS="$_p_lim" IOS_APP="$_p_a" \
			FAKE_STATE="$_p_d" /bin/bash "$1/scripts/ios-device.sh" install --device 00000000-PROBE
		;;
	ios-sim)
		cp "$_p_d/bin/standin" "$_p_d/bin/xcrun"
		cat > "$_p_d/bin/make" << 'EOF'
#!/bin/sh
for a; do case $a in IOS_ROOT=*) r=${a#IOS_ROOT=} ;; esac; done
mkdir -p "$r/Quake2.app" && printf '#!/bin/sh\nexit 0\n' > "$r/Quake2.app/quake2" && chmod +x "$r/Quake2.app/quake2" || exit 1
printf '%s\n' '<?xml version="1.0" encoding="UTF-8"?>' '<plist version="1.0"><dict><key>CFBundleIdentifier</key><string>org.example.probe</string></dict></plist>' > "$r/Quake2.app/Info.plist"
EOF
		chmod +x "$_p_d/bin/make"
		set -- "$1" "$2" "$3" env PATH="$_p_d/bin:$PATH" TMPDIR="$_p_d/tmp" IOS_SIM_LIST_SECONDS="$_p_lim" \
			/bin/bash "$1/scripts/ios-sim.sh" smoke --out "$_p_d/out"
		;;
	esac
	_p_root=$1 _p_who=$2 _p_case=$3
	shift 3
	# SIGINT back to the default first: a background job of this shell starts with it ignored
	PROBE_DIR=$_p_d python3 -I -c 'import os, signal, sys
signal.signal(signal.SIGINT, signal.SIG_DFL)
os.execvp(sys.argv[1], sys.argv[1:])' "$@" < /dev/null > "$_p_d/log" 2>&1 &
	_p_c=$!
	_p_n=0
	while { [ ! -s "$_p_d/child.pid" ] || [ ! -s "$_p_d/gc.pid" ]; } && [ "$_p_n" -lt 600 ]; do
		sleep 0.1
		_p_n=$((_p_n + 1))
	done
	if [ ! -s "$_p_d/gc.pid" ]; then
		echo "$_p_who $_p_case${_p_v:+ $_p_v}: the stand-in did not start ($(tail -n 1 "$_p_d/log"))"
		rm -f "$_p_d/flag"
		wait "$_p_c" 2> /dev/null
		[ -z "$_p_r" ] || wait "$_p_r" 2> /dev/null
		return 1
	fi
	_p_w=
	case $_p_case in
	term) kill -s TERM "$_p_c" ;;
	int) kill -s INT "$_p_c" ;;
	kill) kill -s KILL "$_p_c" ;;
	esac
	_p_n=0
	_p_h=
	while kill -0 "$_p_c" 2> /dev/null && [ "$_p_n" -lt "${PROBE_HANG:-600}" ]; do
		sleep 0.1
		_p_n=$((_p_n + 1))
	done
	if kill -0 "$_p_c" 2> /dev/null; then
		_p_h=" (hung: killed by the probe)"
		kill -s KILL "$_p_c"
	fi
	_p_rc=0
	wait "$_p_c" 2> /dev/null || _p_rc=$?
	# each stand-in once it has ended, up to <ticks> (FIX277); after a KILL
	# of the caller this is also the wait for the supervisor's parent watch
	# to stop them (TASK221 slice 3), while the flag that would end them by
	# themselves is still there
	settle "$_p_d/child.pid" "$_p_k"
	settle "$_p_d/gc.pid" "$_p_k"
	printf '%s %s%s: caller exit %s%s%s; child %s; grandchild %s\n' "$_p_who" "$_p_case" "${_p_v:+ $_p_v}" "$_p_rc" "$_p_h" "$_p_w" \
		"$(verdict "$_p_d/child.pid")" "$(verdict "$_p_d/gc.pid")"
	# the stand-ins end by themselves once the flag is gone
	rm -f "$_p_d/flag"
	_p_n=0
	while { [ "$(verdict "$_p_d/child.pid")" = runs ] || [ "$(verdict "$_p_d/gc.pid")" = runs ]; } && [ "$_p_n" -lt 100 ]; do
		sleep 0.1
		_p_n=$((_p_n + 1))
	done
	[ -z "$_p_r" ] || wait "$_p_r" 2> /dev/null
	_p_root=
}

# probe_late <root>: ios-sim's second signal. A fake xcrun lists, creates a
# device and hangs in "simctl bootstatus" (the stand-in); TERM ends the
# script, and its cleanup's late bounded "simctl shutdown" hangs too (the
# stand-in again, its pid files tagged late-). A second TERM then comes in
# that late call. One line: the caller's exit, the late child's and
# grandchild's state once it has exited, and whether its scratch directory
# is left.
#
# A stand-in that has exited still answers kill -0 until its parent reaps
# it, and the late grandchild's parent is launchd once the supervisor has
# stopped the group: the supervisor counts it gone at its exit, ios-sim
# exits, and a slow reap left it "runs" when the line was read at once
# (FIX216, CI run 45988833549). So each stand-in's state is read once it
# has ended, waited for (settle) up to <ticks> tenths of a second (300): one
# that was not stopped lives while the flag exists, so it still runs then,
# and a reap's speed decides nothing. With "slow" the late grandchild is
# forked by a process outside the group (the reaper), which joins it to
# the group and reaps it only 2 s after its exit, as a slow launchd would;
# its line is "ios-sim late slow: ...". With ticks 0 that is the read
# before FIX216, which must see the grandchild run (the settle mutant).
probe_late() {
	_p_d=$W/p-ios-sim-late${2:+-$2}-$(basename "$1")
	rm -rf "$_p_d"
	mkdir -p "$_p_d/bin" "$_p_d/tmp" || return 1
	: > "$_p_d/flag"
	mk_standin "$_p_d/bin/standin"
	_p_r=
	if [ "${2:-}" = slow ]; then
		mk_slowstandin "$_p_d/bin/late-standin" late-
		mk_reaper "$_p_d/reaper.py"
		python3 -I "$_p_d/reaper.py" "$_p_d" late- < /dev/null > "$_p_d/reaper.log" 2>&1 &
		_p_r=$!
	fi
	cat > "$_p_d/bin/xcrun" << 'EOF'
#!/bin/sh
d=${PROBE_DIR:?}
u=11111111-2222-3333-4444-555555555555
case ${2:-} in
list)
	case ${3:-} in
	devices)
		if [ -e "$d/created" ]; then echo "{\"devices\": {\"r\": [{\"udid\": \"$u\", \"name\": \"probe\"}]}}"
		else echo '{"devices": {"r": [{"udid": "00000000-0000-0000-0000-000000000000", "name": "other"}]}}'; fi ;;
	devicetypes) echo '{"devicetypes": [{"name": "iPhone 17", "identifier": "probe.type"}]}' ;;
	runtimes) echo '{"runtimes": [{"isAvailable": true, "platform": "iOS", "version": "27.2", "name": "iOS 27.2", "identifier": "probe.rt"}]}' ;;
	*) exit 1 ;;
	esac ;;
create) : > "$d/created"; echo "$u" ;;
bootstatus) exec "$d/bin/standin" ;;
shutdown) if [ -x "$d/bin/late-standin" ]; then exec "$d/bin/late-standin"; fi; PROBE_TAG=late- exec "$d/bin/standin" ;;
*) exit 1 ;;
esac
EOF
	cat > "$_p_d/bin/make" << 'EOF'
#!/bin/sh
for a; do case $a in IOS_ROOT=*) r=${a#IOS_ROOT=} ;; esac; done
mkdir -p "$r/Quake2.app" && printf '#!/bin/sh\nexit 0\n' > "$r/Quake2.app/quake2" && chmod +x "$r/Quake2.app/quake2" || exit 1
printf '%s\n' '<?xml version="1.0" encoding="UTF-8"?>' '<plist version="1.0"><dict><key>CFBundleIdentifier</key><string>org.example.probe</string></dict></plist>' > "$r/Quake2.app/Info.plist"
EOF
	chmod +x "$_p_d/bin/xcrun" "$_p_d/bin/make"
	PROBE_DIR=$_p_d python3 -I -c 'import os, signal, sys
signal.signal(signal.SIGINT, signal.SIG_DFL)
os.execvp(sys.argv[1], sys.argv[1:])' env PATH="$_p_d/bin:$PATH" TMPDIR="$_p_d/tmp" \
		/bin/bash "$1/scripts/ios-sim.sh" smoke --out "$_p_d/out" < /dev/null > "$_p_d/log" 2>&1 &
	_p_c=$!
	_p_n=0
	while [ ! -s "$_p_d/gc.pid" ] && [ "$_p_n" -lt 600 ]; do
		sleep 0.1
		_p_n=$((_p_n + 1))
	done
	[ -s "$_p_d/gc.pid" ] && kill -s TERM "$_p_c"
	_p_n=0
	while [ ! -s "$_p_d/late-gc.pid" ] && [ "$_p_n" -lt 600 ]; do
		sleep 0.1
		_p_n=$((_p_n + 1))
	done
	if [ ! -s "$_p_d/late-gc.pid" ]; then
		echo "ios-sim late${2:+ $2}: the late call did not start ($(tail -n 1 "$_p_d/log"))"
		rm -f "$_p_d/flag"
		kill -s TERM "$_p_c" 2> /dev/null
		wait "$_p_c" 2> /dev/null
		[ -z "$_p_r" ] || wait "$_p_r" 2> /dev/null
		return 1
	fi
	kill -s TERM "$_p_c"
	_p_n=0
	_p_h=
	while kill -0 "$_p_c" 2> /dev/null && [ "$_p_n" -lt 600 ]; do
		sleep 0.1
		_p_n=$((_p_n + 1))
	done
	if kill -0 "$_p_c" 2> /dev/null; then
		_p_h=" (hung: killed by the probe)"
		kill -s KILL "$_p_c"
	fi
	_p_rc=0
	wait "$_p_c" 2> /dev/null || _p_rc=$?
	_p_t=removed
	[ -z "$(ls -A "$_p_d/tmp")" ] || _p_t=left
	settle "$_p_d/late-child.pid" "${3:-300}"
	settle "$_p_d/late-gc.pid" "${3:-300}"
	printf 'ios-sim late%s: caller exit %s%s; child %s; grandchild %s; scratch %s\n' "${2:+ $2}" "$_p_rc" "$_p_h" \
		"$(verdict "$_p_d/late-child.pid")" "$(verdict "$_p_d/late-gc.pid")" "$_p_t"
	rm -f "$_p_d/flag"
	_p_n=0
	while { [ "$(verdict "$_p_d/late-child.pid")" = runs ] || [ "$(verdict "$_p_d/late-gc.pid")" = runs ]; } && [ "$_p_n" -lt 100 ]; do
		sleep 0.1
		_p_n=$((_p_n + 1))
	done
	[ -z "$_p_r" ] || wait "$_p_r" 2> /dev/null
}

probe() {
	for _pc in pins ios-sim ios-device; do
		for _pk in term int kill wall; do
			probe_one "$1" "$_pc" "$_pk"
		done
	done
	probe_one "$1" ios-sim term slow
	probe_late "$1"
	probe_late "$1" slow
}

# ---- the Python helper's disposition probe (FIX186, slice 2) -------------

# mk_pystandin <file>: the stand-in of the Python probe: stand-in <dir>
# <ignore> records its pid once its grandchild has recorded its own; each
# writes every TERM it gets to its own record file (child.rec, gc.rec), and
# both live while <dir>/flag exists. With <ignore> 1 a TERM is recorded and
# ignored, so only a KILL ends them before the flag goes. Neither holds the
# probe's output open (a stand-in left running would hold its reader).
# With a third argument "slow" (FIX277) the grandchild is made by the slow
# reaper (mk_reaper, as <dir>/reaper.py <dir> "" own): it acts on TERM
# (records it, exits 143) and is reaped 2 s after its exit.
mk_pystandin() {
	cat > "$1" << 'EOF'
#!/bin/sh
exec > /dev/null 2>&1
d=$1 ig=$2
if [ "$ig" = 1 ]; then trap 'echo TERM >> "$d/child.rec"' TERM; else trap 'echo TERM >> "$d/child.rec"; exit 143' TERM; fi
if [ "${3:-}" = slow ]; then
python3 -I "$d/reaper.py" "$d" "" own < /dev/null &
echo $$ > "$d/reap.tmp" && mv "$d/reap.tmp" "$d/reap.req"
else
sh -c 'd=$1 ig=$2
if [ "$ig" = 1 ]; then trap "echo TERM >> \"\$d/gc.rec\"" TERM; else trap "echo TERM >> \"\$d/gc.rec\"; exit 143" TERM; fi
echo $$ > "$d/gc.pid"
while [ -e "$d/flag" ]; do sleep 0.1; done' gc "$d" "$ig" &
fi
while [ ! -s "$d/gc.pid" ]; do sleep 0.05; done
echo $$ > "$d/child.pid"
while [ -e "$d/flag" ]; do sleep 0.1; done
wait
EOF
	chmod +x "$1"
}

# mk_pyprobe <file>: the probe's Python side, run as python3 -I <file>
# <root> <dir> <case>, which imports <root>/scripts/lib/bounded.py as the
# callers do. Cases: timeout and ignore (bounded.run past its timeout, the
# stand-in acting on TERM or ignoring it), recycled (the identity check: a
# child whose recorded start time is not its own, as a recycled pid would
# be, gets nothing), reaped (a reaped child whose pid another process now
# holds, with ps failing, gets nothing), spawnwin (a SIGTERM to this process
# between the fork and the record), nostart (no start time read at spawn:
# the unreaped child is still stopped), partial (a timeout's Result holds
# what was written), pshang (a ps that does not answer is no answer, within
# PS_WAIT), kinds (a normal exit and a signal told apart), caller
# (bounded.run with a long timeout, for the shell to signal this process).
mk_pyprobe() {
	cat > "$1" << 'EOF'
import os, sys, time
root, d, case = sys.argv[1:4]
sys.path.insert(0, os.path.join(root, "scripts", "lib"))
import bounded  # noqa: E402
st = os.path.join(d, "standin")


def started():
    n = 0
    while not (os.path.exists(os.path.join(d, "child.pid")) and os.path.getsize(os.path.join(d, "child.pid"))) and n < 600:
        time.sleep(0.1)
        n += 1


if case in ("timeout", "ignore", "timeout-slow"):
    t = 3
    t0 = time.monotonic()
    r = bounded.run([st, d, "1" if case == "ignore" else "0"] + (["slow"] if case == "timeout-slow" else []),
                    timeout=t, grace=1 if case == "ignore" else 10)
    print("how %s, stop took %d s" % (r.how, int(time.monotonic() - t0 - t)))
elif case == "recycled":
    # its output not this probe's: the stand-ins outlive this process until the shell removes the flag
    c = bounded.spawn([st, d, "0"], stdout=bounded.subprocess.DEVNULL, stderr=bounded.subprocess.DEVNULL)
    started()
    c.start = "Thu Jan 1 00:00:00 1970"  # a start time that is not the child's: the pid is another process's
    print("stop sent %s" % bounded.stop(c, grace=1))
elif case == "reaped":
    # a reaped child whose pid a stand-in (a session leader of this probe's own) now holds, and ps
    # failing: the pid is another process's, whatever ps says, so nothing is sent
    c = bounded.spawn(["true"])
    c.popen.wait()
    other = bounded.subprocess.Popen([st, d, "0"], start_new_session=True, stdin=bounded.subprocess.DEVNULL,
                                     stdout=bounded.subprocess.DEVNULL, stderr=bounded.subprocess.DEVNULL)
    started()
    c.pid = other.pid  # as a recycled pid would be
    real = bounded.subprocess.Popen

    def failing(args, *a, **k):
        if args and args[0] == getattr(bounded, "PS", "/bin/ps"):
            raise BlockingIOError(35, "Resource temporarily unavailable")
        return real(args, *a, **k)
    bounded.subprocess.Popen = failing
    print("stop sent %s" % bounded.stop(c, grace=1))
elif case == "spawnwin":
    # this probe's own SIGTERM, sent once from the window between the fork and the record (once the
    # stand-ins have started): held until the child is recorded, and then it stops the group
    orig = bounded.proc_start
    once = []

    def term_in_window(pid):
        if not once:
            once.append(1)
            started()
            os.kill(os.getpid(), bounded.signal.SIGTERM)
        return orig(pid)
    bounded.proc_start = term_in_window
    try:
        bounded.run([st, d, "0"], timeout=60)
        print("status none")
    except SystemExit as e:
        print("status %s" % e.code)
elif case == "nostart":
    # ps gave no start time at spawn: the unreaped pid is still the child's
    c = bounded.spawn([st, d, "0"], stdout=bounded.subprocess.DEVNULL, stderr=bounded.subprocess.DEVNULL)
    started()
    c.start = None
    print("stop sent %s" % bounded.stop(c, grace=1))
elif case == "partial":
    # what the command wrote before its timeout is in the Result
    r = bounded.run(["sh", "-c", 'echo out; echo err >&2; while [ -e "$1/flag" ]; do sleep 0.1; done', "sh", d],
                    timeout=1, grace=2, capture_output=True, text=True)
    print("how %s, stdout %r, stderr %r" % (r.how, r.stdout, r.stderr))
elif case == "pshang":
    # a ps that does not answer (a stand-in that waits while the flag exists) is no answer, in a
    # bounded time
    fake = os.path.join(d, "fakeps")
    with open(fake, "w") as f:
        f.write('#!/bin/sh\nwhile [ -e "%s/flag" ]; do sleep 0.1; done\n' % d)
    os.chmod(fake, 0o755)
    bounded.PS = fake
    bounded.PS_WAIT = 1
    t0 = time.monotonic()
    s = bounded.proc_start(os.getpid())
    print("start %r in %d s" % (s, int(time.monotonic() - t0)))
elif case == "kinds":
    a = bounded.run(["sh", "-c", "exit 3"])
    b = bounded.run(["sh", "-c", "kill -USR1 $$"])
    print("exit %s %s, signal %s %s" % (a.returncode, a.how, b.signal, b.how))
elif case == "caller":
    bounded.run([st, d, "0"], timeout=600)
EOF
}

# pyverdict <dir> [<ticks>]: "child got: <its record>, grandchild got: <its
# record>, left: <what runs>", each stand-in read once it is reaped if it
# has exited, waited for (reaped) up to <ticks> tenths of a second (300):
# bounded.py reaps the child, but the grandchild's parent is the child, so
# launchd reaps it at its own pace, and the helper counts the group gone
# once only a zombie is left in it (killpg answers EPERM) (FIX277). A
# stand-in still running is read at once: the mutants leave them running.
pyverdict() {
	reaped "$1/child.pid" "${2:-300}"
	reaped "$1/gc.pid" "${2:-300}"
	_pv_c=$(tr '\n' ' ' 2> /dev/null < "$1/child.rec")
	_pv_g=$(tr '\n' ' ' 2> /dev/null < "$1/gc.rec")
	_pv_l=
	[ "$(verdict "$1/child.pid")" != runs ] || _pv_l="$_pv_l child"
	[ "$(verdict "$1/gc.pid")" != runs ] || _pv_l="$_pv_l grandchild"
	printf 'child got: %s, grandchild got: %s, left:%s' "${_pv_c:-nothing}" "${_pv_g:-nothing}" "${_pv_l:- none}"
}

# pyend <dir>: the flag goes, and the stand-ins end by themselves
pyend() {
	rm -f "$1/flag"
	_pe_n=0
	while { [ "$(verdict "$1/child.pid")" = runs ] || [ "$(verdict "$1/gc.pid")" = runs ]; } && [ "$_pe_n" -lt 100 ]; do
		sleep 0.1
		_pe_n=$((_pe_n + 1))
	done
}

# pyprobe_one <root> <case> [<signal>]: one line for the case. An exited
# stand-in is read once reaped, waited for up to PY_TICKS tenths of a
# second (300); "timeout-slow" is the timeout case with the grandchild
# reaped late (FIX277), and PY_TICKS=0 is the read before the fix (the
# settle-py mutant)
PY_TICKS=300
pyprobe_one() {
	_y_d=$W/y-$2${3:+-$3}-$(basename "$1")
	rm -rf "$_y_d"
	mkdir -p "$_y_d" || return 1
	: > "$_y_d/flag"
	mk_pystandin "$_y_d/standin"
	mk_pyprobe "$_y_d/probe.py"
	mk_reaper "$_y_d/reaper.py"
	if [ "$2" != caller ]; then
		# bounded as the caller branch: a probe that outlives 60 s is reported hung, its flag
		# removed (so the stand-ins, and a wait on them, end), and KILLed if it still runs
		python3 -I "$_y_d/probe.py" "$1" "$_y_d" "$2" < /dev/null > "$_y_d/log" 2>&1 &
		_y_c=$!
		_y_n=0
		while kill -0 "$_y_c" 2> /dev/null && [ "$_y_n" -lt 600 ]; do
			sleep 0.1
			_y_n=$((_y_n + 1))
		done
		if kill -0 "$_y_c" 2> /dev/null; then
			_y_v=$(pyverdict "$_y_d" "$PY_TICKS")
			rm -f "$_y_d/flag"
			_y_n=0
			while kill -0 "$_y_c" 2> /dev/null && [ "$_y_n" -lt 100 ]; do
				sleep 0.1
				_y_n=$((_y_n + 1))
			done
			! kill -0 "$_y_c" 2> /dev/null || kill -s KILL "$_y_c"
			wait "$_y_c" 2> /dev/null
			printf 'py %s: hung (the probe outlived 60 s, its flag removed), %s\n' "$2" "$_y_v"
		else
			wait "$_y_c" 2> /dev/null
			printf 'py %s: %s, %s\n' "$2" "$(tail -n 1 "$_y_d/log")" "$(pyverdict "$_y_d" "$PY_TICKS")"
		fi
		pyend "$_y_d"
		return 0
	fi
	# SIGINT back to the default first: a background job of this shell starts with it ignored
	python3 -I -c 'import os, signal, sys
signal.signal(signal.SIGINT, signal.SIG_DFL)
os.execv(sys.executable, [sys.executable, "-I"] + sys.argv[1:])' "$_y_d/probe.py" "$1" "$_y_d" caller < /dev/null > "$_y_d/log" 2>&1 &
	_y_c=$!
	_y_n=0
	while [ ! -s "$_y_d/child.pid" ] && [ "$_y_n" -lt 600 ]; do
		sleep 0.1
		_y_n=$((_y_n + 1))
	done
	kill -s "$3" "$_y_c"
	_y_n=0
	while kill -0 "$_y_c" 2> /dev/null && [ "$_y_n" -lt 600 ]; do
		sleep 0.1
		_y_n=$((_y_n + 1))
	done
	_y_h=
	if kill -0 "$_y_c" 2> /dev/null; then
		_y_h=" (hung: killed by the probe)"
		kill -s KILL "$_y_c"
	fi
	_y_rc=0
	wait "$_y_c" 2> /dev/null || _y_rc=$?
	printf 'py caller %s: status %s%s, %s\n' "$3" "$_y_rc" "$_y_h" "$(pyverdict "$_y_d" "$PY_TICKS")"
	pyend "$_y_d"
}

PYCASES='timeout ignore recycled reaped spawnwin nostart partial pshang kinds caller-TERM caller-INT'

# pyprobe <root> [<cases>]: the cases (all of PYCASES by default), one line each
pyprobe() {
	for _yc in ${2:-$PYCASES}; do
		case $_yc in
		caller-*) pyprobe_one "$1" caller "${_yc#caller-}" ;;
		*) pyprobe_one "$1" "$_yc" ;;
		esac
	done
}

# pyjudge <probe output>: the names of the cases it fails, each with its reason
pyjudge() {
	printf '%s\n' "$1" | grep -E '^py timeout: how timeout, stop took [0-4] s, child got: TERM , grandchild got: TERM , left: none$' > /dev/null ||
		echo "py-timeout(the child and its grandchild must both get TERM first and be gone once the run times out)"
	printf '%s\n' "$1" | grep -E '^py ignore: how timeout, stop took [1-4] s, child got: TERM , grandchild got: TERM , left: none$' > /dev/null ||
		echo "py-ignore(a child and grandchild that ignore TERM must get KILL after the grace)"
	printf '%s\n' "$1" | grep -E '^py recycled: stop sent False, child got: nothing, grandchild got: nothing, left: child grandchild$' > /dev/null ||
		echo "py-recycled(a pid that is not the child's must get no signal)"
	printf '%s\n' "$1" | grep -E '^py reaped: stop sent False, child got: nothing, grandchild got: nothing, left: child grandchild$' > /dev/null ||
		echo "py-reaped(a reaped child's pid held by another process must get no signal, though ps gives nothing)"
	printf '%s\n' "$1" | grep -E '^py spawnwin: status 143, child got: TERM , grandchild got: TERM , left: none$' > /dev/null ||
		echo "py-spawnwin(a SIGTERM between the fork and the record must be held, then stop the group, TERM first)"
	printf '%s\n' "$1" | grep -E '^py nostart: stop sent True, child got: TERM , grandchild got: TERM , left: none$' > /dev/null ||
		echo "py-nostart(an unreaped child whose start time ps did not give at spawn must still be stopped)"
	printf '%s\n' "$1" | grep -E "^py partial: how timeout, stdout 'out\\\\n', stderr 'err\\\\n', " > /dev/null ||
		echo "py-partial(the output written before a timeout must be in the Result)"
	printf '%s\n' "$1" | grep -E '^py pshang: start None in [0-3] s, ' > /dev/null ||
		echo "py-pshang(a ps that does not answer must be no answer, within its bound)"
	printf '%s\n' "$1" | grep -E '^py kinds: exit 3 exit, signal 30 signal, ' > /dev/null ||
		echo "py-kinds(a normal exit and a signal must be told apart)"
	printf '%s\n' "$1" | grep -E '^py caller TERM: status 143, child got: TERM , grandchild got: TERM , left: none$' > /dev/null ||
		echo "py-caller-TERM(a SIGTERM to the caller must stop the group, TERM first)"
	printf '%s\n' "$1" | grep -E '^py caller INT: status 130, child got: TERM , grandchild got: TERM , left: none$' > /dev/null ||
		echo "py-caller-INT(a SIGINT to the caller must stop the group, TERM first)"
}

# pymutant <name> <expected case> <old> <new> [only | <cases>]: a copy of
# the helper with one change; the probe must fail <expected case> on it.
# With "only", every case runs and <expected case> must be the one it fails;
# with <cases>, only those run (a mutant that hangs costs each case 60 s).
pymutant() {
	_pm_only=
	_pm_cases=
	case ${5:-} in
	'') ;;
	only) _pm_only=1 ;;
	*) _pm_cases=$5 ;;
	esac
	_pm_d=$W/pm-$1
	rm -rf "$_pm_d"
	mkdir -p "$_pm_d/scripts/lib" || { fails="$fails $1"; return; }
	python3 -I -c 'import sys
s = open(sys.argv[1]).read()
if s.count(sys.argv[3]) != 1: sys.exit("the mutant does not apply: %d" % s.count(sys.argv[3]))
open(sys.argv[2], "w").write(s.replace(sys.argv[3], sys.argv[4]))' "$here/scripts/lib/bounded.py" "$_pm_d/scripts/lib/bounded.py" "$3" "$4" ||
		{ echo "$me: FAIL: pymutant $1 does not apply"; fails="$fails $1"; return; }
	if [ -n "$mskip" ]; then
		nskip=$((nskip + 1))
		return
	fi
	_pm_o=$(pyprobe "$_pm_d" "$_pm_cases")
	_pm_j=$(pyjudge "$_pm_o")
	if [ -n "$_pm_only" ] && [ "$(printf '%s\n' "$_pm_j" | grep -c .)" != 1 ]; then
		echo "$me: FAIL: pymutant $1 fails more than $2: $(printf '%s\n' "$_pm_j" | tr '\n' ' ')"
		fails="$fails $1"
		return
	fi
	case $_pm_j in
	*"$2("*) echo "$me: pymutant $1: refused ($(printf '%s\n' "$_pm_j" | grep -F "$2(" | head -n 1); $(printf '%s\n' "$_pm_o" | grep -F "py $(printf '%s' "${2#py-}" | tr '-' ' '):" | head -n 1))" ;;
	*)
		echo "$me: FAIL: pymutant $1 passed $2: $(printf '%s\n' "$_pm_o" | tr '\n' ' ')"
		fails="$fails $1"
		;;
	esac
}

case ${1:-} in
guard)
	guard "${2:?usage: $0 guard <root>}"
	exit
	;;
probe)
	probe "${2:?usage: $0 probe <root>}"
	exit 0
	;;
pyprobe)
	pyprobe "${2:?usage: $0 pyprobe <root>}"
	exit 0
	;;
'') ;;
*)
	echo "usage: $0 [guard <root> | probe <root> | pyprobe <root>]" >&2
	exit 2
	;;
esac

# 1. the guard on this tree
if out=$(guard "$here"); then
	echo "$me: ok   guard"
else
	printf '%s\n' "$out" | sed "s/^/$me: FAIL: /"
	fails="$fails guard"
fi

# 2. the mutants: each must be refused in its file, for its rule
K='a KILL outside'
mutant ios-sim-kill9 scripts/ios-sim.sh "$K" '	SV_PID=$1
' '	kill -9 "$1" 2>/dev/null
	SV_PID=$1
'
mutant pins-kill9 scripts/pins.sh "$K" '    trap '"''"' HUP INT TERM
    if [ -n "${BENCH_BOUNDED_PID:-}" ]; then' '    trap '"''"' HUP INT TERM
    kill -9 "${BENCH_BOUNDED_PID:-0}" 2>/dev/null
    if [ -n "${BENCH_BOUNDED_PID:-}" ]; then'
mutant pins-kill-s-KILL scripts/pins.sh "$K" '    pb_how=$BENCH_BOUNDED_HOW' '    pb_how=$BENCH_BOUNDED_HOW; kill -s KILL "$$" 2>/dev/null'
mutant pins-kill-s-kill scripts/pins.sh "$K" '    pb_how=$BENCH_BOUNDED_HOW' '    pb_how=$BENCH_BOUNDED_HOW; kill -s kill "$$" 2>/dev/null'
mutant pins-kill-n-9 scripts/pins.sh "$K" '    pb_how=$BENCH_BOUNDED_HOW' '    pb_how=$BENCH_BOUNDED_HOW; kill -n 9 "$$" 2>/dev/null'
mutant sim-pkill-9 scripts/ios-sim.sh "$K" '	SV_PID=$1
' '	pkill -9 -g "$1"
	SV_PID=$1
'
mutant mfx-os-kill scripts/metalfx-report/mfx.py "$K" 'def parse_scenario(path):
' 'def parse_scenario(path):
    os.kill(os.getpid(), signal.SIGKILL)
'
mutant device-poll-loop scripts/ios-device.sh 'polling loop' '	[ -n "${BENCH_BOUNDED_PID:-}" ] || return 0' '	[ -n "${BENCH_BOUNDED_PID:-}" ] || return 0
	while kill -0 "$BENCH_BOUNDED_PID" 2>/dev/null; do sleep 0.2; done'
mutant device-own-watchdog scripts/ios-device.sh 'does not source' '. "$repo/scripts/bench/core/common.sh"' 'bench_bounded() { "$@" & p=$!; sleep "$1"; kill -TERM "$p"; sleep 5; kill -KILL "$p"; }'
# a tree copy of the primitive that leaves its supervisor out (TASK221, gate round 1)
mutant rtvar-no-supervisor scripts/pins/rtvar.py 'without its supervisor' '        for f in ("supervise.sh", "supervise.c"):
            shutil.copy2(os.path.join(ROOT, "scripts", "lib", f), os.path.join(tree, "scripts", "lib"))
' ''
mutant adapter-term-runner scripts/bench/adapters/quake2.sh 'sends a signal itself' '	bench_bounded "$(bench_case_wall)" "$_qr_bin" "$@" > "${_qr_log:?}" 2>&1 || _qr_st=$?' \
	'	{ "$_qr_bin" "$@" & p=$!; sleep "$BENCH_BOUNDED_QUIT"; kill -TERM "$p"; wait "$p"; } > "${_qr_log:?}" 2>&1 || _qr_st=$?'
mutant kill9-elsewhere scripts/gate-checks.sh "$K" 'gate_end() {' 'gate_end() {
	kill -9 "$@" 2>/dev/null'
mutant heredoc-in-comment scripts/ios-device.sh "$K" 'selftest()
{
' 'selftest()
{
	# a fake reads its input <<END
' 'cleanup()
{
	stop_child 2' 'cleanup()
{
	kill -9 "$$" 2>/dev/null
	stop_child 2'
# round 2: the shapes that leaked past the old region tracking; no region
# is tracked now, so each KILL after them is still refused
mutant stub-gate-reap scripts/gate-checks.sh "$K" 'gate_reap() {
	while :; do' 'gate_reap() { :; } # stub
kill -9 "$$"
gate_reap_body() {
	while :; do'
mutant subshell-gate-reap scripts/gate-checks.sh "$K" 'gate_reap() {
	while :; do' 'gate_reap() (
	:
)
kill -KILL "$$"
gate_reap_body() {
	while :; do'
mutant indented-brace scripts/ios-device.sh "$K" '}

if [ $# -eq 1 ] && [ "$1" = --selftest ]; then' '	}
kill -s KILL "$$"

if [ $# -eq 1 ] && [ "$1" = --selftest ]; then'
mutant heredoc-shapes scripts/gate-checks.sh "$K" '' '
cat <<<"x"
cat <<\EOF
	EOF
echo "\"<<EOF"
kill -9 "$$"
EOF
'
mutant quoted-kill scripts/pins.sh "$K" '    pb_how=$BENCH_BOUNDED_HOW' '    pb_how=$BENCH_BOUNDED_HOW; kill -s "KILL" "$$" 2>/dev/null'
mutant timeout-s-kill scripts/test.sh "$K" '' '
timeout -s KILL 5 true
'
mutant timeout-k scripts/test.sh "$K" '' '
timeout -k 2 5 true
'
mutant py-from-import scripts/metalfx-report/mfx.py "$K" 'def parse_scenario(path):
' 'from signal import SIGKILL
def parse_scenario(path):
' 'def sh_group(cmd, cwd=None, env=None, timeout=None):
' 'def sh_group(cmd, cwd=None, env=None, timeout=None):
    os.killpg(os.getpid(), SIGKILL)
'
mutant py-signals-enum scripts/pins/rtvar.py "$K" '' '
X = signal.Signals.SIGKILL
'
mutant py-signals-9 scripts/pins/rtvar.py "$K" '' '
X = signal.Signals(9)
'
mutant py-popen-kill scripts/upscale-report/report.py "$K" '' '
p.kill()
'
mutant py-killpg-9 scripts/pins/evidence.py "$K" '' '
os.killpg(p.pid, 9)
'
# round 3: leading zeros, a continued line, -EXIT, timeout's long prefixes
mutant kill-09 scripts/gate-checks.sh "$K" '' '
kill -09 "$$"
'
mutant kill-s-09 scripts/test.sh "$K" '' '
kill -s 09 "$$"
'
mutant kill-continued scripts/gate-checks.sh "$K" '' '
kill \
	-9 "$$"
'
mutant py-kill-continued scripts/metalfx-report/mfx.py "$K" '' '
os.kill(os.getpid(),
        9)
'
mutant kill-00 scripts/gate-checks.sh 'polling loop' '' '
while kill -00 "$pid" 2>/dev/null; do sleep 1; done
'
mutant kill-EXIT scripts/gate-checks.sh 'polling loop' '' '
while kill -EXIT "$pid" 2>/dev/null; do sleep 1; done
'
mutant kill-s-EXIT scripts/test.sh 'polling loop' '' '
kill -s EXIT "$pid" && echo alive
'
mutant timeout-kill-1 scripts/test.sh "$K" '' '
timeout --kill=1 5 true
'
mutant timeout-sig-KILL scripts/test.sh "$K" '' '
timeout --sig=KILL 5 true
'
# FIX188: a define after a continuation, a trailing comma, a comment in an open call
mutant define-after-continuation scripts/ios-sim.sh 'defines a bench_*' '' '
true; \
bench_foo() { :; }
'
mutant bench-prefix-on-signal scripts/ios-sim.sh 'defines a bench_*' '' '
bench_bench_on_signal() { :; }
'
mutant py-kill-trailing-comma scripts/metalfx-report/mfx.py "$K" '' '
os.kill(os.getpid(), 9,)
'
mutant py-kill-comment-in-parens scripts/metalfx-report/mfx.py "$K" '' '
os.kill(os.getpid(),
    # why
    9)
'
# FIX186 slice 2: a caller left on a raw subprocess call with a timeout
# (its KILL, inside Python, goes to the direct child only)
P='a subprocess call with a timeout'
mutant py-run-timeout scripts/upscale-report/report.py "$P" '' '
p = subprocess.run(["true"], capture_output=True,
                   timeout=10)
'
mutant py-check-output-timeout scripts/pins/rtvar.py "$P" '' '
out = subprocess.check_output(["true"], timeout=5)
'
mutant py-run-timeout-mfx scripts/metalfx-report/mfx.py "$P" '' '
subprocess.run(["true"], timeout=SCENARIO_READ_SECONDS)
'
mutant py-run-timeout-helper scripts/lib/bounded.py "$P" '' '
subprocess.run(["true"], timeout=1)
'
# FIX186: a TERM-then-KILL through a variable signal, in each spelling
V='a signal named through a variable'
mutant varsig-s-quoted scripts/gate-checks.sh "$V" '' '
for sig in TERM KILL; do kill -s "$sig" -- "-$g"; sleep 1; done
'
mutant varsig-s-braced scripts/gate-checks.sh "$V" '' '
for sig in TERM KILL; do kill -s "${sig}" "$p"; sleep 1; done
'
mutant varsig-dash-quoted scripts/gate-checks.sh "$V" '' '
for sig in TERM KILL; do kill -"$sig" "$p"; sleep 1; done
'
mutant varsig-dash-bare scripts/gate-checks.sh "$V" '' '
for sig in TERM KILL; do kill -$sig "$p"; sleep 1; done
'
mutant varsig-signal-long scripts/test.sh "$V" '' '
kill --signal="$sig" "$p"
'
# (the SIG prefix, a backtick, and a first argument that is the variable)
mutant varsig-sig-quoted scripts/gate-checks.sh "$V" '' '
kill -SIG"$sig" "$p"
'
mutant varsig-sig-bare scripts/gate-checks.sh "$V" '' '
kill -SIG$sig "$p"
'
mutant varsig-s-sig-quoted scripts/bench/core/lock.sh "$V" '' '
kill -s SIG"$sig" "$p"
'
mutant varsig-backtick scripts/gate-checks.sh "$V" '' '
kill -`printf KILL` "$p"
'
mutant varsig-s-backtick scripts/test.sh "$V" '' '
kill -s `printf KILL` "$p"
'
mutant varsig-first-flag scripts/gate-checks.sh "$V" '' '
kill $flag "$p"
'
mutant varsig-first-all scripts/bench/core/lock.sh "$V" '' '
kill "$@"
'
# the pinned reasons: a marker is a line whose reason the check pins, once
mutant marker-in-zero-file scripts/pins.sh 'does not pin: borrowed' '' '
kill -9 "$$" # bounded-run: allowed: borrowed
'
mutant marker-one-more scripts/gate-checks.sh 'does not pin: one more' '' '
kill -0 "$$" # bounded-run: allowed: one more
'
mutant marker-reason-twice scripts/bench/core/lock.sh 'is on 2 lines' '' '
kill -0 "$$" # bounded-run: allowed: the lock: its holder group still has a member; it signals none
'
mutant marker-one-less scripts/bench/core/lock.sh 'and no line carries it' ' # bounded-run: allowed: the lock: its holder group still has a member; it signals none' ''
mutant marker-moved scripts/bench/core/lock.sh 'no rule refuses' ' # bounded-run: allowed: the lock: its holder group still has a member; it signals none' '' '	bench_pid_alive "$_lv_c" && return 0' '	bench_pid_alive "$_lv_c" && return 0 # bounded-run: allowed: the lock: its holder group still has a member; it signals none'
mutant marker-joined scripts/ios-device.sh 'a marker covers one' 'if kill -0 "$spid" 2>/dev/null; then # bounded-run: allowed: selftest: the script under test outlived the signal
				kill -9 "$spid" 2>/dev/null # bounded-run: allowed: selftest: ends the script under test that hung' 'if kill -0 "$spid" 2>/dev/null; then kill -9 "$spid" 2>/dev/null # bounded-run: allowed: selftest: the script under test outlived the signal' '' '
kill -9 "$$" # bounded-run: allowed: selftest: ends the script under test that hung
'
mutant marker-appended scripts/bench/core/lock.sh 'a marker covers one' 'kill -0 -- "-$_lv_c" 2> /dev/null #' 'kill -0 -- "-$_lv_c" 2> /dev/null && kill -9 -- "-$_lv_c" #'
mutant marker-in-echo scripts/gate-checks.sh 'followed by a quote' 'gate_end() {' 'gate_end() {
	kill -9 "$	" 2>/dev/null; echo "# bounded-run: allowed: x"'
# the source rule
mutant pins-lib-reassigned scripts/pins.sh 'not assigned exactly once' 'pins_lib_file="$root/scripts/bench/core/common.sh"' 'pins_lib_file="$root/scripts/bench/core/common.sh"
pins_lib_file=/dev/null'
mutant source-in-heredoc scripts/ios-sim.sh 'does not source' '. "$repo/scripts/bench/core/common.sh"
exec 8>&-' 'cat <<EOF
. "$repo/scripts/bench/core/common.sh"
EOF
exec 8>&-'
mutant unreadable scripts/pins/scenario-cases.txt 'cannot be read'
mutant unreadable-dir scripts 'cannot list every file'

# 2b. a misspelled until test is refused before the command starts
u=$(sh -c '. "$1/scripts/bench/core/common.sh"; BENCH_BOUNDED_UNTIL=no_such_test bench_bounded 5 true' sh "$here" 2>&1)
ust=$?
if [ "$ust" -eq 2 ] && printf '%s\n' "$u" | grep -F 'BENCH_BOUNDED_UNTIL names no function: no_such_test' > /dev/null; then
	echo "$me: ok   until: an undefined test is refused (bench_bounded status 2)"
else
	echo "$me: FAIL: until: an undefined test must be refused; got $ust: $u"
	fails="$fails until"
fi
# an until test gone by a later poll (the test unsets itself, with a quit
# time set too) is refused, never "wall"
g=$(sh -c '. "$1/scripts/bench/core/common.sh"; gone() { unset -f gone; return 1; }; BENCH_STOP_GRACE=1; BENCH_BOUNDED_QUIT=1; BENCH_BOUNDED_UNTIL=gone
st=0; bench_bounded 30 sleep 30 || st=$?; echo "status $st how $BENCH_BOUNDED_HOW"' sh "$here" 2>&1)
gst=$?
if [ "$gst" -eq 2 ] && printf '%s\n' "$g" | grep -F 'BENCH_BOUNDED_UNTIL names no function at a poll: gone; stopped the command' > /dev/null &&
	! printf '%s\n' "$g" | grep -F -e 'how wall' -e 'outlived its wall time' > /dev/null; then
	echo "$me: ok   until: a test gone at a later poll is refused (status 2), not taken as the wall time"
else
	echo "$me: FAIL: until: a test gone at a later poll must be refused with status 2; got $gst: $(printf '%s\n' "$g" | tr '\n' ' ')"
	fails="$fails until-gone"
fi
# the same inside one watch (no quit time): the test unsets itself at its
# 3rd call, and the next poll refuses it, never "wall"
g=$(sh -c '. "$1/scripts/bench/core/common.sh"; n=0; gone() { n=$((n + 1)); [ "$n" -lt 3 ] || unset -f gone; return 1; }; BENCH_STOP_GRACE=1; BENCH_BOUNDED_UNTIL=gone
st=0; bench_bounded 5 sleep 30 || st=$?; echo "status $st how $BENCH_BOUNDED_HOW"' sh "$here" 2>&1)
gst=$?
if [ "$gst" -eq 2 ] && printf '%s\n' "$g" | grep -F 'BENCH_BOUNDED_UNTIL names no function at a poll: gone; stopped the command' > /dev/null &&
	! printf '%s\n' "$g" | grep -F -e 'how wall' -e 'outlived its wall time' > /dev/null; then
	echo "$me: ok   until: a test gone inside a watch is refused (status 2), not taken as the wall time"
else
	echo "$me: FAIL: until: a test gone inside a watch must be refused with status 2; got $gst: $(printf '%s\n' "$g" | tr '\n' ' ')"
	fails="$fails until-gone-in-watch"
fi

# 2c. the supervisor's staged cases (TASK221, slice 2): bench_bounded runs
# its command under the process supervisor (scripts/lib/supervise.c), and
# each case waits on the supervisor's own event lines (BENCH_BOUNDED_TAP, a
# FIFO), then on end of file there (tests/lib/proc.sh): no sleep, no ps.
# The caller is a script as ios-device.sh is one (its trap, bench_deferred,
# bench_stop_group); its standard output is the FIFO too, so end of file
# means the caller and the supervisor have both exited. PROC_BOUND is the
# failure bound: what has not ended by then is killed and failed.
. "$here/tests/lib/proc.sh"
PROC_BOUND=10
SUPERVISE_CACHE=$W/svcache
export SUPERVISE_CACHE
cat > "$W/svcaller" << 'EOF'
# svcaller <root> <wall> <until or -> <out> <command...>
r=$1 w=$2 u=$3 o=$4
shift 4
. "$r/scripts/bench/core/common.sh"
exec 8>&-
on_sig() {
	echo "trap $1"
	if bench_deferred "$1"; then return 0; fi
	trap '' INT TERM HUP
	if [ -n "${BENCH_BOUNDED_PID:-}" ]; then bench_stop_group "$BENCH_BOUNDED_PID" "" "${BENCH_BOUNDED_REAPED:-}" || :; fi
	exit "$1"
}
bench_on_signal() { on_sig "$1"; }
trap 'on_sig 130' INT
trap 'on_sig 143' TERM
polled() { echo polled; return 1; }
BENCH_STOP_GRACE=${SV_GRACE:-1}
[ "$u" = - ] || BENCH_BOUNDED_UNTIL=$u
st=0
bench_bounded "$w" bench_to "$o" "$o" "$@" || st=$?
echo "returned $st"
EOF
# sv_first <pattern>: reads the case's lines up to the first that matches
# <pattern> (true) or ends the supervisor's stop, "grace-end" or
# "group-empty" (false); false at end of file or at the bound too
sv_first() {
	while proc_await '*'; do
		case $PROC_LINE in grace-end | group-empty) return 1 ;; esac
		# shellcheck disable=SC2254 # the pattern is the caller's
		case $PROC_LINE in $1) return 0 ;; esac
	done
	return 1
}
# sv_seen <pattern>...: reads every line to end of file, with the bound
# plus the case's grace (sv_grace) for the whole read, and sets sv_why when
# a <pattern> matched no line; else when end of file did not come by then.
# The verdict is on the set of lines read, never on their order: no line
# ends the read early, as "grace-end" and "group-empty" end sv_first's
# (review round 3)
sv_seen() {
	_se_end=$(($(date +%s) + PROC_BOUND + ${sv_grace:-1}))
	_se_all=
	_se_eof=
	while :; do
		_se_left=$((_se_end - $(date +%s)))
		[ "$_se_left" -gt 0 ] || break
		if ! IFS= read -r -t "$_se_left" PROC_LINE <&6; then
			# bash 3.2's read -t says 1 at the bound as at end of file
			[ "$(date +%s)" -lt "$_se_end" ] && _se_eof=1
			break
		fi
		_se_all="$_se_all
$PROC_LINE"
	done
	for _se_p in "$@"; do
		_se_hit=
		while IFS= read -r _se_l; do
			# shellcheck disable=SC2254 # the pattern is the caller's
			case $_se_l in $_se_p) _se_hit=1 ;; esac
		done << EOS
$_se_all
EOS
		if [ -z "$_se_hit" ]; then
			sv_why="no line $_se_p after the INT, in any order, before end of file"
			return
		fi
	done
	[ -n "$_se_eof" ] || sv_why="the caller or the supervisor outlived the INT by $((PROC_BOUND + ${sv_grace:-1})) s"
}
# sv_case <root> <name> <wall> <until or -> <event> <command> [<line>...]:
# runs the caller on <command> (sh -c), waits for the supervisor's
# "spawned" line, then for the line <event> (a case pattern), sends the
# caller INT, waits for each <line> (a case pattern) in turn, each before
# the supervisor's stop has ended (sv_first), and then for end of file.
# With sv_any set, it instead reads every line to end of file and wants
# each <line> among them, in any order (sv_seen).
# The caller's grace is sv_grace (1); the end of file may take that grace
# on top of the bound. Sets sv_rc (the caller's status), sv_pg (the
# command's process group, from "spawned"), sv_s (the seconds from the INT
# to the end of file) and sv_why (empty when every wait held). What
# outlived the bound is killed: the caller, and the command's group.
sv_case() {
	_sd=$W/sv-$2-$(basename "$1")
	rm -rf "$_sd"
	mkdir -p "$_sd/tmp" && mkfifo "$_sd/fifo" || return 1
	proc_open "$_sd/fifo"
	env TMPDIR="$_sd/tmp" BENCH_BOUNDED_TAP="$_sd/fifo" SV_GRACE="${sv_grace:-1}" python3 -I -c 'import os, signal, sys
signal.signal(signal.SIGINT, signal.SIG_DFL)
os.execvp(sys.argv[1], sys.argv[1:])' /bin/bash "$W/svcaller" "$1" "$3" "$4" "$_sd/out" sh -c "$6" < /dev/null > "$_sd/fifo" 2> "$_sd/err" &
	_sp=$!
	sv_pg= sv_why= sv_s=
	if ! proc_await 'spawned *'; then
		sv_why="no spawned event from the supervisor within 10 s"
	else
		sv_pg=${PROC_LINE##*pgid=}
		proc_alone
		if [ "$5" != spawned ] && ! proc_await "$5"; then
			sv_why="no line $5 within 10 s"
		else
			kill -s INT "$_sp"
			_st0=$(date +%s)
			shift 6
			if [ -n "${sv_any:-}" ]; then
				sv_seen "$@"
			else
				for _sl in "$@"; do
					sv_first "$_sl" || {
						sv_why="no line $_sl after the INT before the supervisor's stop ended (the last line read: ${PROC_LINE:-none})"
						break
					}
				done
			fi
			if [ -z "$sv_why" ] && [ -z "${sv_any:-}" ]; then
				_sb=$PROC_BOUND
				PROC_BOUND=$((PROC_BOUND + ${sv_grace:-1}))
				proc_eof || sv_why="the caller or the supervisor outlived the INT by $PROC_BOUND s"
				PROC_BOUND=$_sb
			fi
			sv_s=$(($(date +%s) - _st0))
		fi
	fi
	if [ -n "$sv_why" ]; then
		kill -s KILL "$_sp" 2> /dev/null
		case $sv_pg in '' | *[!0-9]*) ;; *) kill -s KILL -- "-$sv_pg" 2> /dev/null ;; esac
	fi
	sv_rc=0
	wait "$_sp" 2> /dev/null || sv_rc=$?
	proc_close
	return 0
}
# sv_left: what the case left: the command's group, and the files in its TMPDIR
sv_left() {
	_sl=
	case $sv_pg in '' | *[!0-9]*) ;; *) if kill -0 -- "-$sv_pg" 2> /dev/null; then _sl="the command's group $sv_pg runs"; fi ;; esac
	if [ -n "$(ls -A "$_sd/tmp")" ]; then _sl="${_sl:+$_sl; }scratch files: $(ls -A "$_sd/tmp" | tr '\n' ' ')"; fi
	printf '%s\n' "$_sl"
}
# sv_judge <name>: the verdict of the last sv_case: exit 130 with nothing left
sv_judge() {
	_sj=$sv_why
	[ -n "$_sj" ] || [ "$sv_rc" -eq 130 ] || _sj="the caller exited $sv_rc, not 130"
	[ -n "$_sj" ] || _sj=$(sv_left)
	if [ -n "$_sj" ]; then
		echo "$me: FAIL: sv $1: $_sj ($(tr '\n' '|' < "$_sd/err" | cut -c1-300))"
		fails="$fails sv-$1"
	else
		echo "$me: ok   sv $1: exit 130 in $sv_s s, nothing left"
	fi
}
# an INT at "spawned": the caller exits 130, and its command's group is gone
sv_case "$here" spawned 30 - spawned 'exec sleep 30'
sv_judge spawned
# FIX195 (#726): an INT once the command has exited and left a member that
# ignores TERM (the end-group window of the shell watch) runs the trap at
# once, and the trap's stop sends the supervisor TERM: the caller's "trap"
# line and then the supervisor's "signal name=TERM" both come before the
# supervisor's own stop of the member ends (correctness I1, round 1). The
# grace is above the bound, so a trap that waited for that stop, or a stop
# that sent no TERM, fails at the bound, never by a race; the member is
# killed at the grace's end, and nothing is left. The member ignores TERM
# from its fork on: the command's shell ignores it first, and the member
# inherits that (review round 3). In round 1's form, (trap "" TERM; exec
# sleep 30) &, the member set its ignore itself, racing the supervisor's
# TERM to the group at "exited"; a member that lost that race ended at
# once, and "group-empty" could come before the caller's "trap 130"
sv_grace=$((PROC_BOUND + 2))
sv_case "$here" endgroup 30 - 'exited *' 'trap "" TERM; sleep 30 & exit 0' 'trap 130' 'signal name=TERM'
sv_grace=
sv_judge endgroup
# FIX199 (#741): an INT while the until test's poll waits leaves no scratch
# file in TMPDIR (a bench-poll directory, the events file) and nothing running
sv_case "$here" pollint 30 polled polled 'exec sleep 30'
sv_judge pollint

# 3. the probe: TERM and INT stop the child and the grandchild; the wall
# time does too; after a KILL of the caller, the supervisor's parent watch
# (parent-gone, TASK221 slice 3) stops both: on main they stayed
pout=$(probe "$here")
printf '%s\n' "$pout" | sed "s/^/$me: probe: /"
for c in pins ios-sim ios-device; do
	for k in term int wall; do
		printf '%s\n' "$pout" | grep -E "^$c $k: caller exit [1-9][0-9]*; child gone; grandchild gone$" > /dev/null ||
			{ echo "$me: FAIL: probe $c $k: the caller must fail and leave nothing running"; fails="$fails probe-$c-$k"; }
	done
	printf '%s\n' "$pout" | grep -E "^$c kill: caller exit 137; child gone; grandchild gone$" > /dev/null ||
		{ echo "$me: FAIL: probe $c kill: the stand-ins outlived a KILL of the caller: the supervisor did not stop them"; fails="$fails probe-$c-kill"; }
done
# a second signal in ios-sim's late cleanup call stops that call too, and
# the scratch directory still goes (FIX131)
# the failure says the probe's own line (FIX216): which part failed, the
# exit, the child, the grandchild or the scratch directory
printf '%s\n' "$pout" | grep -E "^ios-sim late: caller exit [1-9][0-9]*; child gone; grandchild gone; scratch removed$" > /dev/null || {
	_l=$(printf '%s\n' "$pout" | grep -E '^ios-sim late:' | head -n 1)
	echo "$me: FAIL: probe ios-sim late: a second signal in cleanup's late call must leave nothing running and no scratch; the probe said: ${_l:-no line}"
	fails="$fails probe-ios-sim-late"
}
# the same with the late grandchild reaped 2 s after its exit (FIX216): its
# zombie is not a stand-in left running
printf '%s\n' "$pout" | grep -E "^ios-sim late slow: caller exit [1-9][0-9]*; child gone; grandchild gone; scratch removed$" > /dev/null || {
	_l=$(printf '%s\n' "$pout" | grep -E '^ios-sim late slow:' | head -n 1)
	echo "$me: FAIL: probe ios-sim late slow: a grandchild reaped late must read as gone once reaped; the probe said: ${_l:-no line}"
	fails="$fails probe-ios-sim-late-slow"
}
# the settle mutant (FIX216): the slow case read at once, as before the
# fix, must see the unreaped grandchild run, or the slow case proves nothing
if [ -n "$mskip" ]; then
	nskip=$((nskip + 1))
else
	_l=$(probe_late "$here" slow 0)
	case $_l in
	"ios-sim late slow: caller exit "[1-9]*"; child gone; grandchild runs; scratch removed") echo "$me: mutant settle: refused (${_l#ios-sim late slow: })" ;;
	*)
		echo "$me: FAIL: mutant settle: the slow case read at once did not see the unreaped grandchild: ${_l:-no line}"
		fails="$fails mutant-settle"
		;;
	esac
fi

# probe_one's slow case (FIX277): the ios-sim grandchild reaped 2 s after
# its exit is read once reaped, so its zombie is not a stand-in left running
printf '%s\n' "$pout" | grep -E "^ios-sim term slow: caller exit [1-9][0-9]*; child gone; grandchild gone$" > /dev/null || {
	_l=$(printf '%s\n' "$pout" | grep -E '^ios-sim term slow:' | head -n 1)
	echo "$me: FAIL: probe ios-sim term slow: a grandchild reaped late must read as gone once reaped; the probe said: ${_l:-no line}"
	fails="$fails probe-ios-sim-term-slow"
}
# the settle-one mutant (FIX277): probe_one's slow case read at once, as
# before the fix, must see the unreaped grandchild run
if [ -n "$mskip" ]; then
	nskip=$((nskip + 1))
else
	_l=$(probe_one "$here" ios-sim term slow 0)
	case $_l in
	"ios-sim term slow: caller exit "[1-9]*"; child gone; grandchild runs") echo "$me: mutant settle-one: refused (${_l#ios-sim term slow: })" ;;
	*)
		echo "$me: FAIL: mutant settle-one: probe_one's slow case read at once did not see the unreaped grandchild: ${_l:-no line}"
		fails="$fails mutant-settle-one"
		;;
	esac
fi
# a real leak reads "runs" through settle (FIX277): 2 s is enough, since a
# live process runs at any bound
_l=$(leak 20)
echo "$me: probe: $_l"
[ "$_l" = "leak: child runs; grandchild runs" ] || {
	echo "$me: FAIL: leak: a stand-in nothing stopped must read as running through settle; the probe said: ${_l:-no line}"
	fails="$fails leak"
}

# The dropped-INT windows of the shell watch and spawn (FIX192), opened in
# ios-device.sh's bounded runs by a staged ps read, are gone with them: its
# bounded runs no longer read ps (TASK221). The INT cases above stand in.

# sv_stage <dir> <file> <old> <new>: a copy of scripts/ in <dir>, <old>
# replaced by <new> once in <file> (a path under scripts/); false when the
# edit does not apply. With the mutants left out it is false too once the
# edit applies, with sv_skip set (empty otherwise), so the caller's
# "elif [ -z "$sv_skip" ]" reports only an edit that does not apply.
sv_skip=
sv_stage() {
	sv_skip=
	rm -rf "$1"
	mkdir -p "$1" && cp -R "$here/scripts" "$1/scripts" || return 1
	python3 -I -c 'import sys
p, old, new = sys.argv[1:4]
s = open(p).read()
if s.count(old) != 1: sys.exit("the edit does not apply: %d" % s.count(old))
open(p, "w").write(s.replace(old, new))' "$1/$2" "$3" "$4" || return 1
	if [ -n "$mskip" ]; then
		sv_skip=1
		nskip=$((nskip + 1))
		return 1
	fi
}

# #741's cleanup, as a committed mutant (review round 1, spec I3): the
# events file's rm -f dropped from bench_bounded_end, which bench_bounded's
# stop (bench_bounded_stop) ends with; the case pollint must refuse it by
# its "scratch files" line
if sv_stage "$W/stage-ev-kept" scripts/bench/core/common.sh '	if [ -n "$BENCH_BOUNDED_EV" ]; then rm -f "$BENCH_BOUNDED_EV" "$BENCH_BOUNDED_EV.tap"; fi' '	:'; then
	sv_case "$W/stage-ev-kept" pollint 30 polled polled 'exec sleep 30'
	_pj=$sv_why
	[ -n "$_pj" ] || [ "$sv_rc" -eq 130 ] || _pj="the caller exited $sv_rc, not 130"
	[ -n "$_pj" ] || _pj=$(sv_left)
	case $_pj in
	*'scratch files: bench-sv.'*) echo "$me: mutant events-kept: refused by sv pollint ($_pj)" ;;
	*)
		echo "$me: FAIL: mutant events-kept passed the sv pollint case: ${_pj:-nothing left}"
		fails="$fails events-kept"
		;;
	esac
elif [ -z "$sv_skip" ]; then
	echo "$me: FAIL: mutant events-kept does not apply"
	fails="$fails events-kept"
fi

# A supervisor that could not empty its command's group (its 126) keeps the
# lock while that group has a member, and says so (TASK221): bench_bounded
# records the group in the lock state, and the lock shell's release waits
# for it. The supervisor is a stand-in, planted in a tool cache of its own
# under the name sv_path gives the real one: it starts the command in a
# process group of its own, says so on the case's FIFO (FAKE_TAP, "fake
# pid=<its pid> pgid=<the group>"), writes its "spawned" event (also to
# the FIFO) and exits 126 at once. The command reads a FIFO, so it runs
# until the case writes there.
# sv_lock126 <root> [<mode>]: the case; <mode> (review round 2) is one of
#   term     the caller's TERM comes after the supervisor's 126 is
#            collected and before the group is recorded: an awk stand-in
#            first on the caller's PATH sends its parent TERM when it is
#            asked for the "reaped" event (bench_bounded_said reaped, the
#            first fork after the collect), and the caller's trap stops the
#            bounded run as bench.sh's does (correctness I1)
#   nospawn  the stand-in writes no "spawned" event (a failed events write;
#            the supervisor's "cannot watch the command" has one, so it
#            is a group record), so there is
#            no group to record: the lock is held by a record that names
#            its release by hand, also once the command has ended, until
#            the case removes it (security I1)
# Sets l126_why (empty: it held). What the case started is killed by its
# group id, which the stand-in said.
sv_bin=$(SV_SRC_DIR=$here/scripts/lib && . "$here/scripts/lib/supervise.sh" && SV_SRC_DIR=$here/scripts/lib && sv_path) || sv_bin=
cat > "$W/fake126" << 'EOF'
#!/bin/sh
while [ "$#" -gt 0 ] && [ "$1" != -- ]; do shift; done
shift
python3 -I -c 'import os, sys
os.setpgid(0, 0)
os.execvp(sys.argv[1], sys.argv[1:])' "$@" < /dev/null > /dev/null 2>&1 9>&- &
echo "fake pid=$$ pgid=$!" >> "$FAKE_TAP"
if [ -z "${FAKE_NOSPAWN:-}" ]; then
	echo "spawned pid=$! pgid=$!" >&9
	echo "spawned pid=$! pgid=$!" >> "$FAKE_TAP"
fi
echo "group-left count=1" >&9
exit 126
EOF
mkdir -p "$W/awkshim" || exit 1
printf '#!/bin/sh\nfor a; do if [ "$a" = e=reaped ]; then kill -s TERM "$PPID"; break; fi; done\nexec %s "$@"\n' "$(command -v awk)" > "$W/awkshim/awk" && chmod 700 "$W/awkshim/awk" || exit 1
sv_lock126() {
	_l6m=${2:-plain}
	_ld=$W/sv-126-$_l6m-$(basename "$1")
	l126_why=
	rm -rf "$_ld"
	mkdir -p "$_ld/cache" "$_ld/state" "$_ld/tmp" && chmod 700 "$_ld/cache" && mkfifo "$_ld/fifo" "$_ld/hold" || return 1
	cp "$W/fake126" "$_ld/cache/${sv_bin##*/}" && chmod 700 "$_ld/cache/${sv_bin##*/}" || return 1
	_lpath=$PATH _lns=
	case $_l6m in
	term) _lpath=$W/awkshim:$PATH ;;
	nospawn) _lns=1 ;;
	esac
	proc_open "$_ld/fifo"
	# the lock shell's lines go to the FIFO too; the command says
	# "command-ended" there as it ends, so the lock shell's last line
	# ("... have ended ...; freeing the lock") must come after it
	# the stand-in is the bounded call's supervisor only: the lock run's own
	# (TASK221 slice 3) is the real one, from the check's cache
	env TMPDIR="$_ld/tmp" BENCH_STATE="$_ld/state" FAKE_TAP="$_ld/fifo" FAKE_NOSPAWN="$_lns" \
		sh "$1/scripts/bench/bench.sh" lock run t126 -- env PATH="$_lpath" SUPERVISE_CACHE="$_ld/cache" sh -c '. "$1/scripts/bench/core/common.sh"; . "$1/scripts/bench/core/lock.sh"
trap '\''trap "" TERM; bench_stop_group "$BENCH_BOUNDED_PID" || :; echo "caller trapped 143"; exit 143'\'' TERM
st=0; bench_bounded 30 sh -c "read x < \"\$0\"; echo command-ended >> \"\$1\"" "$2" "$3" || st=$?; echo "caller bounded $st $BENCH_BOUNDED_HOW"' x "$1" "$_ld/hold" "$_ld/fifo" < /dev/null > "$_ld/fifo" 2>&1 &
	_lp=$!
	_lg= _lf=
	_lw="caller bounded 125 untold"
	[ "$_l6m" != term ] || _lw="caller trapped 143"
	if ! proc_await 'fake *'; then
		l126_why="the stand-in supervisor did not start"
	else
		_lg=${PROC_LINE##*pgid=}
		_lf=${PROC_LINE#fake pid=}
		_lf=${_lf%% *}
		proc_alone
		_lk=$_lg
		if [ "$_l6m" = nospawn ]; then
			_lk=$_lf
			if ! proc_await '*by hand*'; then
				l126_why="the lock was not kept: no line names the record's release by hand"
			else
				case $PROC_LINE in
				*"rm -f '"*"/lock/untold.$_lf'") ;;
				*) l126_why="the lock was not kept by a record named to be removed by hand: $PROC_LINE" ;;
				esac
			fi
		elif ! proc_await 'spawned *'; then
			l126_why="no spawned event from the stand-in"
		fi
		if [ -n "$l126_why" ]; then
			:
		elif ! proc_await 'caller *'; then
			l126_why="the bounded call did not return"
		elif [ "$PROC_LINE" != "$_lw" ]; then
			l126_why="the caller said \"$PROC_LINE\", not \"$_lw\""
		else
			_ll=$(env BENCH_STATE="$_ld/state" sh "$1/scripts/bench/bench.sh" lock status 2>&1)
			case $_ll in
			lock=held*" untold=$_lk"*) ;;
			*) l126_why="the lock was not kept for the group the supervisor could not empty: $_ll" ;;
			esac
		fi
		# a hand record is named as one, with its rm -f, wherever the lock
		# is shown (review round 3, spec I1 and security I1): lock status
		# and a waiter's line (a lock run that gives up at once)
		if [ -z "$l126_why" ] && [ "$_l6m" = nospawn ]; then
			case $_ll in
			*" hand=$_lf"*"rm -f '"*"/lock/untold.$_lf'"*) ;;
			*) l126_why="the hand record was not named in lock status: $_ll" ;;
			esac
			_lwo=$(env BENCH_STATE="$_ld/state" BENCH_LOCK_WAIT=0 sh "$1/scripts/bench/bench.sh" lock run w126 -- true 2>&1)
			case $_lwo in
			*"hand record $_lf"*"rm -f '"*"/lock/untold.$_lf'"*) ;;
			*) l126_why="${l126_why:+$l126_why; }the hand record was not named in a waiter's line: $_lwo" ;;
			esac
		fi
		if [ -z "$l126_why" ] && ! proc_await 'bench: keeping the lock while recorded pid*'; then
			l126_why="the lock shell did not say it kept the lock"
		elif [ -z "$l126_why" ] && [ "$_l6m" = nospawn ]; then
			case $PROC_LINE in
			*"hand record $_lf"*"rm -f '"*"/lock/untold.$_lf'"*) ;;
			*) l126_why="the hand record was not named in the keep note: $PROC_LINE" ;;
			esac
		fi
	fi
	# the command may end now: the lock shell frees the lock once its group
	# is gone, or, for a record kept by hand, once the case removes it
	exec 7<> "$_ld/hold"
	echo go >&7
	exec 7>&-
	if [ -z "$l126_why" ]; then
		if ! proc_await '*ended*'; then
			l126_why="neither the command nor the lock shell said it ended"
		elif [ "$PROC_LINE" != command-ended ]; then
			l126_why="the lock was not kept until the group was gone: \"$PROC_LINE\" came first"
		fi
	fi
	if [ -z "$l126_why" ] && [ "$_l6m" = nospawn ]; then
		# the record holds by itself, not by the group: still held, then
		# removed by hand as its line says
		_ll=$(env BENCH_STATE="$_ld/state" sh "$1/scripts/bench/bench.sh" lock status 2>&1)
		case $_ll in
		lock=held*" untold=$_lf"*) ;;
		*) l126_why="the lock was not kept by hand once the command ended: $_ll" ;;
		esac
	fi
	# the release by hand (a case that held no record removes nothing)
	if [ "$_l6m" = nospawn ] && [ -n "$_lf" ]; then rm -f "$_ld/state/lock/untold.$_lf"; fi
	if ! proc_eof; then
		l126_why=${l126_why:-"the lock shell did not exit once the group was gone"}
		kill -s KILL "$_lp" 2> /dev/null
	fi
	case $_lg in '' | *[!0-9]*) ;; *) kill -s KILL -- "-$_lg" 2> /dev/null ;; esac
	wait "$_lp"
	proc_close
	if [ -z "$l126_why" ]; then
		_ll=$(env BENCH_STATE="$_ld/state" sh "$1/scripts/bench/bench.sh" lock status 2>&1)
		[ "$_ll" = lock=free ] || l126_why="the lock was not freed once the group was gone: $_ll"
	fi
}
if [ -z "$sv_bin" ]; then
	echo "$me: FAIL: sv 126: no supervisor built"
	fails="$fails sv-126"
else
	sv_lock126 "$here"
	if [ -n "$l126_why" ]; then
		echo "$me: FAIL: sv 126: $l126_why"
		fails="$fails sv-126"
	else
		echo "$me: ok   sv 126: the lock is kept while the group runs, said, and freed after"
	fi
	# the mutants, each with the lock freed while the group runs: the group
	# not recorded on a 126; the record not written; the lock shell's
	# release not waiting for it (FIX184's two, moved here from check-bench)
	for _lm in \
		'lock-freed-on-126|scripts/bench/core/common.sh|	*) _bu_k=group ;;|	*) return 0 ;;' \
		'record-not-written|scripts/bench/core/lock.sh|mv -f "$_lk_t" "${BENCH_LOCK_DIR:?}/untold.$1"|false' \
		'release-no-wait|scripts/bench/core/lock.sh|while bench_lock_untold_live; do bench_nap 1; done|:'; do
		_lmn=${_lm%%|*} _lmr=${_lm#*|}
		_lmf=${_lmr%%|*} _lmr=${_lmr#*|}
		if sv_stage "$W/stage-$_lmn" "$_lmf" "${_lmr%%|*}" "${_lmr#*|}"; then
			sv_lock126 "$W/stage-$_lmn"
			case $l126_why in
			'the lock was not kept'* | 'the lock shell did not say'*) echo "$me: mutant $_lmn: refused ($l126_why)" ;;
			*)
				echo "$me: FAIL: mutant $_lmn passed the 126 case: ${l126_why:-held}"
				fails="$fails $_lmn"
				;;
			esac
		elif [ -z "$sv_skip" ]; then
			echo "$me: FAIL: mutant $_lmn does not apply"
			fails="$fails $_lmn"
		fi
	done
	# review round 2: a 126 frees the lock only on positive evidence, so a
	# TERM between the collected 126 and its record, and a 126 that named
	# no group, both keep it
	sv_lock126 "$here" term
	if [ -n "$l126_why" ]; then
		echo "$me: FAIL: sv 126 term: $l126_why"
		fails="$fails sv-126-term"
	else
		echo "$me: ok   sv 126 term: a TERM after the 126 is collected keeps the lock while the group runs"
	fi
	sv_lock126 "$here" nospawn
	if [ -n "$l126_why" ]; then
		echo "$me: FAIL: sv 126 nospawn: $l126_why"
		fails="$fails sv-126-nospawn"
	else
		echo "$me: ok   sv 126 nospawn: a 126 with no group named keeps the lock until it is released by hand"
	fi
	# the mutants, each with the reason it must be refused for: a 126 with
	# no group named records nothing (round 1's note only); lock status does
	# not mark the hand record (review round 3). Round 2's
	# trap-status-dropped is judged by the window case below (review round
	# 3): the term case's "spawned" event records the group without the
	# collected status.
	for _lm in \
		'nospawn|the lock was not kept|hand-not-recorded|scripts/bench/core/common.sh|		_bu_k=hand|		return 0' \
		'nospawn|the hand record was not named in lock status|status-hand-unmarked|scripts/bench/core/lock.sh|		_ls_k=$BENCH_LOCK_HAND|		_ls_k='; do
		_lmc=${_lm%%|*} _lmr=${_lm#*|}
		_lmx=${_lmr%%|*} _lmr=${_lmr#*|}
		_lmn=${_lmr%%|*} _lmr=${_lmr#*|}
		_lmf=${_lmr%%|*} _lmr=${_lmr#*|}
		if sv_stage "$W/stage-$_lmn" "$_lmf" "${_lmr%%|*}" "${_lmr#*|}"; then
			sv_lock126 "$W/stage-$_lmn" "$_lmc"
			case $l126_why in
			"$_lmx"*) echo "$me: mutant $_lmn: refused by $_lmc ($l126_why)" ;;
			*)
				echo "$me: FAIL: mutant $_lmn passed the 126 $_lmc case: ${l126_why:-held}"
				fails="$fails $_lmn"
				;;
			esac
		elif [ -z "$sv_skip" ]; then
			echo "$me: FAIL: mutant $_lmn does not apply"
			fails="$fails $_lmn"
		fi
	done
fi
# The trap's window in sv_wait (review round 3, correctness I1 and security
# I2): a trap that lands after sv_wait's wait has collected the
# supervisor's 126, at either point before SV_PID is cleared, under
# /bin/sh (bench.sh's shell, where a second wait on the collected pid
# gives 127, not the 126 bash gives again). Deterministic: the state that
# trap would see is set up by hand (the supervisor stand-in exits 126 and
# is waited for, as sv_wait's wait does), and bench_bounded_stop is called
# there; nothing sleeps, and no pid is signalled (sv_term only resolves
# the pid). The record is printed, not written.
#   wait    just after the wait returned (SV_STATUS still empty)
#   status  just after SV_STATUS=, before SV_PID= (SV_STATUS set)
#   done    just after SV_PID= (round 2's window, before bench_bounded
#           has recorded the 126)
# The events are "spawned" (a group to record), none (no group: a hand
# record), or "spawned" and "reaped" (the command's own 126: no record).
# A "term" line says sv_stop would have sent the collected supervisor's
# pid a TERM and waited for it again: only at "wait", where nothing tells
# the shell it was collected.
cat > "$W/svwindow" << 'EOF'
# svwindow <root> <wait|status|done> <spawned|none|reaped> <events file>
r=$1 at=$2 evs=$3
. "$r/scripts/lib/supervise.sh"
. "$r/scripts/bench/core/common.sh"
bench_lock_record() { echo "recorded $2"; }
sv_term() {
	sv_pid
	[ -z "$SV_PID" ] || echo term
}
sh -c 'exit 126' &
SV_PID=$!
BENCH_BOUNDED_PID=$SV_PID
BENCH_BOUNDED_EV=$4
: > "$BENCH_BOUNDED_EV"
case $evs in spawned | reaped) echo "spawned pid=$SV_PID pgid=$SV_PID" >> "$BENCH_BOUNDED_EV" ;; esac
[ "$evs" != reaped ] || echo "reaped status=126" >> "$BENCH_BOUNDED_EV"
SV_STATUS=
_r=0
wait "$SV_PID" 2> /dev/null || _r=$?
[ "$at" = wait ] || SV_STATUS=$_r
[ "$at" != done ] || SV_PID=
bench_bounded_stop 2> /dev/null
echo "end"
EOF
# sv_window <root>: the six states, each with the lines it must give
# (spaces for newlines); sets win_why (empty: all held)
sv_window() {
	win_why=
	for _wc in 'wait:spawned:term recorded group' 'status:spawned:recorded group' 'done:spawned:recorded group' \
		'wait:none:term recorded hand' 'done:none:recorded hand' 'wait:reaped:term'; do
		_wa=${_wc%%:*} _wr=${_wc#*:}
		_we=${_wr%%:*} _ww="${_wr#*:} end "
		_wo=$(/bin/sh "$W/svwindow" "$1" "$_wa" "$_we" "$W/svwindow.ev" 2>&1 | tr '\n' ' ')
		[ "$_wo" = "$_ww" ] || win_why="${win_why:+$win_why; }the trap at $_wa with events $_we gave \"$_wo\", not \"$_ww\""
	done
	rm -f "$W/svwindow.ev"
}
sv_window "$here"
if [ -n "$win_why" ]; then
	echo "$me: FAIL: sv window: $win_why"
	fails="$fails sv-window"
else
	echo "$me: ok   sv window: a trap after sv_wait's wait, under /bin/sh, records the 126 by the supervisor's events"
fi
# the mutants: the status decided by the wait alone (no events check); a
# collected status not used (round 2's trap-status-dropped, moved here: the
# events now record the term case's group without it); the status used only
# once SV_PID is clear (round 2's order: the collected supervisor is sent a
# TERM and waited for again). Each is refused only by the state its change
# breaks, with the lines that change gives (<name>|<state>|<lines>|...).
for _lm in \
	'events-unchecked|wait with events spawned|term end |scripts/bench/core/common.sh|	elif bench_bounded_lost "$_bs_st"; then|	elif false; then' \
	'trap-status-dropped|done with events none|end |scripts/bench/core/common.sh|	if [ -n "$SV_STATUS" ]; then|	if false; then' \
	'status-after-pid|status with events spawned|term recorded group end |scripts/bench/core/common.sh|	if [ -n "$SV_STATUS" ]; then|	if [ -z "$SV_PID" ] && [ -n "$SV_STATUS" ]; then'; do
	_lmn=${_lm%%|*} _lmr=${_lm#*|}
	_lmx=${_lmr%%|*} _lmr=${_lmr#*|}
	_lmx="the trap at $_lmx gave \"${_lmr%%|*}\"" _lmr=${_lmr#*|}
	_lmf=${_lmr%%|*} _lmr=${_lmr#*|}
	if sv_stage "$W/stage-$_lmn" "$_lmf" "${_lmr%%|*}" "${_lmr#*|}"; then
		sv_window "$W/stage-$_lmn"
		case $win_why in
		*"$_lmx"*) echo "$me: mutant $_lmn: refused by window ($win_why)" ;;
		*)
			echo "$me: FAIL: mutant $_lmn passed the window case: ${win_why:-held}"
			fails="$fails $_lmn"
			;;
		esac
	elif [ -z "$sv_skip" ]; then
		echo "$me: FAIL: mutant $_lmn does not apply"
		fails="$fails $_lmn"
	fi
done
# A hand record's printed rm -f reads back as its path, a ' in the lock
# directory included (review round 3, security N2): the line, with its
# "rm -f" read as printf, is run by sh, and must print the path
_hq_d="$W/hand'q/lock"
_hq_l=$(sh -c '. "$1/scripts/bench/core/common.sh"; . "$1/scripts/bench/core/lock.sh"; BENCH_LOCK_DIR=$2; bench_lock_hand_rm 42' sh "$here" "$_hq_d" 2>&1)
case $_hq_l in
"rm -f "*) _hq_o=$(sh -c "printf %s ${_hq_l#rm -f }" 2>&1) ;;
*) _hq_o="no rm -f: $_hq_l" ;;
esac
if [ "$_hq_o" = "$_hq_d/untold.42" ]; then
	echo "$me: ok   hand quote: the printed rm -f names the record's path, a ' in it included"
else
	echo "$me: FAIL: hand quote: the printed \"$_hq_l\" reads back as \"$_hq_o\", not \"$_hq_d/untold.42\""
	fails="$fails hand-quote"
fi
# A group record whose id a later process group has taken holds nothing
# (security I2, round 1), as a pid record's does: the group is started
# first, in a group of its own (its "up" line on a FIFO says so), then
# two records name it: one written before it started (a fixed past time),
# which must hold nothing, and one written after (a fixed future time),
# which must hold the lock while the group has a member. Sets gr_why.
sv_reuse() {
	_rd=$W/sv-reuse-$(basename "$1")
	gr_why=
	rm -rf "$_rd"
	mkdir -p "$_rd/old" "$_rd/new" && mkfifo "$_rd/fifo" "$_rd/hold" || return 1
	proc_open "$_rd/fifo"
	python3 -I -c 'import os, sys
os.setpgid(0, 0)
os.execvp(sys.argv[1], sys.argv[1:])' sh -c 'echo up; read x < "$0"' "$_rd/hold" < /dev/null > "$_rd/fifo" 2> /dev/null &
	_rg=$!
	if ! proc_await up; then
		gr_why="the group did not start"
	else
		printf 'pid=%s\nstart=-\nwritten=Mon Jan 1 00:00:00 2024\ntoken=t\ngroup=%s\n' "$_rg" "$_rg" > "$_rd/old/untold.$_rg"
		printf 'pid=%s\nstart=-\nwritten=Fri Jan 1 00:00:00 2100\ntoken=t\ngroup=%s\n' "$_rg" "$_rg" > "$_rd/new/untold.$_rg"
		_rq='. "$1/scripts/bench/core/common.sh"; . "$1/scripts/bench/core/lock.sh"; BENCH_LOCK_DIR=$2; r=0; bench_lock_untold_live || r=$?; echo "$r [$BENCH_LOCK_UNTOLD]"'
		_ro=$(sh -c "$_rq" sh "$1" "$_rd/old" 2>&1)
		_rn=$(sh -c "$_rq" sh "$1" "$_rd/new" 2>&1)
		[ "$_ro" = "1 []" ] || gr_why="a record written before its group started holds the lock: $_ro"
		[ "$_rn" = "0 [$_rg]" ] || gr_why="${gr_why:+$gr_why; }a record written after its group started does not hold the lock: $_rn"
	fi
	exec 7<> "$_rd/hold"
	echo go >&7
	exec 7>&-
	wait "$_rg" 2> /dev/null
	proc_close
}
sv_reuse "$here"
if [ -n "$gr_why" ]; then
	echo "$me: FAIL: group reuse: $gr_why"
	fails="$fails group-reuse"
else
	echo "$me: ok   group reuse: a group id taken after the record was written holds nothing"
fi
# the mutant: a group record is live by kill -0 alone again
if sv_stage "$W/stage-reuse" scripts/bench/core/lock.sh '			if bench_lock_untold_reused "$_lu_p" "$(bench_kv "$_lu_h" written)"; then continue; fi
			BENCH_LOCK_UNTOLD="${BENCH_LOCK_UNTOLD:+$BENCH_LOCK_UNTOLD }$_lu_p"' '			BENCH_LOCK_UNTOLD="${BENCH_LOCK_UNTOLD:+$BENCH_LOCK_UNTOLD }$_lu_p"'; then
	sv_reuse "$W/stage-reuse"
	case $gr_why in
	'a record written before its group started holds the lock'*) echo "$me: mutant group-reuse-unchecked: refused ($gr_why)" ;;
	*)
		echo "$me: FAIL: mutant group-reuse-unchecked passed the group reuse case: ${gr_why:-held}"
		fails="$fails group-reuse-unchecked"
		;;
	esac
elif [ -z "$sv_skip" ]; then
	echo "$me: FAIL: mutant group-reuse-unchecked does not apply"
	fails="$fails group-reuse-unchecked"
fi

# the mutant: sv_stop sends the supervisor no TERM, so a caller's INT
# waits for the command to the wall time (30 s, past the 10 s bound), and
# in the endgroup case no "signal name=TERM" comes before the stop's end
if sv_stage "$W/stage-noterm" scripts/lib/supervise.sh '	[ -z "$SV_PID" ] || kill -s TERM "$SV_PID" 2> /dev/null || :' '	:'; then
	sv_case "$W/stage-noterm" spawned 30 - spawned 'exec sleep 30'
	case $sv_why in
	*'outlived the INT'*) echo "$me: mutant sv-no-term: refused by spawned ($sv_why)" ;;
	*)
		echo "$me: FAIL: mutant sv-no-term (sv_stop sends no TERM) passed the spawned case: ${sv_why:-exit $sv_rc}"
		fails="$fails sv-no-term"
		;;
	esac
	# judged only by what the mutant changes, whether the supervisor got a
	# TERM: every line to end of file is read (sv_any), so the order of
	# "trap 130" and "group-empty" cannot change the verdict (review round
	# 3). Nothing else sends the supervisor TERM here: the case's INT goes
	# to the caller's pid alone, and its KILLs come after the verdict
	sv_grace=$((PROC_BOUND + 2)) sv_any=1
	sv_case "$W/stage-noterm" endgroup 30 - 'exited *' 'trap "" TERM; sleep 30 & exit 0' 'signal name=TERM'
	sv_grace= sv_any=
	case $sv_why in
	'no line signal name=TERM'*) echo "$me: mutant sv-no-term: refused by endgroup ($sv_why)" ;;
	*)
		echo "$me: FAIL: mutant sv-no-term (sv_stop sends no TERM) passed the endgroup case: ${sv_why:-exit $sv_rc}"
		fails="$fails sv-no-term-endgroup"
		;;
	esac
elif [ -z "$sv_skip" ]; then
	echo "$me: FAIL: mutant sv-no-term does not apply"
	fails="$fails sv-no-term"
fi
# the mutant's verdict by construction (review round 3), both ways. On each
# line stream a run of it can give after the INT, read from a file on fd 6
# as the case reads its FIFO, sv_seen gives: the one refusal when no line
# is "signal name=TERM" (N: streams, "trap 130" before or after
# "group-empty"; sv_first, round 1's in-order read, gave "no line trap 130"
# on the last two, the line two loaded runs printed); and no refusal when
# "signal name=TERM" comes after "group-empty", after "trap 130" or after
# "grace-end" (P: streams). A reader that reads in order and stops at
# "grace-end" or "group-empty" refuses the P: streams, so the case tells it
# from sv_seen
_eo_why=
for _eo_s in 'N:trap 130|term-sent name=TERM|grace-end|kill-sent|group-empty|reaped status=137' \
	'N:term-sent name=TERM|trap 130|grace-end|kill-sent|group-empty|reaped status=137' \
	'N:term-sent name=TERM|group-empty|trap 130|reaped status=0' \
	'N:term-sent name=TERM|group-empty|reaped status=0|trap 130' \
	'P:term-sent name=TERM|group-empty|signal name=TERM|trap 130|reaped status=0' \
	'P:trap 130|term-sent name=TERM|grace-end|kill-sent|group-empty|signal name=TERM|reaped status=137' \
	'P:term-sent name=TERM|trap 130|signal name=TERM|group-empty|reaped status=0' \
	'P:trap 130|term-sent name=TERM|grace-end|signal name=TERM|kill-sent|group-empty|reaped status=137'; do
	printf '%s\n' "${_eo_s#?:}" | tr '|' '\n' > "$W/eo.lines"
	exec 6< "$W/eo.lines"
	sv_why=
	sv_grace=$((PROC_BOUND + 2))
	sv_seen 'signal name=TERM'
	sv_grace=
	exec 6<&-
	case ${_eo_s%"${_eo_s#?}"}:$sv_why in
	'N:no line signal name=TERM after the INT, in any order, before end of file') ;;
	P:) ;;
	*) _eo_why="${_eo_why:+$_eo_why; }[$_eo_s] gave \"$sv_why\"" ;;
	esac
done
rm -f "$W/eo.lines"
if [ -n "$_eo_why" ]; then
	echo "$me: FAIL: sv endgroup order: the mutant's verdict depends on the order of its lines: $_eo_why"
	fails="$fails sv-endgroup-order"
else
	echo "$me: ok   sv endgroup order: no TERM line, in any order of trap 130 and group-empty, gives the one refusal; a TERM line after group-empty, trap 130 or grace-end gives none"
fi

# The lock run under the supervisor (TASK221 slice 3): bench.sh lock run
# runs its command through bench_bounded_run, so its events reach
# BENCH_BOUNDED_TAP, and each case waits on them (tests/lib/proc.sh, a
# failure bound of 60 s): no sleep, no ps. The lock shell starts with SIGINT
# at its default (python3, as sv_case does), its lines go to a file, and
# end of file on the FIFO means the supervisor (and its tee) are gone.
# sv_lockrun <root> <mode> sets lr_why (empty: it held):
#   term  the command ignores TERM from its start, then says "ready" on the
#         FIFO; a TERM goes to the lock shell. The supervisor must be sent
#         TERM ("signal name=TERM"), and at "term-sent" lock status must
#         still show the lock held: the group ignores TERM and is KILLed
#         only after the lock's grace (10 s, BENCH_STOP_GRACE=5), so the
#         lock is held there by construction. Then "reaped", end of file,
#         exit 143, and the lock free.
#   int   an INT goes to the lock shell at "spawned": exit 130, the lock
#         free, the command's group gone and no scratch file in TMPDIR.
sv_lockrun() {
	_rd=$W/sv-lr-$2-$(basename "$1")
	lr_why=
	rm -rf "$_rd"
	mkdir -p "$_rd/tmp" "$_rd/state" && mkfifo "$_rd/fifo" || return 1
	_rb=$PROC_BOUND
	PROC_BOUND=60
	proc_open "$_rd/fifo"
	if [ "$2" = term ]; then
		_rc='trap "" TERM; echo ready >> "$0"; exec sleep 120'
	else
		_rc='exec sleep 120'
	fi
	env TMPDIR="$_rd/tmp" BENCH_STATE="$_rd/state" BENCH_BOUNDED_TAP="$_rd/fifo" BENCH_STOP_GRACE=5 python3 -I -c 'import os, signal, sys
signal.signal(signal.SIGINT, signal.SIG_DFL)
os.execvp(sys.argv[1], sys.argv[1:])' sh "$1/scripts/bench/bench.sh" lock run lr -- sh -c "$_rc" "$_rd/fifo" < /dev/null > "$_rd/out" 2>&1 &
	_rp=$!
	_rg=
	if ! proc_await 'spawned *'; then
		lr_why="no spawned event from the lock run's supervisor within $PROC_BOUND s"
	else
		_rg=${PROC_LINE##*pgid=}
		proc_alone
		if [ "$2" = int ]; then
			kill -s INT "$_rp"
		elif ! proc_await ready; then
			lr_why="the command did not say it ignores TERM"
		else
			kill -s TERM "$_rp"
			if ! proc_await 'signal name=TERM'; then
				lr_why="sv_run did not forward TERM: no signal name=TERM within $PROC_BOUND s"
			elif ! proc_await 'term-sent *'; then
				lr_why="the supervisor sent its group no TERM"
			else
				_rl=$(env BENCH_STATE="$_rd/state" sh "$1/scripts/bench/bench.sh" lock status 2>&1)
				case $_rl in
				lock=held*) ;;
				*) lr_why="the lock was freed before reaped: at term-sent, $_rl" ;;
				esac
				if [ -z "$lr_why" ] && ! proc_await 'reaped *'; then lr_why="no reaped event"; fi
			fi
		fi
	fi
	if [ -z "$lr_why" ] && ! proc_eof; then lr_why="the supervisor outlived the stop by $PROC_BOUND s"; fi
	if [ -n "$lr_why" ]; then
		kill -s KILL "$_rp" 2> /dev/null
		case $_rg in '' | *[!0-9]*) ;; *) kill -s KILL -- "-$_rg" 2> /dev/null ;; esac
	fi
	_rs=0
	wait "$_rp" 2> /dev/null || _rs=$?
	proc_close
	PROC_BOUND=$_rb
	[ -n "$lr_why" ] && return 0
	_rw=143
	[ "$2" = term ] || _rw=130
	[ "$_rs" -eq "$_rw" ] || lr_why="the lock shell exited $_rs, not $_rw ($(tr '\n' '|' < "$_rd/out" | cut -c1-300))"
	_rl=$(env BENCH_STATE="$_rd/state" sh "$1/scripts/bench/bench.sh" lock status 2>&1)
	[ "$_rl" = lock=free ] || lr_why="${lr_why:+$lr_why; }the lock was not freed: $_rl"
	case $_rg in '' | *[!0-9]*) ;; *)
		if kill -0 -- "-$_rg" 2> /dev/null; then lr_why="${lr_why:+$lr_why; }the command's group $_rg runs"; fi
		;;
	esac
	if [ -n "$(ls -A "$_rd/tmp")" ]; then lr_why="${lr_why:+$lr_why; }scratch files: $(ls -A "$_rd/tmp" | tr '\n' ' ')"; fi
}
for _lrm in term int; do
	sv_lockrun "$here" "$_lrm"
	if [ -n "$lr_why" ]; then
		echo "$me: FAIL: lock run $_lrm: $lr_why"
		fails="$fails lock-run-$_lrm"
	elif [ "$_lrm" = term ]; then
		echo "$me: ok   lock run term: a TERM to the lock shell while its command ignores TERM keeps the lock until reaped, then frees it (exit 143)"
	else
		echo "$me: ok   lock run int: an INT at spawned: exit 130, the lock free, nothing left"
	fi
done
# the mutants, each refused by its own line in the term case: the lock
# freed before the stop (bench.sh's trap releases first), and sv_run's
# stop sending no TERM (the supervisor is then never told, and the case's
# bound ends it)
for _lm in \
	'lock-freed-before-reaped^scripts/bench/bench.sh^	if [ -n "${BENCH_BOUNDED_PID:-}" ]; then bench_stop_group^	bench_lock_release; if [ -n "${BENCH_BOUNDED_PID:-}" ]; then bench_stop_group^the lock was freed before reaped' \
	'sv-run-no-term^scripts/lib/supervise.sh^	[ -z "$SV_PID" ] || kill -s TERM "$SV_PID" 2> /dev/null || :^	:^sv_run did not forward TERM'; do
	# fields apart by ^, since the edits hold |
	_lmn=${_lm%%^*} _lmr=${_lm#*^}
	_lmf=${_lmr%%^*} _lmr=${_lmr#*^}
	_lmo=${_lmr%%^*} _lmr=${_lmr#*^}
	_lmw=${_lmr%%^*} _lmx=${_lmr#*^}
	if sv_stage "$W/stage-$_lmn" "$_lmf" "$_lmo" "$_lmw"; then
		sv_lockrun "$W/stage-$_lmn" term
		case $lr_why in
		"$_lmx"*) echo "$me: mutant $_lmn: refused by lock run term ($lr_why)" ;;
		*)
			echo "$me: FAIL: mutant $_lmn passed the lock run term case: ${lr_why:-held}"
			fails="$fails $_lmn"
			;;
		esac
	elif [ -z "$sv_skip" ]; then
		echo "$me: FAIL: mutant $_lmn does not apply"
		fails="$fails $_lmn"
	fi
done
# The lock is held while the command's group has a member, whatever kills
# the lock shell or its supervisor (TASK221 slice 3, review round 1:
# security B1, correctness I2, spec I4). The holder's child= is the
# supervisor, which shares the lock shell's process group, so neither of
# them stands for the command's group; the group the supervisor named
# ("spawned") does. The command says its pid (its group's id) on the FIFO
# and reads a second FIFO, so it runs until the case writes there.
# sv_lockkill <root> <mode> sets lk_why (empty: it held):
#   group  the lock shell leads a process group of its own (python3
#          setpgid), and at the supervisor's "spawned" (BENCH_BOUNDED_TAP)
#          that whole group is KILLed: the lock shell, the supervisor and
#          its tee alike. Nothing is left to stop the command.
#   sv126  the lock run's supervisor is a stand-in (SUPERVISE_CACHE, as the
#          sv 126 case plants one) that starts the command in a group of
#          its own, names it ("spawned" on fd 9), then waits for its
#          parent's exit (a kqueue in python3) and exits 126 with the group
#          left; the lock shell alone is KILLed.
#   sv     the real supervisor alone is KILLed (the holder's child=, the
#          command's parent), while the lock shell lives (review round 2,
#          security B1): its "spawned" with no "reaped" is its 126, so the
#          lock shell records the group, says the command may still run,
#          keeps the lock while the group has a member, and exits 125 once
#          it is empty. The lock shell runs under a sh that says its exit
#          on the FIFO, which also takes the lock shell's output.
# Each then wants, while the command runs: lock status alive=yes, and a
# second lock run with BENCH_LOCK_WAIT=1 exiting 75. Once the command has
# ended: a lock run reclaims the lock (exit 0), and the lock is free.
cat > "$W/lkstand" << 'EOF'
#!/bin/sh
while [ "$#" -gt 0 ] && [ "$1" != -- ]; do shift; done
shift
pp=$PPID
python3 -I -c 'import os, sys
os.setpgid(0, 0)
os.execvp(sys.argv[1], sys.argv[1:])' "$@" < /dev/null > /dev/null 2>&1 9>&- &
echo "spawned pid=$! pgid=$!" >&9
echo "fake pid=$$ pgid=$!" >> "$FAKE_TAP"
python3 -I -c 'import select, sys
kq = select.kqueue()
try:
    kq.control([select.kevent(int(sys.argv[1]), select.KQ_FILTER_PROC, select.KQ_EV_ADD, select.KQ_NOTE_EXIT)], 0)
    kq.control(None, 1)
except OSError:
    pass' "$pp" 9>&-
echo "group-left count=1" >&9
echo "fake-exit 126" >> "$FAKE_TAP"
exit 126
EOF
sv_lockkill() {
	_kd=$W/sv-lk-$2-$(basename "$1")
	lk_why=
	rm -rf "${_kd:?}"
	mkdir -p "${_kd:?}/tmp" "${_kd:?}/state" "${_kd:?}/cache" && chmod 700 "${_kd:?}/cache" && mkfifo "${_kd:?}/fifo" "${_kd:?}/hold" || return 1
	_kb=$PROC_BOUND
	PROC_BOUND=60
	proc_open "$_kd/fifo"
	_kc='echo "command pid=$$ ppid=$PPID" >> "$0"; read x < "$1"; echo command-ended >> "$0"'
	if [ "$2" = group ]; then
		env TMPDIR="$_kd/tmp" BENCH_STATE="$_kd/state" BENCH_BOUNDED_TAP="$_kd/fifo" python3 -I -c 'import os, sys
os.setpgid(0, 0)
os.execvp(sys.argv[1], sys.argv[1:])' sh "$1/scripts/bench/bench.sh" lock run lk -- sh -c "$_kc" "$_kd/fifo" "$_kd/hold" < /dev/null > "$_kd/out" 2>&1 &
	elif [ "$2" = sv ]; then
		env TMPDIR="$_kd/tmp" BENCH_STATE="$_kd/state" BENCH_BOUNDED_TAP="$_kd/fifo" sh -c 'sh "$@"; echo "lock-shell-exit $?"' \
			sh "$1/scripts/bench/bench.sh" lock run lk -- sh -c "$_kc" "$_kd/fifo" "$_kd/hold" < /dev/null > "$_kd/fifo" 2>&1 &
	else
		[ -n "$sv_bin" ] && cp "$W/lkstand" "$_kd/cache/${sv_bin##*/}" && chmod 700 "$_kd/cache/${sv_bin##*/}" || return 1
		env TMPDIR="$_kd/tmp" BENCH_STATE="$_kd/state" SUPERVISE_CACHE="$_kd/cache" FAKE_TAP="$_kd/fifo" \
			sh "$1/scripts/bench/bench.sh" lock run lk -- sh -c "$_kc" "$_kd/fifo" "$_kd/hold" < /dev/null > "$_kd/out" 2>&1 &
	fi
	_kp=$!
	# the command's pid, and the line that names its group ("spawned" from
	# the tap, or the stand-in's "fake"), in either order
	_kg= _kn= _kq=
	while { [ -z "$_kg" ] || [ -z "$_kn" ]; } && proc_await '*'; do
		case $PROC_LINE in
		'command pid='*)
			_kg=${PROC_LINE#command pid=}
			_kq=${_kg##* ppid=}
			_kg=${_kg%% *}
			;;
		'spawned '* | 'fake '*) _kn=${PROC_LINE##*pgid=} ;;
		esac
	done
	if [ -z "$_kg" ] || [ -z "$_kn" ]; then
		lk_why="the command did not start (command pid [$_kg], group [$_kn])"
	elif [ "$_kg" != "$_kn" ]; then
		lk_why="the command $_kg does not lead the group $_kn"
	fi
	proc_alone
	if [ -z "$lk_why" ]; then
		if [ "$2" = group ]; then
			kill -s KILL -- "-$_kp" 2> /dev/null
		elif [ "$2" = sv ]; then
			# the supervisor, the command's parent; the lock shell lives on
			case $_kq in
			'' | 0* | 1 | *[!0-9]*) lk_why="the command named no parent: [$_kq]" ;;
			*) kill -s KILL "$_kq" 2> /dev/null ;;
			esac
			_kz=
			while [ -z "$lk_why" ] && proc_await '*'; do
				case $PROC_LINE in
				'bench: '*'it may still run')
					_kz=1
					break
					;;
				'lock-shell-exit '*)
					lk_why="the lock shell exited ${PROC_LINE#lock-shell-exit } at its supervisor's KILL with no untold note, the command's group running"
					;;
				esac
			done
			[ -n "$lk_why" ] || [ -n "$_kz" ] || lk_why="no line from the lock shell within $PROC_BOUND s of its supervisor's KILL"
		else
			kill -s KILL "$_kp" 2> /dev/null
		fi
		[ "$2" = sv ] || wait "$_kp" 2> /dev/null
		if [ -n "$lk_why" ]; then
			:
		elif [ "$2" = sv126 ] && ! proc_await 'fake-exit 126'; then
			lk_why="the stand-in did not exit 126 after its parent's KILL"
		elif ! kill -0 -- "-$_kg" 2> /dev/null; then
			lk_why="the command's group $_kg did not outlive the KILL"
		fi
	fi
	if [ -z "$lk_why" ]; then
		_kl=$(env BENCH_STATE="$_kd/state" sh "$1/scripts/bench/bench.sh" lock status 2>&1)
		case $_kl in
		lock=held*' alive=yes'*) ;;
		*) lk_why="the lock was taken as gone while the command's group ran: $_kl" ;;
		esac
		if [ "$2" = sv ]; then
			case $_kl in
			*" child=$_kq "*) ;;
			*) lk_why="${lk_why:+$lk_why; }the KILLed pid $_kq is not the holder's child=: $_kl" ;;
			esac
		fi
		_ks=0
		env TMPDIR="$_kd/tmp" BENCH_STATE="$_kd/state" BENCH_LOCK_WAIT=1 BENCH_LOCK_POLL=0.2 sh "$1/scripts/bench/bench.sh" lock run lk2 -- true > /dev/null 2>&1 || _ks=$?
		[ "$_ks" -eq 75 ] || lk_why="${lk_why:+$lk_why; }a second lock run exited $_ks while the command ran, not 75"
	fi
	# the command ends; the lock is then reclaimable
	exec 7<> "$_kd/hold"
	echo go >&7
	exec 7>&-
	if [ -z "$lk_why" ] && ! proc_await command-ended; then lk_why="the command did not end"; fi
	if [ -z "$lk_why" ] && [ "$2" = sv ]; then
		if ! proc_await 'lock-shell-exit *'; then
			lk_why="the lock shell did not exit once the command's group was empty"
		elif [ "$PROC_LINE" != 'lock-shell-exit 125' ]; then
			lk_why="the lock shell exited ${PROC_LINE#lock-shell-exit }, not 125, after its supervisor's KILL"
		fi
	fi
	if [ -z "$lk_why" ]; then
		_ks=0
		env TMPDIR="$_kd/tmp" BENCH_STATE="$_kd/state" BENCH_LOCK_WAIT=20 BENCH_LOCK_POLL=0.2 sh "$1/scripts/bench/bench.sh" lock run lk3 -- true > "$_kd/lk3" 2>&1 || _ks=$?
		[ "$_ks" -eq 0 ] || lk_why="a lock run after the command ended exited $_ks, not 0 ($(tr '\n' '|' < "$_kd/lk3" | cut -c1-300))"
		_kl=$(env BENCH_STATE="$_kd/state" sh "$1/scripts/bench/bench.sh" lock status 2>&1)
		[ "$_kl" = lock=free ] || lk_why="${lk_why:+$lk_why; }the lock was not free after that run: $_kl"
	fi
	if ! proc_eof; then lk_why=${lk_why:-"something held the FIFO $PROC_BOUND s after the command ended"}; fi
	kill -s KILL "$_kp" 2> /dev/null
	case $_kg in '' | *[!0-9]*) ;; *) kill -s KILL -- "-$_kg" 2> /dev/null ;; esac
	wait "$_kp" 2> /dev/null
	proc_close
	PROC_BOUND=$_kb
}
for _lkm in group sv sv126; do
	sv_lockkill "$here" "$_lkm"
	if [ -n "$lk_why" ]; then
		echo "$me: FAIL: lock kill $_lkm: $lk_why"
		fails="$fails lock-kill-$_lkm"
	elif [ "$_lkm" = group ]; then
		echo "$me: ok   lock kill group: a KILL of the lock shell's whole group keeps the lock while the command's group runs (75), then it is reclaimed"
	elif [ "$_lkm" = sv ]; then
		echo "$me: ok   lock kill sv: a KILL of the supervisor alone keeps the lock while the command's group runs (75); the lock shell says so, then exits 125 and the lock is free"
	else
		echo "$me: ok   lock kill sv126: a KILLed lock shell and its supervisor's 126 keep the lock while the command's group runs (75), then it is reclaimed"
	fi
done
# the mutant: the waiters no longer read the group the supervisor named
# (bench_lock_alive drops bench_lock_group_live), so the lock is taken as
# gone while the command runs
if sv_stage "$W/stage-group-unread" scripts/bench/core/lock.sh '	bench_lock_group_live && return 0' '	:'; then
	sv_lockkill "$W/stage-group-unread" group
	case $lk_why in
	'the lock was taken as gone while the command'*) echo "$me: mutant group-unread: refused by lock kill group ($lk_why)" ;;
	*)
		echo "$me: FAIL: mutant group-unread passed the lock kill group case: ${lk_why:-held}"
		fails="$fails group-unread"
		;;
	esac
elif [ -z "$sv_skip" ]; then
	echo "$me: FAIL: mutant group-unread does not apply"
	fails="$fails group-unread"
fi
# the mutant: bench_bounded's normal path drops the lost rule, so a
# supervisor KILLed alone passes its 137 off as the command's own status,
# and the lock shell frees the lock while the command's group runs
if sv_stage "$W/stage-lost-unread" scripts/bench/core/common.sh '		_bb_w=126 _bb_l=$_bb_st' '		:'; then
	sv_lockkill "$W/stage-lost-unread" sv
	case $lk_why in
	'the lock shell exited 137 at its supervisor'*) echo "$me: mutant lost-unread: refused by lock kill sv ($lk_why)" ;;
	*)
		echo "$me: FAIL: mutant lost-unread passed the lock kill sv case: ${lk_why:-held}"
		fails="$fails lost-unread"
		;;
	esac
elif [ -z "$sv_skip" ]; then
	echo "$me: FAIL: mutant lost-unread does not apply"
	fails="$fails lost-unread"
fi
# An id with a leading zero is no process group (review round 2, security
# N1, correctness N1): kill -0 -- -00 is the caller's own group and
# kill -0 -- -01 is kill(-1, 0), every process. Only a forged lock
# directory holds one, since the supervisor writes %d, but a lock that read
# it would be held for ever. sv_zero <root> <id>: an events file naming <id>
# as the command's group, a group record under <id>, and a holder whose
# child= is <id>, in a lock directory of its own; prints "<id>: <the three
# verdicts>; groups=<the kill calls that named a group> signals=<the kill
# calls that sent a signal, not 0>". kill is a function there that logs its
# arguments, then runs the shell's own.
sv_zero() {
	_zd=$W/zero-$(printf '%s' "$2" | tr -c '0-9A-Za-z' _)-$(basename "$1")
	rm -rf "${_zd:?}"
	mkdir -p "${_zd:?}/lock" || return 1
	printf 'spawned pid=%s pgid=%s\n' "$2" "$2" > "${_zd:?}/lock/bench-sv.1.zero"
	printf 'pid=%s\nstart=-\nwritten=-\ntoken=t\ngroup=%s\n' "$2" "$2" > "${_zd:?}/lock/untold.$2"
	sh -c '. "$1/scripts/bench/core/common.sh"; . "$1/scripts/bench/core/lock.sh"
K=$2/kills
kill() { printf "%s\n" "$*" >> "$K"; command kill "$@"; }
BENCH_LOCK_DIR=$2/lock
g=no u=no a=no
if bench_lock_group_live; then g=yes; fi
if bench_lock_untold_live; then u=yes; fi
if bench_lock_alive "child=$3"; then a=yes; fi
: >> "$2/kills"
printf "%s: group_live=%s untold_live=%s alive=%s; %s\n" "$3" "$g" "$u" "$a" "$(awk "/-- -/ { g++ } \$1 != \"-0\" { s++ } END { printf \"groups=%d signals=%d\", g, s }" "$2/kills")"' sh "$1" "$_zd" "$2" 2>&1
}
_zb=
for _zv in 00 01 007 -1 0 1 x; do
	_zo=$(sv_zero "$here" "$_zv")
	case $_zo in
	"$_zv: group_live=no untold_live=no alive=no; groups=0 signals=0") ;;
	*) _zb="${_zb:+$_zb | }$_zo" ;;
	esac
done
if [ -n "$_zb" ]; then
	echo "$me: FAIL: lock zero ids: $_zb"
	fails="$fails lock-zero-ids"
else
	echo "$me: ok   lock zero ids: 00, 01, 007, -1, 0, 1 and x name no group: not alive, no kill names a group or sends a signal"
fi
# A command's own 124, 125 and 126 are its own (correctness B1, round 1):
# the supervisor passes the command's status through, so bench_bounded
# tells its own 124 (the wall time), 125 (cannot run) and 126 (cannot empty
# the group) from the command's by its events, not by the status.
# sv_own <root> <status>: "status <s> how <how>|<what it said>"
sv_own() {
	_so_d=$W/own-$2-$(basename "$1")
	rm -rf "$_so_d"
	mkdir -p "$_so_d" || return 1
	env TMPDIR="$_so_d" sh -c '. "$1/scripts/bench/core/common.sh"; st=0; bench_bounded 20 sh -c "exit $2" 2> "$3/err" || st=$?; echo "status $st how $BENCH_BOUNDED_HOW"' sh "$1" "$2" "$_so_d" 2>&1
	tr '\n' '|' < "$_so_d/err"
}
for _on in 124 125 126; do
	_oo=$(sv_own "$here" "$_on")
	case $_oo in
	"status $_on how exit"*)
		if printf '%s\n' "$_oo" | grep -F -e 'outlived' -e 'could not be stopped' -e 'spawned pid=' > /dev/null; then
			echo "$me: FAIL: own $_on: the command's own $_on was said to be the supervisor's: $_oo"
			fails="$fails own-$_on"
		else
			echo "$me: ok   own $_on: a command's own $_on is its status, HOW=exit"
		fi
		;;
	*)
		echo "$me: FAIL: own $_on: wanted \"status $_on how exit\"; got $(printf '%s\n' "$_oo" | tr '\n' ' ')"
		fails="$fails own-$_on"
		;;
	esac
done
# the mutant: the status alone decides again (every 124, 125 and 126 the
# supervisor's), so each of the three is taken for the supervisor's own
if sv_stage "$W/stage-own" scripts/bench/core/common.sh '	124) bench_bounded_said deadline ;;
	125) ! bench_bounded_said spawned ;;
	126) ! bench_bounded_said reaped ;;' '	124 | 125 | 126) return 0 ;;'; then
	_omiss=
	for _on in 124 125 126; do
		case $(sv_own "$W/stage-own" "$_on") in "status $_on how exit"*) _omiss="$_omiss $_on" ;; esac
	done
	if [ -z "$_omiss" ]; then
		echo "$me: mutant status-only: refused (124, 125 and 126 each taken for the supervisor's)"
	else
		echo "$me: FAIL: mutant status-only (the status alone decides) passed the own case for:$_omiss"
		fails="$fails status-only"
	fi
elif [ -z "$sv_skip" ]; then
	echo "$me: FAIL: mutant status-only does not apply"
	fails="$fails status-only"
fi
# With BENCH_BOUNDED_TAP the events reach the events file too (round 1,
# N2), so a wall time is still told by its "deadline" event, and the tap
# has them as well; no scratch file is left in TMPDIR
_td=$W/tap
mkdir -p "$_td/tmp" || exit 1
_to=$(env TMPDIR="$_td/tmp" BENCH_BOUNDED_TAP="$_td/tap" BENCH_STOP_GRACE=1 sh -c '. "$1/scripts/bench/core/common.sh"; st=0; bench_bounded 1 sleep 30 2> /dev/null || st=$?; echo "status $st how $BENCH_BOUNDED_HOW"' sh "$here" 2>&1)
if [ "$_to" = "status 124 how wall" ] && grep -qx deadline "$_td/tap" && [ -z "$(ls -A "$_td/tmp")" ]; then
	echo "$me: ok   tap: the events reach the file and the tap"
else
	echo "$me: FAIL: tap: wanted \"status 124 how wall\", a deadline line in the tap and an empty TMPDIR; got \"$_to\", tap [$(tr '\n' '|' < "$_td/tap" 2> /dev/null)], TMPDIR [$(ls -A "$_td/tmp" | tr '\n' ' ')]"
	fails="$fails tap"
fi
# bench_stop_group, a two-line shim since TASK221 slice 3 (as today, its
# verdicts unchanged): a pid that is not the bounded command's gets no
# signal and the call returns 0; the bounded pid in the window before the
# supervisor starts (BENCH_BOUNDED_PID "starting", the events file made)
# removes that one file, by its name, and signals nothing: a sibling
# subshell's file, with the same $$ in its name, is left (round 1, N3)
mkdir -p "$_td/sib" || exit 1
_tp=$(env TMPDIR="$_td/sib" sh -c '. "$1/scripts/bench/core/common.sh"; bench_sv; : > "$TMPDIR/bench-sv.$$.sibling"; sleep 30 & o=$!; st=0; bench_stop_group "$o" || st=$?; kill -0 "$o" && echo "other $st"; kill "$o"; wait "$o"; BENCH_BOUNDED_PID=starting; bench_bounded_ev; bench_stop_group starting; echo "pid [$BENCH_BOUNDED_PID]"; ls -A "$TMPDIR"' sh "$here" 2> /dev/null | tr '\n' '|')
case $_tp in
'other 0|pid []|bench-sv.'*'.sibling|') echo "$me: ok   stop shim: another pid gets nothing, and the window's stop removes only its own events file" ;;
*)
	echo "$me: FAIL: stop shim: wanted [other 0|pid []|bench-sv.<pid>.sibling|], got [$_tp]"
	fails="$fails stop-shim"
	;;
esac

# a trap that runs in a bare nap prints its lines (FIX192, round 2): with fd
# 8 closed, a TERM in bench_nap runs the caller's trap and its EXIT trap,
# and both lines reach standard error. The mutant puts the nap's /dev/null
# on a group around its wait (TASK221 slice 3: the nap waits for its sleep
# itself), which then covers the trap that runs in it (a /dev/null on the
# wait alone does not: bash runs the trap after the builtin's redirection)
nap_trap() {
	_nt_d=$W/nap-$(basename "$1")
	rm -rf "$_nt_d"
	mkdir -p "$_nt_d" || return 1
	cat > "$_nt_d/nap.sh" << 'EOF'
. "$1/scripts/bench/core/common.sh"
exec 8>&-
on_signal() { bench_deferred 143 || :; echo "on_signal: stopping" >&2; exit 143; }
trap on_signal TERM
trap 'echo "cleanup ran" >&2' EXIT
: > "$2/started"
bench_nap 5
echo "nap returned" >&2
EOF
	/bin/bash "$_nt_d/nap.sh" "$1" "$_nt_d" 2> "$_nt_d/err" &
	_nt_p=$!
	_nt_n=0
	while [ ! -e "$_nt_d/started" ] && [ "$_nt_n" -lt 100 ]; do
		sleep 0.1
		_nt_n=$((_nt_n + 1))
	done
	sleep 0.5
	kill -s TERM "$_nt_p"
	_nt_rc=0
	wait "$_nt_p" || _nt_rc=$?
	printf 'nap trap: exit %s; stderr [%s]\n' "$_nt_rc" "$(tr '\n' '|' < "$_nt_d/err")"
}
nout=$(nap_trap "$here")
echo "$me: $nout"
[ "$nout" = "nap trap: exit 143; stderr [on_signal: stopping|cleanup ran|]" ] ||
	{ echo "$me: FAIL: nap trap: a trap in a bare nap must print its lines and its EXIT trap's to standard error"; fails="$fails nap-trap"; }
if sv_stage "$W/stage-nap" scripts/bench/core/common.sh '	wait "$!" || _bn_st=$?' '	{ wait "$!"; } 2> /dev/null || _bn_st=$?'; then
	mout=$(nap_trap "$W/stage-nap")
	case $mout in
	"nap trap: exit 143; stderr []") echo "$me: mutant nap-quiet-wait: refused ($mout)" ;;
	*)
		echo "$me: FAIL: mutant nap-quiet-wait (the nap's /dev/null on a group around its wait) passed the nap trap case: $mout"
		fails="$fails nap-quiet-wait"
		;;
	esac
elif [ -z "$sv_skip" ]; then
	echo "$me: FAIL: mutant nap-quiet-wait does not apply"
	fails="$fails nap-quiet-wait"
fi

# 4. the Python helper's probe (scripts/lib/bounded.py): TERM first to the
# group on a timeout and on the caller's own TERM or INT, KILL after the
# grace to what ignores TERM, nothing to a pid that is not the child's
# (unreaped with another start time, or reaped and held by another process),
# a signal in the spawn window held, a timeout's output kept and a ps that
# hangs bounded; then its mutants, each failing its own case (the three
# marked only fail no other; the last three run their own case alone, each
# hanging up to the probe's 60 s bound without the fix)
yout=$(pyprobe "$here")
printf '%s\n' "$yout" | sed "s/^/$me: pyprobe: /"
yj=$(pyjudge "$yout")
if [ -n "$yj" ]; then
	printf '%s\n' "$yj" | sed "s/^/$me: FAIL: pyprobe: /"
	fails="$fails pyprobe"
fi
# the timeout case with the grandchild reaped 2 s after its exit (FIX277):
# read once reaped; and its settle-py mutant, read at once as before the
# fix, must see the unreaped grandchild left
_l=$(pyprobe_one "$here" timeout-slow)
echo "$me: pyprobe: $_l"
printf '%s\n' "$_l" | grep -E '^py timeout-slow: how timeout, stop took [0-4] s, child got: TERM , grandchild got: TERM , left: none$' > /dev/null || {
	echo "$me: FAIL: pyprobe timeout-slow: a grandchild reaped late must read as gone once reaped; the probe said: ${_l:-no line}"
	fails="$fails pyprobe-timeout-slow"
}
if [ -n "$mskip" ]; then
	nskip=$((nskip + 1))
else
	PY_TICKS=0
	_l=$(pyprobe_one "$here" timeout-slow)
	PY_TICKS=300
	case $_l in
	"py timeout-slow: how timeout, stop took "[0-4]" s, child got: TERM , grandchild got: TERM , left: grandchild") echo "$me: mutant settle-py: refused (${_l#py timeout-slow: })" ;;
	*)
		echo "$me: FAIL: mutant settle-py: the slow timeout case read at once did not see the unreaped grandchild: ${_l:-no line}"
		fails="$fails mutant-settle-py"
		;;
	esac
fi
pymutant group-dropped py-timeout '        os.killpg(c.pid, sig)' '        os.kill(c.pid, sig)'
pymutant never-kills py-ignore '            signal_group(c, signal.SIGKILL)  # bounded-run' '            pass  # bounded-run'
pymutant identity-unchecked py-recycled '    return c.start is None or s == c.start' '    return True'
pymutant caller-term-unhandled py-caller-TERM '                old[s] = signal.signal(s, _raise_exit)' '                pass'
pymutant reaped-ps-trusted py-reaped '        return s == ""  # reaped' '        return s in ("", None)  # reaped' only
pymutant spawn-unheld py-spawnwin '    held = signal.pthread_sigmask(signal.SIG_BLOCK, STOP_SIGNALS)
    c = None' '    held = signal.pthread_sigmask(signal.SIG_BLOCK, ())
    c = None' only
pymutant nostart-refused py-nostart '    return c.start is None or s == c.start' '    return s == c.start' only
pymutant partial-unread py-partial '                    c.output = c.popen.communicate(timeout=AFTER_KILL)' '                    pass' partial
pymutant ps-unbounded py-pshang 'out = p.communicate(timeout=PS_WAIT)[0]' 'out = p.communicate()[0]' pshang
pymutant run-unbounded py-timeout '            out = c.popen.communicate(timeout=timeout)' '            out = c.popen.communicate()' timeout

if [ -n "$fails" ]; then
	echo "$me: failed:$fails"
	exit 1
fi
if [ -n "$mskip" ]; then
	echo "$me: ok (guard, probe, the supervisor cases, pyprobe; $nskip mutants made and not run: CHECK_BOUNDED_RUN_MUTANTS=0, no file they edit changed)"
	exit 0
fi
echo "$me: ok (guard, $nmut mutants refused, probe and its 2 settle mutants, the supervisor cases and their 14 mutants, pyprobe and its 11 mutants)"
