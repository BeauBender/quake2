#!/bin/sh
# Invariant: the docs name no bench variable or function, and no lock exit
# code, that the scripts do not define (TASK313, docs/runbook/TASK313.md).
#
# Rule 1. docs/plans/*.md, docs/README.md and doc/085_unittests.md name no
# BENCH_* variable and no bench_* function that nothing under scripts/
# defines. A line that says the name is gone, removed or superseded
# (those words, any case) is exempt.
#   - A variable is defined when its name appears anywhere under scripts/
#     (assigned, defaulted as ${BENCH_X:-...}, exported or read). A name
#     ending in "_" (BENCH_LOCK_*) is a prefix: one definition that
#     starts with it is enough.
#   - A function is defined when scripts/ holds a shell definition
#     "bench_x() {" at the start of a line.
#     A lowercase name that scripts/ writes as a quoted key (\"bench_lock\":,
#     a JSON field of the gate's record) is also accepted: it is a record
#     field, not a function, and the docs name it with the same shape.
# Rule 2. The lock's exit codes from the grant, 69 70 75 78 125, are in all
# three of the exit-status passages (doc/085_unittests.md "lock run exits
# with the command's own status", the scripts/bench/bench.sh header, the
# scripts/bench/core/lock.sh header), each with its meaning word near it;
# a code of 64 to 125 that the passage lists and this table lacks fails too.
#
# What it cannot see: a name built at run time ("BENCH_$x"), a name used in
# a code span but not in the form BENCH_UPPER or bench_lower, a variable
# that scripts/ only mentions in a comment (counted as defined), a name
# defined only outside scripts/, a doc outside the three sets, a code
# outside 64..125 (0 1 2 3 127 130 143 differ by passage on purpose), and a
# meaning changed without changing the keyword.
#
# Usage: tests/check-doc-names.sh
# Test hooks: DOCNAMES_ROOT (the tree to read, default: this repository).
set -eu
LC_ALL=C
export LC_ALL
cd "${DOCNAMES_ROOT:-$(dirname "$0")/..}"

fail=0
bad() { echo "check-doc-names: $*"; fail=1; }

tmp=$(mktemp -d "${TMPDIR:-/tmp}/docnames.XXXXXX")
trap 'rm -rf "${tmp:?}"' EXIT

# ---- Rule 1
grep -rhoE 'BENCH_[A-Z0-9_]+' scripts | sort -u > "$tmp/vars"
grep -rhoE '^bench_[a-z0-9_]+\(\)' scripts | sed 's/()$//' | sort -u > "$tmp/funcs"
grep -rhoE '\\?"bench_[a-z0-9_]+\\?":' scripts | tr -d '\\":' | sort -u >> "$tmp/funcs"

docs=$(ls docs/plans/*.md docs/README.md doc/085_unittests.md 2>/dev/null)
for f in $docs; do
	grep -nE 'BENCH_[A-Z0-9_]+|bench_[a-z0-9_]+' "$f" |
		grep -viE '\b(gone|removed|superseded)\b' |
		while IFS= read -r l; do
			n=${l%%:*}
			printf '%s\n' "${l#*:}" | grep -oE 'BENCH_[A-Z0-9_]+|bench_[a-z0-9_]+' | sort -u |
				while IFS= read -r w; do printf '%s\t%s\t%s\n' "$f" "$n" "$w"; done
		done
done > "$tmp/names" || true

while IFS='	' read -r f n w; do
	case $w in
	BENCH_*)
		case $w in
		*_) grep -q "^$w" "$tmp/vars" && continue ;;
		*) grep -qx "$w" "$tmp/vars" && continue ;;
		esac ;;
	*)
		case $w in
		*_) grep -q "^$w" "$tmp/funcs" && continue ;;
		*) grep -qx "$w" "$tmp/funcs" && continue ;;
		esac ;;
	esac
	bad "$f:$n names $w, which nothing under scripts/ defines (say it is gone or superseded on that line, or fix the name)"
done < "$tmp/names"

# ---- Rule 2
# passage <file> <start-regex> <end-regex> <strip-comment>: the lines from
# the first start match through the next end match, one line of text.
passage() {
	awk -v s="$2" -v e="$3" -v c="$4" '
		!on && $0 ~ s { on = 1 }
		on { l = $0; if (c) sub(/^# ?/, "", l); t = t " " l; if ($0 ~ e) exit }
		END { gsub(/[ \t]+/, " ", t); print t }' "$1"
}
passage doc/085_unittests.md 'exits with the command.s own status, except' 'count the state records' 0 > "$tmp/p-doc"
passage scripts/bench/bench.sh 'Exit status:' 'with its own status' 1 > "$tmp/p-bench"
passage scripts/bench/core/lock.sh "Its status is the lock shell" 'which pass through' 1 > "$tmp/p-lock"

# code:keyword table
for p in doc bench lock; do
	if ! [ -s "$tmp/p-$p" ] || [ "$(wc -c < "$tmp/p-$p")" -lt 40 ]; then
		bad "the exit-code passage of the $p list was not found (an anchor phrase changed; fix tests/check-doc-names.sh)"
		continue
	fi
	text=$(cat "$tmp/p-$p")
	for ck in 69:nested 70:state 75:wait 78:BENCH_LOCK_CPU 125:supervisor; do
		code=${ck%%:*}; kw=${ck#*:}
		# the text from the code to the next code of the table (or 100 bytes)
		seg=$(printf '%s\n' "$text" | awk -v c="$code" '
			{ i = match($0, "(^|[^0-9])" c "([^0-9]|$)")
			  if (!i) exit
			  r = substr($0, i + 1)
			  sub(/^[^0-9]*/, "", r)
			  r = substr(r, length(c) + 1, 100)
			  if (match(r, /(^| )(69|70|75|78|125) /)) r = substr(r, 1, RSTART)
			  print r }')
		if [ -z "$seg" ]; then
			bad "the $p list does not list exit code $code ($kw)"
		else
			case $seg in *"$kw"*) ;; *) bad "the $p list gives exit code $code a different meaning (no \"$kw\" after it: $seg)" ;; esac
		fi
	done
	for n in $(printf '%s\n' "$text" | grep -oE '(^|[^0-9])[0-9]{2,3}([^0-9]|$)' | tr -cd '0-9\n' | sort -u); do
		[ "$n" -ge 64 ] && [ "$n" -le 125 ] || continue
		case $n in 69|70|75|78|125) ;; *) bad "the $p list names exit code $n, which the others do not" ;; esac
	done
done

[ "$fail" -eq 0 ] || exit 1
echo "check-doc-names: ok"
