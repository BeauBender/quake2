#!/bin/sh
# capacity-split.sh: the owner's capacity split over the last merges (TASK341,
# docs/runbook/TASK341.md). Read-only: it only reads the GitHub REST API.
#
#   scripts/capacity-split.sh [--repo owner/name] [--last N] [--range FROM..TO]
#
# It lists the merged pull requests of the default branch, oldest to newest
# (the last N, default 20; or every merge numbered FROM..TO), finds the card
# each one closes or names, classes the card as feature, fix or follow-up,
# prints one line a merge, the counts against 70/15/15 and the class that is
# due (the one furthest below its share).
#
# It never guesses: a merged card with no kind: or no origin: label, a PR
# that names no card, or a card with no id: label ends the run non-zero with
# the PR and card named, and no split is printed.
#
# CAPACITY_SPLIT_FIXTURE_DIR (used by tests/check-capacity-split.sh alone)
# replaces every gh call with recorded JSON files from that directory:
# repo.json, pulls.json, issue-<N>.json, labelled-<ID>.json.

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
# A card with a kind: or origin: value that no row classes (kind:decision, say)
# is refused, not guessed. The target shares, percent:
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

# items <fixture-file> <gh api args...>: the elements of an array response,
# one compact JSON object a line.
items() {
	f=$1; shift
	if [ -n "$fixture" ]; then
		jq -c '.[]' < "${fixture:?}/$f"
	else
		gh api "$@" --jq '.[]' </dev/null
	fi
}

if [ -z "$repo" ]; then
	if [ -n "$fixture" ]; then
		repo=fixture/repo
	else
		repo=$(gh repo view --json nameWithOwner --jq .nameWithOwner </dev/null) || exit 2
	fi
fi

if [ -n "$fixture" ]; then
	default_branch=$(jq -r '.default_branch' < "${fixture:?}/repo.json") || exit 2
else
	default_branch=$(gh api "repos/$repo" --jq .default_branch </dev/null) || exit 2
fi

tmp=$(mktemp -d "${TMPDIR:-/tmp}/capacity-split.XXXXXX") || exit 2
trap 'rm -rf "${tmp:?}"' EXIT HUP INT TERM

# The merged pull requests of the default branch: number, merged_at, the card
# id at the start of the title, the issue the body closes or names.
items pulls.json --paginate "repos/$repo/pulls?state=closed&per_page=100" |
	jq -r --arg b "$default_branch" '
		select(.merged_at != null and .base.ref == $b)
		| [.number, .merged_at,
		   ((.title | capture("^(?<id>[A-Z]+[0-9]+):") | .id) // "-"),
		   (((.body // "") | capture("(?i)(closes|fixes|resolves|part of) #(?<n>[0-9]+)") | .n) // "-")]
		| @tsv' | sort -t "$(printf '\t')" -k2,2 -k1,1n > "${tmp:?}/merged" || exit 2

if [ -n "$range" ]; then
	awk -F '\t' -v a="$range_from" -v b="$range_to" '$1 >= a && $1 <= b' "${tmp:?}/merged" > "${tmp:?}/sel"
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
		jq -r '.labels[].name' < "${fixture:?}/issue-$1.json"
	else
		gh api "repos/$repo/issues/$1" --jq '.labels[].name' </dev/null
	fi
}
# labels_of_id <card id>: the labels of the issue that carries id:<card id>.
labels_of_id() {
	if [ -n "$fixture" ]; then
		[ -f "${fixture:?}/labelled-$1.json" ] || return 0
		jq -r '.[0].labels[].name' < "${fixture:?}/labelled-$1.json"
	else
		gh api "repos/$repo/issues?labels=id:$1&state=all&per_page=1" --jq '.[0].labels[].name' </dev/null
	fi
}

tab=$(printf '\t')
: > "${tmp:?}/errors"
: > "${tmp:?}/classes"
while IFS="$tab" read -r pr merged title_id issue; do
	if [ "$issue" != "-" ]; then
		labels=$(labels_of "$issue") || labels=""
	elif [ "$title_id" != "-" ]; then
		labels=$(labels_of_id "$title_id") || labels=""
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
	haskind=$(printf '%s\n' "$labels" | grep -c '^kind:')
	hasorigin=$(printf '%s\n' "$labels" | grep -c '^origin:')
	if [ "$haskind" -eq 0 ] || [ "$hasorigin" -eq 0 ]; then
		echo "PR #$pr  $card  UNCLASSED"
		missing=""
		[ "$haskind" -eq 0 ] && missing="kind:"
		[ "$hasorigin" -eq 0 ] && missing="${missing:+$missing and }origin:"
		echo "PR #$pr: card $card has no $missing label" >> "${tmp:?}/errors"
		continue
	fi
	class=""
	printf '%s\n' "$labels" > "${tmp:?}/labels"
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
	}' "${tmp:?}/classes"
