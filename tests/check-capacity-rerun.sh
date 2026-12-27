#!/bin/sh
# Invariant (PERF9, PERF17): .github/scripts/capacity-rerun.sh re-runs a CI run only
# when every failed or cancelled job of it failed because no hosted runner
# took it (no steps, no runner, the "was not acquired by Runner" annotation
# at path ".github" of level failure), the run had fewer restarts than the
# script's max_restarts and no newer run of its workflow, branch and event
# exists, and then with exactly one call; any other failure, and any doubt,
# is not re-run, on any attempt.
#
#   cases     against a stub gh first on PATH, which serves the API reads
#             from tests/fixtures/capacity-rerun/<case>/ through the
#             script's own --jq filter (jq) and records every call instead
#             of making it:
#               cap1      one capacity job: one "gh run rerun <id> --failed"
#               cap2      two capacity jobs (one failed, one cancelled): one
#                         re-run call
#               step      a job with a failed step: skip
#               mix       a capacity job and a job with steps: skip
#               ran       a job that ran on a runner, was cancelled and
#                         carries the marker (as ::error:: can write it, at
#                         path .github and elsewhere): skip
#               elsewhere the marker at another path or level only: skip
#               noann     a failed job without the annotation: skip
#               superseded a newer run of the branch and event: skip (and
#                         the branch "feature/x" reaches the URL as
#                         feature%2Fx)
#               emptyruns the runs listing is empty (it lacks the run
#                         itself): skip
#               badbranch a branch name outside [A-Za-z0-9._/-]: skip, with
#                         no runs read
#               runner    a failed job with no steps but a runner: skip
#               queued    a job with no conclusion, no steps, no runner: skip
#               timedout  a capacity job and a timed_out job that has steps
#                         and a runner (gh run rerun --failed re-runs it): skip
#               nofailed  no failed or cancelled job: skip
#               apifail   the jobs cannot be read: skip
#             cap1, cap2, step, mix, ran, noann and apifail run at the first,
#             the second and the last allowed attempt; the others at the
#             first. Each prints one line with the run id, the attempt, the
#             decision and the reason, and appends it to
#             $GITHUB_STEP_SUMMARY; a run id that is not digits only is
#             refused (status 2) with no gh call;
#   earlier   at attempt 2 the one unsuccessful job was lost, and the same job
#             failed on a runner in attempt 1, before somebody started the
#             run again: a re-run call. Only the latest result of a job
#             counts, by choice (docs/runbook/PERF17.md). The stub serves the
#             older failure to whoever asks for all attempts or for that one;
#   limit     cap1 one attempt after the last allowed one, and far above it:
#             skip, and the line names the limit;
#   race      somebody else starts the run again while the script reads:
#             skip, no re-run call; at the moment of its call, which GitHub
#             refuses: skip, status 0; a call refused with no newer attempt:
#             status 1;
#   unread    cap1 at attempt 2, and one read of the API fails: the run, the
#             annotations, the newer runs, or the second look at the attempt.
#             The stub prints the good answer and then fails, so only the
#             read's status tells: skip, no re-run call (the jobs: apifail);
#   workflow  .github/workflows/ci-capacity-rerun.yml names the workflow of
#             .github/workflows/macos.yml and has no condition on the
#             attempt; its header says the script's limit, which is from 6 to
#             50 (GitHub's own);
#   mutants   copies of the script with the runner clause or the conclusion
#             clause of the job test removed, or with the runner and step test, the
#             annotation test, both (re-run any failure), or the own-id test of the listing removed,
#             or the job filter narrowed back to failure and cancelled, must
#             each fail a case. So must (PERF17) a copy that acts on the first
#             attempt only, one with no limit, one whose limit is one lower or
#             one higher, one that does not look at the attempt again before
#             the call or after a refused one, and one that leaves the attempt
#             out of its line, one that reads the jobs of all attempts, and four
#             that each ignore the failure of one read of "unread".
#
# Every write stays under one mktemp -d directory, removed on exit.
# Needs sh, jq, grep, sed, cmp and mktemp (no network, no real gh).
# Usage: tests/check-capacity-rerun.sh
set -eu
CDPATH='' cd "$(dirname "$0")/.."
export LC_ALL=C
me=check-capacity-rerun
script=$PWD/.github/scripts/capacity-rerun.sh
wf=.github/workflows/ci-capacity-rerun.yml
fix=$PWD/tests/fixtures/capacity-rerun
for f in "$script" "$wf" "$fix"; do
	[ -e "$f" ] || { echo "$me: missing $f" >&2; exit 1; }
done
command -v jq > /dev/null 2>&1 || { echo "$me: jq is needed to apply the script's --jq filters" >&2; exit 1; }
tmp=$(mktemp -d "${TMPDIR:-/tmp}/capacity-rerun-check.XXXXXX")
chmod 700 "${tmp:?}"
_ok=0
trap 'rm -rf "${tmp:?}"; [ "${_ok:-}" = 1 ] || exit 1' EXIT
trap 'exit 1' HUP INT TERM
unset GITHUB_STEP_SUMMARY

fails=0
bad()
{
	echo "$me: $*" >&2
	fails=$((fails + 1))
}

# ── stub gh ─────────────────────────────────────────────────────────────
mkdir "${tmp:?}/bin"
cat > "${tmp:?}/bin/gh" << 'EOF'
#!/bin/sh
printf '%s\n' "$*" >> "$GHLOG"
# answer FILTER FILE READ: the answer, then a failure when READ is the one
# that has to fail (FAIL).
answer()
{
	jq -r "$1" "$2" || exit 1
	[ "$3" != "$FAIL" ] || { echo "gh: HTTP 502: Bad Gateway" >&2; exit 1; }
	exit 0
}
case $1 in
api)
	shift
	url= filter=
	while [ $# -gt 0 ]; do
		case $1 in
		--jq) filter=$2; shift 2 ;;
		--paginate) shift ;;
		*) url=$1; shift ;;
		esac
	done
	case $url in
	repos/o/r/actions/runs/*/attempts/*/jobs*)
		f=jobs.json
		if [ -f "$FIX/jobs-all.json" ]; then
			# One attempt's jobs, out of the listing of all.
			n=${url#*/attempts/}
			jq ".jobs |= map(select(.run_attempt == ${n%%/*}))" "$FIX/jobs-all.json" | jq -r "$filter"
			exit
		fi
		;;
	repos/o/r/actions/runs/*/jobs\?*)
		f=jobs.json
		case $url in
		*filter=all*) [ ! -f "$FIX/jobs-all.json" ] || f=jobs-all.json ;;
		esac
		;;
	repos/o/r/actions/runs/*) f=run.json ;;
	repos/o/r/actions/workflows/*/runs\?*) f=runs.json ;;
	repos/o/r/check-runs/*/annotations\?*)
		j=${url#repos/o/r/check-runs/}
		f=annotations-${j%%/*}.json
		;;
	*) echo "gh: unexpected api path" >&2; exit 1 ;;
	esac
	[ -f "$FIX/$f" ] || { echo "gh: HTTP 404: Not Found" >&2; exit 1; }
	if [ "$f" = run.json ]; then
		# The run is at attempt ATT, and one further once somebody else
		# started it: after the first read (RACE=read), or when the
		# script's own call was made (RACE=call).
		n=$ATT
		read=run
		[ "$(grep -c '^api repos/o/r/actions/runs/[0-9]* ' "$GHLOG")" -gt 1 ] && read=look
		case $RACE in
		read) [ "$read" = look ] && n=$((n + 1)) ;;
		call) grep -q '^run rerun' "$GHLOG" && n=$((n + 1)) ;;
		esac
		answer ".run_attempt = $n | $filter" "$FIX/$f" "$read"
	fi
	answer "$filter" "$FIX/$f" "${f%%[-.]*}"
	;;
run)
	[ "$2" = rerun ] || exit 1
	case $RACE in
	call | refused) echo "gh: the run cannot be started again" >&2; exit 1 ;;
	esac
	;;
*) exit 1 ;;
esac
EOF
chmod +x "${tmp:?}/bin/gh"

# The limit, read from the script: attempt $max is the last one that it may
# start again.
max=$(sed -n 's/^max_restarts=\([0-9][0-9]*\)$/\1/p' "$script")
case $max in
'' | *[!0-9]*) echo "$me: no single max_restarts=N in $script" >&2; exit 1 ;;
esac
{ [ "$max" -ge 6 ] && [ "$max" -le 50 ]; } || bad "limit: max_restarts is $max, want 6 to 50"

# run SCRIPT CASE ID: run the script against the case's fixtures, the run at
# attempt $att, with $race and the failing read $fail (see the stub); sets rc,
# out (stdout), log (the gh calls) and sum (the step summary).
att=1
race=none
fail=none
run()
{
	: > "${tmp:?}/log"
	: > "${tmp:?}/sum"
	rc=0
	PATH="$tmp/bin:$PATH" GHLOG="$tmp/log" FIX="$fix/$2" GH_REPO=o/r \
		ATT="$att" RACE="$race" FAIL="$fail" \
		GITHUB_STEP_SUMMARY="$tmp/sum" TMPDIR="$tmp" \
		sh "$1" "$3" > "${tmp:?}/out" 2> "${tmp:?}/err" || rc=$?
	out=$(cat "$tmp/out")
	log=$(cat "$tmp/log")
	sum=$(cat "$tmp/sum")
}

# reruns: the number of "run rerun <id> --failed" calls in the last run.
reruns()
{
	grep -c "^run rerun $1 --failed\$" "$tmp/log" || true
}

# expect SCRIPT CASE DECISION REASON [ATTEMPT]: the case's line (which says
# ATTEMPT, $att if absent), status and re-runs.
expect()
{
	id=48612686288
	run "$1" "$2" "$id"
	want="capacity-rerun: run $id attempt ${5:-$att}: $3: $4"
	[ "$rc" -eq 0 ] || bad "$2 at attempt $att: status $rc, want 0"
	[ "$out" = "$want" ] || bad "$2 at attempt $att: printed '$out', want '$want'"
	[ "$sum" = "$want" ] || bad "$2 at attempt $att: step summary '$sum', want '$want'"
	n=$(reruns "$id")
	case $3 in
	rerun) [ "$n" -eq 1 ] || bad "$2 at attempt $att: $n re-run calls, want 1" ;;
	*) [ "$n" -eq 0 ] || bad "$2 at attempt $att: $n re-run calls, want 0" ;;
	esac
	grep -q '^run' "$tmp/log" && [ "$n" -eq 0 ] && bad "$2 at attempt $att: a gh run call without a re-run decision"
	return 0
}

# cases SCRIPT: every case against SCRIPT.
cases()
{
	race=none
	fail=none
	for att in 1 2 "$max"; do
		expect "$1" cap1 rerun "1 job(s) not acquired by a hosted runner, no steps; restart $att of $max"
		expect "$1" cap2 rerun "2 job(s) not acquired by a hosted runner, no steps; restart $att of $max"
		expect "$1" step skip "job 31 got a runner or has steps"
		expect "$1" mix skip "job 42 got a runner or has steps"
		expect "$1" ran skip "job 71 got a runner or has steps"
		expect "$1" noann skip "job 51 failed without the runner annotation"
		expect "$1" apifail skip "the jobs could not be read"
	done
	for att in $((max + 1)) $((max + 30)); do
		expect "$1" cap1 skip "the limit of $max restarts is reached"
	done
	att=2
	expect "$1" earlier rerun "1 job(s) not acquired by a hosted runner, no steps; restart 2 of $max"
	race=read
	expect "$1" cap1 skip "the run is now at attempt 3"
	race=call
	run "$1" cap1 48612686288
	[ "$rc" -eq 0 ] || bad "race at the call: status $rc, want 0"
	[ "$out" = "capacity-rerun: run 48612686288 attempt 2: skip: somebody else started attempt 3" ] ||
		bad "race at the call: printed '$out'"
	race=refused
	run "$1" cap1 48612686288
	[ "$rc" -eq 1 ] || bad "refused call: status $rc, want 1"
	[ "$out" = "capacity-rerun: run 48612686288 attempt 2: skip: gh run rerun failed" ] ||
		bad "refused call: printed '$out'"
	race=none
	fail=run
	expect "$1" cap1 skip "the run could not be read" unknown
	fail=annotations
	expect "$1" cap1 skip "job 11: its annotations could not be read"
	fail=runs
	expect "$1" cap1 skip "the newer runs could not be read"
	fail=look
	expect "$1" cap1 skip "the run is now at attempt unknown"
	fail=none
	att=1
	expect "$1" elsewhere skip "job 81 failed without the runner annotation"
	expect "$1" superseded skip "superseded by run 48612686300"
	grep -Fq '/workflows/7001/runs?branch=feature%2Fx&event=pull_request&' "$tmp/log" ||
		bad "superseded: the branch did not reach the URL encoded: $log"
	expect "$1" emptyruns skip "the run is not in its workflow's listing"
	expect "$1" badbranch skip "the run's branch name is refused"
	grep -q '/workflows/' "$tmp/log" && bad "badbranch: the runs were read: $log"
	expect "$1" runner skip "job 101 got a runner or has steps"
	expect "$1" queued skip "job 102 got a runner or has steps"
	expect "$1" timedout skip "job 92 got a runner or has steps"
	expect "$1" nofailed skip "no failed or cancelled job"
	for id in 12a -1 '' '1;x' ' 1' 0x10; do
		run "$1" cap1 "$id"
		[ "$rc" -eq 2 ] || bad "run id '$id': status $rc, want 2 (refused)"
		[ -z "$log" ] || bad "run id '$id': gh was called: $log"
		grep -q 'refused' "$tmp/err" || bad "run id '$id': no refusal message"
	done
}

cases "$script"

# ── workflow ────────────────────────────────────────────────────────────
name=$(sed -n 's/^name: //p' .github/workflows/macos.yml)
grep -Fxq "    workflows: [$name]" "$wf" || bad "workflow: $wf does not name '$name' of macos.yml"
grep -q '^[^#]*run_attempt' "$wf" && bad "workflow: $wf has a condition on the attempt; the script holds the limit"
grep -Eq "^#.* at most $max times " "$wf" || bad "limit: the header of $wf does not say 'at most $max times'"
grep -q 'pull_request_target' "$wf" && bad "workflow: $wf runs on pull_request_target"

# ── mutants ─────────────────────────────────────────────────────────────
step_test='if \[ "$acq" != none \] || \[ -n "$rest" \]; then'
ann_test='if ! grep -Fq "$marker" "$tmp\/ann"; then'
# grep -F sees the text without sed's escapes.
step_plain='if [ "$acq" != none ] || [ -n "$rest" ]; then'
ann_plain='if ! grep -Fq "$marker" "$tmp/ann"; then'
# mutant_sed NAME PLAIN PATTERN [PLAIN PATTERN]: SCRIPT with each test
# (PLAIN, found exactly once; PATTERN, its sed form) made "if false" must
# fail a case.
mutant_sed()
{
	m=$1
	shift
	cp "$script" "${tmp:?}/m.sh"
	while [ $# -gt 0 ]; do
		c=$(grep -cF -- "$1" "$tmp/m.sh" || true)
		[ "$c" -eq 1 ] || { bad "mutant $m: '$1' found $c times, want 1"; return 0; }
		sed "s/$2/if false; then/" "$tmp/m.sh" > "$tmp/m2.sh"
		mv "$tmp/m2.sh" "$tmp/m.sh"
		shift 2
	done
	cmp -s "$script" "$tmp/m.sh" && { bad "mutant $m: no change made"; return 0; }
	before=$fails
	cases "$tmp/m.sh" 2> /dev/null
	if [ "$fails" -eq "$before" ]; then
		bad "mutant $m: not caught"
	else
		fails=$before
		echo "$me: mutant $m caught"
	fi
}
own_test='if [ "$seen" != 1 ]; then'
own_pat='if \[ "$seen" != 1 \]; then'
mutant_sed no-own-id-test "$own_test" "$own_pat"
mutant_sed no-runner-step-test "$step_plain" "$step_test"
mutant_sed no-annotation-test "$ann_plain" "$ann_test"
# narrow-filter: the job filter sees only failure and cancelled.
c=$(grep -cF 'select((.conclusion // "") as $c | $c != "success" and $c != "skipped" and $c != "neutral")' "$script" || true)
[ "$c" -eq 1 ] || bad "mutant narrow-filter: filter found $c times, want 1"
sed 's/select((.conclusion \/\/ "") as $c | $c != "success" and $c != "skipped" and $c != "neutral")/select(.conclusion == "failure" or .conclusion == "cancelled")/' "$script" > "${tmp:?}/n.sh"
cmp -s "$script" "$tmp/n.sh" && bad "mutant narrow-filter: no change made"
before=$fails
cases "$tmp/n.sh" 2> /dev/null
if [ "$fails" -eq "$before" ]; then
	bad "mutant narrow-filter: not caught"
else
	fails=$before
	echo "$me: mutant narrow-filter caught"
fi
# The job test of jobs_jq: each clause removed must fail a case.
mutant_sed_jq()
{
	m=$1
	cp "$script" "${tmp:?}/m.sh"
	c=$(grep -cF -- "$2" "$tmp/m.sh" || true)
	[ "$c" -eq 1 ] || { bad "mutant $m: '$2' found $c times, want 1"; return 0; }
	sed "s/$3/$4/" "$tmp/m.sh" > "$tmp/m2.sh"
	mv "$tmp/m2.sh" "$tmp/m.sh"
	cmp -s "$script" "$tmp/m.sh" && { bad "mutant $m: no change made"; return 0; }
	before=$fails
	cases "$tmp/m.sh" 2> /dev/null
	if [ "$fails" -eq "$before" ]; then
		bad "mutant $m: not caught"
	else
		fails=$before
		echo "$me: mutant $m caught"
	fi
}
mutant_sed_jq no-runner-clause ' and (.runner_id // 0) == 0 and (.runner_name // "") == ""' \
	' and (.runner_id \/\/ 0) == 0 and (.runner_name \/\/ "") == ""' ''
mutant_sed_jq no-conclusion-clause '(.conclusion // "") != "" and ((.steps' \
	'(.conclusion \/\/ "") != "" and ((.steps' '((.steps'
# PERF17: the limit, the second looks at the attempt, the log line.
limit_plain='if ! [ "$attempt" -le "$max_restarts" ]; then'
limit_pat='if ! \[ "$attempt" -le "$max_restarts" \]; then'
mutant_sed no-limit "$limit_plain" "$limit_pat"
mutant_sed_jq first-attempt-only "$limit_plain" "$limit_pat" 'if [ "$attempt" -ne 1 ]; then'
mutant_sed_jq limit-one-lower "$limit_plain" "$limit_pat" 'if ! [ "$attempt" -lt "$max_restarts" ]; then'
mutant_sed_jq limit-one-higher "$limit_plain" "$limit_pat" 'if ! [ "$attempt" -le $((max_restarts + 1)) ]; then'
mutant_sed no-second-look 'if [ "$now" != "$attempt" ]; then' 'if \[ "$now" != "$attempt" \]; then'
mutant_sed no-look-after-refusal 'if [ "${now:-0}" -gt "$attempt" ]; then' \
	'if \[ "${now:-0}" -gt "$attempt" \]; then'
mutant_sed_jq no-attempt-in-line 'line="$me: run $id attempt $attempt: ' \
	'line="$me: run $id attempt $attempt: ' 'line="$me: run $id: '
mutant_sed_jq all-attempts 'jobs?filter=latest&' 'jobs?filter=latest&' 'jobs?filter=all\&'
# The status of each read ignored ("! gh ... && false" is never true).
mutant_sed_jq unread-run '> "$tmp/run" < /dev/null; then' '> "$tmp\/run" < \/dev\/null; then' \
	'> "$tmp\/run" < \/dev\/null \&\& false; then'
mutant_sed_jq unread-annotations '> "$tmp/ann" < /dev/null; then' '> "$tmp\/ann" < \/dev\/null; then' \
	'> "$tmp\/ann" < \/dev\/null \&\& false; then'
mutant_sed_jq unread-runs '> "$tmp/runs" < /dev/null; then' '> "$tmp\/runs" < \/dev\/null; then' \
	'> "$tmp\/runs" < \/dev\/null \&\& false; then'
mutant_sed_jq unread-look '--jq .run_attempt < /dev/null' '--jq .run_attempt < \/dev\/null' \
	'--jq .run_attempt < \/dev\/null || :'
mutant_sed rerun-any-failure "$step_plain" "$step_test" "$ann_plain" "$ann_test"

if [ "$fails" -ne 0 ]; then
	echo "$me: $fails failure(s)" >&2
	exit 1
fi
echo "$me: ok"
_ok=1
