#!/bin/bash
# Invariant (FIX377): merge.allowedDrift in .claude/dev-loop.json lists only
# paths no gate check reads, and it lists the top-level README.md.
#
# The merge guard lets a head stay behind main without a re-gate when every
# path main changed lies in this list (docs/runbook/FIX377.md). It matches a
# path with a shell "case" pattern, so "*" crosses "/".
#   (a) the list is read with /usr/bin/python3 -I;
#   (b) a tracked file a glob matches must not be named by any tracked file
#       under tests/ or scripts/ or by the Makefile (helpers that a check
#       runs included), except the files in not_searched (a fixed-string
#       search, then a boundary test: a bare name, "./name" and "$var/name",
#       "${var}/name" or "$(cmd)/name" count, "docs/README.md" is no use of
#       "README.md"; a line that starts with "#", "//" or "/*", or with "*"
#       in a .c, .h or .m file, is a comment and no use); an exemption names
#       one file and one path;
#   (c) README.md is listed; CLAUDE.md, LICENSE, doc/040_cvarlist.md,
#       doc/050_commands.md and a Markdown file under docs/images/ are not;
#   (d) the guard's decision on a scratch repository, by the plugin's
#       _devloop_first_non_doc_with when CLAUDE_PLUGIN_ROOT holds its
#       lib/doc-only.sh, else by this check's copy of its loop and "case"
#       (the output says which ran): a head behind main only on README.md is
#       accepted, one behind main on src/ is refused;
#   (e) a search of the tests/check-*.sh (not the helpers) for whole-tree
#       readers (git grep or git ls-files with no pathspec or "-- ."), each one
#       listed in whole_tree_reason;
#   (f) mutants, each refused; the search planted with scratch checks, each
#       spelling named and "docs/README.md" not named as "README.md".
# What this proves: no file under tests/ or scripts/, nor the Makefile, names
# an allowed path in the spellings (b) lists, and no check outside
# whole_tree_reason runs a whole-tree git grep or git ls-files. What it does
# not prove: a reader with another pathspec (a glob such as '*.md'), a ".."
# spelling, a case variant or a path built at run time is reviewed by hand, and
# a C line that starts with "*" is taken for a comment. Part (e) also skips a line
# holding "echo", so a one-line "git ls-files | while read f; do echo ..." goes
# unflagged, and it does not look at "find .", "grep -r ." or "git ls-tree -r".
# The known readers of an allowed path's content are check-doc-links.sh (every
# *.md), check-removed-deps.sh (the package-manager scan),
# check-doc-names.sh (a glob read of docs/plans/*.md, plus docs/README.md and
# doc/085_unittests.md) and check-no-local-identity.sh (every blob); see docs/runbook/FIX377.md, "Readers
# of an allowed path", which also lists the helpers that read a path the list
# leaves out.
# ALLOWED_DRIFT_CONFIG names another config file (used by the mutants).
#
# Usage: tests/check-allowed-drift.sh (from any directory)

SELF=$(cd "$(dirname "$0")" && pwd)/$(basename "$0")
# no inherited repository variable may point a git call elsewhere
# shellcheck disable=SC2046 # the names have no blank
unset $(git rev-parse --local-env-vars 2>/dev/null)
cd "$(git rev-parse --show-toplevel)" || exit 1
CFG=${ALLOWED_DRIFT_CONFIG:-.claude/dev-loop.json}
T=$(mktemp -d "${TMPDIR:-/tmp}/allowed-drift.XXXXXX") || exit 1
trap 'rm -rf "${T:?}"' EXIT
fails=0
fail() { echo "check-allowed-drift: $*" >&2; fails=$((fails + 1)); }

# The pairs a glob may match although a check names the path, each one check
# and one path, with the reason it is no read that a change on main could turn
# red. A comment line is never a use.
exempt() { # path check
	case "$2 $1" in
	# a path handed to a selector, or a file of a scratch repository
	"tests/check-ci-map.sh README.md" | "tests/check-ci-map.sh doc/020_installation.md" | \
		"tests/check-ci-map.sh docs/runbook/INDEX.md") return 0 ;;
	"tests/check-identity-env.sh README.md" | \
		"tests/check-pre-push-hook.sh README.md" | "tests/check-runbook-dedupe.sh docs/runbook/README.md") return 0 ;;
	"tests/ci-map.txt README.md") return 0 ;;
	# a README.md of another directory: third_party/SDL3, scripts/pins/scenarios
	"scripts/check-vendored.sh README.md" | "scripts/pins.sh README.md") return 0 ;;
	# the text of a mutant, or a path in a message or a docstring
	"scripts/card-acceptance.sh docs/decisions/0015-acceptance-verdicts.md" | \
		"scripts/metalfx-report/mfx.py docs/plans/bench-harness.md" | \
		"scripts/upscale-report/report.py docs/plans/high-resolution.md") return 0 ;;
	"tests/check-license-entries.sh docs/README.md" | "tests/check-image-decoder-selftest.sh docs/runbook/FIX201.md" | \
		"tests/check-metal-struct-copies.sh docs/runbook/TASK328.md" | "tests/check-require-guards.sh docs/runbook/FIX115.md" | \
		"tests/check-ref-metal.sh docs/plans/hdr-output.md" | "tests/check-ref-metal.sh docs/runbook/FIX367.md" | \
		"tests/check-wallclock-selftests.sh docs/decisions/0016-harness-supervision.md") return 0 ;;
	# real reads, accepted by FIX233 (docs/runbook/FIX233.md, "Risks")
	"tests/check-runbook-dedupe.sh docs/runbook/INDEX.md" | \
		"tests/check-runbook-index.sh docs/plans/metal-port-harness.md" | \
		"scripts/dedupe-runbook-index.sh docs/runbook/INDEX.md") return 0 ;;
	# a real read, accepted by TASK313 (docs/runbook/TASK313.md, "Allowed drift"): the names and exit codes the docs state
	"tests/check-doc-names.sh doc/085_unittests.md" | "tests/check-doc-names.sh docs/README.md") return 0 ;;
	esac
	return 1
}

# (a) one glob a line
/usr/bin/python3 -I -c '
import json, sys
gs = json.load(open(sys.argv[1]))["merge"]["allowedDrift"]
open(sys.argv[2], "w").write(json.dumps(gs))
for g in gs:
    print(g)' "$CFG" "${T:?}/globs.json" > "${T:?}/globs" || { fail "cannot read merge.allowedDrift from $CFG"; exit 1; }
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
git ls-files > "${T:?}/tracked" || fail "cannot list the tracked files"
[ -s "${T:?}/tracked" ] || fail "the listing of tracked files is empty"
# the checks part (e) reads
ls tests/check-*.sh > "${T:?}/all" || fail "cannot list tests/check-*.sh"
# grep -v selects no line, and fails, on an empty listing
grep -vxF -e tests/check-doc-links.sh -e tests/check-allowed-drift.sh "${T:?}/all" > "${T:?}/checks" ||
	fail "the listing of tests/check-*.sh is empty"
# nothing to search without the listings
[ "$fails" -eq 0 ] || exit 1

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
# search PATHS CHECKS: "path<TAB>check" for each check that names a path. A hit
# counts when nothing, "./", "$var/", "${var}/" or "$(cmd)/" stands before it.
search() { # file of paths, file of checks
	/usr/bin/python3 -I -c '
import sys
PC = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_./-"
def use(l, i):
    j = i
    while j > 0 and l[j - 1] in PC:
        j -= 1
    run = l[j:i]
    before = l[j - 1] if j > 0 else ""
    if run == "" or run == "./":
        return True
    if before == "$" and run.endswith("/") and "/" not in run[:-1]:
        return True
    return before in ("}", ")") and run == "/"
paths = open(sys.argv[1]).read().split("\n")[:-1]
for c in open(sys.argv[2]).read().split("\n")[:-1]:
    cf = c.endswith((".c", ".h", ".m"))
    lines = [l for l in open(c, errors="replace").read().split("\n")
             if not l.lstrip().startswith(("#", "//", "/*")) and not (cf and l.lstrip().startswith("*"))]
    text = "\n".join(lines)
    for p in paths:
        if p not in text:
            continue
        for l in lines:
            i = l.find(p)
            while i >= 0 and not use(l, i):
                i = l.find(p, i + 1)
            if i >= 0:
                print(p + "\t" + c)
                break' "$1" "$2"
}
# The files part (b) leaves out of its search, each with its reason. A gate
# check also reads files through helpers it runs (tests/metal/shim-coverage.sh
# for tests/check-metal-shim.sh), so every tracked file under tests/ and
# scripts/ and the Makefile is searched, not only tests/check-*.sh.
not_searched() { # file
	case "$1" in
	tests/check-doc-links.sh) echo "reads every *.md; a known reader (docs/runbook/FIX377.md)" ;;
	tests/check-allowed-drift.sh) echo "this check: its globs, mutants and scratch paths" ;;
	scripts/pins/scenarios/README.md) echo "prose: a path it names is a link, which check-doc-links.sh reads" ;;
	*) return 1 ;;
	esac
}
git ls-files -- tests scripts > "${T:?}/files" || fail "cannot list tests/ and scripts/"
echo Makefile >> "${T:?}/files"
grep -q '^tests/check-' "${T:?}/files" || fail "the listing of tests/ and scripts/ is empty or names no tests/check- file"
# searched_files <list>: the files of <list> that part (b) searches. A listed
# file that is not in the work tree is left out: under the pre-commit hook of
# "git commit -a" the listing reads the default index, which still holds a
# file the commit deletes
searched_files() {
	local f
	while IFS= read -r f; do
		[ -f "$f" ] || continue
		not_searched "$f" > /dev/null || printf '%s\n' "$f"
	done < "$1"
}
searched_files "${T:?}/files" > "${T:?}/searched"
search "${T:?}/matched" "${T:?}/searched" > "${T:?}/named" || fail "the search of tests/, scripts/ and the Makefile failed"
while IFS=$'\t' read -r p c; do
	exempt "$p" "$c" || fail "the list matches $p, which $c names"
done < "${T:?}/named"

# Whole-tree readers: a check that runs git grep or git ls-files with no
# pathspec, or with "-- .", reads every tracked file, an allowed path too,
# without naming it. Each is listed here with its reason (docs/runbook/FIX377.md,
# "Whole-tree readers"); a new one fails until it is reviewed and listed.
# check-doc-links.sh is the one check part (b) leaves out, as it reads every *.md.
whole_tree_reason() { # check
	case "$1" in
	tests/check-removed-deps.sh) echo "Package-manager scan of every tracked text file, line by line" ;;
	tests/check-no-local-identity.sh) echo "scan of every blob for the host and account names, blob by blob" ;;
	tests/check-no-tracked-memory.sh) echo "index paths and modes only" ;;
	tests/check-runbook-index.sh) echo "file names only, for the union-merge attribute" ;;
	tests/check-ci-map.sh | tests/check-pre-commit-hook.sh) echo "a scratch repository or the text of a mutant" ;;
	*) return 1 ;;
	esac
}
wide() { # file of checks
/usr/bin/python3 -I -c '
import re, sys
cmd = re.compile(r"(?<![\w-])git((\s+-\S+)(\s+[^-\s]\S*)?)*\s+(grep|ls-files)\b(.*)")
for c in open(sys.argv[1]).read().split("\n")[:-1]:
    for l in open(c, errors="replace").read().split("\n"):
        if l.lstrip().startswith("#") or "echo" in l:
            continue
        m = cmd.search(l)
        if m and (re.search(r"\s--\s+\.(?![\w./-])", m.group(5)) or " -- " not in m.group(5) and "*" not in m.group(5)):
            print(c)
            break' "$1"
}
wide "${T:?}/checks" > "${T:?}/wide" || fail "the search for whole-tree readers failed"
while IFS= read -r c; do
	whole_tree_reason "$c" > /dev/null || fail "$c runs git grep or git ls-files over the whole tree: review it against merge.allowedDrift, then list it in whole_tree_reason"
done < "${T:?}/wide"

# (c)
grep -qxF 'README.md' "${T:?}/globs" || fail "the list lacks README.md"
# docs/images/x.md: a Markdown file in the image folder, which
# check-doc-links.sh would read; the folder's globs admit images only
for p in CLAUDE.md LICENSE doc/040_cvarlist.md doc/050_commands.md docs/images/x.md; do
	while IFS= read -r g; do
		matches "$p" "$g" && fail "glob \"$g\" matches $p, which a check reads"
	done < "${T:?}/globs"
done

# the search itself, on scratch checks that name README.md in each spelling a
# check uses for a path from the top of the repository, and one that names
# docs/README.md, which is no use of README.md
mkdir "${T:?}/plant" && printf 'README.md\n' > "${T:?}/plant/paths" || fail "scratch checks"
printf '%s\n' Makefile scripts/deleted-by-this-commit.sh > "${T:?}/plant/listed"
[ "$(searched_files "${T:?}/plant/listed")" = Makefile ] ||
	fail "a listed file that is not in the work tree is searched"
echo "ok: a listed file that is not in the work tree is left out"
plant() { # check name, line of its text, expected: named or not
	printf '%s\n' "$2" > "${T:?}/plant/$1"
	printf '%s\n' "${T:?}/plant/$1" > "${T:?}/plant/list"
	local got
	got=$(search "${T:?}/plant/paths" "${T:?}/plant/list")
	case "$3 $got" in
	"named README.md	"*) echo "ok: the search names $1" ;;
	"not ") echo "ok: the search leaves $1 alone" ;;
	*) fail "the search of $1 ($2) gave '$got', expected $3" ;;
	esac
}
plant check-bare.sh 'cat README.md' named
plant check-dollar.sh 'cat "$here/README.md"' named
plant check-brace.sh 'cat "${root}/README.md"' named
plant check-subst.sh 'cat "$(git rev-parse --show-toplevel)/README.md"' named
plant check-dot.sh 'cat ./README.md' named
plant check-docs.sh 'cat docs/README.md' not
plant check-var-docs.sh 'cat "$here/docs/README.md"' not

# the whole-tree search, on scratch checks
wplant() { # check name, line, expected: flagged or not
	printf '%s\n' "$2" > "${T:?}/plant/$1"
	printf '%s\n' "${T:?}/plant/$1" > "${T:?}/plant/list"
	local got
	got=$(wide "${T:?}/plant/list")
	case "$3 $got" in
	"flagged ${T:?}/plant/$1" | "not ") echo "ok: the whole-tree search ($3) $1" ;;
	*) fail "the whole-tree search of $1 ($2) gave '$got', expected $3" ;;
	esac
}
wplant check-w-dot.sh 'out=$(git grep -n foo -- .)' flagged
wplant check-w-none.sh 'git ls-files | wc -l' flagged
wplant check-w-opt.sh 'git -C "$d" grep -n foo -- . > "$o"' flagged
wplant check-w-spec.sh 'git grep -n foo -- src tests' not
wplant check-w-msg.sh 'echo "git grep failed"' not

# (d) the matcher: the plugin's own, when its lib/doc-only.sh is installed
# (found through CLAUDE_PLUGIN_ROOT only), else this check's copy above. It is
# sourced here, in the checkout, before the scratch repository exists: the
# library defines functions and runs no git.
matcher=own
plugin_root=${CLAUDE_PLUGIN_ROOT:-}
case $plugin_root in
/*) ;;
"") ;;
*)
	echo "ok: CLAUDE_PLUGIN_ROOT is not an absolute path, so it is not read from the checkout: part (d) uses this check's own copy"
	plugin_root=
	;;
esac
if [ -n "$plugin_root" ] && [ -f "$plugin_root/lib/doc-only.sh" ]; then
	# shellcheck source=/dev/null
	if . "$plugin_root/lib/doc-only.sh" && declare -F _devloop_first_non_doc_with > /dev/null; then
		matcher=plugin
		echo "ok: part (d) runs the plugin's _devloop_first_non_doc_with ($plugin_root/lib/doc-only.sh)"
	else
		fail "$plugin_root/lib/doc-only.sh has no _devloop_first_non_doc_with: the guard's matcher moved, review part (d)"
	fi
else
	echo "ok: part (d) runs this check's copy of the matcher (no lib/doc-only.sh under CLAUDE_PLUGIN_ROOT)"
fi
# a scratch repository: main moves ahead of the merge base
R="${T:?}/repo"
G() { git -C "$R" -c user.name=t -c user.email=t@example.invalid "$@"; }
git init -q "$R" && git -C "$R" config maintenance.auto false && mkdir "$R/src" && : > "$R/README.md" && : > "$R/src/a.c" &&
	G add . && G commit -q -m base && G tag base || fail "scratch repository"
drift() { # path, file for the paths outside the list; a failed scratch step returns 1
	printf 'x\n' >> "$R/$1" || return 1
	G commit -q -m "$1" -- "$1" || return 1
	if [ "$matcher" = plugin ]; then
		(cd "$R" && _devloop_first_non_doc_with base HEAD "$(cat "${T:?}/globs.json")") > "$2" || return 1
	else
		git -C "$R" diff --no-renames --name-only base HEAD > "${T:?}/changed" || return 1
		first_outside "${T:?}/changed" > "$2"
	fi
	G reset -q --hard base || return 1
}
if drift README.md "${T:?}/out1"; then
	out=$(cat "${T:?}/out1")
	[ -z "$out" ] && echo "ok: behind main only on README.md is accepted" || fail "README.md drift refused at $out"
else
	fail "the scratch commit for README.md drift failed"
fi
if drift src/a.c "${T:?}/out2"; then
	out=$(cat "${T:?}/out2")
	[ "$out" = src/a.c ] && echo "ok: behind main on src/ is refused" || fail "src/a.c drift gave '$out'"
else
	fail "the scratch commit for src/a.c drift failed"
fi

if [ "$fails" -eq 0 ] && [ -z "$ALLOWED_DRIFT_CONFIG" ]; then
	# (e) each mutant of the list is refused, with the line it must print
	# a fourth argument is a sed expression for this check itself, run as a copy
	mutant() { # name pattern sed-expression [sed-expression for the check]
		local run="$SELF"
		# an empty $3 leaves the list alone: the mutation is in the check
		sed -e "$3" "$CFG" > "${T:?}/m.json"
		[ -n "$3" ] && cmp -s "$CFG" "${T:?}/m.json" && { fail "mutant $1 changed nothing"; return; }
		if [ -n "${4:-}" ]; then
			run="${T:?}/m.sh"
			sed -e "$4" "$SELF" > "$run" && chmod +x "$run" || { fail "mutant $1: cannot copy the check"; return; }
			cmp -s "$SELF" "$run" && { fail "mutant $1 changed nothing in the check"; return; }
		fi
		if ALLOWED_DRIFT_CONFIG="${T:?}/m.json" "$run" > /dev/null 2> "${T:?}/m.err"; then
			fail "mutant $1 passed"
		elif ! grep -qF -- "$2" "${T:?}/m.err"; then
			fail "mutant $1 failed without \"$2\": $(head -1 "${T:?}/m.err")"
		else
			echo "ok: mutant $1: $(grep -F -- "$2" "${T:?}/m.err" | head -1)"
		fi
	}
	# the plain cases again, with a TMPDIR whose name has a space
	mkdir "${T:?}/tmp dir" || fail "scratch directory with a space"
	if TMPDIR="${T:?}/tmp dir" ALLOWED_DRIFT_CONFIG="$CFG" "$SELF" > "${T:?}/sp.out" 2>&1; then
		echo "ok: the plain cases run with a space in TMPDIR"
	else
		fail "the plain cases failed with a space in TMPDIR: $(tail -1 "${T:?}/sp.out")"
	fi
	mutant doc-md 'matches doc/040_cvarlist.md' 's|"doc/0\[!45\]\*\.md"|"doc/*.md"|'
	mutant star-md 'matches CLAUDE.md' 's|"README.md"|"*.md"|'
	mutant no-readme 'lacks README.md' 's|"README.md", ||'
	# a reader through a helper: tests/check-metal-shim.sh names the plan only
	# in comments, tests/metal/shim-coverage.sh reads it
	mutant plans-md 'which tests/metal/shim-coverage.sh names' 's|"docs/plans/metal-\[!sS\]\*\.md"|"docs/plans/*.md"|' \
		's|^	"tests/check-ci-map.sh README.md" |	"tests/check-ci-map.sh docs/plans/metal-shim-design.md" \| &|'
	mutant images-any 'matches docs/images/x.md' 's|"docs/images/\*\.png"|"docs/images/*"|'
	mutant docs-star 'matches docs/DEPENDENCIES.md' 's|"README.md", |"README.md", "docs/*", |'
	# each listing the check reads, failing and then empty
	mutant tracked-fails 'cannot list the tracked files' '' 's|^git ls-files > |false > |'
	mutant tracked-empty 'the listing of tracked files is empty' '' 's|^git ls-files > |: > |'
	mutant checks-fails 'cannot list tests/check-*.sh' '' 's|^ls tests/check-\*\.sh |false |'
	mutant checks-empty 'the listing of tests/check-*.sh is empty' '' 's|^ls tests/check-\*\.sh |: |'
fi

[ "$fails" -eq 0 ] || exit 1
echo "check-allowed-drift: ok"
