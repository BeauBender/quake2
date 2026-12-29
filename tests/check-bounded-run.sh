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
#   pyprobe the same for the Python helper, scripts/lib/bounded.py (a wrapper
#           of the supervisor, TASK225), with one table of the supervisor's
#           ends for it and for the shell's functions (FIX440), and the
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
# BOUNDED_RUN_PROOF=1 lets the injected-delay knobs of FIX321's proofs
# through (docs/runbook/FIX321.md); without it they are unset at the start.
#
# Usage: tests/check-bounded-run.sh            the three parts, on this tree
#        tests/check-bounded-run.sh guard <root>   the guard alone on <root>
#        tests/check-bounded-run.sh probe <root>   the probe alone on <root>,
#                                                  printed, not judged
#        tests/check-bounded-run.sh pyprobe <root> the Python helper probe
#                                                  alone, printed, not judged
#        tests/check-bounded-run.sh --mutant-inputs   (TASK271: runs nothing;
#        prints, one repo-relative path a line, sorted, every file the mutants
#        edit or read. The files the guard's scan reads beside the one a guard
#        mutant edits are not listed: only a finding in that one counts.
#        tests/check-ci-map.sh compares the list with tests/ci-map.txt. In a
#        whole run a guard mutant of a file not listed fails, and what comes
#        after the guard, the probe of the callers excepted, runs on a copy of
#        the listed files alone, where a file not listed is missing)
# POSIX sh (dash, bash 3.2). Needs python3 (SIGINT reset), perl-free.
set -u
export SUPERVISE_LEDGER=/dev/null # what this check starts is no use of the supervisor (TASK232)
LC_ALL=C
export LC_ALL
me=check-bounded-run
here=$(cd "$(dirname "$0")/.." && pwd -P) || exit 1
# mutant_inputs: the list. First what the supervisor cases and the Python
# helper's run on, then the callers, which the guard's mutants edit
mutant_inputs() (
	cd "$here" && printf '%s\n' tests/check-bounded-run.sh tests/lib/proc.sh tests/lib/cases.sh \
		scripts/bench/bench.sh scripts/bench/core/* scripts/lib/supervise* scripts/lib/grant.* \
		scripts/lib/bounded.py scripts/lib/outpath.py scripts/metalfx-report/mfx.py \
		scripts/upscale-report/report.py scripts/pins/rtvar.py scripts/pins/evidence.py \
		scripts/bench/adapters/quake2.sh scripts/gate-checks.sh scripts/ios-device.sh scripts/ios-sim.sh \
		scripts/pins.sh scripts/pins/scenario-cases.txt scripts/test.sh | sort -u
)
if [ "${1:-}" = --mutant-inputs ]; then
	[ "$#" -eq 1 ] || { echo "$me: --mutant-inputs takes no other argument" >&2; exit 2; }
	mutant_inputs
	exit
fi
mskip=
if [ "${CHECK_BOUNDED_RUN_MUTANTS:-}" = 0 ]; then mskip=1; fi
nskip=0
# The proof knobs (FIX321): FAKE_DELAY, LR_DELAY, UNTIL_DELAY and SV_DELAY
# each slow one stand-in, for the injected-delay proofs of
# docs/runbook/FIX321.md. They are honoured only with BOUNDED_RUN_PROOF=1;
# otherwise each is unset here, so a stray value from the environment
# reaches no case. PARTIAL_DELAY, the py partial case's knob, is gone with
# that case's hold (TASK225): it is always unset.
unset PARTIAL_DELAY
if [ "${BOUNDED_RUN_PROOF:-}" != 1 ]; then
	_pk=
	[ -z "${FAKE_DELAY:-}" ] || _pk="$_pk FAKE_DELAY"
	[ -z "${LR_DELAY:-}" ] || _pk="$_pk LR_DELAY"
	[ -z "${UNTIL_DELAY:-}" ] || _pk="$_pk UNTIL_DELAY"
	[ -z "${SV_DELAY:-}" ] || _pk="$_pk SV_DELAY"
	[ -z "$_pk" ] || echo "$me: note:$_pk cleared: the proof knobs are honoured only with BOUNDED_RUN_PROOF=1"
	unset FAKE_DELAY LR_DELAY UNTIL_DELAY SV_DELAY
fi

# The marked lines ("# bounded-run: allowed: <reason>" at the end of the
# line): one per entry, the file and the exact reason text after the
# marker, which is unique within its file. A file not listed holds none.
# A marker whose reason is not listed, a listed reason no line carries, a
# reason on two lines, and a marker on a line no rule refuses each fail.
# There is no whole-file entry.
# The list is the body of a quoted here-document (FIX299), so no character
# in an entry can end it or run: only a line that is exactly MARKED_END
# ends it. The here-document sits in a function body, not inside $( ),
# which a shell as old as macOS's bash 3.2 (sh here) parses safely; the
# function's output is read into MARKED.
# A line that is exactly MARKED_END ends the here-document, and the lines
# after it would run as commands on every call. This read of this file's own
# text, before the function is defined or called, refuses a second one.
_ends=$(awk '$0 == "MARKED_END" { n++ } END { print n + 0 }' "$0")
if [ "$_ends" != 1 ]; then
	echo "$me: FAIL: the MARKED list needs exactly one line MARKED_END, found $_ends" >&2
	exit 1
fi
marked_list() {
	cat <<'MARKED_END'
scripts/bench/core/common.sh the primitive: bench_pid_alive
scripts/bench/core/lock.sh the lock: a recorded group still has a member; it signals none
scripts/bench/core/lock.sh the lock: a group that an earlier hold recorded still has a member; it signals none
scripts/bench/core/lock.sh lock status: the group of a record that could not be read still has a member; it signals none
scripts/bench/core/lock.sh the lock bridge: the holder group of an older tree still has a member; it signals none
scripts/bench/core/lock.sh the lock bridge: a record of an older tree names a process of another user; it signals none
scripts/lib/supervise.sh sv_wait: its own supervisor is there
scripts/test.sh the gate parent watch: it polls the caller, and sends TERM only
scripts/check-mac-download.sh one file for a Mac without the repository: waits for the game that it started
scripts/check-mac-download.sh one file for a Mac without the repository: ends the game that it started, five seconds after TERM
scripts/release-mac.sh ends newfs_hfs and the helper of its own hdiutil, which are in groups of their own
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
MARKED_END
}
MARKED=$(marked_list)

W=
# what an open sv_lockkill case owns (TASK371): its command's group until
# "command-ended" is read, and its lock run (the wrapper while that has not
# said the lock run's pid) until its exit line is read. All empty between
# cases.
_kg= _kr= _kx= _kp=
lk_end() {
	case $_kg in '' | *[!0-9]*) ;; *) kill -s KILL -- "-$_kg" 2> /dev/null ;; esac
	if [ -z "$_kx" ]; then
		case ${_kr:-$_kp} in '' | *[!0-9]*) ;; *) kill -s KILL "${_kr:-$_kp}" 2> /dev/null ;; esac
	fi
	_kg= _kr= _kp=
}
cleanup() { lk_end; if [ -n "$W" ]; then chmod -R u+rwx "$W" 2> /dev/null; rm -rf "$W"; fi; }
_ok=0
trap '_rc=$?; cleanup; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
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
	[ -e "$in/$_m_f" ] || { echo "$me: FAIL: mutant $_m_n edits $_m_f, which --mutant-inputs does not name"; fails="$fails $_m_n"; return; }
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

# probe_one <root> <caller> <case>: one line: the caller's exit, the child's
# and the grandchild's state once it has exited
probe_one() {
	_p_d=$W/p-$2-$3-$(basename "$1")
	rm -rf "$_p_d"
	mkdir -p "$_p_d/bin" "$_p_d/gd/baseq2" "$_p_d/store" "$_p_d/tmp" || return 1
	: > "$_p_d/flag"
	mk_standin "$_p_d/bin/standin"
	_p_lim=600
	[ "$3" = wall ] && _p_lim=2
	case $2 in
	pins)
		set -- "$1" "$2" "$3" env BENCH_LOCK=0 PINS_BIN="$_p_d/bin/standin" PINS_BASEDIR="$_p_d/gd" PINS_STORE="$_p_d/store" \
			PINS_TIMEOUT="$_p_lim" /bin/bash "$1/scripts/pins.sh" record mylib world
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
		echo "$_p_who $_p_case: the stand-in did not start ($(tail -n 1 "$_p_d/log"))"
		rm -f "$_p_d/flag"
		wait "$_p_c" 2> /dev/null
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
	# after a KILL of the caller, the supervisor's parent watch stops the
	# stand-ins (TASK221 slice 3): up to 10 s for that, while the flag that
	# would end them by themselves is still there
	_p_n=0
	while [ "$_p_case" = kill ] && { [ "$(verdict "$_p_d/child.pid")" = runs ] || [ "$(verdict "$_p_d/gc.pid")" = runs ]; } && [ "$_p_n" -lt 100 ]; do
		sleep 0.1
		_p_n=$((_p_n + 1))
	done
	printf '%s %s: caller exit %s%s%s; child %s; grandchild %s\n' "$_p_who" "$_p_case" "$_p_rc" "$_p_h" "$_p_w" \
		"$(verdict "$_p_d/child.pid")" "$(verdict "$_p_d/gc.pid")"
	# the stand-ins end by themselves once the flag is gone
	rm -f "$_p_d/flag"
	_p_n=0
	while { [ "$(verdict "$_p_d/child.pid")" = runs ] || [ "$(verdict "$_p_d/gc.pid")" = runs ]; } && [ "$_p_n" -lt 100 ]; do
		sleep 0.1
		_p_n=$((_p_n + 1))
	done
	_p_root=
}

# probe_late <root>: ios-sim's second signal. A fake xcrun lists, creates a
# device and hangs in "simctl bootstatus" (the stand-in); TERM ends the
# script, and its cleanup's late bounded "simctl shutdown" hangs too (the
# stand-in again, its pid files tagged late-). A second TERM then comes in
# that late call. One line: the caller's exit, the late child's and
# grandchild's state once it has exited, and whether its scratch directory
# is left
probe_late() {
	_p_d=$W/p-ios-sim-late-$(basename "$1")
	rm -rf "$_p_d"
	mkdir -p "$_p_d/bin" "$_p_d/tmp" || return 1
	: > "$_p_d/flag"
	mk_standin "$_p_d/bin/standin"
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
shutdown) PROBE_TAG=late- exec "$d/bin/standin" ;;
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
		echo "ios-sim late: the late call did not start ($(tail -n 1 "$_p_d/log"))"
		rm -f "$_p_d/flag"
		kill -s TERM "$_p_c" 2> /dev/null
		wait "$_p_c" 2> /dev/null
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
	printf 'ios-sim late: caller exit %s%s; child %s; grandchild %s; scratch %s\n' "$_p_rc" "$_p_h" \
		"$(verdict "$_p_d/late-child.pid")" "$(verdict "$_p_d/late-gc.pid")" "$_p_t"
	rm -f "$_p_d/flag"
	_p_n=0
	while { [ "$(verdict "$_p_d/late-child.pid")" = runs ] || [ "$(verdict "$_p_d/late-gc.pid")" = runs ]; } && [ "$_p_n" -lt 100 ]; do
		sleep 0.1
		_p_n=$((_p_n + 1))
	done
}

probe() {
	for _pc in pins ios-sim ios-device; do
		for _pk in term int kill wall; do
			probe_one "$1" "$_pc" "$_pk"
		done
	done
	probe_late "$1"
}

# ---- the Python helper's disposition probe (FIX186, slice 2) -------------

# mk_pystandin <file>: the stand-in of the Python probe: stand-in <dir>
# <ignore> records its pid once its grandchild has recorded its own; each
# writes every TERM it gets to its own record file (child.rec, gc.rec), and
# both live while <dir>/flag exists. With <ignore> 1 a TERM is recorded and
# ignored, so only a KILL ends them before the flag goes. Neither holds the
# probe's output open (a stand-in left running would hold its reader).
mk_pystandin() {
	cat > "$1" << 'EOF'
#!/bin/sh
exec > /dev/null 2>&1
d=$1 ig=$2
if [ "$ig" = 1 ]; then trap 'echo TERM >> "$d/child.rec"' TERM; else trap 'echo TERM >> "$d/child.rec"; exit 143' TERM; fi
sh -c 'd=$1 ig=$2
if [ "$ig" = 1 ]; then trap "echo TERM >> \"\$d/gc.rec\"" TERM; else trap "echo TERM >> \"\$d/gc.rec\"; exit 143" TERM; fi
echo $$ > "$d/gc.pid"
while [ -e "$d/flag" ]; do sleep 0.1; done' gc "$d" "$ig" &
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
# stand-in acting on TERM or ignoring it), partial (a timeout's Result holds
# what was written; the command blocks in the open of a FIFO no one writes
# until the deadline stops it), kinds (a normal exit and a signal told
# apart), exit124 and exit126 (a command's own 124 and 126, the supervisor's
# timeout and untold statuses, are the command's exit), int (a command that
# INT ends, the supervisor's status for a forwarded INT, is the signal 2),
# missing (a program that is not there raises FileNotFoundError, as Popen
# does), escaped (a process that left the group by setsid holds the output
# open until the probe closes its pipe after the run: the run ends AFTER_KILL
# after the supervisor's exit; the holder's own 30 s bound only ends a hang),
# lost (FIX440: the real supervisor is KILLed after its "spawned" line, so
# the command goes on alone: the run is untold and names its group, by which
# the probe ends it; the command also ends at the end of its standard input,
# a pipe of this process's, so nothing outlives the probe, however it ends),
# callers (each Python caller, under a stand-in supervisor that dies the same
# way, stops at that start with a message that names the command and the
# group, and so does timed_run when it ended the engine itself and the
# supervisor then says 126; and probe_options skips each of two options, with
# the reason, when the engine is not there), table (the Python side of
# outcome_table),
# caller (bounded.run with a long timeout, for the shell to signal this
# process; its finally block prints "finally ran", so the line tells a
# caller's signal that unwinds through it, as run() makes a TERM or HUP
# whose handler is the default do, from one that ends the process at once).
mk_pyprobe() {
	cat > "$1" << 'EOF'
import os, select, signal, sys, time, types
root, d, case = sys.argv[1:4]
sys.path.insert(0, os.path.join(root, "scripts", "lib"))
import bounded  # noqa: E402
st = os.path.join(d, "standin")


if case in ("timeout", "ignore"):
    t = 3
    t0 = time.monotonic()
    r = bounded.run([st, d, "1" if case == "ignore" else "0"], timeout=t, grace=1 if case == "ignore" else 10)
    print("how %s, stop took %d s" % (r.how, int(time.monotonic() - t0 - t)))
elif case == "partial":
    fifo = os.path.join(d, "fifo")
    os.mkfifo(fifo)
    r = bounded.run(["sh", "-c", 'echo out; echo err >&2; exec cat "$1"', "sh", fifo],
                    timeout=1, grace=2, capture_output=True, text=True)
    print("how %s, stdout %r, stderr %r" % (r.how, r.stdout, r.stderr))
elif case == "kinds":
    a = bounded.run(["sh", "-c", "exit 3"])
    b = bounded.run(["sh", "-c", "kill -USR1 $$"])
    print("exit %s %s, signal %s %s" % (a.returncode, a.how, b.signal, b.how))
elif case in ("exit124", "exit126"):
    r = bounded.run(["sh", "-c", "exit " + case[4:]], timeout=600)
    print("how %s, rc %s" % (r.how, r.returncode))
elif case == "int":
    r = bounded.run(["sh", "-c", "kill -INT $$"], timeout=600)
    print("how %s, signal %s" % (r.how, r.signal))
elif case == "missing":
    try:
        r = bounded.run([os.path.join(d, "no-such-program")], capture_output=True)
        print("how %s, rc %s" % (r.how, r.returncode))
    except OSError as e:
        print("raised %s" % type(e).__name__)
elif case == "escaped":
    ready = os.path.join(d, "ready")
    os.mkfifo(ready)
    hold, release = os.pipe()
    esc = "import os, select, sys; os.setsid(); open(sys.argv[2], 'w').close(); select.select([int(sys.argv[1])], [], [], 30)"
    t0 = time.monotonic()
    r = bounded.run(["sh", "-c", 'python3 -I -c "$1" "$2" "$3" & read x < "$3"; echo done', "sh", esc, str(hold), ready],
                    timeout=600, capture_output=True, text=True, pass_fds=(hold,))
    took = time.monotonic() - t0
    os.close(release)
    print("how %s, stdout %r, took %d s" % (r.how, r.stdout, int(took)))
elif case == "lost":
    hold_r, hold_w = os.pipe()  # the command writes its pid here and holds it open: its end of file is the command's end
    live_r, live_w = os.pipe()  # the command's standard input: it ends with this process, however that ends
    real = bounded.spawn

    def spawn(*a, **k):  # the real supervisor, KILLed once it has named the group; run() then reads what it said
        p = real(*a, **k)
        said = os.read(p.exit_fd, 4096)
        while said and not (b"spawned" in said and said.endswith(b"\n")):
            said += os.read(p.exit_fd, 4096)
        p.send_signal(signal.SIGKILL)
        while os.read(p.exit_fd, 4096):
            pass
        os.close(p.exit_fd)
        p.exit_fd, w = os.pipe()
        os.write(w, said)
        os.close(w)
        return p

    def told():  # the command's next word, b"" once it has ended
        return os.read(hold_r, 64) if select.select([hold_r], [], [], 30)[0] else b"no word in 30 s"
    bounded.spawn = spawn
    try:
        why = ""
        try:
            r = bounded.run(["sh", "-c", 'echo $$ >&"$1"; exec cat > /dev/null', "held-command", str(hold_w)],
                            timeout=600, stdin=live_r, pass_fds=(hold_w,))
        except SystemExit as e:
            r, why = e.result, str(e)
        os.close(hold_w)
        own, group = int(told()), getattr(r, "pgid", None)
        named = "held-command" in why and str(own) in why
        ended = "not ended by it"
        if group == own:
            os.killpg(group, signal.SIGTERM)
            ended = "ended by it" if told() == b"" else "still running"
        print("how %s, rc %s, %s, %s, %s" % (r.how, r.returncode, "its group" if group == own else "no group",
                                             "named" if named else "not named", ended))
    finally:
        os.close(live_w)
    if told():
        print("still running at the end of its standard input")
elif case == "callers":
    import importlib.util
    import outpath

    def load(tool):  # the tool under test by its file, as tests/check-scenario-parsers.sh loads it
        spec = importlib.util.spec_from_file_location(os.path.basename(tool)[:-3], os.path.join(root, "scripts", tool))
        mod = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(mod)
        return mod
    mfx, report, rtvar = load("metalfx-report/mfx.py"), load("upscale-report/report.py"), load("pins/rtvar.py")
    fake, starts = os.path.join(d, "fakesv"), os.path.join(d, "starts")
    # every start is noted; then a supervisor that names a group (one never signalled here) and is KILLed
    with open(fake, "w") as f:
        f.write('#!/bin/sh\necho start >> "%s"\nwhile [ "$1" != -- ]; do [ "$1" != --events ] || fd=$2; shift; done\n'
                'echo "spawned pid=4242 pgid=4242" >&"$fd"\nkill -s KILL $$\n' % starts)
    os.chmod(fake, 0o755)
    # the same start, whose engine prints a timed run's result; run_engine's own TERM is then answered
    # as a supervisor does that could not empty the group (126). With no TERM in 30 s it is an exit of 0
    left = os.path.join(d, "leftsv")
    with open(fake) as f, open(left, "w") as g:
        g.write(f.read().replace("kill -s KILL $$\n", 'trap \'echo "group-left count=1" >&"$fd"; exit 126\' TERM\n'
                                 'echo "execing mfx-run.cfg."\necho "5 frames, 1.0 seconds: 5.0 fps"\nn=0\n'
                                 'while [ $n -lt 300 ]; do sleep 0.1; n=$((n + 1)); done\necho "reaped status=0" >&"$fd"\n'))
    os.chmod(left, 0o755)
    mfx.engine_args = lambda *a, **k: ["engine-args"]
    rtvar.pins_env = lambda *a: dict(os.environ)
    ctx = types.SimpleNamespace(bin="the-engine", cfg=None, demo="demo1.dm2", timeout=60)
    two = [{"id": "a", "set": {}}, {"id": "b", "set": {}}]
    said = []
    for name, word, call in (
            ("sh_group", "the-pins", lambda: outpath.sh_group(["the-pins"], timeout=60)),
            ("record", "pins.sh", lambda: rtvar.record(types.SimpleNamespace(out=d, replace=False), None, "world")),
            ("sysinfo", "sysctl", report.sysinfo),
            ("engine_run", "quake2", lambda: report.engine_run(d, "up", [], d, "mylib", 60)),
            ("parse_scenario", "scenario-args", lambda: mfx.parse_scenario("world.cfg")),
            ("run_engine", "the-engine", lambda: mfx.run_engine(ctx, [], os.path.join(d, "eng.log"))),
            ("probe_options", "the-engine", lambda: mfx.probe_options(ctx, two, [("a", "w"), ("b", "w")], d)),
            ("timed_run", "the-engine", lambda: [mfx.timed_run(ctx, [], [], os.path.join(d, "eng.log"), False) for _ in two])):
        open(starts, "w").close()
        bounded._SV[:] = [left if name == "timed_run" else fake]
        try:
            call()
            how = "went on"
        except SystemExit as e:
            how = "stopped" if word in str(e) and "4242" in str(e) else "stopped with no name: %s" % e
        except Exception as e:
            how = "raised %s" % type(e).__name__
        with open(starts) as f:
            said.append("%s %s at start %d" % (name, how, len(f.readlines())))
    # an engine that is not there, under the real supervisor, is the failure of each option by itself
    del bounded._SV[:]
    ctx.bin = os.path.join(d, "no-such-engine")
    try:
        skipped = mfx.probe_options(ctx, two, [("a", "w"), ("b", "w")], d)[1]
        said.append("no engine: skipped " + " and ".join(
            o if "the engine did not start" in why else "%s for %r" % (o, why) for o, _, why in skipped))
    except Exception as e:
        said.append("no engine: raised %s" % type(e).__name__)
    print("; ".join(said))
elif case == "table":  # the rows of outcome_rows, one answer each, from the fake supervisor argv[4]
    bounded._SV[:] = [sys.argv[4]]
    for row in open(os.path.join(d, "rows")):
        name, status, events = row.split("|")[:3]
        signal.signal(signal.SIGCHLD, signal.SIG_IGN if "SIGCHLD ignored" in name else signal.SIG_DFL)
        try:
            r = bounded.run([status, events], timeout=60)
            a = "timeout" if r.how == "timeout" else "exit %d" % (128 + r.signal if r.how == "signal" else r.returncode)
            if r.how == "untold":
                a = "untold, returned"
        except SystemExit as e:
            a = "untold %s" % (e.result.pgid or "-")
        except OSError as e:
            a = "OSError"
        print("%s|%s" % (name, a), flush=True)
elif case == "caller":
    try:
        bounded.run([st, d, "0"], timeout=600)
    finally:
        print("finally ran", flush=True)
EOF
}

# outcome_rows: the one table of FIX440, for the shell's functions and for
# bounded.py: <name>|<the supervisor's status, or the signal that ends
# it>|<its events, ";" between them>|<the answer>[|<Python's, where it
# differs on purpose>]. The answers: "exit N" is the command's own end (the
# shell gives a signal n as 128+n, bounded.py as Result.signal, printed here as
# 128+n too), "timeout" is the deadline (BENCH_BOUNDED_HOW wall), "untold G"
# is a command that may still run, G its group, "-" for none named (the
# shell's hand record). The rows that differ are one answer: a command
# that did not start is the status 127 to a shell, Popen's OSError to Python.
# For a row "SIGCHLD ignored" the Python side ignores that signal, so Popen
# loses the status and gives 0. The shell side cannot be in that state (sh,
# bash and dash keep a child's status with it ignored, by a trap or from their
# start), so it runs the row as any other.
outcome_rows() {
	cat << 'EOF'
plain exit|3|spawned pid=4242 pgid=4242;exited status=3;group-empty;reaped status=3|exit 3
own 124|124|spawned pid=4242 pgid=4242;exited status=124;group-empty;reaped status=124|exit 124
own 125|125|spawned pid=4242 pgid=4242;exited status=125;group-empty;reaped status=125|exit 125
own 126|126|spawned pid=4242 pgid=4242;exited status=126;group-empty;reaped status=126|exit 126
own 127|127|spawned pid=4242 pgid=4242;exited status=127;group-empty;reaped status=127|exit 127
a signal|139|spawned pid=4242 pgid=4242;exited status=139;group-empty;reaped status=139|exit 139
the deadline|124|spawned pid=4242 pgid=4242;deadline;term-sent name=TERM;exited status=143;group-empty;reaped status=143|timeout
the deadline, the command exits 0|124|spawned pid=4242 pgid=4242;deadline;term-sent name=TERM;exited status=0;group-empty;reaped status=0|timeout
not started|125|ignored name=HUP|exit 127|OSError
not started, no events|125||exit 127|OSError
its 126|126|spawned pid=4242 pgid=4242;signal name=TERM;term-sent name=TERM;grace-end;kill-sent;group-left count=1|untold 4242
its 126 at the deadline|126|spawned pid=4242 pgid=4242;deadline;term-sent name=TERM;grace-end;kill-sent;group-left count=1|untold 4242
its 126, no events|126||untold -
its 126, not reaped|126|spawned pid=4242 pgid=4242;exited status=0;group-empty|untold 4242
its 126, a group of 1|126|spawned pid=1 pgid=1|untold -
KILLed before the spawn|KILL||exit 137
KILLed after the spawn|KILL|spawned pid=4242 pgid=4242|untold 4242
KILLed at the deadline|KILL|spawned pid=4242 pgid=4242;deadline;term-sent name=TERM|untold 4242
KILLed after the exit, before the reap|KILL|spawned pid=4242 pgid=4242;exited status=0|untold 4242
KILLed after the reap|KILL|spawned pid=4242 pgid=4242;exited status=0;group-empty;reaped status=0|exit 137
ended by TERM before it blocks it|TERM||exit 143
ended by TERM after the spawn|TERM|spawned pid=4242 pgid=4242|untold 4242
TERMed, it stops the command|143|spawned pid=4242 pgid=4242;signal name=TERM;term-sent name=TERM;exited status=143;group-empty;reaped status=143|exit 143
QUITed, it stops the command|131|spawned pid=4242 pgid=4242;signal name=QUIT;term-sent name=QUIT;exited status=131;group-empty;reaped status=131|exit 131
TERMed, the command exits 0|143|spawned pid=4242 pgid=4242;signal name=TERM;term-sent name=TERM;exited status=0;group-empty;reaped status=0|exit 143
no reap, status 0|0|spawned pid=4242 pgid=4242|untold 4242
no reap, status 124|124|spawned pid=4242 pgid=4242|untold 4242
no reap, status 125|125|spawned pid=4242 pgid=4242|untold 4242
no supervisor|127||untold -
an exit of 3, SIGCHLD ignored|3|spawned pid=4242 pgid=4242;exited status=3;group-empty;reaped status=3|exit 3
the deadline, SIGCHLD ignored|124|spawned pid=4242 pgid=4242;deadline;term-sent name=TERM;exited status=143;group-empty;reaped status=143|timeout
not started, SIGCHLD ignored|125||exit 127|OSError
EOF
}

# pywait <pid>: waits for the job at most 60 s; false when it still runs then
pywait() {
	_yw_n=0
	while kill -0 "$1" 2> /dev/null && [ "$_yw_n" -lt 600 ]; do
		sleep 0.1
		_yw_n=$((_yw_n + 1))
	done
	! kill -0 "$1" 2> /dev/null
}

# outcome_side <dir> <side> <command> [<args>]: one side's answers in
# <dir>/<side>; KILLed after 60 s, which its standard error then says
outcome_side() {
	_os_f=$1/$2
	shift 2
	"$@" < /dev/null > "$_os_f" 2> "$_os_f.err" &
	_os_c=$!
	pywait "$_os_c" || { kill -s KILL "$_os_c"; echo "hung (KILLed after 60 s)" >> "$_os_f.err"; }
	wait "$_os_c" 2> /dev/null
}

# outcome_table <root> <dir>: each row through bench_bounded (this tree's,
# frozen by record 0016) and through bounded.run of <root>, under a stand-in
# supervisor that says the row's events and ends with its status: the groups
# are only named, nothing signals them. One line: "table: N rows, both sides
# as the table says", or the rows that are not and the last line of each
# side's standard error
outcome_table() {
	outcome_rows > "$2/rows"
	cat > "$2/fakesv" << 'EOF'
#!/bin/sh
while [ "$1" != -- ]; do [ "$1" != --events ] || fd=$2; shift; done
[ -z "$3" ] || printf '%s\n' "$3" | tr ';' '\n' >&"$fd"
case $2 in KILL | TERM) kill -s "$2" $$ ;; esac
exit "$2"
EOF
	chmod +x "$2/fakesv"
	outcome_side "$2" shell env TMPDIR="$2" sh -c '. "$1/scripts/bench/core/common.sh"; . "$1/scripts/lib/supervise.sh"
BENCH_SV=$2/fakesv SV_BIN=$2/fakesv
bench_lock_record() { rec=$1; [ "$2" = group ] || rec=-; }
while IFS="|" read -r name status events _; do
	rec= r=0
	bench_bounded 60 "$status" "$events" || r=$?
	case $BENCH_BOUNDED_HOW in wall) a=timeout ;; untold) a="untold $rec" ;; *) a="$BENCH_BOUNDED_HOW $r" ;; esac
	printf "%s|%s\n" "$name" "$a"
done < "$2/rows"' sh "$here" "$2"
	outcome_side "$2" python python3 -I "$2/probe.py" "$1" "$2" table "$2/fakesv"
	awk -F'|' 'FILENAME ~ /shell.err$/ { se = $0; next } FILENAME ~ /python.err$/ { pe = $0; next }
FILENAME ~ /shell$/ { s[$1] = $2; next } FILENAME ~ /python$/ { p[$1] = $2; next }
{ n++; w = ($5 == "") ? $4 : $5; if (s[$1] != $4) bad = bad "; " $1 ": the shell says \"" s[$1] "\", not \"" $4 "\""; if (p[$1] != w) bad = bad "; " $1 ": Python says \"" p[$1] "\", not \"" w "\"" }
END { if (bad == "") printf "py table: %d rows, both sides as the table says\n", n; else printf "py table: %s; last on standard error: the shell \"%s\", Python \"%s\"\n", substr(bad, 3), se, pe }' "$2/shell.err" "$2/python.err" "$2/shell" "$2/python" "$2/rows"
}

# pyverdict <dir>: "child got: <its record>, grandchild got: <its record>, left: <what runs>"
pyverdict() {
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

# pyprobe_one <root> <case> [<signal>]: one line for the case
pyprobe_one() {
	_y_d=$W/y-$2${3:+-$3}-$(basename "$1")
	rm -rf "$_y_d"
	mkdir -p "$_y_d" || return 1
	: > "$_y_d/flag"
	mk_pystandin "$_y_d/standin"
	mk_pyprobe "$_y_d/probe.py"
	if [ "$2" = table ]; then
		outcome_table "$1" "$_y_d"
		return 0
	fi
	if [ "$2" != caller ]; then
		# bounded as the caller branch: a probe that outlives 60 s is reported hung, its flag
		# removed (so the stand-ins, and a wait on them, end), and KILLed if it still runs
		python3 -I "$_y_d/probe.py" "$1" "$_y_d" "$2" < /dev/null > "$_y_d/log" 2>&1 &
		_y_c=$!
		if ! pywait "$_y_c"; then
			_y_v=$(pyverdict "$_y_d")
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
			printf 'py %s: %s, %s\n' "$2" "$(tail -n 1 "$_y_d/log")" "$(pyverdict "$_y_d")"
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
	_y_f="finally not run"
	! grep -qx 'finally ran' "$_y_d/log" || _y_f="finally ran"
	printf 'py caller %s: status %s%s, %s, %s\n' "$3" "$_y_rc" "$_y_h" "$_y_f" "$(pyverdict "$_y_d")"
	pyend "$_y_d"
}

PYCASES='timeout ignore partial kinds exit124 exit126 int missing escaped lost callers table caller-TERM caller-INT'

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
	printf '%s\n' "$1" | grep -E "^py partial: how timeout, stdout 'out\\\\n', stderr 'err\\\\n', " > /dev/null ||
		echo "py-partial(the output written before a timeout must be in the Result)"
	printf '%s\n' "$1" | grep -E '^py kinds: exit 3 exit, signal 30 signal, ' > /dev/null ||
		echo "py-kinds(a normal exit and a signal must be told apart)"
	printf '%s\n' "$1" | grep -E '^py exit124: how exit, rc 124, ' > /dev/null ||
		echo "py-exit124(a command's own 124 is its exit, not a timeout: 124 is the deadline's only with a deadline event)"
	printf '%s\n' "$1" | grep -E '^py exit126: how exit, rc 126, ' > /dev/null ||
		echo "py-exit126(a command's own 126 is its exit: 126 is the supervisor's only with no reaped event)"
	printf '%s\n' "$1" | grep -E '^py int: how signal, signal 2, ' > /dev/null ||
		echo "py-int(a command that INT ends must be reported as the signal 2)"
	printf '%s\n' "$1" | grep -E '^py missing: raised FileNotFoundError, ' > /dev/null ||
		echo "py-missing(a program that is not there must raise FileNotFoundError, as Popen does)"
	printf '%s\n' "$1" | grep -E "^py escaped: how exit, stdout 'done\\\\n', took [0-3] s, " > /dev/null ||
		echo "py-escaped(a pipe an escaped process holds must end the read AFTER_KILL after the supervisor's exit)"
	printf '%s\n' "$1" | grep -E '^py lost: how untold, rc -9, its group, named, ended by it, ' > /dev/null ||
		echo "py-lost(a command whose supervisor was KILLed must be untold, with its group and a message that names both)"
	printf '%s\n' "$1" | grep -E '^py callers: sh_group stopped at start 1; record stopped at start 1; sysinfo stopped at start 1; engine_run stopped at start 1; parse_scenario stopped at start 1; run_engine stopped at start 1; probe_options stopped at start 1; timed_run stopped at start 1; no engine: skipped a and b, ' > /dev/null ||
		echo "py-callers(each Python caller must stop at an untold run, naming the command and its group, with no next run; an engine that did not start costs its own option alone)"
	printf '%s\n' "$1" | grep -E '^py table: [1-9][0-9]* rows, both sides as the table says$' > /dev/null ||
		echo "py-table(the shell and bounded.py must give the table's answer for every row)"
	printf '%s\n' "$1" | grep -E '^py caller TERM: status 143, finally ran, child got: TERM , grandchild got: TERM , left: none$' > /dev/null ||
		echo "py-caller-TERM(a SIGTERM to the caller must unwind through its finally blocks and stop the group, TERM first)"
	printf '%s\n' "$1" | grep -E '^py caller INT: status 130, finally ran, child got: TERM , grandchild got: TERM , left: none$' > /dev/null ||
		echo "py-caller-INT(a SIGINT to the caller must unwind through its finally blocks and stop the group, TERM first)"
}

# pymutant <name> <expected case> <old> <new> [only | <cases> [<file>]]: a
# copy of the helper, or of <file> under scripts/, with one change; the probe
# must fail <expected case> on it.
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
	# the supervisor the wrapper runs its commands under, beside it as in a checkout (TASK225)
	cp "$here/scripts/lib/bounded.py" "$here/scripts/lib/supervise.sh" "$here/scripts/lib/supervise.c" "$here/scripts/lib/supervise_group.h" "$_pm_d/scripts/lib/" || { fails="$fails $1"; return; }
	# and its callers, for the case callers (FIX440)
	mkdir -p "$_pm_d/scripts/metalfx-report" "$_pm_d/scripts/upscale-report" "$_pm_d/scripts/pins" &&
		cp "$here/scripts/lib/outpath.py" "$_pm_d/scripts/lib/" &&
		cp "$here/scripts/metalfx-report/mfx.py" "$_pm_d/scripts/metalfx-report/" &&
		cp "$here/scripts/upscale-report/report.py" "$_pm_d/scripts/upscale-report/" &&
		cp "$here/scripts/pins/rtvar.py" "$here/scripts/pins/evidence.py" "$_pm_d/scripts/pins/" || { fails="$fails $1"; return; }
	python3 -I -c 'import sys
s = open(sys.argv[1]).read()
if s.count(sys.argv[3]) != 1: sys.exit("the mutant does not apply: %d" % s.count(sys.argv[3]))
open(sys.argv[2], "w").write(s.replace(sys.argv[3], sys.argv[4]))' "$here/scripts/${6:-lib/bounded.py}" "$_pm_d/scripts/${6:-lib/bounded.py}" "$3" "$4" ||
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
	guard "${2:?usage: $0 guard <root>}" && _ok=1
	exit
	;;
probe)
	probe "${2:?usage: $0 probe <root>}"
	_ok=1
	exit 0
	;;
pyprobe)
	pyprobe "${2:?usage: $0 pyprobe <root>}"
	_ok=1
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

# 1b. MARKED is data (FIX299): an entry holding ' " $( a backquote or a
# backslash is read as plain text; nothing in it runs, and pinned returns
# the reason as written. The function marked_list and pinned are taken from
# this file, as is the MARKED= line that reads it, with the entries added
# before the end of the list, and run in a
# fresh sh in a directory of their own, where a command that ran would
# leave a sentinel file.
_d=$W/data
mkdir -p "$_d" || exit 1
cat > "$_d/entries" << 'ENTRIES_END'
scripts/zz.sh apos it's; touch s-apos; echo 'x
scripts/zz.sh dq say "hi"; touch s-dq; echo "x
scripts/zz.sh dollar $(touch s-dollar) ${x}
scripts/zz.sh btick `touch s-btick` end
scripts/zz.sh bslash a\b\n\$x\\ \'
ENTRIES_END
cat > "$_d/want" << 'WANT_END'
apos it's; touch s-apos; echo 'x
dq say "hi"; touch s-dq; echo "x
dollar $(touch s-dollar) ${x}
btick `touch s-btick` end
bslash a\b\n\$x\\ \'
WANT_END
awk -v ent="$_d/entries" '
	/^marked_list\(\) \{/ { on = 1 }
	on && (/^MARKED_END$/ || /^'"'"'$/) { while ((getline l < ent) > 0) print l }
	on { print }
	on && /^\}/ { on = 0 }
	/^pinned\(\) \{/ { pn = 1 }
	pn { print }
	pn && /^\}/ { pn = 0 }
	/^MARKED=/ && !mk { mk = 1; mline = $0 }
	END { print mline; print "pinned scripts/zz.sh" }' "$0" > "$_d/probe.sh"
if (cd "$_d" && sh probe.sh > got 2> err) && cmp -s "$_d/got" "$_d/want" \
	&& ! ls "$_d"/s-* > /dev/null 2>&1; then
	echo "$me: ok   MARKED is data"
else
	echo "$me: FAIL: MARKED is data: an entry holding a quote, a dollar, a backquote or a backslash was not read as plain text (ran: $(cd "$_d" && ls s-* 2> /dev/null | tr '\n' ' '); sh said: $(head -n 1 "$_d/err"))"
	fails="$fails marked-data"
fi

# the files --mutant-inputs names, and no other (TASK271)
in=$W/inputs
mutant_inputs > "$W/inputs.list"
while IFS= read -r _f; do
	mkdir -p "$in/${_f%/*}" && cp -p "$here/$_f" "$in/$_f" || { echo "$me: FAIL: cannot copy $_f, which --mutant-inputs names"; exit 1; }
done < "$W/inputs.list"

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
mutant rtvar-no-supervisor scripts/pins/rtvar.py 'without its supervisor' '        for f in ("supervise.sh", "supervise.c", "supervise_group.h"):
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

if [ $# -ge 1 ] && [ $# -le 2 ] && [ "$1" = --selftest ]; then' '	}
kill -s KILL "$$"

if [ $# -ge 1 ] && [ $# -le 2 ] && [ "$1" = --selftest ]; then'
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
mutant py-from-import scripts/lib/outpath.py "$K" 'def git_env():
' 'from signal import SIGKILL
def git_env():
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
kill -0 "$$" # bounded-run: allowed: the lock: a recorded group still has a member; it signals none
'
mutant marker-one-less scripts/bench/core/lock.sh 'and no line carries it' ' # bounded-run: allowed: the lock: a recorded group still has a member; it signals none' ''
mutant marker-moved scripts/bench/core/lock.sh 'no rule refuses' ' # bounded-run: allowed: the lock: a recorded group still has a member; it signals none' '' '		bench_pid_alive "$_lu_p" || continue' '		bench_pid_alive "$_lu_p" || continue # bounded-run: allowed: the lock: a recorded group still has a member; it signals none'
mutant marker-joined scripts/ios-device.sh 'a marker covers one' 'if kill -0 "$spid" 2>/dev/null; then # bounded-run: allowed: selftest: the script under test outlived the signal
				kill -9 "$spid" 2>/dev/null # bounded-run: allowed: selftest: ends the script under test that hung' 'if kill -0 "$spid" 2>/dev/null; then kill -9 "$spid" 2>/dev/null # bounded-run: allowed: selftest: the script under test outlived the signal' '' '
kill -9 "$$" # bounded-run: allowed: selftest: ends the script under test that hung
'
mutant marker-appended scripts/bench/core/lock.sh 'a marker covers one' 'kill -0 -- "-$_lu_p" 2> /dev/null || continue #' 'kill -0 -- "-$_lu_p" 2> /dev/null && kill -9 -- "-$_lu_p" || continue #'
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
# a guard mutant of a file the list does not name (TASK271)
case $(mutant input-unlisted scripts/setup.sh "$K" '' '') in
*'edits scripts/setup.sh, which --mutant-inputs does not name'*) echo "$me: mutant input-unlisted: refused" ;;
*)
	echo "$me: FAIL: mutant input-unlisted: a mutant of a file --mutant-inputs does not name was made"
	fails="$fails input-unlisted"
	;;
esac
# from here on the tree is the listed files; the probe of the callers alone
# reads others
whole=$here here=$in

# 2b. a misspelled until test is refused before the command starts
u=$(sh -c '. "$1/scripts/bench/core/common.sh"; BENCH_BOUNDED_UNTIL=no_such_test bench_bounded 5 true' sh "$here" 2>&1)
ust=$?
if [ "$ust" -eq 2 ] && printf '%s\n' "$u" | grep -F 'BENCH_BOUNDED_UNTIL names no function: no_such_test' > /dev/null; then
	echo "$me: ok   until: an undefined test is refused (bench_bounded status 2)"
else
	echo "$me: FAIL: until: an undefined test must be refused; got $ust: $u"
	fails="$fails until"
fi
# an until test gone by a later poll (the test unsets itself at its first
# call, with a quit time set too) is refused, never "wall" and never the
# quit. The clock is the case's (FIX321): the quit check of the first poll
# compares the clock with the start, and on a slow host a real clock had
# already passed the 1 s quit time there. A date function stands in for
# date +%s, the primitive's only clock (its start and each poll's quit
# check): its first two reads, the start and the first poll's, give the
# start; every later read gives the quit time. So the quit is due from the
# second poll on, the poll at which the test is gone: a primitive that
# reads the test as gone is refused there, before it reads the clock, and
# one that does not (until-gone-unchecked) quits instead. UNTIL_DELAY,
# set only by the proof, makes the test's first call slower than the quit
# time. until_gone <root> sets ug_why (empty: refused as it must be).
until_gone() {
	rm -f "$W/until-clock"
	ug_out=$(sh -c '. "$1/scripts/bench/core/common.sh"; c=$2
date() { if [ "${1:-}" = +%s ]; then echo r >> "$c"; if [ "$(wc -l < "$c")" -le 2 ]; then echo 1000; else echo 1001; fi; else command date "$@"; fi; }
gone() { [ -z "${UNTIL_DELAY:-}" ] || sleep "$UNTIL_DELAY"; unset -f gone; return 1; }
BENCH_STOP_GRACE=1; BENCH_BOUNDED_QUIT=1; BENCH_BOUNDED_UNTIL=gone
st=0; bench_bounded 30 sleep 30 || st=$?; echo "status $st how $BENCH_BOUNDED_HOW"' sh "$1" "$W/until-clock" 2>&1)
	ug_st=$?
	ug_why=
	if [ "$ug_st" -ne 2 ] || ! printf '%s\n' "$ug_out" | grep -F 'BENCH_BOUNDED_UNTIL names no function at a poll: gone; stopped the command' > /dev/null ||
		printf '%s\n' "$ug_out" | grep -F -e 'how wall' -e 'outlived its wall time' -e 'TERM after' > /dev/null; then
		ug_why="a test gone at a later poll must be refused with status 2; got $ug_st: $(printf '%s\n' "$ug_out" | tr '\n' ' ')"
	fi
}
until_gone "$here"
if [ -z "$ug_why" ]; then
	echo "$me: ok   until: a test gone at a later poll is refused (status 2), not taken as the wall time or the quit"
else
	echo "$me: FAIL: until: $ug_why"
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
# FIX321: a case whose launched process holds the FIFO only through its
# own standard output (proc_launched) waits for a line or for end of file
# there, which comes once every writer has exited: the verdict is on the
# lines, whatever the host's speed. PROC_HANG is then its bound: it only
# reports a hang (proc_hung), and no verdict waits for it.
PROC_HANG=300
# every sv_ case below is called somewhere (TASK320)
. "$here/tests/lib/cases.sh"
cases_called "$here/tests/check-bounded-run.sh" sv_ || fails="$fails cases-called"
# proc_hung: true when the last proc_await failed at its bound, not at end of file
proc_hung() { [ "$(date +%s)" -ge "${_pa_end:-0}" ]; }
# proc_launched: after proc_open, "exec 3> <fifo>" and a launch with
# ">&3 2>&1 3>&- 5>&- 6<&- &": closes this shell's write ends (fd 3 and
# fd 5). The launched process held fd 3 from its fork until its own dup,
# so end of file on fd 6 cannot come before it has exited, and does come
# once it and every process holding its output have
proc_launched() { exec 3>&-; proc_alone; }
SUPERVISE_CACHE=$W/svcache
export SUPERVISE_CACHE
cat > "$W/svcaller" << 'EOF'
# svcaller <root> <wall> <until or -> <out> <command...>
r=$1 w=$2 u=$3 o=$4
shift 4
# FIX321: a caller slower to start than the old 10 s bound, set only by the proof
[ -z "${SV_DELAY:-}" ] || sleep "$SV_DELAY"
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
	exec 3> "$_sd/fifo"
	env TMPDIR="$_sd/tmp" BENCH_BOUNDED_TAP="$_sd/fifo" SV_GRACE="${sv_grace:-1}" python3 -I -c 'import os, signal, sys
signal.signal(signal.SIGINT, signal.SIG_DFL)
os.execvp(sys.argv[1], sys.argv[1:])' /bin/bash "$W/svcaller" "$1" "$3" "$4" "$_sd/out" sh -c "$6" < /dev/null >&3 2> "$_sd/err" 3>&- 5>&- 6<&- &
	_sp=$!
	proc_launched
	sv_pg= sv_why= sv_s=
	# FIX321: the start, and the event the INT waits for, are the
	# stand-ins' own pace: each wait reads to its line or to end of file
	# (PROC_HANG reports a hang); from the INT on, PROC_BOUND times the stop
	_sv0=$PROC_BOUND
	PROC_BOUND=$PROC_HANG
	if ! proc_await 'spawned *'; then
		sv_why="no spawned event from the supervisor"
		if proc_hung; then sv_why="$sv_why in $PROC_BOUND s (hung)"; else sv_why="$sv_why: the caller ended first"; fi
		PROC_BOUND=$_sv0
	else
		sv_pg=${PROC_LINE##*pgid=}
		if [ "$5" != spawned ] && ! proc_await "$5"; then
			sv_why="no line $5"
			if proc_hung; then sv_why="$sv_why in $PROC_BOUND s (hung)"; else sv_why="$sv_why: the caller ended first"; fi
			PROC_BOUND=$_sv0
		else
			PROC_BOUND=$_sv0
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
pout=$(probe "$whole")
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
printf '%s\n' "$pout" | grep -E "^ios-sim late: caller exit [1-9][0-9]*; child gone; grandchild gone; scratch removed$" > /dev/null ||
	{ echo "$me: FAIL: probe ios-sim late: a second signal in cleanup's late call must leave nothing running and no scratch"; fails="$fails probe-ios-sim-late"; }

# The dropped-INT windows of the shell watch and spawn (FIX192), opened in
# ios-device.sh's bounded runs by a staged ps read, are gone with them: its
# bounded runs no longer read ps (TASK221). The INT cases above stand in.

# sv_stage <dir> <file> <old> <new>: a copy of scripts/ in <dir>, <old>
# replaced by <new> once in <file> (a path under scripts/); false when the
# edit does not apply. With the mutants left out it is false too once the
# edit applies, with sv_skip set (empty otherwise), so the caller's
# "elif [ -z "$sv_skip" ]" reports only an edit that does not apply.
# nsvmut counts the supervisor mutants run: each sv_stage that returns
# true, and group-late, which edits no file (review round 1, correctness
# N4: the final line's count is this, not a number written down).
sv_skip=
nsvmut=0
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
	nsvmut=$((nsvmut + 1))
}

# the until-gone case's mutant (FIX321): the primitive no longer reads a
# test gone at a poll as gone, and calls it; the case's clock makes the
# quit due at that poll, so it quits instead of refusing
if sv_stage "$W/stage-until-gone" scripts/bench/core/common.sh '					_bb_n=gone
					break' '					:'; then
	until_gone "$W/stage-until-gone"
	case $ug_why in
	'a test gone at a later poll must be refused'*) echo "$me: mutant until-gone-unchecked: refused ($ug_why)" ;;
	*)
		echo "$me: FAIL: mutant until-gone-unchecked passed the until-gone case"
		fails="$fails until-gone-unchecked"
		;;
	esac
elif [ -z "$sv_skip" ]; then
	echo "$me: FAIL: mutant until-gone-unchecked does not apply"
	fails="$fails until-gone-unchecked"
fi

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
# until the case writes there. The group is made before it is named, as
# posix_spawn with POSIX_SPAWN_SETPGROUP makes the real one's (FIX255):
# python3 forks the command and both sides call setpgid, the classic
# idiom, and it prints the pid only once its own call has returned. A
# group the child alone made, after its interpreter started, did not yet
# exist when a slow start let the caller go on: the case read the lock as
# not kept, or the lock run's supervisor stopped the child as a member
# its caller left and the lock was freed.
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
#   held     the stand-in's child is held on a FIFO (FAKE_HOLD, which the
#            case writes where it lets the command end) and never calls
#            setpgid or execs: only the parent's setpgid makes the group,
#            as a command whose own start (python3 on a busy host) is slow
#            would leave it, and that start is held open for the whole case
#            (FIX255); once let go it says "command-ended" and exits, as
#            the command would. The parent's setpgid has made the group, so
#            the lock is kept
#   late     held, and the parent makes no group (FAKE_LATE): the stand-in
#            as it was before FIX255, which names a group that does not
#            exist yet; the case must refuse it (the mutant group-late)
# Sets l126_why (empty: it held). What the case started is killed by its
# group id, which the stand-in said.
sv_bin=$(SV_SRC_DIR=$here/scripts/lib && . "$here/scripts/lib/supervise.sh" && SV_SRC_DIR=$here/scripts/lib && sv_path) || sv_bin=
cat > "$W/fake126" << 'EOF'
#!/bin/sh
while [ "$#" -gt 0 ] && [ "$1" != -- ]; do shift; done
shift
g=$(python3 -I -c 'import os, sys
pid = os.fork()
if pid == 0:
    try:
        os.dup2(os.open(os.devnull, os.O_WRONLY), 1)
        h = os.environ.get("FAKE_HOLD")
        if h:
            open(h).readline()
            open(os.environ["FAKE_TAP"], "a").write("command-ended\n")
            os._exit(0)
        os.setpgid(0, 0)
        os.execvp(sys.argv[1], sys.argv[1:])
    finally:
        os._exit(127)
if not os.environ.get("FAKE_LATE"):
    try:
        os.setpgid(pid, pid)
    except OSError:
        pass
print(pid)' "$@" < /dev/null 2> /dev/null 9>&-) || exit 125
case $g in '' | *[!0-9]*) exit 125 ;; esac
# FIX321: a start slower than the case's old 10 s bound, set only by its proof
[ -z "${FAKE_DELAY:-}" ] || sleep "$FAKE_DELAY"
echo "fake pid=$$ pgid=$g" >> "$FAKE_TAP"
if [ -z "${FAKE_NOSPAWN:-}" ]; then
	echo "spawned pid=$g pgid=$g" >&9
	echo "spawned pid=$g pgid=$g" >> "$FAKE_TAP"
fi
echo "group-left count=1" >&9
exit 126
EOF
mkdir -p "$W/awkshim" || exit 1
printf '#!/bin/sh\nfor a; do if [ "$a" = e=reaped ]; then kill -s TERM "$PPID"; break; fi; done\nexec %s "$@"\n' "$(command -v awk)" > "$W/awkshim/awk" && chmod 700 "$W/awkshim/awk" || exit 1
# l126_await <pattern>: proc_await, with every line it reads kept in _lsaid
l126_await() {
	while proc_await '*'; do
		_lsaid="$_lsaid$PROC_LINE|"
		# shellcheck disable=SC2254 # the pattern is the caller's
		case $PROC_LINE in $1) return 0 ;; esac
	done
	return 1
}
# l126_state: once the case has failed, whether the group runs, as it was
# then: with lock.log's rows ("freed": the release went to its end; none: it
# ended before that) and the lines read, it tells an early release from a
# group that is gone (FIX329)
l126_state() {
	if [ -z "$l126_why" ] || [ -n "$_lv" ]; then return 0; fi
	case $_lg in
	'' | 0* | 1 | *[!0-9]*) _lv="no group was named" ;;
	*) if kill -0 -- "-$_lg" 2> /dev/null; then _lv="the group $_lg runs"; else _lv="the group $_lg is gone"; fi ;;
	esac
}
sv_lock126() {
	_l6m=${2:-plain}
	_ld=$W/sv-126-$_l6m-$(basename "$1")
	l126_why=
	rm -rf "$_ld"
	mkdir -p "$_ld/cache" "$_ld/state" "$_ld/tmp" && chmod 700 "$_ld/cache" && mkfifo "$_ld/fifo" "$_ld/hold" "$_ld/gate" || return 1
	cp "$W/fake126" "$_ld/cache/${sv_bin##*/}" && chmod 700 "$_ld/cache/${sv_bin##*/}" || return 1
	_lpath=$PATH _lns= _lhd= _llt=
	case $_l6m in
	term) _lpath=$W/awkshim:$PATH ;;
	nospawn) _lns=1 ;;
	held) _lhd=$_ld/gate ;;
	late) _lhd=$_ld/gate _llt=1 ;;
	esac
	_l6b=$PROC_BOUND
	PROC_BOUND=$PROC_HANG
	proc_open "$_ld/fifo"
	exec 3> "$_ld/fifo"
	# the lock shell's lines go to the FIFO too; the command says
	# "command-ended" there as it ends, so the lock shell's last line
	# ("... have ended ...; freeing the lock") must come after it
	# the stand-in is the bounded call's supervisor only: the lock run's own
	# (TASK221 slice 3) is the real one, from the check's cache
	env TMPDIR="$_ld/tmp" BENCH_STATE="$_ld/state" FAKE_TAP="$_ld/fifo" FAKE_NOSPAWN="$_lns" FAKE_HOLD="$_lhd" FAKE_LATE="$_llt" \
		sh "$1/scripts/bench/bench.sh" lock run t126 -- env PATH="$_lpath" SUPERVISE_CACHE="$_ld/cache" sh -c '. "$1/scripts/bench/core/common.sh"; . "$1/scripts/bench/core/lock.sh"
trap '\''trap "" TERM; bench_stop_group "$BENCH_BOUNDED_PID" || :; echo "caller trapped 143"; exit 143'\'' TERM
st=0; bench_bounded 30 sh -c "read x < \"\$0\"; echo command-ended >> \"\$1\"" "$2" "$3" || st=$?; echo "caller bounded $st $BENCH_BOUNDED_HOW"' x "$1" "$_ld/hold" "$_ld/fifo" < /dev/null >&3 2>&1 3>&- 5>&- 6<&- &
	_lp=$!
	# FIX321: the lock run holds the FIFO through its output alone, so end
	# of file means it and all it started have ended; no wait below is on
	# the clock (PROC_HANG reports a hang)
	proc_launched
	# the case holds the hold FIFO (fd 7) and a held stand-in's gate (fd 4)
	# open for writing until its cleanup is done: a reader that reaches its
	# open() only after the case wrote "go" still finds it there, where an
	# open, write and close with no reader yet would drop it (FIX255 review
	# round 1); opened after the launch, so the lock run does not hold them
	exec 7<> "$_ld/hold"
	if [ -n "$_lhd" ]; then exec 4<> "$_lhd"; fi
	_lg= _lf= _lv= _lsaid=
	_lw="caller bounded 125 untold"
	[ "$_l6m" != term ] || _lw="caller trapped 143"
	if ! l126_await 'fake *'; then
		l126_why="the stand-in supervisor did not start"
		if proc_hung; then l126_why="$l126_why: no line in $PROC_BOUND s (hung)"; else l126_why="$l126_why: the lock run ended first"; fi
	else
		_lg=${PROC_LINE##*pgid=}
		_lf=${PROC_LINE#fake pid=}
		_lf=${_lf%% *}
		_lk=$_lg
		if [ "$_l6m" = nospawn ]; then
			_lk=$_lf
			if ! l126_await '*by hand*'; then
				l126_why="the lock was not kept: no line names the record's release by hand"
			else
				case $PROC_LINE in
				*"rm -f '"*"/held/"*"/untold.$_lf'") ;;
				*) l126_why="the lock was not kept by a record named to be removed by hand: $PROC_LINE" ;;
				esac
			fi
		elif ! l126_await 'spawned *'; then
			l126_why="no spawned event from the stand-in"
		else
			# the caller's own line, written once the record is in place
			# (bench_lock_record) or once it could not be (FIX255); a caller
			# that returns first recorded nothing
			_lr=
			while l126_await '*'; do
				case $PROC_LINE in
				'bench: '[cr]*'ecord'*' pid '*)
					_lr=$PROC_LINE
					break
					;;
				'caller '*) break ;;
				esac
			done
			case $_lr in
			"bench: recorded pid $_lg in the lock state: "*) ;;
			'') l126_why="the lock was not kept: the caller recorded nothing before it returned${PROC_LINE:+: $PROC_LINE}" ;;
			*) l126_why="the lock was not kept: the group was not recorded: $_lr" ;;
			esac
		fi
		if [ -n "$l126_why" ]; then
			:
		elif ! l126_await 'caller *'; then
			l126_why="the bounded call did not return"
		elif [ "$PROC_LINE" != "$_lw" ]; then
			l126_why="the caller said \"$PROC_LINE\", not \"$_lw\""
		else
			_ll=$(env BENCH_STATE="$_ld/state" sh "$1/scripts/bench/bench.sh" lock status 2>&1)
			case $_ll in
			lock=held*" untold=$_lk"*) ;;
			*) l126_why="the lock was not kept for the group the supervisor could not empty: $(printf '%s' "$_ll" | tr '\n' '|')" ;;
			esac
		fi
		# a hand record is named as one, with its rm -f, in lock status
		# (review round 3, spec I1 and security I1; since TASK258 slice
		# 3b-1 a waiter reads no record, so its line names none)
		if [ -z "$l126_why" ] && [ "$_l6m" = nospawn ]; then
			case $_ll in
			*" hand=$_lf"*"rm -f '"*"/held/"*"/untold.$_lf'"*) ;;
			*) l126_why="the hand record was not named in lock status: $_ll" ;;
			esac
		fi
		if [ -z "$l126_why" ] && ! l126_await 'bench: keeping the lock while recorded pid*'; then
			l126_why="the lock shell did not say it kept the lock"
		elif [ -z "$l126_why" ] && [ "$_l6m" = nospawn ]; then
			case $PROC_LINE in
			*"hand record $_lf"*"rm -f '"*"/held/"*"/untold.$_lf'"*) ;;
			*) l126_why="the hand record was not named in the keep note: $PROC_LINE" ;;
			esac
		fi
	fi
	# the command may end now: the lock shell frees the lock once its group
	# is gone, or, for a record kept by hand, once the case removes it; a
	# held stand-in's child is let go through its gate
	l126_state
	if [ -n "$_lhd" ]; then echo go >&4; fi
	echo go >&7
	if [ -z "$l126_why" ]; then
		if ! l126_await '*ended*'; then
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
	if [ "$_l6m" = nospawn ] && [ -n "$_lf" ]; then rm -f "$_ld"/state/held/*/untold."$_lf"; fi
	l126_state
	# every line up to end of file
	while l126_await '*'; do :; done
	if proc_hung; then
		l126_why=${l126_why:-"the lock shell did not exit once the group was gone"}
		l126_state
		kill -s KILL "$_lp" 2> /dev/null
	fi
	case $_lg in '' | *[!0-9]*) ;; *) kill -s KILL -- "-$_lg" 2> /dev/null ;; esac
	wait "$_lp"
	exec 7>&-
	if [ -n "$_lhd" ]; then exec 4>&-; fi
	proc_close
	PROC_BOUND=$_l6b
	if [ -z "$l126_why" ]; then
		_ll=$(env BENCH_STATE="$_ld/state" sh "$1/scripts/bench/bench.sh" lock status 2>&1)
		[ "$_ll" = lock=free ] || l126_why="the lock was not freed once the group was gone: $_ll"
		l126_state
	fi
	if [ -n "$l126_why" ]; then
		l126_why="$l126_why; $_lv; lock.log: $(tr '\n' '|' < "$_ld/state/lock.log" 2> /dev/null); said: $_lsaid"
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
		'record-not-written|scripts/bench/core/lock.sh|mv -f "$_lk_t" "${BENCH_LOCK_HOLD:?}/untold.$1"|false' \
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
	# FIX255: the command's start held open, as a slow python3 holds it
	sv_lock126 "$here" held
	if [ -n "$l126_why" ]; then
		echo "$me: FAIL: sv 126 held: $l126_why"
		fails="$fails sv-126-held"
	else
		echo "$me: ok   sv 126 held: a command slow to start is in its group when the stand-in names it"
	fi
	# the mutant: the stand-in as it was, its parent making no group, so it
	# names one that does not exist yet; the case must read the lock as not
	# kept (it edits no file, so it is made in no copy). The one lock status
	# read after "caller *" can come before the lock shell, finding no
	# such group, frees the lock; the keep note then never comes, so "the
	# lock shell did not say" refuses it too, as for the three file mutants
	# (review round 1, correctness N2)
	if [ -n "$mskip" ]; then
		nskip=$((nskip + 1))
	else
		nsvmut=$((nsvmut + 1))
		sv_lock126 "$here" late
		case $l126_why in
		'the lock was not kept'* | 'the lock shell did not say'*) echo "$me: mutant group-late: refused by held ($l126_why)" ;;
		*)
			echo "$me: FAIL: mutant group-late passed the 126 held case: ${l126_why:-held}"
			fails="$fails group-late"
			;;
		esac
	fi
	# the mutants, each with the reason it must be refused for: a 126 with
	# no group named records nothing (round 1's note only); lock status does
	# not mark the hand record (review round 3). Round 2's
	# trap-status-dropped is judged by the window case below (review round
	# 3): the term case's "spawned" event records the group without the
	# collected status.
	for _lm in \
		'nospawn|the lock was not kept|hand-not-recorded|scripts/bench/core/common.sh|		_bu_k=hand|		return 0' \
		'nospawn|the hand record was not named in lock status|status-hand-unmarked|scripts/bench/core/lock.sh|				_ls_x=$BENCH_LOCK_HAND|				_ls_x='; do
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
_hq_l=$(sh -c '. "$1/scripts/bench/core/common.sh"; . "$1/scripts/bench/core/lock.sh"; BENCH_LOCK_HOLD=$2; bench_lock_hand_rm 42' sh "$here" "$_hq_d" 2>&1)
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
	# the case holds the hold FIFO open for writing (fd 7) from here until
	# its cleanup, as sv_lock126 does: the "go" stays in the pipe until the
	# group's read opens and takes it, so a read that opens late does not
	# lose it, and the wait below cannot block once it is written (FIX256)
	exec 7<> "$_rd/hold"
	if ! proc_await up; then
		gr_why="the group did not start"
	else
		printf 'pid=%s\nstart=-\nwritten=Mon Jan 1 00:00:00 2024\ntoken=t\ngroup=%s\n' "$_rg" "$_rg" > "$_rd/old/untold.$_rg"
		printf 'pid=%s\nstart=-\nwritten=Fri Jan 1 00:00:00 2100\ntoken=t\ngroup=%s\n' "$_rg" "$_rg" > "$_rd/new/untold.$_rg"
		_rq='. "$1/scripts/bench/core/common.sh"; . "$1/scripts/bench/core/lock.sh"; BENCH_LOCK_HOLD=$2; r=0; bench_lock_untold_live || r=$?; echo "$r [$BENCH_LOCK_UNTOLD]"'
		_ro=$(sh -c "$_rq" sh "$1" "$_rd/old" 2>&1)
		_rn=$(sh -c "$_rq" sh "$1" "$_rd/new" 2>&1)
		[ "$_ro" = "1 []" ] || gr_why="a record written before its group started holds the lock: $_ro"
		[ "$_rn" = "0 [$_rg]" ] || gr_why="${gr_why:+$gr_why; }a record written after its group started does not hold the lock: $_rn"
	fi
	echo go >&7
	wait "$_rg" 2> /dev/null
	exec 7>&-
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
if sv_stage "$W/stage-noterm" scripts/lib/supervise.sh '	sv_send "$SV_PID"' '	:'; then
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
#         FIFO; a TERM goes to the lock run (the grant), which sends it on to the lock shell. The supervisor must be sent
#         TERM ("signal name=TERM"), and at "term-sent" lock status must
#         still show the lock held: the group ignores TERM and is KILLed
#         only after the lock's grace (10 s, BENCH_STOP_GRACE=5), so the
#         lock is held there by construction. Then "reaped", end of file,
#         exit 143, and the lock free.
#   int   an INT goes to the lock run (the grant) at "spawned", which sends the lock shell TERM: exit 143, the lock
#         free, the command's group gone and no scratch file in TMPDIR.
#         The lock run's own exit ("lock-run-exit <status>", from the shell
#         that waits for it) and then end of file end the wait, not a bound
#         on how long a stop may take (FIX329); the status, and the group at
#         that moment, are the verdict.
sv_lockrun() {
	_rd=$W/sv-lr-$2-$(basename "$1")
	lr_why=
	rm -rf "$_rd"
	mkdir -p "$_rd/tmp" "$_rd/state" && mkfifo "$_rd/fifo" || return 1
	_rb=$PROC_BOUND
	PROC_BOUND=60
	proc_open "$_rd/fifo"
	# FIX321: the lock run holds the FIFO through fd 4 alone (opened here,
	# closed in this shell once it is launched), so end of file means it
	# and all it started have ended; LR_DELAY, set only by the proof, is a
	# start slower than the old 60 s bound on "ready"
	exec 4> "$_rd/fifo"
	if [ "$2" = term ]; then
		_rc='trap "" TERM; [ -z "${LR_DELAY:-}" ] || sleep "$LR_DELAY"; echo ready >> "$0"; exec sleep 120'
	else
		_rc='exec sleep 120'
	fi
	{
		env TMPDIR="$_rd/tmp" BENCH_STATE="$_rd/state" BENCH_BOUNDED_TAP="$_rd/fifo" BENCH_STOP_GRACE=5 python3 -I -c 'import os, signal, sys
signal.signal(signal.SIGINT, signal.SIG_DFL)
os.execvp(sys.argv[1], sys.argv[1:])' sh "$1/scripts/bench/bench.sh" lock run lr -- sh -c "$_rc" "$_rd/fifo" < /dev/null > "$_rd/out" 2>&1 &
		echo "lock-run pid=$!" >&4
		_rs=0
		wait "$!" 2> /dev/null || _rs=$?
		echo "lock-run-exit $_rs" >&4
	} 5>&- 6<&- &
	_rw=$!
	exec 4>&-
	proc_alone
	_rg= _rp= _rs=
	# the start, out of the timed window: "spawned" comes from the
	# supervisor through its tee, and the term command's "ready" straight
	# from the command, so either may come first; each wait reads to its
	# line or to end of file (PROC_HANG reports a hang). From the signal on,
	# the 60 s bound times the stop itself in term; int waits on events
	_rsp= _rrd=
	[ "$2" = term ] || _rrd=1
	PROC_BOUND=$PROC_HANG
	while { [ -z "$_rsp" ] || [ -z "$_rrd" ] || [ -z "$_rp" ]; } && proc_await '*'; do
		case $PROC_LINE in
		'lock-run pid='*) _rp=${PROC_LINE#*pid=} ;;
		'lock-run-exit '*) _rs=${PROC_LINE##* } ;;
		'spawned '*) _rsp=$PROC_LINE ;;
		ready) _rrd=1 ;;
		esac
	done
	_rhow="the lock run ended first"
	! proc_hung || _rhow="no line in $PROC_BOUND s (hung)"
	PROC_BOUND=60
	if [ -z "$_rsp" ]; then
		lr_why="no spawned event from the lock run's supervisor: $_rhow"
	else
		_rg=${_rsp##*pgid=}
		if [ "$2" = int ]; then
			PROC_BOUND=$PROC_HANG
			kill -s INT "$_rp"
		elif [ -z "$_rrd" ]; then
			lr_why="the command did not say it ignores TERM: $_rhow"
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
				# the grant frees the set only once the lock shell has ended
				# (TASK258 slice 3b-2), so a release that comes too early shows
				# as its freed row in lock.log
				if [ -z "$lr_why" ] && grep -q ' freed ' "$_rd/state/lock.log" 2> /dev/null; then
					lr_why="the lock was freed before reaped: a freed row at term-sent: $(tr '\n' '|' < "$_rd/state/lock.log")"
				fi
				if [ -z "$lr_why" ] && ! proc_await 'reaped *'; then lr_why="no reaped event"; fi
			fi
		fi
	fi
	if [ -z "$lr_why" ]; then
		if ! proc_await 'lock-run-exit *'; then
			lr_why="the lock run outlived the stop by $PROC_BOUND s"
		else
			_rs=${PROC_LINE##* }
			# at the lock run's exit, not after end of file: a command left
			# running holds the FIFO, and would have ended by itself by then
			case $_rg in '' | *[!0-9]*) ;; *)
				if kill -0 -- "-$_rg" 2> /dev/null; then lr_why="the lock run exited $_rs while the command's group $_rg runs"; fi
				;;
			esac
		fi
	fi
	if [ -z "$lr_why" ] && ! proc_eof; then lr_why="something the lock run started outlived it by $PROC_BOUND s"; fi
	if [ -n "$lr_why" ]; then
		# once its exit was read, the lock run's pid is no longer its own
		if [ -z "$_rs" ] && [ -n "$_rp" ]; then kill -s KILL "$_rp" 2> /dev/null; fi
		case $_rg in '' | *[!0-9]*) ;; *) kill -s KILL -- "-$_rg" 2> /dev/null ;; esac
	fi
	wait "$_rw" 2> /dev/null
	proc_close
	PROC_BOUND=$_rb
	[ -n "$lr_why" ] && return 0
	# the INT goes to the lock run's pid, the grant, which sends it on to
	# the lock shell as TERM (TASK258 slice 3b-2): 143 for both
	[ "$_rs" -eq 143 ] || lr_why="the lock shell exited $_rs, not 143 ($(tr '\n' '|' < "$_rd/out" | cut -c1-300))"
	_rl=$(env BENCH_STATE="$_rd/state" sh "$1/scripts/bench/bench.sh" lock status 2>&1)
	[ "$_rl" = lock=free ] || lr_why="${lr_why:+$lr_why; }the lock was not freed: $_rl"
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
		echo "$me: ok   lock run int: an INT to the lock run (the grant) at spawned: exit 143, the lock free, nothing left"
	fi
done
# int's mutant (FIX329): the grant does not take the INT, which ends it and
# leaves the command running; refused at the lock run's exit
if sv_stage "$W/stage-grant-int-untaken" scripts/lib/grant.c '		signal_stop(sg_forward[k]);' '		if (sg_forward[k] != SIGINT) signal_stop(sg_forward[k]);'; then
	sv_lockrun "$W/stage-grant-int-untaken" int
	case $lr_why in
	"the lock run exited 130 while the command's group"*) echo "$me: mutant grant-int-untaken: refused by lock run int ($lr_why)" ;;
	*)
		echo "$me: FAIL: mutant grant-int-untaken passed the lock run int case: ${lr_why:-held}"
		fails="$fails grant-int-untaken"
		;;
	esac
elif [ -z "$sv_skip" ]; then
	echo "$me: FAIL: mutant grant-int-untaken does not apply"
	fails="$fails grant-int-untaken"
fi
# the mutants, each refused by its own line in the term case: the lock
# freed before the stop (bench.sh's trap releases first: its lock.log
# freed row comes before reaped), and sv_run's
# stop sending no TERM (the supervisor is then never told, and the case's
# bound ends it)
for _lm in \
	'lock-freed-before-reaped^scripts/bench/bench.sh^	if [ -n "${BENCH_BOUNDED_PID:-}" ]; then bench_stop_group^	bench_lock_release; if [ -n "${BENCH_BOUNDED_PID:-}" ]; then bench_stop_group^the lock was freed before reaped' \
	'sv-run-no-term^scripts/lib/supervise.sh^	sv_send "$SV_PID"^	:^sv_run did not forward TERM'; do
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
# A KILL of the supervisor alone (review round 2, security B1): the lock
# shell lives, and its release keeps the lock while the command's group
# has a member. Since TASK258 slice 3b-1 the grant's waiters read neither
# the records nor the group the supervisor named, so a KILL of the lock shell
# (alone or with its whole group) frees the grant at once; the lock shell of
# the next lock run reads them before its command starts (FIX425, the lock
# left cases below). The command says its
# pid (its group's id) on the FIFO and reads a second FIFO, so it runs
# until the case writes there.
# sv_lockkill <root> <mode> [wait] sets lk_why (empty: it held):
#   sv     the real supervisor alone is KILLed (the
#          command's parent), while the lock shell lives: its "spawned"
#          with no "reaped" is its 126, so the lock shell records the
#          group, says the command may still run, keeps the lock while the
#          group has a member, and exits 125 once it is empty. The lock
#          shell runs under a sh that says its exit on the FIFO, which also
#          takes the lock shell's output.
#   held   as sv, but the lock run gets a BENCH_LOCK_TOKEN that names a
#          holder file nobody holds, so it asks for the grant through its
#          other call, the one for a caller with a token
# Either way a TERM then goes to the lock run (the grant) while the lock
# shell keeps the lock (TASK371): the grant must not KILL the lock shell
# when its --grace (11 s here, BENCH_STOP_GRACE=1) has passed, so no exit
# line comes within <wait> s (16; a mutant's run is given 60, which costs it
# nothing, since it is refused at the KILL), and the two checks below hold
# again.
# It then wants, while the command runs: lock status alive=yes, and a
# second lock run with BENCH_LOCK_WAIT=1 exiting 75. Once the command has
# ended: a lock run takes the lock (exit 0), and the lock is free.
sv_lockkill() {
	_kd=$W/sv-lk-$2-$(basename "$1")
	lk_why=
	rm -rf "${_kd:?}"
	mkdir -p "${_kd:?}/tmp" "${_kd:?}/state" "${_kd:?}/cache" && chmod 700 "${_kd:?}/cache" && mkfifo "${_kd:?}/fifo" "${_kd:?}/hold" || { lk_why="cannot set up the case"; return 1; }
	_kt=
	if [ "$2" = held ]; then
		_kt=0123456789abcdef
		mkdir -m 700 "$_kd/state/grant" && : > "$_kd/state/grant/h.$_kt" || { lk_why="cannot set up the case"; return 1; }
	fi
	_kb=$PROC_BOUND
	PROC_BOUND=60
	proc_open "$_kd/fifo"
	_kc='echo "command pid=$$ ppid=$PPID" >> "$0"; read x < "$1"; echo command-ended >> "$0"'
	env TMPDIR="$_kd/tmp" BENCH_STATE="$_kd/state" BENCH_BOUNDED_TAP="$_kd/fifo" BENCH_STOP_GRACE=1 BENCH_LOCK_TOKEN="$_kt" sh -c 'sh "$@" & echo "lock-run pid=$!"; wait "$!"; echo "lock-shell-exit $?"' \
		sh "$1/scripts/bench/bench.sh" lock run lk -- sh -c "$_kc" "$_kd/fifo" "$_kd/hold" < /dev/null > "$_kd/fifo" 2>&1 &
	_kp=$!
	exec 7<> "$_kd/hold" # held open until the cleanup (FIX256, sv_reuse)
	# the command's pid, and the line that names its group ("spawned" from
	# the tap), in either order
	_kn= _kq=
	while { [ -z "$_kg" ] || [ -z "$_kn" ] || [ -z "$_kr" ]; } && proc_await '*'; do
		case $PROC_LINE in
		'lock-run pid='*) _kr=${PROC_LINE#*pid=} ;;
		'lock-shell-exit '*) _kx=1; break ;;
		'command pid='*)
			_kg=${PROC_LINE#command pid=}
			_kq=${_kg##* ppid=}
			_kg=${_kg%% *}
			;;
		'spawned '*) _kn=${PROC_LINE##*pgid=} ;;
		esac
	done
	if [ -z "$_kg" ] || [ -z "$_kn" ] || [ -z "$_kr" ]; then
		lk_why="the command did not start (command pid [$_kg], group [$_kn])"
	elif [ "$_kg" != "$_kn" ]; then
		lk_why="the command $_kg does not lead the group $_kn"
	fi
	proc_alone
	if [ -z "$lk_why" ]; then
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
				_kx=1
				lk_why="the lock shell exited ${PROC_LINE#lock-shell-exit } at its supervisor's KILL with no untold note, the command's group running"
				;;
			esac
		done
		[ -n "$lk_why" ] || [ -n "$_kz" ] || lk_why="no line from the lock shell within $PROC_BOUND s of its supervisor's KILL"
		if [ -n "$lk_why" ]; then
			:
		elif ! kill -0 -- "-$_kg" 2> /dev/null; then
			lk_why="the command's group $_kg did not outlive the KILL"
		fi
	fi
	if [ -z "$lk_why" ]; then sv_lockheld "$1"; fi
	if [ -z "$lk_why" ]; then
		kill -s TERM "$_kr" 2> /dev/null
		PROC_BOUND=${3:-16}
		[ -z "${LK_SAY:-}" ] || echo at-wait >&4
		if proc_await 'lock-shell-exit *'; then
			_kx=1
			lk_why="a TERM to the lock run ended it (${PROC_LINE#lock-shell-exit }) while the command ran"
		fi
		PROC_BOUND=60
		sv_lockheld "$1"
	fi
	# the command ends; the lock shell then frees the lock
	echo go >&7
	if [ -z "$lk_why" ]; then
		if proc_await command-ended; then _kg=; else lk_why="the command did not end"; fi
	fi
	if [ -z "$lk_why" ]; then
		if ! proc_await 'lock-shell-exit *'; then
			lk_why="the lock shell did not exit once the command's group was empty"
		elif _kx=1; [ "$PROC_LINE" != 'lock-shell-exit 125' ]; then
			lk_why="the lock shell exited ${PROC_LINE#lock-shell-exit }, not 125, after its supervisor's KILL"
		fi
	fi
	if [ -z "$lk_why" ]; then
		_ks=0
		env TMPDIR="$_kd/tmp" BENCH_STATE="$_kd/state" BENCH_LOCK_WAIT=20 sh "$1/scripts/bench/bench.sh" lock run --needs exclusive lk3 -- true > "$_kd/lk3" 2>&1 || _ks=$?
		[ "$_ks" -eq 0 ] || lk_why="a lock run after the command ended exited $_ks, not 0 ($(tr '\n' '|' < "$_kd/lk3" | cut -c1-300))"
		_kl=$(env BENCH_STATE="$_kd/state" sh "$1/scripts/bench/bench.sh" lock status 2>&1)
		[ "$_kl" = lock=free ] || lk_why="${lk_why:+$lk_why; }the lock was not free after that run: $_kl"
	fi
	# end of file: everything the case started has ended, and nothing is left
	# to signal
	if ! proc_eof; then
		lk_why=${lk_why:-"something held the FIFO $PROC_BOUND s after the command ended"}
		lk_end
	fi
	wait "$_kp" 2> /dev/null
	exec 7>&-
	_kg= _kr= _kx= _kp=
	proc_close
	PROC_BOUND=$_kb
}
# sv_lockheld <root>: in sv_lockkill, while the command runs: the lock is
# held, and a second exclusive call does not start
sv_lockheld() {
	_kl=$(env BENCH_STATE="$_kd/state" sh "$1/scripts/bench/bench.sh" lock status 2>&1)
	case $_kl in
	lock=held*' alive=yes'*) ;;
	*) lk_why="${lk_why:+$lk_why; }the lock was taken as gone while the command's group ran: $_kl" ;;
	esac
	# (lock status's child= is the lock shell since TASK258 slice 3b-2,
	# no longer the supervisor this case KILLs)
	_ks=0
	env TMPDIR="$_kd/tmp" BENCH_STATE="$_kd/state" BENCH_LOCK_WAIT=1 sh "$1/scripts/bench/bench.sh" lock run --needs exclusive lk2 -- true > /dev/null 2>&1 || _ks=$?
	[ "$_ks" -eq 75 ] || lk_why="${lk_why:+$lk_why; }a second lock run exited $_ks while the command ran, not 75"
}
sv_lockkill "$here" sv
if [ -n "$lk_why" ]; then
	echo "$me: FAIL: lock kill sv: $lk_why"
	fails="$fails lock-kill-sv"
else
	echo "$me: ok   lock kill sv: a KILL of the supervisor alone keeps the lock while the command's group runs (75); the lock shell says so, then exits 125 and the lock is free"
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
# the same through lock run's other call, and a mutant for each call that
# drops --self-stop: the grant then KILLs the lock shell at its --grace
sv_lockkill "$here" held
if [ -n "$lk_why" ]; then
	echo "$me: FAIL: lock kill held: $lk_why"
	fails="$fails lock-kill-held"
else
	echo "$me: ok   lock kill held: the same for a lock run with a token nobody holds: a TERM leaves the lock held"
fi
# (fields apart by ^: the mode, and the text after --self-stop)
for _km in 'sv^ --events 9' 'held^ -- sh'; do
	_kmm=${_km%%^*} _kma=${_km#*^}
	_kmt='	'
	[ "$_kmm" = sv ] || _kmt='		'
	_kmo="--self-stop \\
	$_kmt--label \"\$_ru_label\"$_kma"
	if sv_stage "$W/stage-self-stop-$_kmm" scripts/bench/core/lock.sh "$_kmo" "${_kmo#--self-stop }"; then
		sv_lockkill "$W/stage-self-stop-$_kmm" "$_kmm" 60
		case $lk_why in
		'a TERM to the lock run ended it'*) echo "$me: mutant self-stop-$_kmm: refused by lock kill $_kmm ($lk_why)" ;;
		*)
			echo "$me: FAIL: mutant self-stop-$_kmm passed the lock kill $_kmm case: ${lk_why:-held}"
			fails="$fails self-stop-$_kmm"
			;;
		esac
	elif [ -z "$sv_skip" ]; then
		echo "$me: FAIL: mutant self-stop-$_kmm does not apply"
		fails="$fails self-stop-$_kmm"
	fi
done
# A stop of the check during that wait leaves nothing of the case (TASK371).
# The case runs in a subshell with the check's lk_end as its trap; fd 4, the
# write end of a FIFO, goes to all it starts, so end of file says that all of
# it has ended.
mkfifo "$W/lk-stop" || exit 1
_sb=$PROC_BOUND
PROC_BOUND=60
proc_open "$W/lk-stop"
(
	exec 4> "$W/lk-stop" 5>&- 6<&-
	trap 'lk_end; exit 143' TERM
	LK_SAY=1
	sv_lockkill "$here" sv
) > /dev/null 2>&1 &
_sp=$!
_sw=
if ! proc_await at-wait; then
	_sw="the case did not reach its wait"
else
	proc_alone
	kill -s TERM "$_sp" 2> /dev/null
	proc_eof || _sw="something of the case still ran $PROC_BOUND s after a TERM during its wait"
fi
wait "$_sp" 2> /dev/null
proc_close
PROC_BOUND=$_sb
if [ -n "$_sw" ]; then
	echo "$me: FAIL: lock kill stopped: $_sw"
	fails="$fails lock-kill-stopped"
else
	echo "$me: ok   lock kill stopped: a TERM during the wait leaves nothing of the case running"
fi
# No command starts beside one that a KILLed hold left running (FIX425,
# docs/runbook/FIX425.md). The command of every hold records its process
# group before it starts (bench.sh lock command), and the lock shell of a
# later lock run waits, within its BENCH_LOCK_WAIT, while a group that an
# earlier hold recorded has a member (bench_lock_left). The start is lock
# kill sv's: the command says its pid on the FIFO and reads a second FIFO, so
# it runs until the case writes there.
# sv_lockleft <root> <mode> sets lk_why (empty: it held):
#   grant  the lock run (the grant) alone is KILLed: its watcher ends the
#          lock shell and the supervisor, and the command runs on
#   shell  the supervisor alone is KILLed, as in lock kill sv, and then the
#          lock shell, once it says that it keeps the lock (its record wait;
#          #1119): the grant frees the units, and the command runs on
# Either way the lock run exits 137 with the command's group alive. Then a
# lock run with BENCH_LOCK_WAIT=0 must exit 75 and name the group, with its
# command not started; and a second one says "waiting for the lock ... while
# process group <id> still runs" on the FIFO, where the case reads it (an
# event, no timed wait), sees the group alive and only then lets the first
# command end: "command-ended" must come before the second's
# "second-started", and the second exits 0. A second lock run that starts
# its command first says so on the same FIFO, so both verdicts are lines.
# Last, lock status: lock=free alone after grant (the second lock shell
# removed the ended command's record and its directory), and after shell
# also the stale= line of the untold record, with untold=none.
sv_lockleft() {
	_kd=$W/sv-ll-$2-$(basename "$1")
	lk_why=
	rm -rf "${_kd:?}"
	mkdir -p "${_kd:?}/tmp" "${_kd:?}/state" && mkfifo "${_kd:?}/fifo" "${_kd:?}/hold" || { lk_why="cannot set up the case"; return 1; }
	_kb=$PROC_BOUND
	PROC_BOUND=60
	proc_open "$_kd/fifo"
	_kc='echo "command pid=$$ ppid=$PPID" >> "$0"; read x < "$1"; echo command-ended >> "$0"'
	env TMPDIR="$_kd/tmp" BENCH_STATE="$_kd/state" BENCH_BOUNDED_TAP="$_kd/fifo" BENCH_STOP_GRACE=1 sh -c 'sh "$@" & echo "lock-run pid=$!"; wait "$!"; echo "lock-shell-exit $?"' \
		sh "$1/scripts/bench/bench.sh" lock run ll -- sh -c "$_kc" "$_kd/fifo" "$_kd/hold" < /dev/null > "$_kd/fifo" 2>&1 &
	_kp=$!
	exec 7<> "$_kd/hold" # held open until the cleanup (FIX256, sv_reuse)
	_kn= _kq= _k2=
	while { [ -z "$_kg" ] || [ -z "$_kn" ] || [ -z "$_kr" ]; } && proc_await '*'; do
		case $PROC_LINE in
		'lock-run pid='*) _kr=${PROC_LINE#*pid=} ;;
		'lock-shell-exit '*) _kx=1; break ;;
		'command pid='*)
			_kg=${PROC_LINE#command pid=}
			_kq=${_kg##* ppid=}
			_kg=${_kg%% *}
			;;
		'spawned '*) _kn=${PROC_LINE##*pgid=} ;;
		esac
	done
	if [ -z "$_kg" ] || [ -z "$_kn" ] || [ -z "$_kr" ]; then
		lk_why="the command did not start (command pid [$_kg], group [$_kn])"
	elif [ "$_kg" != "$_kn" ]; then
		lk_why="the command $_kg does not lead the group $_kn"
	fi
	proc_alone
	if [ -z "$lk_why" ] && [ "$2" = shell ]; then
		# the lock shell, lock status's child=; then the supervisor, the
		# command's parent, is KILLed, and the lock shell at its record wait
		_kh=$(env BENCH_STATE="$_kd/state" sh "$1/scripts/bench/bench.sh" lock status 2>&1 | sed -n 's/^lock=held .* child=\([0-9][0-9]*\) .*/\1/p')
		case $_kh:$_kq in
		*[!0-9:]* | :* | *: | 0* | 1:* | *:0* | *:1) lk_why="lock status named no lock shell, or the command no parent: [$_kh] [$_kq]" ;;
		*) kill -s KILL "$_kq" 2> /dev/null ;;
		esac
		_kz=
		while [ -z "$lk_why" ] && proc_await '*'; do
			case $PROC_LINE in
			'bench: keeping the lock while recorded pid '*)
				_kz=1
				break
				;;
			'lock-shell-exit '*)
				_kx=1
				lk_why="the lock run exited ${PROC_LINE#lock-shell-exit } at its supervisor's KILL with no record wait"
				;;
			esac
		done
		[ -n "$lk_why" ] || [ -n "$_kz" ] || lk_why="the lock shell did not reach its record wait within $PROC_BOUND s of its supervisor's KILL"
		[ -n "$lk_why" ] || kill -s KILL "$_kh" 2> /dev/null
	elif [ -z "$lk_why" ]; then
		kill -s KILL "$_kr" 2> /dev/null
	fi
	if [ -z "$lk_why" ]; then
		if ! proc_await 'lock-shell-exit *'; then
			lk_why="the lock run did not exit within $PROC_BOUND s of the KILL"
		elif _kx=1; [ "$PROC_LINE" != 'lock-shell-exit 137' ]; then
			lk_why="the lock run exited ${PROC_LINE#lock-shell-exit }, not 137, at the KILL"
		elif ! kill -0 -- "-$_kg" 2> /dev/null; then
			lk_why="the command's group $_kg did not outlive the KILL"
		fi
	fi
	# one try: 75, the group named, and its command not started
	if [ -z "$lk_why" ]; then
		_ks=0
		env TMPDIR="$_kd/tmp" BENCH_STATE="$_kd/state" BENCH_LOCK_WAIT=0 sh "$1/scripts/bench/bench.sh" lock run ll2 -- sh -c 'echo started > "$0"' "$_kd/ll2-ran" < /dev/null > "$_kd/ll2" 2>&1 || _ks=$?
		if [ "$_ks" -ne 75 ] || [ -e "$_kd/ll2-ran" ]; then
			lk_why="a lock run with no wait exited $_ks, not 75, while the group $_kg of the KILLed hold ran$([ ! -e "$_kd/ll2-ran" ] || echo ', and ran its command beside it')"
		elif ! grep -q "^bench: process group $_kg, which an earlier hold recorded, still runs after 0 s; giving up\$" "$_kd/ll2"; then
			lk_why="the lock run that gave up (75) did not name the group $_kg: $(tr '\n' '|' < "$_kd/ll2" | cut -c1-300)"
		fi
	fi
	# the handshake: the second lock run's own waiting line
	if [ -z "$lk_why" ]; then
		env TMPDIR="$_kd/tmp" BENCH_STATE="$_kd/state" BENCH_LOCK_WAIT=300 sh -c 'st=0; sh "$@" || st=$?; echo "second-exit $st"' \
			sh "$1/scripts/bench/bench.sh" lock run ll3 -- sh -c 'echo second-started >> "$0"' "$_kd/fifo" < /dev/null > "$_kd/fifo" 2>&1 &
		_k2=$!
		_kz=
		while [ -z "$lk_why" ] && proc_await '*'; do
			case $PROC_LINE in
			'bench: waiting for the lock '*" while process group $_kg still runs, "*)
				_kz=1
				break
				;;
			second-started) lk_why="a second lock run started its command while the group $_kg of the KILLed hold ran" ;;
			'second-exit '*) lk_why="a second lock run exited ${PROC_LINE#second-exit } while the group $_kg of the KILLed hold ran" ;;
			esac
		done
		[ -n "$lk_why" ] || [ -n "$_kz" ] || lk_why="no waiting line from the second lock run within $PROC_BOUND s"
		[ -n "$lk_why" ] || kill -0 -- "-$_kg" 2> /dev/null || lk_why="the group $_kg was gone at the second lock run's waiting line"
	fi
	# the first command ends; only then may the second's start
	echo go >&7
	_ko= _kz=
	while [ -n "$_k2" ] && [ -z "$_kz" ] && proc_await '*'; do
		case $PROC_LINE in
		command-ended) _kg= _ko=1 ;;
		second-started) [ -n "$_ko" ] || lk_why=${lk_why:-"the second lock run started its command before the first's had ended"} ;;
		'second-exit '*)
			_kz=1
			[ "$PROC_LINE" = 'second-exit 0' ] || lk_why=${lk_why:-"the second lock run exited ${PROC_LINE#second-exit }, not 0, once the group was gone"}
			;;
		esac
	done
	if [ -n "$_k2" ] && [ -z "$_kz" ]; then lk_why=${lk_why:-"the second lock run did not end once the first command had ended"}; fi
	# the second lock shell removed what the KILLed hold left of its command:
	# after grant nothing is left to show; after shell the untold record
	# stays for a person, with no command that may still run
	if [ -z "$lk_why" ]; then
		_kl=$(env BENCH_STATE="$_kd/state" sh "$1/scripts/bench/bench.sh" lock status 2>&1)
		case $2:$_kl in
		grant:lock=free) ;;
		shell:"lock=free
stale="*" untold=none rm -rf '"*) ;;
		*) lk_why="lock status after the second lock run: $(printf '%s' "$_kl" | tr '\n' '|')" ;;
		esac
	fi
	# end of file: everything the case started has ended
	if ! proc_eof; then
		lk_why=${lk_why:-"something held the FIFO $PROC_BOUND s after the command ended"}
		lk_end
	fi
	wait "$_kp" 2> /dev/null
	exec 7>&-
	if [ -n "$_k2" ]; then wait "$_k2" 2> /dev/null; fi
	_kg= _kr= _kx= _kp=
	proc_close
	PROC_BOUND=$_kb
}
for _lm in grant shell; do
	sv_lockleft "$here" "$_lm"
	if [ -n "$lk_why" ]; then
		echo "$me: FAIL: lock left $_lm: $lk_why"
		fails="$fails lock-left-$_lm"
	elif [ "$_lm" = grant ]; then
		echo "$me: ok   lock left grant: after a KILL of the grant alone, a lock run waits for the command's recorded group (75 with no wait) and starts its command only once the group is gone"
	else
		echo "$me: ok   lock left shell: after a KILL of the lock shell in its record wait, a lock run waits for the recorded group (75 with no wait) and starts its command only once the group is gone"
	fi
done
# the mutant: the lock shell no longer looks for an earlier hold's live
# group, so the next lock run reclaims the dead holder and runs beside it
if sv_stage "$W/stage-left-unread" scripts/bench/core/lock.sh '	if bench_lock_left; then
		bench_note "waiting' '	if false; then
		bench_note "waiting'; then
	for _lm in grant shell; do
		sv_lockleft "$W/stage-left-unread" "$_lm"
		case $lk_why in
		'a lock run with no wait exited 0, not 75, while the group '*', and ran its command beside it') echo "$me: mutant left-unread: refused by lock left $_lm ($lk_why)" ;;
		*)
			echo "$me: FAIL: mutant left-unread passed the lock left $_lm case: ${lk_why:-held}"
			fails="$fails left-unread-$_lm"
			;;
		esac
	done
elif [ -z "$sv_skip" ]; then
	echo "$me: FAIL: mutant left-unread does not apply"
	fails="$fails left-unread"
fi
# The two orders that a KILL can leave between the wrapper of the KILLed
# hold's command ("bench.sh lock command", which has not started the command
# yet) and the next lock shell (FIX425, review round 1). Nothing is KILLed
# and nothing waits: each order is put by hand in a state of the case's own.
# sv_leftorder <root> <mode> sets lk_why (empty: it held):
#   listed  the next lock shell's bench_lock_left finds only the wrapper's
#           temporary file, and the wrapper renames it into place while that
#           lock shell checks (a stand-in ls does the rename once it has
#           listed): the record must stay, since only the names that were
#           listed before the check are removed
#   holder  the next lock shell has taken <state>/lock first, so its holder
#           file is another hold's: lock command exits 70, its command is not
#           started and its record is gone; the same with no holder at all
#           (a token that names no hold); with its own token in the holder
#           file it starts the command (0)
sv_leftorder() {
	_kd=$W/sv-lo-$2-$(basename "$1")
	lk_why=
	rm -rf "${_kd:?}"
	mkdir -p "${_kd:?}/tmp" "${_kd:?}/state/held/aaaaaaaaaaaaaaaa" || { lk_why="cannot set up the case"; return 1; }
	if [ "$2" = listed ]; then
		printf 'pid=4000000\nstart=-\nwritten=1\ntoken=aaaaaaaaaaaaaaaa\ngroup=4000000\n' > "$_kd/state/held/aaaaaaaaaaaaaaaa/cmd.tmp.abcdef"
		_ks=0
		env TMPDIR="$_kd/tmp" BENCH_STATE="$_kd/state" sh -c 'BENCH_ROOT=$1/scripts/bench
. "$BENCH_ROOT/core/common.sh"
. "$BENCH_ROOT/core/lock.sh"
ls() {
	command ls "$@" || return
	if [ -f "$BENCH_STATE/held/aaaaaaaaaaaaaaaa/cmd.tmp.abcdef" ]; then
		mv "$BENCH_STATE/held/aaaaaaaaaaaaaaaa/cmd.tmp.abcdef" "$BENCH_STATE/held/aaaaaaaaaaaaaaaa/cmd.4000000"
		echo renamed >> "$BENCH_STATE/order"
	fi
}
bench_lock_init
BENCH_LOCK_MINE=bbbbbbbbbbbbbbbb
bench_lock_left
echo "left $?" >> "$BENCH_STATE/order"' sh "$1" > "$_kd/out" 2>&1 || _ks=$?
		if [ "$_ks" -ne 0 ] || [ "$(tr '\n' ' ' < "$_kd/state/order" 2> /dev/null)" != 'renamed left 1 ' ]; then
			lk_why="the order was not put (status $_ks: $(tr '\n' ' ' < "$_kd/state/order" 2> /dev/null): $(tr '\n' '|' < "$_kd/out" | cut -c1-200))"
		elif [ ! -f "$_kd/state/held/aaaaaaaaaaaaaaaa/cmd.4000000" ]; then
			lk_why="a record renamed into place after the listing was removed with the names of a second listing"
		fi
		return 0
	fi
	for _kz in other none own; do
		rm -rf "${_kd:?}/state/lock" "${_kd:?}/ran"
		case $_kz in
		other) mkdir "$_kd/state/lock" && printf 'label=x\npid=1\nchild=1\nstart=x\ntoken=bbbbbbbbbbbbbbbb\n' > "$_kd/state/lock/holder" ;;
		own) mkdir "$_kd/state/lock" && printf 'label=x\npid=1\nchild=1\nstart=x\ntoken=aaaaaaaaaaaaaaaa\n' > "$_kd/state/lock/holder" ;;
		esac
		_ks=0
		env TMPDIR="$_kd/tmp" BENCH_STATE="$_kd/state" BENCH_LOCK_TOKEN=aaaaaaaaaaaaaaaa sh "$1/scripts/bench/bench.sh" lock command -- sh -c 'echo started > "$0"' "$_kd/ran" < /dev/null > "$_kd/out" 2>&1 || _ks=$?
		case $_kz:$_ks in
		own:0)
			[ -e "$_kd/ran" ] || lk_why="lock command under its own holder exited 0 and did not run its command"
			;;
		own:*) lk_why="lock command under its own holder exited $_ks, not 0: $(tr '\n' '|' < "$_kd/out" | cut -c1-200)" ;;
		*)
			if [ "$_ks" -ne 70 ] || [ -e "$_kd/ran" ]; then
				lk_why="lock command exited $_ks, not 70, with the holder of <state>/lock not its own ($_kz)$([ ! -e "$_kd/ran" ] || echo ', and ran its command')"
			elif [ -d "$_kd/state/held/aaaaaaaaaaaaaaaa" ]; then
				lk_why="lock command left its record behind at its 70 ($_kz)"
			fi
			;;
		esac
		[ -z "$lk_why" ] || break
	done
	rm -rf "${_kd:?}/state/lock"
}
for _lm in listed holder; do
	sv_leftorder "$here" "$_lm"
	if [ -n "$lk_why" ]; then
		echo "$me: FAIL: lock left $_lm: $lk_why"
		fails="$fails lock-left-$_lm"
	elif [ "$_lm" = listed ]; then
		echo "$me: ok   lock left listed: a command's record that is renamed into place while the next lock shell checks the listed names stays"
	else
		echo "$me: ok   lock left holder: lock command starts its command only while the holder in <state>/lock is its own hold's (70 otherwise, and with no holder)"
	fi
done
# their mutants: the names are listed again for the removal, and lock
# command no longer reads the holder
if sv_stage "$W/stage-left-relisted" scripts/bench/core/lock.sh '	for _cg_f in "$@"; do
		if [ -d "$_cg_f" ]' '	for _cg_f in "${BENCH_LOCK_HOLD:?}"/cmd.*; do
		if [ -d "$_cg_f" ]'; then
	sv_leftorder "$W/stage-left-relisted" listed
	case $lk_why in
	'a record renamed into place after the listing was removed '*) echo "$me: mutant left-relisted: refused by lock left listed ($lk_why)" ;;
	*)
		echo "$me: FAIL: mutant left-relisted passed the lock left listed case: ${lk_why:-held}"
		fails="$fails left-relisted"
		;;
	esac
elif [ -z "$sv_skip" ]; then
	echo "$me: FAIL: mutant left-relisted does not apply"
	fails="$fails left-relisted"
fi
if sv_stage "$W/stage-holder-unread" scripts/bench/core/lock.sh '	if [ "$(bench_kv "$_lc_h" token)" != "$BENCH_LOCK_TOKEN" ]; then' '	if false; then'; then
	sv_leftorder "$W/stage-holder-unread" holder
	case $lk_why in
	'lock command exited 0, not 70, with the holder of <state>/lock not its own (other), and ran its command') echo "$me: mutant holder-unread: refused by lock left holder ($lk_why)" ;;
	*)
		echo "$me: FAIL: mutant holder-unread passed the lock left holder case: ${lk_why:-held}"
		fails="$fails holder-unread"
		;;
	esac
elif [ -z "$sv_skip" ]; then
	echo "$me: FAIL: mutant holder-unread does not apply"
	fails="$fails holder-unread"
fi
# The lock shell does not wait for the process group that it was itself
# called from (FIX425 review round 2). The state that a KILL leaves is put
# with no KILL: a holder file in <state>/lock that names a process that has
# exited, with the token of the hold, and the hold's command started through
# "bench.sh lock command" as the leader of a process group of its own (job
# control), so its record cmd.<pgid> is in place and live. Each lock run
# below has BENCH_LOCK_WAIT=0, so none waits: it starts its command or
# exits 75 at once, and says which on the FIFO.
# sv_leftself <root> <mode> sets lk_why (empty: it held):
#   self     the recorded command itself calls lock run: 0, its command ran
#   child    a child of the recorded command, in a process group of its
#            own, calls lock run: 0 (the ancestry, not the caller's group)
#   outside  a process that is no descendant of the recorded command (this
#            check's shell) calls lock run with the dead hold's token in
#            BENCH_LOCK_TOKEN: 75, its command not started, the group named
#            (an inherited token is no key)
#   two      the recorded command writes a second dead holder and starts a
#            second hold's command the same way, inside itself; that one
#            calls lock run: 0, though two recorded groups are live
sv_leftself() {
	_kd=$W/sv-ls-$2-$(basename "$1")
	lk_why=
	rm -rf "${_kd:?}"
	mkdir -p "${_kd:?}/tmp" "${_kd:?}/state/lock" && mkfifo "${_kd:?}/fifo" "${_kd:?}/hold" || { lk_why="cannot set up the case"; return 1; }
	_kq=$(sh -c 'echo $$')
	printf 'label=dead\npid=%s\nchild=%s\nstart=x\ntoken=aaaaaaaaaaaaaaaa\n' "$_kq" "$_kq" > "$_kd/state/lock/holder"
	_kb=$PROC_BOUND
	PROC_BOUND=60
	proc_open "$_kd/fifo"
	_ki='st=0; sh "$1/scripts/bench/bench.sh" lock run in -- sh -c "echo inner-ran >> \"\$0\"" "$0" > "$2/in" 2>&1 || st=$?; echo "inner-exit $st" >> "$0"'
	case $2 in
	self) _kc='echo "command pid=$$" >> "$0"; '"$_ki" ;;
	child) _kc='echo "command pid=$$" >> "$0"; set -m; ( '"$_ki"' ) & wait "$!"' ;;
	outside) _kc='echo "command pid=$$" >> "$0"; read x < "$3"' ;;
	two) _kc='printf "label=dead\npid=%s\nchild=%s\nstart=x\ntoken=bbbbbbbbbbbbbbbb\n" "$4" "$4" > "$2/state/lock/holder"; set -m; BENCH_LOCK_TOKEN=bbbbbbbbbbbbbbbb sh "$1/scripts/bench/bench.sh" lock command -- sh -c '\''echo "command pid=$$" >> "$0"; '"$_ki"\'' "$0" "$1" "$2" & wait "$!"' ;;
	esac
	set -m
	env TMPDIR="$_kd/tmp" BENCH_STATE="$_kd/state" BENCH_LOCK_TOKEN=aaaaaaaaaaaaaaaa BENCH_LOCK_WAIT=0 BENCH_STOP_GRACE=1 \
		sh "$1/scripts/bench/bench.sh" lock command -- sh -c "$_kc" "$_kd/fifo" "$1" "$_kd" "$_kd/hold" "$_kq" < /dev/null > "$_kd/fifo" 2>&1 &
	_kp=$!
	set +m
	_kg=$_kp _kx=1
	exec 7<> "$_kd/hold"
	_kn=
	if proc_await 'command pid=*'; then _kn=${PROC_LINE#command pid=}; else lk_why="the recorded command did not start: $(tr '\n' '|' < "$_kd/state/lock/holder" | cut -c1-120)"; fi
	proc_alone
	if [ -n "$lk_why" ]; then
		:
	elif [ "$2" = outside ]; then
		_ks=0
		env TMPDIR="$_kd/tmp" BENCH_STATE="$_kd/state" BENCH_LOCK_TOKEN=aaaaaaaaaaaaaaaa BENCH_LOCK_WAIT=0 sh "$1/scripts/bench/bench.sh" lock run out -- sh -c 'echo started > "$0"' "$_kd/ran" < /dev/null > "$_kd/in" 2>&1 || _ks=$?
		if [ "$_ks" -ne 75 ] || [ -e "$_kd/ran" ]; then
			lk_why="a lock run from outside the recorded group, with the dead hold's token, exited $_ks, not 75$([ ! -e "$_kd/ran" ] || echo ', and ran its command beside it')"
		elif ! grep -q "^bench: process group $_kn, which an earlier hold recorded, still runs after 0 s; giving up\$" "$_kd/in"; then
			lk_why="the lock run that gave up (75) did not name the group $_kn: $(tr '\n' '|' < "$_kd/in" | cut -c1-300)"
		fi
	else
		_ko= _kz=
		while proc_await '*'; do
			case $PROC_LINE in
			inner-ran) _ko=1 ;;
			'inner-exit '*)
				_kz=${PROC_LINE#inner-exit }
				break
				;;
			esac
		done
		if [ "$_kz" != 0 ] || [ -z "$_ko" ]; then
			lk_why="a lock run called from the recorded group ($2) exited ${_kz:-with no line}, not 0, or did not run its command: $(tr '\n' '|' < "$_kd/in" 2> /dev/null | cut -c1-300)"
		fi
	fi
	echo go >&7
	if ! proc_eof; then
		lk_why=${lk_why:-"something held the FIFO $PROC_BOUND s after the case let the command end"}
		lk_end
	fi
	wait "$_kp" 2> /dev/null
	exec 7>&-
	_kg= _kr= _kx= _kp=
	proc_close
	PROC_BOUND=$_kb
}
for _lm in self child outside two; do
	sv_leftself "$here" "$_lm"
	if [ -n "$lk_why" ]; then
		echo "$me: FAIL: lock left $_lm: $lk_why"
		fails="$fails lock-left-$_lm"
	else
		case $_lm in
		self) echo "$me: ok   lock left self: the command of a dead hold that calls lock run does not wait for its own process group (0)" ;;
		child) echo "$me: ok   lock left child: nor does its child in a process group of its own (0)" ;;
		outside) echo "$me: ok   lock left outside: a caller outside that group waits for it though it carries the dead hold's token (75)" ;;
		two) echo "$me: ok   lock left two: the command of a dead hold inside another dead hold's command waits for neither group (0)" ;;
		esac
	fi
done
# the mutants, one for each half of the key (the group of an ancestor, of
# any ancestor and of nothing else) and one with no key
if sv_stage "$W/stage-anc-unread" scripts/bench/core/lock.sh '				case " $BENCH_LOCK_ANC " in *" $_lf_i "*) continue ;; esac' '				:'; then
	sv_leftself "$W/stage-anc-unread" self
	case $lk_why in
	'a lock run called from the recorded group (self) exited 75, not 0, '*) echo "$me: mutant anc-unread: refused by lock left self ($(printf '%s' "$lk_why" | cut -c1-80))" ;;
	*)
		echo "$me: FAIL: mutant anc-unread passed the lock left self case: ${lk_why:-held}"
		fails="$fails anc-unread"
		;;
	esac
elif [ -z "$sv_skip" ]; then
	echo "$me: FAIL: mutant anc-unread does not apply"
	fails="$fails anc-unread"
fi
if sv_stage "$W/stage-anc-parent-only" scripts/bench/core/lock.sh '				p = pp[p]' '				p = 1'; then
	sv_leftself "$W/stage-anc-parent-only" child
	case $lk_why in
	'a lock run called from the recorded group (child) exited 75, not 0, '*) echo "$me: mutant anc-parent-only: refused by lock left child ($(printf '%s' "$lk_why" | cut -c1-80))" ;;
	*)
		echo "$me: FAIL: mutant anc-parent-only passed the lock left child case: ${lk_why:-held}"
		fails="$fails anc-parent-only"
		;;
	esac
elif [ -z "$sv_skip" ]; then
	echo "$me: FAIL: mutant anc-parent-only does not apply"
	fails="$fails anc-parent-only"
fi
if sv_stage "$W/stage-anc-any-group" scripts/bench/core/lock.sh '		{ pp[$1] = $2; pg[$1] = $3 }' '		{ pp[$1] = $2; pg[$1] = $3; out = out " " $3 }'; then
	sv_leftself "$W/stage-anc-any-group" outside
	case $lk_why in
	"a lock run from outside the recorded group, with the dead hold's token, exited 0, not 75, and ran its command beside it") echo "$me: mutant anc-any-group: refused by lock left outside ($lk_why)" ;;
	*)
		echo "$me: FAIL: mutant anc-any-group passed the lock left outside case: ${lk_why:-held}"
		fails="$fails anc-any-group"
		;;
	esac
elif [ -z "$sv_skip" ]; then
	echo "$me: FAIL: mutant anc-any-group does not apply"
	fails="$fails anc-any-group"
fi
# What the lock removes and reads in <state>/held is its own (FIX425 review
# round 2, security N2 and N3). Nothing runs on: each is one call on a state
# of the case's own.
# sv_leftown <root> <mode> sets lk_why (empty: it held):
#   names   beside an ended command's record and a temporary file of its
#           writer, a file cmd.c in a dead hold's directory: bench_lock_left
#           removes the first two and leaves cmd.c, and lock status then
#           shows the directory (stale=)
#   link    <state>/held is a link to a directory: lock run exits 70, runs
#           nothing and removes nothing there
#   recdir  a directory stands under the name of the record that lock
#           command is about to write (made by the process that then becomes
#           it): 70, the command not started, nothing left in that directory
#   holdlink  the hold's own records directory is a link to a directory:
#           lock command exits 70, the command not started, no record
#           behind the link
sv_leftown() {
	_kd=$W/sv-lw-$2-$(basename "$1")
	lk_why=
	rm -rf "${_kd:?}"
	mkdir -p "${_kd:?}/tmp" "${_kd:?}/state/held/aaaaaaaaaaaaaaaa" "${_kd:?}/real/aaaaaaaaaaaaaaaa" || { lk_why="cannot set up the case"; return 1; }
	_ks=0
	case $2 in
	names)
		_kh=$_kd/state/held/aaaaaaaaaaaaaaaa
		printf 'pid=4000000\nstart=-\nwritten=1\ntoken=aaaaaaaaaaaaaaaa\ngroup=4000000\n' > "$_kh/cmd.4000000"
		: > "$_kh/cmd.tmp.abcdef"
		: > "$_kh/cmd.c"
		env TMPDIR="$_kd/tmp" BENCH_STATE="$_kd/state" sh -c 'BENCH_ROOT=$1/scripts/bench
. "$BENCH_ROOT/core/common.sh"
. "$BENCH_ROOT/core/lock.sh"
bench_lock_init
BENCH_LOCK_MINE=bbbbbbbbbbbbbbbb
bench_lock_left
echo "left $?" > "$BENCH_STATE/order"' sh "$1" > "$_kd/out" 2>&1 || _ks=$?
		_kl=$(env BENCH_STATE="$_kd/state" sh "$1/scripts/bench/bench.sh" lock status 2>&1)
		if [ "$_ks" -ne 0 ] || [ "$(cat "$_kd/state/order" 2> /dev/null)" != 'left 1' ]; then
			lk_why="bench_lock_left did not run to its end (status $_ks): $(tr '\n' '|' < "$_kd/out" | cut -c1-200)"
		elif [ ! -f "$_kh/cmd.c" ]; then
			lk_why="a file that is no record of the lock's (cmd.c) was removed from a records directory"
		elif [ -e "$_kh/cmd.4000000" ] || [ -e "$_kh/cmd.tmp.abcdef" ]; then
			lk_why="an ended command's record, or its writer's temporary file, was not removed"
		else
			case $_kl in
			"lock=free
stale=aaaaaaaaaaaaaaaa untold=none rm -rf '"*) ;;
			*) lk_why="lock status does not show the directory that keeps cmd.c: $(printf '%s' "$_kl" | tr '\n' '|')" ;;
			esac
		fi
		;;
	link)
		rm -rf "${_kd:?}/state/held"
		: > "$_kd/real/aaaaaaaaaaaaaaaa/cmd.4000000"
		ln -s "$_kd/real" "$_kd/state/held" || { lk_why="cannot set up the case"; return 1; }
		env TMPDIR="$_kd/tmp" BENCH_STATE="$_kd/state" BENCH_LOCK_WAIT=0 sh "$1/scripts/bench/bench.sh" lock run x -- sh -c 'echo started > "$0"' "$_kd/ran" < /dev/null > "$_kd/out" 2>&1 || _ks=$?
		if [ "$_ks" -ne 70 ] || [ -e "$_kd/ran" ]; then
			lk_why="a lock run on a state whose held is a link exited $_ks, not 70$([ ! -e "$_kd/ran" ] || echo ', and ran its command')"
		elif [ ! -f "$_kd/real/aaaaaaaaaaaaaaaa/cmd.4000000" ]; then
			lk_why="a file behind the link was removed"
		fi
		;;
	recdir)
		mkdir "$_kd/state/lock" && printf 'label=x\npid=1\nchild=1\nstart=x\ntoken=aaaaaaaaaaaaaaaa\n' > "$_kd/state/lock/holder"
		env TMPDIR="$_kd/tmp" BENCH_STATE="$_kd/state" BENCH_LOCK_TOKEN=aaaaaaaaaaaaaaaa sh -c 'mkdir "$1/state/held/aaaaaaaaaaaaaaaa/cmd.$$" && echo "$$" > "$1/pid" && exec sh "$2/scripts/bench/bench.sh" lock command -- sh -c "echo started > \"\$0\"" "$1/ran"' sh "$_kd" "$1" < /dev/null > "$_kd/out" 2>&1 || _ks=$?
		_kq=$(cat "$_kd/pid" 2> /dev/null)
		if [ "$_ks" -ne 70 ] || [ -e "$_kd/ran" ]; then
			lk_why="lock command exited $_ks, not 70, with a directory in the place of its record$([ ! -e "$_kd/ran" ] || echo ', and ran its command with no record')"
		elif [ -n "$(ls "$_kd/state/held/aaaaaaaaaaaaaaaa/cmd.$_kq" 2>&1)" ]; then
			lk_why="lock command left a file in the directory that stood in the place of its record"
		fi
		rm -rf "${_kd:?}/state/lock"
		;;
	holdlink)
		rmdir "$_kd/state/held/aaaaaaaaaaaaaaaa" && ln -s "$_kd/real/aaaaaaaaaaaaaaaa" "$_kd/state/held/aaaaaaaaaaaaaaaa" || { lk_why="cannot set up the case"; return 1; }
		mkdir "$_kd/state/lock" && printf 'label=x\npid=1\nchild=1\nstart=x\ntoken=aaaaaaaaaaaaaaaa\n' > "$_kd/state/lock/holder"
		env TMPDIR="$_kd/tmp" BENCH_STATE="$_kd/state" BENCH_LOCK_TOKEN=aaaaaaaaaaaaaaaa sh "$1/scripts/bench/bench.sh" lock command -- sh -c 'echo started > "$0"' "$_kd/ran" < /dev/null > "$_kd/out" 2>&1 || _ks=$?
		if [ "$_ks" -ne 70 ] || [ -e "$_kd/ran" ]; then
			lk_why="lock command exited $_ks, not 70, with its records directory a link$([ ! -e "$_kd/ran" ] || echo ', and ran its command')"
		elif [ -n "$(ls "$_kd/real/aaaaaaaaaaaaaaaa")" ]; then
			lk_why="lock command left a file behind the link"
		fi
		rm -rf "${_kd:?}/state/lock"
		;;
	esac
}
for _lm in names link recdir holdlink; do
	sv_leftown "$here" "$_lm"
	if [ -n "$lk_why" ]; then
		echo "$me: FAIL: lock left $_lm: $lk_why"
		fails="$fails lock-left-$_lm"
	else
		case $_lm in
		names) echo "$me: ok   lock left names: only an ended command's record and its writer's temporary file are removed from a records directory" ;;
		link) echo "$me: ok   lock left link: a records directory that is a link is refused (70), and nothing behind it is removed" ;;
		recdir) echo "$me: ok   lock left recdir: lock command starts nothing when a directory stands in the place of its record (70)" ;;
		holdlink) echo "$me: ok   lock left holdlink: lock command starts nothing when its hold's records directory is a link (70)" ;;
		esac
	fi
done
if sv_stage "$W/stage-hold-link" scripts/bench/core/lock.sh '		[ ! -h "${BENCH_LOCK_HOLD:?}" ]; then' '		:; then'; then
	sv_leftown "$W/stage-hold-link" holdlink
	case $lk_why in
	'lock command exited 0, not 70, with its records directory a link, and ran its command') echo "$me: mutant hold-link: refused by lock left holdlink ($lk_why)" ;;
	*)
		echo "$me: FAIL: mutant hold-link passed the lock left holdlink case: ${lk_why:-held}"
		fails="$fails hold-link"
		;;
	esac
elif [ -z "$sv_skip" ]; then
	echo "$me: FAIL: mutant hold-link does not apply"
	fails="$fails hold-link"
fi
if sv_stage "$W/stage-names-any" scripts/bench/core/lock.sh '	set -- "${BENCH_LOCK_HOLD:?}"/cmd.[0-9]* "${BENCH_LOCK_HOLD:?}"/cmd.tmp.*' '	set -- "${BENCH_LOCK_HOLD:?}"/cmd.*'; then
	sv_leftown "$W/stage-names-any" names
	case $lk_why in
	'a file that is no record of the lock'*) echo "$me: mutant names-any: refused by lock left names ($lk_why)" ;;
	*)
		echo "$me: FAIL: mutant names-any passed the lock left names case: ${lk_why:-held}"
		fails="$fails names-any"
		;;
	esac
elif [ -z "$sv_skip" ]; then
	echo "$me: FAIL: mutant names-any does not apply"
	fails="$fails names-any"
fi
if sv_stage "$W/stage-held-link" scripts/bench/core/lock.sh '	[ ! -h "${BENCH_LOCK_HELD:?}" ] || bench_die 70' '	[ ! -h "${BENCH_LOCK_HELD:?}" ] || : 70'; then
	sv_leftown "$W/stage-held-link" link
	case $lk_why in
	'a lock run on a state whose held is a link exited 0, not 70, and ran its command') echo "$me: mutant held-link: refused by lock left link ($lk_why)" ;;
	*)
		echo "$me: FAIL: mutant held-link passed the lock left link case: ${lk_why:-held}"
		fails="$fails held-link"
		;;
	esac
elif [ -z "$sv_skip" ]; then
	echo "$me: FAIL: mutant held-link does not apply"
	fails="$fails held-link"
fi
if sv_stage "$W/stage-record-untyped" scripts/bench/core/lock.sh '		[ ! -f "${BENCH_LOCK_HOLD:?}/cmd.$$" ] || [ -h "${BENCH_LOCK_HOLD:?}/cmd.$$" ]; then' '		false; then'; then
	sv_leftown "$W/stage-record-untyped" recdir
	case $lk_why in
	'lock command exited 0, not 70, with a directory in the place of its record, and ran its command with no record') echo "$me: mutant record-untyped: refused by lock left recdir ($lk_why)" ;;
	*)
		echo "$me: FAIL: mutant record-untyped passed the lock left recdir case: ${lk_why:-held}"
		fails="$fails record-untyped"
		;;
	esac
elif [ -z "$sv_skip" ]; then
	echo "$me: FAIL: mutant record-untyped does not apply"
	fails="$fails record-untyped"
fi
# The release that keeps the lock for a recorded command ends only when a
# read of the record says that the command is gone (FIX329,
# docs/runbook/FIX329.md).
# The start is lock kill sv's: the supervisor alone is KILLed, and the lock
# shell records the command's group. In hand and awk nothing is KILLed: the
# command writes a hand record (under its supervisor's pid, as a 126 with no
# group named does) and ends. Then one event is put at one point, by
# stand-ins first on the lock run's PATH; the cat says "record-read" at each
# read of a record, before it reads:
#   term    the lock shell gets TERM while the release's first read is held
#           (FIFO gate)
#   read    that first read fails, as a cat that is killed or cannot run does
#   stderr  the lock run's standard error has no reader from before the KILL
#   hand    every sed fails from that read on (the keep note quotes a hand
#           record's path with one)
#   awk     every awk that reads a record's pid=, hand= or group= fails from
#           that read on
#   unreadable  the record cannot be read from that first read on (mode 000)
#   unlisted    nor can its directory be listed (mode 000 on that)
#   fork    a fork fails in the lock shell before that read (a staged copy
#           makes it: no stand-in is there to fail)
# In hand, awk, unreadable and unlisted nothing tells that the command is
# gone, so lock status names the record after the command's end too, and the
# lock is free once a person has acted.
# The lock shell's next line is the verdict, not a time: a second
# "record-read" (it waits on), or its exit (the lock is free while the
# record says that the command may run).
# sv_lockkeep <root> <mode> sets lp_why (empty: it held).
mkdir -p "$W/keepshim" || exit 1
cat > "$W/keepshim/cat" << 'EOF'
#!/bin/sh
case ${1:-} in
*/untold.[0-9]*)
	first=
	if mkdir "$KEEP_DIR/first" 2> /dev/null; then first=1; fi
	echo record-read >> "$KEEP_DIR/fifo"
	case $first$KEEP_MODE in
	1term) read x < "$KEEP_DIR/gate" ;;
	1read) exit 1 ;;
	1unreadable) chmod 000 "$1" ;;
	1unlisted) chmod 000 "${1%/*}" ;;
	esac
	;;
esac
exec /bin/cat "$@"
EOF
cat > "$W/keepshim/ls" << 'EOF'
#!/bin/sh
case $KEEP_MODE${1:-} in
unlisted*/held/*) if [ -d "$KEEP_DIR/first" ]; then echo record-read >> "$KEEP_DIR/fifo"; fi ;;
esac
exec /bin/ls "$@"
EOF
printf '#!/bin/sh\nif [ "$KEEP_MODE" = hand ] && [ -d "$KEEP_DIR/first" ]; then exit 1; fi\nexec %s "$@"\n' "$(command -v sed)" > "$W/keepshim/sed" || exit 1
printf '#!/bin/sh\nif [ "$KEEP_MODE" = awk ] && [ -d "$KEEP_DIR/first" ]; then for a; do case $a in k=pid= | k=hand= | k=group=) exit 1 ;; esac; done; fi\nexec %s "$@"\n' "$(command -v awk)" > "$W/keepshim/awk" || exit 1
chmod 700 "$W/keepshim/cat" "$W/keepshim/ls" "$W/keepshim/sed" "$W/keepshim/awk" || exit 1
# lp_next: the lock shell's next "record-read" or its exit, in PROC_LINE
lp_next() {
	while proc_await '*'; do
		case $PROC_LINE in record-read | 'lock-shell-exit '*) return 0 ;; esac
	done
	return 1
}
# lp_named <root> <mode> [runs]: lock status (its lines in _pl, | between
# them) shows the lock held and names the record _pr, with its way out where
# a person must act; "runs": the command's group still has a member, so an
# unreadable record's removal is held back
lp_named() {
	_pl=$(env BENCH_STATE="$_pd/state" sh "$1/scripts/bench/bench.sh" lock status 2>&1 | tr '\n' '|')
	case $2 in
	hand | awk) _pn=" untold=$_pr hand=$_pr|hand=$_pr rm -f '" ;;
	unreadable) if [ -n "${3:-}" ]; then _pn=" untold=$_pr|unread=$_pr runs|"; else _pn=" untold=$_pr|unread=$_pr rm -f '"; fi ;;
	unlisted) _pn=" untold=unlisted|" ;;
	*) _pn=" untold=$_pr|" ;;
	esac
	case $_pl in lock=held*"$_pn"*) return 0 ;; esac
	return 1
}
sv_lockkeep() {
	_pd=$W/sv-lp-$2-$(basename "$1")
	lp_why=
	rm -rf "${_pd:?}"
	mkdir -p "${_pd:?}/tmp" "${_pd:?}/state" && mkfifo "${_pd:?}/fifo" "${_pd:?}/hold" "${_pd:?}/gate" "${_pd:?}/err" || return 1
	_pb=$PROC_BOUND
	PROC_BOUND=$PROC_HANG
	proc_open "$_pd/fifo"
	exec 3> "$_pd/fifo" 4<> "$_pd/gate" 7<> "$_pd/hold" 8<> "$_pd/err"
	_pe=$_pd/fifo
	[ "$2" != stderr ] || _pe=$_pd/err
	_pc=
	case $2 in hand | awk) _pc='. "$2/scripts/bench/core/common.sh"; . "$2/scripts/bench/core/lock.sh"; bench_lock_record "$PPID" hand; ' ;; esac
	# SIGPIPE is set to its default, whatever this check's caller left it at:
	# where it is ignored, the note-in-shell mutant's failed write ends nothing
	python3 -I -c 'import os, signal, sys; signal.signal(signal.SIGPIPE, signal.SIG_DFL); os.execvp(sys.argv[1], sys.argv[1:])' \
		env PATH="$W/keepshim:$PATH" KEEP_DIR="$_pd" KEEP_MODE="$2" TMPDIR="$_pd/tmp" BENCH_STATE="$_pd/state" BENCH_BOUNDED_TAP="$_pd/fifo" sh -c 'sh "$@"; echo "lock-shell-exit $?"' \
		sh "$1/scripts/bench/bench.sh" lock run lp -- sh -c "$_pc"'echo "command pid=$$ ppid=$PPID" >> "$0"; read x < "$1"; echo command-ended >> "$0"' "$_pd/fifo" "$_pd/hold" "$1" \
		< /dev/null >&3 2> "$_pe" 3>&- 4>&- 5>&- 6<&- 7>&- 8>&- &
	_pp=$!
	proc_launched
	exec 8>&-
	_pg= _pn= _pq=
	while { [ -z "$_pg" ] || [ -z "$_pn" ]; } && proc_await '*'; do
		case $PROC_LINE in
		'command pid='*)
			_pg=${PROC_LINE#command pid=}
			_pq=${_pg##* ppid=}
			_pg=${_pg%% *}
			;;
		'spawned '*) _pn=${PROC_LINE##*pgid=} ;;
		esac
	done
	# the lock shell: the supervisor's parent, child= in lock status
	_ps=$(env BENCH_STATE="$_pd/state" sh "$1/scripts/bench/bench.sh" lock status 2>&1 | sed -n 's/^lock=held .* child=\([0-9][0-9]*\) .*/\1/p')
	for _pl in "$_pg" "$_pq" "$_ps"; do
		case $_pl in
		'' | 0* | 1 | *[!0-9]*) lp_why="the lock run did not start (command [$_pg], its supervisor [$_pq], the lock shell [$_ps])" ;;
		esac
	done
	# the record's id, the lock run's exit, and what its end would be
	_pr=$_pg _px=125 _pw="the lock was freed while the command's group ran"
	case $2 in
	hand | awk) _pr=$_pq _px=0 _pw="the lock was freed while a hand record was there" ;;
	fork) _px=128 ;; # bash's own status for it
	esac
	if [ -z "$lp_why" ]; then
		case $2 in
		hand | awk) echo go >&7 ;;
		*) kill -s KILL "$_pq" ;;
		esac
		if ! lp_next; then
			lp_why="the lock shell neither read the record nor exited"
		elif [ "$PROC_LINE" = record-read ]; then
			if [ "$2" = term ]; then
				kill -s TERM "$_ps"
				echo go >&4
			fi
			lp_next || lp_why="the lock shell neither read the record again nor exited"
		fi
	fi
	if [ -z "$lp_why" ]; then
		_pz=
		lp_named "$1" "$2" runs || _pz=1
		if [ "$_pr" = "$_pg" ] && ! kill -0 -- "-$_pg" 2> /dev/null; then
			lp_why="the command's group $_pg did not outlive the KILL of its supervisor"
		else
			case $PROC_LINE/$_pl in
			record-read/lock=held*) [ -z "$_pz" ] || lp_why="the lock is held, but lock status does not name the record as it should: $_pl" ;;
			*) lp_why="$_pw: $PROC_LINE; $_pl" ;;
			esac
		fi
	fi
	# the command ends; the lock shell then frees the lock and exits
	echo go >&7
	case $2 in
	hand | awk | unreadable | unlisted)
		if [ -z "$lp_why" ]; then
			while lp_next && [ "$PROC_LINE" = record-read ] && kill -0 -- "-$_pg" 2> /dev/null; do :; done
			if ! lp_named "$1" "$2" || [ "$PROC_LINE" != record-read ]; then
				lp_why="the lock was not kept, with its record named, until a person acted: $PROC_LINE; $_pl"
			fi
		fi
		# the way out: a listing again (the group is gone then), or no record
		chmod 700 "${_pd:?}"/state/held/* 2> /dev/null
		[ "$2" = unlisted ] || rm -f "${_pd:?}"/state/held/*/"untold.$_pr"
		;;
	esac
	# a failed case leaves nothing that waits: no record and no held read
	if [ -n "$lp_why" ]; then
		rm -f "${_pd:?}"/state/held/*/untold.[0-9]*
		echo go >&4
	fi
	if [ -z "$lp_why" ]; then
		if ! proc_await 'lock-shell-exit *'; then
			lp_why="the lock shell did not exit once nothing kept the lock"
		elif [ "$PROC_LINE" != "lock-shell-exit $_px" ]; then
			lp_why="the lock shell exited ${PROC_LINE#lock-shell-exit }, not $_px"
		fi
	fi
	if ! proc_eof; then
		lp_why=${lp_why:-"something held the FIFO after the command ended"}
		# the grant, by the pid lock status gives: its watcher KILLs the
		# lock shell's group
		_pl=$(env BENCH_STATE="$_pd/state" sh "$1/scripts/bench/bench.sh" lock status 2>&1 | sed -n 's/^lock=held .* pid=\([0-9][0-9]*\) .*/\1/p')
		case $_pl in '' | 0* | 1 | *[!0-9]*) ;; *) kill -s KILL "$_pl" 2> /dev/null ;; esac
		kill -s KILL "$_pp" 2> /dev/null
	fi
	case $_pg in '' | 0* | 1 | *[!0-9]*) ;; *) kill -s KILL -- "-$_pg" 2> /dev/null ;; esac
	wait "$_pp" 2> /dev/null
	exec 4>&- 7>&-
	proc_close
	PROC_BOUND=$_pb
	if [ -z "$lp_why" ]; then
		_pl=$(env BENCH_STATE="$_pd/state" sh "$1/scripts/bench/bench.sh" lock status 2>&1)
		[ "$_pl" = lock=free ] || lp_why="the lock was not freed once nothing kept it: $_pl"
	fi
}
for _lpm in term read stderr hand awk unreadable unlisted; do
	# root reads a file, and lists a directory, of any mode
	case $_lpm in unreadable | unlisted) [ "$(id -u)" -ne 0 ] || continue ;; esac
	sv_lockkeep "$here" "$_lpm"
	if [ -n "$lp_why" ]; then
		echo "$me: FAIL: lock keep $_lpm: $lp_why"
		fails="$fails lock-keep-$_lpm"
		continue
	fi
	case $_lpm in
	term | read | stderr) echo "$me: ok   lock keep $_lpm: the lock is kept until a read of the record says the group is gone" ;;
	*) echo "$me: ok   lock keep $_lpm: lock status names what keeps the lock, and the lock is kept until a person acts" ;;
	esac
done
# the mutants, one per rule: the release as it was, the hold given up before
# the wait and no signal ignored; the release left to the EXIT trap (with a
# point there to hold it at, since a signal's exit in that trap skips the
# release); a command that fails ends the release; a failed read taken for a
# command that is gone; a record's keys read by an awk that may fail; a
# directory that cannot be listed taken for an empty one; the removal of a
# record that cannot be read offered while its group runs; a note written by
# the shell itself, which its failed write ends or spoils
for _lm in \
	"term^release-signal-late^scripts/bench/core/lock.sh^	trap '' INT TERM HUP
	set +e^	BENCH_LOCK_OWNED=
	set +e" \
	'term^release-in-exit-trap^scripts/bench/core/lock.sh^	bench_lock_release
	_ok=1
	exit "$_lh_st"^	trap "cat x/untold.0 2> /dev/null || :; bench_on_exit" EXIT
	_ok=1
	exit "$_lh_st"' \
	"hand^release-errexit^scripts/bench/core/lock.sh^	trap '' INT TERM HUP
	set +e^	trap '' INT TERM HUP" \
	'read^record-unread-gone^scripts/bench/core/lock.sh^			case $_lu_p in 0* | 1 | *[!0-9]*) continue ;; esac^			continue' \
	'awk^record-by-awk^scripts/bench/core/lock.sh^		bench_lock_kv "$_lu_h" hand^		_kv_v=$(bench_kv "$_lu_h" hand)' \
	'unlisted^unlisted-empty^scripts/bench/core/lock.sh^ || _lu_l=$_lu_x.0^ || _lu_l=' \
	'unreadable^unread-removal-early^scripts/bench/core/lock.sh^				kill -0 -- "-$_ls_y" 2> /dev/null || _ls_m=^				_ls_m=' \
	"stderr^note-in-shell^scripts/bench/core/common.sh^	(printf 'bench: %s\\n' \"\$*\" >&2) || :^	printf 'bench: %s\\n' \"\$*\" >&2 || :"; do
	_lmc=${_lm%%^*} _lmr=${_lm#*^}
	_lmn=${_lmr%%^*} _lmr=${_lmr#*^}
	_lmf=${_lmr%%^*} _lmr=${_lmr#*^}
	# as above: root is refused no read and no listing
	case $_lmc in unreadable | unlisted) [ "$(id -u)" -ne 0 ] || continue ;; esac
	if sv_stage "$W/stage-$_lmn" "$_lmf" "${_lmr%%^*}" "${_lmr#*^}"; then
		sv_lockkeep "$W/stage-$_lmn" "$_lmc"
		# a release that reads the record twice and then ends may still hold
		# the lock when lock status is asked, on a slow host: the next line
		# is then its exit, or, where the mutant's own lock status misreads
		# the record too (unlisted-empty), the record is not named
		case $lp_why in
		"the lock was freed while"* | "the lock is held, but lock status does not name the record"* | "the lock was not kept, with its record named"*) echo "$me: mutant $_lmn: refused by lock keep $_lmc ($lp_why)" ;;
		*)
			echo "$me: FAIL: mutant $_lmn passed the lock keep $_lmc case: ${lp_why:-held}"
			fails="$fails $_lmn"
			;;
		esac
	elif [ -z "$sv_skip" ]; then
		echo "$me: FAIL: mutant $_lmn does not apply"
		fails="$fails $_lmn"
	fi
done
# lock keep fork: a fork that fails ends bash whatever the script says. The
# copy lowers the lock shell's own process limit to 1 before the release's
# first read, and gives it back when the EXIT trap starts the release again.
# Its mutant gives the hold up before the wait, so that release does nothing.
# Both need an edit, so both go with the mutants; root has no such limit.
_lpi='	if [ -z "${_rl_inj:-}" ]; then _rl_inj=1; ulimit -S -u 1; else ulimit -S -u hard; fi
	bench_lock_hold "${BENCH_LOCK_MINE:-}" || :'
if [ "$(id -u)" -ne 0 ]; then
	if sv_stage "$W/stage-fork" scripts/bench/core/lock.sh '	bench_lock_hold "${BENCH_LOCK_MINE:-}" || :' "$_lpi"; then
		nsvmut=$((nsvmut - 1)) # the case, no mutant
		sv_lockkeep "$W/stage-fork" fork
		if [ -n "$lp_why" ]; then
			echo "$me: FAIL: lock keep fork: $lp_why"
			fails="$fails lock-keep-fork"
		else
			echo "$me: ok   lock keep fork: a fork that fails once starts the release again, and the lock is kept"
		fi
	elif [ -z "$sv_skip" ]; then
		echo "$me: FAIL: lock keep fork does not apply"
		fails="$fails lock-keep-fork"
	fi
	if sv_stage "$W/stage-hold-given-up-first" scripts/bench/core/lock.sh '	bench_lock_hold "${BENCH_LOCK_MINE:-}" || :' "	BENCH_LOCK_OWNED=
$_lpi"; then
		sv_lockkeep "$W/stage-hold-given-up-first" fork
		case $lp_why in
		"the lock was freed while"*) echo "$me: mutant hold-given-up-first: refused by lock keep fork ($lp_why)" ;;
		*)
			echo "$me: FAIL: mutant hold-given-up-first passed the lock keep fork case: ${lp_why:-held}"
			fails="$fails hold-given-up-first"
			;;
		esac
	elif [ -z "$sv_skip" ]; then
		echo "$me: FAIL: mutant hold-given-up-first does not apply"
		fails="$fails hold-given-up-first"
	fi
fi
# A record that is read but names no valid id (empty, or no number) is live
# by the id in its name, as one whose read fails (review round 1, security
# N1). 424242 is above every pid, so nothing else can hold it.
# sv_noid <root> sets _nb to what was read as gone (empty: nothing was).
sv_noid() {
	_nb=
	for _nv in '' 'pid=' 'pid=424242 ' 'pid=x' 'group=424242'; do
		_nd=$W/noid-$(basename "$1")
		rm -rf "${_nd:?}"
		mkdir -p "${_nd:?}/held" || return 1
		printf '%s' "$_nv" > "${_nd:?}/held/untold.424242"
		_no=$(sh -c '. "$1/scripts/bench/core/common.sh"; . "$1/scripts/bench/core/lock.sh"
BENCH_LOCK_HOLD=$2/held; r=0; bench_lock_untold_live || r=$?; echo "$r [$BENCH_LOCK_UNTOLD] [$BENCH_LOCK_UNREAD]"' sh "$1" "$_nd" 2>&1)
		[ "$_no" = "0 [424242] [424242]" ] || _nb="${_nb:+$_nb | }[$_nv]: $_no"
	done
}
sv_noid "$here"
if [ -n "$_nb" ]; then
	echo "$me: FAIL: lock record with no id: $_nb"
	fails="$fails lock-record-no-id"
else
	echo "$me: ok   lock record with no id: it is live by the id in its name, and marked as not read"
fi
if [ -d "$W/stage-record-unread-gone" ] && [ -z "$mskip" ]; then
	sv_noid "$W/stage-record-unread-gone"
	if [ -n "$_nb" ]; then
		echo "$me: mutant record-unread-gone: refused by lock record with no id too"
	else
		echo "$me: FAIL: mutant record-unread-gone passed the lock record with no id case"
		fails="$fails record-unread-gone-no-id"
	fi
fi

# An id with a leading zero is no process group (review round 2, security
# N1, correctness N1): kill -0 -- -00 is the caller's own group and
# kill -0 -- -01 is kill(-1, 0), every process. Only a forged record
# holds one, since the supervisor writes %d, but a release that read it
# would keep the lock for ever. Since TASK258 slice 3b-1 only the records
# are read (the release and lock status), so only they are asked here.
# sv_zero <root> <id>: a group record under <id> in a records directory of
# its own; prints "<id>: untold_live=<verdict>; groups=<the kill calls that
# named a group> signals=<the kill calls that sent a signal, not 0>". kill
# is a function there that logs its arguments, then runs the shell's own.
# Its mutant, untold-zero-accepted (the record reader takes 0* as an id),
# fails it: 00 and 007 name a group, and 00 and 01 answer kill -0.
sv_zero() {
	_zd=$W/zero-$(printf '%s' "$2" | tr -c '0-9A-Za-z' _)-$(basename "$1")
	rm -rf "${_zd:?}"
	mkdir -p "${_zd:?}/held" || return 1
	printf 'pid=%s\nstart=-\nwritten=-\ntoken=t\ngroup=%s\n' "$2" "$2" > "${_zd:?}/held/untold.$2"
	sh -c '. "$1/scripts/bench/core/common.sh"; . "$1/scripts/bench/core/lock.sh"
K=$2/kills
kill() { printf "%s\n" "$*" >> "$K"; command kill "$@"; }
BENCH_LOCK_HOLD=$2/held
u=no
if bench_lock_untold_live; then u=yes; fi
: >> "$2/kills"
printf "%s: untold_live=%s; %s\n" "$3" "$u" "$(awk "/-- -/ { g++ } \$1 != \"-0\" { s++ } END { printf \"groups=%d signals=%d\", g, s }" "$2/kills")"' sh "$1" "$_zd" "$2" 2>&1
}
sv_zeros() {
	_zb=
	for _zv in 00 01 007 -1 0 1 x; do
		_zo=$(sv_zero "$1" "$_zv")
		case $_zo in
		"$_zv: untold_live=no; groups=0 signals=0") ;;
		*) _zb="${_zb:+$_zb | }$_zo" ;;
		esac
	done
}
sv_zeros "$here"
if [ -n "$_zb" ]; then
	echo "$me: FAIL: lock zero ids: $_zb"
	fails="$fails lock-zero-ids"
else
	echo "$me: ok   lock zero ids: 00, 01, 007, -1, 0, 1 and x name no group in a record: not live, no kill names a group or sends a signal"
fi
if sv_stage "$W/stage-zero" scripts/bench/core/lock.sh "		'' | 0* | 1 | *[!0-9]*)
			_lu_p=" "		'' | 1 | *[!0-9]*)
			_lu_p="; then
	sv_zeros "$W/stage-zero"
	case $_zb in
	'') echo "$me: FAIL: mutant untold-zero-accepted passed the lock zero ids case"; fails="$fails untold-zero-accepted" ;;
	*) echo "$me: mutant untold-zero-accepted: refused by lock zero ids ($_zb)" ;;
	esac
elif [ -z "$sv_skip" ]; then
	echo "$me: FAIL: mutant untold-zero-accepted does not apply"
	fails="$fails untold-zero-accepted"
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

# 4. the Python helper's probe (scripts/lib/bounded.py, a wrapper of the
# supervisor, TASK225): TERM first to the group on a timeout and on the
# caller's own TERM or INT, KILL after the grace to what ignores TERM, a
# timeout's output kept, an exit and a signal told apart, the supervisor's
# statuses told from the command's own by its events (review round 1, I1),
# a pipe held by an escaped process bounded (I2), and a command whose
# supervisor died untold, with its group, to every caller and as the shell
# tells it (FIX440: lost, callers, table); then its mutants, each
# failing its own case, run on that case alone (run-unbounded hangs up to the
# probe's 60 s bound, grace-stretched takes its 31 s grace, escaped-unbounded
# the holder's own 30 s bound)
yout=$(pyprobe "$here")
printf '%s\n' "$yout" | sed "s/^/$me: pyprobe: /"
yj=$(pyjudge "$yout")
if [ -n "$yj" ]; then
	printf '%s\n' "$yj" | sed "s/^/$me: FAIL: pyprobe: /"
	fails="$fails pyprobe"
fi
pymutant run-unbounded py-timeout '        a += ["--timeout", _secs(timeout)]' '        pass' timeout
pymutant grace-stretched py-ignore '"--grace", _secs(grace)' '"--grace", _secs(grace + 30)' ignore
pymutant partial-unread py-partial '                pipes[fd].extend(data)' '                pass' partial
pymutant signal-unmapped py-kinds '    if st > 128 and st - 128 < signal.NSIG:' '    if False:' kinds
pymutant own124-timeout py-exit124 '    if st == TIMEOUT_STATUS and _said(events, "deadline"):' '    if st == TIMEOUT_STATUS:' exit124
pymutant own126-untold py-exit126 '    if not _said(events, "reaped") and' '    if st == 126 or not _said(events, "reaped") and' exit126
# the status the supervisor gives a forwarded INT, taken as its own
pymutant int-unmapped py-int '    if st > 128 and st - 128 < signal.NSIG:' '    if st > 128 + signal.SIGINT and st - 128 < signal.NSIG:' int
pymutant missing-unraised py-missing '    if st == 125 and not _said(events, "spawned"):' '    if False:' missing
pymutant escaped-unbounded py-escaped '                    end = time.monotonic() + AFTER_KILL' '                    end = None' escaped
# the caller's TERM left at its default: the supervisor's parent watch still
# stops the group, but the process ends at once, past its finally blocks
# (review round 2, I1)
pymutant caller-term-unhandled py-caller-TERM '                old[s] = signal.signal(s, _raise_exit)' '                pass' caller-TERM
# FIX440: the rule before it (a KILLed supervisor's command is an exit), no
# group named, an Untold that a caller's handler takes, a timeout for a
# command that may still run, Popen's -n for the supervisor's own signal, the
# 0 of a status that Popen lost, and an engine that run_engine ended itself
# counted whatever its supervisor said
pymutant lost-exit py-lost ' and (_said(events, "spawned") or st in (126, 127)):' ' and st == 126:' lost
pymutant group-unnamed py-lost '        if w[:1] == ["spawned"]:' '        if False:' lost
pymutant untold-caught py-callers 'class Untold(SystemExit):' 'class Untold(RuntimeError):' callers
pymutant untold-timeout py-table '    if st == TIMEOUT_STATUS and' '    if st in (TIMEOUT_STATUS, 126) and' table
pymutant supervisor-signal py-table '    st = 128 - rc if rc < 0 else rc' '    st = rc' table
pymutant lost-status py-table '    if rc == 0:' '    if False:' table
pymutant ended-untold py-callers '        r = bounded.result(p)' '        if why:
            return None
        r = bounded.result(p)' callers metalfx-report/mfx.py

if [ -n "$fails" ]; then
	echo "$me: failed:$fails"
	exit 1
fi
if [ -n "$mskip" ]; then
	echo "$me: ok (guard, probe, the supervisor cases, pyprobe; $nskip mutants made and not run: CHECK_BOUNDED_RUN_MUTANTS=0, no file they edit changed)"
	_ok=1
	exit 0
fi
echo "$me: ok (guard, $nmut mutants refused, probe, the supervisor cases and their $nsvmut mutants, pyprobe and its 17 mutants)" && _ok=1
