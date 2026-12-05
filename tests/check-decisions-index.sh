#!/bin/sh
# Invariant: docs/decisions/README.md has a row for every decision file, and
# every row's link target exists (AR-11, TASK290).
#
# A decision is docs/decisions/NNNN-*.md. Its row in the table of README.md
# starts "| [NNNN](NNNN-*.md) |". Adding a file without its row, a row with no
# file, a row whose link names another file than its number's, or a number
# twice, is refused.
#
# Usage: tests/check-decisions-index.sh [ROOT]
#   ROOT is the tree to check (default: this checkout); the mutants below run
#   the check on throwaway copies.
# Set CHECK_DECISIONS_INDEX_MUTANTS=0 to skip the mutants.
set -eu
export LC_ALL=C
here=$(cd "$(dirname "$0")/.." && pwd)

# check_tree ROOT: print every problem, return 1 if any.
check_tree()
{
	dir=$1/docs/decisions
	readme=$dir/README.md
	bad=0
	if [ ! -f "$readme" ]; then
		echo "check-decisions-index: $readme is missing"
		return 1
	fi
	rows=$(sed -n 's/^| \[\([0-9][0-9][0-9][0-9]\)\](\([^)]*\)) |.*/\1 \2/p' "$readme")
	for f in "$dir"/[0-9][0-9][0-9][0-9]-*.md; do
		[ -e "$f" ] || continue
		name=${f##*/}
		num=${name%%-*}
		if ! printf '%s\n' "$rows" | grep -qx "$num $name"; then
			echo "check-decisions-index: $name has no row \"[$num]($name)\" in docs/decisions/README.md"
			bad=1
		fi
	done
	nums=$(printf '%s\n' "$rows" | awk 'NF { print $1 }' | sort | uniq -d)
	for n in $nums; do
		echo "check-decisions-index: row $n appears more than once"
		bad=1
	done
	printf '%s\n' "$rows" | while read -r num target; do
		[ -n "$num" ] || continue
		if [ ! -f "$dir/$target" ]; then
			echo "check-decisions-index: row $num links $target, which does not exist"
			exit 1
		fi
		case $target in
		"$num"-*.md) ;;
		*)
			echo "check-decisions-index: row $num links $target, which is not a $num record"
			exit 1
			;;
		esac
	done || bad=1
	return $bad
}

if [ -n "${1:-}" ]; then
	check_tree "$1"
	exit $?
fi

if ! check_tree "$here"; then
	exit 1
fi
echo "check-decisions-index: ok"

[ "${CHECK_DECISIONS_INDEX_MUTANTS:-1}" = 0 ] && exit 0

tmp=$(mktemp -d "${TMPDIR:-/tmp}/decisions-index.XXXXXX")
trap 'rm -rf "${tmp:?}"' EXIT INT TERM

# mutant NAME SED-EXPR: copy the decisions, edit README.md, and require the
# check to refuse the copy.
mutant()
{
	m=${tmp:?}/$1
	mkdir -p "$m/docs/decisions"
	cp "$here"/docs/decisions/*.md "$m/docs/decisions/"
	sed "$2" "$here/docs/decisions/README.md" > "$m/docs/decisions/README.md"
	if check_tree "$m" > "$m/out" 2>&1; then
		echo "check-decisions-index: mutant $1 was NOT refused"
		exit 1
	fi
	if ! grep -qF -- "$3" "$m/out"; then
		echo "check-decisions-index: mutant $1 was refused for the wrong reason (wanted \"$3\"):"
		cat "$m/out"
		exit 1
	fi
	echo "check-decisions-index: mutant $1 refused: $(head -1 "$m/out")"
}

mutant row-removed '/^| \[0013\]/d' 'has no row'
mutant row-for-missing-file 's/^| \[0013\](0013-videotoolbox-in-the-client\.md)/| [0099](0099-no-such-record.md)/' 'has no row'
mutant wrong-file-name 's/(0013-videotoolbox-in-the-client\.md)/(0013-videotoolbox.md)/' 'has no row'
mutant duplicate-row 's/^\(| \[0012\].*\)$/\1\
\1/' 'appears more than once'
# The real 0013 row stays; one extra row is added, so only the target
# checks can refuse it.
mutant extra-row-missing-target '/^| \[0013\]/a\
| [0099](0099-missing.md) | an extra row |
' 'row 0099 links 0099-missing.md, which does not exist'
mutant extra-row-wrong-number '/^| \[0013\]/a\
| [0098](0012-metalfx-in-the-client.md) | an extra row |
' 'row 0098 links 0012-metalfx-in-the-client.md, which is not a 0098 record'
echo "check-decisions-index: mutants ok"
