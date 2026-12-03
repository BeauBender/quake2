#!/bin/bash
# Invariant: the lists the docs keep by hand equal the lists regenerated from
# the source. (FIX121, AR-06; see docs/runbook/FIX121.md.)
#
# Self-cases run this script itself (--root DIR --no-selftest) on a scratch
# copy of the files it reads, with one mutation each, and expect it to fail.
#
# Usage: tests/check-doc-facts.sh [--root DIR] [--no-selftest]
set -eu
here=$(cd "$(dirname "$0")" && pwd)
self=$here/check-doc-facts.sh
root=$here/..
selftest=1
while [ $# -gt 0 ]; do
	case $1 in
	--root) root=${2:?}; shift ;;
	--no-selftest) selftest=0 ;;
	*) echo "usage: check-doc-facts.sh [--root DIR] [--no-selftest]" >&2; exit 2 ;;
	esac
	shift
done
cd "$root"
export LC_ALL=C

fail=0

tmp=$(mktemp -d "${TMPDIR:-/tmp}/docfacts.XXXXXX")
trap 'rm -rf "${tmp:?}"' EXIT

bad() {
	echo "check-doc-facts: $*"
	fail=1
}

# The words of $1 (a file) that look like a ref_ renderer target, sorted.
ref_words() {
	tr -c 'A-Za-z0-9_' '\n' < "$1" | grep -E '^ref_[a-z0-9]+$' | sort -u || true
}

# 1. The files linked into the unit suite. Source of truth: the
# $(TESTDIR)/src/...o lines of TEST_OBJS in the Makefile. Each must be named
# (by its path relative to src/client/, so sound/sound.c and not sound.c; a
# file outside src/client/ by its full path) in the paragraph of doc/085_unittests.md and of CLAUDE.md that
# starts "The test binary links the same objects" (085) or has "plus the client files" (CLAUDE.md), up to the next blank line). Not checked, on
# purpose: the other direction (a file the paragraph names that the Makefile
# no longer links), because the paragraph also names files tests include
# whole (pcx.c, wal.c) and the tests themselves.
unit_list() {
	awk '/^TEST_OBJS = /{on=1} on && /\$\(TESTDIR\)\/src\/.*\.o/ {
		l=$0; sub(/^.*\$\(TESTDIR\)\//,"",l); sub(/\.o.*$/,"",l); print l ".c" }
		on && !/\\$/ {exit}' Makefile
}
unit_para() {
	awk 'index($0,"plus the client files") || index($0,"The test binary links the same objects") {on=1} on {print NR ": " $0} on && /^$/ {exit}' "$1"
}
unit_list > "$tmp/unit"
[ -s "$tmp/unit" ] || bad "no TEST_OBJS client files found in the Makefile"
for doc in doc/085_unittests.md CLAUDE.md; do
	if [ ! -f "$doc" ]; then bad "$doc is missing"; continue; fi
	unit_para "$doc" > "$tmp/para"
	if [ ! -s "$tmp/para" ]; then
		bad "$doc has no paragraph starting \"plus the client files\""
		continue
	fi
	line=$(head -n 1 "$tmp/para" | sed 's/:.*//')
	missing=
	while IFS= read -r f; do
		r=${f#src/client/}
		re=$(printf '%s' "$r" | sed 's/\./\\./g')
		grep -qE "(^|[^A-Za-z0-9_/]|src/client/)$re" "$tmp/para" || missing="$missing $f"
	done < "$tmp/unit"
	[ -z "$missing" ] ||
		bad "$doc:$line: the unit-suite file list lacks:$missing (the Makefile's TEST_OBJS links them); add them to that paragraph"
done

# 2. The renderer targets. Source of truth: the ref_ words of the Makefile's
# .PHONY line for the targets and of its all: line for what a bare make
# builds. CLAUDE.md's "make   # all:" line must name exactly the latter, each
# target outside all: needs its own "make ref_x" line, and the "Renderers"
# bullet must name every target and no other.
grep -E '^\.PHONY : all ' Makefile | tr ' ' '\n' | grep -E '^ref_[a-z0-9]+$' | sort -u > "$tmp/ref_all_targets" || true
grep -E '^all:' Makefile | tr ' ' '\n' | grep -E '^ref_[a-z0-9]+$' | sort -u > "$tmp/ref_in_all" || true
[ -s "$tmp/ref_all_targets" ] || bad "no ref_ targets found on the Makefile's .PHONY : all line"
grep -E '^make +# all:' CLAUDE.md > "$tmp/claude_all" || true
if [ ! -s "$tmp/claude_all" ]; then
	bad "CLAUDE.md has no \"make ... # all:\" line"
else
	ref_words "$tmp/claude_all" > "$tmp/claude_all_refs"
	if ! cmp -s "$tmp/ref_in_all" "$tmp/claude_all_refs"; then
		line=$(grep -nE '^make +# all:' CLAUDE.md | head -n 1 | sed 's/:.*//')
		bad "CLAUDE.md:$line: the \"all:\" line names [$(tr '\n' ' ' < "$tmp/claude_all_refs")] but the Makefile's all: builds [$(tr '\n' ' ' < "$tmp/ref_in_all")]; fix that line"
	fi
fi
comm -23 "$tmp/ref_all_targets" "$tmp/ref_in_all" > "$tmp/ref_not_in_all"
while IFS= read -r t; do
	grep -qE "^make +$t( |\$)" CLAUDE.md ||
		bad "CLAUDE.md: the Makefile has the target $t outside all:, and CLAUDE.md has no \"make $t\" line in the build block; add one"
done < "$tmp/ref_not_in_all"
grep -E '^- \*\*Renderers\*\*' CLAUDE.md > "$tmp/claude_rend" || true
if [ ! -s "$tmp/claude_rend" ]; then
	bad "CLAUDE.md has no \"- **Renderers**\" bullet"
else
	ref_words "$tmp/claude_rend" > "$tmp/claude_rend_refs"
	if ! cmp -s "$tmp/ref_all_targets" "$tmp/claude_rend_refs"; then
		line=$(grep -nE '^- \*\*Renderers\*\*' CLAUDE.md | head -n 1 | sed 's/:.*//')
		bad "CLAUDE.md:$line: the Renderers bullet names [$(tr '\n' ' ' < "$tmp/claude_rend_refs")] but the Makefile's targets are [$(tr '\n' ' ' < "$tmp/ref_all_targets")]; fix that bullet"
	fi
fi

# 3. The workflow set. Source of truth: .github/workflows/*.yml. The
# ".github/" row of the table in docs/README.md must name every file and no
# other, and any .github/workflows/<name>.yml path in CLAUDE.md or
# docs/README.md must exist.
ls .github/workflows 2>/dev/null | grep -E '\.yml$' | sort -u > "$tmp/wf_files" || true
[ -s "$tmp/wf_files" ] || bad "no workflow files under .github/workflows"
grep -E '^\| `\.github/` ' docs/README.md > "$tmp/readme_row" || true
if [ ! -s "$tmp/readme_row" ]; then
	bad "docs/README.md has no \".github/\" table row"
else
	tr -c 'A-Za-z0-9_.-' '\n' < "$tmp/readme_row" | grep -E '^[A-Za-z0-9_-]+\.yml$' | sort -u > "$tmp/wf_named" || true
	if ! cmp -s "$tmp/wf_files" "$tmp/wf_named"; then
		line=$(grep -nE '^\| `\.github/` ' docs/README.md | head -n 1 | sed 's/:.*//')
		bad "docs/README.md:$line: the .github/ row names workflows [$(tr '\n' ' ' < "$tmp/wf_named")] but .github/workflows holds [$(tr '\n' ' ' < "$tmp/wf_files")]; fix that row"
	fi
fi
for doc in CLAUDE.md docs/README.md; do
	grep -noE '\.github/workflows/[A-Za-z0-9_.-]+\.yml' "$doc" | while IFS=: read -r n p; do
		[ -f "$p" ] || echo "check-doc-facts: $doc:$n: names $p, which does not exist"
	done > "$tmp/wf_missing" || true
	if [ -s "$tmp/wf_missing" ]; then cat "$tmp/wf_missing"; fail=1; fi
done

if [ "$selftest" -eq 1 ]; then
	st=$(mktemp -d "${TMPDIR:-/tmp}/docfacts-self.XXXXXX")
	trap 'rm -rf "${tmp:?}" "${st:?}"' EXIT
	here_root=$(pwd)
	fresh() {
		rm -rf "${st:?}/t"
		mkdir -p "${st:?}/t/doc" "${st:?}/t/docs" "${st:?}/t/.github"
		cp "$here_root/Makefile" "$here_root/CLAUDE.md" "${st:?}/t/"
		cp "$here_root/doc/085_unittests.md" "${st:?}/t/doc/"
		cp "$here_root/docs/README.md" "${st:?}/t/docs/"
		cp -R "$here_root/.github/workflows" "${st:?}/t/.github/"
	}
	expect_refused() {
		if "$self" --root "${st:?}/t" --no-selftest > "${st:?}/out" 2>&1; then
			echo "check-doc-facts: self-case: $1 was accepted"
			fail=1
		elif ! grep -q -- "$2" "${st:?}/out"; then
			echo "check-doc-facts: self-case: $1 was refused, but not for the right reason (no \"$2\" in the report)"
			fail=1
		fi
	}
	fresh
	"$self" --root "${st:?}/t" --no-selftest > "${st:?}/out" 2>&1 || {
		echo "check-doc-facts: self-case: the unmutated copy was refused"
		fail=1
	}
	fresh
	awk '{print} /^\t\$\(TESTDIR\)\/src\/client\/cl_screen\.o/ {print "\t$(TESTDIR)/src/client/cl_zzz.o \\"}' "${st:?}/t/Makefile" > "${st:?}/mk"
	cp "${st:?}/mk" "${st:?}/t/Makefile"
	expect_refused "a file added to the unit link list in the Makefile only" "cl_zzz.c"
	fresh
	sed 's|^\.PHONY : all client|.PHONY : all ref_x client|' "${st:?}/t/Makefile" > "${st:?}/mk"
	cp "${st:?}/mk" "${st:?}/t/Makefile"
	expect_refused "a ref_x target added only to the Makefile" "ref_x"
	fresh
	sed 's|^all:\(.*\)$|all:\1 ref_metal|' "${st:?}/t/Makefile" > "${st:?}/mk"
	cp "${st:?}/mk" "${st:?}/t/Makefile"
	expect_refused "a ref_metal added to the Makefile's all: line only" '"all:" line names'
	fresh
	sed '/^- \*\*Renderers\*\*/s/`ref_soft`//' "${st:?}/t/CLAUDE.md" > "${st:?}/cm"
	cp "${st:?}/cm" "${st:?}/t/CLAUDE.md"
	expect_refused "ref_soft dropped from the CLAUDE.md Renderers bullet" 'Renderers bullet names'
	fresh
	sed 's|`cl_screen\.c`|`menu/cl_screen.c`|' "${st:?}/t/doc/085_unittests.md" > "${st:?}/dd"
	cp "${st:?}/dd" "${st:?}/t/doc/085_unittests.md"
	expect_refused "a unit-suite paragraph naming menu/cl_screen.c in place of cl_screen.c" "cl_screen.c"
	fresh
	: > "${st:?}/t/.github/workflows/zzz.yml"
	expect_refused "a workflow file added only under .github/workflows" "zzz.yml"
fi
[ "$fail" -eq 0 ] && echo "check-doc-facts: ok"
exit "$fail"
