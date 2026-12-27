#!/bin/bash
# Whether pull request runs already passed the full macOS suite on what this
# run would test (TASK355, TASK365, docs/decisions/0018-ci-once-per-change.md).
# Called by the same_tree job of .github/workflows/macos.yml, which reads this
# file from the commit before <sha>, the base of a pull request: a change to
# it never judges itself.
#
# Exit 0 (the suite need not run again) only in these two cases:
#
# On a pull request (--pull NUMBER; <sha> is the merge commit GitHub made for
# this run), when 1 holds for <sha> and its first parent, the tip of the
# base. The id of the run it relies on is then written to $GITHUB_OUTPUT as
# relies_on=.
#
# On a push to <branch>, when both hold for <sha> and the commit before it
# (its first parent):
#   1. a completed, successful pull_request run of <file> passed its job
#      <name> on a merge commit that has <sha>'s tree and whose first
#      parent has the tree of the commit before, so the run tested the whole
#      change, with the same workflow and the same selection of checks; and
#      the run is trusted: its head repository is this repository (a fork's
#      run never counts), its head branch has exactly one pull request (open
#      or closed), opened before the run, now into <branch>, and that pull
#      request still names the run's head branch and sha, or is the pull
#      request NUMBER, whose new head is never the one an earlier run
#      tested. What the base was when the run started does not matter, only
#      its tree: a pull request that was opened into the branch of the lane
#      ahead counts once that lane has landed as it was;
#   2. the push run of the commit before concluded success. When it was
#      cancelled on its first attempt or has not ended on it (a newer push
#      cancels it), 1 and 2 must hold for that commit too, and so on back. A
#      later attempt that was cancelled or has not ended runs the suite: the
#      lookup reads the latest attempt alone, not how an earlier one ended.
#      Any other result, more than one push run, and no run at all run the
#      suite.
# Exit 1 (run the suite) for everything else, a bad argument, an API or
# parse error and a timeout included. Either way it prints one line that
# says why.
#
# A change of texts only (PERF16, docs/runbook/PERF16.md) exits 1 too, since no
# suite passed on its tree, but writes text=true to $GITHUB_OUTPUT: the jobs
# then run the checks that read a text and nothing else. The first parent's
# scripts/text-select.sh judges what <sha>, the checkout, changes against that
# parent, and
#   - a pull request must be one into main. On another branch, the base may
#     bring code that no suite passed on, and nothing runs again when the pull
#     request is set to main;
#   - on a push, 2 must hold too. So a push run that passed always means that
#     every change up to its commit had a full suite or was of texts only.
#
# A run that relied on another one tested nothing itself. The job <name> says
# in the name of its step which run ran the suite, "The suite ran in run ID",
# its own run or the other. Such a run leads only to the run it names, and 1
# must hold for that one in full, as a run of the same pull request. The id
# written for the next run is always that of a run that ran the suite.
#
# This assumes that everyone with push rights is trusted: a writer who
# renames branches or reworks pull requests on purpose may get past it.
#
# The merge commit a run tested is the one its build job names its artifact
# after (macos.yml, quake2-macos-<sha>).
#
# REST only: one page of at most 100 pull request runs, at most 4 runs looked
# at, over all commits, so at most 4 commits and 31 calls, each bounded by
# CI_SAME_TREE_TIMEOUT seconds (default 15). The usual push takes 9 calls, or
# 11 when the landed head's run relied on another; a pull request takes 3
# when no run tested its tree, 8 when one did, at most 23, and none when it
# is of texts only.
#
# Needs bash, gh (GH_TOKEN, GH_REPO), grep and timeout(1); a missing
# one is a failed lookup, so the suite runs. A change of texts also needs git,
# mktemp and the checkout of <sha> with its parents, or it is none.
# Tested by tests/check-full-suite.sh.
# Usage: ci-same-tree.sh SHA --workflow FILE --job NAME --branch BRANCH [--pull NUMBER]
set -u
_ok=0
trap '_rc=$?; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
LC_ALL=C
export LC_ALL
me=ci-same-tree
tab=$(printf '\t')

run_suite()
{
	printf '%s: run the suite: %s\n' "$me" "$*"
	exit 1
}

# short WHY: a change of texts only. Never exit 0: no suite passed here
short()
{
	printf 'text=true\n' >> "${GITHUB_OUTPUT:-/dev/stdout}" || run_suite "GITHUB_OUTPUT cannot be written"
	printf '%s: run the text checks alone: the change is of texts only%s\n' "$me" "$1"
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

usage="usage: $me.sh SHA --workflow FILE --job NAME --branch BRANCH [--pull NUMBER]"
[ $# -eq 7 ] || [ $# -eq 9 ] || run_suite "$usage"
sha=$1 wf='' job='' branch='' pull=none
shift
while [ $# -ge 2 ]; do
	case $1 in
	--workflow) wf=$2 ;;
	--job) job=$2 ;;
	--branch) branch=$2 ;;
	--pull) pull=$2 ;;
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
case $pull in none) ;; '' | *[!0-9]*) run_suite "--pull is not a number" ;; esac

secs=${CI_SAME_TREE_TIMEOUT:-15}
case $secs in '' | *[!0-9]* | 0) secs=15 ;; esac

# texts: whether the checkout is <sha>, on or into main, and the first
# parent's scripts/text-select.sh finds only texts in what it changes there
texts()
{
	local d names=
	[ "$branch" = main ] && [ "$(git rev-parse -q --verify HEAD)" = "$sha" ] || return 1
	# only a merge commit has the base of a pull request as its first parent
	[ "$pull" = none ] || git rev-parse -q --verify 'HEAD^2^{commit}' > /dev/null || return 1
	d=$(mktemp -d "${TMPDIR:-/tmp}/ci-texts.XXXXXX") || return 1
	git show HEAD^1:scripts/text-select.sh > "$d/select.sh" &&
		git diff --no-renames --no-relative --name-only -z HEAD^1 HEAD > "$d/changed" &&
		names=$(bash "$d/select.sh" HEAD^1 "$d/changed") || names=
	rm -rf "${d:?}"
	[ -n "$names" ]
}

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

# trusted REPO BRANCH SHA CREATED PULL: whether the run came from this
# repository (REPO is "-" otherwise) and from the one pull request of its head
# branch, with base $branch, the run's own head branch, its head sha or the
# number PULL, and an opening time before the run's: a pull_request run is
# never older than its pull request, so an older run belongs to another one
# (a branch name can be used again). Sets $number, that of the pull request.
# A tie counts as older. The run's own pull_requests list names open ones
# only, so it is not used. Names are compared as data here, never placed in
# a jq program.
time_re='[0-9]{4}-[0-9]{2}-[0-9]{2}T[0-9]{2}:[0-9]{2}:[0-9]{2}Z'
times_re="^$time_re $time_re\$"
trusted()
{
	local rows base pref psha opened
	number=
	case $1 in */*) is_ref "$1" ;; *) false ;; esac && is_ref "$2" || return 1
	rows=$(api "repos/{owner}/{repo}/pulls?state=all&head=${1%%/*}:$2&per_page=100" \
		'.[]? | [.number // "?", .base.ref // "?", .head.ref // "?", .head.sha // "?", .created_at // "?"] | map(tostring | gsub("[\t\n\r]"; "?")) | join("\t")' \
		"the pull request lookup") || exit 1
	[ "$(printf '%s\n' "$rows" | grep -c .)" -eq 1 ] || return 1
	IFS=$tab read -r number base pref psha opened <<-END
	$rows
	END
	[ "$base" = "$branch" ] && [ "$pref" = "$2" ] || return 1
	[ "$psha" = "$3" ] || [ "$number" = "$5" ] || return 1
	[[ "$4 $opened" =~ $times_re ]] || return 1
	[[ $4 > $opened ]]
}

# tested TREE BASE: whether a trusted run passed $job on a merge commit that
# has the tree TREE and whose first parent has the tree BASE; else $why. Adds
# the run to $ran. The run list has the newest run first, so the run that
# another one names comes after it.
n=0 ran=''
passed_re="^([0-9]+)${tab}success${tab}[^"$'\n'"]*\$"
tested()
{
	local id rtree repo hbranch hsha created jobs suite merge got base only='' of=$pull
	why="no successful pull request run of $wf on tree $1"
	while IFS=$tab read -r id rtree repo hbranch hsha created; do
		case $id in '' | *[!0-9]*) continue ;; esac
		[ "$rtree" = "$1" ] || continue
		[ "$id" = "${only:-$id}" ] || continue
		n=$((n + 1))
		[ "$n" -le 4 ] || run_suite "more than 4 pull request runs to look at"
		jobs=$(api "repos/{owner}/{repo}/actions/runs/$id/jobs?per_page=100" \
			'.jobs[]? | [([.steps[]? | select(.conclusion == "success") | .name // "" | select(startswith("The suite ran in run ")) | ltrimstr("The suite ran in run ")] | join(" ")), .conclusion // "none", .name // ""]
			| map(gsub("[\t\n\r]"; " ")) | join("\t")' \
			"the job lookup of run $id") || exit 1
		if ! [[ $(printf '%s\n' "$jobs" | grep "$tab$job\$") =~ $passed_re ]]; then
			why="run $id on tree $1 has no one job $job that passed and names one run"
			continue
		fi
		suite=${BASH_REMATCH[1]}
		if ! trusted "$repo" "$hbranch" "$hsha" "$created" "$of"; then
			why="run $id on tree $1 is not from the one pull request of its branch in this repository into $branch, or that one names another head or was opened after the run"
			continue
		fi
		if [ "$suite" != "$id" ]; then
			only=$suite of=$number
			why="run $id relies on run $suite, which is no older successful pull request run on tree $1"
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
		ran="$ran $id"
		return 0
	done <<-END
	$runs
	END
	return 1
}

text=no
! texts || text=yes
[ "$text" = no ] || [ "$pull" = none ] || short ""

runs=$(api "repos/{owner}/{repo}/actions/workflows/$wf/runs?event=pull_request&status=success&per_page=100" \
	'.workflow_runs[]? | select(.event == "pull_request" and .status == "completed" and .conclusion == "success")
	| [.id, .head_commit.tree_id // "-", (if (.head_repository.full_name // "") != "" and .head_repository.full_name == .repository.full_name then .repository.full_name else "-" end), .head_branch // "-", .head_sha // "-", .created_at // "-"] | map(tostring | gsub("[\t\n\r]"; "?")) | join("\t")' \
	"the run lookup of $wf") || exit 1

at=$sha
now=$(commit_of "$at") || exit 1
while :; do
	before=${now#* }
	was=$(commit_of "$before") || exit 1
	# the pushed change alone may be of texts, not one behind it
	tested "${now% *}" "${was% *}" || { [ "$text:$at" = "yes:$sha" ] && text=used; } || run_suite "$at: $why"
	if [ "$pull" != none ]; then
		printf 'relies_on=%s\n' "${ran# }" >> "${GITHUB_OUTPUT:-/dev/stdout}" || run_suite "GITHUB_OUTPUT cannot be written"
		printf '%s: run%s of %s passed job %s on the tree and the base of %s\n' "$me" "$ran" "$wf" "$job" "$at"
		_ok=1
		exit 0
	fi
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
[ "$text" != used ] || short ", and every other one since $before, whose push run passed, was tested${ran:+ by pull request runs$ran}"
printf '%s: pull request runs%s of %s passed job %s on every change since %s, whose push run passed\n' "$me" "$ran" "$wf" "$job" "$before" && _ok=1
