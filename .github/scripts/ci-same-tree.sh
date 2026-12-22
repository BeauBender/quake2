#!/bin/bash
# Whether a pull request already passed the full macOS suite on the tree of
# a push to main (TASK355, docs/decisions/0018-ci-once-per-change.md).
# Called by the same_tree job of .github/workflows/macos.yml.
#
# Exit 0 (the suite need not run again) only when a completed, successful
# pull_request run of <file> has a head commit whose tree is <sha>'s, its
# job <name> concluded success, and the run is trusted: its head repository
# is this repository (a fork's run never counts), its head branch has
# exactly one pull request (open or closed), opened before the run into
# <branch> with no base change since, and that pull request still names the
# run's head branch and sha. Exit 1 (run the suite) for everything else, a
# bad argument, an API or parse error and a timeout included. Either way it
# prints one line that says why.
#
# This assumes that everyone with push rights is trusted: a writer who
# renames branches or reworks pull requests on purpose may get past it.
#
# <sha>'s tree comes from git when the commit is local, else from the REST
# commit endpoint. REST only: one page of at most 100 runs, at most 5 runs
# on the tree looked at, so at most 22 calls, each bounded by
# CI_SAME_TREE_TIMEOUT seconds (default 15).
#
# Needs bash, gh (GH_TOKEN, GH_REPO), git, grep and timeout(1); a missing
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

# trusted REPO BRANCH SHA CREATED: whether the run came from this repository
# (REPO is "-" otherwise) and from the one pull request of its head branch,
# with base $branch, no event naming a base change, the run's own head
# branch and sha, and an opening time before the run's: a pull_request run
# is never older than its pull request, so an older run belongs to another
# one (a branch name can be used again). A tie counts as older. The run's
# own pull_requests list names open ones only, so it is not used. Names are
# compared as data here, never placed in a jq program.
time_re='[0-9]{4}-[0-9]{2}-[0-9]{2}T[0-9]{2}:[0-9]{2}:[0-9]{2}Z'
times_re="^$time_re $time_re\$"
trusted()
{
	local rows ev num base pref psha opened
	case $1 in */*) is_ref "$1" ;; *) false ;; esac && is_ref "$2" || return 1
	rows=$(api "repos/{owner}/{repo}/pulls?state=all&head=${1%%/*}:$2&per_page=100" \
		'.[]? | [.number, .base.ref // "?", .head.ref // "?", .head.sha // "?", .created_at // "?"] | map(tostring | gsub("[\t\n\r]"; "?")) | join("\t")' \
		"the pull request lookup") || exit 1
	[ "$(printf '%s\n' "$rows" | grep -c .)" -eq 1 ] || return 1
	IFS=$tab read -r num base pref psha opened <<-END
	$rows
	END
	[ "$base" = "$branch" ] && [ "$pref" = "$2" ] && [ "$psha" = "$3" ] || return 1
	[[ "$4 $opened" =~ $times_re ]] || return 1
	[[ $4 > $opened ]] || return 1
	case $num in '' | *[!0-9]*) return 1 ;; esac
	ev=$(api "repos/{owner}/{repo}/issues/$num/events?per_page=100" '.[]? | .event // "-"' \
		"the event lookup of pull request $num") || exit 1
	[ "$(printf '%s\n' "$ev" | grep -c .)" -lt 100 ] || return 1
	! printf '%s\n' "$ev" | grep -q base_
}

tree=$(git rev-parse --verify -q "$sha^{tree}" 2> /dev/null) || tree=''
if [ -z "$tree" ]; then
	tree=$(api "repos/{owner}/{repo}/git/commits/$sha" .tree.sha "the commit lookup") || exit 1
fi
is_sha "$tree" || run_suite "no tree of $sha"

runs=$(api "repos/{owner}/{repo}/actions/workflows/$wf/runs?event=pull_request&status=success&per_page=100" \
	'.workflow_runs[]? | select(.event == "pull_request" and .status == "completed" and .conclusion == "success")
	| [.id, .head_commit.tree_id // "-", (if (.head_repository.full_name // "") != "" and .head_repository.full_name == .repository.full_name then .repository.full_name else "-" end), .head_branch // "-", .head_sha // "-", .created_at // "-"] | map(tostring | gsub("[\t\n\r]"; "?")) | join("\t")' \
	"the run lookup of $wf") || exit 1

n=0 why="no successful pull request run of $wf on tree $tree"
while IFS=$tab read -r id rtree repo hbranch hsha created; do
	case $id in '' | *[!0-9]*) continue ;; esac
	[ "$rtree" = "$tree" ] || continue
	n=$((n + 1))
	[ "$n" -le 5 ] || break
	jobs=$(api "repos/{owner}/{repo}/actions/runs/$id/jobs?per_page=100" \
		'.jobs[]? | "\(.conclusion // "none")\t\(.name // "" | gsub("[\t\n\r]"; " "))"' \
		"the job lookup of run $id") || exit 1
	if [ "$(printf '%s\n' "$jobs" | grep -cxF "success$tab$job")" -ne 1 ] ||
		[ "$(printf '%s\n' "$jobs" | grep -c "$tab$job\$")" -ne 1 ]; then
		why="run $id on tree $tree has no one job $job that passed"
		continue
	fi
	if ! trusted "$repo" "$hbranch" "$hsha" "$created"; then
		why="run $id on tree $tree is not from the one pull request of its branch in this repository into $branch, or that one changed its base, names another head or was opened after the run"
		continue
	fi
	printf '%s: pull request run %s of %s passed job %s on tree %s\n' "$me" "$id" "$wf" "$job" "$tree"
	exit 0
done <<END
$runs
END
run_suite "$why"
