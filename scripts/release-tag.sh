#!/bin/bash
# Makes a release tag, and only on a commit that the nightly full run
# verified (TASK356, doc/070_packaging.md "Making a release"). By default it
# prints the git tag command and makes nothing; --create makes the annotated
# tag in this clone. It never pushes.
#
# A commit is releasable only when it is on main and a scheduled run of
# .github/workflows/macos.yml on that exact commit ended with success and
# with the jobs of $jobs below, no other, each with its result. That run
# makes no selection: every check, every mutant and both CodeQL analyses
# (docs/decisions/0018-ci-once-per-change.md; tests/check-ci-map.sh holds
# it). A job that was skipped, cancelled, renamed, dropped or added makes the
# run partial. Of a run with more than one attempt GitHub gives the latest
# result of every job, all on the one commit, so a job that passed when it
# was run again has passed. But invariants_macos (fast) must have passed on
# macos-latest: on the image that an even attempt asks for, a part of its
# checks is left out (FIX498, docs/runbook/PERF15.md). The label of the job
# says which image it was, on any attempt; an answer without it is refused.
# Runs on a push or a pull request never count.
#
# Everything else is refused, with exit 1 and a line that says why, a lookup
# that fails or is cut off included, and a second line names the newest
# commit it would accept. The lookup reads the newest 100 nightly runs.
#
# It asks the remote origin of the clone this file is in, not another remote
# that gh would choose (upstream comes before origin), nor a repository that
# GH_REPO, GH_HOST or a GIT_* variable of the caller names.
#
# Needs bash, git, comm, sed, paste and gh, logged in. Tested by
# tests/check-release-tag.sh, which holds $jobs to the workflow file.
# Usage: scripts/release-tag.sh [--create] TAG SHA
set -u
LC_ALL=C
export LC_ALL
me=release-tag
tab=$(printf '\t')
cd "$(dirname "$0")/.." || exit 1
unset GIT_DIR GIT_WORK_TREE GIT_INDEX_FILE GIT_COMMON_DIR GIT_OBJECT_DIRECTORY \
	GIT_ALTERNATE_OBJECT_DIRECTORIES GIT_NAMESPACE GIT_PREFIX GIT_CONFIG \
	GIT_CONFIG_PARAMETERS GIT_CONFIG_COUNT GH_HOST

create=0
[ "${1:-}" != --create ] || { create=1; shift; }
[ $# -eq 2 ] || { echo "usage: scripts/release-tag.sh [--create] TAG SHA" >&2; exit 2; }
tag=$1 sha=$2

# the jobs of a full nightly run, in this order (LC_ALL=C), and the label of
# the runner of the one whose image counts
jobs='build_macos_aarch64 (macos): success
codeql (actions, none, ubuntu-latest): success
codeql (c-cpp, manual, macos-latest): success
full_suite_passed: skipped
gated: skipped
harness_select: success
invariants_macos (fast): success on ["macos-latest"]
invariants_macos (fast2): success
invariants_macos (harness): success
invariants_macos (ios): success
same_tree: skipped'

# api ENDPOINT JQ: the lines that JQ makes of the answer. Fails on an error
# and on an answer that is empty or cut off; gh says why on standard error.
api()
{
	local out
	out=$(gh api "repos/{owner}/{repo}/actions/$1" --jq "\"answer\", ($2)" < /dev/null) || return 1
	[ "${out%%$'\n'*}" = answer ] || return 1
	out=${out#answer}
	printf '%s\n' "${out#$'\n'}"
}

# full RUN SHA: whether RUN had every job of $jobs with its result; else $why.
# A name is one line, whatever is in it, and so are the labels, as JSON.
full()
{
	local got
	unread=1 why="the jobs of nightly run $1 cannot be read"
	got=$(api "runs/$1/jobs?per_page=100" 'if .total_count == (.jobs | length) then [.jobs[] | "\(.name | gsub("[\t\n\r]"; "?")): \(.conclusion)\(if .name == "invariants_macos (fast)" then " on \(.labels)" else "" end)"] | sort[] else error("cut off") end') || return 1
	unread=0
	[ "$got" != "$jobs" ] || return 0
	got=$(comm -3 <(echo "$got") <(echo "$jobs") | sed "s/^[^$tab]/got &/; s/^$tab/wanted /" | paste -sd ';' -)
	why="nightly run $1 on $2 is not a full pass: ${got//;/; }"
	case $got in *'got invariants_macos (fast): success on '*) why="$why; another image leaves a part of that job out: run it again, an odd attempt asks for macos-latest" ;; esac
	return 1
}

# on_main SHA: whether it is on main as this clone has it
on_main()
{
	git merge-base --is-ancestor "$1" refs/remotes/origin/main 2> /dev/null
}

# refuse WHY: says so, names the newest releasable commit, and ends
refuse()
{
	local id on try off=
	printf '%s: refused: %s\n' "$me" "$1" >&2
	while read -r id on try; do
		[ -n "$id" ] || continue
		if ! on_main "$on"; then
			off=${off:-"; nightly run $id is on $on, which is not on main as this clone has it (git fetch origin)"}
			continue
		fi
		if full "$id" "$on"; then
			printf '%s: the newest releasable commit is %s (nightly run %s)%s\n' "$me" "$on" "$id" "$off" >&2
			exit 1
		fi
		[ "$unread" = 0 ] || break
	done <<< "$runs"
	[ "$unread" = 0 ] || { printf '%s: the newest releasable commit is not known: a lookup failed\n' "$me" >&2; exit 1; }
	printf '%s: no commit is releasable: none of the newest 100 nightly runs is a full pass%s\n' "$me" "$off" >&2
	exit 1
}

# the nightly runs that passed, newest first: "ID SHA ATTEMPT"
runs='' unread=1
GH_REPO=$(git remote get-url origin) || refuse "this clone has no remote origin"
export GH_REPO
runs=$(api "workflows/macos.yml/runs?event=schedule&per_page=100" \
	'.workflow_runs[] | select(.event == "schedule" and .conclusion == "success") | "\(.id) \(.head_sha) \(.run_attempt)"') ||
	refuse "the nightly runs cannot be read"
unread=0

case $tag in -* | *[!A-Za-z0-9._-]*) refuse "$tag is not a tag name" ;; esac
git check-ref-format "refs/tags/$tag" || refuse "$tag is not a tag name"
case $sha in *[!0-9a-f]*) refuse "$sha is not a full commit id" ;; esac
[ "${#sha}" -eq 40 ] || refuse "$sha is not a full commit id"
on_main "$sha" || refuse "$sha is not on main as this clone has it (git fetch origin)"
! git rev-parse --verify --quiet "refs/tags/$tag" > /dev/null || refuse "the tag $tag exists"
there=$(git ls-remote origin "refs/tags/$tag") || refuse "the tags of origin cannot be read"
[ -z "$there" ] || refuse "the tag $tag exists on origin"

why="no nightly run on $sha passed"
while read -r id on try; do
	[ "$on" = "$sha" ] || continue
	full "$id" "$sha" || continue
	printf '%s: %s is releasable: nightly run %s, attempt %s\n' "$me" "$sha" "$id" "$try"
	if [ "$create" = 0 ]; then
		echo "git tag -a $tag -m $tag $sha"
	else
		git tag -a "$tag" -m "$tag" "$sha" || exit 1
		printf '%s: made the tag %s in this clone; nothing is pushed\n' "$me" "$tag"
	fi
	exit 0
done <<< "$runs"
refuse "$why"
