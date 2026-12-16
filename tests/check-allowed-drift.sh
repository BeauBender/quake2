#!/bin/bash
# Invariant (FIX377): merge.allowedDrift in .claude/dev-loop.json lists only
# paths no gate check reads, and it lists the top-level README.md.
#
# The merge guard lets a head stay behind main without a re-gate when every
# path main changed lies in this list (docs/runbook/FIX377.md). It matches a
# path with a shell "case" pattern, so "*" crosses "/".
#   (a) the list is read with /usr/bin/python3 -I;
#   (b) a tracked file a glob matches must not be named by a tests/check-*.sh
#       other than check-doc-links.sh (a fixed-string search, then a
#       boundary test so "docs/README.md" is not a use of "README.md");
#   (c) README.md is listed; CLAUDE.md, LICENSE, doc/040_cvarlist.md and
#       doc/050_commands.md are not;
#   (d) the guard's decision, emulated with its case matching on a scratch
#       repository: a head behind main only on README.md is accepted, one
#       behind main on src/ is refused;
#   (e) mutants, each refused.
# ALLOWED_DRIFT_CONFIG names another config file (used by the mutants).
#
# Usage: tests/check-allowed-drift.sh

cd "$(git rev-parse --show-toplevel)" || exit 1
CFG=${ALLOWED_DRIFT_CONFIG:-.claude/dev-loop.json}
T=$(mktemp -d "${TMPDIR:-/tmp}/allowed-drift.XXXXXX") || exit 1
trap 'rm -rf "${T:?}"' EXIT
fails=0
fail() { echo "check-allowed-drift: $*" >&2; fails=$((fails + 1)); }

# The pairs a glob may match although a check names the path, each with the
# reason it is no read that a change on main could turn red. A comment line is
# never a use. The rest:
# - check-ci-map, check-codeql-changes, check-identity-env, check-pre-push-hook:
#   a path handed to a selector or planted in a scratch repository.
# - check-license-entries: docs/README.md is in the text of a mutant.
# - check-ref-metal, check-wallclock-selftests, check-image-decoder-selftest,
#   check-metal-struct-copies, check-require-guards: a docs/ path in a message.
# - check-runbook-index, check-runbook-dedupe: docs/runbook/INDEX.md and
#   README.md, and the plan docs/plans/metal-port-harness.md as a link target.
#   Real reads, accepted by FIX233 (docs/runbook/FIX233.md, "Risks").
exempt() {
	case "$2 $1" in
	"tests/check-ci-map.sh "* | "tests/check-codeql-changes.sh README.md" | \
		"tests/check-identity-env.sh README.md" | "tests/check-pre-push-hook.sh README.md" | \
		"tests/check-license-entries.sh docs/README.md") return 0 ;;
	"tests/check-ref-metal.sh docs/"* | "tests/check-wallclock-selftests.sh docs/"* | \
		"tests/check-image-decoder-selftest.sh docs/"* | "tests/check-metal-struct-copies.sh docs/"* | \
		"tests/check-require-guards.sh docs/"*) return 0 ;;
	"tests/check-runbook-index.sh docs/runbook/"* | "tests/check-runbook-dedupe.sh docs/runbook/"* | \
		"tests/check-runbook-index.sh docs/plans/metal-port-harness.md") return 0 ;;
	esac
	return 1
}

# (a) one glob a line
/usr/bin/python3 -I -c '
import json, sys
for g in json.load(open(sys.argv[1]))["merge"]["allowedDrift"]:
    print(g)' "$CFG" > "${T:?}/globs" || { fail "cannot read merge.allowedDrift from $CFG"; exit 1; }
[ -s "${T:?}/globs" ] || { fail "merge.allowedDrift is empty"; exit 1; }

# the guard's match: a shell case pattern over the path
matches() { # path glob
	# shellcheck disable=SC2254
	case "$1" in $2) return 0 ;; esac
	return 1
}
# the first path that matches no glob, as the guard's loop finds it
first_outside() { # file with changed paths
	local p g hit
	while IFS= read -r p; do
		[ -n "$p" ] || continue
		hit=0
		while IFS= read -r g; do
			matches "$p" "$g" && { hit=1; break; }
		done < "${T:?}/globs"
		[ "$hit" = 1 ] || { printf '%s\n' "$p"; return 0; }
	done < "$1"
	return 0
}
# does the line name the path as a path (no path character before it)
names() { # line path
	local rest=$1 pre
	while :; do
		case "$rest" in *"$2"*) ;; *) return 1 ;; esac
		pre=${rest%%"$2"*}
		case "${pre: -1}" in [A-Za-z0-9_./-]) ;; *) return 0 ;; esac
		rest=${rest#*"$2"}
	done
}

git ls-files > "${T:?}/tracked"

# (b) the tracked files the list matches (the guard's case matching), then a
# fixed-string search of each check for each of them (str.find, no pattern),
# line by line, a comment line left out, and a hit counts when no path
# character stands before it
: > "${T:?}/matched"
while IFS= read -r p; do
	while IFS= read -r g; do
		matches "$p" "$g" && { printf '%s\n' "$p" >> "${T:?}/matched"; break; }
	done < "${T:?}/globs"
done < "${T:?}/tracked"
ls tests/check-*.sh | grep -vxF -e tests/check-doc-links.sh -e tests/check-allowed-drift.sh > "${T:?}/checks"
/usr/bin/python3 -I -c '
import sys
paths = open(sys.argv[1]).read().split("\n")[:-1]
for c in open(sys.argv[2]).read().split("\n")[:-1]:
    lines = [l for l in open(c, errors="replace").read().split("\n") if not l.lstrip().startswith("#")]
    for p in paths:
        for l in lines:
            i = l.find(p)
            while i >= 0:
                if i == 0 or l[i - 1] not in "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_./-":
                    print(p + " " + c)
                    break
                i = l.find(p, i + 1)
            else:
                continue
            break' "${T:?}/matched" "${T:?}/checks" > "${T:?}/named" || fail "the search of the checks failed"
while read -r p c; do
	exempt "$p" "$c" || fail "the list matches $p, which $c names"
done < "${T:?}/named"

# (c)
grep -qxF 'README.md' "${T:?}/globs" || fail "the list lacks README.md"
for p in CLAUDE.md LICENSE doc/040_cvarlist.md doc/050_commands.md; do
	while IFS= read -r g; do
		matches "$p" "$g" && fail "glob \"$g\" matches $p, which a check reads"
	done < "${T:?}/globs"
done

# (d) a scratch repository: main moves ahead of the merge base
R="${T:?}/repo"
G="git -C $R -c user.name=t -c user.email=t@example.invalid"
git init -q "$R" && mkdir "$R/src" && : > "$R/README.md" && : > "$R/src/a.c" &&
	$G add . && $G commit -q -m base && $G tag base || fail "scratch repository"
drift() { # path
	printf 'x\n' >> "$R/$1"
	$G commit -q -m "$1" -- "$1"
	git -C "$R" diff --no-renames --name-only base HEAD > "${T:?}/changed"
	first_outside "${T:?}/changed"
	$G reset -q --hard base
}
out=$(drift README.md)
[ -z "$out" ] && echo "ok: behind main only on README.md is accepted" || fail "README.md drift refused at $out"
out=$(drift src/a.c)
[ "$out" = src/a.c ] && echo "ok: behind main on src/ is refused" || fail "src/a.c drift gave '$out'"

if [ "$fails" -eq 0 ] && [ -z "$ALLOWED_DRIFT_CONFIG" ]; then
	# (e) each mutant of the list is refused, with the line it must print
	mutant() { # name pattern sed-expression
		sed -e "$3" "$CFG" > "${T:?}/m.json"
		cmp -s "$CFG" "${T:?}/m.json" && { fail "mutant $1 changed nothing"; return; }
		if ALLOWED_DRIFT_CONFIG="${T:?}/m.json" "$0" > /dev/null 2> "${T:?}/m.err"; then
			fail "mutant $1 passed"
		elif ! grep -qF -- "$2" "${T:?}/m.err"; then
			fail "mutant $1 failed without \"$2\": $(head -1 "${T:?}/m.err")"
		else
			echo "ok: mutant $1: $(grep -F -- "$2" "${T:?}/m.err" | head -1)"
		fi
	}
	mutant doc-md 'matches doc/040_cvarlist.md' 's|"doc/0\[!45\]\*\.md"|"doc/*.md"|'
	mutant star-md 'matches CLAUDE.md' 's|"README.md"|"*.md"|'
	mutant no-readme 'lacks README.md' 's|"README.md", ||'
fi

[ "$fails" -eq 0 ] || exit 1
echo "check-allowed-drift: ok"
