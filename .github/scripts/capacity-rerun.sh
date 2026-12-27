#!/bin/sh
# Start a CI run again whose jobs failed only because no hosted runner took
# them, at most max_restarts times (below: the one place of that number;
# PERF9 and PERF17, docs/runbook/PERF9.md). Called by
# .github/workflows/ci-capacity-rerun.yml with the id of a run of which an
# attempt, whichever, failed or was cancelled;
# tests/check-capacity-rerun.sh checks it against a stub gh.
#
# The decision is "rerun" only when the run's latest attempt has at least one
# job that is not success, skipped or neutral (failure, cancelled, timed_out,
# or not completed) and every such job was not acquired by a runner:
#   - it has no steps,
#   - its runner_id is 0 (or absent) and its runner_name is empty (or
#     absent), and
#   - it carries an annotation at path ".github", of level "failure", whose
#     message contains "was not acquired by Runner".
# A job's own code can write that text into an annotation (::error::), but
# only a job that got a runner runs code, and such a job fails the first two
# tests. The run's attempt number is the only counter: attempt N had N - 1
# restarts, whoever asked for them. Above max_restarts the answer is "skip",
# and the line says that the limit is reached. No newer run of the same
# workflow for the same branch and event may exist ("superseded": a re-run
# would re-enter the concurrency group and could cancel that newer run), and
# just before the re-run the run must still be at the attempt that was read
# first. Anything else is "skip": a job that got a runner or has steps, a job
# without that annotation, a mix, no failed job, a newer run, a listing
# without the run itself, a branch name outside [A-Za-z0-9._/-], and any
# failure to read the API. It never re-runs on doubt. On "rerun" it calls
# "gh run rerun <id> --failed" once. When that call fails because somebody
# else started the run again meanwhile, that is a "skip" too, status 0; when
# it fails otherwise, the status is 1.
# Either way it prints one line, "capacity-rerun: run <id> attempt <N>:
# <decision>: <reason>", and appends it to $GITHUB_STEP_SUMMARY when that is
# set.
#
# Needs gh (GH_TOKEN, GH_REPO), sh, mktemp, grep, sed and rm.
# Usage: .github/scripts/capacity-rerun.sh RUN_ID
set -u
LC_ALL=C
export LC_ALL
me=capacity-rerun
# The limit: the restarts of one run, by anybody, after which this script
# starts it no more.
max_restarts=10
marker='was not acquired by Runner'

[ $# -eq 1 ] || { echo "$me: usage: $0 RUN_ID" >&2; exit 2; }
id=$1
case $id in
'' | *[!0-9]*)
	echo "$me: refused: the run id must be digits only" >&2
	exit 2
	;;
esac
case ${GH_REPO:-} in
*/*) ;;
*)
	echo "$me: refused: GH_REPO is not owner/name" >&2
	exit 2
	;;
esac

attempt=unknown
tmp=$(mktemp -d "${TMPDIR:-/tmp}/capacity-rerun.XXXXXX") || {
	echo "$me: run $id attempt $attempt: skip: no temporary directory"
	exit 0
}
_ok=0
trap '_rc=$?; rm -rf "${tmp:?}"; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
trap 'exit 1' HUP INT TERM

# say DECISION REASON: the one log line, also to the step summary.
say()
{
	line="$me: run $id attempt $attempt: $1: $2"
	printf '%s\n' "$line"
	if [ -n "${GITHUB_STEP_SUMMARY:-}" ]; then
		printf '%s\n' "$line" >> "$GITHUB_STEP_SUMMARY"
	fi
}

# The run as it is now: its attempt, workflow, event and branch, one
# tab-separated line (@tsv escapes a tab or newline inside a value, and the
# checks below refuse the backslash).
tab=$(printf '\t')
run_jq='[.run_attempt, .workflow_id, .event, (.head_branch // "")] | @tsv'
if ! gh api "repos/$GH_REPO/actions/runs/$id" --jq "$run_jq" \
	> "$tmp/run" < /dev/null; then
	say skip "the run could not be read"
	_ok=1
	exit 0
fi
IFS=$tab read -r now wf event branch extra < "$tmp/run" || true
case $now in '' | *[!0-9]*)
	say skip "the run could not be read"
	_ok=1
	exit 0
	;;
esac
attempt=$now
case $wf in '' | *[!0-9]*)
	say skip "the run could not be read"
	_ok=1
	exit 0
	;;
esac
# Every job of the latest attempt whose conclusion is not success, skipped or
# neutral (what "gh run rerun --failed" re-runs: failure, cancelled, timed_out,
# and a job not yet completed, which is doubt), one line each:
# "<job id> none" for a job with no steps and no runner, "<job id> ran"
# for any other.
jobs_jq='.jobs[] | select((.conclusion // "") as $c | $c != "success" and $c != "skipped" and $c != "neutral") | "\(.id) \(if (.conclusion // "") != "" and ((.steps // []) | length) == 0 and (.runner_id // 0) == 0 and (.runner_name // "") == "" then "none" else "ran" end)"'
ann_jq='.[] | select(.path == ".github" and .annotation_level == "failure") | .message'
if ! gh api --paginate "repos/$GH_REPO/actions/runs/$id/jobs?filter=latest&per_page=100" \
	--jq "$jobs_jq" > "$tmp/jobs" < /dev/null; then
	say skip "the jobs could not be read"
	_ok=1
	exit 0
fi

n=0
while read -r job acq rest; do
	case $job in '' | *[!0-9]*)
		say skip "a job line could not be read"
		_ok=1
		exit 0
		;;
	esac
	if [ "$acq" != none ] || [ -n "$rest" ]; then
		say skip "job $job got a runner or has steps"
		_ok=1
		exit 0
	fi
	# A job's id is the id of its check run, which holds the annotations.
	if ! gh api --paginate "repos/$GH_REPO/check-runs/$job/annotations?per_page=100" \
		--jq "$ann_jq" > "$tmp/ann" < /dev/null; then
		say skip "job $job: its annotations could not be read"
		_ok=1
		exit 0
	fi
	if ! grep -Fq "$marker" "$tmp/ann"; then
		say skip "job $job failed without the runner annotation"
		_ok=1
		exit 0
	fi
	n=$((n + 1))
done < "$tmp/jobs"

if [ "$n" -eq 0 ]; then
	say skip "no failed or cancelled job"
	_ok=1
	exit 0
fi

# The limit. A test that cannot compare the two numbers ends here too.
if ! [ "$attempt" -le "$max_restarts" ]; then
	say skip "the limit of $max_restarts restarts is reached"
	_ok=1
	exit 0
fi
case $event in '' | *[!a-z_]*)
	say skip "the run's event is refused"
	_ok=1
	exit 0
	;;
esac
case $branch in '' | *[!A-Za-z0-9._/-]*)
	say skip "the run's branch name is refused"
	_ok=1
	exit 0
	;;
esac
if [ -n "${extra:-}" ]; then
	say skip "the run could not be read"
	_ok=1
	exit 0
fi
qbranch=$(printf '%s' "$branch" | sed 's,/,%2F,g')

# A newer run of the same workflow, branch and event: run ids grow, so any
# listed id above this one is newer. The listing must contain this run's own
# id, or the answer is skip.
if ! gh api "repos/$GH_REPO/actions/workflows/$wf/runs?branch=$qbranch&event=$event&per_page=5" \
	--jq '.workflow_runs[].id' > "$tmp/runs" < /dev/null; then
	say skip "the newer runs could not be read"
	_ok=1
	exit 0
fi
seen=0
while read -r other rest; do
	case $other in '' | *[!0-9]*)
		say skip "the newer runs could not be read"
		_ok=1
		exit 0
		;;
	esac
	[ "$other" = "$id" ] && seen=1
	if [ "$other" -gt "$id" ]; then
		say skip "superseded by run $other"
		_ok=1
		exit 0
	fi
done < "$tmp/runs"
# An empty or partial listing is doubt: it must hold the run itself.
if [ "$seen" != 1 ]; then
	say skip "the run is not in its workflow's listing"
	_ok=1
	exit 0
fi

# now_at: the run's attempt at this moment, or nothing.
now_at()
{
	gh api "repos/$GH_REPO/actions/runs/$id" --jq .run_attempt < /dev/null
}

# What was read above is of one attempt only while the run stays at it.
now=$(now_at) || now=
if [ "$now" != "$attempt" ]; then
	say skip "the run is now at attempt ${now:-unknown}"
	_ok=1
	exit 0
fi

if ! gh run rerun "$id" --failed < /dev/null; then
	# Somebody else's restart came first: GitHub refused this one.
	now=$(now_at) || now=
	if [ "${now:-0}" -gt "$attempt" ]; then
		say skip "somebody else started attempt $now"
		_ok=1
		exit 0
	fi
	say skip "gh run rerun failed"
	exit 1
fi
say rerun "$n job(s) not acquired by a hosted runner, no steps; restart $attempt of $max_restarts" && _ok=1
