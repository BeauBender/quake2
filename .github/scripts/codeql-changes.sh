#!/bin/bash
# Decides which analyses the CodeQL workflow (.github/workflows/codeql.yml)
# runs, and writes three lines to $GITHUB_OUTPUT, or to stdout when
# GITHUB_OUTPUT is unset or empty:
#   analyze=true|false  false skips the analyze job (both analyses)
#   cpp=true|false      false leaves the c-cpp analysis out (PERF4)
#   matrix=<json>       the analyze job's legs: actions, and c-cpp unless
#                       cpp is false
#
# analyze, which decides the actions analysis as before PERF4, is false only
# when all of these hold: the event is pull_request; HEAD, the merge commit
# the pull request is checked out as, has exactly two parents (HEAD^1 is the
# base); the diff from HEAD^1 to HEAD is non-empty; and every changed path is
# on the documentation list: a Markdown file (*.md) under doc/ or docs/, or
# at the top level, whose name is spelled in ASCII letters, digits, '.', '_'
# and '-'.
#
# cpp is false only when all of these hold: the event is pull_request with
# HEAD as above, or push with HEAD a commit of one parent (the squash commit
# a merge pushes to main) that is CODEQL_PUSH_BEFORE (github.event.before:
# the push added HEAD and nothing else); the diff is non-empty, from HEAD^1
# to HEAD for a pull request and, for a push (FIX322), from the commit of
# main's last c-cpp analysis to HEAD; no changed path is a Build input below; and every changed path
# is on the list of paths the trace places outside the Build step: a file
# under scripts/, tests/, stuff/, doc/, docs/, .claude/ or .githooks/, a
# Markdown file at the top level, or CHANGELOG, LICENSE, .editorconfig,
# .shellcheckrc or .gitignore, each name spelled in the same ASCII set. Any
# other path is an input or one the trace cannot place, and analyses.
#
# The trace: the analyze job's Build step runs make with the targets
# client server game ref_gl1 ref_gl3 ref_soft ref_metal, then ref_gl1 with
# WITH_METAL_SHIM=yes (METAL_SHADERS=no both times), on macOS. Line numbers
# are the Makefile's at PERF4; tests/check-codeql-changes.sh re-derives the
# parts that can move.
#   - Makefile itself, and config.mk, which it includes when present
#     (CONFIG_FILE, lines 145 and 155-156); GNUmakefile or makefile, which
#     make would read first, are not on the list.
#   - third_party/sdl3.make (included at line 597 on macOS, the vendored
#     SDL3 build) and third_party/SDL3/ (SDL3_DIR, sdl3.make line 39; the
#     include path, Makefile line 488).
#   - src/: the objects of every target (GAME_OBJS_ line 1250, CLIENT_OBJS_
#     1303, REFGL1_OBJS_ 1411, REFGL3_OBJS_ 1449, REFSOFT_OBJS_ 1487,
#     REFMETAL_OBJS_ 1529, SERVER_OBJS_ 1599), the shim (MGL_DIR, line 890)
#     and glad (line 972); every quoted include of src/ resolves under src/.
#   - scripts/rt/sun-angles.txt: rm_rtsunscene.o's prerequisite (line 1668),
#     built in with .incbin (src/client/refresh/metal/rm_rtsunscene.c); all
#     of scripts/rt/ is an input.
#   - the dependency files (lines 1685-1691, sdl3.make line 351) are written
#     under the build directory by the compiler, not tracked.
#   - .github/: the workflows, any CodeQL configuration and this script.
#   - .gitattributes: it can change the bytes the checkout writes.
#   - any *.mk or *.make file, wherever it is.
#   Not read by those targets: tests/ (tests/unit/ only for make test, line
#   1974), stuff/ (stuff/ios/ only for the iOS targets, lines 228-253),
#   scripts/ other than scripts/rt/ (named in comments only), doc/ and docs/
#   (named in comments only).
#
# Everything else analyses (true and true): any other event, a HEAD with
# other parents, a push whose CODEQL_PUSH_BEFORE is unset or not HEAD^1 (a
# push of several commits, a new branch, a force-push), a failed git, mktemp
# or grep, an empty diff, and any path the lists do not hold, including
# every name git quotes (a double quote, a backslash, a control character)
# and every non-ASCII name. Renames are listed as a deletion and an addition
# (--no-renames), so moving a file out of src/ counts as a change to src/.
#
# The base of a push's c-cpp diff (FIX322): a newer push to main cancels the
# older main run (the workflow's concurrency group), so HEAD^1 may hold a
# Build input change whose analysis never ran. The base is therefore the
# commit of main's newest c-cpp analysis, read with
#   gh api -X GET repos/$GITHUB_REPOSITORY/code-scanning/analyses
#       -f ref=refs/heads/main -f tool_name=CodeQL -f per_page=100
# (GET /repos/{owner}/{repo}/code-scanning/analyses, newest first; the
# entry whose category is /language:c-cpp). The call needs the token to
# have security-events: read, the one permission the changes job adds; the
# workflow gives it the token on a push only, so a pull request run, which
# never calls it, has none. Every doubt analyses: gh failing or missing
# (GITHUB_REPOSITORY unset or no gh auth too), no c-cpp analysis in the list, an answer that is not a 40-digit
# hexadecimal commit, a commit the checkout does not hold (the workflow
# fetches the full history), a commit that is not an ancestor of HEAD^1, or
# an empty diff. A pull request run still diffs HEAD^1..HEAD and so
# analyses every change before its merge (docs/runbook/FIX322.md).
#
# The file list is written to a file and matched there, never through a
# pipe, so an early-exiting reader cannot turn a SIGPIPE into a decision.
# Only counts are printed: no file name from the change reaches the log. The
# decision is written once and the script exits 0; it exits non-zero only
# when the decision cannot be written, and the workflow then analyses.
#
# Tested by tests/check-codeql-changes.sh.
#
# Usage: .github/scripts/codeql-changes.sh   (in the checkout; bash 3.2 or later)
set -u
export LC_ALL=C

me=codeql-changes
docs='^((doc|docs)/([A-Za-z0-9._-]+/)*)?[A-Za-z0-9._-]+\.md$'
name='[A-Za-z0-9._-]+'
trees='scripts|tests|stuff|doc|docs|\.claude|\.githooks'
tops='CHANGELOG|LICENSE|\.editorconfig|\.shellcheckrc|\.gitignore'
inputs='^scripts/rt/|\.(mk|make)$'
skip="^((${trees})/(${name}/)*${name}|${name}[.]md|${tops})\$"
merge='^[0-9a-f]+ [0-9a-f]+ [0-9a-f]+$'
single='^[0-9a-f]+ [0-9a-f]+$'
actions_leg='{"language":"actions","build-mode":"none","runner":"ubuntu-latest"}'
cpp_leg='{"language":"c-cpp","build-mode":"manual","runner":"macos-latest"}'
list=

# decide <analyze> <cpp>: write the decision, remove the file list, exit.
decide()
{
	if [ -n "$list" ]; then
		rm -f "$list"
	fi
	if [ "$2" = false ]; then
		matrix="{\"include\":[$actions_leg]}"
	else
		matrix="{\"include\":[$actions_leg,$cpp_leg]}"
	fi
	if [ -n "${GITHUB_OUTPUT:-}" ]; then
		printf 'analyze=%s\ncpp=%s\nmatrix=%s\n' "$1" "$2" "$matrix" \
			>> "$GITHUB_OUTPUT" || exit 1
	else
		printf 'analyze=%s\ncpp=%s\nmatrix=%s\n' "$1" "$2" "$matrix" || exit 1
	fi
	exit 0
}

case ${GITHUB_EVENT_NAME:-} in
	pull_request) shape=$merge ;;
	push) shape=$single ;;
	*) echo "$me: not a pull_request or push event; analysing"; decide true true ;;
esac

if ! parents=$(git rev-list --parents -n1 HEAD 2>/dev/null); then
	echo "$me: git rev-list failed; analysing"
	decide true true
fi
if ! [[ $parents =~ $shape ]]; then
	echo "$me: HEAD is not a two-parent merge (pull_request) or a one-parent commit (push); analysing"
	decide true true
fi
base=${parents#* }
base=${base%% *}
if [ "$GITHUB_EVENT_NAME" = push ] && [ "${CODEQL_PUSH_BEFORE:-}" != "$base" ]; then
	echo "$me: the push's before is not HEAD^1 (several commits, a new branch or a force-push); analysing"
	decide true true
fi

diffbase='HEAD^1'
if [ "$GITHUB_EVENT_NAME" = push ]; then
	last=$(gh api -X GET "repos/${GITHUB_REPOSITORY:-}/code-scanning/analyses" \
		-f ref=refs/heads/main -f tool_name=CodeQL -f per_page=100 \
		--jq '[.[] | select(.category == "/language:c-cpp")] | .[0].commit_sha // empty' \
		2>/dev/null) || last=
	if ! [[ $last =~ ^[0-9a-f]{40}$ ]]; then
		echo "$me: no usable c-cpp analysis commit from the code scanning API; analysing"
		decide true true
	fi
	if ! git cat-file -e "$last^{commit}" 2>/dev/null; then
		echo "$me: the last c-cpp analysis commit is not in the checkout; analysing"
		decide true true
	fi
	if ! git merge-base --is-ancestor "$last" 'HEAD^1' 2>/dev/null; then
		echo "$me: the last c-cpp analysis commit is not an ancestor of HEAD^1; analysing"
		decide true true
	fi
	diffbase=$last
fi

if ! list=$(mktemp "${RUNNER_TEMP:-${TMPDIR:-/tmp}}/codeql-changes.XXXXXX"); then
	list=
	echo "$me: mktemp failed; analysing"
	decide true true
fi

if ! git -c core.quotePath=false diff --no-renames --name-only "$diffbase" HEAD \
		> "$list" 2>/dev/null; then
	echo "$me: git diff failed; analysing"
	decide true true
fi
if [ ! -s "$list" ]; then
	echo "$me: the diff is empty; analysing"
	decide true true
fi

total=$(wc -l < "$list")
total=$((total))
ndocs=$(grep -Evc -- "$docs" "$list")
dst=$?
nother=$(grep -Evc -- "$skip" "$list")
ost=$?
ninputs=$(grep -Ec -- "$inputs" "$list")
ist=$?

analyze=true
if [ "$dst" -eq 1 ] && [ "$ndocs" = 0 ] && [ "$GITHUB_EVENT_NAME" = pull_request ]; then
	analyze=false
fi
cpp=true
if [ "$ost" -eq 1 ] && [ "$nother" = 0 ] && [ "$ist" -eq 1 ] && [ "$ninputs" = 0 ]; then
	cpp=false
fi
echo "$me: $GITHUB_EVENT_NAME, $total changed paths: ${ndocs:-?} not documentation, ${nother:-?} that the Build step may read, ${ninputs:-?} Build inputs (grep status $dst $ost $ist); analyze=$analyze cpp=$cpp"
decide "$analyze" "$cpp"
