#!/bin/bash
# Decides whether a change touches texts only, and then prints the checks that
# read a text: the short check of a change of text (PERF16,
# docs/runbook/PERF16.md; the owner's decision on #1067).
#
# Usage: bash text-select.sh <base> <changed>
#   <base>     the commit the change is against
#   <changed>  a file of the changed paths, each one ended by a NUL
#        bash text-select.sh --globs | --checks   (for tests/check-text-only.sh)
# Run it in the top directory, and run the copy of <base>
# ("git show <base>:scripts/text-select.sh"), never that of the change: a
# change to this file, or to a check, then never calls itself a text.
# scripts/test.sh does so with the merge base.
#
# Exit 0, and the names of the checks to run, one a line, only when every
# changed path is a text: its name matches $globs, it is a plain file of mode
# 100644 at <base> (or not there yet), in HEAD, in the index and in the work
# tree. Exit 1, with one line on standard error that says why, on everything
# else: a deletion, so a rename too, a link, an executable, a file that steers
# an agent or a tool (CLAUDE.md, AGENTS.md, a name that starts with a dot, at
# any depth), no path at all, a git that fails. The caller then runs all it has.
# A path is never printed: its name is the change's own.
#
# $globs is a list of what may count as a text. Each glob is one of
# merge.allowedDrift in .claude/maxine-agents.json, whose readers
# tests/check-allowed-drift.sh looks for in every script, test and the
# Makefile. A shell case pattern: "*" matches "/" too.
# doc/020 is in that list and is no text here (TASK345): the unit suite compares
# its key tables with the source (tests/unit/test_keypreset.c), so a change of
# it runs the suite.
# $checks is every check whose result a text can change: by what it holds, or
# by its name and mode alone. tests/check-allowed-drift.sh fails on a reader
# that is missing here. The caller sets CHECK_IDENTITY_ENV_PRE_PUSH=0 for
# check-identity-env.sh, which then leaves out its run of
# check-pre-push-hook.sh: minutes, and no text can change it.
set -uf
_ok=0
trap '_rc=$?; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
LC_ALL=C
export LC_ALL
globs='README.md
docs/README.md
docs/analysis/*.md
docs/audits/*.md
docs/decisions/*.md
docs/plans/[!mM]*.md
docs/plans/metal-[!sS]*.md
docs/reviews/*.md
docs/runbook/*.md
doc/0[!45]*.md
doc/[1-9]*.md'
checks='check-allowed-drift.sh
check-compat-names-selftest.sh
check-compat-names.sh
check-doc-links.sh
check-doc-names.sh
check-identity-env.sh
check-license-entries.sh
check-no-local-identity.sh
check-no-tracked-memory.sh
check-removed-deps.sh
check-runbook-dedupe.sh
check-runbook-headings.sh
check-runbook-index.sh
check-stop-invariants.sh
check-unittest-doc.sh'

full() {
	printf 'text-select: no text-only change: %s\n' "$1" >&2
	exit 1
}

case $#:${1-} in
	1:--globs) printf '%s\n' "$globs" && _ok=1; exit ;;
	1:--checks) printf '%s\n' "$checks" && _ok=1; exit ;;
	2:*) ;;
	*) full "usage: text-select.sh <base> <changed>" ;;
esac
base=$(git rev-parse -q --verify "$1^{commit}") || full "the base cannot be read"
[ -f "$2" ] && [ -r "$2" ] || full "the changed paths cannot be read"

# named <path>: one of the globs matches it, and the unit suite does not read it
named() {
	local g
	case $1 in doc/020*) return 1 ;; esac
	for g in $globs; do
		# shellcheck disable=SC2254 # a pattern
		case $1 in $g) return 0 ;; esac
	done
	return 1
}

n=0
p=
while IFS= read -r -d '' p; do
	n=$((n + 1))
	case $p in *[!A-Za-z0-9._/-]*) full "path $n has a character that no text's name has" ;; esac
	named "$p" || full "path $n is not in the list of texts"
	case /$p in */.* | */[Cc][Ll][Aa][Uu][Dd][Ee].* | */[Aa][Gg][Ee][Nn][Tt][Ss].*) full "path $n steers an agent or a tool" ;; esac
	old=$(git --literal-pathspecs ls-tree --full-tree "$base" -- "$p") &&
		new=$(git --literal-pathspecs ls-tree --full-tree HEAD -- "$p") &&
		idx=$(git --literal-pathspecs ls-files -s -- "$p") || full "git failed on path $n"
	[ -z "$old" ] || [ -n "$new" ] || full "path $n is deleted"
	[ -z "$new" ] || [ -n "$idx" ] || full "path $n is deleted in the index"
	for m in "${old:-100644 }" "${new:-100644 }" "${idx:-100644 }"; do
		case $m in
			*$'\n'*) full "path $n is unmerged" ;;
			"100644 "*) ;;
			*) full "path $n is a link, an executable or a submodule" ;;
		esac
	done
	[ -f "$p" ] && [ ! -L "$p" ] && [ ! -x "$p" ] || full "path $n is no plain file in the work tree"
	p=
done < "$2"
[ -z "$p" ] || full "the list of changed paths is not ended by a NUL"
[ "$n" -gt 0 ] || full "the change holds no path"
printf '%s\n' "$checks" && _ok=1
