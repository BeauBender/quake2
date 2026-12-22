#!/bin/sh
# Invariant (PERF9): .github/scripts/capacity-rerun.sh re-runs a CI run only
# when every failed or cancelled job of it failed because no hosted runner
# took it (no steps, no runner, the "was not acquired by Runner" annotation
# at path ".github" of level failure), the run is still at attempt 1 and no
# newer run of its workflow, branch and event exists, and then exactly
# once; any other failure, and any doubt, is not re-run.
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
#               attempt2  the run is already at attempt 2: skip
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
#             each prints one line with the run id, the decision and the
#             reason, and appends it to $GITHUB_STEP_SUMMARY; a run id that
#             is not digits only is refused (status 2) with no gh call;
#   workflow  .github/workflows/ci-capacity-rerun.yml names the workflow of
#             .github/workflows/macos.yml and runs on attempt 1 only;
#   mutants   copies of the script with the runner clause or the conclusion
#             clause of the job test removed, or with the runner and step test, the
#             annotation test, both (re-run any failure), or the own-id test of the listing removed,
#             or the job filter narrowed back to failure and cancelled, must
#             each fail a case.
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
	repos/o/r/actions/runs/*/jobs\?*) f=jobs.json ;;
	repos/o/r/actions/runs/*) f=run.json ;;
	repos/o/r/actions/workflows/*/runs\?*) f=runs.json ;;
	repos/o/r/check-runs/*/annotations\?*)
		j=${url#repos/o/r/check-runs/}
		f=annotations-${j%%/*}.json
		;;
	*) echo "gh: unexpected api path" >&2; exit 1 ;;
	esac
	[ -f "$FIX/$f" ] || { echo "gh: HTTP 404: Not Found" >&2; exit 1; }
	jq -r "$filter" "$FIX/$f"
	;;
run)
	[ "$2" = rerun ] || exit 1
	;;
*) exit 1 ;;
esac
EOF
chmod +x "${tmp:?}/bin/gh"

# run SCRIPT CASE ID: run the script against the case's fixtures; sets rc,
# out (stdout), log (the gh calls) and sum (the step summary).
run()
{
	: > "${tmp:?}/log"
	: > "${tmp:?}/sum"
	rc=0
	PATH="$tmp/bin:$PATH" GHLOG="$tmp/log" FIX="$fix/$2" GH_REPO=o/r \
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

# expect SCRIPT CASE DECISION REASON: the case's line, status and re-runs.
expect()
{
	id=48612686288
	run "$1" "$2" "$id"
	want="capacity-rerun: run $id: $3: $4"
	[ "$rc" -eq 0 ] || bad "$2: status $rc, want 0"
	[ "$out" = "$want" ] || bad "$2: printed '$out', want '$want'"
	[ "$sum" = "$want" ] || bad "$2: step summary '$sum', want '$want'"
	n=$(reruns "$id")
	case $3 in
	rerun) [ "$n" -eq 1 ] || bad "$2: $n re-run calls, want 1" ;;
	*) [ "$n" -eq 0 ] || bad "$2: $n re-run calls, want 0" ;;
	esac
	grep -q '^run' "$tmp/log" && [ "$n" -eq 0 ] && bad "$2: a gh run call without a re-run decision"
	return 0
}

# cases SCRIPT: every case against SCRIPT.
cases()
{
	expect "$1" cap1 rerun "1 job(s) not acquired by a hosted runner, no steps"
	expect "$1" cap2 rerun "2 job(s) not acquired by a hosted runner, no steps"
	expect "$1" step skip "job 31 got a runner or has steps"
	expect "$1" mix skip "job 42 got a runner or has steps"
	expect "$1" ran skip "job 71 got a runner or has steps"
	expect "$1" elsewhere skip "job 81 failed without the runner annotation"
	expect "$1" noann skip "job 51 failed without the runner annotation"
	expect "$1" attempt2 skip "the run is at attempt 2"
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
	expect "$1" apifail skip "the jobs could not be read"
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
grep -Fq 'github.event.workflow_run.run_attempt == 1 &&' "$wf" || bad "workflow: $wf does not limit itself to attempt 1"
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
mutant_sed rerun-any-failure "$step_plain" "$step_test" "$ann_plain" "$ann_test"

if [ "$fails" -ne 0 ]; then
	echo "$me: $fails failure(s)" >&2
	exit 1
fi
echo "$me: ok"
_ok=1
