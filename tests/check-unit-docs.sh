#!/bin/sh
# Invariant: two lists in the docs name what the tree has (TASK263).
#
# 1. The client objects `TEST_OBJS` in the Makefile links into the unit
#    runner equal the list of `src/client/...c` items in
#    doc/085_unittests.md, both ways, and each listed file exists.
# 2. Every .github/workflows/*.yml is named in docs/README.md as a backticked
#    path outside any HTML comment.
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

# Makefile side: ask make for the expanded TEST_OBJS (every `=`, `+=` and
# `:=` anywhere in the Makefile, comments already dropped, every object on a
# line), then keep the src/client objects. A one-rule makefile prints it;
# make 3.81 (Xcode's) has no --eval, so the rule goes in a second -f file.
cat > "$tmp/print.mk" <<'EOF2'
q2-print-test-objs:
	@echo $(TEST_OBJS)
EOF2
make -s -f Makefile -f "$tmp/print.mk" q2-print-test-objs |
	tr ' \t' '\n\n' | sed -n 's|.*/\(src/client/.*\)\.o$|\1.c|p' | sort > "$tmp/make"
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

# docs/README.md without its HTML comments (also multi-line ones); a workflow
# counts as named only as a backticked path, so `x.ymlx` or a comment is not.
awk '{ line = $0; out = ""
	while (1) {
		if (inc) {
			i = index(line, "-->")
			if (!i) break
			line = substr(line, i + 3); inc = 0
		} else {
			i = index(line, "<!--")
			if (!i) { out = out line; break }
			out = out substr(line, 1, i - 1); line = substr(line, i + 4); inc = 1
		}
	}
	print out }' docs/README.md > "$tmp/readme"
for w in .github/workflows/*.yml; do
	[ -e "$w" ] || continue
	if ! grep -qF "\`$w\`" "$tmp/readme"; then
		echo "check-unit-docs: docs/README.md does not name $w" >> "$tmp/out"
	fi
done

if [ -s "$tmp/out" ]; then
	cat "$tmp/out"
	fail=1
fi
[ "$fail" -eq 0 ] || exit 1
echo "check-unit-docs: ok"
