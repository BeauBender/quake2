#!/bin/sh
# Invariant: no runbook under docs/runbook/ holds the same "## " heading twice.
#
# A heading line is compared after trailing spaces, tabs and carriage
# returns are trimmed and a closing run of hashes ("## A ##") is dropped.
# A fence opens on a line of 3 or more backticks or 3 or more tildes with up
# to 3 spaces of indent, and closes on a line of the same character with at
# least the same length; lines inside do not count. A fence still open at the
# end of a file is a failure. "### " and deeper headings are not covered. A
# failure line names the file and the heading (or the unclosed fence).
#
# Self-cases, in a scratch directory: a file with a repeated heading is
# refused (named by file and heading); a heading that repeats only inside a
# fenced block, a repeated "### " heading and distinct headings are accepted;
# a carriage-return repeat, a repeat after a 4-backtick block, an unclosed
# fence and a closing-hashes repeat are refused, and so is a directory with
# no runbook in it (or no directory): "no runbooks found in DIR".
# Mutants of this script are made by text replacement: the duplicate test,
# the fence, the carriage-return trim, the fence length, the
# unclosed-fence report and the empty-directory test each dropped. Each target must be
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
_ok=0
trap '_rc=$?; rm -rf "${tmp:?}"; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT

fail=0
count=0
for f in "$dir"/*.md; do
	[ -f "$f" ] || continue
	count=$((count + 1))
	awk -v f="$f" '
		{
			line = $0
			sub(/[ \t\r]+$/, "", line)
			match(line, /^ */)
			rest = substr(line, RLENGTH + 1)
			mk = ""
			if (RLENGTH <= 3 && (rest ~ /^```/ || rest ~ /^~~~/)) {
				mk = substr(rest, 1, 1)
				n = 0
				while (substr(rest, n + 1, 1) == mk) n++
			}
		}
		fence {
			if (mk == fc && n >= fl && length(rest) == n) fence = 0
			next
		}
		mk != "" { fence = 1; fc = mk; fl = n; next }
		line ~ /^## / {
			h = line
			sub(/[ \t]+#+$/, "", h)
			if (seen[h]++) print f ": duplicated heading: " h
		}
		END { if (fence) print f ": unclosed fence" }
	' "$f" > "${tmp:?}/scan"
	if [ -s "${tmp:?}/scan" ]; then
		sed "s/^/$me: /" "${tmp:?}/scan"
		fail=1
	fi
done
if [ "$count" -eq 0 ]; then
	echo "$me: no runbooks found in $dir"
	fail=1
fi

if [ "$selftest" -eq 1 ]; then
	self=$0
	fx=${tmp:?}/fx
	run=${tmp:?}/run
	mkdir -p "$fx" "$run" "$fx/empty"
	printf '# A\n\n## One\n\ntext\n\n## One  \n' > "$fx/dup.md"
	printf '# B\n\n## One\n\n```\n## One\n## One\n```\n\n### Two\n\n### Two\n\n## Other\n' > "$fx/ok.md"
	# Fenced with tildes, with 4 backticks around a 3-backtick line, and
	# with 3 spaces of indent: none of them counts.
	printf '~~~\n## One\n## One\n~~~\n\n````\n```\n## One\n## One\n````\n\n   ```\n## One\n   ```\n\n## Three\n' >> "$fx/ok.md"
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
		_o=$(sh "$script" --no-selftest --dir "$fx/empty" 2>&1) || true
		case $_o in
		*"no runbooks found in $fx/empty"*) ;;
		*) echo "case empty-refused: a directory with no runbook was not refused" ;;
		esac
		_o=$(sh "$script" --no-selftest --dir "$fx/missing" 2>&1) || true
		case $_o in
		*"no runbooks found in $fx/missing"*) ;;
		*) echo "case missing-refused: a missing directory was not refused" ;;
		esac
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
	t2='mk != "" { fence'
	t2="$t2 = 1;"
	t3='"", line'
	t3="$t3)"
	t4='n >='
	t4="$t4 fl"
	t5='END { if'
	t5="$t5 (fence)"
	t6='if [ "$count"'
	t6="$t6 -eq 0 ]"
	mutant no-empty-check "$t6" 'if false' empty-refused
	mutant no-dup-test "$t1" 'if (0)' dup-refused
	mutant no-fence "$t2" 'mk != "" { fence = 0;' ok-accepted
	mutant no-cr-trim "$t3" '"", dline)' crlf-refused
	mutant no-fence-length "$t4" '1' longfence-refused
	mutant no-unclosed "$t5" 'END { if (0)' unclosed-refused
fi

[ "$fail" -eq 0 ] && echo "$me: ok"
_ok=1
exit "$fail"
