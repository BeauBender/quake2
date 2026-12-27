#!/bin/sh
# Invariant (TASK344): doc/085_unittests.md names every source file the
# Makefile links into the unit suite by name. Each src/**.o of TEST_OBJS
# (the client and renderer objects listed one by one; the server objects
# come in as $(SERVER_OBJS_), which the doc covers as "the same objects as
# the dedicated server q2ded") must have its source's basename, NAME.c,
# in the doc, not as the tail of a longer name (md5.c in rm_md5.c does not
# count, nor does sw_view.cfg for sw_view.c). Every assignment to
# TEST_OBJS is read, "+=" included; src/backends/unix/main.o, which it
# filters out, is skipped by its full path. CLAUDE.md points at the doc for
# the rule "write the failing test first" in those files, so a file missing
# here is a file that rule misses.
#
# It then removes each name in turn from a copy of the doc, writes a longer
# name for one, adds a src/client/main.o and a "TEST_OBJS +=" line to
# copies of the Makefile, and requires the check to refuse every copy; the
# number of mutants and cases is printed.
#
# TASK320: the doc's list of the fields of the gate's record ("The gate's
# record") is, in its order, the keys of a line that scripts/gate-times.sh
# writes, here into a scratch repository. A writer that renames a key and a doc
# without a bullet are refused.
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
_ok=0
trap '_rc=$?; rm -rf "${tmpd:?}"; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
trap 'exit 1' INT TERM

# names MAKEFILE OUT: the basenames of the src/**.o of TEST_OBJS, one a
# line, into OUT: every assignment to it (=, :=, ?= and +=) and the
# continuation lines of each; src/backends/unix/main.o, which TEST_OBJS
# filters out of the server objects, is skipped by its full path, so a
# main.c anywhere else counts
names() {
	awk '
	/^TEST_OBJS[ \t]*[:?+]?=/ { on = 1 }
	on {
		line = $0
		while (match(line, /src\/[A-Za-z0-9_\/.-]*\.o/)) {
			print substr(line, RSTART, RLENGTH)
			line = substr(line, RSTART + RLENGTH)
		}
		if ($0 !~ /\\$/) on = 0
	}' "$1" | grep -vxF src/backends/unix/main.o | sed 's|.*/||; s/\.o$//' | sort -u > "$2" || true
}

# a name in the doc: NAME.c whole, not the tail of a longer name (md5.c in
# rm_md5.c) and not the head of one (sw_view.c in sw_view.cfg)
left='(^|[^A-Za-z0-9_])'
right='([^A-Za-z0-9_]|$)'

check() { # doc names: prints a line per missing name, returns 1 if any
	bad=0
	while read -r n; do
		if ! grep -qE "$left$n\\.c$right" "$1"; then
			echo "check-unittest-doc: $1 does not name $n.c, which TEST_OBJS links into the unit suite"
			bad=1
		fi
	done < "$2"
	return $bad
}

names "$mk" "${tmpd:?}/linked"
count=$(wc -l < "${tmpd:?}/linked" | tr -d ' ')
if [ "$count" -lt 1 ]; then
	echo "check-unittest-doc: no src/**.o found in TEST_OBJS of $mk"
	exit 1
fi

# keys WRITER OUT: the keys of the line that WRITER writes, one a line (the
# line has no check and no failure, so no value looks like a key)
keys() {
	rm -rf "${tmpd:?}/repo"
	mkdir "${tmpd:?}/repo"
	cp "$1" "${tmpd:?}/repo/writer.sh"
	(
		# shellcheck disable=SC2046 # the names have no blank
		unset $(git rev-parse --local-env-vars)
		cd "${tmpd:?}/repo" && git init -q --template= && git config maintenance.auto false &&
			sh writer.sh record pass 0 0 '{ 1.00 2.00 3.00 }' '' '' ''
	)
	grep -oE '"[a-z_0-9]+":' "${tmpd:?}/repo/.git/gate-times.jsonl" | tr -d '":' > "$2"
}

# fields DOC KEYS: the names that head the bullets of that list are KEYS
fields() {
	awk '/^The fields, in this order:$/ { on = 1; next }
		on && /^[^- ]/ { exit }
		on && /^- `/ { sub(/`:.*/, ""); gsub(/[-`,]/, " "); $1 = $1; print }' "$1" | tr ' ' '\n' > "${tmpd:?}/fields"
	cmp -s "${tmpd:?}/fields" "$2" && return 0
	echo "check-unittest-doc: $1 lists the fields of the gate's record as: $(tr '\n' ' ' < "${tmpd:?}/fields"); scripts/gate-times.sh writes: $(tr '\n' ' ' < "$2")"
	return 1
}

fail=0
check "$doc" "${tmpd:?}/linked" || fail=1
keys scripts/gate-times.sh "${tmpd:?}/keys"
fields "$doc" "${tmpd:?}/keys" || fail=1

# refused DESC DOC NAMES [RULE]: RULE, or check, must refuse the pair
m=0
refused() {
	m=$((m + 1))
	if "${4:-check}" "$2" "$3" >/dev/null; then
		echo "check-unittest-doc: $1 was NOT refused"
		fail=1
	fi
}

# The self-check mutates the real files only: arguments are checked alone.
if [ -z "${1:-}" ]; then
	# each name removed from the doc in turn
	while read -r n; do
		sed -E "s/$left$n\\.c$right/\\1REMOVED\\2/g" "$doc" > "${tmpd:?}/mut.md"
		if cmp -s "$doc" "${tmpd:?}/mut.md"; then
			echo "check-unittest-doc: mutant without $n.c did not change the doc"
			fail=1
		else
			refused "mutant without $n.c" "${tmpd:?}/mut.md" "${tmpd:?}/linked"
		fi
	done < "${tmpd:?}/linked"

	# a longer name does not count for a linked one: NAME.cfg for NAME.c
	n=$(head -n 1 "${tmpd:?}/linked")
	sed -E "s/$left$n\\.c$right/\\1$n.cfg\\2/g" "$doc" > "${tmpd:?}/mut.md"
	refused "mutant $n.cfg for $n.c" "${tmpd:?}/mut.md" "${tmpd:?}/linked"

	# a main.o other than the server's own main is required by name
	sed 's|^\(TEST_OBJS[^\\]*\\\)$|\1\
	$(TESTDIR)/src/client/main.o \\|' "$mk" > "${tmpd:?}/mut.mk"
	names "${tmpd:?}/mut.mk" "${tmpd:?}/mut.names"
	if ! grep -qx main "${tmpd:?}/mut.names"; then
		echo "check-unittest-doc: case src/client/main.o did not add main"
		fail=1
	fi
	refused "case src/client/main.o in TEST_OBJS" "$doc" "${tmpd:?}/mut.names"

	# a file added with TEST_OBJS += is read
	cp "$mk" "${tmpd:?}/mut.mk"
	printf '%s\n' 'TEST_OBJS += $(TESTDIR)/src/client/cl_unnamed.o' >> "${tmpd:?}/mut.mk"
	names "${tmpd:?}/mut.mk" "${tmpd:?}/mut.names"
	if ! grep -qx cl_unnamed "${tmpd:?}/mut.names"; then
		echo "check-unittest-doc: case TEST_OBJS += did not add cl_unnamed"
		fail=1
	fi
	refused "case TEST_OBJS += cl_unnamed.o" "$doc" "${tmpd:?}/mut.names"

	# the gate's record: a key renamed in the writer, a bullet gone from the doc
	sed 's/\\"wall_s\\"/\\"wall\\"/' scripts/gate-times.sh > "${tmpd:?}/writer.sh"
	keys "${tmpd:?}/writer.sh" "${tmpd:?}/mut.keys"
	grep -qx wall "${tmpd:?}/mut.keys" || { echo "check-unittest-doc: the mutant writer has no key wall"; fail=1; }
	refused "a renamed key of the gate's record" "$doc" "${tmpd:?}/mut.keys" fields
	sed '/^- `wall_s`:/d' "$doc" > "${tmpd:?}/mut.md"
	refused "a doc without the bullet of wall_s" "${tmpd:?}/mut.md" "${tmpd:?}/keys" fields
fi

if [ "$fail" != 0 ]; then
	exit 1
fi
if [ -z "${1:-}" ]; then
	echo "check-unittest-doc: ok, $count files named, $(wc -l < "${tmpd:?}/keys" | tr -d ' ') fields of the gate's record, $m mutants and cases refused"
else
	echo "check-unittest-doc: ok, $count files named, rules only"
fi
_ok=1
