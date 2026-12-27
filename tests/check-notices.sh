#!/bin/sh
# Invariant: the copyright notices that came with the code are as they were
# at the fork point, and this fork's own line is only in files it wrote
# (TASK392).
#
# tests/baselines/inherited-notices.txt holds, from the commit the fork
# started at, every file of src/, stuff/ and the Makefile ("file<TAB>path")
# and every line of them that is a notice ("notice<TAB>path<TAB>line"). So
# the check needs no history; where the commit is there, the list is compared
# with it too.
#  - An inherited file that is still here has the same notice lines, each as
#    often as it had it, and no other.
#  - "Copyright (C) 2026 Portmanbeau Quake II contributors" is in no
#    inherited file and not in third_party/, and nothing carries the line it
#    replaced.
#  - FORK.md names the commit.
#
# What it cannot see: a notice in an inherited file that was removed whole or
# renamed, and text that a new file took from an inherited one without its
# notice. LICENSE has tests/check-license-entries.sh.
#
# Mutants, in a copy: a notice removed, a year changed, a name added to an
# inherited file, this fork's line in one, the old line in a new file, another
# commit in FORK.md.
#
# Usage: tests/check-notices.sh [--print]
#   --print: the list from the commit
#   (git fetch --depth=1 origin 9dbf699273e2546f3ad14cff3dee6a51a518cd2a if it is missing).
set -eu
export LC_ALL=C
cd "$(dirname "$0")/.."

base=9dbf699273e2546f3ad14cff3dee6a51a518cd2a
list=tests/baselines/inherited-notices.txt
re='copyright|\(c\) *[12][0-9]{3}|public domain'
tab=$(printf '\t')
own='Copyright (C) 2026 Portmanbeau Quake II contributors'
old='Copyright (C) 2026 Yamagi Quake II contributors'

print() {
	echo "# Files and notices at the fork point: tests/check-notices.sh --print"
	echo "# id: $base"
	git ls-tree -r --name-only $base -- src stuff Makefile | sed "s/^/file$tab/"
	git grep -IiE "$re" $base -- src stuff Makefile | sed -E "s/^$base:([^:]*):/notice$tab\\1$tab/" | sort
}
if [ "${1:-}" = --print ]; then
	print
	exit
fi

tmp=$(mktemp -d "${TMPDIR:-/tmp}/check-notices.XXXXXX")
_ok=0
trap '_rc=$?; rm -rf "${tmp:?}"; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT

# notices DIR: the assertions on the tree in DIR; prints each cause
notices() {
	n_rc=0
	sed -n "s/^file$tab//p" $list | while IFS= read -r f; do
		[ ! -f "$1/$f" ] || printf '%s\n' "$f"
	done > "${tmp:?}/here"
	[ -s "${tmp:?}/here" ] || { echo "none of the inherited files is here"; return 1; }
	awk -F "$tab" 'NR == FNR { here[$0]; next } $1 == "notice" && $2 in here { sub(/^notice\t/, ""); print }' \
		"${tmp:?}/here" $list | sort > "${tmp:?}/want"
	(cd "$1" && tr '\n' '\0' < "${tmp:?}/here" | xargs -0 grep -HIiE -- "$re" /dev/null) |
		sed -E "s/^([^:]*):/\\1$tab/" | sort > "${tmp:?}/got"
	if ! cmp -s "${tmp:?}/want" "${tmp:?}/got"; then
		echo "an inherited notice is not as it was (< at the fork point, > now):"
		diff "${tmp:?}/want" "${tmp:?}/got" | grep '^[<>]' | head -n 5
		n_rc=1
	fi
	(cd "$1" && grep -rIlF -- "$own" src stuff tests scripts third_party Makefile) | sort > "${tmp:?}/own" || true
	# the check's own text and the list's
	n_wrong=$( { sort "${tmp:?}/here" | comm -12 - "${tmp:?}/own"; grep '^third_party/' "${tmp:?}/own" || true; } | head -n 3)
	[ -z "$n_wrong" ] || { echo "this fork's line is in a file it did not write: $n_wrong"; n_rc=1; }
	[ "$(wc -l < "${tmp:?}/own")" -gt 100 ] || { echo "only $(wc -l < "${tmp:?}/own") files have this fork's line"; n_rc=1; }
	n_wrong=$(cd "$1" && grep -rIlF -- "$old" src stuff tests scripts Makefile | grep -v '^tests/check-notices\.sh$' | head -n 3)
	[ -z "$n_wrong" ] || { echo "the old line is in $n_wrong"; n_rc=1; }
	grep -F "$base" "$1/FORK.md" > /dev/null || { echo "FORK.md does not name $base"; n_rc=1; }
	return $n_rc
}

fail=0
bad() { echo "check-notices: $*"; fail=1; }

grep -qx "# id: $base" $list || bad "$list is not of $base"
if git cat-file -e "$base^{commit}" 2> /dev/null; then
	print > "${tmp:?}/print"
	cmp -s "${tmp:?}/print" $list || bad "$list is not what the commit holds (tests/check-notices.sh --print)"
fi
out=$(notices .) || bad "$out"

mkdir "$tmp/tree"
cp -R src stuff tests scripts Makefile FORK.md "$tmp/tree/"
mkdir "$tmp/tree/third_party"
mutant() { # file, sed script, text of the refusal
	sed "$2" "$1" > "${tmp:?}/tree/$1"
	! cmp -s "$1" "${tmp:?}/tree/$1" || bad "the mutant '$2' changes nothing in $1"
	if out=$(notices "${tmp:?}/tree"); then
		bad "the mutant '$2' of $1 is accepted"
	else
		case $out in *"$3"*) ;; *) bad "the mutant '$2' of $1 is refused, but not for \"$3\": $out" ;; esac
	fi
	cp "$1" "${tmp:?}/tree/$1"
}
[ $fail != 0 ] || out=$(notices "$tmp/tree") || bad "the copy is refused: $out"
inherited='an inherited notice is not as it was'
mutant src/common/frame.c '/Copyright (C) 1997-2001/d' "$inherited"
mutant src/client/vid/glimp_sdl3.c 's/(C) 2010 Yamagi/(C) 2011 Yamagi/' "$inherited"
mutant src/common/shared/rand.c 's/^ \* and modified by.*/& Copyright 2026 somebody/' "$inherited"
mutant src/common/zone.c "2s/.*/&\\
 * $own/" "this fork's line is in a file it did not write"
mutant tests/unit/test.h "s/$own/$old/" 'the old line is in'
mutant FORK.md "s/$base/another/" 'FORK.md does not name'

_ok=1
exit $fail
