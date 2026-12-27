#!/bin/sh
# card-acceptance: a card closes as completed only when every one of its
# acceptance criteria carries a verdict (docs/decisions/0015-acceptance-
# verdicts.md, TASK210).
#
# A card is a GitHub issue with a state:* label. Its acceptance criteria are
# the list items of every section of its body whose heading is "Acceptance"
# or "Acceptance criteria" (levels 2 to 4, any letter case). A section ends
# at the next heading of level 1 to 4 or at a "---" line; fenced code (``` or
# ~~~) inside it is skipped. Each top-level item, and each nested task item
# (- [ ] or - [x]), is one criterion. A nested plain item, and an indented
# line that is not an item, continue the criterion above them. A criterion
# has a verdict when:
#   met       it is a ticked task item: - [x] or - [X] (also * and +);
#   moved     its text holds "moved to #N", N an issue number;
#   dropped   its text holds "dropped:" followed by a reason that is not empty.
# Anything else, an unticked box or a plain item with no marker among them,
# has none. The markers are matched in any letter case.
# A body with no such heading but with a task item outside fenced code, ticked
# or not, is refused too: its criteria stand where they are not read (FIX509).
#
# A pull request's title becomes the subject of the squash commit on main (of a
# pull request with one commit, that commit's own subject does), so it must say
# what changed (FIX351). The rule holds for a title whose first
# word is a card id (a letter, then letters, digits, "-" and "_", a digit
# among them). What follows the id, or a list of ids "A1, B2", is refused:
#   stock     when it, or what follows the title's first ":", is one of the
#             phrases in $stock, in any letter case, with any space or
#             punctuation around it or between its words; also after an id
#             and its slice with any joint ("FIX59-swarm lane", "FIX59
#             slice 2 - swarm lane");
#   short     when it has fewer than $title_min characters, not counting the
#             ":" or dash that joins it to the id. A title with no ":" and no
#             dash ("SDL3 to 3.4.2") is not taken for an id and its text, so
#             only an id alone is short there.
# A stock phrase after any one word and a ":" ("ARCH: swarm lane") is refused
# too. Any other title passes.
#
# Usage:
#   card-acceptance.sh title FILE      exit 0 when the pull-request title in
#                                      FILE passes the title rule, 1 with the
#                                      reason when it does not
#   card-acceptance.sh check FILE      print "line N: text" for each criterion
#                                      of the card body in FILE with no
#                                      verdict, or one line when it has task
#                                      boxes and no acceptance section; exit
#                                      0 when there is none, 1
#                                      when there is one, 2 on a usage error
#   card-acceptance.sh refs FILE [REPO]
#                                      print the issue numbers that the pull-
#                                      request body in FILE closes (close,
#                                      fix or resolve in any form, then
#                                      "#N" or "REPO#N"), sorted, once each
#   card-acceptance.sh closed N REASON (.github/workflows/card-acceptance.yml)
#                                      issue N was closed with REASON: when
#                                      it is a card closed as completed and a
#                                      criterion has no verdict, comment the
#                                      lines, reopen it as state:review, and
#                                      exit 1
#   card-acceptance.sh pr N            (.github/workflows/card-acceptance-
#                                      pr.yml) exit 1 when the title of pull
#                                      request N is refused or cannot be
#                                      read, or when a card that it closes
#                                      has a criterion with no verdict
# The closed and pr modes call gh with GH_REPO set (owner/name) and read the
# bodies and labels into files. Text from an issue or a pull request is only
# compared by awk and grep, never run, and never passed as a gh argument
# but through a file. A title is printed in printable ASCII only, after other
# text on its line, with no "::" or "##[", so it is never a workflow command.
# Every gh call's status is checked: a read or a write that fails (a rate
# limit, a 5xx) exits 1 with the one line "card-acceptance: <the call>
# failed", never a pass (FIX203); the title read has its own line.
set -eu
export LC_ALL=C
me=card-acceptance
# The title rule: the stock phrases (lower case, one space between words,
# "|" between phrases) and the least number of characters after the id.
stock='swarm lane|work in progress'
title_min=15
# What a card with task boxes and no acceptance section is told (FIX509).
nosec='no acceptance section: this card has task boxes; expected a heading "Acceptance" or "Acceptance criteria" (level 2 to 4)'

usage()
{
	echo "usage: $me title FILE | check FILE | refs FILE [REPO] | closed N REASON | pr N" >&2
	exit 2
}

# ascii FILE: FILE as one line of printable ASCII: a control character is a
# space, any other character outside ASCII is one "?".
ascii()
{
	tr '\000-\037\177' ' ' < "$1" | tr -d '\200-\277' | tr '\300-\377' '?'
	echo
}

# title FILE: the title rule on the title in FILE. A refusal is one line on
# stderr.
title()
{
	ascii "$1" | awk -v me="$me" -v stock="$stock" -v min="$title_min" '
	function words(s) {
		s = tolower(s)
		gsub(/[^a-z0-9]+/, " ", s)
		gsub(/^ | $/, "", s)
		return s
	}
	function refuse(why) {
		shown = substr(t, 1, 200)
		gsub(/:/, ": ", shown)
		gsub(/##/, "# # ", shown)
		gsub(/ +/, " ", shown)
		printf "%s: the title is refused: %s. It reads: %s\n", me, why, shown
		printf "%s: write \"<ID>: \" and what the change does (%d characters or more); editing the title starts a new run, and \"gh run rerun\" clears this one\n", me, min
		exit 1
	}
	{
		gsub(/ +/, " ")
		gsub(/^ | $/, "")
		t = rest = $0
		if (t == "") refuse("it is empty")
		id = "^[A-Za-z][A-Za-z0-9_-]*"
		while (match(rest, id) && substr(rest, 1, RLENGTH) ~ /[0-9]/) {
			ids++
			rest = substr(rest, RLENGTH + 1)
			if (rest !~ /^ ?, ?[A-Za-z]/) break
			sub(/^ ?, ?/, "", rest)
		}
		after = t
		if (!sub(/^[^:]*:/, "", after) || (!ids && t !~ /^[^ :]+ ?:/)) after = ""
		n = split(stock, phrase, "|")
		for (i = 1; i <= n; i++)
			if (words(after) == phrase[i] || (ids && words(rest) == phrase[i]) ||
				words(t) ~ ("^[a-z]+[0-9]+( slice [0-9]+)? " phrase[i] "$"))
				refuse("\"" phrase[i] "\" is a stock phrase and does not say what changed")
		if (!ids) exit 0
		# "?" stands for a long dash here (see ascii).
		joined = (rest == "" || rest ~ /:/ || rest ~ /^ ?[?-]/)
		sub(/^[ :-]*([?] )?[ :-]*/, "", rest)
		if (joined && length(rest) < min)
			refuse("it has " length(rest) " characters after the card id, and " min " is the least")
	}' >&2
}

# unverdicted FILE: the "line N: text" lines of the criteria with no verdict,
# and the line $nosec for task boxes with no acceptance section.
unverdicted()
{
	awk -v nosec="$nosec" '
	function heading(s) {
		if (s !~ /^(##|###|####)[ \t]/) return 0
		s = tolower(s)
		sub(/^#+[ \t]+/, "", s)
		return s ~ /^acceptance( criteria)?[ \t]*:?[ \t]*$/
	}
	function lead(s) { match(s, /^[ \t]*/); return RLENGTH }
	function flush() {
		if (open && !ok(text))
			printf "line %d: %s\n", start, substr(first, 1, 160)
		open = 0
	}
	function ok(t,   l) {
		if (ticked) return 1
		l = tolower(t)
		if (l ~ /moved to #[0-9]+/) return 1
		if (l ~ /dropped:[ \t]*[^ \t]/) return 1
		return 0
	}
	{
		sub(/\r$/, "")
		line = $0
	}
	# The whole body, fences followed everywhere: is there a heading, a box?
	# (```code``` on one line opens no fence; the whole run of a longer one,
	# ````, is the mark that closes it, on a line with nothing after it.)
	{
		if (code != "") {
			if (line ~ ("^[ \t]*" code substr(code, 1, 1) "*[ \t]*$")) code = ""
		} else if (line ~ /^[ \t]*(```+[^`]*$|~~~)/) {
			code = substr(line, lead(line) + 1)
			match(code, /^(`+|~+)/)
			code = substr(code, 1, RLENGTH)
		}
		else if (heading(line)) named = 1
		else if (line ~ /^[ \t]*[-*+][ \t]+\[[ xX]\]([ \t]|$)/) box = 1
	}
	fence != "" {
		if (line ~ ("^[ \t]*" fence)) fence = ""
		next
	}
	/^[ \t]*(```|~~~)/ {
		if (insec) { fence = substr(line, lead(line) + 1, 3) }
		next
	}
	/^(#|##|###|####)[ \t]/ {
		flush()
		insec = heading(line)
		next
	}
	/^---[ \t]*$/ { flush(); insec = 0; next }
	!insec { next }
	{
		ind = lead(line)
		rest = substr(line, ind + 1)
		item = (rest ~ /^([-*+]|[0-9]+[.)])[ \t]/)
		task = (rest ~ /^[-*+][ \t]+\[[ xX]\]([ \t]|$)/)
		if (item && (ind < 2 || task)) {
			flush()
			open = 1; start = NR; first = rest; text = rest
			ticked = (rest ~ /^[-*+][ \t]+\[[xX]\]/)
			next
		}
		if (line ~ /^[ \t]*$/) next
		if (open && (ind >= 2 || item)) { text = text " " rest; next }
		flush()
	}
	END {
		flush()
		if (box && !named) print nosec
	}
	' "$1"
}

# refs FILE REPO: the issue numbers that the pull-request body in FILE closes.
refs()
{
	awk -v repo="$(printf '%s' "$2" | tr '[:upper:]' '[:lower:]')" '
	{
		sub(/\r$/, "")
		s = tolower($0)
		while (match(s, /(^|[^a-z0-9_])(close[sd]?|fix(e[sd])?|resolve[sd]?):?[ \t]+[a-z0-9_.\/-]*#[0-9]+/)) {
			m = substr(s, RSTART, RLENGTH)
			s = substr(s, RSTART + RLENGTH)
			if (s ~ /^[a-z0-9_]/) continue
			sub(/^[^a-z]*/, "", m)
			sub(/^[a-z]+:?[ \t]+/, "", m)
			n = m; sub(/^.*#/, "", n)
			r = m; sub(/#[0-9]+$/, "", r)
			if (r == "" || (repo != "" && r == repo)) print n + 0
		}
	}' "$1" | sort -n -u
}

numeric()
{
	case $1 in
	'' | *[!0-9]*) echo "$me: not an issue number: $1" >&2; exit 2 ;;
	esac
}

need_repo()
{
	case ${GH_REPO:-} in
	?*/?*) ;;
	*) echo "$me: GH_REPO is not owner/name" >&2; exit 2 ;;
	esac
}

# fail WHAT: a gh call failed; say which and exit 1.
fail()
{
	echo "$me: $1 failed" >&2
	exit 1
}

# card N DIR: read issue N's body and labels into DIR/body and DIR/labels.
# Fails (1) when N is a pull request or not a card: its labels were read and
# hold no state:* label. A read that fails exits 1 (fail). It is called from
# || and if !, where set -e is off, so each status is checked here.
card()
{
	ispr=$(gh api "repos/$GH_REPO/issues/$1" --jq 'has("pull_request")' </dev/null) ||
		fail "the issue read of #$1"
	case $ispr in
	false) ;;
	true) return 1 ;;
	*) fail "the issue read of #$1 (neither true nor false)" ;;
	esac
	gh api "repos/$GH_REPO/issues/$1" --jq '.body // ""' > "$2/body" </dev/null ||
		fail "the body read of #$1"
	gh api --paginate "repos/$GH_REPO/issues/$1/labels" --jq '.[].name' > "$2/labels" </dev/null ||
		fail "the labels read of #$1"
	grep -q '^state:' "$2/labels"
}

# quote FILE: FILE's lines in a fenced block, with no backtick or tilde, so
# no text read from a card ends the fence or mentions anyone.
quote()
{
	echo '```'
	tr -d '`~' < "$1"
	echo '```'
}

[ $# -ge 1 ] || usage
mode=$1
shift
case $mode in
title)
	[ $# -eq 1 ] && [ -f "$1" ] || usage
	title "$1" || exit 1
	exit 0
	;;
check)
	[ $# -eq 1 ] && [ -f "$1" ] || usage
	out=$(unverdicted "$1")
	[ -z "$out" ] && exit 0
	printf '%s\n' "$out"
	exit 1
	;;
refs)
	[ $# -ge 1 ] && [ $# -le 2 ] && [ -f "$1" ] || usage
	refs "$1" "${2:-}"
	exit 0
	;;
closed)
	[ $# -eq 2 ] || usage
	numeric "$1"
	need_repo
	n=$1 reason=$2
	[ "$reason" = completed ] || { echo "issue $n closed as ${reason:-no reason}: not checked"; exit 0; }
	tmp=$(mktemp -d "${TMPDIR:-/tmp}/cardacc.XXXXXX")
	_ok=0
	trap '_rc=$?; rm -rf "$tmp"; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
	# The run can start after the issue was reopened: check only a closed one.
	st=$(gh api "repos/$GH_REPO/issues/$n" --jq .state </dev/null) ||
		fail "the state read of #$n"
	[ "$st" = closed ] || { echo "issue $n is $st: not checked"; _ok=1; exit 0; }
	card "$n" "$tmp" || { echo "issue $n is not a card: not checked"; _ok=1; exit 0; }
	if grep -Fxq state:promoted "$tmp/labels"; then
		echo "card $n was promoted: its criteria moved with it"
		_ok=1
		exit 0
	fi
	rc=0
	unverdicted "$tmp/body" > "$tmp/missing" || rc=$?
	[ "$rc" -eq 0 ] || { echo "$me: cannot read the body of $n" >&2; exit 1; }
	[ -s "$tmp/missing" ] || { echo "card $n: every acceptance criterion has a verdict"; _ok=1; exit 0; }
	{
		echo "Reopened: this card was closed as completed, but these acceptance criteria have no verdict."
		echo
		quote "$tmp/missing"
		echo
		echo "Give each one a verdict in the card body, then close it again:"
		echo "- met: tick its box (\`- [x]\`);"
		echo "- moved: add \"moved to #N\", the card that now holds it;"
		echo "- dropped: add \"dropped: <reason>\", with the owner's agreement."
		echo
		echo "(.github/workflows/card-acceptance.yml, docs/decisions/0015-acceptance-verdicts.md)"
	} > "$tmp/comment"
	# Boxes under another heading: no tick helps, the heading has to change.
	if grep -Fxq "$nosec" "$tmp/missing"; then
		{
			echo "Reopened: this card was closed as completed, but its task boxes stand under no acceptance heading."
			quote "$tmp/missing"
			echo "Name the heading of its criteria \"## Acceptance criteria\", give each one a verdict (docs/decisions/0015-acceptance-verdicts.md), then close it again."
		} > "$tmp/comment"
	fi
	gh issue comment "$n" --body-file "$tmp/comment" </dev/null ||
		fail "the comment on #$n"
	gh issue reopen "$n" </dev/null ||
		fail "the reopen of #$n"
	gh issue edit "$n" --add-label state:review </dev/null ||
		fail "the state:review label on #$n"
	# Read again: state:done may have come, or gone, since the first read. It
	# is removed only when it is there, so no removal may fail silently.
	gh api --paginate "repos/$GH_REPO/issues/$n/labels" --jq '.[].name' > "$tmp/labels" </dev/null ||
		fail "the labels re-read of #$n"
	if grep -Fxq state:done "$tmp/labels"; then
		gh issue edit "$n" --remove-label state:done </dev/null ||
			fail "the removal of state:done from #$n"
	fi
	echo "card $n reopened: $(wc -l < "$tmp/missing" | tr -d ' ') criteria with no verdict" >&2
	cat "$tmp/missing" >&2
	exit 1
	;;
pr)
	[ $# -eq 1 ] || usage
	numeric "$1"
	need_repo
	tmp=$(mktemp -d "${TMPDIR:-/tmp}/cardacc.XXXXXX")
	_ok=0
	trap '_rc=$?; rm -rf "$tmp"; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
	if ! gh api "repos/$GH_REPO/pulls/$1" --jq '.title // ""' > "$tmp/title" </dev/null ||
		! grep -q '[^[:space:]]' "$tmp/title"; then
		echo "$me: cannot read the title of pull request $1: not checked, so refused" >&2
		exit 1
	fi
	badtitle=0
	title "$tmp/title" || badtitle=1
	gh api "repos/$GH_REPO/pulls/$1" --jq '.body // ""' > "$tmp/pr" </dev/null ||
		fail "the body read of pull request $1"
	refs "$tmp/pr" "$GH_REPO" > "$tmp/refs"
	[ -s "$tmp/refs" ] || { echo "pull request $1 closes no issue"; _ok=1; exit "$badtitle"; }
	bad=0
	while read -r c; do
		mkdir "$tmp/$c"
		if ! card "$c" "$tmp/$c"; then
			echo "#$c is not a card: not checked"
			continue
		fi
		rc=0
		unverdicted "$tmp/$c/body" > "$tmp/$c/missing" || rc=$?
		[ "$rc" -eq 0 ] || { echo "$me: cannot read the body of #$c" >&2; exit 1; }
		if [ -s "$tmp/$c/missing" ]; then
			echo "#$c: acceptance criteria with no verdict:" >&2
			cat "$tmp/$c/missing" >&2
			bad=1
		else
			echo "#$c: every acceptance criterion has a verdict"
		fi
	done < "$tmp/refs"
	if [ "$bad" -ne 0 ]; then
		echo "$me: give each criterion a verdict in its card (tick it, \"moved to #N\" or \"dropped: <reason>\"), then re-run this check (edit or push to the pull request)" >&2
		exit 1
	fi
	_ok=1
	exit "$badtitle"
	;;
*)
	usage
	;;
esac
_ok=1
