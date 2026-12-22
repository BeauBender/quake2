#!/bin/bash
# The two scripts that decide when and whether CI runs the full macOS suite
# (TASK355, docs/decisions/0018-ci-once-per-change.md):
#
# (a) .github/scripts/wait-gated.sh, on a pull request, returns at once when
#     a gated ref names the head, for a pull request from a fork, and on
#     anything unclear; waits while no ref does, and sees one that is pushed
#     alone, with no new run; returns when its wait is over. It always exits
#     0. head_tree is true only when the tested merge commit has the head's
#     own tree.
# (b) .github/scripts/ci-same-tree.sh, on a push to main, exits 0 only for a
#     trusted pull request run that passed the named job on the pushed tree;
#     each condition broken alone, each lookup failed, cut short or timed
#     out alone, and each bad argument exits 1.
# Then each mutant of the two scripts must fail the case it names.
#
# The needs: and if: lines that use the answers are held by
# tests/check-ci-map.sh. Runs a stub gh that applies the script's own --jq
# program with jq, stubs of timeout, date and sleep, so no time passes, and
# scratch git repositories. No network.
#
# Needs bash, git, jq, grep and mktemp. Usage: tests/check-full-suite.sh
set -u
LC_ALL=C
export LC_ALL
unset GIT_DIR GIT_WORK_TREE GIT_INDEX_FILE GIT_OBJECT_DIRECTORY GITHUB_OUTPUT
GIT_CONFIG_GLOBAL=/dev/null GIT_CONFIG_NOSYSTEM=1
GIT_AUTHOR_NAME=t GIT_AUTHOR_EMAIL=t@example.invalid
GIT_COMMITTER_NAME=t GIT_COMMITTER_EMAIL=t@example.invalid
export GIT_CONFIG_GLOBAL GIT_CONFIG_NOSYSTEM GIT_AUTHOR_NAME GIT_AUTHOR_EMAIL GIT_COMMITTER_NAME GIT_COMMITTER_EMAIL
cd "$(dirname "$0")/.." || exit 1
me=check-full-suite
top=$PWD
WAIT=$top/.github/scripts/wait-gated.sh
SAME=$top/.github/scripts/ci-same-tree.sh
command -v jq > /dev/null 2>&1 || { echo "$me: jq is needed to apply the script's --jq programs" >&2; exit 1; }
tmp=$(mktemp -d "${TMPDIR:-/tmp}/full-suite.XXXXXX") || exit 1
trap 'rm -rf "${tmp:?}"' EXIT
trap 'exit 1' HUP INT TERM
fails=0 cases=0
bad()
{
	echo "$me: $*" >&2
	fails=$((fails + 1))
}

# the stubs
mkdir -p "$tmp/bin" "$tmp/fix" "$tmp/none" || exit 1
cat > "$tmp/bin/timeout" <<'END'
#!/bin/sh
# timeout SECONDS COMMAND...: as if it ran out when the command names $LATE
shift
case "$*" in *"${LATE:-no such text}"*) exit 124 ;; esac
exec "$@"
END
cat > "$tmp/bin/date" <<'END'
#!/bin/sh
# a clock that only the stub sleep moves
echo $((1000 + $(cat "$T/slept")))
END
cat > "$tmp/bin/sleep" <<'END'
#!/bin/sh
s=$(($(cat "$T/slept") + $1))
echo "$s" > "$T/slept"
[ "$s" != "${REF_AT:-}" ] || git --git-dir="$T/srv/o/r" update-ref refs/maxine-agents/gated/TASK1 "$PR_HEAD_SHA"
# a script that never stops waiting
[ "$s" -lt 6000 ] || kill "$PPID"
END
cat > "$tmp/bin/gh" <<'END'
#!/bin/sh
[ "$1" = api ] && [ "$3" = --jq ] || exit 1
case $2 in
repos/\{owner\}/\{repo\}/git/commits/*) f=commit ;;
repos/\{owner\}/\{repo\}/actions/workflows/macos.yml/runs\?*) f=runs ;;
repos/\{owner\}/\{repo\}/actions/runs/7/jobs\?*) f=jobs ;;
repos/\{owner\}/\{repo\}/pulls\?state=all\&head=o:lane\&*) f=pulls ;;
repos/\{owner\}/\{repo\}/issues/5/events\?*) f=events ;;
*) echo "gh: unexpected endpoint $2" >&2; exit 1 ;;
esac
jq -r "$4" "$T/fix/$f.json"
END
chmod +x "$tmp/bin/"*
T=$tmp
PATH=$tmp/bin:$PATH
export T PATH

# the scratch repository: main, a lane on it, main moved on, and the merge
# commits of the lane into each, as a pull request checkout has them
git init -q "$tmp/repo" && cd "$tmp/repo" || exit 1
tree_of() { for f; do printf '100644 blob %s\t%s\n' "$(printf %s "$f" | git hash-object -w --stdin)" "$f"; done | git mktree; }
main=$(git commit-tree -m main "$(tree_of a)")
lane=$(git commit-tree -m lane -p "$main" "$(tree_of a lane)")
moved=$(git commit-tree -m moved -p "$main" "$(tree_of a other)")
merge=$(git commit-tree -m merge -p "$main" -p "$lane" "$lane^{tree}")
merge2=$(git commit-tree -m merge2 -p "$moved" -p "$lane" "$(tree_of a lane other)")
tree=$(git rev-parse "$lane^{tree}") && [ "${#merge2}" -eq 40 ] || exit 1
mkdir -p "$tmp/srv/o" && git init -q --bare "$tmp/srv/o/r" || exit 1
git push -q "$tmp/srv/o/r" "$lane:refs/heads/lane" "$main:refs/heads/main" || exit 1

# ── (a) ─────────────────────────────────────────────────────────────────
# wait_case NAME HEAD_TREE SLEPT TEXT [VAR=VALUE...]: runs $script on the
# checkout $MERGE; REFS is what the gated ref names before it starts
wait_case()
{
	local name=$1 want="head_tree=$2" slept=$3 text=$4 rc=0 o
	shift 4
	git update-ref --no-deref HEAD "${MERGE:-$merge}"
	git --git-dir="$tmp/srv/o/r" update-ref -d refs/maxine-agents/gated/TASK1
	[ -z "${REF:-}" ] || git --git-dir="$tmp/srv/o/r" update-ref refs/maxine-agents/gated/TASK1 "$REF"
	echo 0 > "$tmp/slept"
	: > "$tmp/output"
	o=$(env GITHUB_OUTPUT="$tmp/output" GITHUB_SERVER_URL="file://$tmp/srv" GITHUB_REPOSITORY=o/r \
		PR_HEAD_REPO=o/r PR_HEAD_SHA="$lane" GATE_WAIT_MINUTES=10 "$@" sh "$script" 2>&1) || rc=$?
	cases=$((cases + 1))
	if [ "$rc" = 0 ] && [ "$(cat "$tmp/output")" = "$want" ] && [ "$(cat "$tmp/slept")" = "$slept" ]; then
		case $o in *"$text; the full suite runs") return 0 ;; esac
	fi
	why="case $name: exit $rc, $(cat "$tmp/output"), waited $(cat "$tmp/slept") s: $o"
	return 1
}
# one_wait NAME: the named case
one_wait()
{
	case $1 in
	gated) REF=$lane wait_case "$1" true 0 "the merge gate passed $lane" ;;
	ref-alone) wait_case "$1" true 180 "the merge gate passed $lane" REF_AT=180 ;;
	other-head) REF=$main wait_case "$1" true 600 "no gated ref after 10 min" ;;
	never) wait_case "$1" true 600 "no gated ref after 10 min" ;;
	main-moved) MERGE=$merge2 REF=$lane wait_case "$1" false 0 "the merge gate passed $lane" ;;
	no-merge) MERGE=$lane REF=$lane wait_case "$1" false 0 "the merge gate passed $lane" ;;
	fork) wait_case "$1" true 0 "a pull request from another repository" PR_HEAD_REPO=x/r ;;
	no-repo) wait_case "$1" true 0 "a pull request from another repository" PR_HEAD_REPO= ;;
	bad-head) wait_case "$1" false 0 "no head commit" PR_HEAD_SHA=.* ;;
	bad-wait) wait_case "$1" true 0 "GATE_WAIT_MINUTES is not a number" GATE_WAIT_MINUTES=x ;;
	unreadable) wait_case "$1" true 0 "the gated refs cannot be read" GITHUB_SERVER_URL="file://$tmp/none" ;;
	hangs) wait_case "$1" true 0 "the gated refs cannot be read" LATE=ls-remote ;;
	*) why="no case $1"; return 1 ;;
	esac
}
script=$WAIT
for c in gated ref-alone other-head never main-moved no-merge fork no-repo bad-head bad-wait unreadable hangs; do
	one_wait "$c" || bad "wait-gated: $why"
done

# ── (b) ─────────────────────────────────────────────────────────────────
other=$(printf '%040d' 1)
# same_case NAME EXIT TEXT [FILE JQ]: the good answers with the one file
# edited by JQ ("-": the file is missing, "text": it is not JSON)
same_case()
{
	local want=$2 text=$3 rc=0 o
	cases=$((cases + 1))
	jq -n --arg t "$tree" '{tree: {sha: $t}}' > "$tmp/fix/commit.json"
	jq -n --arg t "$tree" --arg h "$lane" '{workflow_runs: [{id: 7, event: "pull_request", status: "completed", conclusion: "success",
		head_commit: {tree_id: $t}, repository: {full_name: "o/r"}, head_repository: {full_name: "o/r"},
		head_branch: "lane", head_sha: $h, created_at: "2026-12-21T02:00:00Z"}]}' > "$tmp/fix/runs.json"
	jq -n '{jobs: [{name: "same_tree", conclusion: "skipped"}, {name: "full_suite_passed", conclusion: "success"}]}' > "$tmp/fix/jobs.json"
	jq -n --arg h "$lane" '[{number: 5, base: {ref: "main"}, head: {ref: "lane", sha: $h}, created_at: "2026-12-21T01:00:00Z"}]' > "$tmp/fix/pulls.json"
	jq -n '[{event: "head_ref_deleted"}, {event: "closed"}]' > "$tmp/fix/events.json"
	case ${5:-} in
	'') ;;
	-) rm "$tmp/fix/$4.json" ;;
	text) echo '<html>' > "$tmp/fix/$4.json" ;;
	*) jq "$5" "$tmp/fix/$4.json" > "$tmp/fix/new" && mv "$tmp/fix/new" "$tmp/fix/$4.json" || return 1 ;;
	esac
	o=$(cd "${IN:-$tmp/none}" && GIT_CEILING_DIRECTORIES="$tmp" GH_REPO=o/r bash "$script" "${SHA:-$other}" \
		--workflow "${WF:-macos.yml}" --job full_suite_passed --branch "${BR:-main}" 2>&1) || rc=$?
	if [ "$rc" = "$want" ]; then
		case $o in *"$text"*) return 0 ;; esac
	fi
	why="case $1: exit $rc: $o"
	return 1
}
one_same()
{
	local pr="is not from the one pull request"
	case $1 in
	same) same_case "$1" 0 "pull request run 7 of macos.yml passed job full_suite_passed on tree $tree" ;;
	same-local) IN=$tmp/repo SHA=$lane same_case "$1" 0 "on tree $tree" commit - ;;
	local-differs) IN=$tmp/repo SHA=$moved same_case "$1" 1 "no successful pull request run" ;;
	tree-differs) same_case "$1" 1 "no successful pull request run" commit ".tree.sha = \"$other\"" ;;
	no-runs) same_case "$1" 1 "no successful pull request run" runs '.workflow_runs = []' ;;
	run-failed) same_case "$1" 1 "no successful pull request run" runs '.workflow_runs[0].conclusion = "failure"' ;;
	run-going) same_case "$1" 1 "no successful pull request run" runs '.workflow_runs[0].status = "in_progress"' ;;
	run-of-push) same_case "$1" 1 "no successful pull request run" runs '.workflow_runs[0].event = "push"' ;;
	fork) same_case "$1" 1 "$pr" runs '.workflow_runs[0].head_repository.full_name = "x/r"' ;;
	fork-gone) same_case "$1" 1 "$pr" runs '.workflow_runs[0].head_repository = null' ;;
	job-left-out) same_case "$1" 1 "has no one job" jobs '.jobs[1].conclusion = "skipped"' ;;
	job-failed) same_case "$1" 1 "has no one job" jobs '.jobs[1].conclusion = "failure"' ;;
	job-missing) same_case "$1" 1 "has no one job" jobs 'del(.jobs[1])' ;;
	job-twice) same_case "$1" 1 "has no one job" jobs '.jobs += [{name: "full_suite_passed", conclusion: "failure"}]' ;;
	no-pull) same_case "$1" 1 "$pr" pulls '[]' ;;
	two-pulls) same_case "$1" 1 "$pr" pulls '. + .' ;;
	other-base) same_case "$1" 1 "$pr" pulls '.[0].base.ref = "lane2"' ;;
	other-pull-head) same_case "$1" 1 "$pr" pulls ".[0].head.sha = \"$other\"" ;;
	opened-later) same_case "$1" 1 "$pr" pulls '.[0].created_at = "2026-12-21T03:00:00Z"' ;;
	opened-same) same_case "$1" 1 "$pr" pulls '.[0].created_at = "2026-12-21T02:00:00Z"' ;;
	base-changed) same_case "$1" 1 "$pr" events '. + [{event: "base_ref_changed"}]' ;;
	events-cut) same_case "$1" 1 "$pr" events '[range(100) | {event: "labeled"}]' ;;
	bad-sha) SHA=main same_case "$1" 1 "SHA is not" ;;
	bad-workflow) WF=../macos.yml same_case "$1" 1 "not a workflow file" ;;
	bad-branch) BR=a..b same_case "$1" 1 "not a branch name" ;;
	gone-*) same_case "$1" 1 "failed (exit" "${1#gone-}" - ;;
	text-*) same_case "$1" 1 "failed (exit" "${1#text-}" text ;;
	late-commit) LATE=git/commits same_case "$1" 1 "timed out" ;;
	late-runs) LATE=/workflows/ same_case "$1" 1 "timed out" ;;
	late-jobs) LATE=/jobs same_case "$1" 1 "timed out" ;;
	late-pulls) LATE=/pulls same_case "$1" 1 "timed out" ;;
	late-events) LATE=/events same_case "$1" 1 "timed out" ;;
	*) why="no case $1"; return 1 ;;
	esac
}
export LATE=
script=$SAME
for c in same same-local local-differs tree-differs no-runs run-failed run-going run-of-push fork fork-gone \
	job-left-out job-failed job-missing job-twice no-pull two-pulls other-base other-pull-head \
	opened-later opened-same base-changed events-cut bad-sha bad-workflow bad-branch \
	gone-commit gone-runs gone-jobs gone-pulls gone-events text-commit text-runs text-jobs text-pulls text-events \
	late-commit late-runs late-jobs late-pulls late-events; do
	one_same "$c" || bad "ci-same-tree: $why"
done

# ── the mutants ─────────────────────────────────────────────────────────
# mutant wait|same CASE OLD NEW: the script with the one text OLD made NEW
# fails the case
mutants=0
mutant()
{
	local src=$WAIT s
	[ "$1" = wait ] || src=$SAME
	mutants=$((mutants + 1))
	s=$(cat "$src")
	case $s in
	*"$3"*"$3"*) bad "mutant $2: its text is in the script twice"; return ;;
	*"$3"*) printf '%s\n' "${s%%"$3"*}$4${s#*"$3"}" > "$tmp/mutant.sh" ;;
	*) bad "mutant $2: its text is not in the script"; return ;;
	esac
	script=$tmp/mutant.sh
	! "one_$1" "$2" || bad "mutant $2 of $1 passed its case"
}
if [ "$fails" -eq 0 ]; then
	mutant wait other-head '"^$head${tab}refs' '"refs'
	mutant wait never '[ "$(date +%s)" -lt "$end" ]' true
	mutant wait ref-alone '	sleep 60' "	go 'no gated ref'"
	mutant wait main-moved '	[ "$tested" = "$own" ]' '	true'
	mutant wait fork '[ "${PR_HEAD_REPO:-}" = "${GITHUB_REPOSITORY:-}" ]' true
	mutant wait hangs '		go "the gated refs cannot be read"' '		refs='
	mutant same tree-differs '[ "$rtree" = "$tree" ]' true
	mutant same run-failed ' and .conclusion == "success")' ')'
	mutant same fork '.head_repository.full_name == .repository.full_name' true
	mutant same job-twice '		[ "$(printf '"'%s\\n'"' "$jobs" | grep -c "$tab$job\$")" -ne 1 ]; then' '		false; then'
	mutant same other-base '[ "$base" = "$branch" ] && ' ''
	mutant same other-pull-head ' && [ "$psha" = "$3" ]' ''
	mutant same opened-same '[[ $4 > $opened ]] || return 1' ''
	mutant same base-changed '! printf '"'%s\\n'"' "$ev" | grep -q base_' true
	mutant same text-events '	[ "$rc" -eq 0 ] || run_suite "$3 failed (exit $rc)" >&2' ''
fi
[ "$fails" -eq 0 ] || { echo "$me: $fails failed" >&2; exit 1; }
echo "$me: ok ($cases cases, $mutants mutants refused)"
