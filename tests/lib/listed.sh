# tests/lib/listed.sh -- a check that runs on the files that tests/ci-map.txt
# lists for it, and on no other (PERF20, docs/runbook/PERF20.md). Sourced by
# tests/check-release-mac.sh and tests/check-mac-download.sh, bash.

# listed <check> <folder>: makes <folder> with a copy of each file that a
# "harness <check>" or a "full" line of the map names. The check then works in
# that folder. So a file that it reads and the map does not name is missing
# there, and the check is red. A line that names no file is an error too.
listed()
{
	local kind a b f _
	mkdir "$2" || return 1
	while read -r kind a b _; do
		case $kind:$a in
		harness:"$1") ;;
		full:*) b=$a ;;
		*) continue ;;
		esac
		for f in $b; do
			mkdir -p "$2/$(dirname "$f")" && cp "$f" "$2/$f" ||
				{ echo "$1: tests/ci-map.txt lists $f for this check, and it cannot be copied" >&2; return 1; }
		done
	done < tests/ci-map.txt
	for f in "tests/$1" tests/lib/listed.sh; do
		[ -f "$2/$f" ] || { echo "$1: tests/ci-map.txt has no line \"harness $1 $f\"" >&2; return 1; }
	done
	# no check that uses this reads the Makefile
	[ ! -e "$2/Makefile" ] || { echo "$1: the copy holds a file that the map does not list" >&2; return 1; }
}
