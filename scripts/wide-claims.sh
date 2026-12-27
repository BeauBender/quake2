#!/bin/sh
# Lists the sentences with a universal word ("only", "every", "never") or a
# count ("two cases") that a change adds to docs/runbook/ and doc/, so that
# the author gives each its evidence or writes it narrower before the review
# (TASK378, docs/runbook/TASK378.md). It is a list and no gate.
#
# Usage: scripts/wide-claims.sh [<base>] [--text <file>]...
#   <base>  the commit the change is against (default: the merge base of HEAD
#           and origin/main). The working tree is read, untracked files too.
#   --text  a file with the text of a ticket or a pull request, read whole
#
# A sentence counts as added when none of the changed files has it in the base.
# Code blocks, block quotes, the words in `code` and a cell or sentence of one or
# two words are left out. The sentences
# whose paragraph, list item or table row names a test, a check, a source file
# with a line, or a log come in a group of their own.
#
# Exit status: 0 whatever it lists, 2 it cannot read its input.
set -euf

die() {
	echo "wide-claims: $1" >&2
	exit 2
}
tmp=$(mktemp -d "${TMPDIR:-/tmp}/wide-claims.XXXXXX") || die "no scratch directory"
_ok=0
trap '_rc=$?; rm -rf "${tmp:?}"; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
base=
while [ $# -gt 0 ]; do
	case $1 in
	--text)
		[ $# -ge 2 ] || die "--text needs a file"
		{ printf '\001%s\n' "$2" && cat -- "$2" && echo; } >> "$tmp/new" || die "cannot read $2"
		shift
		;;
	-*) die "usage: scripts/wide-claims.sh [<base>] [--text <file>]..." ;;
	*) [ -z "$base" ] && [ -n "$1" ] || die "one base only"; base=$1 ;;
	esac
	shift
done
CDPATH='' cd "$(dirname "$0")/.."
base=${base:-$(git merge-base HEAD refs/remotes/origin/main)} || die "no merge base with origin/main; name a base commit"
base=$(git rev-parse -q --verify "$base^{commit}") || die "the base is not a commit"
set -- 'docs/runbook/*.md' 'doc/*.md'
git diff --name-only --no-renames --no-relative --no-ext-diff --diff-filter=a -z "$base" -- "$@" > "$tmp/old.z" &&
	git diff --name-only --no-renames --no-relative --no-ext-diff --diff-filter=d -z "$base" -- "$@" > "$tmp/new.z" &&
	git ls-files -z --others --exclude-standard -- "$@" >> "$tmp/new.z" || die "git cannot list the changed texts"
tr '\0' '\n' < "$tmp/old.z" > "$tmp/old.l"
tr '\0' '\n' < "$tmp/new.z" > "$tmp/new.l"
printf '\001\n' > "$tmp/old"
while IFS= read -r f; do
	{ git cat-file blob "$base:$f" && printf '\n\001\n'; } >> "$tmp/old" || die "cannot read $f in the base"
done < "$tmp/old.l"
while IFS= read -r f; do
	{ printf '\001%s\n' "$f" && cat "./$f" && echo; } >> "$tmp/new" || die "cannot read $f"
done < "$tmp/new.l"
[ -f "$tmp/new" ] || : > "$tmp/new"

LC_ALL=C awk '
BEGIN {
	words = " (only|every|everything|everywhere|each|all|any|anything|always|never|no|none|nothing|nobody|both|whole|cannot|without|nor|neither|at most|at least|exactly|the rest|as before|as they are|unchanged) "
	counts = " (one|two|three|four|five|six|seven|eight|nine|ten|eleven|twelve|[0-9]+) ([a-z]+ )?(cases|places|paths|ways|kinds|things|exceptions|reasons|callers|files|checks|tests|lines|rows|settings|cvars|commands|pages|values|sentences|leftovers) "
	evidence = "(^|[^a-z_])test_[a-z0-9_]+|check-[a-z0-9-]+|tests/[a-z]|[A-Za-z0-9_]\\.(c|h|m|metal|sh|py|awk|mk|yml)`?:[0-9]|[A-Za-z0-9_-]\\.log([^a-z]|$)"
}
# the words of one line, added to the sentence and to the paragraph
function add(text,   n, i, w) {
	n = split(text, w, /[ \t\r]+/)
	for (i = 1; i <= n; i++) {
		if (w[i] == "") continue
		if (w[i] == "|" || (s ~ /[.!?][])"*_`]*$/ && w[i] !~ /^[a-z]/)) endsentence()
		if (w[i] == "|") continue
		if (s == "") at = FNR - top
		s = s (s == "" ? "" : " ") w[i]
	}
}
function endsentence() {
	if (s != "") { sent[++ns] = s; line[ns] = at }
	s = ""
}
function endparagraph(   i, t, para) {
	endsentence()
	for (i = 1; i <= ns; i++) para = para " " sent[i]
	for (i = 1; i <= ns; i++) {
		if (NR == FNR) { known[sent[i]] = 1; continue }
		t = sent[i]
		gsub(/`[^`]*`/, " code ", t)
		t = " " tolower(t) " "
		gsub(/[^a-z0-9]+/, " ", t)
		if ((sent[i] in known) || t !~ / [^ ]+ [^ ]+ [^ ]+ / || (t !~ words && t !~ counts)) continue
		if (para ~ evidence) { withev = withev file ":" line[i] ": " sent[i] "\n"; nw++ }
		else { bare = bare file ":" line[i] ": " sent[i] "\n"; nb++ }
	}
	ns = 0
}
/^\001/ { endparagraph(); file = substr($0, 2); top = FNR; fence = code = list = 0; blank = 1; next }
/^[ \t]*(```|~~~)/ { endparagraph(); fence = !fence; next }
fence { next }
/^[ \t\r]*$/ { endparagraph(); blank = 1; next }
/^(    |\t)/ && !list && (blank || code) { code = 1; blank = 0; next }
{ code = 0 }
/^ *>/ { endparagraph(); next }
/^[ \t]*([-*+]|[0-9]+[.)])[ \t]/ { endparagraph(); list = 1; sub(/^[ \t]*[^ \t]+/, "") }
/^[^ \t]/ && blank { list = 0 }
/^[ \t]*(\||#)/ { endparagraph(); add($0); endparagraph(); blank = 0; next }
{ add($0); blank = 0 }
END {
	endparagraph()
	printf "== %d that name no evidence\n%s== %d in a paragraph that names evidence\n%s", nb, bare, nw, withev
}' "$tmp/old" "$tmp/new" || die "awk cannot read the texts"
_ok=1
