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
# (b) .github/scripts/ci-same-tree.sh, on a push to main, exits 0 only when
#     trusted pull request runs passed the named job on every change since
#     the last commit whose push run passed, each on the tree that landed
#     and against the tree of the commit before; on a pull request (--pull,
#     TASK365), only when such a run tested the tree and the base of this
#     run's merge commit, and then it writes that run's id. A run that
#     relied on another counts only through the run it names. Each condition
#     broken alone, each lookup failed or timed out alone, and each bad
#     argument exits 1. A change of texts only (PERF16) exits 1 too, and
#     writes text=true: on a pull request into main, and on a push whose
#     commit before has the push run that a skip needs. The first parent's
#     scripts/text-select.sh judges it, and every doubt writes nothing.
# Then each mutant of the two scripts must fail the case it names.
#
# The needs: and if: lines that use the answers are held by
# tests/check-ci-map.sh. Runs a stub gh that applies the script's own --jq
# program with jq, stubs of timeout, date and sleep, so no time passes, and
# scratch git repositories. No network.
#
# The artifact name that ci-same-tree.sh reads must be the one macos.yml
# gives. Needs bash, git, jq, grep and mktemp. Usage: tests/check-full-suite.sh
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
_ok=0
trap '_rc=$?; rm -rf "${tmp:?}"; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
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
# gh api ENDPOINT --jq PROGRAM: the answer is the entry of fix/FILE.json that
# the commit, run, branch or number in the endpoint names; without one it
# fails, as on a 404
[ "$1" = api ] && [ "$3" = --jq ] || exit 1
e=${2#repos/\{owner\}/\{repo\}/}
case $e in
git/commits/*) f=commits k=${e##*/} ;;
actions/workflows/macos.yml/runs\?event=pull_request\&status=success\&*) f=runs k=all ;;
actions/workflows/macos.yml/runs\?event=push\&branch=main\&head_sha=*) f=pushes k=${e#*head_sha=} k=${k%%&*} ;;
actions/runs/*/jobs\?*) f=jobs k=${e#actions/runs/} k=${k%%/*} ;;
actions/runs/*/artifacts\?*) f=artifacts k=${e#actions/runs/} k=${k%%/*} ;;
pulls\?state=all\&head=o:*\&per_page=100) f=pulls k=${e#*head=o:} k=${k%&*} ;;
*) echo "gh: unexpected endpoint $2" >&2; exit 1 ;;
esac
jq -e --arg k "$k" '.[$k]' "$T/fix/$f.json" > "$T/answer" && jq -r "$4" "$T/answer"
END
chmod +x "$tmp/bin/"*
T=$tmp
PATH=$tmp/bin:$PATH
export T PATH

# the scratch repository: main, a lane on it, main moved on, and the merge
# commits of the lane into each, as a pull request checkout has them
git init -q "$tmp/repo" && cd "$tmp/repo" && git config maintenance.auto false || exit 1
tree_of() { for f; do printf '100644 blob %s\t%s\n' "$(printf %s "$f" | git hash-object -w --stdin)" "$f"; done | git mktree; }
main=$(git commit-tree -m main "$(tree_of a)")
lane=$(git commit-tree -m lane -p "$main" "$(tree_of a lane)")
moved=$(git commit-tree -m moved -p "$main" "$(tree_of a other)")
merge=$(git commit-tree -m merge -p "$main" -p "$lane" "$lane^{tree}")
merge2=$(git commit-tree -m merge2 -p "$moved" -p "$lane" "$(tree_of a lane other)")
tree=$(git rev-parse "$lane^{tree}") && [ "${#merge2}" -eq 40 ] || exit 1
mkdir -p "$tmp/srv/o" && git init -q --bare "$tmp/srv/o/r" && git -C "$tmp/srv/o/r" config maintenance.auto false || exit 1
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
	short-head) wait_case "$1" false 0 "no head commit" PR_HEAD_SHA="${lane%?}" ;;
	bad-wait) wait_case "$1" true 0 "GATE_WAIT_MINUTES is not a number" GATE_WAIT_MINUTES=x ;;
	unreadable) wait_case "$1" true 0 "the gated refs cannot be read" GITHUB_SERVER_URL="file://$tmp/none" ;;
	hangs) wait_case "$1" true 0 "the gated refs cannot be read" LATE=ls-remote ;;
	*) why="no case $1"; return 1 ;;
	esac
}
script=$WAIT
for c in gated ref-alone other-head never main-moved no-merge fork no-repo bad-head short-head bad-wait unreadable hangs; do
	one_wait "$c" || bad "wait-gated: $why"
done

# ── (b) ─────────────────────────────────────────────────────────────────
# The pushed commit c1 is the squash of the branch lane, on c2, the squash
# of the branch ahead, on c3, and so on. Run 7 tested lane on the merge
# commit m7, run 8 tested ahead on m8. ahead1 is the head of ahead: another
# commit than c2, with its tree. lane2 is lane with main merged into it
# after ahead landed: a new head with the same tree, whose merge commit is
# m9, and run 9 is the run of lane2 that relied on run 7.
sha() { printf '%040x' "$1"; }
c1=$(sha 1) c2=$(sha 2) c3=$(sha 3) c4=$(sha 4) c5=$(sha 5) c6=$(sha 6)
gone=$(sha 12) m7=$(sha 7) m8=$(sha 8) lane1=$(sha 9) ahead1=$(sha 10) part=$(sha 11)
m9=$(sha 13) lane2=$(sha 14)
t1=$(sha 101) t2=$(sha 102) t3=$(sha 103) t9=$(sha 109)
mkdir "$tmp/good" || exit 1
jq -n --arg c1 "$c1" --arg c2 "$c2" --arg c3 "$c3" --arg c4 "$c4" --arg c5 "$c5" --arg c6 "$c6" --arg gone "$gone" --arg m7 "$m7" --arg m8 "$m8" \
	--arg lane "$lane1" --arg ahead "$ahead1" --arg part "$part" --arg m9 "$m9" --arg lane2 "$lane2" --arg t1 "$t1" --arg t2 "$t2" --arg t3 "$t3" --arg t9 "$t9" '
	def commit($t; $p): {tree: {sha: $t}, parents: [$p[] | {sha: .}]};
	{($c1): commit($t1; [$c2]), ($c2): commit($t2; [$c3]), ($c3): commit($t3; [$c4]), ($c4): commit($t3; [$c5]),
	($c5): commit($t3; [$c6]), ($c6): commit($t3; [$gone]), ($m7): commit($t1; [$c2, $lane]), ($m8): commit($t2; [$c3, $ahead]), ($m9): commit($t1; [$c2, $lane2]),
	($lane): commit($t1; [$ahead]), ($ahead): commit($t2; [$c3]), ($part): commit($t9; [$c2])}' > "$tmp/good/commits.json"
jq -n --arg t1 "$t1" --arg t2 "$t2" --arg lane "$lane1" --arg ahead "$ahead1" '
	def run($i; $t; $b; $h): {id: $i, event: "pull_request", status: "completed", conclusion: "success", head_commit: {tree_id: $t},
		repository: {full_name: "o/r"}, head_repository: {full_name: "o/r"}, head_branch: $b, head_sha: $h, created_at: "2026-12-21T02:00:00Z", run_attempt: 1};
	{all: {workflow_runs: [run(7; $t1; "lane"; $lane), run(8; $t2; "ahead"; $ahead)]}}' > "$tmp/good/runs.json"
jq -n --arg c2 "$c2" --arg c3 "$c3" --arg c4 "$c4" --arg c5 "$c5" --arg c6 "$c6" '[$c2, $c3, $c4, $c5, $c6]
	| map({key: ., value: {workflow_runs: [{event: "push", head_branch: "main", head_sha: ., status: "completed", conclusion: "success", run_attempt: 1}]}})
	| from_entries' > "$tmp/good/pushes.json"
jq -n '["7", "8"] | map({key: ., value: {jobs: [{name: "same_tree", conclusion: "success", steps: [{name: "Set up job", conclusion: "success"}]},
	{name: "full_suite_passed", conclusion: "success", steps: [{name: "Set up job", conclusion: "success"}, {name: "The suite ran in run \(.)", conclusion: "success"}]}]}})
	| from_entries' > "$tmp/good/jobs.json"
jq -n --arg m7 "$m7" --arg m8 "$m8" '{"7": $m7, "8": $m8} | map_values({artifacts: [{name: "other"}, {name: "quake2-macos-\(.)"}]})' > "$tmp/good/artifacts.json"
jq -n --arg lane "$lane1" --arg ahead "$ahead1" '{lane: $lane, ahead: $ahead} | with_entries(.key as $b
	| .value |= [{number: (if $b == "lane" then 5 else 6 end), base: {ref: "main"}, head: {ref: $b, sha: .}, created_at: "2026-12-21T01:00:00Z"}])' > "$tmp/good/pulls.json"

# same_case NAME EXIT TEXT [FILE JQ]...: the good answers, each named file
# edited by its JQ ("-": the file is missing, "text": it is not JSON). PULL
# is the pull request that asks; RELIES the run id the script must write, and
# without one it must write nothing, but text=true with TEXTS. AT is the
# directory it runs in, one that is no checkout without it
same_case()
{
	local name=$1 want=$2 text=$3 rc=0 o f
	shift 3
	cases=$((cases + 1))
	cp "$tmp/good/"*.json "$tmp/fix/" || return 1
	while [ $# -ge 2 ]; do
		f=$tmp/fix/$1.json
		case $2 in
		-) rm "$f" ;;
		text) echo '<html>' > "$f" ;;
		*) jq "$2" "$f" > "$tmp/fix/new" && mv "$tmp/fix/new" "$f" || { why="case $name: its edit of $1 failed"; return 1; } ;;
		esac
		shift 2
	done
	: > "$tmp/output"
	o=$(cd "${AT:-$tmp/none}" && GIT_CEILING_DIRECTORIES="$tmp" GH_REPO=o/r GITHUB_OUTPUT="$tmp/output" bash "$script" "${SHA:-$c1}" \
		--workflow "${WF:-macos.yml}" --job full_suite_passed --branch "${BR:-main}" ${PULL:+--pull "$PULL"} 2>&1) || rc=$?
	if [ "$rc" = "$want" ] && [ "$(cat "$tmp/output")" = "${RELIES:+relies_on=$RELIES}${TEXTS:+text=true}" ]; then
		case $o in *"$text"*) return 0 ;; esac
	fi
	why="case $name: exit $rc, wrote '$(cat "$tmp/output")': $o"
	return 1
}
# pull_case NAME EXIT TEXT [FILE JQ]...: pull request 5 asks on its new head
# lane2, whose merge commit is m9. The push runs are gone: nothing asks for them
pull_case()
{
	local name=$1 want=$2 text=$3
	shift 3
	SHA=$m9 PULL=${PULL:-5} same_case "$name" "$want" "$text" pushes - pulls ".lane[0].head.sha = \"$lane2\"" "$@"
}
# the edits that add run 9
with9="runs .all.workflow_runs|=[.[0]|(.id=9|.head_sha=\"$lane2\")]+. jobs .[\"9\"]=.[\"7\"] artifacts .[\"9\"]={artifacts:[]}"
# rely_case NAME EXIT TEXT [FILE JQ]...: lane2 landed as c1, and run 9 of it
# relied on run 7
rely_case()
{
	local name=$1 want=$2 text=$3
	shift 3
	# shellcheck disable=SC2086 # the edits hold no blank
	same_case "$name" "$want" "$text" pulls ".lane[0].head.sha = \"$lane2\"" $with9 "$@"
}
# text_repo KIND: a checkout, $tmp/texts, whose commit changes a text of its
# first parent, and what KIND says beside it. With PULL it is the merge of that
# commit into a main that has moved on, in a file that is no text
text_repo()
{
	rm -rf "${tmp:?}/texts" && mkdir -p "$tmp/texts/scripts" "$tmp/texts/src" && cd "$tmp/texts" &&
		git init -q -b main && git config maintenance.auto false && cp "$top/scripts/text-select.sh" scripts/ &&
		echo a | tee README.md NOTES.md > src/a.c || return 1
	case $1 in
	no-select) rm scripts/text-select.sh ;;
	silent) echo : > scripts/text-select.sh ;;
	esac
	git add . && git commit -q -m base && git checkout -q -b lane && echo b >> README.md || return 1
	case $1 in
	code) echo b >> src/a.c ;;
	own) echo b >> src/a.c && echo 'echo check-doc-links.sh' > scripts/text-select.sh ;;
	gone) rm README.md ;;
	renamed) mkdir -p docs/analysis && git mv src/a.c docs/analysis/a.md ;;
	esac
	git commit -q -a -m lane || return 1
	[ -z "${PULL:-}" ] || [ "$1" = no-merge ] ||
		{ git checkout -q main && echo c >> NOTES.md && git commit -q -a -m moved && git merge -q --no-ff -m merge lane; } || return 1
	[ "$1" != shallow ] || git rev-parse HEAD > .git/shallow
}
# text_case NAME EXIT TEXT KIND [FILE JQ]...: that commit is pushed on c2, or
# asks as a pull request. No run has its tree
text_case()
{
	local name=$1 want=$2 text=$3 at
	(text_repo "$4") > /dev/null 2>&1 && at=$(git -C "$tmp/texts" rev-parse HEAD) || { why="case $name: no repository"; return 1; }
	shift 4
	AT=$tmp/texts SHA=${SHA:-$at} same_case "$name" "$want" "$text" commits ".[\"$at\"] = .[\"$part\"]" "$@"
}
one_same()
{
	local pr="is not from the one pull request" none="no successful pull request run" one="does not name the one commit it tested"
	local base="tested its change against tree" red="the commit before $c1, did not pass"
	local run='.all.workflow_runs[0]' job='.["7"].jobs' made='.["7"].artifacts' pull='.lane[0]' push=".[\"$c2\"].workflow_runs"
	local stop="$push[0].conclusion = \"cancelled\"" go="$push[0] |= (.status = \"in_progress\" | .conclusion = null)"
	local again="$push[0].run_attempt = 2"
	local no8='del(.all.workflow_runs[1])' named='.["7"].jobs[1].steps[1].name'
	case $1 in
	same) same_case "$1" 0 "passed job full_suite_passed on every change since $c2," ;;
	tree-differs) same_case "$1" 1 "$none" commits ".[\"$c1\"].tree.sha = \"$t9\"" ;;
	no-runs) same_case "$1" 1 "$none" runs '.all.workflow_runs = []' ;;
	run-failed) same_case "$1" 1 "$none" runs "$run.conclusion = \"failure\"" ;;
	run-going) same_case "$1" 1 "$none" runs "$run.status = \"in_progress\"" ;;
	run-of-push) same_case "$1" 1 "$none" runs "$run.event = \"push\"" ;;
	fork) same_case "$1" 1 "$pr" runs "$run.head_repository.full_name = \"x/r\"" ;;
	fork-gone) same_case "$1" 1 "$pr" runs "$run.head_repository = null" ;;
	job-left-out) same_case "$1" 1 "has no one job" jobs "${job}[1].conclusion = \"skipped\"" ;;
	job-failed) same_case "$1" 1 "has no one job" jobs "${job}[1].conclusion = \"failure\"" ;;
	job-missing) same_case "$1" 1 "has no one job" jobs "del(${job}[1])" ;;
	job-twice) same_case "$1" 1 "has no one job" jobs "$job += [{name: \"full_suite_passed\", conclusion: \"failure\"}]" ;;
	no-pull) same_case "$1" 1 "$pr" pulls '.lane = []' ;;
	two-pulls) same_case "$1" 1 "$pr" pulls '.lane += .lane' ;;
	other-base) same_case "$1" 1 "$pr" pulls "$pull.base.ref = \"lane2\"" ;;
	other-pull-head) same_case "$1" 1 "$pr" pulls "$pull.head.sha = \"$t9\"" ;;
	other-pull-branch) same_case "$1" 1 "$pr" pulls "$pull.head.ref = \"lane2\"" ;;
	opened-later) same_case "$1" 1 "$pr" pulls "$pull.created_at = \"2026-12-21T03:00:00Z\"" ;;
	opened-same) same_case "$1" 1 "$pr" pulls "$pull.created_at = \"2026-12-21T02:00:00Z\"" ;;
	# "9" sorts after every time
	bad-time) same_case "$1" 1 "$pr" runs "$run.created_at = \"9\"" ;;
	# a branch name that would end the query's head=
	bad-lane) same_case "$1" 1 "$pr" runs "$run.head_branch = \"lane&x\"" pulls '.["lane&x"] = .lane | .["lane&x"][0].head.ref = "lane&x"' ;;
	# three and four runs of a fork, then the good one
	fourth-run) same_case "$1" 0 "since $c2," runs ".all.workflow_runs |= [range(3) as \$i | .[0] | .head_repository = null] + ." ;;
	fifth-run) same_case "$1" 1 "more than 4 pull request runs" runs ".all.workflow_runs |= [range(4) as \$i | .[0] | .head_repository = null] + ." ;;
	# a run whose first attempt ended red and whose second passed
	run-again) same_case "$1" 0 "since $c2," runs "$run.run_attempt = 2" ;;
	# the job names the run that ran the suite: none, and two
	no-run-named) same_case "$1" 1 "has no one job" jobs "$named = \"Report\"" ;;
	two-runs-named) same_case "$1" 1 "has no one job" jobs "$named = \"The suite ran in run 7 8\"" ;;
	# what the run tested: the base was the branch ahead, which landed as c2;
	# the base was set to the lane's own head, or to a branch that holds a
	# part of the change; the merge commit had another tree; no artifact, or
	# two, name it
	stacked) same_case "$1" 0 "since $c2," commits ".[\"$m7\"].parents[0].sha = \"$ahead1\"" ;;
	base-own-head) same_case "$1" 1 "$base $t1," commits ".[\"$m7\"].parents[0].sha = \"$lane1\"" ;;
	base-has-part) same_case "$1" 1 "$base $t9," commits ".[\"$m7\"].parents[0].sha = \"$part\"" ;;
	merge-differs) same_case "$1" 1 "run 7 tested tree $t9" commits ".[\"$m7\"].tree.sha = \"$t9\"" ;;
	no-artifact) same_case "$1" 1 "$one" artifacts "del(${made}[1])" ;;
	two-artifacts) same_case "$1" 1 "$one" artifacts "$made += [{name: \"quake2-macos-$m8\"}]" ;;
	artifact-twice) same_case "$1" 0 "since $c2," artifacts "$made += $made" ;;
	# how the push run of the commit before ended
	before-failed) same_case "$1" 1 "$red" pushes "$push[0].conclusion = \"failure\"" ;;
	before-none) same_case "$1" 1 "$red" pushes "$push = []" ;;
	before-twice) same_case "$1" 1 "$red" pushes "$push += [$push[0] | .conclusion = \"failure\"]" ;;
	before-stopped) same_case "$1" 0 "on every change since $c3," pushes "$stop" ;;
	before-going) same_case "$1" 0 "on every change since $c3," pushes "$go" ;;
	before-stopped-new) same_case "$1" 1 "$c2: $none" pushes "$stop" runs "$no8" ;;
	before-going-new) same_case "$1" 1 "$c2: $none" pushes "$go" runs "$no8" ;;
	# a later attempt: an earlier one ended without success
	before-stopped-again) same_case "$1" 1 "$red" pushes "$stop | $again" ;;
	before-going-again) same_case "$1" 1 "$red" pushes "$go | $again" ;;
	# two push runs, the second unfinished: no one line of the answer decides
	before-twice-going) same_case "$1" 1 "$red" pushes "$push += [$push[0] | .status = \"in_progress\" | .conclusion = null] | $push[0].conclusion = \"failure\"" ;;
	before-stopped-stacked) same_case "$1" 1 "$c2: run 8 $base $t9," pushes "$stop" commits ".[\"$m8\"].parents[0].sha = \"$part\"" ;;
	second-before-failed) same_case "$1" 1 "the commit before $c2, did not pass" pushes "$stop | .[\"$c3\"].workflow_runs[0].conclusion = \"failure\"" ;;
	# every commit has one tree and the one run, and no push run ended well
	long-walk) same_case "$1" 1 "more than 4 pull request runs" pushes 'map_values(.workflow_runs[0].conclusion = "cancelled")' commits "map_values(.tree.sha = \"$t1\")" ;;
	# main, when the landed head's run relied on run 7: the run that ran the
	# suite is the one named, and every rule holds for it too
	relied) rely_case "$1" 0 "runs 7 of macos.yml passed" ;;
	# a third head, whose run 10 names run 7 as run 9 does: nothing asks for 9
	relied-twice) rely_case "$1" 0 "runs 7 of macos.yml passed" runs ".all.workflow_runs |= [.[0] | .id = 10 | .head_sha = \"$m8\"] + ." \
		jobs '.["10"] = .["9"] | del(.["9"])' pulls "$pull.head.sha = \"$m8\"" ;;
	relied-failed) rely_case "$1" 1 "run 9 relies on run 7," runs '.all.workflow_runs[1].conclusion = "failure"' ;;
	relied-loop) rely_case "$1" 1 "run 7 relies on run 9," jobs "$named = \"The suite ran in run 9\"" ;;
	relied-other-pull) rely_case "$1" 1 "run 7 on tree $t1 $pr" runs '.all.workflow_runs[1].head_branch = "ahead"' ;;
	relied-old-head) rely_case "$1" 1 "run 7 on tree $t1 $pr" pulls "$pull.head.sha = \"$t9\"" ;;
	relied-base) rely_case "$1" 1 "run 7 $base $t9," commits ".[\"$m7\"].parents[0].sha = \"$part\"" ;;
	# a pull request asks (TASK365)
	pull) RELIES=7 pull_case "$1" 0 "run 7 of macos.yml passed job full_suite_passed on the tree and the base of $m9" ;;
	pull-into-lane) RELIES=7 BR=ahead pull_case "$1" 0 "run 7 of" pulls "$pull.base.ref = \"ahead\"" ;;
	# run 9 of an earlier head relied on run 7: a third head names run 7
	# shellcheck disable=SC2086 # the edits hold no blank
	pull-again) RELIES=7 pull_case "$1" 0 "run 7 of" $with9 ;;
	# the run of another pull request, that has the run's head still, or not
	pull-from-other) RELIES=7 PULL=6 pull_case "$1" 0 "run 7 of" pulls "$pull.head.sha = \"$lane1\"" ;;
	pull-from-other-moved) PULL=6 pull_case "$1" 1 "$pr" ;;
	pull-tree-differs) pull_case "$1" 1 "$none" commits ".[\"$m9\"].tree.sha = \"$t9\"" ;;
	# another base: the paths that choose the checks and mutants differ
	pull-selection-differs) pull_case "$1" 1 "$base $t2," commits ".[\"$m9\"].parents[0].sha = \"$c3\"" ;;
	# the run's merge commit had another tree than its head: another workflow
	pull-workflow-differs) pull_case "$1" 1 "run 7 tested tree $t9" commits ".[\"$m7\"].tree.sha = \"$t9\"" ;;
	pull-run-failed) pull_case "$1" 1 "$none" runs "$run.conclusion = \"failure\"" ;;
	pull-run-cancelled) pull_case "$1" 1 "$none" runs "$run.conclusion = \"cancelled\"" ;;
	pull-run-going) pull_case "$1" 1 "$none" runs "$run.status = \"in_progress\"" ;;
	pull-fork) pull_case "$1" 1 "$pr" runs "$run.head_repository.full_name = \"x/r\"" ;;
	pull-job-left-out) pull_case "$1" 1 "has no one job" jobs "${job}[1].conclusion = \"skipped\"" ;;
	pull-two-pulls) pull_case "$1" 1 "$pr" pulls '.lane += .lane' ;;
	pull-other-base) pull_case "$1" 1 "$pr" pulls "$pull.base.ref = \"ahead\"" ;;
	pull-gone-*) pull_case "$1" 1 "failed (exit" "${1#pull-gone-}" - ;;
	pull-late) LATE=event=pull_request pull_case "$1" 1 "the run lookup of macos.yml timed out" ;;
	bad-pull) PULL=x pull_case "$1" 1 "--pull is not a number" ;;
	# a change of texts only (PERF16): the short check, never "passed"
	text) TEXTS=1 text_case "$1" 1 "of texts only, and every other one since $c2," text ;;
	text-tested) text_case "$1" 0 "since $c2," text commits "map_values(if .tree.sha == \"$t9\" then .tree.sha = \"$t1\" else . end)" ;;
	text-code | text-own | text-gone | text-renamed | text-no-select | text-silent | text-shallow) text_case "$1" 1 "$none" "${1#text-}" ;;
	text-other-head) SHA=$part text_case "$1" 1 "$none" text ;;
	# the push run of the commit before: red, none, and cancelled by this one,
	# with a change that a pull request tested and with one that none did
	text-before-failed) text_case "$1" 1 "did not pass" text pushes "$push[0].conclusion = \"failure\"" ;;
	text-before-none) text_case "$1" 1 "did not pass" text pushes "$push = []" ;;
	text-before-stopped) TEXTS=1 text_case "$1" 1 "since $c3, whose push run passed, was tested by pull request runs 8" text pushes "$stop" ;;
	text-before-stopped-new) text_case "$1" 1 "$c2: $none" text pushes "$stop" runs "$no8" ;;
	# a pull request of texts makes no lookup; into another branch it asks for
	# a run, as any other does
	pull-text) TEXTS=1 PULL=5 text_case "$1" 1 "of texts only" text commits - runs - ;;
	pull-text-into-lane) PULL=5 BR=ahead text_case "$1" 1 "$none" text ;;
	pull-text-code | pull-text-own | pull-text-no-merge) PULL=5 text_case "$1" 1 "$none" "${1#pull-text-}" ;;
	bad-sha) SHA=main same_case "$1" 1 "SHA is not" ;;
	bad-workflow) WF=../macos.yml same_case "$1" 1 "not a workflow file" ;;
	bad-branch) BR=a..b same_case "$1" 1 "not a branch name" ;;
	gone-c1) same_case "$1" 1 "the lookup of commit $c1 failed" commits "del(.[\"$c1\"])" ;;
	gone-c2) same_case "$1" 1 "the lookup of commit $c2 failed" commits "del(.[\"$c2\"])" ;;
	gone-merge) same_case "$1" 1 "the lookup of commit $m7 failed" commits "del(.[\"$m7\"])" ;;
	gone-base) same_case "$1" 1 "the lookup of commit $ahead1 failed" commits ".[\"$m7\"].parents[0].sha = \"$ahead1\" | del(.[\"$ahead1\"])" ;;
	no-parent) same_case "$1" 1 "commit $c1 has no tree and parent" commits ".[\"$c1\"].parents = []" ;;
	gone-*) same_case "$1" 1 "failed (exit" "${1#gone-}" - ;;
	text-*) same_case "$1" 1 "failed (exit" "${1#text-}" text ;;
	late-commits) LATE=git/commits same_case "$1" 1 "the lookup of commit $c1 timed out" ;;
	late-runs) LATE=event=pull_request same_case "$1" 1 "the run lookup of macos.yml timed out" ;;
	late-pushes) LATE=event=push same_case "$1" 1 "the lookup of the push run of $c2 timed out" ;;
	late-jobs) LATE=/jobs same_case "$1" 1 "the job lookup of run 7 timed out" ;;
	late-pulls) LATE=/pulls same_case "$1" 1 "the pull request lookup timed out" ;;
	late-artifacts) LATE=/artifacts same_case "$1" 1 "the artifact lookup of run 7 timed out" ;;
	*) why="no case $1"; return 1 ;;
	esac
}
export LATE=
grep -qxF '        name: quake2-macos-${{github.sha}}' "$top/.github/workflows/macos.yml" ||
	bad "macos.yml does not name its build artifact after the commit it tested; ci-same-tree.sh reads that name"
script=$SAME
for c in same tree-differs no-runs run-failed run-going run-of-push fork fork-gone \
	job-left-out job-failed job-missing job-twice no-pull two-pulls other-base other-pull-head other-pull-branch \
	opened-later opened-same bad-time bad-lane fourth-run fifth-run run-again no-run-named two-runs-named \
	stacked base-own-head base-has-part merge-differs no-artifact two-artifacts artifact-twice \
	before-failed before-none before-twice before-stopped before-going before-stopped-new before-going-new \
	before-stopped-again before-going-again before-twice-going \
	before-stopped-stacked second-before-failed long-walk \
	relied relied-twice relied-failed relied-loop relied-other-pull relied-old-head relied-base \
	pull pull-into-lane pull-again pull-from-other pull-from-other-moved pull-tree-differs \
	pull-selection-differs pull-workflow-differs pull-run-failed pull-run-cancelled pull-run-going pull-fork \
	pull-job-left-out pull-two-pulls pull-other-base \
	text text-tested text-code text-own text-gone text-renamed text-no-select text-silent text-shallow text-other-head \
	text-before-failed text-before-none text-before-stopped text-before-stopped-new \
	pull-text pull-text-into-lane pull-text-code pull-text-own pull-text-no-merge \
	pull-gone-commits pull-gone-runs pull-gone-jobs pull-gone-pulls pull-gone-artifacts pull-late bad-pull bad-sha bad-workflow bad-branch \
	gone-c1 gone-c2 gone-merge gone-base no-parent gone-runs gone-pushes gone-jobs gone-pulls gone-artifacts \
	text-commits text-runs text-pushes text-jobs text-pulls text-artifacts \
	late-commits late-runs late-pushes late-jobs late-pulls late-artifacts; do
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
	mutant wait never ' -lt "$end" ]' ' -gt 0 ]'
	mutant wait ref-alone 'while :; do' 'for _ in 1; do'
	mutant wait main-moved '	[ "$tested" = "$own" ]' '	true'
	mutant wait fork '[ "${PR_HEAD_REPO:-}" = "${GITHUB_REPOSITORY:-}" ]' true
	mutant wait hangs '		go "the gated refs cannot be read"' '		refs='
	mutant wait short-head '[ "${#head}" -eq 40 ]' true
	mutant same tree-differs '[ "$rtree" = "$1" ]' true
	mutant same run-failed ' and .conclusion == "success")' ')'
	mutant same fork '.head_repository.full_name == .repository.full_name' true
	mutant same run-again ' and .conclusion == "success")' ' and .conclusion == "success" and .run_attempt == 1)'
	mutant same job-left-out '${tab}success${tab}' '${tab}[a-z]*${tab}'
	mutant same job-twice '"$tab$job\$")' '"$tab$job\$" | head -n 1)'
	mutant same no-run-named '^([0-9]+)$' '^([0-9]*)$'
	mutant same two-runs-named '"^([0-9]+)' '"([0-9]+)'
	mutant same other-base '[ "$base" = "$branch" ] && ' ''
	mutant same other-pull-branch ' && [ "$pref" = "$2" ]' ''
	mutant same other-pull-head '[ "$psha" = "$3" ] || [ "$number" = "$5" ]' true
	mutant same opened-same '[[ $4 > $opened ]]' ''
	mutant same bad-time '[[ "$4 $opened" =~ $times_re ]]' true
	mutant same bad-lane ' && is_ref "$2" ||' ' ||'
	mutant same fifth-run '[ "$n" -le 4 ]' true
	mutant same long-walk '	local id rtree' '	n=0; local id rtree'
	mutant same base-own-head '[ "${base% *}" != "$2" ]' false
	mutant same base-has-part '[ "${base% *}" != "$2" ]' '[ "${base% *}" = "$1" ]'
	mutant same stacked '[ "${base% *}" != "$2" ]' '[ "${got#* }" != "$before" ]'
	mutant same merge-differs '[ "${got% *}" != "$1" ]' false
	mutant same two-artifacts '! is_sha "$merge"' 'merge=${merge%% *}; false'
	mutant same before-failed '*) run_suite "the push run' '*) : "the push run'
	mutant same before-none '	case $state in' '	case ${state:-push $branch $before completed success 1} in'
	mutant same before-stopped-new '"push $branch $before completed success "*) break' '"push $branch $before completed "[sc]*) break'
	mutant same before-going-new '"push $branch $before completed success "*) break' '*" success "* | *" null 1") break'
	mutant same before-stopped-again '"push $branch $before completed cancelled 1"' '"push $branch $before completed cancelled "*'
	mutant same before-going-again '"push $branch $before "*" null 1")' '"push $branch $before "*" null "*)'
	mutant same before-twice-going '!= *$'"'\\n'"'* ]]' '!= *"success "*$'"'\\n'"'* ]]'
	mutant same second-before-failed '	at=$before now=$was' '	break'
	mutant same relied 'only=$suite of=$number' 'only=$suite'
	mutant same relied-twice '[ "$id" = "${only:-$id}" ]' true
	mutant same relied-failed '[ "$suite" != "$id" ]' false
	mutant same relied-loop '[ "$suite" != "$id" ]' '[ "$suite" != "$id" ] && [ -z "$only" ]'
	mutant same relied-other-pull '[ "$number" = "$5" ]' '[ -n "$only" ]'
	mutant same relied-old-head '[ "$number" = "$5" ]' '[ "$number" = 5 ]'
	mutant same relied-base '[ "${base% *}" != "$2" ]' '[ -z "$only" ] && [ "${base% *}" != "$2" ]'
	mutant same pull '[ "$psha" = "$3" ] || [ "$number" = "$5" ]' '[ "$psha" = "$3" ]'
	mutant same pull-again 'only=$suite of=$number' 'ran=" $id"; return 0'
	mutant same pull-from-other '[ "$psha" = "$3" ] || ' ''
	mutant same pull-from-other-moved '[ "$number" = "$5" ]' '[ "$5" != none ]'
	mutant same pull-tree-differs '[ "$rtree" = "$1" ]' true
	mutant same pull-selection-differs '[ "${base% *}" != "$2" ]' '[ "$pull" = none ] && [ "${base% *}" != "$2" ]'
	mutant same pull-workflow-differs '[ "${got% *}" != "$1" ]' false
	mutant same pull-run-failed ' and .conclusion == "success")' ')'
	mutant same pull-run-cancelled ' and .conclusion == "success")' ' and .conclusion != "failure")'
	mutant same pull-run-going ' and .status == "completed"' ''
	mutant same pull-fork '.head_repository.full_name == .repository.full_name' true
	mutant same pull-job-left-out '${tab}success${tab}' '${tab}[a-z]*${tab}'
	mutant same pull-two-pulls 'grep -c .)" -eq 1 ]' 'grep -c .)" -ge 1 ]'
	mutant same pull-other-base '[ "$base" = "$branch" ] && ' ''
	mutant same pull-gone-artifacts '	[ "$rc" -eq 0 ] || run_suite "$3 failed (exit $rc)" >&2' ''
	mutant same text-artifacts '	[ "$rc" -eq 0 ] || run_suite "$3 failed (exit $rc)" >&2' ''
	# a change of texts only (PERF16)
	mutant same text $'"$1"\n\texit 1' $'"$1"\n\t_ok=1\n\texit 0'
	mutant same text-tested 'tested "${now% *}" "${was% *}" || {' '{'
	mutant same text-code ' || names=' ' || names=any'
	mutant same text-own 'git show HEAD^1:scripts' 'git show HEAD:scripts'
	mutant same text-renamed 'diff --no-renames --no-relative' 'diff --no-relative'
	mutant same text-silent '[ -n "$names" ]' true
	mutant same text-other-head ' && [ "$(git rev-parse -q --verify HEAD)" = "$sha" ]' ''
	mutant same text-before-failed 'text=used; }' 'short ""; }'
	mutant same text-before-stopped-new '"$text:$at" = "yes:$sha"' '"$text" != no'
	mutant same pull-text '-z HEAD^1 HEAD' '-z HEAD^2 HEAD'
	mutant same pull-text-into-lane '[ "$branch" = main ] && ' ''
	mutant same pull-text-no-merge '[ "$pull" = none ] || git rev-parse' 'true || git rev-parse'
fi
[ "$fails" -eq 0 ] || { echo "$me: $fails failed" >&2; exit 1; }
echo "$me: ok ($cases cases, $mutants mutants refused)" && _ok=1
