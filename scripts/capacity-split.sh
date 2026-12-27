#!/bin/sh
# capacity-split.sh: the owner's capacity split over the last merges (TASK341,
# docs/runbook/TASK341.md). Read-only: it only reads the GitHub REST API.
#
#   scripts/capacity-split.sh [--repo owner/name] [--last N] [--range FROM..TO]
#
# It lists the merged pull requests of the default branch, oldest to newest
# by merged_at: the last N (default 20), or with --range every merge whose
# merged_at lies from that of PR FROM through that of PR TO, both included
# (a merge-time window, so an older-numbered PR merged inside it is in). It
# finds each one's card (the card id at the start of the title, else the
# issue the body closes or is part of), classes the card as feature, fix or
# follow-up, prints one line a merge, the counts against 70/15/15 and the
# class that is due (the one furthest below its share). One PR is one merge
# with one class, however many cards it closes.
#
# It never guesses: a PR that names no card, a card with no id: label, a
# card with no kind: label, more than one, or one the table does not class
# (kind:decision, even beside origin:review), or a card with no origin:
# label or one not in the repository's label set ends the run with exit 1,
# the PR and card named, and no split is printed. A failed gh call ends it
# with exit 2.
#
# CAPACITY_SPLIT_FIXTURE_DIR (used by tests/check-capacity-split.sh alone)
# replaces every gh call with recorded JSON files from that directory:
# repo.json, labels.json, pulls.json, issue-<N>.json, labelled-<ID>.json.

# THE MAPPING. One table; the runbook says where it comes from.
# A card's class is the first row whose label is on the card, rows in order.
#   label                 class
CLASS_TABLE='
origin:review           followup
origin:pre-pr-review    followup
origin:arch-review      followup
kind:feature            feature
kind:fix                fix
kind:chore              fix
kind:harness            fix
kind:docs               fix
'
# A card's one kind: value must have a row here (kind:decision has none, so it
# is refused, not guessed); its origin: values must be labels the repository
# has. The target shares, percent:
SHARE_feature=70
SHARE_fix=15
SHARE_followup=15

set -u

repo=""
last=20
range=""
while [ $# -gt 0 ]; do
	case $1 in
	--repo) repo=${2:?--repo needs owner/name}; shift 2 ;;
	--last) last=${2:?--last needs a number}; shift 2 ;;
	--range) range=${2:?--range needs FROM..TO}; shift 2 ;;
	*) echo "capacity-split: unknown argument: $1" >&2; exit 2 ;;
	esac
done
case $last in ''|*[!0-9]*) echo "capacity-split: --last wants a number" >&2; exit 2 ;; esac
range_from=""
range_to=""
if [ -n "$range" ]; then
	range_from=${range%%..*}
	range_to=${range##*..}
	case $range_from$range_to in ''|*[!0-9]*) echo "capacity-split: --range wants FROM..TO as PR numbers" >&2; exit 2 ;; esac
	case $range in *..*) ;; *) echo "capacity-split: --range wants FROM..TO" >&2; exit 2 ;; esac
fi

fixture=${CAPACITY_SPLIT_FIXTURE_DIR:-}

tmp=$(mktemp -d "${TMPDIR:-/tmp}/capacity-split.XXXXXX") || exit 2
_ok=0
trap '_rc=$?; rm -rf "${tmp:?}"; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
trap 'rm -rf "${tmp:?}"; exit 129' HUP
trap 'rm -rf "${tmp:?}"; exit 130' INT
trap 'rm -rf "${tmp:?}"; exit 143' TERM

# fetch <fixture-file> <out> <gh api args...>: the response, every page of it,
# into <out>; non-zero when gh fails, whatever it printed before failing.
fetch() {
	f=$1; o=$2; shift 2
	if [ -n "$fixture" ]; then
		cat "${fixture:?}/$f" > "$o"
	else
		gh api "$@" > "$o" </dev/null
	fi
}
ghfail() {
	echo "capacity-split: gh api failed: $*" >&2
	exit 2
}

if [ -z "$repo" ]; then
	if [ -n "$fixture" ]; then
		repo=fixture/repo
	else
		gh repo view --json nameWithOwner > "${tmp:?}/repo-name" </dev/null || ghfail "gh repo view"
		repo=$(jq -r .nameWithOwner < "${tmp:?}/repo-name") || exit 2
	fi
fi

fetch repo.json "${tmp:?}/repo" "repos/$repo" || ghfail "repos/$repo"
default_branch=$(jq -r '.default_branch' < "${tmp:?}/repo") || exit 2

# The accepted origin: values: the origin: labels the repository has.
fetch labels.json "${tmp:?}/labelset" --paginate "repos/$repo/labels?per_page=100" || ghfail "repos/$repo/labels"
jq -r '.[].name | select(startswith("origin:"))' < "${tmp:?}/labelset" > "${tmp:?}/origins" || exit 2
# The kind: values the table classes.
printf '%s\n' "$CLASS_TABLE" | awk '$1 ~ /^kind:/ { print $1 }' > "${tmp:?}/kinds"

# The merged pull requests of the default branch: number, merged_at, the card
# id at the start of the title, the issue the body closes or is part of.
fetch pulls.json "${tmp:?}/pulls" --paginate "repos/$repo/pulls?state=closed&per_page=100" ||
	ghfail "repos/$repo/pulls"
jq -r --arg b "$default_branch" '
	.[]
	| select(.merged_at != null and .base.ref == $b)
	| [.number, .merged_at,
	   ((.title | capture("^(?<id>[A-Z]+[0-9]+):") | .id) // "-"),
	   (((.body // "") | capture("(?i)\\b(closes|fixes|resolves|part of) #(?<n>[0-9]+)") | .n) // "-")]
	| @tsv' < "${tmp:?}/pulls" > "${tmp:?}/merged-raw" || exit 2
sort -t "$(printf '\t')" -k2,2 -k1,1n "${tmp:?}/merged-raw" > "${tmp:?}/merged" || exit 2

if [ -n "$range" ]; then
	at_from=$(awk -F '\t' -v n="$range_from" '$1 == n { print $2 }' "${tmp:?}/merged")
	at_to=$(awk -F '\t' -v n="$range_to" '$1 == n { print $2 }' "${tmp:?}/merged")
	if [ -z "$at_from" ] || [ -z "$at_to" ]; then
		echo "capacity-split: --range: #$range_from and #$range_to must both be merges to $default_branch" >&2
		exit 2
	fi
	awk -F '\t' -v a="$at_from" -v b="$at_to" '($2 "") >= (a "") && ($2 "") <= (b "")' "${tmp:?}/merged" > "${tmp:?}/sel"
else
	tail -n "$last" "${tmp:?}/merged" > "${tmp:?}/sel"
fi
if [ ! -s "${tmp:?}/sel" ]; then
	echo "capacity-split: no merged pull request selected" >&2
	exit 2
fi

# labels_of <issue number>: the label names, one a line.
labels_of() {
	if [ -n "$fixture" ]; then
		jq -r '.labels[].name' < "${fixture:?}/issue-$1.json" || return 1
	else
		gh api "repos/$repo/issues/$1" > "${tmp:?}/issue" </dev/null || return 2
		jq -r '.labels[].name' < "${tmp:?}/issue" || return 1
	fi
}
# labels_of_id <card id>: the labels of the issue that carries id:<card id>.
labels_of_id() {
	if [ -n "$fixture" ]; then
		[ -f "${fixture:?}/labelled-$1.json" ] || return 0
		jq -r '(.[0].labels // [])[].name' < "${fixture:?}/labelled-$1.json" || return 1
	else
		gh api "repos/$repo/issues?labels=id:$1&state=all&per_page=1" > "${tmp:?}/issue" </dev/null || return 2
		jq -r '[.[] | select(.pull_request == null)] | (.[0].labels // [])[].name' < "${tmp:?}/issue" || return 1
	fi
}

tab=$(printf '\t')
: > "${tmp:?}/errors"
: > "${tmp:?}/classes"
while IFS="$tab" read -r pr merged title_id issue; do
	if [ "$title_id" != "-" ]; then
		labels=$(labels_of_id "$title_id"); st=$?
		[ "$st" -ne 2 ] || ghfail "issues?labels=id:$title_id"
		[ "$st" -eq 0 ] || labels=""
	elif [ "$issue" != "-" ]; then
		labels=$(labels_of "$issue"); st=$?
		[ "$st" -ne 2 ] || ghfail "issues/$issue"
		[ "$st" -eq 0 ] || labels=""
	else
		echo "PR #$pr  (no card)  UNCLASSED"
		echo "PR #$pr names no card (no Closes/Part of #N, no card id in the title)" >> "${tmp:?}/errors"
		continue
	fi
	card=$(printf '%s\n' "$labels" | sed -n 's/^id://p' | head -n 1)
	if [ -z "$card" ]; then
		card=$title_id
		[ "$card" != "-" ] || card="#$issue"
		echo "PR #$pr  $card  UNCLASSED"
		echo "PR #$pr: card $card has no id: label or cannot be read" >> "${tmp:?}/errors"
		continue
	fi
	printf '%s\n' "$labels" > "${tmp:?}/labels"
	kinds=$(grep '^kind:' "${tmp:?}/labels")
	nkind=$(grep -c '^kind:' "${tmp:?}/labels")
	norigin=$(grep -c '^origin:' "${tmp:?}/labels")
	why=""
	[ "$nkind" -ne 0 ] || why="no kind: label"
	[ "$nkind" -le 1 ] || why="more than one kind: label ($(printf '%s' "$kinds" | tr '\n' ' '))"
	[ "$nkind" -ne 1 ] || grep -qxF "$kinds" "${tmp:?}/kinds" || why="$kinds, which the table does not class" # the unclassed refusal
	[ "$norigin" -ne 0 ] || why="${why:+$why and }no origin: label"
	for o in $(grep '^origin:' "${tmp:?}/labels"); do
		grep -qxF "$o" "${tmp:?}/origins" || why="${why:+$why and }$o, which is not a label of $repo"
	done
	if [ -n "$why" ]; then
		echo "PR #$pr  $card  UNCLASSED"
		echo "PR #$pr: card $card has $why" >> "${tmp:?}/errors"
		continue
	fi
	class=""
	while read -r lab cls; do
		[ -n "$cls" ] || continue
		if grep -qxF "$lab" "${tmp:?}/labels"; then class=$cls; break; fi
	done <<TABLE
$CLASS_TABLE
TABLE
	if [ -z "$class" ]; then
		echo "PR #$pr  $card  UNCLASSED"
		echo "PR #$pr: card $card has labels the table does not class ($(printf '%s' "$labels" | grep -E '^(kind|origin):' | tr '\n' ' '))" >> "${tmp:?}/errors"
		continue
	fi
	echo "PR #$pr  $card  $class"
	echo "$class" >> "${tmp:?}/classes"
done < "${tmp:?}/sel"

if [ -s "${tmp:?}/errors" ]; then
	echo "capacity-split: refusing to guess; fix the labels:" >&2
	sed 's/^/  /' "${tmp:?}/errors" >&2
	exit 1
fi

total=$(wc -l < "${tmp:?}/classes" | tr -d ' ')
awk -v total="$total" -v sf="$SHARE_feature" -v sx="$SHARE_fix" -v sp="$SHARE_followup" '
	{ n[$1]++ }
	END {
		split("feature fix followup", cls, " ")
		share["feature"] = sf; share["fix"] = sx; share["followup"] = sp
		best = ""; bestgap = -1e9
		printf "merges: %d\n", total
		for (i = 1; i <= 3; i++) {
			c = cls[i]
			pct = 100 * n[c] / total
			gap = share[c] - pct
			printf "%-9s %3d  %5.1f%%  (target %d%%)\n", c, n[c], pct, share[c]
			if (gap > bestgap) { bestgap = gap; best = c }
		}
		printf "due: %s\n", best
	}' "${tmp:?}/classes" && _ok=1
