#!/bin/bash
# Whether every change that a push to main brought since the last commit of
# main whose suite passed was itself tested by a pull request (TASK355,
# docs/decisions/0018-ci-once-per-change.md). Called by the same_tree job of
# .github/workflows/macos.yml.
#
# Exit 0 (the suite need not run again) only when, for <sha> and the commit
# before it on <branch> (its first parent):
#   1. a completed, successful pull_request run of <file> passed its job
#      <name> on a merge commit that has <sha>'s tree and whose first
#      parent has the tree of the commit before, so the run tested the whole
#      change; and the run is trusted: its head repository is this
#      repository (a fork's run never counts), its head branch has exactly
#      one pull request (open or closed), opened before the run, now into
#      <branch>, and that pull request still names the run's head branch and
#      sha. What the base was when the run started does not matter, only
#      its tree: a pull request that was opened into the branch of the lane
#      ahead counts once that lane has landed as it was;
#   2. the push run of the commit before concluded success. When it was
#      cancelled or has not ended (a newer push cancels it), 1 and 2 must
#      hold for that commit too, and so on back. A later attempt of a run
#      is not walked past that way, since an earlier attempt ended without
#      success. Any other result, more than one push run, and no run at all
#      run the suite.
# Exit 1 (run the suite) for everything else, a bad argument, an API or
# parse error and a timeout included. Either way it prints one line that
# says why.
#
# This assumes that everyone with push rights is trusted: a writer who
# renames branches or reworks pull requests on purpose may get past it.
#
# The merge commit a run tested is the one its build job names its artifact
# after (macos.yml, quake2-macos-<sha>).
#
# REST only: one page of at most 100 pull request runs, at most 4 runs looked
# at, over all commits, so at most 4 commits and 31 calls, each bounded by
# CI_SAME_TREE_TIMEOUT seconds (default 15). The usual push takes 9.
#
# Needs bash, gh (GH_TOKEN, GH_REPO), grep and timeout(1); a missing
# one is a failed lookup, so the suite runs.
# Tested by tests/check-full-suite.sh.
# Usage: ci-same-tree.sh SHA --workflow FILE --job NAME --branch BRANCH
set -u
LC_ALL=C
export LC_ALL
me=ci-same-tree
tab=$(printf '\t')

run_suite()
{
	printf '%s: run the suite: %s\n' "$me" "$*"
	exit 1
}

is_sha()
{
	case $1 in *[!0-9a-f]*) return 1 ;; esac
	[ "${#1}" -eq 40 ]
}

is_ref()
{
	case $1 in '' | -* | *..* | *[!A-Za-z0-9._/-]*) return 1 ;; esac
}

usage="usage: $me.sh SHA --workflow FILE --job NAME --branch BRANCH"
[ $# -eq 7 ] || run_suite "$usage"
sha=$1 wf='' job='' branch=''
shift
while [ $# -ge 2 ]; do
	case $1 in
	--workflow) wf=$2 ;;
	--job) job=$2 ;;
	--branch) branch=$2 ;;
	*) run_suite "$usage" ;;
	esac
	shift 2
done
is_sha "$sha" || run_suite "SHA is not 40 lowercase hex digits"
case $wf in
'' | -* | *[!A-Za-z0-9._-]*) run_suite "--workflow is not a workflow file name" ;;
*.yml) ;;
*) run_suite "--workflow is not a workflow file name" ;;
esac
case $job in '' | *[![:print:]]*) run_suite "--job does not name a job" ;; esac
is_ref "$branch" || run_suite "--branch is not a branch name"

secs=${CI_SAME_TREE_TIMEOUT:-15}
case $secs in '' | *[!0-9]* | 0) secs=15 ;; esac

# api ENDPOINT JQ WHAT: one bounded REST page filtered by gh's own jq; on
# any failure the suite runs. Called in $( ), so the caller exits too.
api()
{
	local out rc=0
	out=$(timeout "$secs" gh api "$1" --jq "$2" < /dev/null 2> /dev/null) || rc=$?
	[ "$rc" -ne 124 ] || run_suite "$3 timed out after ${secs}s" >&2
	[ "$rc" -eq 0 ] || run_suite "$3 failed (exit $rc)" >&2
	printf '%s\n' "$out"
}

# commit_of SHA: "TREE PARENT", its tree and its first parent
commit_of()
{
	local out
	out=$(api "repos/{owner}/{repo}/git/commits/$1" '"\(.tree.sha) \(.parents[0].sha)"' "the lookup of commit $1") || exit 1
	is_sha "${out% *}" && is_sha "${out#* }" || run_suite "commit $1 has no tree and parent" >&2
	printf '%s\n' "$out"
}

# trusted REPO BRANCH SHA CREATED: whether the run came from this repository
# (REPO is "-" otherwise) and from the one pull request of its head branch,
# with base $branch, the run's own head branch and sha, and an opening time
# before the run's: a pull_request run is never older than its pull request,
# so an older run belongs to another one (a branch name can be used again).
# A tie counts as older. The run's own pull_requests list names open ones
# only, so it is not used. Names are compared as data here, never placed in
# a jq program.
time_re='[0-9]{4}-[0-9]{2}-[0-9]{2}T[0-9]{2}:[0-9]{2}:[0-9]{2}Z'
times_re="^$time_re $time_re\$"
trusted()
{
	local rows base pref psha opened
	case $1 in */*) is_ref "$1" ;; *) false ;; esac && is_ref "$2" || return 1
	rows=$(api "repos/{owner}/{repo}/pulls?state=all&head=${1%%/*}:$2&per_page=100" \
		'.[]? | [.base.ref // "?", .head.ref // "?", .head.sha // "?", .created_at // "?"] | map(tostring | gsub("[\t\n\r]"; "?")) | join("\t")' \
		"the pull request lookup") || exit 1
	[ "$(printf '%s\n' "$rows" | grep -c .)" -eq 1 ] || return 1
	IFS=$tab read -r base pref psha opened <<-END
	$rows
	END
	[ "$base" = "$branch" ] && [ "$pref" = "$2" ] && [ "$psha" = "$3" ] || return 1
	[[ "$4 $opened" =~ $times_re ]] || return 1
	[[ $4 > $opened ]]
}

# tested TREE BASE: whether a trusted run passed $job on a merge commit that
# has the tree TREE and whose first parent has the tree BASE; else $why
n=0
tested()
{
	local id rtree repo hbranch hsha created jobs merge got base
	why="no successful pull request run of $wf on tree $1"
	while IFS=$tab read -r id rtree repo hbranch hsha created; do
		case $id in '' | *[!0-9]*) continue ;; esac
		[ "$rtree" = "$1" ] || continue
		n=$((n + 1))
		[ "$n" -le 4 ] || run_suite "more than 4 pull request runs to look at"
		jobs=$(api "repos/{owner}/{repo}/actions/runs/$id/jobs?per_page=100" \
			'.jobs[]? | "\(.conclusion // "none")\t\(.name // "" | gsub("[\t\n\r]"; " "))"' \
			"the job lookup of run $id") || exit 1
		if [ "$(printf '%s\n' "$jobs" | grep -cxF "success$tab$job")" -ne 1 ] ||
			[ "$(printf '%s\n' "$jobs" | grep -c "$tab$job\$")" -ne 1 ]; then
			why="run $id on tree $1 has no one job $job that passed"
			continue
		fi
		if ! trusted "$repo" "$hbranch" "$hsha" "$created"; then
			why="run $id on tree $1 is not from the one pull request of its branch in this repository into $branch, or that one names another head or was opened after the run"
			continue
		fi
		merge=$(api "repos/{owner}/{repo}/actions/runs/$id/artifacts?per_page=100" \
			'[.artifacts[]?.name // "" | select(startswith("quake2-macos-")) | ltrimstr("quake2-macos-")] | unique | join(" ")' \
			"the artifact lookup of run $id") || exit 1
		if ! is_sha "$merge"; then
			why="run $id on tree $1 does not name the one commit it tested"
			continue
		fi
		got=$(commit_of "$merge") && base=$(commit_of "${got#* }") || exit 1
		if [ "${got% *}" != "$1" ]; then
			why="run $id tested tree ${got% *}, not tree $1"
			continue
		fi
		if [ "${base% *}" != "$2" ]; then
			why="run $id tested its change against tree ${base% *}, and the commit before on $branch has tree $2"
			continue
		fi
		return 0
	done <<-END
	$runs
	END
	return 1
}

runs=$(api "repos/{owner}/{repo}/actions/workflows/$wf/runs?event=pull_request&status=success&per_page=100" \
	'.workflow_runs[]? | select(.event == "pull_request" and .status == "completed" and .conclusion == "success")
	| [.id, .head_commit.tree_id // "-", (if (.head_repository.full_name // "") != "" and .head_repository.full_name == .repository.full_name then .repository.full_name else "-" end), .head_branch // "-", .head_sha // "-", .created_at // "-"] | map(tostring | gsub("[\t\n\r]"; "?")) | join("\t")' \
	"the run lookup of $wf") || exit 1

at=$sha
now=$(commit_of "$at") || exit 1
while :; do
	before=${now#* }
	was=$(commit_of "$before") || exit 1
	tested "${now% *}" "${was% *}" || run_suite "$at: $why"
	state=$(api "repos/{owner}/{repo}/actions/workflows/$wf/runs?event=push&branch=$branch&head_sha=$before&per_page=100" \
		'.workflow_runs[]? | "\(.event) \(.head_branch) \(.head_sha) \(.status) \(.conclusion) \(.run_attempt)"' \
		"the lookup of the push run of $before") || exit 1
	# one line for one run: a * below would match across two
	[[ $state != *$'\n'* ]] || state='more than one push run'
	case $state in
	"push $branch $before completed success "*) break ;;
	"push $branch $before completed cancelled 1" | "push $branch $before "*" null 1") ;; # its change must be tested too
	*) run_suite "the push run of $before, the commit before $at, did not pass" ;;
	esac
	at=$before now=$was
done
printf '%s: pull request runs of %s passed job %s on every change since %s, whose push run passed\n' "$me" "$wf" "$job" "$before"
