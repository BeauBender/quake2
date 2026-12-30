#!/bin/bash
# Invariant (FIX377): merge.allowedDrift in .claude/maxine-agents.json lists only
# paths no gate check reads, and it lists the top-level README.md.
#
# The merge guard lets a head stay behind main without a re-gate when every
# path main changed lies in this list (docs/runbook/FIX377.md). It matches a
# path with a shell "case" pattern, so "*" crosses "/".
#   (a) the list is read with /usr/bin/python3 -I;
#   (b) a tracked file a glob matches must not be named by any tracked file
#       under tests/ or scripts/ or by the Makefile (helpers that a check
#       runs included), nor by a hook, a workflow or a script of .githooks/,
#       .claude/hooks/, .github/ or stuff/, except the files in not_searched.
#       A fixed-string search, then a test of what stands before the name: it
#       counts with no path before it, and behind "$var/", "${var}/", "$(cmd)/",
#       "%s/", var + "/" or ":-", also with "./", "../", "//" or "x/../" between,
#       and where the variable has the name of its first folder ("$docs/...");
#       "docs/README.md" is no use of "README.md". A line that starts with "#"
#       (in a .c, .h or .m file it is a #define or the like, and counts), "//" or
#       "/*", or with "*" in a .c, .h or .m file, is a comment and no use. An exemption names one file and one path;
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
#       spelling named and "docs/README.md" not named as "README.md";
#   (g) the short check of a change of text (PERF16, docs/runbook/PERF16.md):
#       each check that (b) or (e) takes for a reader is one that
#       scripts/text-select.sh names. In the code files of (b) that are no such
#       check, each looser spelling that tests/text-readers.py knows is a line
#       of tests/text-readers.txt, with its reason and how often it is there:
#       a folder of texts as a word of its own or after a "/" ("doc",
#       "$here/../docs/runbook", ${X:-docs}, root + "/docs"), a file of it that
#       is not there, a glob that matches x.md, and a command that walks,
#       copies or lists a tree or reads a repository (grep -r, find, cp -R,
#       tar, ls -R, a "for" or cat over "$x"/*, os.walk, opendir, git grep, git
#       ls-files, git archive, git diff) with an operand that may hold a text:
#       none, a shell variable alone, ".", "..", or an unquoted glob that a text
#       or a folder of texts matches. One that starts with a plain name (src,
#       "$root/scripts") is taken for a place with no text, and so are a quoted
#       glob and a variable of Python (the list below).
# What this proves: no file that (b) searches names an allowed path in the
# spellings (b) lists, no check outside whole_tree_reason runs a whole-tree git
# grep or git ls-files, and each hit of (g) has been reviewed. These are the
# ordinary spellings of this repository, not all there are. What the search does
# not see, and a reviewer must (the runbook of PERF16 has the same list):
#   - a path put together at run time from words that are each no folder and
#     no file of the documentation ("do" + "cs"), or read from a data file;
#   - a full name behind a prefix that is not in the list above
#     ("%@/README.md"), and another case of a name (DOCS/), which a
#     case-folding volume accepts;
#   - a command in a variable ("$real_git" ls-files), in a folder other than
#     /bin and /usr/bin, or split over lines with no backslash;
#   - a command or call that tests/text-readers.py does not know: diff -r,
#     wc, head or perl with a glob or a tree, git diff-tree, git rev-list, a
#     program of its own, a function that runs git (git("ls-files") in
#     Python, g grep in the shell), and a call with a letter in its quoted
#     argument (Path(root).glob("**/*.m*"));
#   - an operand that starts in a folder with no text and leaves it
#     (src/../*, a link);
#   - an operand that is taken for a plain name: a quoted glob (git grep foo --
#     '*'), and a variable in a list of Python (["grep", "-rn", "foo", ROOT]);
#   - tar with an option before its letters (tar -C "$x" -czf y.tgz .), and a
#     command in a string of C, or in one of Python with more after it
#     (check_output("git ls-files", shell=True));
#   - a line that starts as a comment does (//, /*, in C also *, elsewhere
#     also #) and is none;
#   - a file outside the searched ones: src/, third_party/ but sdl3.make, and
#     in the folders of hooks, workflows and stuff/ each file that is no
#     script, makefile or workflow;
#   - a folder or a command in a data file under tests/ or scripts/ (.case,
#     .json, .txt and the like): those are searched for full names only;
#   - a wrong reason in a list, a second meaning of a line that is listed (a
#     function whose argument becomes the top directory), and a new hit that
#     takes the place of a listed one with the same words.
# A reader that is missed so is found by the nightly run, a day late. Part (e)
# also skips a line holding "echo", so a one-line "git ls-files | while read f;
# do echo ..." goes unflagged there; (g) sees it.
# The known readers of an allowed path's content are check-doc-links.sh (every
# *.md), check-removed-deps.sh (the package-manager scan, and in
# README.md, doc/ and docs/README.md the scan for removed renderers),
# check-doc-names.sh (a glob read of docs/plans/*.md, plus docs/README.md, README.md,
# doc/010_index.md and doc/085_unittests.md), check-unittest-doc.sh (doc/085_unittests.md),
# check-license-entries.sh (docs/README.md, in a mutant),
# check-stop-invariants.sh (a copy of HEAD) and
# check-no-local-identity.sh (every blob); see docs/runbook/FIX377.md, "Readers
# of an allowed path", which also lists the helpers that read a path the list
# leaves out.
# ALLOWED_DRIFT_CONFIG names another config file (used by the mutants).
#
# Usage: tests/check-allowed-drift.sh (from any directory; with --lists, for its
# mutants, parts (a), (b), (c), (e) and (g) on this tree alone)

SELF=$(cd "$(dirname "$0")" && pwd)/$(basename "$0")
# no inherited repository variable may point a git call elsewhere
# shellcheck disable=SC2046 # the names have no blank
unset $(git rev-parse --local-env-vars 2>/dev/null)
cd "$(git rev-parse --show-toplevel)" || exit 1
CFG=${ALLOWED_DRIFT_CONFIG:-.claude/maxine-agents.json}
T=$(mktemp -d "${TMPDIR:-/tmp}/allowed-drift.XXXXXX") || exit 1
_ok=0
trap '_rc=$?; rm -rf "${T:?}"; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
fails=0
fail() { echo "check-allowed-drift: $*" >&2; fails=$((fails + 1)); }
SHORT=" $(bash scripts/text-select.sh --checks | tr '\n' ' ')"
# (g) a check that reads a text: the short check of a change of text runs it
reads() { # check
	case $SHORT in *" ${1#tests/} "*) ;; *) fail "$1 reads a text, and scripts/text-select.sh does not name it" ;; esac
}

# The pairs a glob may match although a check names the path, each one check
# and one path, with the reason it is no read that a change on main could turn
# red. A comment line is never a use.
exempt() { # path check
	case "$2 $1" in
	# a path handed to a selector, or a file of a scratch repository
	"tests/check-ci-map.sh README.md" | "tests/check-ci-map.sh doc/020_installation.md" | \
		"tests/check-ci-map.sh docs/runbook/INDEX.md") return 0 ;;
	"tests/check-identity-env.sh README.md" | "tests/check-full-suite.sh README.md" | \
		"tests/check-pre-push-hook.sh README.md" | "tests/check-runbook-dedupe.sh docs/runbook/README.md") return 0 ;;
	"tests/ci-map.txt README.md") return 0 ;;
	# a README.md of another directory: third_party/SDL3, scripts/pins/scenarios
	"scripts/check-vendored.sh README.md" | "scripts/pins.sh README.md") return 0 ;;
	# copied into the package of the test build: only a missing file changes the result
	".github/workflows/macos.yml README.md" | ".github/workflows/macos.yml doc/"[01]*.md) return 0 ;;
	# the text of a mutant, or a path in a message or a docstring
	"scripts/card-acceptance.sh docs/decisions/0015-acceptance-verdicts.md" | \
		".github/scripts/macos-xcode.sh docs/runbook/PERF15.md" | \
		"scripts/metalfx-report/mfx.py docs/plans/bench-harness.md" | \
		"scripts/upscale-report/report.py docs/plans/high-resolution.md" | \
		"scripts/release-mac.sh doc/020_installation.md" | "scripts/release-mac.sh doc/070_packaging.md" | \
		"scripts/coverage-check.sh doc/085_unittests.md" | "tests/check-coverage-floor.sh doc/085_unittests.md") return 0 ;;
	"tests/check-image-decoder-selftest.sh docs/runbook/FIX201.md" | \
		"tests/check-metal-struct-copies.sh docs/runbook/TASK328.md" | "tests/check-require-guards.sh docs/runbook/FIX115.md" | \
		"tests/check-ref-metal.sh docs/plans/hdr-output.md" | "tests/check-ref-metal.sh docs/runbook/FIX367.md" | \
		"tests/check-wallclock-selftests.sh docs/decisions/0016-harness-supervision.md") return 0 ;;
	# real reads, accepted by FIX233 (docs/runbook/FIX233.md, "Risks")
	"tests/check-runbook-dedupe.sh docs/runbook/INDEX.md" | \
		"tests/check-runbook-index.sh docs/plans/metal-port-harness.md") reads "$2"; return 0 ;;
	"scripts/dedupe-runbook-index.sh docs/runbook/INDEX.md") reads tests/check-runbook-dedupe.sh; return 0 ;;
	# real reads. TASK313 (docs/runbook/TASK313.md, "Allowed drift"): the names and exit codes the docs state. PERF16 found
	# the other two: the files the unit test document names, and a mutant that wants no copyright line in docs/README.md
	"tests/check-doc-names.sh doc/085_unittests.md" | "tests/check-doc-names.sh docs/README.md" | \
		"tests/check-unittest-doc.sh doc/085_unittests.md" | \
		"tests/check-license-entries.sh docs/README.md") reads "$2"; return 0 ;;
	# a real read (TASK345): the unit suite compares the key tables with the source. scripts/text-select.sh takes doc/020 for
	# no text, so a change of it runs the suite. The merge guard still lets a lane land behind one: what that can miss is
	# a key table changed on both sides, which the next run of the suite finds (docs/runbook/TASK345.md)
	"tests/unit/test_keypreset.c doc/020_installation.md" | \
		"tests/check-unit-sanitizers.sh doc/020_installation.md" | "tests/text-readers.txt doc/020_installation.md") return 0 ;;
	# real reads (TASK382): the names of the renderers that were removed. README.md and docs/README.md are read by
	# name; doc/100_renderpins.md is read with the folder doc, and its name stands only where a mutant copies it
	"tests/check-removed-deps.sh README.md" | "tests/check-removed-deps.sh docs/README.md" | \
		"tests/check-removed-deps.sh doc/100_renderpins.md") reads "$2"; return 0 ;;
	# a real read (FIX545): the oldest macOS that README.md names. What a lane behind main can miss is a README.md changed
	# there and another MACOS_MIN here, which the next run finds. The same with the keys that both texts name (TASK407)
	"tests/check-doc-names.sh README.md" | "tests/check-doc-names.sh doc/010_index.md") reads "$2"; return 0 ;;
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
globs=()
while IFS= read -r g; do globs+=("$g"); done < "${T:?}/globs"
while IFS= read -r p; do
	for g in "${globs[@]}"; do
		# shellcheck disable=SC2254 # (as matches does, with no call: a few thousand paths)
		case $p in $g) printf '%s\n' "$p"; break ;; esac
	done
done < "${T:?}/tracked" >> "${T:?}/matched"
# search PATHS CHECKS: "path<TAB>check" for each check that names a path. A hit
# counts when nothing, "$var/", "${var}/", "$(cmd)/", "%s/" or, for
# "${var:-path}", ":-" stands before it, with any "./", "../", "//" and "x/../".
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
    if run.startswith("-") and before == ":":
        run, before = run[1:], ""
    if run and not run.endswith("/"):
        return False
    # "", "." and ".." go; ".." takes a plain name before it along, never the variable or the %s
    var, names = before in ("$", "%"), []
    for n in run.split("/"):
        if n == ".." and len(names) > var:
            names.pop()
        elif n not in ("", ".", ".."):
            names.append(n)
    if var:
        # no name at all: the first folder of the path is the variable ("$docs/README.md")
        return before == "$" and len(names) < 2 or names == ["s"]
    return not names and (not run.startswith("/") or before in ("}", ")", "\"", "\x27"))
paths = open(sys.argv[1]).read().split("\n")[:-1]
tops = {p.partition("/")[0] + p.partition("/")[1] for p in paths}
for c in open(sys.argv[2]).read().split("\n")[:-1]:
    cf = c.endswith((".c", ".h", ".m"))
    lines = [l for l in open(c, errors="replace").read().split("\n")
             if not l.lstrip().startswith(("//", "/*", "*" if cf else "#"))]
    text = "\n".join(l for l in lines if any(t in l for t in tops))
    for p in paths if text else ():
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
# check also reads files through helpers it runs (tests/text-readers.py
# for this one), so every tracked file under tests/ and
# scripts/ and the Makefile is searched, not only tests/check-*.sh.
not_searched() { # file
	case "$1" in
	tests/check-doc-links.sh) echo "reads every *.md; a known reader (docs/runbook/FIX377.md)" ;;
	tests/check-allowed-drift.sh) echo "this check: its globs, mutants and scratch paths" ;;
	scripts/text-select.sh) echo "its globs, which tests/check-text-only.sh holds to this list" ;;
	tests/check-text-only.sh) echo "scratch repositories, and mutants of those globs" ;;
	tests/text-readers.py) echo "the search of part (g) itself" ;;
	scripts/pins/scenarios/README.md) echo "prose: a path it names is a link, which check-doc-links.sh reads" ;;
	*) return 1 ;;
	esac
}
git ls-files -- tests scripts > "${T:?}/files" || fail "cannot list tests/ and scripts/"
echo Makefile >> "${T:?}/files"
git ls-files -- .githooks .claude/hooks .github stuff third_party/sdl3.make | grep -E '(^|/)[^.]+$|\.(sh|py|yml|yaml|make|mk)$' >> "${T:?}/files"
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
	tests/check-removed-deps.sh) reads "$1"; echo "Package-manager scan of every tracked text file, line by line" ;;
	tests/check-no-local-identity.sh) reads "$1"; echo "scan of every blob for the host and account names, blob by blob" ;;
	tests/check-no-tracked-memory.sh) reads "$1"; echo "index paths and modes; two pages that differ only in letter case, one from main and one from the lane, are red only on main" ;;
	tests/check-runbook-index.sh) reads "$1"; echo "file names only, for the union-merge attribute" ;;
	tests/check-text-only.sh) echo "file names only, for a glob that matches none" ;;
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

# (g) the looser spellings of the files that the short check does not run
loose() { # file of files, list of accepted hits
	/usr/bin/python3 -I tests/text-readers.py "${T:?}/tracked" "$1" "$2"
}
reads tests/check-doc-links.sh
reads tests/check-allowed-drift.sh  # (the names of all files, against its lists)
reads tests/check-identity-env.sh   # (runs check-no-local-identity.sh, with more names to look for)
reads tests/check-stop-invariants.sh # (git archive HEAD, and its listed checks on that copy)
grep -E '(^|/)[^.]+$|\.(sh|py|c|m|h|yml|yaml|make|mk)$' "${T:?}/files" > "${T:?}/code"
for c in $SHORT; do printf 'tests/%s\n' "$c"; done > "${T:?}/short"
searched_files "${T:?}/code" | grep -vxFf "${T:?}/short" > "${T:?}/loose.in"
loose "${T:?}/loose.in" "${ALLOWED_DRIFT_LOOSE:-tests/text-readers.txt}" > "${T:?}/loose" || fail "the search for the looser spellings failed"
while IFS= read -r l; do
	fail "$l: does it read a text? Then scripts/text-select.sh names the check that does; else tests/text-readers.txt has it, with the reason"
done < "${T:?}/loose"

# (c)
grep -qxF 'README.md' "${T:?}/globs" || fail "the list lacks README.md"
# docs/images/x.md: a Markdown file in the image folder, which
# check-doc-links.sh would read; the folder's globs admit images only
for p in CLAUDE.md LICENSE doc/040_cvarlist.md doc/050_commands.md docs/images/x.md; do
	while IFS= read -r g; do
		matches "$p" "$g" && fail "glob \"$g\" matches $p, which a check reads"
	done < "${T:?}/globs"
done

# a mutant is refused by one of the parts above
[ "${1:-}" != --lists ] || { _ok=1; exit "$((fails > 0))"; }

# the search itself, on scratch checks that name README.md in each spelling a
# check uses for a path from the top of the repository, and one that names
# docs/README.md, which is no use of README.md
mkdir "${T:?}/plant" || fail "scratch checks"
printf '%s\n' Makefile scripts/deleted-by-this-commit.sh > "${T:?}/plant/listed"
[ "$(searched_files "${T:?}/plant/listed")" = Makefile ] ||
	fail "a listed file that is not in the work tree is searched"
echo "ok: a listed file that is not in the work tree is left out"
plant() { # check name, line of its text, expected: named or not [, the path: README.md]
	printf '%s\n' "${4:-README.md}" > "${T:?}/plant/paths"
	printf '%s\n' "$2" > "${T:?}/plant/$1"
	printf '%s\n' "${T:?}/plant/$1" > "${T:?}/plant/list"
	local got
	got=$(search "${T:?}/plant/paths" "${T:?}/plant/list")
	case "$3 $got" in
	"named ${4:-README.md}	"*) echo "ok: the search names $1" ;;
	"not ") echo "ok: the search leaves $1 alone" ;;
	*) fail "the search of $1 ($2) gave '$got', expected $3" ;;
	esac
}
plant check-bare.sh 'cat README.md' named
plant check-dollar.sh 'cat "$here/README.md"' named
plant check-brace.sh 'cat "${root}/README.md"' named
plant check-subst.sh 'cat "$(git rev-parse --show-toplevel)/README.md"' named
plant check-dot.sh 'cat ./README.md' named
plant check-default.sh 'f=${1:-README.md}' named
plant check-up.sh 'cat "$here/../README.md"' named
plant check-up-subst.sh 'cat "$(dirname "$0")/../README.md"' named
plant check-up-bare.sh 'cat ../README.md' named
plant check-up-down.sh 'cat "$root/tests/../README.md"' named
plant check-slashes.sh 'cat "$root//docs/runbook/INDEX.md"' named docs/runbook/INDEX.md
plant check-dot-in.sh 'cat "$root/./docs/README.md"' named docs/README.md
plant check-own-name.sh 'cat "$docs/runbook/INDEX.md"' named docs/runbook/INDEX.md
plant check-format.c 'snprintf(b, n, "%s/doc/085_unittests.md", root);' named doc/085_unittests.md
plant check-define.c '#define MANUAL "doc/020_installation.md"' named doc/020_installation.md
plant check-include.h '	# include "../../README.md"' named
plant check-comment.sh '# cat README.md' not
plant check-comment.c ' * README.md' not
plant check-other.sh 'cat "$root/tests/README.md" src/../tests/README.md' not
plant check-up-docs.sh 'cat "$here/../docs/README.md"' not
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

# the looser spellings, one scratch check each: a line a check could read a
# text with is a hit, and one that reads another place is none
mkdir "${T:?}/lp" && : > "${T:?}/lp/none" || fail "scratch checks"
n=0
while IFS= read -r l; do
	n=$((n + 1))
	printf '%s\n' "${l#? }" > "${T:?}/lp/$n.sh"
	case $l in *python3*) f=$T/lp/$n.sh ;; *'os.'* | *'open('* | *'["'*) mv "${T:?}/lp/$n.sh" "${T:?}/lp/$n.py"; f=$T/lp/$n.py ;; *) f=$T/lp/$n.sh ;; esac
	printf '%s\n' "$f" >> "${T:?}/lp/list"
	printf '%s|%s\n' "$f" "$l" >> "${T:?}/lp/lines"
done << 'END'
+ grep -rn foo docs
+ grep -rn foo "$top/docs/runbook"
+ grep -rq foo "$root"/docs
+ for f in "$top"/docs/runbook/*; do grep -q foo "$f" || exit 1; done
+ cat "${top}/docs/plans"/a*
+ cat ${root}/doc/*
+ cat "$root/docs/runbook/$id.md"
+ cat "$(git rev-parse --show-toplevel)/docs/$n"
+ [ -s "${root}"/doc/"$(basename 010_index.md)" ]
+ (cd "$root/docs/decisions" && ls | grep -q 0016)
+ cd "$root/doc"
+ ls "${root:?}/docs"
+ find "$top/docs" -type f
+ D=${DOCS:-docs/runbook}
+ f=(docs/runbook/$x.md)
+ git ls-files -- '*.md'
+ for d in os.walk(root + "/docs"): pass
+ open(os.path.join(ROOT, "docs", "x"))
+ grep -rl foo .
+ grep -rl foo
+ grep -R foo "$here"
+ find . -type f | xargs cat
+ find . -type f \( -name '*.sh' -o -name 'R*' \)
+ (cd "$top" && find . ! -name '*.c' -exec cat {} +)
+ cp -R . "$d"
+ cp -a "$top/." "$d/"
+ tar -cf - . | tar -xf - -C "$d"
+ rsync -a "$top/" "$d"
+ ls -R "$top"
+ cat "$top"/*/*
+ for f in *; do cat "$f"; done
+ for f in os.listdir(root): pass
+ subprocess.run(["git", "ls-files"], cwd=root)
+ git ls-files -z | while IFS= read -r -d '' f; do echo "$f"; done
+ git -C "$d" archive HEAD
+ g ls-files | xargs cat
+ git grep -n foo
+ git diff "$base" HEAD
+ git grep -n foo -- ':!third_party'
+ git ls-files -z -- ':^src' | xargs -0 grep foo
+ git ls-files -- ':(exclude)src' ':(top,exclude)tests'
+ git grep -n foo -- :/
+ find . -type f -not -name '*.c' -exec grep foo {} +
+ find . -name '*.c' -o -type f
+ /usr/bin/grep -rn foo .
+ /usr/bin/find "$root" -type f
+ /bin/ls -R "$root"
+ /usr/bin/python3 -I -c 'import subprocess; print(subprocess.check_output(["git", "ls-files"]))'
+ /usr/bin/python3 -I -c 'import pathlib; print([p for p in pathlib.Path(".").iterdir()])'
+ for f in os.listdir(): pass
+ for f in os.scandir(): pass
- grep -rn foo src "$top/tests"
- grep -n foo "$f"
- find "$top/src" -type f
- find . -name '*.metal' -type f
- cp -R "$top/scripts" "$d/tree"
- cp docs/README.md x
- cat "$top"/src/*.c
- for f in tests/check-*.sh; do sh "$f"; done
- git -C "$d" diff --name-only -- src Makefile
- git grep -n foo -- src ':!src/game'
- find . \( -name '*.c' -o -name '*.h' \) -type f
- /usr/bin/grep -rn foo src
- x=$docs; y=${doc}
- doc = open(p).read()
- /* the docs say so */
END
# (check-doc-names.sh names docs/README.md in part (b), so that line is no hit here)
loose "${T:?}/lp/list" "${T:?}/lp/none" > "${T:?}/lp/out" || fail "the looser search of the scratch checks failed"
while IFS='|' read -r f l; do
	case "$l:$(grep -cF "$f|" "${T:?}/lp/out")" in
	"+ "*:[1-9]* | "- "*:0) ;;
	*) fail "the looser search of '$l': $(grep -F "$f|" "${T:?}/lp/out" | cut -d'|' -f2-)" ;;
	esac
done < "${T:?}/lp/lines"
echo "ok: the looser search of $n scratch lines"
printf '%s\n' '#define TEXTS "docs/runbook"' > "${T:?}/lp/define.c" && echo "${T:?}/lp/define.c" > "${T:?}/lp/list"
loose "${T:?}/lp/list" "${T:?}/lp/none" | grep -qF 'define.c|' || fail "the looser search takes a #define of C for a comment"
plant check-plus.py 'open(root + "/README.md")' named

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
		if ALLOWED_DRIFT_CONFIG="${T:?}/m.json" "$run" --lists > /dev/null 2> "${T:?}/m.err"; then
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
	# a reader that is no check, planted in the list of the files to search
	mutant plans-md 'docs/plans/metal-shim-design.md, which' 's|"docs/plans/metal-\[!sS\]\*\.md"|"docs/plans/*.md"|' \
		's|^echo Makefile >> .*|&; echo "cat docs/plans/metal-shim-design.md" > "${T:?}/planted.sh"; echo "${T:?}/planted.sh" >> "${T:?}/files"|'
	mutant images-any 'matches docs/images/x.md' 's|"docs/images/\*\.png"|"docs/images/*"|'
	# (g), with a change of the list that says the same
	mutant reader-not-short 'tests/check-doc-names.sh reads a text, and scripts/text-select.sh does not name it' \
		's|"README.md", |"README.md",  |' "s/--checks | tr/--checks | grep -v doc-names | tr/"
	mutant drift-not-short 'tests/check-allowed-drift.sh reads a text, and scripts/text-select.sh does not name it' \
		's|"README.md", |"README.md",  |' "s/--checks | tr/--checks | grep -v allowed-drift | tr/"
	grep -v '^tests/check-readers-of.sh' tests/text-readers.txt > "${T:?}/unlisted"
	mutant loose-unlisted 'tests/check-readers-of.sh|docs/runbook/: is not in the list' 's|"README.md", |"README.md",  |' \
		"s#:-tests/text-readers.txt}#:-$T/unlisted}#"
	sed 's/^\(tests.check-readers-of.sh\)|5|/\1|4|/' tests/text-readers.txt > "${T:?}/miscounted"
	mutant loose-miscounted 'is there 5 times, the list says 4' 's|"README.md", |"README.md",  |' \
		"s#:-tests/text-readers.txt}#:-$T/miscounted}#"
	mutant docs-star 'matches docs/DEPENDENCIES.md' 's|"README.md", |"README.md", "docs/*", |'
	# each listing the check reads, failing and then empty
	mutant tracked-fails 'cannot list the tracked files' '' 's|^git ls-files > |false > |'
	mutant tracked-empty 'the listing of tracked files is empty' '' 's|^git ls-files > |: > |'
	mutant checks-fails 'cannot list tests/check-*.sh' '' 's|^ls tests/check-\*\.sh |false |'
	mutant checks-empty 'the listing of tests/check-*.sh is empty' '' 's|^ls tests/check-\*\.sh |: |'
fi

[ "$fails" -eq 0 ] || exit 1
echo "check-allowed-drift: ok" && _ok=1
