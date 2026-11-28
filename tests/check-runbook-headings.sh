#!/bin/sh
# Invariant: no runbook under docs/runbook/ holds the same "## " heading twice.
#
# A heading line is compared exactly after trailing spaces and tabs are
# trimmed. Lines between ``` fences do not count, and "### " and deeper
# headings are not covered. A failure line names the file and the heading.
#
# Self-cases, in a scratch directory: a file with a repeated heading is
# refused (named by file and heading); a heading that repeats only inside a
# fenced block, a repeated "### " heading and distinct headings are accepted.
# Two mutants of this script are made by text replacement: one drops the
# duplicate test and one stops ignoring fenced blocks. Each target must be
# found exactly once, and each mutant must be refused by its own self-case
# line.
#
# Usage: tests/check-runbook-headings.sh [--no-selftest] [--dir DIR]
set -eu
CDPATH='' cd "$(dirname "$0")/.."
export LC_ALL=C
me=check-runbook-headings

selftest=1
dir=docs/runbook
while [ $# -gt 0 ]; do
	case $1 in
	--no-selftest) selftest=0 ;;
	--dir)
		dir=$2
		shift
		;;
	*)
		echo "$me: unknown argument $1"
		exit 2
		;;
	esac
	shift
done

tmp=$(mktemp -d "${TMPDIR:-/tmp}/runbookheadings.XXXXXX")
tmp=$(CDPATH='' cd "${tmp:?}" && pwd -P)
trap 'rm -rf "${tmp:?}"' EXIT

fail=0
for f in "$dir"/*.md; do
	[ -f "$f" ] || continue
	awk -v f="$f" '
		/^```/ { fence = !fence; next }
		fence { next }
		/^## / {
			h = $0
			sub(/[ \t]+$/, "", h)
			if (seen[h]++) print f ": duplicated heading: " h
		}
	' "$f" > "${tmp:?}/scan"
	if [ -s "${tmp:?}/scan" ]; then
		sed "s/^/$me: /" "${tmp:?}/scan"
		fail=1
	fi
done

if [ "$selftest" -eq 1 ]; then
	self=$0
	fx=${tmp:?}/fx
	run=${tmp:?}/run
	mkdir -p "$fx" "$run"
	printf '# A\n\n## One\n\ntext\n\n## One  \n' > "$fx/dup.md"
	printf '# B\n\n## One\n\n```\n## One\n## One\n```\n\n### Two\n\n### Two\n\n## Other\n' > "$fx/ok.md"
	# Fenced with tildes, with 4 backticks around a 3-backtick line, and
	# with 3 spaces of indent: none of them counts.
	printf '~~~\n## One\n## One\n~~~\n\n````\n```\n## One\n## One\n````\n\n   ```\n## One\n   ```\n\n## One\n' >> "$fx/ok.md"
	# One real repeat after a 4-backtick block holding a 3-backtick line.
	printf '## A\n\n````\n```\n````\n\n## A\n' > "$fx/longfence.md"
	# A repeat that differs only by a carriage return.
	printf '## A\r\n\ntext\n\n## A\n' > "$fx/crlf.md"
	# A fence that never closes.
	printf '## A\n\n```\ntext\n' > "$fx/unclosed.md"
	# Closing hashes are not part of the heading.
	printf '## A\n\n## A ##\n' > "$fx/hashes.md"

	# refused FIXTURE CASE PATTERN: the fixture must be refused, with PATTERN in the output.
	refused()
	{
		rm -f "${run:?}"/*.md
		cp "$fx/$1.md" "${run:?}/"
		_o=$(sh "$script" --no-selftest --dir "${run:?}" 2>&1) || true
		case $_o in
		*"$3"*) ;;
		*) echo "case $2: $1.md was not refused as expected" ;;
		esac
	}

	# suite SCRIPT: the self-case failures of SCRIPT, one line each.
	suite()
	{
		script=$1
		refused dup dup-refused "dup.md: duplicated heading: ## One"
		refused longfence longfence-refused "longfence.md: duplicated heading: ## A"
		refused crlf crlf-refused "crlf.md: duplicated heading: ## A"
		refused unclosed unclosed-refused "unclosed.md: unclosed fence"
		refused hashes hashes-refused "hashes.md: duplicated heading: ## A"
		rm -f "${run:?}"/*.md
		cp "$fx/ok.md" "${run:?}/"
		if ! _o=$(sh "$script" --no-selftest --dir "${run:?}" 2>&1); then
			echo "case ok-accepted: fenced, ### and distinct headings were refused"
		fi
	}

	suite "$self" > "${tmp:?}/base.out"
	if [ -s "${tmp:?}/base.out" ]; then
		sed "s/^/$me: /" "${tmp:?}/base.out"
		fail=1
	fi

	# mutant NAME FROM TO CASE: FROM is replaced by TO in a copy of this
	# script; the copy must be refused by CASE.
	mutant()
	{
		_c=$(grep -c -F -- "$2" "$self" || true)
		if [ "$_c" -ne 1 ]; then
			echo "$me: mutant $1: target found $_c times, want 1"
			fail=1
			return
		fi
		awk -v from="$2" -v to="$3" '
			{ i = index($0, from); if (i) $0 = substr($0, 1, i - 1) to substr($0, i + length(from)) }
			{ print }' "$self" > "${tmp:?}/m-$1.sh"
		suite "${tmp:?}/m-$1.sh" > "${tmp:?}/m-$1.out"
		if ! grep -q -F -- "case $4" "${tmp:?}/m-$1.out"; then
			echo "$me: mutant $1 was not refused by case $4"
			fail=1
		fi
	}
	# The targets are built in two parts so that they do not appear whole
	# in this script's own text.
	t1='if (seen[h]'
	t1="$t1++)"
	t2='/^'
	t2="$t2\`\`\`/ { fence = !fence; next }"
	mutant no-dup-test "$t1" 'if (0)' dup-refused
	mutant no-fence "$t2" '/^NOFENCE/ { next }' ok-accepted
fi

[ "$fail" -eq 0 ] && echo "$me: ok"
exit "$fail"
