#!/bin/sh
# Invariant (TASK344): doc/085_unittests.md names every source file the
# Makefile links into the unit suite by name. Each src/**.o of TEST_OBJS
# (the client and renderer objects listed one by one; the server objects
# come in as $(SERVER_OBJS_), which the doc covers as "the same objects as
# the dedicated server q2ded") must have its source's basename, NAME.c,
# in the doc, not as the tail of a longer name (md5.c in rm_md5.c does not
# count). CLAUDE.md points at the doc for the rule "write the failing test
# first" in those files, so a file missing here is a file that rule misses.
#
# It then removes each name in turn from a copy of the doc and requires the
# check to refuse every copy; the number of mutants is printed.
#
# Usage: tests/check-unittest-doc.sh [Makefile doc]
set -eu
cd "$(dirname "$0")/.."
export LC_ALL=C

mk=${1:-Makefile}
doc=${2:-doc/085_unittests.md}

for f in "$mk" "$doc"; do
	if [ ! -f "$f" ]; then
		echo "check-unittest-doc: $f is missing"
		exit 1
	fi
done

tmpd=$(mktemp -d "${TMPDIR:-/tmp}/utdoc.XXXXXX")
trap 'rm -rf "${tmpd:?}"' EXIT
trap 'exit 1' INT TERM

# the basenames of the src/**.o of TEST_OBJS, one a line: the assignment
# and its continuation lines
awk '
/^TEST_OBJS[ \t]*:?=/ { on = 1 }
on {
	line = $0
	while (match(line, /src\/[A-Za-z0-9_\/.-]*\.o/)) {
		o = substr(line, RSTART, RLENGTH)
		n = split(o, part, "/")
		print part[n]
		line = substr(line, RSTART + RLENGTH)
	}
	if ($0 !~ /\\$/) exit
}' "$mk" | sed 's/\.o$//' | sort -u > "${tmpd:?}/names"

# src/backends/unix/main.o is filtered out of the server objects, not linked
grep -vx main "${tmpd:?}/names" > "${tmpd:?}/linked" || true

count=$(wc -l < "${tmpd:?}/linked" | tr -d ' ')
if [ "$count" -lt 1 ]; then
	echo "check-unittest-doc: no src/**.o found in TEST_OBJS of $mk"
	exit 1
fi

check() { # doc: prints a line per missing name, returns 1 if any
	bad=0
	while read -r n; do
		if ! grep -qE "(^|[^A-Za-z0-9_])$n\\.c" "$1"; then
			echo "check-unittest-doc: $1 does not name $n.c, which TEST_OBJS links into the unit suite"
			bad=1
		fi
	done < "${tmpd:?}/linked"
	return $bad
}

fail=0
check "$doc" || fail=1

# The self-check mutates the real doc only: arguments are checked alone.
m=0
if [ -z "${1:-}" ]; then
	while read -r n; do
		m=$((m + 1))
		sed -E "s/(^|[^A-Za-z0-9_])$n\\.c/\\1REMOVED/g" "$doc" > "${tmpd:?}/mut.md"
		if cmp -s "$doc" "${tmpd:?}/mut.md"; then
			echo "check-unittest-doc: mutant without $n.c did not change the doc"
			fail=1
		elif check "${tmpd:?}/mut.md" >/dev/null; then
			echo "check-unittest-doc: mutant without $n.c was NOT refused"
			fail=1
		fi
	done < "${tmpd:?}/linked"
fi

if [ "$fail" != 0 ]; then
	exit 1
fi
if [ -z "${1:-}" ]; then
	echo "check-unittest-doc: ok, $count files named, $m mutants refused"
else
	echo "check-unittest-doc: ok, $count files named, rules only"
fi
