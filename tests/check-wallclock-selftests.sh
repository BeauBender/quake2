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
#   ps        the command with an option, a variable or one of a fixed list of
#             letters (ax, aux, eww, p 1 ...), or "ps" in a list
#   setpgrp   setpgrp or setpgid as a whole word, in C text and prose too
#   waitpid   that word, likewise
#   group-kill  killpg with any signal, and kill with KILL or 9 on a negative
#             pid or with a negative signal, as shell, perl, C or Python has it
#   retry     a loop that runs a mutant or a case again because its first
#             answer may be a matter of timing, marked on its line with a
#             comment whose first word is retry-loop. No pattern finds such a
#             loop: one without the mark is NOT seen, and the reviewer of a
#             change has to ask for the mark.
# A use counts inside a string too, since planted scripts are strings. A
# comment does not count, but for that mark. What the patterns miss:
# docs/runbook/FIX350.md. setpgrp, waitpid and group-kill are the supervisor's
# work (decision 1 there, TASK307): their lines have to give a reason.
#
# Refused: a count above its line (no line is 0), a line of a file that is
# gone or no longer counted, a line that is malformed, out of order or there
# twice, a baseline or a counted file that cannot be read, a name that holds
# a blank, and a tree with no file to count. A count below its line passes,
# and the line to commit is printed.
#
# The self-test runs the same code on a scratch copy of some counted files:
# fixture lines for each spelling, then the mutants, each refused by its own
# message. The primitives in this file are spelled in parts, so that it
# counts itself with the same rule as any other file, and finds none.
#
# The same files also hold a second rule (FIX478): a line that makes a
# scratch repository (git, g or sg with init or clone, a directory between
# them or not) turns git's background maintenance off there, with
# "maintenance.auto" on that line or the next. Comment lines do not count.
# docs/runbook/FIX478.md says what it misses.
#
# And one rule reads every shell script of the harness (FIX459,
# tests/lib/exitflag.py): a script with an EXIT trap sets a flag, _ok, at its
# end, and the trap turns an end with status 0 without it into a 1, since
# macOS's shells end with 0 when such a script stops on an unset variable.
# Then each of those traps is run for it: a scratch copy of the script's head
# with an unset variable after the trap must end with a failure, on /bin/sh
# and /bin/bash. The copies run in a sandbox (sandbox-exec) that lets them
# change nothing outside their scratch directory. docs/runbook/FIX459.md.
#
# Usage: tests/check-wallclock-selftests.sh
set -eu
CDPATH='' cd "$(dirname "$0")/.."
export LC_ALL=C
me=check-wallclock-selftests
base=tests/baselines/wallclock-selftests.txt
tmp=$(mktemp -d "${TMPDIR:-/tmp}/wallclock.XXXXXX")
tmp=$(CDPATH='' cd "${tmp:?}" && pwd -P)
_ok=0
trap '_rc=$?; rm -rf "${tmp:?}"; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
trap 'exit 1' HUP INT TERM

# covered <root>: the files that are counted, one a line; 1 when grep could
# not read all of scripts/: its status is then 2, also when it found some.
# (Its words are in $tmp/err. They alone refuse nothing: the system's malloc
# may write there too.)
covered() {
	(
		cd "$1" || exit 1
		for _c in tests/check-*.sh; do [ ! -f "$_c" ] || printf '%s\n' "$_c"; done
		_cs=0
		grep -rlE --include='*.sh' --include='*.py' \
			'^[[:space:]]*((def|function)[[:space:]]+[[:alnum:]_]*self_?test|[[:alnum:]_]*self_?test[[:alnum:]_]*[[:space:]]*\(\))' \
			scripts > "$tmp/found" 2> "$tmp/err" || _cs=$?
		[ "$_cs" -le 1 ] || exit 1
		sort "$tmp/found"
	)
}

# no_blank <list>: 1 when a name in the list holds a blank
no_blank() {
	while IFS= read -r _nf; do
		case $_nf in *[[:space:]]*) echo "$me: refused: the name \"$_nf\" holds a blank, which a line of $base cannot hold: rename the file"; return 1 ;; esac
	done < "$1"
}

# scratch <root> <file>...: 1 when a repository is made with maintenance on
# (scratch repositories, FIX478). A line ending in "\" is read with the next
scratch() {
	(cd "$1" && shift && awk -v me="$me" '
	function bad() { print me ": refused: " file ":" at ": git maintenance stays on in this scratch repository: set maintenance.auto false (the FIX478 runbook)"; st = 1 }
	BEGIN {
		sq = sprintf("%c", 39)
		q = "\"([^\"$]|[$][{A-Za-z0-9_]|[$][(][^)]*[)])*\""
		re = "(^|[^A-Za-z0-9_.-])(git|g|sg)([ \t]+-[Cc][ \t]+(" q "|[^ \t]+)|[ \t]+--[a-z-]+(=[^ \t]*)?|[ \t]+" q "|[ \t]+[$][{]?[A-Za-z0-9_]+[}]?)*[ \t]+(init|clone)([ \t]*($|[;&|<>)]|[0-9]+[<>])|[ \t]+(-|[\"" sq "]?[$./]))"
	}
	FNR == 1 { held = "" }
	held == "" { from = FNR }
	/\\$/ && !/^[ \t]*#/ { held = held substr($0, 1, length($0) - 1); next }
	{ line = held $0; held = "" }
	at && (FILENAME != file || line !~ /maintenance[.]auto/) { bad() }
	{ at = 0 }
	line !~ /^[ \t]*#/ && line ~ re && line !~ /maintenance[.]auto/ { at = from; file = FILENAME }
	END { if (at) bad(); exit st }' "$@")
}

# judge <root> <mode>: with "judge", the counts of <root> against its
# baseline and the scratch repositories of its files, 1 when one is refused;
# with "list", the counts as baseline lines
# (each failure is returned by hand: set -e does not act in "judge || ...")
judge() {
	covered "$1" > "${tmp:?}/files" || { echo "$me: refused: cannot search scripts/ for self-tests: $(sed -n 1p "$tmp/err")"; return 1; }
	[ -s "$tmp/files" ] || { echo "$me: refused: no file to count"; return 1; }
	[ -r "$1/$base" ] || { echo "$me: refused: cannot read $base"; return 1; }
	no_blank "$tmp/files" || return 1
	while IFS= read -r _jf; do
		[ -r "$1/$_jf" ] || { echo "$me: refused: cannot read $_jf"; return 1; }
	done < "$tmp/files"
	_js=0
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
		name[2] = "alarm"; re[2] = w "alar[m]([(]|" b "([0-9$]|shift($|[^A-Za-z0-9_])))"
		name[3] = "date+%s"; re[3] = w "date" b "([^+|;]*[ \t\\\\])?([+][^ \t\"" sq "|;&()]*|\"[+][^\"]*|" sq "[+][^" sq "]*)%s"
		name[4] = "ps"; re[4] = w "ps(" b "(-|" qt "?[$]|p[ \t]*" qt "?[0-9$]|(a?u?xu?e?w?w?[fjlmo]*|u|ew?w?|ww?)($|[^A-Za-z0-9_]))|" qt "[ \t]*,)"
		name[5] = "sleep"; re[5] = w "slee[p]([(]|" b "([0-9.$%`\"" sq "\\\\]|--|inf(inity)?($|[^A-Za-z0-9_]))|" qt "[ \t]*,)|[.]slee[p]" b "[(]"
		name[6] = "timeout"; re[6] = w "timeout" b "(-|[.]?[0-9]|" qt "?[$])"
		name[7] = "setpg" "rp"; re[7] = w "setp[g](rp|id)($|[^A-Za-z0-9_])"
		name[8] = "wait" "pid"; re[8] = w "waitpi[d]($|[^A-Za-z0-9_])"
		k9 = "(SIG)?(KILL|0*9)" qt "?"
		name[9] = "group-kill"; re[9] = w "(kill[p]g($|[^A-Za-z0-9_])|kil[l](" b "-([sn][ \t]*)?" qt "?" k9 "(" b "--)?" b "[\\\\]?" qt "?-[\\\\]?" qt "?[$0-9{(`]|[ \t(]+" qt "?(" k9 "[ \t]*(=>|,)[ \t]*-|-" k9 "[ \t]*(=>|,))|[ \t]*[(][ \t]*-[^,;]*,[ \t]*(signal[.])?" k9 "))"
		for (i = 1; i <= 9; i++) any = any (i > 1 ? "|" : "") "(" re[i] ")"
		name[10] = "retry"; mark = "#[ \t]*retry-loo[p]($|[^A-Za-z0-9_-])"
		for (i = 2; i < ARGC; i++) here[ARGV[i]] = 1
	}
	FILENAME == base {
		if ($0 ~ /^#/) next
		key = $1 " " $2
		why = index($0, " # ") ? substr($0, index($0, " # ")) : ""
		for (i = 10; i > 0; i--) if (name[i] == $2) break
		if (!i || $3 !~ /^[1-9][0-9]*$/ || (NF > 3 && $4 != "#")) {
			bad(base " line " FNR " is not \"<file> <primitive> <count> # <reason>\""); next
		}
		if (i >= 7 && i <= 9 && why !~ /# *[^ ]/) { bad(base " line " FNR ": " key " gives no reason: add \" # <reason>\"") }
		if (key <= last) { bad(base " line " FNR ": " key " is there twice or out of order (LC_ALL=C sort)"); next }
		last = key; old[key] = $3; reason[key] = why
		if (!($1 in here) && !($1 in gone)) {
			gone[$1] = 1
			bad($1 " is in " base " but is gone, or has no self-test now: delete its lines")
		}
		next
	}
	/SECOND|alarm|date|kill|ps|retry-|setpg|sleep|timeout|waitpi[d]/ {
		if (k = count($0, mark)) new[FILENAME " retry"] += k
		if (/^[ \t]*#/) next
		gsub(/\\[nt]/, " ") # printf "\tcommand"
		if ($0 !~ any) next # (code is slow)
		s = code($0)
		for (i = 1; i <= 9; i++) if (k = count(s, re[i])) new[FILENAME " " name[i]] += k
	}
	END {
		for (f = 2; f < ARGC; f++) for (i = 1; i <= 10; i++) {
			key = ARGV[f] " " name[i]; n = new[key] + 0; o = old[key] + 0
			if (mode == "list") { if (n) print key, n }
			else if (n > o) {
				bad(ARGV[f] ": " name[i] ": " o " -> " n)
				print (i >= 7 && i <= 9 ? "  Leave it to scripts/lib/supervise.c (decision 1" : "  End on an event instead (decision 4") " of docs/decisions/0016-harness-supervision.md),"
				print "  or set this line of " base " in the same change, with the reason:"
				print "  " key " " n " # <reason>"
			} else if (n < o) {
				print me ": lower: " ARGV[f] ": " name[i] ": " o " -> " n "; " (n ? "commit this line of" : "delete this line of") " " base ":"
				print "  " key " " (n ? n : o) reason[key]
			}
		}
		exit st
	}' "$base" $(cat "$tmp/files")) || _js=1
	[ "$2" != judge ] || (set -f && scratch "$1" $(cat "$tmp/files")) || _js=1
	return "$_js"
}

die() {
	echo "$me: selftest: $1"
	[ ! -s "$tmp/out" ] || sed 's/^/  | /' "$tmp/out"
	exit 1
}

# ---- the self-test ---------------------------------------------------------
sl=sle sc=SECO al=ala da=dat p=p ti=time
pg=setpg wp=wait ki=kil
pg=${pg}rp wp=${wp}pid ki=${ki}l
sl=${sl}ep sc=${sc}NDS al=${al}rm da=${da}e p=${p}s ti=${ti}out

rl=retry-
rl="# ${rl}loop"

# the scratch copy (the scripts and ten checks, for speed), its baseline made
# from its own counts, so that no mutant depends on the state of the real one.
# The check $a and the script $s are planted, and each use in them is known
covered . > "$tmp/all" || die "cannot search scripts/: $(sed -n 1p "$tmp/err")"
no_blank "$tmp/all" || exit 1
mkdir -p "$tmp/good/tests/baselines" "$tmp/good/scripts/zz"
{ sed -n 1,10p "$tmp/all"; grep '^scripts/' "$tmp/all" || :; } > "$tmp/some"
while IFS= read -r f; do
	mkdir -p "$tmp/good/${f%/*}"
	cp "$f" "$tmp/good/$f"
done < "$tmp/some"
a=tests/check-aaa-planted.sh s=scripts/aaa-planted.sh b=$(sed -n 1p "$tmp/all")
echo "$sl 1" > "$tmp/good/$a"
printf '%s\n' "selftest() {" "$p -A; $sl 1" "}" > "$tmp/good/$s"

# which files are counted: the first three, and not the others
(
	cd "$tmp/good/scripts/zz"
	echo "def x_self_test(t):" > a.py
	echo "	my_selftest_all () {" > b.sh
	echo "function selftest_x {" > c.sh
	printf '%s\n' "# selftest()" "x; run_selftest 1" > d.sh
	echo "selftest() {" > e.txt
	echo "selftest() {" > ../../tests/zz.sh
	mkdir ../../tests/check-zz-dir.sh
)
covered "$tmp/good" | grep zz | tr '\n' ' ' > "$tmp/out" || :
[ "$(cat "$tmp/out")" = "scripts/zz/a.py scripts/zz/b.sh scripts/zz/c.sh " ] || die "the files to count are not scripts/zz/a.py, b.sh and c.sh"
rm -r "${tmp:?}/good/scripts/zz" "$tmp/good/tests/zz.sh" "$tmp/good/tests/check-zz-dir.sh"

# lines for each spelling, and (the last group) what is no use
{
	printf '%s\n' "$sl 1; $sl \"\$x\"" "'\\t$sl 0.1\\n'" "time.$sl(2)" "[\"$sl\", \"3\"]" "echo 'a # b'; $sl 4 # $sl 5"
	printf '%s\n' "$sl infinity" "$sl -- 1" "$sl \`x\`" "time.$sl (1)" "$sl inf; $sl .5; $sl \$x; $sl '1'; $sl %s; $sl \\\"\$x\\\""
	printf '%s\n' "echo \"a \\\" # b\"; $sl 1" "echo a#b; $sl 1"
	printf '%s\n' "a=\$$sc b=\$(($sc - a))" "t=\$($da +%s)" "t=\$($da -u '+%s')" "$da '+%Y %s'; $da -d \"\$(x)\" +%s" "$da \"+%Y %s\"" "$da \\\"+%s\\\""
	printf '%s\n' "perl -e '$al shift; $al 3; $al(4); $al \$x'" "$ti 5 x; $ti -k 1 5 y" "$ti .5 x; $ti \"\$x\" y; $ti \$x y"
	printf '%s\n' "$p ax; $p axo pid; $p p 1" "x=\$($p -o stat= -p 1)" "command $p \"\$@\"; /bin/$p -A" "[\"$p\", \"-o\"]"
	printf '%s\n' "$p \$x; $p aux; $p ux; $p x; $p u; $p e; $p eww 1; $p ww 1; $p p\$x" "while :; do $rl: why" "$rl" "x #${rl#* }"
	printf '%s\n' "# $sl 1" "x # $sl 1" "x	# $sl 1" "x;# $sl 1" "(# $sl 1" "echo 'a\\' # $sl 1" "null-$sl 1" "\$$sl 1" "the $sl ended" "the $sl information"
	printf '%s\n' "X_$sc=3" "${sc}_x=3" "${al}_case 3" "an $al shifted" "--$ti 5" "the $ti of 5" "a ${rl#* }" "$rl-x"
	printf '%s\n' "perl -e '$pg; $pg(0, 0)'" "os.${pg%rp}id(0, 0)" "$wp(\$p, 0); $wp \$p, 0" "os.${ki}pg(p, 15)" "$ki -KILL -- -\$p; $ki -9 -\$p; $ki -s KILL -- \"-\$p\""
	printf '%s\n' "$ki -KILL -\"\$p\"; $ki -9 -- -\"\$p\"; $ki -s KILL -- -\"\${p}\"" "$ki -KILL -'\$p'; $ki -9 -- -'\$p'; $ki -s KILL -- -'\${p}'"
	printf '%s\n' "/bin/$ki -SIGKILL \"-\$p\"; $ki -KILL -\$(cat f); $ki -KILL -\`cat f\`; $ki -s 'KILL' -\$p" "echo \"$ki -9 -\\\"\$p\\\"\""
	printf '%s\n' "$ki KILL => -\$\$" "$ki 'KILL', -\$p; $ki(9, -\$p); $ki -9, \$p; $ki '-KILL' => \$p" "$ki(-pid, SIGKILL); os.$ki(-p, signal.SIGKILL)"
	printf '%s\n' "# $pg $wp" "x$pg ${wp}s" "$ki -KILL \"\$p\"; $ki -9 1; $ki KILL => \$p; $ki(p, SIGKILL)" "$ki -TERM -- -\$p; $ki -0 -- -\$p; $ki TERM => -\$p" "wait \"\$p\""
	printf '%s\n' "$da +%Y" "no $da (+%s)" "$da; x +%s" "$da -u; x +%s" "$da | x +%s" "no $p answer" "the $p we use" "$p axis" "$p use"
} > "$tmp/good/tests/check-zz-forms.sh"
: > "$tmp/good/$base"
judge "$tmp/good" list | grep '^tests/check-zz-forms.sh ' | cut -d' ' -f2- | tr '\n' ' ' > "$tmp/out" || :
want="$sc 2 $al 4 $da+%s 6 $p 16 $sl 18 $ti 5 $pg 3 $wp 2 group-kill 22 retry 3 "
[ "$(cat "$tmp/out")" = "$want" ] || die "the spellings were not counted as $want"
rm "$tmp/good/tests/check-zz-forms.sh"
judge "$tmp/good" list | sed -E "s/ ($pg|$wp|group-kill) [0-9]+\$/& # why/" | sort > "$tmp/lines"
cp "$tmp/lines" "$tmp/good/$base"
br=$(sed -n "s|^$b retry ||p" "$tmp/lines") br=${br:-0}
bn=$(sed -n "s|^$b $sl ||p" "$tmp/lines") bn=${bn:-0}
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
# whole <name> <message> <edit>: the check itself, run in an edited copy, ends
# with that message before its own self-test begins
whole() {
	rm -rf "${tmp:?}/m"
	cp -R "$tmp/good" "$tmp/m"
	cp "tests/$me.sh" "$tmp/m/tests/"
	(cd "$tmp/m" && eval "$3")
	! "$tmp/m/tests/$me.sh" > "$tmp/out" 2>&1 || die "$1: the whole check passes"
	grep -qF -- "$2" "$tmp/out" || die "$1: no message \"$2\""
	printf '%s: selftest: %s: refused: %s\n' "$me" "$1" "$2"
}
# (the edits are evaluated as they stand here: names stay in variables)
# shellcheck disable=SC2016
{
	case_ added refused "$b: $sl: $bn -> $((bn + 1))" 'printf "\n$sl 1\n" >> "$b"'
	case_ new-file refused "tests/check-zz-new.sh: $sc: 0 -> 1" 'echo "[ \$$sc -lt 5 ]" > tests/check-zz-new.sh'
	case_ raised refused "$a: $sl: 1 -> 2" 'echo "$sl 1" >> "$a"'
	case_ raised-script refused "$s: $p: 1 -> 2" 'printf "\n$p -o stat= -p 1\n" >> "$s"'
	case_ retry-loop refused "$b: retry: $br -> $((br + 1))" 'printf "\nwhile :; do $rl: the first run may pass by luck\n" >> "$b"'
	case_ date-bound refused "$a: $da+%s: 0 -> 1" 'echo "[ \$((\$($da +%s) - t)) -ge 3 ]" >> "$a"'
	case_ group-heredoc refused "$a: $pg: 0 -> 1" 'printf "%s\n" "perl - << \"EOF\"" "$pg;" EOF >> "$a"'
	case_ group-kill refused "$a: group-kill: 0 -> 1" 'echo "$ki KILL => -\$\$;" >> "$a"'
	case_ wait-by-hand refused "$a: $wp: 0 -> 1" 'echo "$wp(\$p, 0);" >> "$a"'
	case_ group-no-reason refused "$a $pg gives no reason" 'echo "$a $pg 1 # " | cat "$tmp/lines" - | sort > "$base"; echo "$pg;" >> "$a"'
	case_ group-reason passes "" 'echo "$a $pg 1 # why" | cat "$tmp/lines" - | sort > "$base"; echo "$pg;" >> "$a"'
	case_ moved refused "$b: $sl: $bn -> $((bn + 1))" ': > "$a"; printf "\n$sl 1\n" >> "$b"'
	case_ line-deleted refused "$a: $sl: 0 -> 1" 'grep -v "^$a $sl " "$tmp/lines" > "$base"'
	case_ file-gone refused "$a is in $base but is gone" 'rm "$a"'
	case_ no-selftest refused "$s is in $base but is gone, or has no self-test now" ': > "$s"'
	case_ line-twice refused "$a $sl is there twice or out of order" 'echo "$a $sl 99" | cat "$tmp/lines" - | sort > "$base"'
	case_ line-order refused "$a $al is there twice or out of order" 'echo "$a $al 1" >> "$base"'
	case_ bad-count refused " is not \"<file> <primitive> <count>" 'echo "$a $al 1e9" | cat "$tmp/lines" - | sort > "$base"'
	case_ zero-count refused " is not \"<file> <primitive> <count>" 'echo "$a $al 0" | cat "$tmp/lines" - | sort > "$base"'
	case_ bad-reason refused " is not \"<file> <primitive> <count>" 'echo "$a $al 1 why" | cat "$tmp/lines" - | sort > "$base"'
	case_ bad-primitive refused " is not \"<file> <primitive> <count>" 'echo "$a nap 1" | cat "$tmp/lines" - | sort > "$base"'
	case_ no-baseline refused "cannot read $base" 'rm "$base"'
	case_ no-files refused "no file to count" 'while IFS= read -r f; do rm "$f"; done < "$tmp/some"; rm "$a" "$s"'
	case_ blank-name refused "the name \"tests/check-zz new.sh\" holds a blank" ': > "tests/check-zz new.sh"'
	if [ "$(id -u)" -eq 0 ]; then
		echo "$me: selftest: the cases of an unreadable file: skipped: root reads a file of mode 000"
	else
		case_ unreadable-baseline refused "cannot read $base" 'chmod 000 "$base"'
		case_ unreadable-check refused "cannot read $b" 'chmod 000 "$b"'
		case_ unreadable-script refused "cannot search scripts/ for self-tests" 'echo "selftest() { :; }" > scripts/zz.sh; chmod 000 scripts/zz.sh'
		whole first-unreadable "cannot search scripts/: " 'echo "selftest() { :; }" > scripts/zz.sh; chmod 000 scripts/zz.sh'
	fi
	whole first-blank "the name \"tests/check-a b.sh\" holds a blank" ': > "tests/check-a b.sh"'
	case_ lowered passes "lower: $a: $sl: 1 -> 0; delete this line" ': > "$a"'
	case_ lowered-reason passes "  $a $sl 1 # why" 'sed "s|^$a $sl 1|$a $sl 3 # why|" "$tmp/lines" > "$base"'
	case_ reason passes "" '{ echo "# words"; sed "s|^$a $sl 1|& # why|" "$tmp/lines"; } > "$base"'
	case_ glob-name passes "" ': > "tests/check-[a]aa-planted.sh"'
	case_ comment passes "" 'printf "\n# $sl 1\necho x # $sl 1\n" >> "$b"'
}

# made <name> <verdict> <line>...: the rule on a file of these lines. "init"
# is spelled in parts, so that this file holds no line the rule reads
made() {
	_n=$1 _want=$2
	shift 2
	printf '%s\n' "$@" > "$tmp/made"
	_got=passes
	scratch "$tmp" made > "$tmp/out" || _got=refused
	[ "$_got" = "$_want" ] || die "$_n: the verdict is not \"$_want\""
	printf '%s: selftest: %s: %s\n' "$me" "$_n" "$_want"
}
gi=in cl=clo
gi=${gi}it cl=${cl}ne off='git -C "$r" config maintenance.auto false'
made scratch-on refused "git $gi -q \"\$r\""
made scratch-wrapper refused "	sg -C \"\$d\" $gi -q --template= \"\$d\""
made scratch-clone refused "g $cl -q \"\$a\" \"\$b\""
made scratch-bare-word refused "cd \"\$d\" && git $gi && git add -A"
made scratch-one-of-two refused "git $gi -q \"\$a\"" "git $gi -q \"\$r\"" "$off"
made scratch-late refused "git $gi -q \"\$r\"" ': > "$r/a"' "$off"
made scratch-directory refused "	g \"\$d\" $gi -q -b main && g \"\$d\" add -A"
made scratch-continued refused "git $gi \\" '	"$r"'
made scratch-continued-set passes "git $gi -q \\" '	"$r" && git -C "$r" config maintenance.auto false'
made scratch-bare-flag refused "git --bare $gi -q \"\$r\""
made scratch-full-path refused "/usr/bin/git $gi -q \"\$r\""
made scratch-nested-quotes refused "git -C \"\$(dirname \"\$x\")\" $gi -q"
made scratch-redirect refused "git $gi 2>/dev/null"
made scratch-three-lines passes "git $gi -q \\" '	"$r" &&' "$off"
made scratch-next-line passes "git $gi -q \"\$r\"" "$off"
made scratch-same-line passes "git $cl -q -c maintenance.auto=false \"\$a\" \"\$b\""
made scratch-no-use passes "# git $gi -q x" "echo \"git $gi failed\""
# and the rule over the files of a tree: a bare one added to a copied check
# shellcheck disable=SC2016
case_ scratch-tree refused "git maintenance stays on" 'echo "git $gi -q \"\$r\"" >> "$b"'

# the exit flag (FIX459): flag_ <name> <refused|passes> <rule|run> <message>,
# the script on standard input, alone in a tree of its own
flag_() {
	rm -rf "${tmp:?}/m"
	mkdir -p "$tmp/m/tests"
	cat > "$tmp/m/tests/check-zz.sh"
	_got=passes
	python3 -I tests/lib/exitflag.py "$3" "$tmp/m" > "$tmp/out" 2>&1 || _got=refused
	[ "$_got" = "$2" ] || die "$1: the verdict is not \"$2\""
	grep -qF -- "$4" "$tmp/out" || die "$1: no message \"$4\""
	[ "$2$3" != refusedrule ] || {
		grep -qF 'the safe form: _ok=0; trap ' "$tmp/out" || die "$1: the message does not show the safe form"
		[ "$(grep -c ': refused: ' "$tmp/out")" -eq 1 ] || die "$1: refused for another reason too"
	}
	printf '%s: selftest: %s: %s: %s\n' "$me" "$1" "$2" "$4"
}
# the form in a script of its own; its middle, $mid, is what a case changes
# shellcheck disable=SC2016
{
	flagset='_ok=0'
	flagtrap="trap '_rc=\$?; rm -rf \"\${d:?}\"; [ \"\$_ok\" = 1 ] || [ \"\$_rc\" != 0 ] || exit 1' EXIT"
	flagtop='set -eu
d=${FLAG_DIR:-$(mktemp -d "${TMPDIR:-/tmp}/flag.XXXXXX")}'
	safe() { printf '%s\n' '#!/bin/sh' "$flagtop" "$flagset" "$flagtrap" "$@"; }
	safe 'echo middle' '_ok=1' | flag_ flag-safe passes rule "ok (1 scripts)"
	safe 'echo middle' '_ok=1' | flag_ flag-safe-run passes run "; 1 by their script's own head"
	safe '[ $# -gt 0 ] || { _ok=1; exit 0; }' 'if x; then' '	_ok=1' '	exit 0' 'fi' '(exit 0)' '# exit 0' "echo 'exit 0'" 'echo end && _ok=1' |
		flag_ flag-safe-ends passes rule "ok (1 scripts)"
	flagold="trap 'rm -rf \"\${d:?}\"' EXIT"
	safe '_ok=1' | awk -v t="$flagold" '/^trap/ { print t; next } { print }' > "$tmp/unsafe"
	flag_ flag-unsafe refused rule "check-zz.sh:5: an EXIT trap that does not read the flag" < "$tmp/unsafe"
	flag_ flag-unsafe-run refused run "/bin/sh ends with status 0 on an unset variable after its trap" < "$tmp/unsafe"
	safe '_ok=1' | awk '/^_ok=0/ { print "end() { rm -rf \"$d\"; }" } /^trap/ { print "trap end EXIT"; next } { print }' |
		flag_ flag-unsafe-function refused rule "check-zz.sh:6: an EXIT trap that does not read the flag"
	safe '_ok=1' 'echo "$no_such_variable"' '_ok=1' | flag_ flag-early refused rule "check-zz.sh:6: _ok=1 set too early"
	safe 'if x; then exit 0; fi' '_ok=1' | flag_ flag-exit-0 refused rule "check-zz.sh:6: exit 0 without _ok=1"
	safe '_ok=1' | awk 'NR == 2 { print "skip() {"; print "	exit 0"; print "}" } { print }' |
		flag_ flag-exit-0-above refused rule "check-zz.sh:3: exit 0 without _ok=1"
	safe 'echo end' | flag_ flag-no-end refused rule "check-zz.sh:6: the last command is not _ok=1"
	safe '_ok=1' | grep -v '^_ok=0$' | flag_ flag-inherited refused rule "check-zz.sh:4: no _ok=0 right before"
	safe 'if x; then exit; fi' '_ok=1' | flag_ flag-exit-bare refused rule "check-zz.sh:6: exit 0 without _ok=1"
	# a flag that hides a failure
	safe 'case $x in' 'a) x ;;' 'b) y && echo ok ;;' 'esac' '_ok=1' | flag_ flag-hides-arm refused rule "check-zz.sh:9: _ok=1 after a list with &&"
	safe 'x && y' '_ok=1' | flag_ flag-hides-list refused rule "check-zz.sh:6: _ok=1 after a list with &&"
	safe 'if x; then' '	y' 'fi && _ok=1' | flag_ flag-hides-block refused rule "check-zz.sh:8: a whole block stands before && _ok=1"
	safe 'x' '_ok=1' | sed 's/^set -eu$/set -u/' | flag_ flag-hides-last refused rule "check-zz.sh:7: _ok=1 as a command of its own without set -e"
	while IFS= read -r how; do
		printf '%b\n' "$how" > "$tmp/how"
		safe "$(cat "$tmp/how")" '_ok=1' | flag_ "flag-hides: $how" refused rule "_ok=1 after a list with &&, a !, a [[ ]] or a (( ))"
	done <<- 'EOF'
		[[ a = b ]]
		((0))
		! true
		! true | cat
		if x; then [[ a = b ]]; fi
		if x; then ((0)); fi
		if x; then ! true; else y; fi
		if x; then\n\t! true\nfi
		{ ! true; }
		{ false && echo; }
		{\n\tfalse && echo\n}
		false && { echo a; echo b; }
		false && {\n\techo a\n}
		for i in 1; do false && echo; done
		case a in a) false && echo ;; esac
		false &&\n\techo ok
		false && echo ok | cat
	EOF
	while IFS= read -r how; do
		printf '%b\n' "$how" > "$tmp/how"
		safe "$(cat "$tmp/how")" '_ok=1' | flag_ "flag-hides-not: $how" passes rule "ok (1 scripts)"
	done <<- 'EOF'
		if x && y; then z; fi
		f() { x && y; }
		g() {\n\t! x\n}
		! x || exit 1
		[[ a = b ]] || exit 1
		x || {\n\ty\n}
		x && y ||\n\texit 1
		(! x)
		x "$((1 + 1))"
	EOF
	# a handler that could act on a path from the root is not run. These
	# only list, and only say what they were given
	flaglist() { safe "$@" | sed 's/rm -rf "${d:?}"/ls -d "$w"\/*/'; }
	flaglist '_ok=1' | flag_ flag-bare-path refused rule 'check-zz.sh:5: $w right before a path or a pattern in the EXIT trap: empty, it would name / : write ${w:?}'
	flaglist '_ok=1' | flag_ flag-bare-path-run refused run 'check-zz.sh:5: (not run) $w right before a path'
	safe '_ok=1' | sed 's/rm -rf "${d:?}"/end/' | awk '/^_ok=0/ { print "end() { ls -d \"${w%x}\"/a; }" } { print }' |
		flag_ flag-bare-path-function refused run 'check-zz.sh:6: (not run) ${w%x} right before a path'
	safe '_ok=1' | sed 's/rm -rf "${d:?}"/[ -n "$w" ] || exit 1/; s/^trap .*/f() { &; }/' |
		flag_ flag-run-variable passes run "ok: 1 traps of 1 scripts"
	safe '_ok=1' | sed "s|^d=.*|d='$tmp/outside'|; s/rm -rf \"\\\${d:?}\"/echo x > \"\${d:?}\"/" |
		flag_ flag-run-outside passes run "; 0 by their script's own head"
	[ ! -e "$tmp/outside" ] || die "flag-run-outside: a handler wrote outside the scratch directory"
	# a subshell with a trap of its own, and one that a function gives it
	safe 'f() (' '	_ok=0' "	$flagtrap" '	if x; then' '		return' '	fi' '	_ok=1' ')' '_ok=1' |
		flag_ flag-sub-return refused rule "check-zz.sh:10: return without _ok=1"
	safe '(' '	_ok=0' "	$flagtrap" '	exit 0' ')' '_ok=1' | flag_ flag-sub-exit refused rule "check-zz.sh:9: exit without _ok=1"
	safe "start() { _ok=0; $flagtrap; }" '(' '	start' '	echo end' ')' '_ok=1' |
		flag_ flag-sub-end refused rule "check-zz.sh:9: a subshell with an EXIT trap whose last command is not _ok=1"
	safe "start() { _ok=0; $flagtrap; }" '(' '	start' '	g() { return; }' '	x || exit' '	if y; then _ok=1; exit 0; fi' '	case $z in' '	exit) echo ;;' '	esac' '	_ok=1' ')' '_ok=1' |
		flag_ flag-sub-safe passes rule "ok (1 scripts)"
	awk 'NR > 1 { if ($0 == "        return") sub(/ && _ok=1$/, "", held); print held } { held = $0 } END { print held }' scripts/pins.sh |
		flag_ flag-real-return refused rule "return without _ok=1 right before it, in a subshell with an EXIT trap"
	printf '%s\n' '#!/bin/sh' "$flagtop" 'mkfifo "$d/f"; read -r x < "$d/f"' "$flagset" "$flagtrap" '_ok=1' | EXITFLAG_LIMIT=1 \
		flag_ flag-run-hangs refused run "check-zz.sh:6: (head) it did not come to its end in 1 s"
	printf '%s\n' '#!/bin/sh' 'set -u' 'echo $((a + 1))' | flag_ flag-no-trap refused rule "check-zz.sh:2: set -u without -e and no EXIT trap"
	# a real one, back in the form it had
	sed "s|^trap .* EXIT\$|trap 'rm -f \"\$tmp\"' EXIT|" tests/check-doc-links.sh |
		flag_ flag-real-unsafe refused rule "an EXIT trap that does not read the flag"

	# how the form ends, on both shells: status, and the directory gone
	# (a signal ignored when this check started, as INT is under the merge
	# gate, stays ignored in every shell: its line is then left out)
	while read -r want how; do
		case $how in kill*)
			if sh -c "$how" 2> /dev/null; then
				printf '%s: selftest: flag-ends: %s: skipped: the signal is ignored here\n' "$me" "$how"
				continue
			fi ;;
		esac
		safe "$how" 'echo "went on"' '_ok=1' > "$tmp/ends"
		for sh in /bin/sh /bin/bash; do
			mkdir "$tmp/ends.d"
			_got=0
			env "_ok=1" FLAG_DIR="$tmp/ends.d" "$sh" "$tmp/ends" > "$tmp/out" 2>&1 || _got=$?
			[ "$_got" -eq "$want" ] || die "flag-ends: $how: $sh ended with status $_got, not $want"
			[ ! -d "$tmp/ends.d" ] || die "flag-ends: $how: $sh left the scratch directory"
		done
		printf '%s: selftest: flag-ends: %s: status %s\n' "$me" "$how" "$want"
	done 2> /dev/null <<- 'EOF' # (the shell names each signal there)
		0 :
		1 echo "$no_such_variable"
		1 echo $((no_such_variable + 1))
		1 false
		4 (exit 4)
		3 exit 3
		129 kill -HUP $$
		130 kill -INT $$
		143 kill -TERM $$
	EOF
}

# ---- the tree --------------------------------------------------------------
python3 -I tests/lib/exitflag.py rule . || exit 1
python3 -I tests/lib/exitflag.py run . || exit 1
judge . judge || exit 1
echo "$me: ok ($(wc -l < "$tmp/all" | tr -d ' ') files, $(grep -vc '^#' "$base") lines)"
_ok=1
