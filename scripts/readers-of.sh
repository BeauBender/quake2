#!/bin/bash
# readers-of.sh: lists every check, self-test and workflow that reads what a change touches (FIX378).
#
#   scripts/readers-of.sh [RANGE] [--path P]... [--name N]... [--env E]...
#
# RANGE is a git diff range (default origin/main...HEAD, used only when no
# --path, --name or --env is given and no RANGE is). --path P names a changed
# file (repo-relative), --name N a function or cvar name, --env E an
# environment-variable name; they add to what the range yields. It reads the
# tree and, for a range, `git diff`; no network, no build, no lock.
#
# What a diff yields (simple on purpose, grep and sed over the +/- lines):
#   file   every changed path (renames count both names), not those of .md files
#          for the other kinds
#   env    an UPPER_CASE token with an underscore that a +/- line reads or sets:
#          $NAME, ${NAME, export NAME, NAME=, "NAME: " (YAML), getenv("NAME"),
#          environ["NAME"]
#   func   a shell name() or "function name", a python "def name(", a C
#          definition "name(", each in column 0 only (an indented one is a local
#          helper), names of 4+ letters, minus a short stoplist of names every
#          check has (check, fail, bad, usage, main, die, TEST, scan, ...)
#   cvar   the string of Cvar_Get/Set/ForceSet/Variable*("name"
#
# The readers searched: tests/check-*.sh, tests/*selftest*, scripts/*selftest*
# and the workflow files under .github (a workflow step is reported as its
# workflow file). A reader matches when it names:
#   file   the changed file's name (not inside a longer name: check-pins.sh does
#          not match pins.sh) or, for a path two or more directories deep, its
#          directory followed by "/"
#   env, func, cvar   the name as a whole word
# The copier kind lists a script, test or workflow (scripts/, tests/, .github/,
# Makefile; .sh .py .mk .yml .yaml) with a cp, install, ln, mv, rsync, ditto,
# git archive or sed-redirect command that names a changed file on its line or
# within the next two lines (a continued command): it copies or relocates that
# file, so it reads it too. A reader never lists itself for its own path.
#
# A name (func, env, cvar) that more than 15 readers match prints one line,
# "<name><TAB><kind><TAB>N readers, too common to list", in place of the rows.
#
# Output: one line per reader, "<reader><TAB><kind><TAB><matched name>", sorted
# and unique, repo-relative paths only. Exit 0 whatever the count; 2 on a usage
# error. macOS bash 3.2: no associative arrays, no GNU flags.
set -u
export LC_ALL=C

usage() { echo "usage: scripts/readers-of.sh [RANGE] [--path P]... [--name N]... [--env E]..." >&2; exit 2; }

root=$(cd "$(dirname "$0")/.." && pwd) || exit 2
cd "$root" || exit 2
tmp=$(mktemp -d "${TMPDIR:-/tmp}/readers-of.XXXXXX") || exit 2
_ok=0
trap '_rc=$?; rm -rf "${tmp:?}"; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
: > "$tmp/paths"; : > "$tmp/names"   # names: kind<TAB>name

# Function names that nearly every check defines or contains as a word, so a match says
# nothing: test-harness helpers (check, fail, bad, ok, pass, die, usage, main, TEST, scan,
# mutant, refused, run, setup, cleanup) and generic verbs. A name given with --name is
# never dropped.
stoplist='check|fail|bad|pass|usage|main|die|TEST|scan|mutant|refused|setup|cleanup|test|tests|help|skip|warn|info|error|fatal|log|run|runs|case|cases'
# a name that more than this many readers match is one summary line, not a list
toocommon=15

range=''
explicit=0
while [ $# -gt 0 ]; do
	case $1 in
	--path|--name|--env)
		[ $# -ge 2 ] || usage
		v=$2
		case $v in /*|'~'*|'') echo "readers-of: '$v': give a repo-relative path or a bare name" >&2; exit 2;; esac
		case $1 in
		--path) printf '%s\n' "$v" >> "$tmp/paths";;
		--name) printf 'func\t%s\n' "$v" >> "$tmp/names";;
		--env) printf 'env\t%s\n' "$v" >> "$tmp/names";;
		esac
		explicit=1; shift 2;;
	-*) usage;;
	*) [ -z "$range" ] || usage; range=$1; shift;;
	esac
done
[ -n "$range" ] || [ "$explicit" = 1 ] || range=origin/main...HEAD

if [ -n "$range" ]; then
	git diff --no-renames --name-only "$range" -- > "$tmp/diffpaths" 2>/dev/null ||
		{ echo "readers-of: cannot diff $range" >&2; exit 2; }
	cat "$tmp/diffpaths" >> "$tmp/paths"
	# changed lines of code files: "<path><TAB><text>"
	# a diff header counts only between a "diff --git" line and the first "@@" of that file, so a
	# changed line whose text starts with "-- " or "++ " is a line, not a header
	git diff --no-renames -U0 --no-color "$range" -- 2>/dev/null | awk '
		/^diff --git / { hdr = 1; f = ""; next }
		hdr && /^@@/ { hdr = 0; next }
		hdr && /^\+\+\+ b\// { f = substr($0, 7); next }
		hdr && /^--- a\// { if (f == "") f = substr($0, 7); next }
		hdr { next }
		/^[+-]/ { if (f != "") print f "\t" substr($0, 2) }' > "$tmp/lines"
	grep -vE '^[^	]*\.(md|txt)	' "$tmp/lines" > "$tmp/code" || :
	envctx='(\$\{?|export[[:space:]]+|getenv\("|environ\["|environ\.get\(")[A-Z][A-Z0-9]*_[A-Z0-9_]*[A-Z0-9]|[A-Z][A-Z0-9]*_[A-Z0-9_]*[A-Z0-9](=|:[[:space:]])'
	cut -f2- "$tmp/code" | grep -oE "$envctx" | grep -oE '[A-Z][A-Z0-9]*_[A-Z0-9_]*[A-Z0-9]' |
		sed 's/^/env	/' >> "$tmp/names" || :
	# function definitions in column 0 only (shell, python, C): an indented name() is a local helper
	{
		cut -f2- "$tmp/code" | grep -E '^(function[[:space:]]+)?[A-Za-z_][A-Za-z0-9_]*[[:space:]]*\(\)' |
			sed -E 's/^(function[[:space:]]+)?([A-Za-z_][A-Za-z0-9_]*).*/\2/'
		cut -f2- "$tmp/code" | grep -E '^def[[:space:]]+[A-Za-z_]' |
			sed -E 's/^def[[:space:]]+([A-Za-z_][A-Za-z0-9_]*).*/\1/'
		grep -E '^[^	]*\.(c|h|m)	[A-Za-z_][A-Za-z0-9_]*\(' "$tmp/code" | cut -f2- |
			sed -E 's/^([A-Za-z_][A-Za-z0-9_]*)\(.*/\1/'
	} | grep -E '^.{4,}$' | grep -vxE "$stoplist" | sed 's/^/func	/' >> "$tmp/names" || :
	cut -f2- "$tmp/code" | grep -oE 'Cvar_(Get|Set|ForceSet|Variable[A-Za-z]*)[[:space:]]*\([[:space:]]*"[^"]+"' |
		sed -E 's/^[^"]*"//; s/"$//' | grep -E '^.{4,}$' | sed 's/^/cvar	/' >> "$tmp/names" || :
fi

sort -u "$tmp/paths" | grep -v '^$' > "$tmp/paths.u" || :
sort -u "$tmp/names" | grep -v '^$' > "$tmp/names.u" || :

esc() { printf '%s' "$1" | sed -e 's/[][\.*^$/+?(){}|]/\\&/g'; }

# the readers
{
	ls tests/check-*.sh tests/*selftest* scripts/*selftest* 2>/dev/null
	find .github -type f \( -name '*.yml' -o -name '*.yaml' \) 2>/dev/null
} | sort -u > "$tmp/readers"
# the copier candidates
{
	find scripts tests .github -type f \( -name '*.sh' -o -name '*.py' -o -name '*.mk' -o -name '*.yml' -o -name '*.yaml' \) 2>/dev/null
	[ ! -f Makefile ] || echo Makefile
} | sort -u > "$tmp/copiers"

: > "$tmp/out"
# match <kind> <label> <ere> <self> [limit]: every reader with a line matching the ERE; with a
# limit, more readers than that are one "<label><TAB><kind><TAB>N readers, too common to list" line
match() {
	local r n
	[ -s "$tmp/readers" ] || return 0
	: > "$tmp/m.cand"
	while IFS= read -r r; do
		[ "$r" != "$4" ] || continue
		printf '%s\t%s\t%s\n' "$r" "$1" "$2" >> "$tmp/m.cand"
	done < <(xargs grep -lE -e "$3" < "$tmp/readers" 2>/dev/null)
	n=$(wc -l < "$tmp/m.cand" | tr -d ' ')
	if [ -n "${5:-}" ] && [ "$n" -gt "$5" ]; then
		printf '%s\t%s\t%s readers, too common to list\n' "$2" "$1" "$n" >> "$tmp/out.cand"
	else
		cat "$tmp/m.cand" >> "$tmp/out.cand"
	fi
}
: > "$tmp/out.cand"

while IFS= read -r p; do
	b=${p##*/}
	match file "$p" "(^|[^A-Za-z0-9_.-])$(esc "$b")([^A-Za-z0-9_-]|\$)" "$p"
	d=${p%/*}
	case $d in */*) match file "$d/" "(^|[^A-Za-z0-9_.-])$(esc "$d")/" "$p";; esac
	# copiers
	pat="(^|[^A-Za-z0-9_.-])$(esc "$b")([^A-Za-z0-9_-]|\$)"
	while IFS= read -r c; do
		[ "$c" != "$p" ] || continue
		CRX=$pat awk '
			BEGIN { verb = "(^|[^A-Za-z0-9_.-])(cp|install|ln|mv|rsync|ditto)[[:space:]]|git[[:space:]]+archive|sed[[:space:]].*>[[:space:]]*[^&[:space:]]"; rx = ENVIRON["CRX"]; last = -9 }
			$0 ~ verb { last = NR }
			last >= NR - 2 && $0 ~ rx { found = 1; exit }
			END { exit found ? 0 : 1 }' "$c" && printf '%s\tcopier\t%s\n' "$c" "$p" >> "$tmp/out.cand"
	done < "$tmp/copiers"
done < "$tmp/paths.u"

while IFS="	" read -r k n; do
	[ -n "$n" ] || continue
	match "$k" "$n" "(^|[^A-Za-z0-9_])$(esc "$n")([^A-Za-z0-9_]|\$)" "" "$toocommon"
done < "$tmp/names.u"

sort -u "$tmp/out.cand"
_ok=1
exit 0
