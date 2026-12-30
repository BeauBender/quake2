#!/bin/sh
# Invariant: the docs name no bench variable or function, and no lock exit
# code, that the scripts do not define (TASK313, docs/runbook/TASK313.md), they
# name every workflow (TASK263), README.md the oldest macOS (FIX545), and the
# texts for players the keys of a first start (TASK407).
#
# Rule 1. docs/plans/*.md, docs/README.md and doc/085_unittests.md name no
# BENCH_* variable and no bench_* function that nothing under scripts/
# defines. A name is exempt when its own clause says it is gone, removed
# or superseded (those words, any case). A clause is the text of a line
# between ";" and a sentence-ending "." (a dot followed by a space or the
# end of the line, so the dot of a file name does not end one): in
# "BENCH_A and BENCH_B; BENCH_C is removed." only BENCH_C is exempt.
#   - A variable is defined when its name appears anywhere under scripts/
#     (assigned, defaulted as ${BENCH_X:-...}, exported or read). A name
#     ending in "_" (BENCH_LOCK_*) is a prefix: one definition that
#     starts with it is enough.
#   - A function is defined when scripts/ holds a shell definition
#     "bench_x() {" at the start of a line.
#     A lowercase name that scripts/ writes as a quoted key (\"bench_lock\":,
#     a JSON field of the gate's record) is also accepted: it is a record
#     field, not a function, and the docs name it with the same shape.
# Rule 2. The lock's exit codes, 69 70 74 75 78 125, are in all
# three of the exit-status passages (doc/085_unittests.md "lock run exits
# with the command's own status", the scripts/bench/bench.sh header, the
# scripts/bench/core/lock.sh header), each with its meaning word near it;
# a code of 64 to 125 that the passage lists and this table lacks fails too.
# Rule 3. The table of docs/README.md has a row for every workflow file, which
# starts with "| `<file name>` | ". What the row says is not compared.
# Rule 4. README.md says "macOS N or later", where N is MACOS_MIN of the
# Makefile, "14" for 14.0. A change of README.md alone runs this check.
# Rule 5. README.md, the read-me of the disk image (scripts/release-mac.sh) and
# doc/010_index.md have the sentence on the keys that walk, shoot and jump, made
# here from the two tables of src/client/input/keypreset.c. Another sentence
# beside it that says something else is not seen.
#
# What it cannot see: a name built at run time ("BENCH_$x"), a name used in
# a code span but not in the form BENCH_UPPER or bench_lower, a variable
# that scripts/ only mentions in a comment (counted as defined), a name
# defined only outside scripts/, a doc outside the three sets, a code
# outside 64..125 (0 1 2 3 127 130 143 differ by passage on purpose), and a
# meaning changed without changing the keyword. About clauses: "e.g. " before
# the keyword splits the clause (a name before it is not exempted by a
# keyword after it, the safe side: reword the doc); a keyword inside a file
# name (removed.sh) exempts its clause; negation ("not removed") is not read.
#
# Self-cases: unless DOCNAMES_NOSELF is set, the check ends by running
# itself on a scratch copy of the tree with one mutation at a time (a
# stale name, a name exempted by its own clause or not by a neighbour's, a
# missing exit code, a changed meaning, a workflow without its row) and fails
# if a rule did not fire, or fired on a line it must pass. "must fail and
# passed" can also mean that the sed anchor of a self-case no longer matches the
# text it edits (a header of bench.sh was reworded): then fix the self-case.
#
# The self-cases never write through a link: the copy dereferences links, and
# every write replaces the copy's file with a new regular file. A self-case
# runs the check on a tree whose docs/README.md is a symlink to a scratch
# file and fails if that file changes.
#
# Usage: tests/check-doc-names.sh
# Test hooks: DOCNAMES_ROOT (the tree to read, default: this repository),
# DOCNAMES_NOLINK (skip the symlink self-case, set by its own inner run),
# DOCNAMES_NOSELF (skip the self-cases).
set -eu
LC_ALL=C
export LC_ALL
self=$(cd "$(dirname "$0")" && pwd)/$(basename "$0")
cd "${DOCNAMES_ROOT:-$(dirname "$0")/..}"

fail=0
bad() { echo "check-doc-names: $*"; fail=1; }

tmp=$(mktemp -d "${TMPDIR:-/tmp}/docnames.XXXXXX")
_ok=0
trap '_rc=$?; rm -rf "${tmp:?}"; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT

# ---- Rule 1
grep -rhoE 'BENCH_[A-Z0-9_]+' scripts | sort -u > "$tmp/vars"
grep -rhoE '^bench_[a-z0-9_]+\(\)' scripts | sed 's/()$//' | sort -u > "$tmp/funcs"
grep -rhoE '\\?"bench_[a-z0-9_]+\\?":' scripts | tr -d '\\":' | sort -u >> "$tmp/funcs"

# The doc list is a glob, never word-split; a doc that cannot be read (a
# dangling link, a directory, a missing file) fails the check by name, and so
# does an awk that fails, so no read error ends the check with status 0.
: > "$tmp/raw"
for f in docs/plans/*.md docs/README.md doc/085_unittests.md; do
	if ! [ -f "$f" ] || ! [ -r "$f" ]; then
		bad "cannot read $f (missing, not a regular file or unreadable)"
		continue
	fi
	awk -v f="$f" '
		/BENCH_[A-Z0-9_]+|bench_[a-z0-9_]+/ {
			l = $0
			gsub(/;|\.( |$)/, "\n", l)
			m = split(l, cl, "\n")
			for (i = 1; i <= m; i++) {
				c = cl[i]
				if (tolower(c) ~ /(^|[^a-z0-9_])(gone|removed|superseded)([^a-z0-9_]|$)/) continue
				while (match(c, /BENCH_[A-Z0-9_]+|bench_[a-z0-9_]+/)) {
					printf "%s\t%d\t%s\n", f, NR, substr(c, RSTART, RLENGTH)
					c = substr(c, RSTART + RLENGTH)
				}
			}
		}' "$f" >> "$tmp/raw" || bad "cannot scan $f (awk failed)"
done
sort -u "$tmp/raw" > "$tmp/names"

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
	bad "$f:$n names $w, which nothing under scripts/ defines (say it is gone or superseded in its clause, or fix the name)"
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
	for ck in 69:nested 70:state 74:stopped 75:wait 78:BENCH_LOCK_CPU 125:supervisor; do
		code=${ck%%:*}; kw=${ck#*:}
		# the text from the code to the next code of the table (or 100 bytes)
		seg=$(printf '%s\n' "$text" | awk -v c="$code" '
			{ i = match($0, "(^|[^0-9])" c "([^0-9]|$)")
			  if (!i) exit
			  r = substr($0, i + 1)
			  sub(/^[^0-9]*/, "", r)
			  r = substr(r, length(c) + 1, 100)
			  if (match(r, /(^| )(69|70|74|75|78|125) /)) r = substr(r, 1, RSTART)
			  print r }')
		if [ -z "$seg" ]; then
			bad "the $p list does not list exit code $code ($kw)"
		else
			case $seg in *"$kw"*) ;; *) bad "the $p list gives exit code $code a different meaning (no \"$kw\" after it: $seg)" ;; esac
		fi
	done
	for n in $(printf '%s\n' "$text" | grep -oE '(^|[^0-9])[0-9]{2,3}([^0-9]|$)' | tr -cd '0-9\n' | sort -u); do
		[ "$n" -ge 64 ] && [ "$n" -le 125 ] || continue
		case $n in 69|70|74|75|78|125) ;; *) bad "the $p list names exit code $n, which the others do not" ;; esac
	done
done

# ---- Rule 3
for f in .github/workflows/*.y*ml; do
	grep -qF "| \`${f##*/}\` | " docs/README.md || bad "docs/README.md has no row for $f"
done

# ---- Rule 4
least=$(sed -n 's/^MACOS_MIN ?= //p' Makefile)
[ -n "$least" ] && grep -qF "macOS ${least%.0} or later" README.md || bad "README.md does not name the Makefile's oldest macOS, '$least'"

# ---- Rule 5
# key LAYOUT COMMAND: the key of that row, as a text for players calls it
key() {
	awk -v from="^static const struct row $1_rows" -v cmd=", \"$2\" }" '
		BEGIN { name["K_MOUSE1"] = "its left button"; name["K_SPACE"] = "Space"; name["K_UPARROW"] = "the arrow keys" }
		$0 ~ from { on = 1 }
		on && /^};/ { exit }
		on && index($0, cmd) {
			k = substr($0, 1, index($0, cmd) - 1)
			sub(/^.*{ /, "", k)
			gsub(/\047/, "", k)
			print (k in name) ? name[k] : toupper(k)
			exit
		}' src/client/input/keypreset.c
}
# says FILE SENTENCE: it has the sentence, wherever its lines end
says() {
	case $(tr '\n\t' '  ' < "$1" | tr -s ' ') in *"$2"*) ;; *) bad "$1 does not say the keys of src/client/input/keypreset.c: \"$2\"" ;; esac
}
walk="$(key wasd +forward), $(key wasd +moveleft), $(key wasd +back) and $(key wasd +moveright) walk"
for f in README.md scripts/release-mac.sh; do
	says "$f" "$walk, the mouse looks around, $(key wasd +attack) shoots, and $(key wasd +moveup) jumps. The game of 1997 walked with $(key classic +forward)."
done
says doc/010_index.md "$walk and the mouse looks around. For $(key classic +forward) of 1997 choose"

# ---- Self-cases: each mutation of a scratch copy must give the verdict named.
if [ -z "${DOCNAMES_NOSELF:-}" ]; then
	root=$(pwd)
	mkdir "$tmp/copy"
	mkdir "$tmp/copy/docs" "$tmp/copy/doc" "$tmp/copy/.github"
	mkdir -p "$tmp/copy/src/client/input"
	cp -RL scripts "$tmp/copy/"
	cp -RL .github/workflows "$tmp/copy/.github/"
	cp -RL docs/plans docs/README.md "$tmp/copy/docs/"
	cp -L doc/085_unittests.md doc/010_index.md "$tmp/copy/doc/"
	cp -L src/client/input/keypreset.c "$tmp/copy/src/client/input/"
	cp -L Makefile README.md "$tmp/copy/"
	# selfcase <ok|fail> <label> <file> <sed-expr|-> <text|-> <words in the output>:
	# edit the file of the copy (append the text when the sed expression is
	# "-"), run the check on the copy, restore the file.
	selfcase() {
		want=$1; label=$2; file=$3; pat=$4; edit=$5; shift 5
		# every write is to a new regular file, never through a link
		if [ "$pat" = - ]; then
			cat "$tmp/copy/$file" > "$tmp/edit"; printf '%s\n' "$edit" >> "$tmp/edit"
		else sed "$pat" "$tmp/copy/$file" > "$tmp/edit"; fi
		rm -f "$tmp/copy/$file"; cat "$tmp/edit" > "$tmp/copy/$file"
		out=$(DOCNAMES_NOSELF=1 DOCNAMES_ROOT="$tmp/copy" sh "$self" 2>&1) && rc=0 || rc=$?
		rm -f "$tmp/copy/$file"; cat "$root/$file" > "$tmp/copy/$file"
		if [ "$want" = ok ]; then
			[ "$rc" -eq 0 ] || bad "self-case \"$label\" must pass and failed: $out"
		else
			[ "$rc" -ne 0 ] || bad "self-case \"$label\" must fail and passed (or its sed anchor no longer matches: fix the self-case)"
			for w in "$@"; do
				case $out in *"$w"*) ;; *) bad "self-case \"$label\" did not report $w" ;; esac
			done
		fi
	}
	# Rule 1 in one run: the lines that must be refused name the words after
	# the "fail" marker, the lines that must pass name BENCH_OLD_THING.
	selfcase fail 'rule 1 lines' docs/README.md - 'BENCH_NOSUCH is used.
call bench_nofunc here.
BENCH_OLD_THING is removed.
BENCH_NOPE_X and BENCH_OTHER_Y; BENCH_LOCK is removed.
BENCH_OLD_THING is removed. BENCH_NOPE_Z remains.
BENCH_ZZZ_* is used.' BENCH_NOSUCH bench_nofunc BENCH_NOPE_X BENCH_OTHER_Y BENCH_NOPE_Z BENCH_ZZZ_
	case $out in *BENCH_OLD_THING*) bad "self-case \"rule 1 lines\": a name whose own clause says it is removed was refused" ;; esac
	case $out in *BENCH_LOCK[!_]*|*BENCH_LOCK) bad "self-case \"rule 1 lines\": BENCH_LOCK was refused" ;; esac
	# a doc whose name the old word-split list broke ("zz spaced.md" read as
	# "zz"), sorted before a doc with a stale name, must not end the scan with
	# status 0: the check fails and names the stale doc (and a doc that cannot
	# be read, a dangling link, fails by name)
	printf '%s\n' 'BENCH_NOSUCH_TWO is used.' > "$tmp/copy/docs/plans/zz-plain.md"
	printf '%s\n' 'nothing here' > "$tmp/copy/docs/plans/zz spaced.md"
	selfcase fail 'spaced doc before a stale name' docs/README.md - 'text.' BENCH_NOSUCH_TWO
	ln -s "$tmp/no-such-target" "$tmp/copy/docs/plans/zz unreadable.md"
	selfcase fail 'unreadable doc before a stale name' docs/README.md - 'text.' 'cannot read docs/plans/zz unreadable.md' BENCH_NOSUCH_TWO
	rm -f "$tmp/copy/docs/plans/zz-plain.md" "$tmp/copy/docs/plans/zz spaced.md" "$tmp/copy/docs/plans/zz unreadable.md"
	selfcase fail 'exit code 75 missing' scripts/bench/bench.sh 's/^# 75 the lock wait ran out;/# the lock wait ran out;/' - 'exit code 75'
	selfcase fail 'exit code 75 changed' scripts/bench/bench.sh 's/^# 75 the lock wait ran out;/# 75 the lock gave out;/' - 'exit code 75 a different meaning'
	selfcase fail 'extra code' scripts/bench/bench.sh 's/^# 75 the lock wait/# 99 x; 75 the lock wait/' - 'exit code 99'
	selfcase fail 'anchor phrase moved' scripts/bench/bench.sh 's/Exit status:/Exit codes:/' - 'was not found'
	selfcase fail 'workflow without its row' docs/README.md '/^| `prune-branches\.yml` | /d' - 'no row for .github/workflows/prune-branches.yml'
	selfcase fail 'another oldest macOS' README.md "s/macOS ${least%.0} or later/macOS 0 or later/" - "oldest macOS, '$least'"
	# rule 5: one word each, which no new line end can split
	selfcase fail 'another key to shoot in the README' README.md 's/shoots,/fires,/' - 'README.md does not say the keys'
	selfcase fail 'another key to jump in the read-me' scripts/release-mac.sh 's/Space/C/' - 'release-mac.sh does not say the keys'
	selfcase fail 'other keys in doc/010' doc/010_index.md 's/W,/I,/g' - 'doc/010_index.md does not say the keys'
	selfcase fail 'another key in the layout' src/client/input/keypreset.c "s/{ 'w', \"+forward\" }/{ 'i', \"+forward\" }/" - 'README.md does' 'release-mac.sh does' 'doc/010_index.md does' 'I, A, S and D walk'
	# a doc that is a symlink is not written through: the victim stays as it was
	# (the inner run skips this case, DOCNAMES_NOLINK, or it would recurse)
	if [ -z "${DOCNAMES_NOLINK:-}" ]; then
	ln_root="$tmp/ln"
	mkdir "$ln_root" "$ln_root/docs" "$ln_root/doc" "$ln_root/.github"
	mkdir -p "$ln_root/src/client/input"
	cp -RL scripts "$ln_root/"
	cp -RL .github/workflows "$ln_root/.github/"
	cp -RL docs/plans "$ln_root/docs/"
	cp -L doc/085_unittests.md doc/010_index.md "$ln_root/doc/"
	cp -L src/client/input/keypreset.c "$ln_root/src/client/input/"
	cp -L Makefile README.md "$ln_root/"
	cat docs/README.md > "$tmp/victim"; cp "$tmp/victim" "$tmp/victim.orig"
	ln -s "$tmp/victim" "$ln_root/docs/README.md"
	out=$(DOCNAMES_NOLINK=1 DOCNAMES_ROOT="$ln_root" sh "$self" 2>&1) && rc=0 || rc=$?
	[ "$rc" -eq 0 ] || bad "self-case \"symlinked doc\" must pass and failed: $out"
	cmp -s "$tmp/victim" "$tmp/victim.orig" || bad "self-case \"symlinked doc\": the file a doc links to was written"
	fi
fi

[ "$fail" -eq 0 ] || exit 1
echo "check-doc-names: ok"
_ok=1
