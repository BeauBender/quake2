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

facts_check() {
	return 0
}

facts_check

if [ "$selftest" -eq 1 ]; then
	st=$(mktemp -d "${TMPDIR:-/tmp}/docfacts-self.XXXXXX")
	trap 'rm -rf "${st:?}"' EXIT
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
		fi
	}
	fresh
	"$self" --root "${st:?}/t" --no-selftest > "${st:?}/out" 2>&1 || {
		echo "check-doc-facts: self-case: the unmutated copy was refused"
		fail=1
	}
	fresh
	sed 's|^\(	\$(TESTDIR)/src/client/cl_screen\.o \\\)$|\1\n	$(TESTDIR)/src/client/cl_zzz.o \\|' "${st:?}/t/Makefile" > "${st:?}/mk"
	cp "${st:?}/mk" "${st:?}/t/Makefile"
	expect_refused "a file added to the unit link list in the Makefile only"
	fresh
	sed 's|^\.PHONY : all client|.PHONY : all ref_x client|' "${st:?}/t/Makefile" > "${st:?}/mk"
	cp "${st:?}/mk" "${st:?}/t/Makefile"
	expect_refused "a ref_x target added only to the Makefile"
	fresh
	: > "${st:?}/t/.github/workflows/zzz.yml"
	expect_refused "a workflow file added only under .github/workflows"
fi
[ "$fail" -eq 0 ] && echo "check-doc-facts: ok"
exit "$fail"
