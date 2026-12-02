#!/bin/sh
# Invariant: two lists in the docs name what the tree has (TASK263).
#
# 1. The client objects `TEST_OBJS` in the Makefile links into the unit
#    runner equal the list of `src/client/...c` items in
#    doc/085_unittests.md, both ways, and each listed file exists.
# 2. Every .github/workflows/*.yml is named in docs/README.md.
#
# Usage: tests/check-unit-docs.sh [root]
#   root  a tree to check instead of this one (the mutant cases use a copy)
set -eu
root=${1:-"$(dirname "$0")/.."}
cd "$root"
export LC_ALL=C

tmp=$(mktemp -d "${TMPDIR:-/tmp}/unitdocs.XXXXXX")
trap 'rm -rf "${tmp:?}"' EXIT
fail=0

# Makefile side: the $(TESTDIR)/src/client/<x>.o lines of TEST_OBJS.
awk '/^TEST_OBJS =/ { on = 1 } /^TEST_BIN/ { on = 0 } on' Makefile |
	sed -n 's|.*\$(TESTDIR)/\(src/client/[^ ]*\)\.o.*|\1.c|p' | sort > "$tmp/make"
# Doc side: list items that are one backticked src/client path.
sed -n 's|^- `\(src/client/[^` ]*\.c\)`$|\1|p' doc/085_unittests.md | sort > "$tmp/doc"

: > "$tmp/out"
if [ ! -s "$tmp/make" ]; then
	echo "check-unit-docs: no src/client object found in TEST_OBJS" >> "$tmp/out"
fi
if [ ! -s "$tmp/doc" ]; then
	echo "check-unit-docs: doc/085_unittests.md lists no src/client file" >> "$tmp/out"
fi
comm -23 "$tmp/make" "$tmp/doc" | while read -r f; do
	echo "check-unit-docs: TEST_OBJS links $f but doc/085_unittests.md does not list it"
done >> "$tmp/out"
comm -13 "$tmp/make" "$tmp/doc" | while read -r f; do
	echo "check-unit-docs: doc/085_unittests.md lists $f but TEST_OBJS does not link it"
done >> "$tmp/out"
while read -r f; do
	[ -f "$f" ] || echo "check-unit-docs: doc/085_unittests.md lists $f, which does not exist"
done < "$tmp/doc" >> "$tmp/out"

for w in .github/workflows/*.yml; do
	[ -e "$w" ] || continue
	if ! grep -qF "$w" docs/README.md; then
		echo "check-unit-docs: docs/README.md does not name $w" >> "$tmp/out"
	fi
done

if [ -s "$tmp/out" ]; then
	cat "$tmp/out"
	fail=1
fi
[ "$fail" -eq 0 ] || exit 1
echo "check-unit-docs: ok"
