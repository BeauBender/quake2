#!/bin/sh
# Re-run, once, a CI run whose jobs failed only because no hosted runner
# took them (PERF9, docs/runbook/PERF9.md). Called by
# .github/workflows/ci-capacity-rerun.yml with the id of a completed run of
# attempt 1 that failed or was cancelled; tests/check-capacity-rerun.sh
# checks it against a stub gh.
#
# The decision is "rerun" only when the run's latest attempt has at least one
# failed or cancelled job and every such job
#   - has no step whose conclusion is failure, and
#   - carries an annotation containing "was not acquired by Runner".
# Anything else is "skip": a failed step, a job without that annotation, a
# mix of the two, no failed job, and any failure to read the API. It never
# re-runs on doubt. On "rerun" it calls "gh run rerun <id> --failed" once.
# Either way it prints one line, "capacity-rerun: run <id>: <decision>:
# <reason>", and appends it to $GITHUB_STEP_SUMMARY when that is set.
#
# Needs gh (GH_TOKEN, GH_REPO), sh, mktemp, grep and rm.
# Usage: .github/scripts/capacity-rerun.sh RUN_ID
set -u
me=capacity-rerun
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

tmp=$(mktemp -d "${TMPDIR:-/tmp}/capacity-rerun.XXXXXX") || {
	echo "$me: run $id: skip: no temporary directory"
	exit 0
}
trap 'rm -rf "${tmp:?}"' EXIT
trap 'exit 1' HUP INT TERM

# say DECISION REASON: the one log line, also to the step summary.
say()
{
	line="$me: run $id: $1: $2"
	printf '%s\n' "$line"
	if [ -n "${GITHUB_STEP_SUMMARY:-}" ]; then
		printf '%s\n' "$line" >> "$GITHUB_STEP_SUMMARY"
	fi
}

# The failed or cancelled jobs of the latest attempt, one line each:
# "<job id> <number of failed steps>".
jobs_jq='.jobs[] | select(.conclusion == "failure" or .conclusion == "cancelled") | "\(.id) \([.steps[]? | select(.conclusion == "failure")] | length)"'
if ! gh api --paginate "repos/$GH_REPO/actions/runs/$id/jobs?filter=latest&per_page=100" \
	--jq "$jobs_jq" > "$tmp/jobs" < /dev/null; then
	say skip "the jobs could not be read"
	exit 0
fi

n=0
while read -r job steps rest; do
	case $job in '' | *[!0-9]*)
		say skip "a job line could not be read"
		exit 0
		;;
	esac
	case $steps in '' | *[!0-9]*)
		say skip "job $job: its steps could not be read"
		exit 0
		;;
	esac
	if [ "$steps" -ne 0 ]; then
		say skip "job $job has a failed step"
		exit 0
	fi
	# A job's id is the id of its check run, which holds the annotations.
	if ! gh api --paginate "repos/$GH_REPO/check-runs/$job/annotations?per_page=100" \
		--jq '.[].message' > "$tmp/ann" < /dev/null; then
		say skip "job $job: its annotations could not be read"
		exit 0
	fi
	if ! grep -Fq "$marker" "$tmp/ann"; then
		say skip "job $job failed without the runner annotation"
		exit 0
	fi
	n=$((n + 1))
done < "$tmp/jobs"

if [ "$n" -eq 0 ]; then
	say skip "no failed or cancelled job"
	exit 0
fi
if ! gh run rerun "$id" --failed < /dev/null; then
	say skip "gh run rerun failed"
	exit 1
fi
say rerun "$n job(s) not acquired by a hosted runner, no failed step"
