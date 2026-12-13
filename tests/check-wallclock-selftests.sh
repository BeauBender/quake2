#!/bin/sh
# Invariant (FIX350): a harness self-test gains no use of wall time that is
# not written down. This enforces decision 4 of
# docs/decisions/0016-harness-supervision.md.
#
# Counted: every tests/check-*.sh, and every .sh or .py file under scripts/
# that defines a function with "selftest" or "self_test" in its name (whole
# files: where a self-test begins and ends has no reliable pattern).
# tests/baselines/wallclock-selftests.txt holds one line for each file and
# primitive, "<file> <primitive> <count>", with a reason after " # ".
#   sleep     the command with a number, a string, a variable, "--" or inf
#             as its argument, or a call sleep(...)
#   SECONDS   the shell's variable, as a whole word
#   date+%s   date with a format that holds %s
#   alarm     a call or a perl alarm with a number, a variable or shift
#   timeout   the command with an option, a number or a variable
#   ps        the command with an option (ax and p 1 too) or a variable, or
#             "ps" in a list
#   retry     a loop that runs a mutant or a case again because its first
#             answer may be a matter of timing, marked on its line with a
#             comment whose first word is retry-loop. No pattern finds such a
#             loop: one without the mark is NOT seen, and the reviewer of a
#             change has to ask for the mark.
# A use counts inside a string too, since planted scripts are strings. A
# comment does not count, but for that mark. What the patterns miss:
# docs/runbook/FIX350.md.
#
# Refused: a count above its line (no line is 0), a line of a file that is
# gone or no longer counted, a line that is malformed, out of order or there
# twice, a baseline or a counted file that cannot be read, a name that holds
# a blank, and a tree with no file to count. A count below its line passes, and the line to commit is
# printed.
#
# The self-test runs the same code on a scratch copy of some counted files:
# one fixture line for each spelling, then the mutants, each refused by its
# own message. The primitives in this file are spelled in parts, so that it
# counts itself with the same rule as any other file, and finds none.
#
# Usage: tests/check-wallclock-selftests.sh
set -eu
CDPATH='' cd "$(dirname "$0")/.."
export LC_ALL=C
me=check-wallclock-selftests
base=tests/baselines/wallclock-selftests.txt
tmp=$(mktemp -d "${TMPDIR:-/tmp}/wallclock.XXXXXX")
tmp=$(CDPATH='' cd "${tmp:?}" && pwd -P)
trap 'rm -rf "${tmp:?}"' EXIT
trap 'exit 1' HUP INT TERM

# covered <root>: the files that are counted, one a line; 1 when grep could
# not read all of scripts/ (its words are then in $tmp/err)
covered() {
	(
		cd "$1" || exit 1
		for _c in tests/check-*.sh; do [ ! -f "$_c" ] || printf '%s\n' "$_c"; done
		_cs=0
		grep -rlE --include='*.sh' --include='*.py' \
			'^[[:space:]]*((def|function)[[:space:]]+[[:alnum:]_]*self_?test|[[:alnum:]_]*self_?test[[:alnum:]_]*[[:space:]]*\(\))' \
			scripts > "$tmp/found" 2> "$tmp/err" || _cs=$?
		[ "$_cs" -le 1 ] && [ ! -s "$tmp/err" ] || exit 1
		sort "$tmp/found"
	)
}

# judge <root> <mode>: with "judge", the counts of <root> against its
# baseline, 1 when one is refused; with "list", the counts as baseline lines
# (each failure is returned by hand: set -e does not act in "judge || ...")
judge() {
	covered "$1" > "${tmp:?}/files" || { echo "$me: refused: cannot search scripts/ for self-tests: $(sed -n 1p "$tmp/err")"; return 1; }
	[ -s "$tmp/files" ] || { echo "$me: refused: no file to count"; return 1; }
	[ -r "$1/$base" ] || { echo "$me: refused: cannot read $base"; return 1; }
	while IFS= read -r _jf; do
		case $_jf in *[[:space:]]*) echo "$me: refused: the name \"$_jf\" holds a blank, which a line of $base cannot hold: rename the file"; return 1 ;; esac
		[ -r "$1/$_jf" ] || { echo "$me: refused: cannot read $_jf"; return 1; }
	done < "$tmp/files"
	# (set -f: a name is one word, as checked above, and no pattern)
	# shellcheck disable=SC2046
	(cd "$1" && set -f && awk -v me="$me" -v mode="$2" -v base="$base" '
	function bad(m) { print me ": refused: " m; st = 1 }
	# code(s): s without its comment, a "#" outside quotes at the start of a
	# word; quotes are followed within the line only
	function code(s,   i, c, q) {
		for (i = 1; i <= length(s); i++) {
			c = substr(s, i, 1)
			if (c == "\\" && q != sq) i++
			else if (q != "") { if (c == q) q = "" }
			else if (c == "\"" || c == sq) q = c
			else if (c == "#" && substr(s, i - 1, 1) ~ /[ \t;(]/) return substr(s, 1, i - 1)
		}
		return s
	}
	function count(s, re,   n) {
		while (match(s, re)) { n++; s = substr(s, RSTART + RLENGTH) }
		return n + 0
	}
	BEGIN {
		sq = sprintf("%c", 39)
		w = "(^|[^A-Za-z0-9_$-])"
		b = "[ \t]+"
		qt = "[\"" sq "]"
		name[1] = "SECOND" "S"; re[1] = "(^|[^A-Za-z0-9_])SECOND[S]($|[^A-Za-z0-9_])"
		name[2] = "alarm"; re[2] = w "alar[m]([(]|" b "([0-9$]|shift))"
		name[3] = "date+%s"; re[3] = w "date" b "[^+|;]*([+][^ \t\"" sq "|;&()]*|\"[+][^\"]*|" sq "[+][^" sq "]*)%s"
		name[4] = "ps"; re[4] = w "ps(" b "(-|" qt "?[$]|p[ \t]*" qt "?[0-9$]|(a[a-z]?x[a-z]*|[euwx]+)($|[^A-Za-z0-9_]))|" qt "[ \t]*,)"
		name[5] = "sleep"; re[5] = w "slee[p]([(]|" b "([0-9.$%`\"" sq "\\\\]|--|inf)|" qt "[ \t]*,)|[.]slee[p]" b "[(]"
		name[6] = "timeout"; re[6] = w "timeout" b "(-|[.]?[0-9]|" qt "?[$])"
		for (i = 1; i <= 6; i++) any = any (i > 1 ? "|" : "") "(" re[i] ")"
		name[7] = "retry"; mark = "#[ \t]*retry-loo[p]($|[^A-Za-z0-9_-])"
		for (i = 2; i < ARGC; i++) here[ARGV[i]] = 1
	}
	FILENAME == base {
		if ($0 ~ /^#/ || mode == "list") next
		key = $1 " " $2
		why = index($0, " # ") ? substr($0, index($0, " # ")) : ""
		for (i = 7; i > 0; i--) if (name[i] == $2) break
		if (!i || $3 !~ /^[1-9][0-9]*$/ || (NF > 3 && $4 != "#")) {
			bad(base " line " FNR " is not \"<file> <primitive> <count> # <reason>\""); next
		}
		if (key <= last) { bad(base " line " FNR ": " key " is there twice or out of order (LC_ALL=C sort)"); next }
		last = key; old[key] = $3; reason[key] = why
		if (!($1 in here) && !($1 in gone)) {
			gone[$1] = 1
			bad($1 " is in " base " but is gone, or has no self-test now: delete its lines")
		}
		next
	}
	/SECOND|alarm|date|ps|retry-|sleep|timeout/ {
		if (k = count($0, mark)) new[FILENAME " retry"] += k
		if (/^[ \t]*#/) next
		gsub(/\\[nt]/, " ") # printf "\tcommand"
		if ($0 !~ any) next # (code is slow)
		s = code($0)
		for (i = 1; i <= 6; i++) if (k = count(s, re[i])) new[FILENAME " " name[i]] += k
	}
	END {
		for (f = 2; f < ARGC; f++) for (i = 1; i <= 7; i++) {
			key = ARGV[f] " " name[i]; n = new[key] + 0; o = old[key] + 0
			if (mode == "list") { if (n) print key, n }
			else if (n > o) {
				bad(ARGV[f] ": " name[i] ": " o " -> " n)
				print "  End on an event instead (decision 4 of docs/decisions/0016-harness-supervision.md),"
				print "  or set this line of " base " in the same change, with the reason:"
				print "  " key " " n " # <reason>"
			} else if (n < o) {
				print me ": lower: " ARGV[f] ": " name[i] ": " o " -> " n "; " (n ? "commit this line of" : "delete this line of") " " base ":"
				print "  " key " " (n ? n : o) reason[key]
			}
		}
		exit st
	}' "$base" $(cat "$tmp/files"))
}

die() {
	echo "$me: selftest: $1"
	[ ! -s "$tmp/out" ] || sed 's/^/  | /' "$tmp/out"
	exit 1
}

# ---- the self-test ---------------------------------------------------------
sl=sle sc=SECO al=ala da=dat p=p ti=time
sl=${sl}ep sc=${sc}NDS al=${al}rm da=${da}e p=${p}s ti=${ti}out

rl=retry-
rl="# ${rl}loop"

# the scratch copy (the scripts and ten checks, for speed), its baseline made from its own counts, so that no mutant
# depends on the state of the real one. $a is planted and holds one use
mkdir -p "$tmp/good/tests/baselines"
covered . > "$tmp/all" || die "cannot search scripts/: $(sed -n 1p "$tmp/err")"
{ sed -n 1,10p "$tmp/all"; grep '^scripts/' "$tmp/all" || :; } > "$tmp/some"
while IFS= read -r f; do
	mkdir -p "$tmp/good/${f%/*}"
	cp "$f" "$tmp/good/$f"
done < "$tmp/some"
a=tests/check-aaa-planted.sh b=$(sed -n 1p "$tmp/all") s=$(grep '^scripts/' "$tmp/all" | sed -n 1p) || die "no script under scripts/ has a self-test"
echo "$sl 1" > "$tmp/good/$a"

# one line for each spelling, and what is no use
{
	printf '%s\n' "$sl 1; $sl \"\$x\"" "'\\t$sl 0.1\\n'" "time.$sl(2)" "[\"$sl\", \"3\"]" "echo 'a # b'; $sl 4 # $sl 5"
	printf '%s\n' "$sl infinity" "$sl -- 1" "$sl \`x\`" "time.$sl (1)"
	printf '%s\n' "a=\$$sc b=\$(($sc - a))" "t=\$($da +%s)" "t=\$($da -u '+%s')" "$da '+%Y %s'; $da -d \"\$(x)\" +%s" "perl -e '$al shift; $al 3; $al(4)'"
	printf '%s\n' "$ti 5 x; $ti -k 1 5 y" "$ti .5 x" "$p ax; $p axo pid; $p p 1" "while :; do $rl: why" "$rl" "x=\$($p -o stat= -p 1)" "command $p \"\$@\"; /bin/$p -A" "[\"$p\", \"-o\"]"
	printf '%s\n' "# $sl 1" "x # $sl 1" "null-$sl 1" "X_$sc=3" "$da +%Y" "--$ti 5" "${al}_case 3" "the $sl ended" "no $p answer" "a ${rl#* }" "$rl-x"
} > "$tmp/good/tests/check-zz-forms.sh"
: > "$tmp/good/$base"
judge "$tmp/good" list | grep '^tests/check-zz-forms.sh ' | cut -d' ' -f2- | tr '\n' ' ' > "$tmp/out" || :
[ "$(cat "$tmp/out")" = "$sc 2 $al 3 $da+%s 4 $p 7 $sl 10 $ti 3 retry 2 " ] || die "the spellings were not counted as $sc 2, $al 3, $da+%s 4, $p 7, $sl 10, $ti 3, retry 2"
rm "$tmp/good/tests/check-zz-forms.sh"
judge "$tmp/good" list | sort > "$tmp/lines"
cp "$tmp/lines" "$tmp/good/$base"
grep -qx "$a $sl 1" "$tmp/lines" || die "the planted use in $a was not counted"
br=$(sed -n "s|^$b retry ||p" "$tmp/lines") br=${br:-0}
bn=$(sed -n "s|^$b $sl ||p" "$tmp/lines") bn=${bn:-0}
pn=$(sed -n "s|^$s $p ||p" "$tmp/lines") pn=${pn:-0}
judge "$tmp/good" judge > "$tmp/out" || die "the unchanged copy was refused"

# case_ <name> <refused|passes> <message> <edit>: the edit, run in a fresh
# copy, gives that verdict with that message and no other refusal
case_() {
	rm -rf "${tmp:?}/m"
	cp -R "$tmp/good" "$tmp/m"
	(cd "$tmp/m" && eval "$4")
	_got=passes
	judge "$tmp/m" judge > "$tmp/out" || _got=refused
	[ "$_got" = "$2" ] || die "$1: the verdict is not \"$2\""
	[ -z "$3" ] || grep -qF -- "$3" "$tmp/out" || die "$1: no message \"$3\""
	[ "$(grep -c ': refused: ' "$tmp/out")" -eq "$([ "$2" = refused ] && echo 1 || echo 0)" ] || die "$1: refused for another reason too"
	printf '%s: selftest: %s: %s%s\n' "$me" "$1" "$2" "${3:+: $3}"
}
# (the edits are evaluated as they stand here: names stay in variables)
# shellcheck disable=SC2016
{
	case_ added refused "$b: $sl: $bn -> $((bn + 1))" 'printf "\n$sl 1\n" >> "$b"'
	case_ new-file refused "tests/check-zz-new.sh: $sc: 0 -> 1" 'echo "[ \$$sc -lt 5 ]" > tests/check-zz-new.sh'
	case_ script refused "$s: $p: $pn -> $((pn + 1))" 'printf "\n$p -o stat= -p 1\n" >> "$s"'
	case_ retry-loop refused "$b: retry: $br -> $((br + 1))" 'printf "\nwhile :; do $rl: the first run may pass by luck\n" >> "$b"'
	case_ moved refused "$b: $sl: $bn -> $((bn + 1))" ': > "$a"; printf "\n$sl 1\n" >> "$b"'
	case_ line-deleted refused "$a: $sl: 0 -> 1" 'grep -v "^$a $sl " "$tmp/lines" > "$base"'
	case_ file-gone refused "$a is in $base but is gone" 'rm "$a"'
	case_ line-twice refused "$a $sl is there twice or out of order" 'echo "$a $sl 99" | cat "$tmp/lines" - | sort > "$base"'
	case_ bad-count refused " is not \"<file> <primitive> <count>" 'echo "$a $al 1e9" | cat "$tmp/lines" - | sort > "$base"'
	case_ bad-primitive refused " is not \"<file> <primitive> <count>" 'echo "$a nap 1" | cat "$tmp/lines" - | sort > "$base"'
	case_ no-baseline refused "cannot read $base" 'rm "$base"'
	case_ no-files refused "no file to count" 'while IFS= read -r f; do rm "$f"; done < "$tmp/some"; rm "$a"'
	case_ blank-name refused "the name \"tests/check-zz new.sh\" holds a blank" ': > "tests/check-zz new.sh"'
	if [ "$(id -u)" -eq 0 ]; then
		echo "$me: selftest: unreadable-check, unreadable-script: skipped: root reads a file of mode 000"
	else
		case_ unreadable-check refused "cannot read $b" 'chmod 000 "$b"'
		case_ unreadable-script refused "cannot search scripts/ for self-tests" 'echo "selftest() { :; }" > scripts/zz.sh; chmod 000 scripts/zz.sh'
	fi
	case_ lowered passes "lower: $a: $sl: 1 -> 0" ': > "$a"'
	case_ comment passes "" 'printf "\n# $sl 1\necho x # $sl 1\n" >> "$b"'
}

# ---- the tree --------------------------------------------------------------
judge . judge || exit 1
echo "$me: ok ($(wc -l < "$tmp/all" | tr -d ' ') files, $(grep -vc '^#' "$base") lines)"
