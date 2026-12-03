#!/bin/sh
# Invariant (FIX120, review finding AR-05): every gate check states the
# mutants it must refuse, or is on the list of checks still to do.
#
# A tests/check-*.sh passes this check when it sources tests/lib/mutants.sh
# and has at least one mutant_run line (the declared list: tests/lib/mutants.sh
# runs the check over a scratch copy of the tree with one edit and wants a
# refusal), or when its file name is a line of tests/mutants-todo.txt. It
# fails for
#   - a check with neither;
#   - a name in tests/mutants-todo.txt that is not a tests/check-*.sh;
#   - a name in tests/mutants-todo.txt whose check now declares a list (the
#     allow-list only shrinks).
# This file declares its own mutants below: the three refusals, each shown on
# a scratch copy of the tree.
#
# Usage: tests/check-mutants-present.sh
set -eu
CDPATH='' cd "$(dirname "$0")/.."
export LC_ALL=C
me=check-mutants-present

todo=tests/mutants-todo.txt
if [ ! -f "$todo" ]; then
	echo "$me: $todo is missing"
	exit 1
fi

# declared <file>: the check sources the helper and has a mutant_run line
declared()
{
	grep -Eq '^[[:space:]]*\.[[:space:]].*lib/mutants\.sh' "$1" &&
		grep -Eq '^[[:space:]]*mutant_run[[:space:]]' "$1"
}

# The allow-list: names, with comments and blank lines dropped.
names=$(sed -e 's/#.*//' -e 's/[[:space:]]*$//' "$todo" | grep -v '^$' || true)

fail=0
for f in tests/check-*.sh; do
	[ -f "$f" ] || continue
	b=${f#tests/}
	listed=0
	if printf '%s\n' "$names" | grep -Fxq "$b"; then
		listed=1
	fi
	if declared "$f"; then
		if [ "$listed" -eq 1 ]; then
			echo "$me: $b has a declared mutant list and is still in $todo; remove the line"
			fail=1
		fi
	elif [ "$listed" -eq 0 ]; then
		echo "$me: $b has no declared mutant list (a mutant_run line, tests/lib/mutants.sh) and is not in $todo"
		fail=1
	fi
done
for n in $names; do
	case $n in
	check-*.sh) [ -f "tests/$n" ] || { echo "$me: $todo names $n, which is not a tests/check-*.sh"; fail=1; } ;;
	*) echo "$me: $todo: '$n' is not a check-*.sh name"; fail=1 ;;
	esac
done

# Declared mutants (FIX120): the three refusals above, on a scratch copy.
. tests/lib/mutants.sh
if mutants_on; then
	MUT_PATHS="tests"
	export MUT_PATHS
	mutant_run check-mutants-present.sh 'a new check with no list and no entry' tests/check-zz-mutant.sh \
		'append:#!/bin/sh' 'check-zz-mutant.sh has no declared mutant list' || fail=1
	mutant_run check-mutants-present.sh 'an entry for a check that does not exist' tests/mutants-todo.txt \
		'append:check-zz-gone.sh' 'check-zz-gone.sh, which is not a tests/check-*.sh' || fail=1
	mutant_run check-mutants-present.sh 'an entry for a check that has its list' tests/mutants-todo.txt \
		'append:check-removed-deps.sh' 'check-removed-deps.sh has a declared mutant list and is still in' || fail=1
	mutant_run check-mutants-present.sh 'a check that lost its list' tests/check-workflow-pins.sh \
		'sed:s/^\([[:space:]]*\)mutant_run /\1: mutant_run /' 'check-workflow-pins.sh has no declared mutant list' || fail=1
fi
[ "$fail" -eq 0 ] && echo "$me: ok"
exit "$fail"
