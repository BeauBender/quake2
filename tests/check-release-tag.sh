#!/bin/bash
# scripts/release-tag.sh (TASK356, doc/070_packaging.md "Making a release"):
# a release tag goes only on a commit of main that the nightly full run
# verified. The good answer is a scheduled run of .github/workflows/macos.yml
# with the jobs that the workflow file itself gives, read here with ruby's
# yaml, each with the label an odd attempt asks for: a job that is added,
# renamed or dropped there, or another image of the fast job (FIX498), and not
# in the script, fails this check. Then each condition broken alone, and each lookup that
# fails, is refused, and the refusal names the newest releasable commit, or
# says that there is none, or that it cannot tell. No case makes a tag but
# the one with --create, and none makes one in the origin.
# Then each mutant of the script must fail the case it names.
#
# Runs a stub gh that applies the script's own --jq program with jq, and
# scratch git repositories. No network. Needs bash, git, jq, ruby, mktemp.
# Usage: tests/check-release-tag.sh
set -u
LC_ALL=C
export LC_ALL
unset GIT_DIR GIT_WORK_TREE GIT_INDEX_FILE GIT_OBJECT_DIRECTORY GH_REPO GH_HOST
GIT_CONFIG_GLOBAL=/dev/null GIT_CONFIG_NOSYSTEM=1
GIT_AUTHOR_NAME=t GIT_AUTHOR_EMAIL=t@example.invalid
GIT_COMMITTER_NAME=t GIT_COMMITTER_EMAIL=t@example.invalid
export GIT_CONFIG_GLOBAL GIT_CONFIG_NOSYSTEM GIT_AUTHOR_NAME GIT_AUTHOR_EMAIL GIT_COMMITTER_NAME GIT_COMMITTER_EMAIL
cd "$(dirname "$0")/.." || exit 1
me=check-release-tag
SCRIPT=$PWD/scripts/release-tag.sh
for tool in jq ruby; do
	command -v "$tool" > /dev/null 2>&1 || { echo "$me: $tool is needed" >&2; exit 1; }
done
[ -f "$SCRIPT" ] || { echo "$me: scripts/release-tag.sh is missing" >&2; exit 1; }
tmp=$(mktemp -d "${TMPDIR:-/tmp}/release-tag.XXXXXX") || exit 1
trap 'rm -rf "${tmp:?}"' EXIT
trap 'exit 1' HUP INT TERM
fails=0 cases=0
bad()
{
	echo "$me: $*" >&2
	fails=$((fails + 1))
}

# the stub: gh api ENDPOINT --jq PROGRAM answers with fix/runs.json or
# fix/jobs-ID.json; without the file it fails, as on a 404. It chooses the
# repository as gh does: $GH_REPO, else the remote upstream before origin. Any
# but that of origin has the answers in other/, where run 13 is on c4
mkdir -p "$tmp/bin" "$tmp/fix" "$tmp/good" "$tmp/other" "$tmp/repo/scripts" || exit 1
cat > "$tmp/bin/gh" <<'END'
#!/bin/sh
[ "$1" = api ] && [ "$3" = --jq ] || exit 1
e=${2#repos/\{owner\}/\{repo\}/actions/}
case $e in
workflows/macos.yml/runs\?event=schedule\&per_page=100) f=runs ;;
runs/*/jobs\?per_page=100) f=${e#runs/} f=jobs-${f%%/*} ;;
*) echo "gh: unexpected endpoint $2" >&2; exit 1 ;;
esac
origin=$(git remote get-url origin)
[ "${GH_REPO:-$(git remote get-url upstream)}" = "$origin" ] && d=fix || d=other
[ -z "${GH_HOST:-}" ] || d=other
jq -r "$4" "$T/$d/$f.json"
END
chmod +x "$tmp/bin/gh"
T=$tmp
PATH=$tmp/bin:$PATH
export T PATH

# the scratch clone: c1 to c4 on main, c4 newer than the last nightly run,
# and the head of a pull request on c3. The origin has the tag v0. The clone
# has the remote upstream too, as FORK.md says. second.git is another clone of
# the origin, for the case git-dir.
git init -q --bare "$tmp/origin" && git -C "$tmp/origin" config maintenance.auto false || exit 1
git init -q "$tmp/repo" && cd "$tmp/repo" && git config maintenance.auto false || exit 1
empty=$(git mktree < /dev/null)
c1=$(git commit-tree -m 1 "$empty")
c2=$(git commit-tree -m 2 -p "$c1" "$empty")
c3=$(git commit-tree -m 3 -p "$c2" "$empty")
c4=$(git commit-tree -m 4 -p "$c3" "$empty")
pull=$(git commit-tree -m pull -p "$c3" "$empty")
[ "${#pull}" -eq 40 ] && git remote add origin "$tmp/origin" &&
	git push -q origin "$c4:refs/heads/main" "$pull:refs/heads/lane" "$c1:refs/tags/v0" &&
	git fetch -q --no-tags origin && git remote add upstream "$tmp/upstream" || exit 1
git init -q --bare "$tmp/second.git" && git -C "$tmp/second.git" config maintenance.auto false &&
	git -C "$tmp/second.git" remote add origin "$tmp/origin" && git -C "$tmp/second.git" fetch -q --no-tags origin || exit 1

# the good answers: run 13 on c3 and run 12 on c2, the jobs of both as
# macos.yml reports them on the first attempt of its schedule, and an older run
# that failed
ruby --disable-gems -ryaml -rjson -e '
	jobs = YAML.safe_load(File.read(ARGV[0]), aliases: true)["jobs"].flat_map do |id, j|
		m = j.dig("strategy", "matrix") || {}
		legs = m["include"] ? m["include"].map(&:values) : m.values.first.to_a.map { |v| [v] }
		skip = j["if"].to_s =~ /github\.event_name (!= \x27schedule\x27|== \x27pull_request\x27)/
		image = j["runs-on"][/ \|\| \x27([^\x27]*)\x27 \}\}\z/, 1] || j["runs-on"]
		names = skip || legs.empty? ? [[j["name"] || id, image]] : legs.map { |l| [id + " (" + l.join(", ") + ")", image == "${{ matrix.runner }}" ? l.last : image] }
		names.map { |n, i| { name: n, conclusion: skip ? "skipped" : "success", labels: [i] } }
	end
	puts JSON.generate(total_count: jobs.length, jobs: jobs)' "$OLDPWD/.github/workflows/macos.yml" > "$tmp/good/jobs-13.json" || exit 1
cp "$tmp/good/jobs-13.json" "$tmp/good/jobs-12.json" || exit 1
jq -n --arg c1 "$c1" --arg c2 "$c2" --arg c3 "$c3" '
	def run($i; $c; $r): {id: $i, event: "schedule", head_sha: $c, conclusion: $r, run_attempt: 1};
	{total_count: 3, workflow_runs: [run(13; $c3; "success"), run(12; $c2; "success"), run(11; $c1; "failure")]}' > "$tmp/good/runs.json" || exit 1
cp "$tmp/good/"*.json "$tmp/other/" && jq --arg c4 "$c4" '.workflow_runs[0].head_sha = $c4' "$tmp/good/runs.json" > "$tmp/other/runs.json" || exit 1

# tag_case NAME EXIT TEXT... -- [FILE JQ]...: the script on the good answers,
# each named file edited by its JQ ("-": the file is missing, "empty": it has
# no byte, "cut": its second half is lost), prints every TEXT. TAG and SHA are
# its arguments, OPT an option before them, and VAR a NAME=VALUE that only the
# script gets in its environment. MADE is what the tag v1 is afterwards:
# nothing, but for the cases that make it
tag_case()
{
	local name=$1 want=$2 rc=0 o f texts=() t
	shift 2
	while [ "$1" != -- ]; do texts+=("$1"); shift; done
	shift
	cases=$((cases + 1))
	rm -f "$tmp/fix/"*.json
	cp "$tmp/good/"*.json "$tmp/fix/" || return 1
	git for-each-ref --format='delete %(refname)' refs/tags | git update-ref --stdin
	# a mutant may have pushed one
	git --git-dir="$tmp/origin" for-each-ref --format='delete %(refname)' refs/tags/v1 | git --git-dir="$tmp/origin" update-ref --stdin
	[ -z "${HAVE:-}" ] || git update-ref "refs/tags/$HAVE" "$c1"
	while [ $# -ge 2 ]; do
		f=$tmp/fix/$1.json
		case $2 in
		-) rm "$f" ;;
		empty) : > "$f" ;;
		cut) t=$(cat "$f") && printf '%s' "${t:0:$((${#t} / 2))}" > "$f" ;;
		*) jq "$2" "$f" > "$tmp/new" && mv "$tmp/new" "$f" || { why="case $name: its edit of $1 failed"; return 1; } ;;
		esac
		shift 2
	done
	cp "$script" scripts/release-tag.sh
	# shellcheck disable=SC2086 # OPT is one word or none
	o=$(cd / && env ${VAR:+"$VAR"} bash "$tmp/repo/scripts/release-tag.sh" ${OPT:-} "${TAG-v1}" "${SHA-$c3}" 2>&1) || rc=$?
	why="case $name: exit $rc: $o"
	[ "$rc" = "$want" ] || return 1
	for t in "${texts[@]}"; do
		case $o in *"$t"*) ;; *) why="$why (no '$t')"; return 1 ;; esac
	done
	t=$(git for-each-ref --format='%(refname) %(objecttype) %(*objectname)' refs/tags)
	[ "$t" = "${MADE:-${HAVE:+refs/tags/$HAVE commit }}" ] || { why="$why (the tags are '$t')"; return 1; }
	t=$(git --git-dir="$tmp/origin" for-each-ref --format='%(refname)' refs/tags)
	[ "$t" = refs/tags/v0 ] || { why="$why (the origin has '$t')"; return 1; }
}
new3="the newest releasable commit is $c3 (nightly run 13)"
new2="the newest releasable commit is $c2 (nightly run 12)"
# no TEXT...: refused, and the newest releasable commit is c3
no()
{
	local name=$1
	shift
	tag_case "$name" 1 "release-tag: refused: " "$new3" "$@"
}
# part NAME TEXT JQ: run 13 passed, but its jobs are those the JQ makes; then
# the newest releasable commit is c2
part()
{
	tag_case "$1" 1 "refused: nightly run 13 on $c3 is not a full pass" "$2" "$new2" -- jobs-13 "$3"
}
one()
{
	local run='.workflow_runs[0]' ios='.jobs |= map(if .name == "invariants_macos (ios)" then'
	local fast='.jobs |= map(if .name == "invariants_macos (fast)" then' want='wanted invariants_macos (fast): success on ["macos-latest"]'
	local again='; another image leaves a part of that job out: run it again, an odd attempt asks for macos-latest'
	case $1 in
	good) tag_case "$1" 0 "$c3 is releasable: nightly run 13, attempt 1" "git tag -a v1 -m v1 $c3" -- ;;
	create) OPT=--create MADE="refs/tags/v1 tag $c3" tag_case "$1" 0 "nothing is pushed" -- ;;
	# another repository answers for the remote upstream, for GH_REPO and for
	# GH_HOST, and a GIT_DIR names another clone
	other-remote) tag_case "$1" 0 "$c3 is releasable: nightly run 13," -- ;;
	other-remote-run) SHA=$c4 no "$1" "no nightly run on $c4 passed" -- ;;
	gh-repo) VAR=GH_REPO=o/other tag_case "$1" 0 "$c3 is releasable: nightly run 13," -- ;;
	gh-host) VAR=GH_HOST=other.invalid tag_case "$1" 0 "$c3 is releasable: nightly run 13," -- ;;
	no-origin) git config --rename-section remote.origin remote.gone
		tag_case "$1" 1 "refused: this clone has no remote origin" "the newest releasable commit is not known" --
		set -- $?
		git config --rename-section remote.gone remote.origin
		return "$1" ;;
	git-dir) VAR=GIT_DIR=$tmp/second.git OPT=--create MADE="refs/tags/v1 tag $c3" tag_case "$1" 0 "nothing is pushed" -- ;;
	# a job that no runner took, run again by ci-capacity-rerun.yml
	attempt-2) tag_case "$1" 0 "nightly run 13, attempt 2" -- runs "$run.run_attempt = 2" ;;
	# the last attempt there can be (GitHub allows 50 re-runs), with a job but
	# fast on the second image (PERF15): the attempt does not count
	attempt-51-image) tag_case "$1" 0 "nightly run 13, attempt 51" -- runs "$run.run_attempt = 51" jobs-13 "$ios .labels = [\"macos-15\"] else . end)" ;;
	# FIX498: fast passed on the second image, on this attempt or carried
	# over from it to an odd one; an answer that does not give the image
	fast-image) part "$1" "got invariants_macos (fast): success on [\"macos-15\"]; $want$again" "$fast .labels = [\"macos-15\"] else . end)" ;;
	fast-carried) tag_case "$1" 1 "refused: nightly run 13 on $c3 is not a full pass" "$want$again" "$new2" -- runs "$run.run_attempt = 3" jobs-13 "$fast .labels = [\"macos-15\"] else . end)" ;;
	fast-no-label) part "$1" "$want; got invariants_macos (fast): success on null$again" "$fast del(.labels) else . end)" ;;
	fast-empty-label) part "$1" "$want; got invariants_macos (fast): success on []$again" "$fast .labels = [] else . end)" ;;
	# another night on the same commit failed
	other-night) tag_case "$1" 0 "nightly run 13," -- runs ".workflow_runs |= [.[0] | .id = 14 | .conclusion = \"failure\"] + ." ;;
	no-nightly) SHA=$c4 no "$1" "no nightly run on $c4 passed" -- ;;
	# the head of a pull request and a commit git does not have, each with a
	# scheduled run that passed
	pull-head) SHA=$pull tag_case "$1" 1 "refused: $pull is not on main" "$new2" -- runs "$run.head_sha = \"$pull\"" ;;
	unknown) SHA=${c3%????}0000 tag_case "$1" 1 "0000 is not on main" "$new2" -- runs "$run.head_sha = \"${c3%????}0000\"" ;;
	pull-run) tag_case "$1" 1 "no nightly run on $c3 passed" "$new2" -- runs "$run.event = \"pull_request\"" ;;
	push-run) tag_case "$1" 1 "no nightly run on $c3 passed" "$new2" -- runs "$run.event = \"push\"" ;;
	hand-run) tag_case "$1" 1 "no nightly run on $c3 passed" "$new2" -- runs "$run.event = \"workflow_dispatch\"" ;;
	run-failed) tag_case "$1" 1 "no nightly run on $c3 passed" "$new2" -- runs "$run.conclusion = \"failure\"" ;;
	run-cancelled) tag_case "$1" 1 "no nightly run on $c3 passed" "$new2" -- runs "$run.conclusion = \"cancelled\"" ;;
	run-going) tag_case "$1" 1 "no nightly run on $c3 passed" "$new2" -- runs "$run.conclusion = null" ;;
	job-skipped) part "$1" "invariants_macos (ios): skipped" "$ios .conclusion = \"skipped\" else . end)" ;;
	job-cancelled) part "$1" "invariants_macos (ios): cancelled" "$ios .conclusion = \"cancelled\" else . end)" ;;
	job-failed) part "$1" "invariants_macos (ios): failure" "$ios .conclusion = \"failure\" else . end)" ;;
	job-waits) part "$1" "invariants_macos (ios): null" "$ios .conclusion = null else . end)" ;;
	job-renamed) part "$1" "wanted invariants_macos (ios): success; got ios: success" "$ios .name = \"ios\" else . end)" ;;
	job-missing) part "$1" "wanted invariants_macos (ios): success" "$ios empty else . end) | .total_count = (.jobs | length)" ;;
	job-added) part "$1" "got new: success" '.jobs += [{name: "new", conclusion: "success"}] | .total_count += 1' ;;
	job-twice) part "$1" "got gated: skipped" '.jobs += [{name: "gated", conclusion: "skipped"}] | .total_count += 1' ;;
	# one job whose name holds the lines of two, and one with a tab before it
	job-name-line) part "$1" "got codeql (actions, none, ubuntu-latest): success?codeql (c-cpp, manual, macos-latest): success" '.jobs |= map(select(.name | startswith("codeql (c-cpp") | not) | if .name | startswith("codeql") then .name += ": success\ncodeql (c-cpp, manual, macos-latest)" else . end) | .total_count = (.jobs | length)' ;;
	job-name-tab) part "$1" "got ?invariants_macos (ios): success" "$ios .name |= \"\\t\\(.)\" else . end)" ;;
	no-codeql) part "$1" "wanted codeql (" '.jobs |= map(select(.name | startswith("codeql") | not)) | .total_count = (.jobs | length)' ;;
	none) tag_case "$1" 1 "no commit is releasable" -- runs '.workflow_runs[].conclusion = "failure"' ;;
	# the newest nights are not on main as the clone has it
	newest-off-main) SHA=$c4 tag_case "$1" 1 "no nightly run on $c4 passed" "$new2; nightly run 13 is on $pull, which is not on main as this clone has it (git fetch origin)" -- runs "$run.head_sha = \"$pull\"" ;;
	none-on-main) SHA=$c4 tag_case "$1" 1 "no commit is releasable" "; nightly run 13 is on $pull, which is not on main as this clone has it (git fetch origin)" -- runs ".workflow_runs[].head_sha = \"$pull\"" ;;
	none-ever) tag_case "$1" 1 "no commit is releasable" -- runs '.workflow_runs = [] | .total_count = 0' ;;
	# the answers of gh: the run list, the jobs of the run, and those of a
	# newer run on another commit, without which the newest is not known
	runs--|runs-empty|runs-cut) tag_case "$1" 1 "refused: the nightly runs cannot be read" "the newest releasable commit is not known" -- runs "${1#runs-}" ;;
	jobs--|jobs-empty|jobs-cut) tag_case "$1" 1 "refused: the jobs of nightly run 13 cannot be read" "the newest releasable commit is not known" -- jobs-13 "${1#jobs-}" ;;
	jobs-page) tag_case "$1" 1 "the jobs of nightly run 13 cannot be read" -- jobs-13 '.total_count = 101' ;;
	newest-unread) SHA=$c4 tag_case "$1" 1 "no nightly run on $c4 passed" "the newest releasable commit is not known" -- jobs-13 - ;;
	sha-short) SHA=${c3%?} no "$1" "is not a full commit id" -- ;;
	sha-branch) SHA=main no "$1" "is not a full commit id" -- ;;
	tag-here) HAVE=v1 no "$1" "the tag v1 exists" -- ;;
	tag-origin) TAG=v0 no "$1" "the tag v0 exists" -- ;;
	origin-gone) git remote set-url origin "$tmp/none"
		no "$1" "the tags of origin cannot be read" --
		set -- $?
		git remote set-url origin "$tmp/origin"
		return "$1" ;;
	tag-option) TAG=-d no "$1" "is not a tag name" -- ;;
	tag-shell) TAG='v$(id)' no "$1" "is not a tag name" -- ;;
	tag-dots) TAG=v1..2 no "$1" "is not a tag name" -- ;;
	usage) SHA= OPT=--push tag_case "$1" 2 "usage: " -- ;;
	*) why="no case $1"; return 1 ;;
	esac
}
script=$SCRIPT
for c in good create other-remote other-remote-run gh-repo gh-host no-origin git-dir attempt-2 attempt-51-image fast-image fast-carried fast-no-label fast-empty-label other-night no-nightly pull-head unknown pull-run push-run hand-run \
	run-failed run-cancelled run-going job-skipped job-cancelled job-failed job-waits job-renamed job-missing job-added job-twice job-name-line job-name-tab no-codeql \
	none none-ever newest-off-main none-on-main runs-- runs-empty runs-cut jobs-- jobs-empty jobs-cut jobs-page newest-unread \
	sha-short sha-branch tag-here tag-origin origin-gone tag-option tag-shell tag-dots usage; do
	one "$c" || bad "$why"
done

# ── the mutants ─────────────────────────────────────────────────────────
# mutant CASE OLD NEW: the script with the one text OLD made NEW fails the case
mutants=0 plain=$cases
mutant()
{
	local s
	mutants=$((mutants + 1))
	s=$(cat "$SCRIPT")
	case $s in
	*"$2"*"$2"*) bad "mutant $1: its text is in the script twice"; return ;;
	*"$2"*) printf '%s\n' "${s%%"$2"*}$3${s#*"$2"}" > "$tmp/mutant.sh" ;;
	*) bad "mutant $1: its text is not in the script"; return ;;
	esac
	script=$tmp/mutant.sh
	! one "$1" || bad "mutant $1 passed its case"
}
if [ "$fails" -eq 0 ]; then
	mutant good '"git tag -a' '"git tag'
	mutant good 'create=0' 'create=1'
	mutant create 'git tag -a "$tag"' 'git push -q origin "$sha:refs/tags/$tag"; git tag -a "$tag"'
	mutant create 'git tag -a "$tag" -m "$tag" "$sha"' 'git tag "$tag" "$sha"'
	mutant attempt-2 ' and .conclusion == "success")' ' and .conclusion == "success" and .run_attempt == 1)'
	mutant no-nightly '[ "$on" = "$sha" ]' true
	mutant other-remote 'export GH_REPO' ''
	mutant other-remote-run 'export GH_REPO' ''
	mutant gh-repo 'GH_REPO=$(git remote get-url origin)' 'GH_REPO=${GH_REPO:-$(git remote get-url origin)}'
	mutant gh-host 'GIT_CONFIG_COUNT GH_HOST' GIT_CONFIG_COUNT
	mutant no-origin ' || refuse "this clone has no remote origin"' ''
	mutant git-dir 'unset GIT_DIR ' 'unset '
	mutant pull-head 'on_main "$sha"' true
	mutant newest-off-main '! on_main "$on"' false
	mutant none-on-main '! on_main "$on"' false
	mutant newest-off-main '(nightly run %s)%s' '(nightly run %s)%.0s'
	mutant none-on-main 'is a full pass%s' 'is a full pass%.0s'
	mutant pull-head 'refs/remotes/origin/main 2>' 'refs/remotes/origin/lane 2>'
	mutant push-run '.event == "schedule" and ' ''
	mutant pull-run '.event == "schedule"' '.event != "push"'
	mutant run-failed ' and .conclusion == "success")' ')'
	mutant run-cancelled '.conclusion == "success"' '.conclusion != "failure"'
	for c in job-skipped job-cancelled job-failed job-waits job-renamed job-missing job-added job-twice no-codeql; do
		mutant "$c" '	[ "$got" != "$jobs" ] || return 0' '	return 0'
	done
	mutant job-skipped ': \(.conclusion)' ': \(if .name | startswith("inv") then "success" else .conclusion end)'
	# FIX498: any image taken for the right one, another job held to it too,
	# no label taken for the right one, and no word on what to do
	mutant fast-image ' on \(.labels)' ' on [\"macos-latest\"]'
	mutant fast-carried ' on \(.labels)' ' on [\"macos-latest\"]'
	mutant attempt-51-image '"invariants_macos (fast)" then' '"invariants_macos (fast)" or .labels == ["macos-15"] then'
	mutant fast-no-label '\(.labels)' '\(.labels // ["macos-latest"])'
	mutant fast-empty-label '\(.labels)' '\(if .labels == [] then ["macos-latest"] else .labels end)'
	mutant fast-image "*'got invariants_macos (fast): success on '*)" '-)'
	mutant job-name-line ' | gsub("[\t\n\r]"; "?")' ''
	mutant job-name-tab '"[\t\n\r]"' '"[\n\r]"'
	mutant job-added '[ "$got" != "$jobs" ]' '[ -n "$(comm -13 <(echo "$got") <(echo "$jobs"))" ]'
	mutant job-missing '[ "$got" != "$jobs" ]' '[ -n "$(comm -23 <(echo "$got") <(echo "$jobs"))" ]'
	mutant job-twice '| sort[]' '| unique[]'
	mutant runs-empty '[ "${out%%$'"'\\n'"'*}" = answer ]' true
	mutant jobs-page ' < /dev/null) || return 1' ' < /dev/null)'
	mutant runs-cut "runs='' unread=1" "runs='' unread=0"
	mutant jobs-page 'if .total_count == (.jobs | length)' 'if true'
	mutant newest-unread '		[ "$unread" = 0 ] || break' ''
	mutant no-nightly '			exit 1' '			exit 0'
	mutant none '[ -n "$id" ] || continue' '[ -n "$id" ] || exit 1'
	mutant sha-short '[ "${#sha}" -eq 40 ]' true
	mutant tag-here '! git rev-parse --verify --quiet "refs/tags/$tag" > /dev/null' true
	mutant tag-origin '[ -z "$there" ]' true
	mutant origin-gone ' || refuse "the tags of origin cannot be read"' ''
	mutant tag-option '-* | *[!A-Za' '*[!A-Za'
	mutant tag-shell ' | *[!A-Za-z0-9._-]*)' ')'
	mutant tag-dots 'git check-ref-format "refs/tags/$tag"' true
fi
[ "$fails" -eq 0 ] || { echo "$me: $fails failed" >&2; exit 1; }
echo "$me: ok ($plain cases, $mutants mutants refused)"
