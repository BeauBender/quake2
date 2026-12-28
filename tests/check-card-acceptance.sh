#!/bin/sh
# Invariant: a card cannot close as completed with an acceptance criterion
# that has no verdict (docs/decisions/0015-acceptance-verdicts.md, TASK210).
#
# Checks scripts/card-acceptance.sh, which holds the rule, and the two
# workflows that run it:
#   parse     the check mode against card bodies: ticked, unticked, moved
#             to #N, dropped: with and without a reason, plain items,
#             continuation lines, nested items, fenced code, other
#             sections, heading variants, --- ends, CRLF, no section, and
#             text holding shell syntax, which must never run; a body with
#             a task box outside fenced code and no acceptance section is
#             refused, also in the closed and pr modes (FIX509);
#   title     the title mode: a card id (or a list of ids, an id and its
#             slice, or any one word and a ":") with a stock phrase in any letter case, spacing or
#             punctuation, with too little text, or with none is refused;
#             the titles main has, one at the least length, and any other
#             title with no card id at its front pass; text holding shell syntax
#             never runs, and what is printed is printable ASCII, with no
#             workflow command;
#   record    a ticked criterion with "(bench: <case>)" is refused with no
#             record line of the runner, with one of another case, another
#             case text, not quiet, of a stand-in run or with no source, without
#             Game Mode where the case asks for it, or with a part missing, and for a case that is not here;
#             it passes with a good one, and unticked it is as before (TASK373);
#   command   the command mode: an open card with a hardware label whose
#             criteria name no command and no reason, or a script or a case
#             that is not here, gets one comment, and none again for the same
#             findings, unless the earlier one is not the workflow's own;
#   refs      the refs mode against pull-request bodies: every closing
#             keyword form, "#N" and "REPO#N", another repository's
#             number, a number glued to a word, duplicates;
#   closed    the closed mode against a stub gh first on PATH, which logs
#             its arguments and serves the state, the body and the labels:
#             a card with a criterion and no verdict is commented on,
#             reopened, labelled state:review and loses state:done, and the
#             mode exits 1; every criterion with a verdict, not_planned, an
#             issue reopened since, a pull request, an issue with no state
#             label and a promoted card exit 0 with no edit; a number that
#             is not one exits 2 with no gh call; no gh call reads stdin;
#   pr        the pr mode: a pull request that closes a card with a
#             criterion and no verdict exits 1 and names it; one whose
#             cards all have verdicts, or that closes no issue, exits 0;
#             a refused title is red with cards in order, with no card and
#             with a card that is not; a title that cannot be read, or is
#             empty, is red with its own message;
#   workflow  .github/workflows/card-acceptance.yml runs on issues closed
#             only, shares card-close-labels.yml's concurrency group, and
#             its one run line calls the closed mode; card-acceptance-pr.yml,
#             comments and the checkout's pin aside, is exactly the text
#             below (wfpr_want): it runs on pull_request opened, edited,
#             synchronize and reopened, calls the pr mode, and has no
#             concurrency group, no if: and no continue-on-error, so no run
#             of it is cancelled or skipped;
#             neither has a ${{ }} in a run line, both have permissions: {}
#             at the top, and neither job can write contents;
#   failure   each gh call fails in turn (the stub fails the N-th call
#             that matches a glob, a paged one after its first page), in
#             both modes: the PR's body read, the state read, the issue
#             read, the body read, the labels read, the labels re-read
#             after a reopen and each write; and an issue read that prints
#             neither true nor false. Every one exits non-zero with the
#             line "card-acceptance: <call> failed" and makes no further gh
#             call (FIX203);
#   mutants   copies of the script with each part of the no-section rule
#             removed, the reopen removed, the unticked
#             test removed, the dropped reason not required and the state
#             check removed must each fail a case, and so must copies with
#             the title rule or a part of it removed (FIX351), and one copy
#             per gh status check with that check dropped (FIX203); copies of
#             card-acceptance-pr.yml with the step or an event type
#             removed, a concurrency group back, or the job made skippable
#             must each be refused;
#   yaml      card-acceptance.yml as macOS's ruby and its yaml parse it,
#             the way tests/check-workflow-pins.sh does: no job and no step
#             has an "if", and no job has "needs", so a close by anyone is
#             checked (TASK286); the top-level concurrency group is card-
#             close-labels.yml's name, "-" and the issue number, with
#             cancel-in-progress: false, written as that literal line, and
#             no job has its own; copies of the workflow with a job "if"
#             (the actor condition, the sender condition, false), a step
#             "if", "needs", a job concurrency, cancel-in-progress true or
#             no, and the group renamed must each fail with their own
#             refusal.
#
# Needs sh, awk, sed, grep, sort and ruby with its yaml library (no
# network, no gh). No ruby, or a yaml that cannot load, fails the check.
# Usage: tests/check-card-acceptance.sh
set -eu
CDPATH='' cd "$(dirname "$0")/.."
export LC_ALL=C
me=check-card-acceptance
script=scripts/card-acceptance.sh
wf=.github/workflows/card-acceptance.yml
wfpr=.github/workflows/card-acceptance-pr.yml
wfcl=.github/workflows/card-close-labels.yml
wfcmd=.github/workflows/card-command.yml
tmp=$(mktemp -d "${TMPDIR:-/tmp}/cardacc-check.XXXXXX")
chmod 700 "${tmp:?}"
# A shell error must not exit 0 (bash 3.2 loses the status in an EXIT trap).
_ok=0
trap 'rm -rf "${tmp:?}"; [ "${_ok:-}" = 1 ] || exit 1' EXIT
trap 'exit 1' HUP INT TERM

for f in "$script" "$wf" "$wfpr" "$wfcl" "$wfcmd"; do
	[ -f "$f" ] || { echo "$me: missing $f" >&2; exit 1; }
done
fails=0
bad()
{
	echo "$me: $*" >&2
	fails=$((fails + 1))
}

# What the script prints for task boxes with no acceptance section (FIX509).
nosec='no acceptance section: this card has task boxes; expected a heading "Acceptance" or "Acceptance criteria" (level 2 to 4)'

# ── parse ───────────────────────────────────────────────────────────────
# expect SCRIPT TAG RC WANT BODY: the check mode on BODY exits RC and prints
# WANT (the line numbers of the criteria with no verdict, space-separated).
expect()
{
	printf '%s\n' "$5" > "$tmp/body"
	rc=0
	sh "$1" check "$tmp/body" > "$tmp/out" 2>&1 || rc=$?
	got=$(sed -n 's/^line \([0-9]*\):.*/\1/p' "$tmp/out" | tr '\n' ' ' | sed 's/ $//')
	if [ "$rc" != "$3" ] || [ "$got" != "$4" ]; then
		[ "$1" = "$script" ] && bad "parse: $2: exit $rc lines '$got', want exit $3 lines '$4'"
		return 1
	fi
	return 0
}
# refused SCRIPT TAG BODY: the check mode on BODY exits 1 and prints $nosec only.
refused()
{
	printf '%s\n' "$3" > "$tmp/body"
	rc=0
	sh "$1" check "$tmp/body" > "$tmp/out" 2>&1 || rc=$?
	[ "$rc" = 1 ] && [ "$(cat "$tmp/out")" = "$nosec" ] && return 0
	[ "$1" = "$script" ] && bad "parse: $2: exit $rc, $(tr '\n' '|' < "$tmp/out")"
	return 1
}
parse_cases()
{
	s=$1 r=0
	expect "$s" all-ticked 0 "" '# FIX — t
## Acceptance criteria
- [x] one
- [X] two' || r=1
	expect "$s" unticked 1 "3" '# FIX — t
## Acceptance criteria
- [ ] one
- [x] two' || r=1
	expect "$s" moved 0 "" '## Acceptance criteria
- [ ] one, moved to #12
- [ ] two — Moved To #3.' || r=1
	expect "$s" moved-no-number 1 "2" '## Acceptance criteria
- [ ] one, moved to #' || r=1
	expect "$s" dropped 0 "" '## Acceptance criteria
- [ ] one — dropped: the owner agreed on 2026-11-25' || r=1
	expect "$s" dropped-empty 1 "2 3" '## Acceptance criteria
- [ ] one — dropped:
- [ ] two — dropped:   ' || r=1
	expect "$s" plain-item 1 "2" '## Acceptance criteria
- plain item
1. [x] numbered is not a task item, moved to #4' || r=1
	expect "$s" continuation 0 "" '## Acceptance criteria
- [ ] one
  goes on, moved to #9
  - plain nested note
- [x] two' || r=1
	expect "$s" nested-task 1 "4" '## Acceptance criteria
- [x] one
  - [x] nested met
  - [ ] nested open' || r=1
	expect "$s" fence 0 "" '## Acceptance criteria
```
- [ ] inside a fence
```
~~~
- [ ] inside a tilde fence
~~~
- [x] one' || r=1
	expect "$s" other-section 0 "" '## Scope
- [ ] a scope item
## Acceptance criteria
- [x] one
## Notes
- [ ] a note' || r=1
	expect "$s" headings 1 "2 4" '### Acceptance
- [ ] level three
#### ACCEPTANCE CRITERIA:
- [ ] level four
## Acceptance tests
- [ ] not an acceptance heading' || r=1
	expect "$s" level-one-ends 0 "" '## Acceptance criteria
- [x] one
# Another title
- [ ] outside' || r=1
	expect "$s" rule-ends 0 "" '## Acceptance criteria
- [x] one
---
- [ ] after the rule' || r=1
	expect "$s" crlf 1 "3" "$(printf '## Acceptance criteria\r\n- [x] one\r\n- [ ] two\r')" || r=1
	refused "$s" other-heading '# FIX — t
## Outcome
- [ ] open' || r=1
	refused "$s" no-heading-ticked '- [x] met' || r=1
	refused "$s" no-heading-star '* [X] met' || r=1
	refused "$s" no-heading-plus-nested '- item
    + [ ] open' || r=1
	refused "$s" not-the-heading '# Acceptance
## Acceptance tests
##### Acceptance
- [ ] open' || r=1
	refused "$s" no-heading-crlf "$(printf '## Outcome\r\n- [ ]\r')" || r=1
	refused "$s" after-a-fence '~~~
code
~~~
- [ ] open' || r=1
	refused "$s" heading-in-a-fence '```
## Acceptance criteria
```
## Outcome
- [ ] open' || r=1
	refused "$s" after-one-line-code '```make game```
## Outcome
- [ ] open' || r=1
	refused "$s" heading-in-a-long-fence '````md
## Acceptance criteria
- [x] example
````
## Outcome
- [ ] open' || r=1
	expect "$s" box-in-long-fence 0 "" '````md
```
- [ ] an example
```
````' || r=1
	refused "$s" fence-opened-twice '```md
```sh
make
```
## Outcome
- [ ] open' || r=1
	refused "$s" fence-of-both-marks '```~~~
make
```
## Outcome
- [ ] open' || r=1
	refused "$s" fence-closed-indented '- step
  ```
  make
  ```
- [ ] open' || r=1
	expect "$s" fence-opened-twice-met 0 "" '## Tasks
- [x] a
```
```sh
make
```
## Acceptance criteria
- [x] met' || r=1
	expect "$s" one-line-code 0 "" '## Tasks
- [x] a
```make game```
## Acceptance criteria
- [x] met' || r=1
	expect "$s" no-box 0 "" '# FIX — t
## Goal
- plain item, [ ] in its text
- [x](a link)' || r=1
	expect "$s" box-in-fence 0 "" '## Goal
```
- [ ] an example
```
  ~~~
* [x] another
  ~~~' || r=1
	expect "$s" empty-section 0 "" '## Acceptance criteria
Nothing to accept.
## Outcome
- [ ] not acceptance' || r=1
	expect "$s" star-plus 1 "4" '## Acceptance criteria
* [x] star
+ [X] plus
* [ ] open star' || r=1
	expect "$s" shell-text 1 "2" '## Acceptance criteria
- [ ] $(touch '"$tmp"'/pwned) `touch '"$tmp"'/pwned2` ; touch '"$tmp"'/pwned3' || r=1
	if [ -e "$tmp/pwned" ] || [ -e "$tmp/pwned2" ] || [ -e "$tmp/pwned3" ]; then
		[ "$s" = "$script" ] && bad "parse: shell-text: text from a card was run"
		r=1
	fi
	return $r
}
parse_cases "$script" || true

# ── record ──────────────────────────────────────────────────────────────
# A mutant runs from a tree of its own that has what the script looks up.
mkdir -p "$tmp/root/scripts"
ln -s "$PWD/scripts/bench" "$PWD/scripts/pins.sh" "$PWD/scripts/lib" "$tmp/root/scripts/"
# gmcase asks for Game Mode, null-sleep does not.
gmcase=preset-5k-stock
hash_of() { sh scripts/bench/bench.sh case "$1" | sed -n '1s/.* hash=//p'; }
gmhash=$(hash_of "$gmcase")
nullhash=$(hash_of null-sleep)
sha=0123456789abcdef0123456789abcdef01234567
good="record case=$gmcase case_hash=$gmhash commit=$sha runs=3 metric=fps median=61.5 quiet=yes game_mode=on source=system"
nullrec="record case=null-sleep case_hash=$nullhash commit=$sha runs=3 metric=ms median=11 quiet=yes game_mode=none source=system"
# recase SCRIPT TAG RC WHY TEXT: a ticked criterion for gmcase with TEXT under
# it; a refusal holds WHY.
recase()
{
	_want=
	[ "$3" = 0 ] || _want=2
	expect "$1" "$2" "$3" "$_want" "## Acceptance criteria
- [x] fast enough (bench: $gmcase)
$5" || return 1
	grep -qF -- "$4" "$tmp/out" && return 0
	[ "$3" = 0 ] && return 0
	[ "$1" = "$script" ] && bad "record: $2: no '$4' in: $(cat "$tmp/out")"
	return 1
}
record_cases()
{
	s=$1 r=0
	recase "$s" rec-good 0 '' "  $good" || r=1
	recase "$s" rec-good-code 0 '' "  - \`$good\`" || r=1
	recase "$s" rec-second-good 0 '' "  $nullrec
  $good" || r=1
	recase "$s" rec-none 1 "no record of the case $gmcase: paste it under the criterion, outside a code block, two spaces in front" '  61 fps, measured' || r=1
	recase "$s" rec-not-under-it 1 "no record of the case $gmcase" "- [x] another
  $good" || r=1
	recase "$s" rec-other-case 1 "no record of the case $gmcase" "  $nullrec" || r=1
	recase "$s" rec-other-text 1 'another text of the case' "  $(echo "$good" | sed "s/$gmhash/$nullhash/")" || r=1
	recase "$s" rec-game-mode-off 1 'does not say game_mode=on' "  $(echo "$good" | sed 's/mode=on/mode=off/')" || r=1
	recase "$s" rec-game-mode-gone 1 'does not say game_mode=on' "  $(echo "$good" | sed 's/ game_mode=on//')" || r=1
	recase "$s" rec-not-quiet 1 'does not say quiet=yes' "  $(echo "$good" | sed 's/quiet=yes/quiet=no/')" || r=1
	recase "$s" rec-stub 1 'says source=stub' "  $(echo "$good" | sed 's/source=system/source=stub/')" || r=1
	recase "$s" rec-source-unknown 1 'does not say source=system' "  $(echo "$good" | sed 's/source=system/source=unknown/')" || r=1
	recase "$s" rec-source-gone 1 'does not say source=system' "  $(echo "$good" | sed 's/ source=system//')" || r=1
	recase "$s" rec-short-commit 1 'no full commit' "  $(echo "$good" | sed "s/$sha/0123456/")" || r=1
	recase "$s" rec-no-median 1 'lacks the runs' "  $(echo "$good" | sed 's/median=61.5/median=none/')" || r=1
	expect "$s" rec-no-game-mode-needed 0 '' "## Acceptance criteria
- [x] (bench: null-sleep)
  $nullrec" || r=1
	expect "$s" rec-unticked 1 2 "## Acceptance criteria
- [ ] (bench: $gmcase)
- [ ] (bench: $gmcase), moved to #7
- [x] a tick with no marker" || r=1
	expect "$s" rec-two-cases 1 2 "## Acceptance criteria
- [x] (bench: null-sleep) and (bench: $gmcase)
  $nullrec" || r=1
	expect "$s" rec-ticks-inside 0 '' "## Acceptance criteria
- [x] (\`bench: null-sleep\`)
  $nullrec" || r=1
	expect "$s" rec-moved 0 '' "## Acceptance criteria
- [x] a (bench: $gmcase) moved to #5" || r=1
	expect "$s" rec-dropped 0 '' "## Acceptance criteria
- [x] a (bench: $gmcase) dropped: the owner agreed" || r=1
	recase "$s" rec-dropped-line 0 '' '  61 fps
  **dropped:** the owner agreed' || r=1
	for t in 'frames dropped: 0' 'nothing was dropped: 61 fps' 'frames_dropped: 0' 'dropped:'; do
		recase "$s" "rec-word $t" 1 "no record of the case $gmcase" "  $t" || r=1
	done
	expect "$s" rec-control 1 2 "## Acceptance criteria
- [ ] x$(printf '\r')::error::a ##[error]b" || r=1
	grep -Fxq 'line 2: - [ ] x ::error::a # #[error]b' "$tmp/out" || {
		[ "$s" = "$script" ] && bad "record: a control character of a card is printed"
		r=1
	}
	expect "$s" rec-bad-names 1 '2 3 4 5' "## Acceptance criteria
- [x] (bench: no-such-case) $good
- [x] (Bench: two words) $good
- [x] (bench: ../cases/$gmcase) $good
- [x] (bench: <null-sleep>) $nullrec
- [x] the form \`(bench: <case>)\` itself" || r=1
	return $r
}
record_cases "$script" || true

# usage errors
for args in "" "title" "title $tmp/none" "check" "check $tmp/none" "refs" "closed 1" "command" "pr" "nope x"; do
	rc=0
	# shellcheck disable=SC2086 # the words are the arguments
	sh "$script" $args > /dev/null 2>&1 || rc=$?
	[ "$rc" = 2 ] || bad "usage: '$args' exits $rc, want 2"
done

# ── title ───────────────────────────────────────────────────────────────
# texpect SCRIPT RC TITLE: the title mode on TITLE exits RC.
texpect()
{
	printf '%s\n' "$3" > "$tmp/title"
	rc=0
	sh "$1" title "$tmp/title" > "$tmp/out" 2>&1 || rc=$?
	if [ "$rc" != "$2" ]; then
		[ "$1" = "$script" ] && bad "title: '$3': exit $rc, want $2"
		return 1
	fi
	return 0
}
title_cases()
{
	s=$1 r=0
	while IFS= read -r t; do
		texpect "$s" 1 "$t" || r=1
	done <<'EOF'
FIX59: swarm lane
ARCH20261204: Swarm Lane
FIX59: SWARM LANE.
  FIX59:   swarm   lane .
FIX59: "swarm-lane"
FIX59:swarm lane
FIX59 swarm lane
FIX59 — swarm lane
FIX1, FIX2: swarm lane
TASK258 slice 2: swarm lane
TASK258 slice 2: Swarm Lane.
DOCS-regen-README-22fb7237: swarm lane
TASK1: work in progress
ARCH: swarm lane
docs: Work in progress.
FIX59-swarm lane
FIX59 slice 2 - swarm lane
FIX59: 12345678901234
FIX59: éééééééééééééé
FIX59 — fix it
FIX1, TASK200: fix it
FIX59:
FIX59
EOF
	texpect "$s" 1 "$(printf 'FIX59:\302\240swarm\tlane\302\240')" || r=1
	texpect "$s" 1 '' || r=1
	while IFS= read -r t; do
		texpect "$s" 0 "$t" || r=1
	done <<'EOF'
FIX59: 123456789012345
FIX59: ééééééééééééééé
TASK27: pin harness, closing pass
TASK54 — G-buffer in ref_metal and a lighting resolve: RT2
FIX261, FIX289: on a VM the leaks(1) run is skipped
TASK258 slice 2: the native grant primitive
FIX351: a pull request titled "swarm lane" is refused
FIX351: refuse the title swarm lane
TASK1: the stock phrase: swarm lane
ARCH: swarm lanes are drawn on the board
Refuse a stock title: swarm lane
swarm lane
README: typo
docs: typo
Fix typo
SDL3 to 3.4.2
EOF
	return $r
}
title_cases "$script" || true
# What a refusal prints: shell syntax is not run, and no line of it is a
# workflow command ("::" first on a line, "##[" anywhere) or holds a byte
# outside printable ASCII.
texpect "$script" 0 'FIX1: $(touch '"$tmp"'/pwn) `touch '"$tmp"'/pwn`' || true
cp "$script" "$tmp/title.sh"
for t in 'FIX1: $(>pwn)' 'FIX1: `>pwn`' 'FIX1: ;>pwn'; do
	printf '%s\n' "$t" > "$tmp/title"
	rc=0
	(cd "${tmp:?}" && sh ./title.sh title title) > "$tmp/out" 2>&1 || rc=$?
	[ "$rc" = 1 ] || bad "title: '$t': exit $rc, want 1"
done
[ ! -e "$tmp/pwn" ] || bad "title: text from a title was run"
for t in '\r\n::error::x\033[1m' '\n##[error]\342\200\256'; do
	# shellcheck disable=SC2059 # the format is the text above
	texpect "$script" 1 "$(printf "FIX1:$t")" || true
	grep -q 'It reads: FIX1: .*error' "$tmp/out" || bad "title: a refusal does not show the title"
	if grep -v '^card-acceptance: ' "$tmp/out" || grep -q '::\|##\[' "$tmp/out" ||
		tr -d '\n\040-\176' < "$tmp/out" | grep -q .; then
		bad "title: a refusal prints a workflow command or a control character: $(tr -cd '\n\040-\176' < "$tmp/out")"
	fi
done

# ── refs ────────────────────────────────────────────────────────────────
printf '%s\n' \
	'Closes #12, fixes: #3 and Resolves BeauBender/quake2#7.' \
	'close #1 closed #2 fix #4 fixed #5 resolve #6 resolved #8' \
	'other/repo#9 is not ours; closes other/repo#10' \
	'fixed #11x is no ref; prefix#13; reclose #14' \
	'Closes #12 again' > "$tmp/pr"
got=$(sh "$script" refs "$tmp/pr" BeauBender/quake2 | tr '\n' ' ')
want='1 2 3 4 5 6 7 8 12 '
[ "$got" = "$want" ] || bad "refs: got '$got', want '$want'"
got=$(sh "$script" refs "$tmp/pr" | tr '\n' ' ')
want='1 2 3 4 5 6 8 12 '
[ "$got" = "$want" ] || bad "refs without a repository: got '$got', want '$want'"

# ── stub gh ─────────────────────────────────────────────────────────────
mkdir "$tmp/bin" "$tmp/srv"
cat > "$tmp/bin/gh" <<'EOF'
#!/bin/sh
# Serves $SRV/<n>/{state,body,labels,pr,title}; a pull request with no title
# file is one gh cannot read (its error goes to stdout, as gh prints it). Logs every call to $SRV/log.
printf '%s\n' "$*" >> "$SRV/log"
# FAIL, a glob over the arguments: the FAILN-th call that matches it fails as
# gh does on a rate limit or a 5xx: the error's JSON on stdout, status 1. A
# paged read fails on a later page: gh has printed the first page by then.
if [ -n "${FAIL:-}" ]; then
	# shellcheck disable=SC2254 # FAIL is a glob on purpose
	case "$*" in
	$FAIL)
		k=$(cat "$SRV/failn" 2>/dev/null || echo 0)
		k=$((k + 1))
		echo "$k" > "$SRV/failn"
		if [ "$k" -eq "$FAILN" ]; then
			n=${3%/labels}
			[ "$2" != --paginate ] || head -n 1 "$SRV/${n##*/}/labels"
			echo '{"message":"Server Error"}'
			echo 'gh: Server Error (HTTP 502)' >&2
			exit 1
		fi
		;;
	esac
fi
if [ ! -t 0 ] && [ -n "$(head -c 1 2>/dev/null)" ]; then
	echo "stdin-read $*" >> "$SRV/log"
fi
case "$1 $2" in
"api repos/"* | "api --paginate")
	path=$2
	[ "$path" = --paginate ] && path=$3
	n=${path##*/}
	case $path in
	*/comments) n=${path%/comments}; n=${n##*/}
		case "$*" in *'select(.user.login == "github-actions[bot]")'*) cat "$SRV/$n/comments" 2>/dev/null ;; *) cat "$SRV/$n/comments" "$SRV/$n/others" 2>/dev/null ;; esac
		exit 0 ;;
	*/labels) n=${path%/labels}; n=${n##*/}; cat "$SRV/$n/labels" 2>/dev/null; exit 0 ;;
	*/pulls/*)
		case "$*" in
		*'--jq .title'*)
			[ -f "$SRV/$n/title" ] || { echo '{"message":"Not Found"}'; exit 1; }
			cat "$SRV/$n/title" ;;
		*'--jq .body'*) cat "$SRV/$n/pr" ;;
		*) echo "unexpected api call" >&2; exit 1 ;;
		esac
		exit 0 ;;
	esac
	case "$*" in
	*'--jq .state'*) cat "$SRV/$n/state" ;;
	*has*)
		if [ -e "$SRV/$n/has" ]; then cat "$SRV/$n/has"
		elif [ -e "$SRV/$n/is-pr" ]; then echo true
		else echo false
		fi ;;
	*'.body'*) cat "$SRV/$n/body" ;;
	*) echo "unexpected api call" >&2; exit 1 ;;
	esac
	;;
"issue comment")
	while [ $# -gt 0 ]; do
		[ "$1" = --body-file ] && cp "$2" "$SRV/comment"
		shift
	done
	;;
"issue reopen" | "issue edit") ;;
*) echo "unexpected gh call: $*" >&2; exit 1 ;;
esac
EOF
chmod +x "$tmp/bin/gh"

# serve N STATE LABELS BODY
serve()
{
	mkdir -p "$tmp/srv/$1"
	printf '%s\n' "$2" > "$tmp/srv/$1/state"
	printf '%s' "$3" | tr ',' '\n' > "$tmp/srv/$1/labels"
	[ -z "$3" ] || echo >> "$tmp/srv/$1/labels"
	printf '%s\n' "$4" > "$tmp/srv/$1/body"
}
open_body='# FIX — t
## Acceptance criteria
- [x] one
- [ ] two @someone `x`'
done_body='# FIX — t
## Acceptance criteria
- [x] one
- [ ] two, moved to #99'
serve 1 closed state:done,id:FIX1 "$open_body"
serve 2 closed state:done "$done_body"
serve 3 open state:review "$open_body"
serve 4 closed "" "$open_body"
serve 5 closed state:promoted,state:done "$open_body"
serve 6 closed state:done "$open_body"
touch "$tmp/srv/6/is-pr"
serve 7 closed state:review "$open_body"
serve 8 closed state:done "$done_body"
echo 'HTTP 200 but not a boolean' > "$tmp/srv/8/has"
serve 9 closed state:done,state:promoted "$open_body"
serve 10 closed state:done '# FIX — t
## Outcome
- [ ] two'

# run SCRIPT MODE ARGS...: run the script's mode against the stub; sets rc.
run()
{
	s=$1
	shift
	rm -f "$tmp/srv/log" "$tmp/srv/comment" "$tmp/srv/failn"
	: > "$tmp/srv/log"
	rc=0
	PATH="$tmp/bin:$PATH" SRV="$tmp/srv" GH_REPO=o/r \
		FAIL="$fail_glob" FAILN="$fail_n" sh "$s" "$@" \
		> "$tmp/out" 2>&1 < "$tmp/stdin" || rc=$?
}
echo 'stdin must not be read' > "$tmp/stdin"
fail_glob='' fail_n=1
logged() { grep -q -- "$1" "$tmp/srv/log"; }

closed_cases()
{
	s=$1 r=0
	run "$s" closed 1 completed
	if [ "$rc" != 1 ] || ! logged '^issue comment 1 --body-file' ||
		! logged '^issue reopen 1$' || ! logged '^issue edit 1 --add-label state:review$' ||
		! logged '^issue edit 1 --remove-label state:done$'; then
		[ "$s" = "$script" ] && bad "closed: open criterion: exit $rc, log: $(tr '\n' '|' < "$tmp/srv/log")"
		r=1
	fi
	if [ "$s" = "$script" ]; then
		grep -q 'line 4: - \[ \] two' "$tmp/srv/comment" 2>/dev/null ||
			bad "closed: the comment does not name the criterion"
		if grep -q '`x`' "$tmp/srv/comment" 2>/dev/null; then
			bad "closed: the comment keeps a backtick from the card"
		fi
	fi
	run "$s" closed 10 completed
	if [ "$rc" != 1 ] || ! logged '^issue reopen 10$' ||
		! grep -Fxq "$nosec" "$tmp/srv/comment" 2>/dev/null ||
		! grep -q '^Name the heading .*"## Acceptance criteria"' "$tmp/srv/comment" ||
		grep -q 'tick its box' "$tmp/srv/comment"; then
		[ "$s" = "$script" ] && bad "closed: no section: exit $rc, $(tr '\n' '|' < "$tmp/out")"
		r=1
	fi
	for c in "2 completed" "1 not_planned" "1 duplicate" "3 completed" "4 completed" "5 completed" "6 completed"; do
		# shellcheck disable=SC2086 # the words are the arguments
		run "$s" closed $c
		if [ "$rc" != 0 ] || logged '^issue '; then
			[ "$s" = "$script" ] && bad "closed: $c: exit $rc, log: $(tr '\n' '|' < "$tmp/srv/log")"
			r=1
		fi
	done
	run "$s" closed 1x completed
	if [ "$rc" != 2 ] || [ -s "$tmp/srv/log" ]; then
		[ "$s" = "$script" ] && bad "closed: a bad number: exit $rc, gh called"
		r=1
	fi
	if grep -q '^stdin-read' "$tmp/srv/log"; then
		[ "$s" = "$script" ] && bad "closed: a gh call read stdin"
		r=1
	fi
	return $r
}
closed_cases "$script" || true

mkdir -p "$tmp/srv/50" "$tmp/srv/51" "$tmp/srv/52"
for n in 50 51 52; do
	echo 'FIX1: the change, in words' > "$tmp/srv/$n/title"
done
printf 'Closes #1\nFixes #2\n' > "$tmp/srv/50/pr"
printf 'Closes #2, closes #4 and #6 fixes #6\n' > "$tmp/srv/51/pr"
printf 'No closing keyword: #1\n' > "$tmp/srv/52/pr"
run "$script" pr 50
{ [ "$rc" = 1 ] && grep -q '^#1: acceptance criteria with no verdict' "$tmp/out" &&
	grep -q '^#2: every acceptance criterion has a verdict' "$tmp/out"; } ||
	bad "pr: an open criterion: exit $rc, $(tr '\n' '|' < "$tmp/out")"
run "$script" pr 51
[ "$rc" = 0 ] || bad "pr: verdicts, a non-card and a pull request: exit $rc, $(tr '\n' '|' < "$tmp/out")"
run "$script" pr 52
[ "$rc" = 0 ] || bad "pr: closes nothing: exit $rc"
logged '^issue ' && bad "pr: an issue was edited"

# pr_cases SCRIPT: the title rule in the pr mode. prcase RC PR WANT: pull
# request PR exits RC and prints a line that holds WANT.
prcase()
{
	run "$s" pr "$2"
	if [ "$rc" != "$1" ] || ! grep -q -- "$3" "$tmp/out" || logged '^stdin-read'; then
		[ "$s" = "$script" ] && bad "pr: $2: exit $rc, want $1 and '$3': $(tr '\n' '|' < "$tmp/out")"
		r=1
	fi
}
pr_cases()
{
	s=$1 r=0
	prcase 0 51 '^#2: every acceptance criterion has a verdict'
	prcase 0 52 'closes no issue'
	prcase 1 53 'the title is refused: "swarm lane" is a stock phrase'
	prcase 1 54 'the title is refused: it has 3 characters'
	prcase 1 55 'the title is refused: "swarm lane" is a stock phrase'
	prcase 1 55 '^#1: acceptance criteria with no verdict'
	prcase 1 56 'cannot read the title of pull request 56'
	prcase 1 57 'cannot read the title of pull request 57'
	prcase 1 58 '^no acceptance section: .*"Acceptance criteria" (level 2 to 4)$'
	return $r
}
# served PR TITLE BODY
served()
{
	mkdir -p "$tmp/srv/$1"
	printf '%s\n' "$2" > "$tmp/srv/$1/title"
	printf '%s\n' "$3" > "$tmp/srv/$1/pr"
}
served 53 'FIX2: swarm lane' 'Closes #2'
served 54 'FIX2: fix' 'closes nothing'
served 55 'FIX1: swarm lane' 'Closes #1'
served 56 x 'Closes #2'
rm -f "$tmp/srv/56/title"
served 57 '' 'Closes #2'
served 58 'FIX1: the change, in words' 'Closes #10'
pr_cases "$script" || true

# ── command ─────────────────────────────────────────────────────────────
serve 20 open state:backlog,requires:physical-gpu '## Scope
Run scripts/pins.sh
## Acceptance criteria
- [ ] it is fast @someone'
serve 21 open state:backlog,requires:ios-device "## Acceptance
- [ ] fast (bench: $gmcase)
- [ ] same picture: scripts/pins.sh compare"
serve 22 open state:backlog,requires:tvos-device '## Acceptance
- [ ] a person looks; no command: only a hand on the remote shows it'
serve 23 open state:backlog,requires:apple7-mac '## Acceptance
- [ ] fast (bench: no-such-case)
```
scripts/no-such.sh; tests/../scripts/pins.sh $(touch '"$tmp"'/pwned4)
```'
serve 24 open state:backlog,requires:none "$open_body"
serve 25 open requires:physical-gpu "$open_body"
serve 26 closed state:done,requires:physical-gpu "$open_body"
serve 27 open state:backlog,requires:physical-gpu '## Acceptance
- [ ] no command:'
serve 28 open state:backlog,requires:physical-gpu '## Acceptance
- [ ] CI waits: .github/scripts/no-such.sh, scripts/bench/bench.sh (`bench: null-sleep`)'
serve 30 open state:backlog,requires:physical-gpu '## Acceptance
- [ ] fast: `scripts/bench/bench.sh baseline put null-sleep HEAD`; scripts/pins.sh'
serve 29 open state:backlog,requires:physical-gpu "## Acceptance
$(awk 'BEGIN { for (i = 10; i < 35; i++) print "- [ ] (bench: none-" i ")" }')"
# told SCRIPT N TEXT: card N gets one comment that holds TEXT.
told()
{
	run "$1" command "$2"
	[ "$rc" = 0 ] && [ "$(grep -c '^issue ' "$tmp/srv/log")" = 1 ] &&
		logged "^issue comment $2 --body-file" && grep -qF -- "$3" "$tmp/srv/comment" && return 0
	[ "$1" = "$script" ] && bad "command: $2: exit $rc, no '$3': $(cat "$tmp/srv/log" "$tmp/out" | tr '\n' '|')"
	return 1
}
command_cases()
{
	s=$1 r=0
	rm -f "$tmp"/srv/*/comments "$tmp"/srv/*/others
	told "$s" 27 'they name no command and give no reason' || r=1
	told "$s" 23 'no benchmark case `no-such-case`' || r=1
	told "$s" 23 'no script `scripts/no-such.sh`' || r=1
	told "$s" 30 'they name `scripts/bench/bench.sh` with no marker' || r=1
	told "$s" 29 '- and 5 more' || r=1
	[ "$(grep -c 'no benchmark case' "$tmp/srv/comment" 2>/dev/null)" = 20 ] || r=1
	told "$s" 20 'they name no command and give no reason' || r=1
	# told again only for other findings, or when another person wrote it
	cp "$tmp/srv/comment" "$tmp/srv/20/others" 2>/dev/null || return 1
	told "$s" 20 'they name no command' || r=1
	cp "$tmp/srv/20/others" "$tmp/srv/20/comments"
	cp "$tmp/srv/20/others" "$tmp/srv/23/comments"
	told "$s" 23 'no-such-case' || r=1
	for c in 20 21 22 24 25 26 28; do
		run "$s" command "$c"
		if [ "$rc" != 0 ] || logged '^issue ' || logged '^stdin-read'; then
			[ "$s" = "$script" ] && bad "command: $c: exit $rc, log: $(tr '\n' '|' < "$tmp/srv/log")"
			r=1
		fi
	done
	if [ -e "$tmp/pwned4" ]; then bad "command: text from a card was run"; fi
	return $r
}
command_cases "$script" || true
rm -f "$tmp"/srv/20/comments

# ── failure matrix ──────────────────────────────────────────────────────
# Each gh call fails in turn, in both modes (FIX203, AR-01): the mode must
# exit non-zero, print the one line "card-acceptance: <name> failed", and make
# no further gh call, so a failed read edits no card. Rows: ARGS|GLOB|N|NAME,
# the N-th gh call matching GLOB fails (0: none; GLOB is still the last call).
# The first page of card 9's labels does not hold its state:promoted. The
# title read of the pr mode has its own line: pr_cases, 56. A mutant stops at
# the first row that refuses it.
fail_cases()
{
	s=$1 r=0
	while IFS='|' read -r args fail_glob fail_n want; do
		# shellcheck disable=SC2086 # the words are the arguments
		run "$s" $args
		last=$(tail -n 1 "$tmp/srv/log")
		# shellcheck disable=SC2254 # a glob on purpose
		case $last in
		$fail_glob) last= ;;
		esac
		if [ "$rc" = 0 ] || [ -n "$last" ] || ! grep -Fxq "card-acceptance: $want failed" "$tmp/out"; then
			r=1
			[ "$s" = "$script" ] || break
			bad "failure: $args, call '$fail_glob' #$fail_n: exit $rc${last:+, went on to '$last'}, $(tr '\n' '|' < "$tmp/out")"
		fi
	done <<'ROWS'
closed 2 completed|*--jq .state*|1|the state read of #2
closed 2 completed|*has(*|1|the issue read of #2
closed 2 completed|*issues/2 --jq .body*|1|the body read of #2
closed 2 completed|*/labels*|1|the labels read of #2
closed 9 completed|*/labels*|1|the labels read of #9
closed 7 completed|issue comment*|1|the comment on #7
closed 7 completed|issue reopen*|1|the reopen of #7
closed 7 completed|issue edit*--add-label*|1|the state:review label on #7
closed 7 completed|*/labels*|2|the labels re-read of #7
closed 1 completed|issue edit*--remove-label*|1|the removal of state:done from #1
pr 51|*pulls/51 --jq .body*|1|the body read of pull request 51
pr 51|*has(*|1|the issue read of #2
pr 51|*issues/2 --jq .body*|1|the body read of #2
pr 51|*/labels*|1|the labels read of #2
pr 51|*has(*|2|the issue read of #4
pr 51|*/labels*|2|the labels read of #4
command 20|*--jq .state*|1|the state read of #20
command 20|*/comments*|1|the comments read of #20
command 20|issue comment*|1|the comment on #20
closed 8 completed|*has(*|0|the issue read of #8 (neither true nor false)
ROWS
	fail_glob='' fail_n=1
	return $r
}
fail_cases "$script" || true

# ── workflow ────────────────────────────────────────────────────────────
# lines FILE: the file without comment lines.
lines() { grep -v '^[[:space:]]*#' "$1"; }
has() { lines "$1" | grep -Fxq -- "$2" || bad "workflow: $1 lacks the line '$2'"; }
has "$wf" 'on:'
has "$wf" '  issues:'
has "$wf" '    types: [closed]'
has "$wf" '        scripts/card-acceptance.sh closed "$N" "$REASON"'
has "$wfcmd" '    types: [opened, edited]'
has "$wfcmd" '        scripts/card-acceptance.sh command "$N"'
has "$wfcmd" '      issues: write'
[ "$(lines "$wfcmd" | grep -c ': write')" = 1 ] || bad "workflow: $wfcmd asks for more than one write permission"
# The pull-request workflow, whole: what is not in this text is refused.
cat > "$tmp/wfpr_want" <<'EOF'
name: Card acceptance (pull request)
run-name: card-acceptance-pr
on:
  pull_request:
    types: [opened, edited, synchronize, reopened]
permissions: {}
jobs:
  acceptance:
    name: Acceptance verdicts
    runs-on: ubuntu-latest
    timeout-minutes: 5
    permissions:
      contents: read
      issues: read
      pull-requests: read
    steps:
    - name: Check out repository code
      uses: actions/checkout@PIN
      with:
        persist-credentials: false
    - name: Check the title and the verdicts
      env:
        GH_TOKEN: ${{ github.token }}
        GH_REPO: ${{ github.repository }}
        N: ${{ github.event.pull_request.number }}
      shell: sh
      run: |
        scripts/card-acceptance.sh pr "$N"
EOF
# lintpr FILE: FILE is that text, comment lines and the checkout's pin (which
# tests/check-workflow-pins.sh holds) aside; prints the difference.
lintpr()
{
	lines "$1" | sed 's/^\(      uses: actions\/checkout@\)[0-9a-f]\{40\}\( # v[0-9.]*\)\{0,1\}$/\1PIN/' |
		diff "$tmp/wfpr_want" -
}
lintpr "$wfpr" > "$tmp/out" ||
	bad "workflow: $wfpr is not the text this check expects (< expected, > found): $(tr '\n' '|' < "$tmp/out")"
for f in "$wf" "$wfpr" "$wfcmd"; do
	has "$f" 'permissions: {}'
	has "$f" '      contents: read'
	has "$f" '        persist-credentials: false'
	has "$f" '      shell: sh'
	lines "$f" | grep -q 'contents: write' && bad "workflow: $f lets a job write contents"
	lines "$f" | grep -q 'pull_request_target' && bad "workflow: $f runs on pull_request_target"
	[ "$(lines "$f" | grep -c '^on:')" = 1 ] || bad "workflow: $f has not one on:"
	[ "$(lines "$f" | grep -c 'run: |$')" = 1 ] || bad "workflow: $f has not one run block"
	# The run block: the lines after "run: |" indented deeper than it.
	awk '/^ *run: \|$/ { ind = index($0, "r"); inrun = 1; next }
		inrun { match($0, /^ */); if ($0 != "" && RLENGTH < ind) inrun = 0; else print }' \
		"$f" > "$tmp/run"
	grep -q '\${{' "$tmp/run" && bad "workflow: $f expands an expression in its run block"
	[ "$(grep -c '[^[:space:]]' "$tmp/run")" = 1 ] || bad "workflow: $f's run block is not one line"
done
on_pr=$(lines "$wf" | sed -n '/^on:/,/^[a-z]/p' | grep -c 'pull_request\|push\|workflow_dispatch\|schedule' || true)
[ "$on_pr" = 0 ] || bad "workflow: $wf runs on more than issues closed"
cl_name=$(sed -n 's/^name: //p' "$wfcl")
lines "$wfcl" | grep -Fxq '  group: ${{ github.workflow }}-${{ github.event.issue.number }}' ||
	bad "workflow: $wfcl's concurrency group is not the one this check expects"
has "$wf" "  group: $cl_name-\${{ github.event.issue.number }}"

# ── yaml ────────────────────────────────────────────────────────────────
# The acceptance workflow as ruby's yaml (Psych) reads it, so a condition
# is found whatever its quoting or layout. ARGV: the workflow file. It
# prints a line for each refusal and exits 1 when it printed one, 3 when
# yaml cannot be loaded.
yaml_prog='
ME = "check-card-acceptance"
begin
  require "yaml"
rescue LoadError
  puts ME + ": ruby cannot load its yaml library; nothing was checked"
  exit 3
end
file = ARGV[0]
group = ARGV[1]
$bad = false
def refuse(file, why)
  puts "yaml: " + file + ": " + why
  $bad = true
end
doc = YAML.safe_load(File.read(file), aliases: false)
unless doc.is_a?(Hash) && doc["jobs"].is_a?(Hash)
  refuse(file, "no jobs map")
  exit 1
end
# The documented policy: the group of card-close-labels.yml for the same
# issue, and a run that waits rather than cancels.
cc = doc["concurrency"]
if !cc.is_a?(Hash)
  refuse(file, "no top-level concurrency map")
else
  refuse(file, "concurrency group is not " + group) unless cc["group"] == group
  refuse(file, "cancel-in-progress is not false") unless cc["cancel-in-progress"] == false
end
# The text too: this yaml is 1.1, which reads "no" or "off" as false, and
# the one cancel-in-progress line must be the literal the policy names.
cip = File.readlines(file).map(&:chomp).grep(/^\s*cancel-in-progress\s*:/)
unless cip == ["  cancel-in-progress: false"]
  refuse(file, "cancel-in-progress is not written as the one line \"  cancel-in-progress: false\"")
end
doc["jobs"].each do |name, job|
  unless job.is_a?(Hash)
    refuse(file, "job " + name.to_s + " is not a map")
    next
  end
  refuse(file, "job " + name.to_s + " has its own concurrency") if job.key?("concurrency")
  # A skipped job or step counts as passing, so no condition of any kind
  # may stand between a close and the check (TASK286), as for
  # card-acceptance-pr.yml.
  skip = "; a skipped job counts as passing, so every close must be checked"
  refuse(file, "job " + name.to_s + " has an if" + skip) if job.key?("if")
  refuse(file, "job " + name.to_s + " has needs" + skip) if job.key?("needs")
  steps = job["steps"].is_a?(Array) ? job["steps"] : []
  steps.each_with_index do |st, i|
    if st.is_a?(Hash) && st.key?("if")
      refuse(file, "job " + name.to_s + " step " + i.to_s + " has an if" + skip)
    end
  end
end
exit($bad ? 1 : 0)
'
# wf_yaml FILE: the refusals for the acceptance workflow FILE on stdout;
# returns non-zero when there is one or when the parse cannot run.
wf_yaml()
{
	if ! command -v ruby > /dev/null 2>&1; then
		echo "$me: no ruby on PATH (its yaml parses the workflow); nothing was checked"
		return 1
	fi
	_s=0
	ruby --disable-gems -e "$yaml_prog" -- "$1" "$cl_name-\${{ github.event.issue.number }}" \
		> "$tmp/yaml.raw" 2>&1 || _s=$?
	cat "$tmp/yaml.raw"
	if [ "$_s" -ne 0 ] && [ ! -s "$tmp/yaml.raw" ]; then
		echo "$me: ruby failed (status $_s); the workflow was not checked"
	fi
	return "$_s"
}
# yaml_cases FILE: 0 when FILE passes; reports only for the real workflow.
yaml_cases()
{
	if ! wf_yaml "$1" > "$tmp/yaml.out" 2>&1; then
		[ "$1" = "$wf" ] && bad "$(tr '\n' '|' < "$tmp/yaml.out")"
		return 1
	fi
	return 0
}
yaml_cases "$wf" || true

# ── mutants ─────────────────────────────────────────────────────────────
# mutant TAG SED-EXPR CASES: a copy of the script edited by SED-EXPR must
# fail CASES (parse_cases, closed_cases, title_cases or pr_cases).
mutant()
{
	sed "$2" "$script" > "$tmp/root/scripts/mutant.sh"
	if cmp -s "$script" "$tmp/root/scripts/mutant.sh"; then
		bad "mutant $1: the edit changed nothing"
		return
	fi
	if "$3" "$tmp/root/scripts/mutant.sh"; then
		bad "mutant $1: not caught"
	fi
}
# The copy unedited passes, so a mutant is caught for its edit alone.
sed -n p "$script" > "$tmp/root/scripts/same.sh"
if ! record_cases "$tmp/root/scripts/same.sh" || ! command_cases "$tmp/root/scripts/same.sh"; then
	bad "mutants: the unedited copy fails"
fi
mutant rec-not-asked 's/ && (why = unproved(text)) != ""/ \&\& 0/' record_cases
mutant rec-any-case '/f\["case"\] != c/d' record_cases
mutant rec-any-hash 's/f\["case_hash"\] != hash\[c\]/0/' record_cases
mutant rec-any-commit 's/length(f\["commit"\]) != 40/0/' record_cases
mutant rec-any-median 's/ || f\["median"\] !~ .*) why/) why/' record_cases
mutant rec-any-quiet 's/f\["quiet"\] != "yes"/0/' record_cases
mutant rec-stub-unsaid '/f\["source"\] == "stub"/d' record_cases
mutant rec-any-source 's/f\["source"\] != "system"/0/' record_cases
mutant rec-any-game-mode 's/f\["game_mode"\] != "on"/0/' record_cases
mutant rec-game-mode-always 's/gm\[c\] == 1 && //' record_cases
mutant rec-first-marker 's/if (why != "") return why/return why/' record_cases
mutant rec-no-such-case 's/if (hash\[c\] == "none") return.*/if (hash[c] == "none") return ""/' record_cases
mutant rec-bad-name 's/: "its marker names no case.*/: ""/' record_cases
mutant rec-ticks-kept "s/tr -d '\`' < \"\$1\" | tr/cat \"\$1\" | tr/" record_cases
mutant rec-any-quoted 's/name == "<case>"/name ~ \/^<\//' record_cases
mutant rec-no-hint 's/ ": paste it under .*//' record_cases
mutant rec-despite-verdict 's/ \&\& !verdict(text, lines)//' record_cases
mutant rec-any-dropped 's/!verdict(text, lines)/!settled(text)/' record_cases
mutant cmd-bench-alone '/= scripts\/bench\/bench.sh \]/d' command_cases
mutant rec-raw-control '/gsub(.*037/d' record_cases
mutant rec-raw-command '/gsub(.*# #\[/d' record_cases
mutant cmd-ticks-kept "s/tr -d '\`' < \"\$1\" | tr/cat \"\$1\" | tr/" command_cases
mutant cmd-no-left-edge 's/(^|\[^A-Za-z0-9_.\\\/-\])(/(/' command_cases
mutant cmd-no-limit 's/head -n 20/cat/' command_cases
mutant cmd-no-rest '/more"$/d' command_cases
mutant cmd-any-label 's/ || ! grep -Exq "$hardware"[^;]*; then/; then/' command_cases
mutant cmd-any-state 's/"$st" != open/"$st" = none/' command_cases
mutant cmd-no-reason-kept 's/grep -qi .no command:.*"$1" ||/false ||/' command_cases
mutant cmd-empty-reason 's/no command:\[\[:space:\]\]\*.*\]. "$1"/no command:'"'"' "$1"/' command_cases
mutant cmd-whole-body 's/unverdicted "$tmp\/body" all >/cat "$tmp\/body" >/' command_cases
mutant cmd-no-fence 's/else if (all) print line/else if (0) print line/' command_cases
mutant cmd-any-script 's/\[ -f "$root\/$_c" \]/true/' command_cases
mutant cmd-any-bench-case 's/\[ -f "$root\/scripts\/bench\/cases\/$_c.case" \] ||/true ||/' command_cases
mutant cmd-told-again 's/if tr -d .*"$tmp\/told" .*; then/if false; then/' command_cases
mutant cmd-told-by-anyone 's/select(.user.login == "github-actions\[bot\]") | //' command_cases
mutant cmd-one-hash 's/$(cksum < "$tmp\/found" | tr . . -)/x/' command_cases
mutant no-reopen '/gh issue reopen/d' closed_cases
mutant no-nosec 's/^		if (box \&\& !named) print nosec$//' parse_cases
mutant nosec-despite-heading 's/if (box \&\& !named)/if (box)/' parse_cases
mutant nosec-counts-fenced 's/^		if (code != "") {$/		if (0) {/;s/^			code = substr.*$/			code = ""/' parse_cases
mutant nosec-one-line-code 's/```+\[^`\]\*\$|~~~/```|~~~/' parse_cases
mutant nosec-long-fence 's/```+\[^`\]/```[^`]/' parse_cases
mutant nosec-fence-run 's/code = substr(code, 1, RLENGTH)/code = substr(code, 1, 3)/' parse_cases
mutant nosec-fence-mixed 's/match(code, \/^(`+|~+)\/)/match(code, \/^[`~]+\/)/' parse_cases
mutant nosec-close-info 's/ code substr(code, 1, 1) "\*\[ \\t\]\*\$"/ code/' parse_cases
mutant nosec-close-indented 's/if (line ~ ("^\[ \\t\]\*" code substr/if (line ~ ("^" code substr/' parse_cases
mutant nosec-link 's/\[\[ xX\]\\\](\[ \\t\]|\$)\/) box/[[ xX]\\]\/) box/' parse_cases
mutant nosec-comment 's/if grep -Fxq "$nosec"/if false \&\& grep -Fxq "$nosec"/' closed_cases
mutant no-unticked 's/if (ticked) return 1/return 1/' parse_cases
mutant no-dropped-reason 's|dropped:\[ \\t\]\*\[^ \\t\]|dropped:|' parse_cases
mutant no-state-check 's/\[ "\$st" = closed \] ||/true ||/' closed_cases
mutant no-fence '/^	\/\^\[ \\t\]\*(```|~~~)\/ {$/,/^	}$/d' parse_cases
mutant no-stock "s/^stock=.*/stock='no such phrase'/" title_cases
mutant stock-case 's/^		s = tolower(s)$//' title_cases
mutant stock-after-colon 's/words(after) == phrase\[i\] || //' title_cases
mutant stock-after-word-only-id 's/(!ids \&\& t !~ [^)]*)/!ids/' title_cases
mutant stock-after-any-words 's/ || (!ids \&\& t !~ [^)]*)//' title_cases
mutant stock-any-joint 's/"^\[a-z\]+\[0-9\]+( slice \[0-9\]+)? "/"^$"/' title_cases
mutant stock-joint-no-slice 's/( slice \[0-9\]+)?//' title_cases
mutant min-lower 's/^title_min=15$/title_min=14/' title_cases
mutant min-higher 's/^title_min=15$/title_min=16/' title_cases
mutant bytes-counted "s/ | tr -d '.200-.277'//" title_cases
mutant id-first-of-list 's/^			if (rest !~ .*) break$/			break/' title_cases
mutant id-not-needed 's/^		if (!ids) exit 0$//' title_cases
mutant pr-no-title 's/^	title "$tmp\/title" || badtitle=1$//' pr_cases
mutant pr-title-lost-no-card 's/exit "$badtitle"; }/exit 0; }/' pr_cases
mutant pr-title-lost-cards 's/^	exit "$badtitle"$/	exit 0/' pr_cases
mutant pr-title-read-fails-open '/cannot read the title/{n;s/exit 1/_ok=1; exit 0/;}' pr_cases

# wmutant TAG SED-EXPR: a copy of the pull-request workflow edited by
# SED-EXPR must be refused.
wmutant()
{
	sed "$2" "$wfpr" > "$tmp/mutant.yml"
	if cmp -s "$wfpr" "$tmp/mutant.yml"; then
		bad "mutant $1: the edit changed nothing"
	elif lintpr "$tmp/mutant.yml" > /dev/null; then
		bad "mutant $1: not caught"
	fi
}
# addline REGEX LINE...: a sed expression that puts LINEs before REGEX's line.
# The comment after them keeps the newline of the last LINE, which $(...) drops
# at the end: the sed of macOS 15 then joins that LINE to REGEX's (PERF15).
addline()
{
	printf '/%s/i\\\n' "$1"
	shift
	while [ $# -gt 1 ]; do printf '%s\\\n' "$1"; shift; done
	printf '%s\n#\n' "$1"
}
wmutant step-removed '/- name: Check the title/,$d'
wmutant run-ignored 's/ pr "$N"$/ pr "$N" || true/'
wmutant run-commented 's/^        scripts/        # scripts/'
wmutant no-opened 's/\[opened, /[/'
wmutant no-edited 's/ edited,//'
wmutant no-synchronize 's/ synchronize,//'
wmutant renamed 's/name: Acceptance verdicts/name: Verdicts/'
wmutant cancels "$(addline '^jobs:' 'concurrency:' '  group: pr-${{ github.event.pull_request.number }}' '  cancel-in-progress: true')"
wmutant cancels-pending "$(addline '^jobs:' 'concurrency:' '  group: pr-${{ github.event.pull_request.number }}' '  cancel-in-progress: false')"
wmutant cancels-in-job "$(addline '^    steps:' '    concurrency: acceptance')"
wmutant job-skipped "$(addline '^    steps:' "    if: github.event.action != 'edited'")"
wmutant step-forgiven "$(addline '^      shell: sh' '      continue-on-error: true')"
wmutant paths-filter "$(addline '^permissions: ' '    paths-ignore: [docs/**]')"

# wf_mutant TAG SED-EXPR TEXT: a copy of the acceptance workflow edited by
# SED-EXPR must fail yaml_cases with the refusal TEXT, so a mutant that
# breaks the yaml, or is refused for another reason, is not counted as
# caught.
wf_mutant()
{
	sed "$2" "$wf" > "$tmp/mutant.yml"
	if cmp -s "$wf" "$tmp/mutant.yml"; then
		bad "mutant $1: the edit changed nothing"
		return
	fi
	if yaml_cases "$tmp/mutant.yml"; then
		bad "mutant $1: not caught"
	elif ! grep -Fq -- "$3" "$tmp/yaml.out"; then
		bad "mutant $1: refused, but not with '$3': $(tr '\n' '|' < "$tmp/yaml.out")"
	fi
}
wf_mutant actor-condition 's/^    timeout-minutes: 5$/    if: github.actor == github.repository_owner/' \
	'job acceptance has an if'
wf_mutant sender-condition "$(addline '^    timeout-minutes: 5$' '    if: github.event.sender.login == github.repository_owner')" \
	'job acceptance has an if'
wf_mutant if-false "$(addline '^    timeout-minutes: 5$' '    if: false')" \
	'job acceptance has an if'
wf_mutant step-condition "$(addline '^      shell: sh$' '      if: always()')" \
	'job acceptance step 1 has an if'
wf_mutant job-needs "$(addline '^    timeout-minutes: 5$' '    needs: [other]')" \
	'job acceptance has needs'
wf_mutant job-concurrency "$(addline '^    steps:$' '    concurrency: x')" \
	'job acceptance has its own concurrency'
wf_mutant cancel-in-progress 's/^  cancel-in-progress: false$/  cancel-in-progress: true/' \
	'cancel-in-progress is not false'
wf_mutant cancel-in-progress-no 's/^  cancel-in-progress: false$/  cancel-in-progress: no/' \
	'cancel-in-progress is not written'
wf_mutant group-renamed 's/^  group: Card close labels-/  group: Card acceptance-/' \
	'concurrency group is not'
# One per gh status check (FIX203): "|| fail" becomes "|| true".
mutant no-pr-read-status 's/fail "the body read of pull request/true "/' fail_cases
mutant no-state-read-status 's/fail "the state read/true "/' fail_cases
mutant no-issue-read-status 's/fail "the issue read of #\$1"$/true/' fail_cases
mutant no-issue-read-shape 's/^	true) return 1 ;;$/	*) return 1 ;;/' fail_cases
mutant no-body-read-status 's/fail "the body read of #/true "/' fail_cases
mutant no-labels-read-status 's/fail "the labels read/true "/' fail_cases
mutant no-labels-reread-status 's/fail "the labels re-read/true "/' fail_cases
mutant no-command-state-status 's/fail "the state read/true "/' fail_cases
mutant no-comments-read-status 's/fail "the comments read/true "/' fail_cases
mutant no-comment-status 's/fail "the comment on/true "/' fail_cases
mutant no-reopen-status 's/fail "the reopen of/true "/' fail_cases
mutant no-review-label-status 's/fail "the state:review label/true "/' fail_cases
mutant no-removal-status 's/fail "the removal of/true "/' fail_cases
mutant no-title-read-status 's/^	if ! gh api \(.*\) ||$/	if ! { gh api \1 || true; } ||/' pr_cases

if [ "$fails" -ne 0 ]; then
	echo "$me: $fails failure(s)" >&2
	exit 1
fi
echo "$me: ok"
_ok=1
