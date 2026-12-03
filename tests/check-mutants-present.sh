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

. tests/lib/mutants.sh

# Inherited mutant settings (FIX120 review round 1, I1). CHECK_MUTANTS=0
# from the environment would turn every list off, so the scrub loop of the
# gate and of CI must unset it, MUTANTS_NESTED and MUT_ROOT with the
# CHECK_<NAME>_MUTANTS names: each loop is run as written, with those names
# set, and must leave none of them. MUTANTS_NESTED and MUT_ROOT must decide
# nothing in a check run outside the gate either: mutants_on stays true with
# them set, and check-workflow-pins, with its self-test made to fail, still
# fails with them set and with a .git/mutant-copy marker that names another
# tree.
cases=$(mktemp -d "${TMPDIR:-/tmp}/mutants-present.XXXXXX")
cases=$(CDPATH='' cd "${cases:?}" && pwd -P)
trap 'rm -rf "${cases:?}"' EXIT
trap 'exit 130' HUP INT TERM
for s in scripts/test.sh scripts/ci-checks.sh; do
	awk 'on == 0 && /^while IFS= read -r [a-z_]+; do$/ { on = 1 }
		on { print; if (/^[a-z_]+$/) exit }' "$s" > "${cases:?}/scrub.sh"
	if ! grep -q 'unset "' "${cases:?}/scrub.sh" || ! grep -Fxq '$(set)' "${cases:?}/scrub.sh"; then
		echo "$me: $s has no scrub loop of the expected shape"
		fail=1
		continue
	fi
	echo env >> "${cases:?}/scrub.sh"
	left=$(env CHECK_MUTANTS=0 MUTANTS_NESTED=1 MUT_ROOT=/nonexistent CHECK_ZZ_MUTANTS=0 ZZ_KEEP=1 \
		sh "${cases:?}/scrub.sh" 2>&1) || { echo "$me: the scrub loop of $s failed"; fail=1; continue; }
	printf '%s\n' "$left" | grep -q '^ZZ_KEEP=1$' || { echo "$me: the scrub loop of $s printed no environment"; fail=1; }
	for n in CHECK_MUTANTS MUTANTS_NESTED MUT_ROOT CHECK_ZZ_MUTANTS; do
		if printf '%s\n' "$left" | grep -q "^$n="; then
			echo "$me: the scrub loop of $s kept an inherited $n"
			fail=1
		fi
	done
done
if ! (cd "${cases:?}" && env -u CHECK_MUTANTS MUTANTS_NESTED=1 MUT_ROOT=/nonexistent \
	sh -c '. "$1"/tests/lib/mutants.sh && mutants_on' sh "$OLDPWD"); then
	echo "$me: mutants_on is false with an inherited MUTANTS_NESTED or MUT_ROOT"
	fail=1
fi
mkdir "${cases:?}/wp"
if (MUT_PATHS=".github tests/lib tests/check-workflow-pins.sh" && mutant_tree "${cases:?}/wp") &&
	awk '/^if \[ "\$mode" = selftest \]; then$/ { print "selftest() { return 1; }" } { print }' \
		tests/check-workflow-pins.sh > "${cases:?}/wp/tests/check-workflow-pins.sh" &&
	grep -q '^selftest() { return 1; }$' "${cases:?}/wp/tests/check-workflow-pins.sh" &&
	git init -q "${cases:?}/wp" && printf '%s\n' /nonexistent > "${cases:?}/wp/.git/mutant-copy"; then
	rc=0
	out=$(cd "${cases:?}/wp" && env CHECK_MUTANTS=0 MUTANTS_NESTED=1 MUT_ROOT="$OLDPWD" \
		./tests/check-workflow-pins.sh 2>&1) || rc=$?
	if [ "$rc" -eq 0 ] || ! printf '%s\n' "$out" | grep -q 'the self-test failed'; then
		echo "$me: check-workflow-pins skipped its self-test with an inherited MUTANTS_NESTED or MUT_ROOT"
		fail=1
	fi
else
	echo "$me: the copy for the check-workflow-pins case could not be built"
	fail=1
fi

# Declared mutants (FIX120): the refusals above, on a scratch copy.
if mutants_on; then
	MUT_PATHS="tests scripts/test.sh scripts/ci-checks.sh .github"
	export MUT_PATHS
	mutant_run check-mutants-present.sh 'the gate scrub loop without CHECK_MUTANTS' scripts/test.sh \
		'sed:s/ | CHECK_MUTANTS | / | /' 'the scrub loop of scripts/test.sh kept an inherited CHECK_MUTANTS' || fail=1
	mutant_run check-mutants-present.sh 'the CI scrub loop without MUTANTS_NESTED' scripts/ci-checks.sh \
		'sed:s/ | MUTANTS_NESTED | / | /' 'the scrub loop of scripts/ci-checks.sh kept an inherited MUTANTS_NESTED' || fail=1
	mutant_run check-mutants-present.sh 'mutants_on reads MUTANTS_NESTED again' tests/lib/mutants.sh \
		'sed:s/! mutant_copy \&\&/[ -z "${MUTANTS_NESTED:-}" ] \&\& ! mutant_copy \&\&/' \
		'mutants_on is false with an inherited MUTANTS_NESTED' || fail=1
	mutant_run check-mutants-present.sh 'check-workflow-pins skips its self-test on MUTANTS_NESTED' tests/check-workflow-pins.sh \
		'sed:s/^mutant_copy || ( selftest )/[ -n "${MUTANTS_NESTED:-}" ] || ( selftest )/' \
		'check-workflow-pins skipped its self-test with an inherited' || fail=1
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
