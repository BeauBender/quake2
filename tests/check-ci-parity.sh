#!/bin/sh
# Invariant (FIX115, review findings AR-01 and AR-02): CI runs the gate's
# invariants, and a check that cannot run says so as a failure wherever it is
# required to run.
#
# (a) Every tests/check-*.sh is named in exactly one of two lists:
#     tests/ci-checks.txt, the checks the invariants job of
#     .github/workflows/macos.yml runs (through scripts/ci-checks.sh), one
#     name per line; or tests/ci-local-only.txt, the checks that run on the
#     build host's gate only, one "name: reason" per line, the reason not
#     empty. Every name in a list is an existing check, and is listed once.
#     So a new check is refused until it is placed in one of them. Both lists
#     are read alike: a "#" starts a comment, blanks (space, tab) around a
#     name are dropped, blank lines are skipped, and a carriage return
#     anywhere is refused. A line of tests/ci-checks.txt is one name, with no
#     blank and no ":" in it; scripts/ci-checks.sh --list prints the names it
#     reads, and they must be the names read here.
# (b) .github/workflows/macos.yml, parsed by ruby's yaml as
#     tests/check-workflow-pins.sh parses it (so every quoting of a key
#     counts as YAML reads it), has one or two steps, each in a job of its
#     own, whose run, stripped, is scripts/ci-checks.sh and nothing else (no
#     "|| true", no env prefix, no comment); a run that names it with
#     anything else is refused. No such step has an if or a
#     continue-on-error key, and no such job has either, but for the two
#     if: lines of tests/check-ci-map.sh: on invariants_macos (TASK355,
#     TASK365: skipped only when pull request runs passed what it would test), and
#     on the job invariants_macos_harness whose step sets CI_CHECKS_GROUP
#     harness (PERF4: skipped then, on a pull request whose selection
#     chose no harness check, and for a change of texts only, PERF16). The matrix of
#     invariants_macos is each group of tests/ci-map.txt but harness, once,
#     and its step runs that group: check-ci-map holds this too, but runs in
#     one of those jobs (PERF13). Every
#     actions/checkout step of the job has fetch-depth 0 (tests/check-cvar-
#     docs.sh reads the upstream base commit and fails on a shallow clone)
#     and persist-credentials false. Each of those jobs has the runs-on: line
#     of tests/check-ci-map.sh (PERF15; TASK356: the first image at every
#     attempt of the schedule; PERF16: Linux for the legs fast2 and ios of a
#     change of texts only, which run no check). CHECK_IOS_REQUIRE is 1 in the step's
#     env, or, when the step does not set it, in the job's. No ruby on PATH,
#     a ruby that cannot load yaml, or a file it cannot parse is a failure,
#     here and in CI alike.
# (c) A lint of the shape of the skips: every skip line of a
#     tests/check-*.sh has a guard of the right shape before it, or is
#     allowed by tests/ci-skip-allow.txt with a reason. It reads the shell
#     with a small reader of its own (quotes, comments, here-documents,
#     separators), not a shell parser, so it checks how a guard is written,
#     not that it works. That a skip fails under its <NAME>_REQUIRE=1 is
#     shown only by a forced-skip run: the check run with the tool it needs
#     missing and the variable set (docs/runbook/FIX115.md).
#     A skip line is a command line, not a comment and not in a here-document
#     (a <<WORD outside quotes and comments, not a <<< here-string; one never
#     closed is refused, as is a quote, a subshell or a case never closed),
#     that prints text holding "skip" in any case
#     through echo, printf or a function of the file that prints its
#     arguments, whatever redirection comes first (>&2 echo), to the terminal
#     (not into a file or a pipe; >/dev/stderr, >/dev/tty and >&N are the
#     terminal), and is not a failure. A failure, on that line or the next,
#     is an exit or return with a literal status 1 to 9, or a fail*=
#     assignment of a literal non-zero number, not behind a && or ||; so not
#     exit $var, fail=0, fails=0 or [ ... ] || exit 1.
#     The guard is a [ or test command that reads a <NAME>_REQUIRE variable
#     as an expansion (${X_REQUIRE or $X_REQUIRE; the name inside a string
#     does not count), on that line or above it in the same branch (up to the
#     if, else, case arm or { that opens it, never past a closed one, at most
#     15 lines), and that gates a branch that fails: the command after its
#     || or &&, the { } group there, or the then branch of its if, holds on
#     its own level a failure as above or a call to a function of the file
#     whose body holds one. So a guard that only prints (|| echo required), a
#     bare exit, an inverted guard (= 1 ] && <skip>, a skip in the then
#     branch) and a helper that only counts (check-bench's bad, whose test
#     fails by its status) are refused. FIX396: the guard starts its chain
#     (one after a && or ||, or in a subshell or a { } group after one, may
#     never run), and its failure is in no ( ) subshell (whose exit ends
#     only the subshell: ( exit 1 ), or the whole guard inside one); a guard
#     test in a subshell, ( [ ... ] ) || { exit 1; }, still counts. A ( opens
#     a subshell and a ) closes it, but for the ( and ) of a case pattern; a
#     ${ } outside or inside a double-quoted string, and a $( ) inside one,
#     is read with its own quotes, on its line (${x%"${x#?}"}), and so is
#     the value of an assignment. An allow-list entry must match
#     exactly one line of its check: none (stale) or two or more is refused.
#     FIX307: an exit outside a function with status 0 (exit, exit 0,
#     exit 00, the status quoted or not) that a [, [[ or test reading a
#     variable in capitals keys skips the rest of its check, every case
#     when it comes first, whatever it prints: the line of that test is a
#     skip line that only an allow-list entry lets through. A
#     <NAME>_REQUIRE variable is a key like any other (a REQUIRE guard that
#     skips needs its entry, as check-image-decoder's FIX289 leaks guard
#     has), and so is a variable in capitals wherever the file assigns it.
#     The test keys it on any level that holds it, walking outward to the
#     top level: before it on its &&, || or | chain, a line that ends in &&
#     or || included, the chain read over a { } group, a ( ) subshell (and
#     along the chain inside it), an if, a loop or a case on it (FIX396);
#     before a { } group that holds it after a && or ||; in
#     the condition of an if or elif whose then branch holds it, or of one
#     before the elif or else branch that holds it; in the condition of a
#     while or until loop whose body holds it.
#     Not seen: a key read through a variable of the file (skip=$X, or
#     Y=$X, then [ -n "$skip" ]), in lower case or in capitals; a key in
#     lower case ([ -n "${ci:-}" ]); a key in a command other than [, [[
#     or test (if grep -q y "$X"), and a case word; an exit inside a
#     function that the top level calls; and an exit whose status is not
#     literal (exit $rc).
#     Flagged though it is no skip keyed on the environment, so each needs
#     an allow entry: a test of a variable in capitals that only the file
#     sets (FAILS=0, then [ "$FAILS" -ne 0 ] || exit 0), and an exit 0
#     inside a subshell or a command substitution under such a test
#     (( exit 0 ), or r=$( ... exit 0 )), which ends only the subshell.
#     What the lint does not see: a message held in a variable (msg=skipped;
#     echo "$msg"), text printed by cat from a here-document, a skip piped to
#     another command, a helper that prints through another helper, and a
#     guard that names a variable CI never sets.
#
# (d) FIX442: scripts/test.sh and scripts/ci-checks.sh hand their checks only
#     the variables of scripts/lib/gate-env.sh. Both run here, under sh and
#     dash, on a stub scheduler that prints its environment (cleared below);
#     its status and the caller's arguments must survive the second run.
#     The list also keeps every name in the env: of the steps of (b), of
#     their jobs and of the workflow.
#
# Then a self-test on scratch copies of those files (never the real tree):
# the copy passes, a guarded skip and a single-line allow-list entry pass,
# and each mutant is refused (see the list below).
#
# Needs sh, awk, sed, grep, cp and ruby (its yaml).
# Usage: tests/check-ci-parity.sh
set -eu
unset RUBYOPT RUBYLIB
me=check-ci-parity
cd "$(dirname "$0")/.."

# list_check <file> <ci|local>: prints every malformed line of a list
list_check() {
	awk -v kind="$2" '
		/\r/ { print "line " NR ": a carriage return"; next }
		{
			s = $0
			sub(/#.*/, "", s)
			sub(/^[ \t]+/, "", s)
			sub(/[ \t]+$/, "", s)
			if (s == "")
				next
			if (kind == "ci") {
				if (s ~ /[ \t:]/)
					print "line " NR ": \"" s "\" is not one name (no blank, no \":\")"
				next
			}
			n = index(s, ":")
			r = n ? substr(s, n + 1) : ""
			gsub(/[ \t]/, "", r)
			nm = n ? substr(s, 1, n - 1) : s
			sub(/[ \t]+$/, "", nm)
			if (r == "")
				print "line " NR ": " nm " has no reason (name: reason)"
			else if (nm ~ /[ \t]/ || nm == "")
				print "line " NR ": \"" nm "\" is not one name"
		}' "$1"
}

# list_names <file> <ci|local>: the names of a list (the part before ":" of
# a tests/ci-local-only.txt line)
list_names() {
	awk -v kind="$2" '
		/\r/ { next }
		{
			sub(/#.*/, "")
			if (kind != "ci")
				sub(/:.*/, "")
			sub(/^[ \t]+/, "")
			sub(/[ \t]+$/, "")
			if ($0 != "")
				print
		}' "$1"
}

# skips <file> <allow-list>: "<line>: <text>" for every skip line with no
# guard and no allow-list entry; "allow: ..." for an entry of this file that
# matches no skip line or more than one line; "0: ..." when the file cannot
# be read
skips() {
	awk -v name="${1##*/}" '
		# ev <type> <text> <op>: one event of the file: "c" a command, "k" a
		# keyword (if then else elif fi do done case esac), "{" or "}"; <op>
		# is the separator before it. FIX396: ED is the number of ( )
		# subshells open around it, ES the innermost one (0 for none), and EP
		# its separator on its chain: for the first command of a subshell or a
		# { } group, the separator before the subshell or the group
		function ev(type, txt, op) {
			ne++
			ET[ne] = type
			EX[ne] = txt
			EO[ne] = op
			EL[ne] = cl
			ED[ne] = nsub
			ES[ne] = ssub
			EP[ne] = (ssub && SF[ssub] == ne) ? SO[ssub] : (op == "{" && lg) ? EP[lg] : op
			if (type == "{")
				lg = ne
		}
		# subshell <blank> <op>: a ( opens a subshell; <op> is the separator
		# before it when nothing comes between them on its line, else "w" (a
		# $( or a name(), which starts no chain)
		function subshell(b, o) {
			ns++
			SF[ns] = ne + 1
			SO[ns] = !b ? "w" : (o == "(" && ssub && SF[ssub] == ne + 1) ? SO[ssub] : o
			SP[ns] = ssub
			UK[++nu] = "s"
			nsub++
			ssub = ns
		}
		# within <a> <b>: subshell <a> is <b> or one around it (0 is the top)
		function within(a, b) {
			for (; b; b = SP[b])
				if (b == a)
					return 1
			return !a
		}
		# a literal failure: exit or return 1 to 9, or fail*= a non-zero number
		function isfail(t) {
			return t ~ /^(exit|return)[ \t]+[1-9]([ \t\n;)]|$)/ || t ~ /^fail[A-Za-z0-9_]*=["\047]?[1-9][0-9]*["\047]?([ \t\n]|$)/
		}
		function word(t) {
			sub(/[ \t\n].*/, "", t)
			return t
		}
		function endseg(term, t, w, out, op, sf, kw) {
			# a line that ends in && or || continues the chain on the next
			# line: the separator stays for the next command
			if (term == "n" && cur ~ /^[ \t\n]*$/ && (pop == "&&" || pop == "||")) {
				cur = ""
				return
			}
			t = cur
			cur = ""
			out = !rd && !pipe
			rd = 0
			pipe = 0
			op = pop
			pop = term
			sf = 0
			sub(/\$$/, "", t)
			for (;;) {
				sub(/^[ \t\n]+/, "", t)
				if (isfail(t))
					sf = 1
				if (t ~ /^(exit|return)[ \t]+0/)
					X[cl] = 1
				if (match(t, /^(then|else|elif|do|if|while|until|!)([ \t\n]|$)/)) {
					kw = word(t)
					if (kw != "!")
						ev("k", kw, op)
					t = substr(t, RLENGTH + 1)
				} else if (match(t, /^[0-9]*[<>]+&?[0-9-]*[ \t]+/))
					t = substr(t, RLENGTH + 1)
				else if (match(t, /^[A-Za-z_][A-Za-z0-9_]*=("(\\.|[^"\\])*"|\047[^\047]*\047|[^ \t\n"\047])*[ \t]+/))
					t = substr(t, RLENGTH + 1)
				else
					break
			}
			# a failure counts unless a && or || makes it conditional
			if (sf && op != "&&" && op != "||")
				F[cl] = 1
			if (t ~ /^(fi|done|esac)([ \t\n;]|$)/) {
				ev("k", word(t), op)
				if (word(t) == "esac" && nu && UK[nu] == "c")
					nu--
				return
			}
			# a case: its patterns, each up to the ) that ends it, come
			# next (the first is in this segment when a ) ends it)
			if (t ~ /^case[ \t]/) {
				ev("k", "case", op)
				UK[++nu] = "c"
				UC[nu] = term != ")"
			}
			if (t == "" && !sf)
				return
			ev("c", t == "" ? "fail" : t, op)
			EF[ne] = sf
			w = word(t)
			if (w == "[" || w == "[[" || w == "test") {
				if (t ~ /\$\{?[A-Z][A-Z0-9_]*_REQUIRE/)
					EG[ne] = 1
				return
			}
			if (out && (w == "echo" || w == "printf" || (w in H))) {
				t = substr(t, length(w) + 1)
				gsub(/\$\{[^}]*\}/, "", t)
				gsub(/\$[A-Za-z_][A-Za-z0-9_]*/, "", t)
				if (tolower(t) ~ /skip/)
					S[cl] = 1
			}
		}
		# fails <event> <with-functions>: the branch that starts at <event>
		# (up to the else, elif, fi or } that ends it) fails unconditionally:
		# a literal failure, or with <with-functions> a call to a function of
		# FF, on its own level, not behind a && or || and not in a ( ) subshell
		# (FIX396: its exit ends only the subshell)
		function fails(s, usefn, e, d) {
			d = 0
			for (e = s; e <= ne; e++) {
				if (ET[e] == "{" || (ET[e] == "k" && (EX[e] == "if" || EX[e] == "case" || EX[e] == "do"))) {
					d++
					continue
				}
				if (ET[e] == "}" || (ET[e] == "k" && (EX[e] == "fi" || EX[e] == "esac" || EX[e] == "done"))) {
					if (!d)
						return 0
					d--
					continue
				}
				if (ET[e] == "k" && !d && (EX[e] == "else" || EX[e] == "elif"))
					return 0
				if (ET[e] != "c" || d || ED[e] || ((EO[e] == "&&" || EO[e] == "||") && e != s))
					continue
				if (EF[e] || (usefn && (word(EX[e]) in FF)))
					return 1
			}
			return 0
		}
		# isenv <event>: a [, [[ or test command that reads a variable in
		# capitals ($NAME or ${NAME), as the environment may set it, wherever
		# the file assigns it
		function isenv(e) {
			if (ET[e] != "c" || (word(EX[e]) != "[" && word(EX[e]) != "[[" && word(EX[e]) != "test"))
				return 0
			return EX[e] ~ /\$\{?[A-Z][A-Z0-9_]*/
		}
		# chainenv <event>: the line of a test that reads the environment
		# before <event> on its &&, || or | chain, the chain read through a
		# { } group (FIX392), a ( ) subshell, an if, a loop or a case in it
		# (FIX396), and the chain inside a subshell before it as well; 0 when
		# there is none
		function chainenv(e, p, d, g, op, id) {
			op = EP[e]
			while (op == "&&" || op == "||" || op == "|") {
				p = e - 1
				if (p < 1)
					return 0
				if (!within(ES[p], ES[e])) {
					# p ends a subshell closed before e: the chain in it,
					# then the one before the outermost such subshell
					if (isenv(p))
						return EL[p]
					if (g = chainenv(p))
						return g
					for (id = ES[p]; !within(SP[id], ES[e]); id = SP[id])
						;
					e = SF[id]
					op = SO[id]
					continue
				}
				if (ET[p] == "c") {
					if (isenv(p))
						return EL[p]
					e = p
				} else if (ET[p] == "}") {
					d = 0
					for (; p >= 1; p--) {
						if (ET[p] == "}")
							d++
						else if (ET[p] == "{" && !--d)
							break
					}
					if (p < 1)
						return 0
					e = p
				} else if (ET[p] == "k" && (e = opener(p)))
					;
				else
					return 0
				op = EP[e]
			}
			return 0
		}
		# opener <event>: the if, case, while, until or for that the fi, esac
		# or done at <event> closes; 0 when there is none
		function opener(p, c, o, d) {
			c = EX[p]
			o = c == "fi" ? "if" : c == "esac" ? "case" : c == "done" ? "do" : ""
			if (o == "")
				return 0
			d = 0
			for (p--; p >= 1; p--) {
				if (ET[p] != "k")
					continue
				if (EX[p] == c)
					d++
				else if (EX[p] == o && !d--)
					break
			}
			if (o == "do")
				for (p--; p >= 1 && !(ET[p] == "k" && (EX[p] == "while" || EX[p] == "until")) && !(ET[p] == "c" && word(EX[p]) == "for"); p--)
					;
			return p >= 1 ? p : 0
		}
		# envkey <event>: the line of a test that reads the environment and
		# keys the exit at <event> (FIX307), on any level that holds it: one
		# before it on its && or || chain, before a { } group that holds it
		# after a && or ||, in the condition of an if or elif whose then
		# branch holds it or of one before the elif or else branch that
		# holds it, or in the condition of a while or until loop whose body
		# holds it; the walk goes outward to the top level and stops at a
		# function body; 0 when there is none
		function envkey(x, e, d, g) {
			if (g = chainenv(x))
				return g
			d = 0
			for (e = x - 1; e >= 1; e--) {
				if (ET[e] == "}" || (ET[e] == "k" && (EX[e] == "fi" || EX[e] == "done" || EX[e] == "esac"))) {
					d++
					continue
				}
				if (ET[e] == "{" || (ET[e] == "k" && (EX[e] == "if" || EX[e] == "case" || EX[e] == "do"))) {
					if (d) {
						d--
						continue
					}
					if (ET[e] == "{") {
						if (EO[e] == ")")
							return 0
						if (g = chainenv(e))
							return g
					} else if (EX[e] == "do")
						for (e--; e >= 1 && !(ET[e] == "k" && (EX[e] == "while" || EX[e] == "until")) && !(ET[e] == "c" && word(EX[e]) == "for"); e--)
							if (isenv(e))
								return EL[e]
					continue
				}
				if (d || ET[e] != "k" || EX[e] != "then")
					continue
				for (e--; e >= 1 && !(ET[e] == "k" && (EX[e] == "if" || EX[e] == "elif")); e--)
					if (isenv(e))
						return EL[e]
			}
			return 0
		}
		# nest <line> <at> <lit>: the ) or } that closes the $( or ${ whose (
		# or { is at <at>, on the same line, read with its own quotes and the
		# $( ), $(( )) and ${ } in it (FIX396: "$(a "$b" | c)" is one string,
		# not two strings and a $b between them, and so are ${x%"${x#?}"} and
		# "${p%%"("*}"); with <lit>, a single quote in a ${ } is a plain
		# character, as in a double-quoted string; 0 when it does not close on
		# that line
		function nest(s, p, lit, o, x, d, c, j) {
			o = substr(s, p, 1)
			x = o == "(" ? ")" : "}"
			lit = lit && o == "{"
			d = 0
			for (; p <= length(s); p++) {
				c = substr(s, p, 1)
				if (c == "\\")
					p++
				else if (c == "\047" && !lit) {
					if (!(j = index(substr(s, p + 1), "\047")))
						return 0
					p += j
				} else if (c == "\"") {
					if (!(j = dquote(s, p)))
						return 0
					p = j
				} else if (c == "$" && substr(s, p + 1, 1) ~ /[({]/) {
					if (!(j = nest(s, p + 1, lit)))
						return 0
					p = j
				} else if (c == o)
					d++
				else if (c == x && !--d)
					return p
			}
			return 0
		}
		# dquote <line> <at>: the " that closes the double-quoted string whose
		# " is at <at>, on the same line, its $( ) and ${ } read by nest; 0
		# when it does not close on that line
		function dquote(s, p, c, j) {
			for (p++; p <= length(s); p++) {
				c = substr(s, p, 1)
				if (c == "\\")
					p++
				else if (c == "\"")
					return p
				else if (c == "$" && substr(s, p + 1, 1) ~ /[({]/) {
					if (!(j = nest(s, p + 1, 1)))
						return 0
					p = j
				}
			}
			return 0
		}
		function isclose(s) {
			return s ~ /^[ \t]*(fi|done|esac|\}|;;)([ \t;)]|$)/ || s ~ /;;[ \t]*$/
		}
		function isopen(s) {
			return s ~ /(^|[ \t;])(then|else|do|\{)[ \t]*$/ || s ~ /^[ \t]*(else|elif)([ \t]|$)/ || s ~ /^[ \t]*[^ \t(#][^()]*\)[ \t]*$/
		}
		FILENAME == ARGV[1] {
			if ($0 ~ /^[ \t]*(#|$)/)
				next
			n = index($0, "|")
			if (!n)
				next
			r = substr($0, n + 1)
			m = index(r, "|")
			if (m && substr($0, 1, n - 1) == name) {
				na++
				ap[na] = substr(r, 1, m - 1)
			}
			next
		}
		{ L[++nl] = $0 }
		END {
			# helpers: the functions of the file that print their arguments
			for (i = 1; i <= nl; i++) {
				if (!match(L[i], /^[ \t]*[A-Za-z_][A-Za-z0-9_]*[ \t]*\(\)/))
					continue
				fn = substr(L[i], RSTART, RLENGTH)
				gsub(/[ \t()]/, "", fn)
				body = L[i]
				if (L[i] !~ /\}[ \t;]*$/)
					for (j = i + 1; j <= nl && j <= i + 40; j++) {
						body = body "\n" L[j]
						if (L[j] ~ /^[ \t]*\}[ \t]*$/)
							break
					}
				if (body ~ /(echo|printf)[^\n]*\$[*@1]/ && body !~ /fail[A-Za-z]*=|exit[ \t]+1/)
					H[fn] = 1
			}
			q = ""
			hd = ""
			cur = ""
			pop = "n"
			cl = 0
			for (i = 1; i <= nl; i++) {
				s = L[i]
				if (hd != "") {
					t = s
					if (hdt)
						sub(/^\t+/, "", t)
					if (t == hd)
						hd = ""
					continue
				}
				lq[i] = q
				cont = 0
				hp = ""
				for (k = 1; k <= length(s); k++) {
					c = substr(s, k, 1)
					if (q == "" && cur ~ /^[ \t\n]*$/ && c !~ /[ \t]/)
						cl = i
					if (q == "\047") {
						cur = cur c
						if (c == "\047")
							q = ""
						continue
					}
					if (q == "\"") {
						cur = cur c
						if (c == "\\") {
							k++
							cur = cur substr(s, k, 1)
						} else if (c == "$" && substr(s, k + 1, 1) ~ /[({]/ && (j = nest(s, k + 1, 1))) {
							cur = cur substr(s, k + 1, j - k)
							k = j
						} else if (c == "\"")
							q = ""
						continue
					}
					if (c == "\\" && k == length(s)) {
						cont = 1
						continue
					}
					if (c == "\\") {
						cur = cur c substr(s, k + 1, 1)
						k++
						continue
					}
					if (c == "\047" || c == "\"") {
						q = c
						cur = cur c
						continue
					}
					if (c == "#" && (cur == "" || cur ~ /[ \t\n]$/))
						break
					if (c == "$" && substr(s, k + 1, 1) == "{" && ((j = nest(s, k + 1, 0)) || (j = index(substr(s, k), "}") + k - 1) >= k)) {
						cur = cur substr(s, k, j - k + 1)
						k = j
						continue
					}
					# a here-string (<<<) is no here-document (FIX396)
					if (c == "<" && substr(s, k + 1, 2) == "<<") {
						cur = cur "<<<"
						k += 2
						continue
					}
					# a here-document, outside quotes and comments: its body
					# starts on the next line
					if (c == "<" && substr(s, k + 1, 1) == "<") {
						r = substr(s, k + 2)
						if (hp == "" && match(r, /^-?[ \t]*["\047\\]?[A-Za-z_][A-Za-z0-9_]*/)) {
							hp = substr(r, 1, RLENGTH)
							hdt = (hp ~ /^-/)
							sub(/^-?[ \t]*["\047\\]?/, "", hp)
						}
						cur = cur "<<"
						k++
						continue
					}
					if (c == ">" && substr(s, k + 1, 1) != "&") {
						r = substr(s, k + 1)
						sub(/^>?[ \t]*/, "", r)
						if (r !~ /^\/dev\/(stdout|stderr|tty)([ \t;|&)]|$)/)
							rd = 1
					}
					if ((c == "|" || c == "&") && substr(s, k + 1, 1) == c) {
						endseg(c c)
						k++
						continue
					}
					if (c == "|")
						pipe = 1
					if (c == "&" && cur ~ /[<>]$/) {
						cur = cur c
						continue
					}
					if (index(";|&(){}", c)) {
						o = pop
						# FIX396: a ( opens a subshell and a ) closes it, but
						# for the ( and the ) around a case pattern
						b = cur
						sub(/^[ \t\n]+/, "", b)
						cp = nu && UK[nu] == "c" && UC[nu]
						if (c == ")")
							cp = b ~ /^((then|else|elif|do|if|while|until|!)[ \t\n]+)*case[ \t\n]/ || (cp && b !~ /^esac([ \t\n]|$)/)
						endseg(c)
						if (c == "{" || c == "}")
							ev(c, "", o)
						else if (c == "(" && !(cp && b == ""))
							subshell(b == "", o)
						else if (c == ")" && cp)
							UC[nu] = 0
						else if (c == ")" && nu && UK[nu] == "s") {
							nu--
							nsub--
							ssub = SP[ssub]
						} else if (c == ";" && nu && UK[nu] == "c" && index(";&", substr(s, k + 1, 1)))
							UC[nu] = 1
						continue
					}
					cur = cur c
				}
				if (q == "" && !cont)
					endseg("n")
				else
					cur = cur "\n"
				if (hp != "")
					hd = hp
			}
			if (q != "")
				print "0: a quote opened here is never closed, so the skip lines cannot be read"
			if (hd != "")
				print "0: a here-document (<<" hd ") is never closed, so the skip lines cannot be read"
			if (nu)
				print "0: a " (UK[nu] == "c" ? "case" : "( subshell") " is never closed, so the skip lines cannot be read"
			# the functions that fail: name() { ... } with a literal failure
			# on the level of its body
			for (e = 2; e <= ne; e++)
				if (ET[e] == "{" && EO[e] == ")" && ET[e - 1] == "c" && EX[e - 1] ~ /^[A-Za-z_][A-Za-z0-9_]*$/ && fails(e + 1, 0))
					FF[EX[e - 1]] = 1
			# the guards: a [ or test that reads a <NAME>_REQUIRE variable and
			# gates a branch that fails (after || or &&, or the then of an if)
			# and starts its chain (FIX396: after a && or || it may never run;
			# in a subshell, the chain the subshell starts)
			for (e = 1; e <= ne; e++) {
				if (!(e in EG))
					continue
				if (EP[e] == "&&" || EP[e] == "||")
					continue
				ok = 0
				if (e < ne && (EO[e + 1] == "||" || EO[e + 1] == "&&")) {
					if (ET[e + 1] == "c")
						ok = !ED[e + 1] && (EF[e + 1] || (word(EX[e + 1]) in FF))
					else if (ET[e + 1] == "{")
						ok = fails(e + 2, 1)
				} else if (e > 1 && ET[e - 1] == "k" && (EX[e - 1] == "if" || EX[e - 1] == "elif")) {
					for (t = e + 1; t <= ne && !(ET[t] == "k" && EX[t] == "then"); t++)
						;
					if (t <= ne)
						ok = fails(t + 1, 1)
				}
				if (ok)
					G[EL[e]] = 1
			}
			# FIX307: an exit 0 outside a function that a test of the
			# environment keys skips what follows it, every case of a check
			# when it comes first; the line of that test is a skip line that
			# only an allow-list entry lets through (no <NAME>_REQUIRE guard)
			sd = 0
			fd = 0
			for (e = 1; e <= ne; e++) {
				if (ET[e] == "{") {
					fs[++sd] = (EO[e] == ")" && e > 1 && ET[e - 1] == "c" && EX[e - 1] ~ /^[A-Za-z_][A-Za-z0-9_]*$/)
					fd += fs[sd]
				} else if (ET[e] == "}") {
					if (sd) {
						fd -= fs[sd]
						sd--
					}
				} else if (!fd && ET[e] == "c" && word(EX[e]) == "exit") {
					# exit, exit 0 or exit 00, quoted or not, a redirection
					# after it aside
					t = EX[e]
					sub(/[ \t\n]+[0-9]*[<>].*/, "", t)
					gsub(/["\047]/, "", t)
					if (t ~ /^exit([ \t\n]+0+)?[ \t\n]*$/ && (g = envkey(e)))
						K[g] = 1
				}
			}
			for (k = 1; k <= na; k++) {
				nm = 0
				for (i = 1; i <= nl; i++)
					if (index(L[i], ap[k]))
						nm++
				if (nm > 1)
					print "allow: the entry \"" ap[k] "\" matches " nm " lines (an entry matches exactly one)"
			}
			for (i = 1; i <= nl; i++) {
				if ((i in F) || (!(i in X) && ((i + 1) in F) && !isopen(L[i + 1]) && !isclose(L[i + 1])))
					continue
				if (!(i in S))
					continue
				al = 0
				for (k = 1; k <= na; k++)
					if (index(L[i], ap[k])) {
						al = 1
						used[k] = 1
					}
				ok = 0
				for (j = i; j >= 1 && j >= i - 15; j--) {
					if (j < i && lq[j] == "" && isclose(L[j]))
						break
					if (j in G) {
						ok = 1
						break
					}
					if (j < i && lq[j] == "" && isopen(L[j]))
						break
				}
				if (!ok && !al) {
					s = L[i]
					sub(/^[ \t]*/, "", s)
					print i ": " s
				}
			}
			for (i = 1; i <= nl; i++) {
				if (!(i in K))
					continue
				al = 0
				for (k = 1; k <= na; k++)
					if (index(L[i], ap[k])) {
						al = 1
						used[k] = 1
					}
				if (!al) {
					s = L[i]
					sub(/^[ \t]*/, "", s)
					print i ": " s " (an exit 0 keyed on the environment)"
				}
			}
			for (k = 1; k <= na; k++)
				if (!(k in used))
					print "allow: the entry \"" ap[k] "\" matches no skip line"
		}
	' "$2" "$1"
}


# jobs_ok <workflow> <map>: the workflow, parsed by ruby's yaml as
# tests/check-workflow-pins.sh parses it, has one or two steps, in two jobs,
# whose run is scripts/ci-checks.sh and nothing else; no such step or job has
# an if or a continue-on-error key, but for the one if: of each job (see
# (b) above); every actions/checkout step of the job has
# fetch-depth 0 and persist-credentials false; CHECK_IOS_REQUIRE is 1 in the
# step's env (or, when the step does not set it, the job's). No ruby, or a
# ruby that cannot load yaml or parse the file, is a failure.
jobs_prog='
begin
  require "yaml"
rescue LoadError
  puts "ruby cannot load its yaml library; nothing was checked"
  exit 3
end
RUN = "scripts/ci-checks.sh"
$bad = false
def err(m)
  puts m
  $bad = true
end
def map(v)
  v.is_a?(Hash) ? v : {}
end
def has(h, k)
  h.keys.any? { |x| x.to_s == k }
end
begin
  tree = YAML.safe_load(File.read(ARGV[0]), permitted_classes: [], aliases: true)
rescue StandardError => e
  puts "cannot be read as YAML (" + e.class.to_s + "); nothing was checked"
  exit 1
end
hits = []
map(map(tree)["jobs"]).each do |jn, job|
  steps = map(job)["steps"]
  next unless steps.is_a?(Array)
  steps.each do |st|
    r = map(st)["run"]
    next unless r.is_a?(String)
    if r.strip == RUN
      hits << [jn.to_s, job, st]
    elsif r.include?(RUN)
      err("job " + jn.to_s + ": a step names " + RUN + " but its run is not that line alone: " + r.strip.inspect[0, 120])
    end
  end
end
if hits.empty?
  err("no job runs " + RUN + " (a step whose run is that line alone)")
elsif hits.length > 2
  err(hits.length.to_s + " steps run " + RUN + "; one or two must (invariants_macos and invariants_macos_harness)")
elsif hits.map { |h| h[0] }.uniq.length != hits.length
  err("two steps of one job run " + RUN)
end
# The job-level if: each of the two jobs has: skipped when pull request runs
# passed what it would test (TASK355, TASK365) and, the harness job alone, on a pull
# request whose selection chose no harness check (PERF4)
MIF = "${{ !cancelled() && needs.same_tree.outputs.run != \x27false\x27 }}"
HIF = "${{ !cancelled() && needs.same_tree.outputs.run != \x27false\x27 && needs.same_tree.outputs.text != \x27true\x27 && (github.event_name != \x27pull_request\x27 || needs.harness_select.outputs.run != \x27false\x27) }}"
# The image of a macOS job: macos-latest on an odd attempt, macos-15 on an
# even one (PERF15), but macos-latest at every attempt of the schedule (TASK356)
RUNS = "${{ github.event_name != \x27schedule\x27 && (" + %w[2 4 6 8 0].map { |d| "endsWith(github.run_attempt, \x27" + d + "\x27)" }.join(" || ") + ") && \x27macos-15\x27 || \x27macos-latest\x27 }}"
# For a change of texts only the legs that run no check are on Linux (PERF16)
IDLE = RUNS.sub("${{ ", "${{ needs.same_tree.outputs.text == \x27true\x27 && matrix.group != \x27fast\x27 && \x27ubuntu-latest\x27 || ")
# The groups of the two-word lines "<group> <check>"; a harness line has three
grp = File.readlines(ARGV[1]).map { |l| l.sub(/#.*/m, "").split }.select { |f| f.length == 2 && f[1].start_with?("check-") }.map(&:first).uniq.sort
hits.length <= 2 && hits.each do |jn, job, st|
  if jn == "invariants_macos"
    m = map(map(job["strategy"])["matrix"])
    err("the matrix of invariants_macos is not each group of tests/ci-map.txt but harness, once: " + grp.join(", ")) unless m.keys == ["group"] && m["group"].is_a?(Array) && m["group"].sort == grp
    err("invariants_macos does not run the group of its matrix") unless map(st["env"])["CI_CHECKS_GROUP"] == "${{ matrix.group }}"
  end
  p = "job " + jn + ": "
  if has(job, "if")
    jif = job.find { |k, _| k.to_s == "if" }[1]
    hok = jn == "invariants_macos_harness" && jif == HIF && map(st["env"])["CI_CHECKS_GROUP"] == "harness"
    hok ||= jn == "invariants_macos" && jif == MIF
    err(p + "runs " + RUN + " under a job-level if: (a condition can skip it)") unless hok
  end
  err(p + "runs " + RUN + " with a runs-on: that is not the one of tests/check-ci-map.sh") unless job["runs-on"] == (jn == "invariants_macos" ? IDLE : RUNS)
  err(p + "runs " + RUN + " with a job-level continue-on-error: (its failure would not fail the run)") if has(job, "continue-on-error")
  err(p + "the step that runs " + RUN + " has an if: (a condition can skip it)") if has(st, "if")
  err(p + "the step that runs " + RUN + " has continue-on-error: (its failure would not fail the job)") if has(st, "continue-on-error")
  cos = job["steps"].select { |s| map(s)["uses"].is_a?(String) && s["uses"].downcase.start_with?("actions/checkout@") }
  err(p + "runs " + RUN + " on a shallow checkout (no actions/checkout step)") if cos.empty?
  cos.each do |s|
    w = map(s["with"])
    err(p + "runs " + RUN + " on a shallow checkout (an actions/checkout step without fetch-depth: 0)") unless [0, "0"].include?(w["fetch-depth"])
    err(p + "an actions/checkout step keeps its token (no persist-credentials: false)") unless [false, "false"].include?(w["persist-credentials"])
  end
  se = map(st["env"])
  v = se.key?("CHECK_IOS_REQUIRE") ? se["CHECK_IOS_REQUIRE"] : map(job["env"])["CHECK_IOS_REQUIRE"]
  err(p + "runs " + RUN + " without CHECK_IOS_REQUIRE: 1 in that step or job env:") unless [1, "1"].include?(v)
end
exit($bad ? 1 : 0)
'
jobs_ok() {
	if ! command -v ruby > /dev/null 2>&1; then
		echo "no ruby on PATH (its yaml parses the workflow); nothing was checked"
		return 1
	fi
	_s=0
	ruby --disable-gems -e "$jobs_prog" -- "$1" "$2" || _s=$?
	if [ "$_s" -gt 1 ]; then
		echo "ruby failed (status $_s); the workflow was not checked"
	fi
	[ "$_s" -eq 0 ]
}

tmp=$(mktemp -d "${TMPDIR:-/tmp}/ci-parity.XXXXXX") || exit 1
_ok=0
trap '_rc=$?; rm -rf "${tmp:?}"; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT
mkdir "$tmp/memo" || exit 1

# skips_once <file> <allow-list>: what skips prints. skips reads the file's
# name, its text and the allow list and nothing else, so for a name whose
# text and list are byte for byte those it was first asked about here the
# first answer is printed again (PERF8: each of the self-test's copies
# changes one file of some 75); anything else is read
skips_once() {
	_mm=$tmp/memo/${1##*/}
	if [ -f "$_mm.out" ] && cmp -s "$1" "$_mm.src" && cmp -s "$2" "$_mm.al"; then
		cat "$_mm.out" || echo "0: the kept answer could not be read"
		return
	fi
	skips "$1" "$2" > "$tmp/memo/new" || { echo "0: the reader of the skips failed"; return; }
	cat "$tmp/memo/new" || echo "0: the answer could not be read"
	# the answer is moved into place last and whole, and only the first is kept
	if [ ! -f "$_mm.out" ] && cp "$1" "$_mm.src" && cp "$2" "$_mm.al"; then
		mv "$tmp/memo/new" "$_mm.out"
	fi
}

# parity <root>: prints every problem of the tree at <root>; fails on any
parity() {
	_r=$1 _pf=0
	_ci=$_r/tests/ci-checks.txt _lo=$_r/tests/ci-local-only.txt _al=$_r/tests/ci-skip-allow.txt
	for _l in "$_ci" "$_lo" "$_al" "$_r/scripts/ci-checks.sh"; do
		[ -f "$_l" ] || { echo "$me: ${_l#"$_r"/} is missing"; return 1; }
	done
	# both lists are well formed
	_lc=$(list_check "$_ci" ci)
	if [ -n "$_lc" ]; then
		printf '%s\n' "$_lc" | sed "s|^|$me: tests/ci-checks.txt: |"
		_pf=1
	fi
	_lc=$(list_check "$_lo" local)
	if [ -n "$_lc" ]; then
		printf '%s\n' "$_lc" | sed "s|^|$me: tests/ci-local-only.txt: |"
		_pf=1
	fi
	# scripts/ci-checks.sh reads the names read here
	if ! _cl=$(env -i PATH="$PATH" sh "$_r/scripts/ci-checks.sh" --list 2>&1); then
		printf '%s\n' "$_cl" | sed "s|^|$me: scripts/ci-checks.sh --list: |"
		_pf=1
	elif [ "$_cl" != "$(list_names "$_ci" ci)" ]; then
		echo "$me: scripts/ci-checks.sh --list reads other names from tests/ci-checks.txt than this check"
		_pf=1
	fi
	# every listed name is a check, and is listed once
	for _n in $( (list_names "$_ci" ci; list_names "$_lo" local) | sort | uniq -d); do
		echo "$me: $_n is listed more than once in tests/ci-checks.txt and tests/ci-local-only.txt"
		_pf=1
	done
	for _n in $(list_names "$_ci" ci) $(list_names "$_lo" local); do
		case $_n in
			check-*.sh) [ -f "$_r/tests/$_n" ] || { echo "$me: $_n is listed but tests/$_n does not exist"; _pf=1; } ;;
			*) echo "$me: '$_n' in a list is not a tests/check-*.sh name"; _pf=1 ;;
		esac
	done
	# every allow-list entry names a check and gives a reason
	_ab=$(awk -F'|' '/^[ \t]*(#|$)/ { next } NF != 3 || $2 == "" || $3 !~ /[^ \t]/ { print "line " NR ": not <check>|<text>|<reason>"; next } { print "name " $1 }' "$_al")
	printf '%s\n' "$_ab" | while IFS= read -r _a; do
		case $_a in
			"name "*) [ -f "$_r/tests/${_a#name }" ] || echo "$me: tests/ci-skip-allow.txt names ${_a#name }, which is not a check" ;;
			?*) echo "$me: tests/ci-skip-allow.txt: $_a" ;;
		esac
	done | grep . && _pf=1
	# every check is listed, and its skips are guarded or allowed
	for _f in "$_r"/tests/check-*.sh; do
		[ -f "$_f" ] || continue
		_n=${_f##*/}
		if ! (list_names "$_ci" ci; list_names "$_lo" local) | grep -qxF "$_n"; then
			echo "$me: tests/$_n is neither in tests/ci-checks.txt (run in CI) nor in tests/ci-local-only.txt (with a reason)"
			_pf=1
		fi
		[ "$_n" != "$me.sh" ] || continue
		_s=$(skips_once "$_f" "$_al")
		if [ -n "$_s" ]; then
			printf '%s\n' "$_s" | sed "s|^allow: |tests/ci-skip-allow.txt: tests/$_n: |; s|^\([0-9]\)|tests/$_n:\1|; s|^tests/$_n:\([1-9][0-9]*:.*\)|tests/$_n:\1 (a skip with no <NAME>_REQUIRE guard that fails it, and not in tests/ci-skip-allow.txt)|; s|^|$me: |"
			_pf=1
		fi
	done
	_wf=$_r/.github/workflows/macos.yml
	if [ ! -f "$_wf" ]; then
		echo "$me: .github/workflows/macos.yml is missing"
		_pf=1
	elif ! _jo=$(jobs_ok "$_wf" "$_r/tests/ci-map.txt"); then
		printf '%s\n' "$_jo" | sed "s|^|$me: .github/workflows/macos.yml: |"
		_pf=1
	fi
	return $_pf
}

# step_env <workflow>: the names in the env: of each step that runs
# scripts/ci-checks.sh, of its job and of the workflow, one to a line
step_env() {
	ruby --disable-gems -e 'require "yaml"
		t = YAML.safe_load(File.read(ARGV[0]), permitted_classes: [], aliases: true)
		t["jobs"].each_value { |j| (j["steps"] || []).each { |s|
			puts [t, j, s].flat_map { |x| (x["env"] || {}).keys } if s["run"].to_s.strip == "scripts/ci-checks.sh" } }' -- "$1" | sort -u
}
step_names=$(step_env .github/workflows/macos.yml 2>&1) || :

# cleared <test.sh> <ci-checks.sh> <gate-env.sh>: runs both scripts in a scratch
# tree and prints each variable that reached the scheduler and should not have,
# or the other way round. Among the exported: a value whose second line looks
# like an assignment, a name that is readonly in bash or no name at all to
# unset, a function of bash, and allexport
cleared() {
	_ct=$tmp/clear _ck=$3
	rm -rf "${_ct:?}"
	mkdir -p "$_ct/scripts/lib" "$_ct/tests" "$_ct/bin" "$_ct/sh" "$_ct/dash" "$_ct/other/scripts"
	cp "$1" "$_ct/scripts/test.sh" && cp "$2" "$_ct/scripts/ci-checks.sh" && cp "$3" "$_ct/scripts/lib/gate-env.sh" || echo "no copy of $*"
	: > "$_ct/Makefile"
	echo 0 > "$_ct/rc" # the status of the stub scheduler
	echo check-a.sh > "$_ct/tests/ci-checks.txt"
	echo '#!/bin/sh' | tee "$_ct/tests/check-a.sh" > "$_ct/bin/make"
	printf '%s\n' '#!/bin/sh' "command awk 'BEGIN { for (n in ENVIRON) print \"<\" n \"=\" ENVIRON[n] \">\" }'" 'exit "$(cat rc)"' > "$_ct/scripts/gate-checks.sh"
	chmod +x "$_ct/tests/check-a.sh" "$_ct/bin/make" "$_ct/scripts/gate-checks.sh"
	_co="QFOPEN_ROOT QFOPEN_BASELINE QFOPEN_NO_SELFTEST DOCNAMES_NOSELF ZZ_MADE_UP zz_lower GIT_DIR MAKEFLAGS CHECK_ZZ_MUTANTS UID zz-odd.name GATE_ALL"
	_ci="CHECK_ZZ_REQUIRE CHECK_JOBS GATE_JOBS PROC_BOUND REQUIRE_GUARDS_WALL RM_CHECK_VERBOSE CC BENCH_STATE GITHUB_SHA SSH_AUTH_SOCK BENCH_LOCK_CPU BENCH_LOCK_TOKEN BENCH_LOCK_WAIT BENCH_STOP_GRACE GRANT_TOKEN SUPERVISE_LEDGER"
	# test.sh takes BENCH_LOCK_ENTRY away itself, and both GATE_ALL, which the
	# list keeps for test.sh to read (FIX557); ci-checks.sh refuses a made-up
	# CI_CHECKS_GROUP, and CI sets the names of its steps for a reason
	case " $(echo $step_names) " in
		*" CI_CHECKS_GROUP "*) ;;
		*) echo "the names in the env: of the workflow's steps cannot be read: $step_names" ;;
	esac
	for _cn in BENCH_LOCK_ENTRY GATE_ALL $step_names; do
		(. "$_ck" && gate_env_keep "$_cn") || echo "gate-env.sh does not keep $_cn"
	done
	for _cs in test.sh ci-checks.sh; do
		for _ch in sh dash; do
			command -v "$_ch" > /dev/null || continue
			ln -sf "$(command -v "$_ch")" "$_ct/$_ch/sh"
			_cw="scripts/$_cs under $_ch"
			set -- env -i HOME="$HOME" TMPDIR="$tmp" BENCH_LOCK=0 PATH="$_ct/$_ch:$_ct/bin:$PATH"
			"$@" sh "$_ct/scripts/$_cs" > "$_ct/none" 2>&1 || echo "$_cw fails with nothing to leave out"
			! grep "^$_cs: not handed" "$_ct/none" || echo "$_cw: that line, with nothing to leave out"
			for _cn in $_co; do set -- "$@" "$_cn=zz-hook"; done
			for _cn in $_ci; do set -- "$@" "$_cn=zz-kept"; done
			"$@" SHELLOPTS=allexport 'BASH_FUNC_awk%%=() { echo PATH; }' "ZZ_LINES=a
QFOPEN_ROOT=b
PATH=c" "TERM=zz-kept
ZZ_IN_TERM=d" sh "$_ct/scripts/$_cs" > "$_ct/out" 2>&1 || echo "$_cw fails: $(tail -n 1 "$_ct/out")"
			for _cn in $_co SHELLOPTS BASH_FUNC_awk%% ZZ_LINES; do
				! grep -q "^<$_cn=" "$_ct/out" || echo "$_cw hands the caller's $_cn to the checks"
			done
			for _cn in $_ci TERM; do
				grep -q "^<$_cn=zz-kept" "$_ct/out" || echo "$_cw does not hand $_cn to the checks"
			done
			case "$(grep "^$_cs: not handed" "$_ct/out") " in
				*zz-hook* | *zz-kept*) echo "$_cw prints a value" ;;
				*" QFOPEN_ROOT "*) ;;
				*) echo "$_cw does not say that it left QFOPEN_ROOT out" ;;
			esac
			echo 3 > "$_ct/rc"
			_cr=0
			"$@" sh "$_ct/scripts/$_cs" > "$_ct/out" 2>&1 || _cr=$?
			[ "$_cr" = 3 ] || echo "$_cw gives status $_cr for a scheduler that ends with 3"
			echo 0 > "$_ct/rc"
			[ "$_cs" = test.sh ] || [ "$("$@" sh "$_ct/scripts/$_cs" --list 2> /dev/null)" = check-a.sh ] ||
				echo "$_cw loses its argument --list"
			(cd "$_ct" && "$@" CDPATH="$_ct/other" sh "scripts/$_cs") > "$_ct/out" 2>&1 || echo "$_cw follows the caller's CDPATH to another tree"
			# a full disk (a file size limit stands in for it): bash cannot write
			# its here-document, so nothing may run. dash has it in a pipe and
			# cannot show that: there the names are cleared and the checks run
			case $(trap '' XFSZ; ulimit -f 0; "$@" sh "$_ct/scripts/$_cs" 2>&1 && echo "status 0" || echo "status $?") in
				*"<QFOPEN_ROOT="*) echo "$_cw hands the caller's QFOPEN_ROOT to the checks on a full disk" ;;
				*"nothing ran"*"status 2" | *"<CC=zz-kept>"*"status 0") ;;
				*) echo "$_cw neither stops with status 2 on a full disk nor runs the checks" ;;
			esac
		done
		# the list empty, then gone: nothing runs; gone with the Makefile, a
		# check's scratch copy of the script: it runs
		for _cn in ': >' 'rm -f'; do
			(cd "$_ct" && eval "$_cn scripts/lib/gate-env.sh")
			! "$@" sh "$_ct/scripts/$_cs" > "$_ct/out" 2>&1 && grep -q "^[a-z.-]*: .*gate-env.sh is missing or empty" "$_ct/out" && ! grep -q '^<' "$_ct/out" ||
				echo "scripts/$_cs runs with its keep list missing or empty ($_cn), or does not say so"
		done
		mv "$_ct/Makefile" "$_ct/m"
		"$@" sh "$_ct/scripts/$_cs" 2>&1 | grep -q '^<ZZ_MADE_UP=' || echo "scripts/$_cs does not run in a check's scratch copy"
		mv "$_ct/m" "$_ct/Makefile"
		cp "$_ck" "$_ct/scripts/lib/gate-env.sh"
	done
}

fail=0
if ! parity .; then
	fail=1
fi
_cl=$(cleared scripts/test.sh scripts/ci-checks.sh scripts/lib/gate-env.sh 2>&1)
if [ -n "$_cl" ]; then
	printf '%s\n' "$_cl" | sed "s|^|$me: |"
	fail=1
fi

# the self-test, on scratch copies
mutants=0
# copy <dir>: the files parity reads, copied to <dir>
copy() {
	mkdir -p "${1:?}/tests" "$1/.github/workflows" "$1/scripts"
	cp tests/check-*.sh tests/ci-checks.txt tests/ci-local-only.txt tests/ci-skip-allow.txt tests/ci-map.txt "$1/tests/"
	cp .github/workflows/macos.yml "$1/.github/workflows/"
	cp scripts/ci-checks.sh "$1/scripts/"
}
# check <dir> <line>...: writes the lines as <dir>/tests/check-y.sh, listed
# in tests/ci-checks.txt
check() {
	_d=$1
	shift
	copy "$tmp/$_d"
	printf '%s\n' '#!/bin/sh' "$@" > "$tmp/$_d/tests/check-y.sh"
	chmod +x "$tmp/$_d/tests/check-y.sh"
	echo check-y.sh >> "$tmp/$_d/tests/ci-checks.txt"
}
# after <file> <line> <new>: writes <new> after the first line equal to <line>
after() {
	AFTER_L=$2 AFTER_N=$3 awk '{ print } !d && $0 == ENVIRON["AFTER_L"] { print ENVIRON["AFTER_N"]; d = 1 } END { exit !d }' "$1" > "$1.new" || { echo "$me: selftest: no line '$2' in $1"; return 1; }
	mv "$1.new" "$1"
}
# swap <file> <line> <new>: writes <new> in place of the first line equal to
# <line>
swap() {
	SWAP_L=$2 SWAP_N=$3 awk '!d && $0 == ENVIRON["SWAP_L"] { print ENVIRON["SWAP_N"]; d = 1; next } { print } END { exit !d }' "$1" > "$1.new" || { echo "$me: selftest: no line '$2' in $1"; return 1; }
	mv "$1.new" "$1"
}
# swapjob <file> <job line> <line> <new>: swap, after the job's line
swapjob() {
	SWAP_J=$2 SWAP_L=$3 SWAP_N=$4 awk '$0 == ENVIRON["SWAP_J"] { j = 1 } j && !d && $0 == ENVIRON["SWAP_L"] { print ENVIRON["SWAP_N"]; d = 1; next } { print } END { exit !d }' "$1" > "$1.new" || { echo "$me: selftest: no line '$3' after '$2' in $1"; return 1; }
	mv "$1.new" "$1"
}
# refused <name> <expected text>...: the mutant in $tmp/<name> is refused,
# with a line that holds each <expected text>
refused() {
	_m=$1
	shift
	mutants=$((mutants + 1))
	if parity "$tmp/$_m" > "$tmp/$_m.out" 2>&1; then
		echo "$me: selftest: mutant $_m passed"
		fail=1
		return
	fi
	for _x; do
		if ! grep -qF -e "$_x" "$tmp/$_m.out"; then
			echo "$me: selftest: mutant $_m was refused, but no line says '$_x':"
			sed 's/^/  | /' "$tmp/$_m.out"
			fail=1
		fi
	done
}
# passes <name>: the copy in $tmp/<name> is accepted
passes() {
	if ! parity "$tmp/$1" > "$tmp/$1.out" 2>&1; then
		echo "$me: selftest: $1 is refused:"
		sed 's/^/  | /' "$tmp/$1.out"
		fail=1
	fi
}
wf=.github/workflows/macos.yml
if [ "$fail" = 0 ]; then
	copy "$tmp/base"
	passes base

	# a guarded skip, on its own line or after the branch's opening line
	check guarded 'if ! command -v zz >/dev/null 2>&1; then' '	[ "${CHECK_Y_REQUIRE:-0}" != 1 ] || { echo "check-y: CHECK_Y_REQUIRE=1 and no zz"; exit 1; }' '	echo "check-y: skipped: no zz"' '	exit 0' 'fi'
	passes guarded

	# (a) the lists
	copy "$tmp/unlisted"
	printf '#!/bin/sh\necho ok\n' > "$tmp/unlisted/tests/check-x.sh"
	refused unlisted "tests/check-x.sh is neither in"

	copy "$tmp/noreason"
	printf '#!/bin/sh\necho ok\n' > "$tmp/noreason/tests/check-x.sh"
	echo 'check-x.sh:' >> "$tmp/noreason/tests/ci-local-only.txt"
	refused noreason "check-x.sh has no reason"

	copy "$tmp/twice"
	list_names tests/ci-checks.txt ci | head -n 1 | sed 's/$/: listed twice/' >> "$tmp/twice/tests/ci-local-only.txt"
	refused twice "listed more than once"

	# a line the two readers used to read apart: this check took the name
	# before the ":", scripts/ci-checks.sh refused the line
	copy "$tmp/listcolon"
	sed 's/^check-doc-links\.sh$/check-doc-links.sh: run in CI/' tests/ci-checks.txt > "$tmp/listcolon/tests/ci-checks.txt"
	refused listcolon "tests/ci-checks.txt: line" "scripts/ci-checks.sh --list: ci-checks:"

	# a carriage return: dropped as a blank here before, kept as part of the
	# name there
	copy "$tmp/listcr"
	sed "s/^check-doc-links\.sh\$/check-doc-links.sh$(printf '\r')/" tests/ci-checks.txt > "$tmp/listcr/tests/ci-checks.txt"
	refused listcr "a carriage return" "scripts/ci-checks.sh --list: ci-checks:"

	# (c) skips: the first two are the round-1 mutants
	check skip 'if ! command -v zz >/dev/null 2>&1; then' '	echo "check-y: skipped: no zz"' '	exit 0' 'fi'
	refused skip "tests/check-y.sh:3:"

	check skip0 '[ -x /zz ] || { echo "check-y: zz not found, skipped"; exit 0; }'
	refused skip0 "tests/check-y.sh:2:"

	# the review's mutants: no exit 0 after the line
	check noexit 'if ! command -v zz >/dev/null 2>&1; then' '	echo "check-y: the zz test is skipped"' 'fi' 'echo ok'
	refused noexit "tests/check-y.sh:3:"

	# an unrelated _REQUIRE two lines above, as an assignment
	check other 'if ! command -v zz >/dev/null 2>&1; then' '	OTHER_REQUIRE=0' '	:' '	echo "skipped: no zz"; exit 0' 'fi'
	refused other "tests/check-y.sh:5:"

	# to standard error, the redirection first
	check stderr 'if ! command -v zz >/dev/null 2>&1; then' '	>&2 echo "check-z3: skipped: no zz"' '	exit 0' 'fi'
	refused stderr "tests/check-y.sh:3:"

	# through a helper that prints its arguments
	check helper 'say() { echo "check-y: $*"; }' 'if ! command -v zz >/dev/null 2>&1; then' '	say "skipped: no zz"' '	exit 0' 'fi'
	refused helper "tests/check-y.sh:4:"

	# no colon after the word, a : line before the exit
	check colon 'if ! command -v zz >/dev/null 2>&1; then' '	echo "zz test skipped (no zz)"' '	:' '	exit 0' 'fi'
	refused colon "tests/check-y.sh:3:"

	# the variable named only inside the message string
	check instring 'if ! command -v zz >/dev/null 2>&1; then' '	echo "check-y: skipped: no zz (${CHECK_Y_REQUIRE:-0} is not 1)"' '	exit 0' 'fi'
	refused instring "tests/check-y.sh:3:"

	# a guard in a branch that is closed before the skip
	check closed 'if [ "${CHECK_Y_REQUIRE:-0}" = 1 ]; then' '	:' 'fi' 'echo "check-y: skipped: no zz"' 'exit 0'
	refused closed "tests/check-y.sh:5:"

	# a quote the reader cannot close: refused, not read as no skip
	check unclosed 'echo "check-y: ok' 'echo "check-y: skipped: no zz"' 'exit 0'
	refused unclosed "tests/check-y.sh:0:"

	# the allow-list: an entry that matches no line, and one with no reason
	copy "$tmp/stale"
	echo 'check-doc-links.sh|no such skip line|a reason' >> "$tmp/stale/tests/ci-skip-allow.txt"
	refused stale "tests/ci-skip-allow.txt: tests/check-doc-links.sh: the entry"

	copy "$tmp/allownoreason"
	echo 'check-doc-links.sh|no such skip line|' >> "$tmp/allownoreason/tests/ci-skip-allow.txt"
	refused allownoreason "not <check>|<text>|<reason>"

	# (b) the workflow
	copy "$tmp/shallow"
	grep -v 'fetch-depth: 0' "$wf" > "$tmp/shallow/$wf"
	refused shallow "on a shallow checkout"

	# fetch-depth: 0 in the job, but not on its checkout step
	copy "$tmp/depthmoved"
	grep -v 'fetch-depth: 0' "$wf" > "$tmp/depthmoved/$wf"
	after "$tmp/depthmoved/$wf" '    - name: Invariants' '      with:
        fetch-depth: 0'
	refused depthmoved "on a shallow checkout"

	copy "$tmp/noios"
	grep -v 'CHECK_IOS_REQUIRE: ' "$wf" > "$tmp/noios/$wf"
	refused noios "without CHECK_IOS_REQUIRE"

	# CHECK_IOS_REQUIRE in the job, but on another step
	copy "$tmp/iosmoved"
	grep -v 'CHECK_IOS_REQUIRE: ' "$wf" > "$tmp/iosmoved/$wf"
	after "$tmp/iosmoved/$wf" '        persist-credentials: false' '    - name: Other
      env:
        CHECK_IOS_REQUIRE: 1
      run: true'
	refused iosmoved "without CHECK_IOS_REQUIRE"

	copy "$tmp/norun"
	grep -v 'scripts/ci-checks.sh' "$wf" > "$tmp/norun/$wf"
	refused norun "no job runs scripts/ci-checks.sh"

	copy "$tmp/jobif"
	mainif="    if: \${{ !cancelled() && needs.same_tree.outputs.run != 'false' }}"
	swapjob "$tmp/jobif/$wf" '  invariants_macos:' "$mainif" '    if: false'
	refused jobif "under a job-level if:"

	# PERF15: a re-run that asks for the first image again, in either job
	for j in invariants_macos invariants_macos_harness; do
		copy "$tmp/image-$j"
		sed "/^  $j:\$/,/^    steps:\$/s/'macos-15'/'macos-latest'/" "$wf" > "$tmp/image-$j/$wf"
		refused "image-$j" "job $j: runs scripts/ci-checks.sh with a runs-on: that is not"
	done
	# TASK356: a nightly run that asks for the second image on an even attempt
	copy "$tmp/image-nightly"
	sed "/^  invariants_macos:\$/,/^    steps:\$/s/github.event_name != 'schedule' && //" "$wf" > "$tmp/image-nightly/$wf"
	refused image-nightly "job invariants_macos: runs scripts/ci-checks.sh with a runs-on: that is not"

	# PERF16: the checks that read a text, on Linux
	copy "$tmp/image-text"
	sed "/^  invariants_macos:\$/,/^    steps:\$/s/ && matrix.group != 'fast'//" "$wf" > "$tmp/image-text/$wf"
	refused image-text "job invariants_macos: runs scripts/ci-checks.sh with a runs-on: that is not"

	copy "$tmp/jobcoe"
	after "$tmp/jobcoe/$wf" '  invariants_macos:' '    continue-on-error: true'
	refused jobcoe "job-level continue-on-error:"

	copy "$tmp/stepif"
	after "$tmp/stepif/$wf" '    - name: Invariants' '      if: false'
	refused stepif "step that runs scripts/ci-checks.sh has an if:"

	copy "$tmp/stepcoe"
	after "$tmp/stepcoe/$wf" '    - name: Invariants' '      continue-on-error: true'
	refused stepcoe "step that runs scripts/ci-checks.sh has continue-on-error:"

	# round 3: the keys in any quoting, as YAML reads them
	copy "$tmp/jobifq"
	swapjob "$tmp/jobifq/$wf" '  invariants_macos:' "$mainif" '    "if": false'
	refused jobifq "under a job-level if:"

	copy "$tmp/stepifq"
	after "$tmp/stepifq/$wf" '    - name: Invariants' '      "if": false'
	refused stepifq "step that runs scripts/ci-checks.sh has an if:"

	copy "$tmp/stepcoeq"
	after "$tmp/stepcoeq/$wf" '    - name: Invariants' "      'continue-on-error': true"
	refused stepcoeq "step that runs scripts/ci-checks.sh has continue-on-error:"

	# PERF13: no job for fast2, where check-ci-map runs, and one that runs fast
	copy "$tmp/matrix"
	swap "$tmp/matrix/$wf" '        group: [fast, fast2, ios]' '        group: [fast, ios]'
	refused matrix "the matrix of invariants_macos is not each group"
	copy "$tmp/matrixenv"
	swap "$tmp/matrixenv/$wf" '        CI_CHECKS_GROUP: ${{ matrix.group }}' '        CI_CHECKS_GROUP: fast'
	refused matrixenv "does not run the group of its matrix"

	# the harness job (PERF4): another if:, the if: on another group, and
	# a third job that runs the checks
	copy "$tmp/harnessif"
	swap "$tmp/harnessif/$wf" "    if: \${{ !cancelled() && needs.same_tree.outputs.run != 'false' && needs.same_tree.outputs.text != 'true' && (github.event_name != 'pull_request' || needs.harness_select.outputs.run != 'false') }}" '    if: false'
	refused harnessif "job invariants_macos_harness: runs scripts/ci-checks.sh under a job-level if:"
	copy "$tmp/harnessgroup"
	swap "$tmp/harnessgroup/$wf" '        CI_CHECKS_GROUP: harness' '        CI_CHECKS_GROUP: fast'
	refused harnessgroup "job invariants_macos_harness: runs scripts/ci-checks.sh under a job-level if:"
	copy "$tmp/thirdjob"
	printf '%s\n' '  third:' '    runs-on: macos-latest' '    steps:' '    - uses: actions/checkout@3d3c42e5aac5ba805825da76410c181273ba90b1' \
		'      with:' '        fetch-depth: 0' '        persist-credentials: false' '    - env:' '        CHECK_IOS_REQUIRE: 1' \
		'      run: scripts/ci-checks.sh' >> "$tmp/thirdjob/$wf"
	refused thirdjob "3 steps run scripts/ci-checks.sh"

	# the run line is scripts/ci-checks.sh alone, in both jobs (PERF4)
	copy "$tmp/ortrue"
	swap "$tmp/ortrue/$wf" '        scripts/ci-checks.sh' '        scripts/ci-checks.sh || true' &&
		swap "$tmp/ortrue/$wf" '        scripts/ci-checks.sh' '        scripts/ci-checks.sh || true'
	refused ortrue "its run is not that line alone" "no job runs scripts/ci-checks.sh"

	copy "$tmp/commented"
	swap "$tmp/commented/$wf" '        scripts/ci-checks.sh' '        true # scripts/ci-checks.sh' &&
		swap "$tmp/commented/$wf" '        scripts/ci-checks.sh' '        true # scripts/ci-checks.sh'
	refused commented "its run is not that line alone" "no job runs scripts/ci-checks.sh"

	copy "$tmp/envprefix"
	swap "$tmp/envprefix/$wf" '        scripts/ci-checks.sh' '        CHECK_IOS_REQUIRE=0 scripts/ci-checks.sh' &&
		swap "$tmp/envprefix/$wf" '        scripts/ci-checks.sh' '        CHECK_IOS_REQUIRE=0 scripts/ci-checks.sh'
	refused envprefix "its run is not that line alone" "no job runs scripts/ci-checks.sh"

	copy "$tmp/nopersist"
	grep -v 'persist-credentials: false' "$wf" > "$tmp/nopersist/$wf"
	refused nopersist "no persist-credentials: false"

	# (c) round 3: a <<EOF in a string or a comment is no here-document, and
	# one never closed is refused
	check hdstring 'echo "a <<EOF b"' 'if ! command -v zz >/dev/null 2>&1; then' '	echo "check-y: skipped: no zz"' '	exit 0' 'fi'
	refused hdstring "tests/check-y.sh:4:"

	check hdcomment '# like cat <<EOF' 'if ! command -v zz >/dev/null 2>&1; then' '	echo "check-y: skipped: no zz"' '	exit 0' 'fi'
	refused hdcomment "tests/check-y.sh:4:"

	check hdopen 'cat <<EOF' 'echo "check-y: skipped: no zz"'
	refused hdopen "tests/check-y.sh:0:"

	# a guard must fail: round 1's || bad then return 0 in check-bench,
	# where bad only counts and a test fails by its status
	check benchbad 'fails=0' 'bad() {' '	echo "check-y: $*"' '	fails=$((fails + 1))' '	if [ -n "$MUTANT" ]; then exit 1; fi' '}' 't_y() {' '	if ! command -v zz >/dev/null 2>&1; then' '		[ "${CHECK_Y_REQUIRE:-0}" != 1 ] || bad "t_y: CHECK_Y_REQUIRE=1 and no zz"' '		echo "check-y: t_y skipped: no zz"' '		return 0' '	fi' '	[ "$fails" -eq 0 ]' '}'
	refused benchbad "tests/check-y.sh:11:"

	check echoreq 'if ! command -v zz >/dev/null 2>&1; then' '	[ "${CHECK_Y_REQUIRE:-0}" != 1 ] || echo required' '	echo "check-y: skipped: no zz"' '	exit 0' 'fi'
	refused echoreq "tests/check-y.sh:4:"

	check bareexit 'if ! command -v zz >/dev/null 2>&1; then' '	[ "${CHECK_Y_REQUIRE:-0}" != 1 ] || { echo "check-y: required"; exit; }' '	echo "check-y: skipped: no zz"' '	exit 0' 'fi'
	refused bareexit "tests/check-y.sh:4:"

	check inverted 'if [ "${CHECK_Y_REQUIRE:-0}" = 1 ]; then' '	echo "check-y: skipped: no zz"' 'fi'
	refused inverted "tests/check-y.sh:3:"

	check invertedand '[ "${CHECK_Y_REQUIRE:-0}" = 1 ] && echo "check-y: skipped: no zz"'
	refused invertedand "tests/check-y.sh:2:"

	# a following line exempts a skip only with a literal failure
	check exitvar 'echo "check-y: skipped: no zz"' 'exit $rc'
	refused exitvar "tests/check-y.sh:2:"

	check fail0 'echo "check-y: skipped: no zz"' 'fail=0'
	refused fail0 "tests/check-y.sh:2:"

	check fails0 'echo "check-y: skipped: no zz"' 'fails=0'
	refused fails0 "tests/check-y.sh:2:"

	check condexit 'echo "check-y: skipped: no zz"' '[ -n "$x" ] || exit 1'
	refused condexit "tests/check-y.sh:2:"

	# the terminal, by another name
	check devstderr 'echo "check-y: skipped: no zz" >/dev/stderr'
	refused devstderr "tests/check-y.sh:2:"

	check devtty 'echo "check-y: skipped: no zz" > /dev/tty'
	refused devtty "tests/check-y.sh:2:"

	check fdn 'echo "check-y: skipped: no zz" >&3'
	refused fdn "tests/check-y.sh:2:"

	# an allow-list entry matches exactly one line
	check allowone 'echo "check-y: zz skipped here"'
	echo 'check-y.sh|zz skipped here|a reason' >> "$tmp/allowone/tests/ci-skip-allow.txt"
	passes allowone

	check allowtwo 'echo "check-y: zz skipped here"' 'echo "check-y: zz skipped here, again"'
	echo 'check-y.sh|zz skipped here|a reason' >> "$tmp/allowtwo/tests/ci-skip-allow.txt"
	refused allowtwo "matches 2 lines"

	# FIX307: an exit 0 keyed on the environment, with no skip text, in the
	# then and the else branch of an if, behind a || and in a { } group
	# after one, is a skip line, and so is one keyed on a <NAME>_REQUIRE
	# variable, one nested a level deeper (an inner if, a { } group, a do
	# loop, an elif or else chain), a while condition, a bare exit and an
	# exit 00, a chain or group continued on the next line, a quoted status,
	# and a key the file assigns (FAILS=0, a prefix, a here-document line:
	# a capital variable is a key wherever it is assigned); not inside a
	# function, nor with an allow entry; FIX392: and a chain that runs through
	# a { } group before the exit (a test, a group, then the exit) is read
	# through the group
	check envthen 'if [ "${CHECK_Y_ELSEWHERE:-}" = 1 ]; then' '	echo "check-y: ok (left to another check)"' '	exit 0' 'fi'
	refused envthen "tests/check-y.sh:2:" "keyed on the environment"
	check envelse 'if [ -z "${CHECK_Y_ELSEWHERE:-}" ]; then' '	:' 'else' '	exit 0' 'fi'
	refused envelse "tests/check-y.sh:2:" "keyed on the environment"
	check envchain '[ -z "$CHECK_Y_ELSEWHERE" ] || exit 0' 'echo "check-y: ok"'
	refused envchain "tests/check-y.sh:2:" "keyed on the environment"
	check envgroup '[ -z "$CHECK_Y_ELSEWHERE" ] || { echo "check-y: ok"; exit 0; }'
	refused envgroup "tests/check-y.sh:2:" "keyed on the environment"
	check envchaingroup '[ -n "${CHECK_Y_ELSEWHERE:-}" ] && { true; } && exit 0' 'echo "check-y: ok"'
	refused envchaingroup "tests/check-y.sh:2:" "keyed on the environment"
	check envchaingroupor '[ -z "${CHECK_Y_ELSEWHERE:-}" ] || { echo x; } || exit 0' 'echo "check-y: ok"'
	refused envchaingroupor "tests/check-y.sh:2:" "keyed on the environment"
	# FIX396: a chain read through a ( ) subshell (a case in it too), an if,
	# a loop, a case and a pipeline stage before the exit
	check envchainsub '[ -n "${CHECK_Y_ELSEWHERE:-}" ] && ( true ) && exit 0' 'echo "check-y: ok"'
	refused envchainsub "tests/check-y.sh:2:" "keyed on the environment"
	check envchainsubtwo '[ -n "${CHECK_Y_ELSEWHERE:-}" ] && ( true; true ) && exit 0' 'echo "check-y: ok"'
	refused envchainsubtwo "tests/check-y.sh:2:" "keyed on the environment"
	check envchainsubcase '[ -n "$CHECK_Y_ELSEWHERE" ] && ( case x in y) :;; esac ) && exit 0' 'echo "check-y: ok"'
	refused envchainsubcase "tests/check-y.sh:2:" "keyed on the environment"
	check envchainif '[ -n "${CHECK_Y_ELSEWHERE:-}" ] && if true; then :; fi && exit 0' 'echo "check-y: ok"'
	refused envchainif "tests/check-y.sh:2:" "keyed on the environment"
	check envchainfor '[ -n "${CHECK_Y_ELSEWHERE:-}" ] && for i in 1; do :; done && exit 0' 'echo "check-y: ok"'
	refused envchainfor "tests/check-y.sh:2:" "keyed on the environment"
	check envchainwhile '[ -n "${CHECK_Y_ELSEWHERE:-}" ] && while false; do :; done && exit 0' 'echo "check-y: ok"'
	refused envchainwhile "tests/check-y.sh:2:" "keyed on the environment"
	check envchaincase '[ -n "${CHECK_Y_ELSEWHERE:-}" ] && case x in y) :;; esac && exit 0' 'echo "check-y: ok"'
	refused envchaincase "tests/check-y.sh:2:" "keyed on the environment"
	check envchainpipe '[ -n "${CHECK_Y_ELSEWHERE:-}" ] && true | true && exit 0' 'echo "check-y: ok"'
	refused envchainpipe "tests/check-y.sh:2:" "keyed on the environment"
	# and still: a test in a subshell before the exit, alone or chained in it
	check envsubtest '( [ -n "${CHECK_Y_ELSEWHERE:-}" ] ) && exit 0' 'echo "check-y: ok"'
	refused envsubtest "tests/check-y.sh:2:" "keyed on the environment"
	check envsubtestor '( [ -z "${CHECK_Y_ELSEWHERE:-}" ] ) || exit 0' 'echo "check-y: ok"'
	refused envsubtestor "tests/check-y.sh:2:" "keyed on the environment"
	check envsubecho '( [ -n "${CHECK_Y_ELSEWHERE:-}" ] && echo hi ) && exit 0' 'echo "check-y: ok"'
	refused envsubecho "tests/check-y.sh:2:" "keyed on the environment"
	check envsubechoor '( [ -z "${CHECK_Y_ELSEWHERE:-}" ] || echo hi ) || exit 0' 'echo "check-y: ok"'
	refused envsubechoor "tests/check-y.sh:2:" "keyed on the environment"
	# FIX396: a REQUIRE guard counts only when its exit 1 ends the check: not
	# a test after a && or || (it may never run), on its own, in a subshell
	# or in a { } group, nor a failure in a ( ) subshell, as the then branch or
	# around the whole guard; a test in a subshell before the || still counts
	check reqnotfirst 'if ! command -v zz >/dev/null 2>&1; then' '	true || [ "${CHECK_Y_REQUIRE:-0}" != 1 ] || { echo req; exit 1; }' '	echo "check-y: skipped: no zz"' '	exit 0' 'fi'
	refused reqnotfirst "tests/check-y.sh:4:"
	check reqnotfirstsub 'if ! command -v zz >/dev/null 2>&1; then' '	( true || [ "${CHECK_Y_REQUIRE:-0}" != 1 ] || { echo req; exit 1; } )' '	echo "check-y: skipped: no zz"' '	exit 0' 'fi'
	refused reqnotfirstsub "tests/check-y.sh:4:"
	check reqnotfirstin 'if ! command -v zz >/dev/null 2>&1; then' '	true || ( [ "${CHECK_Y_REQUIRE:-0}" != 1 ] ) || { echo req; exit 1; }' '	echo "check-y: skipped: no zz"' '	exit 0' 'fi'
	refused reqnotfirstin "tests/check-y.sh:4:"
	# (round 2) and so it is when the ( ends its line
	check reqnotfirstinml 'if ! command -v zz >/dev/null 2>&1; then' '	true || (' '		[ "${CHECK_Y_REQUIRE:-0}" != 1 ]' '	) || { echo req; exit 1; }' '	echo "check-y: skipped: no zz"' '	exit 0' 'fi'
	refused reqnotfirstinml "tests/check-y.sh:6:"
	# and a subshell that opens a subshell takes its separator on to it
	check reqnotfirstinin 'if ! command -v zz >/dev/null 2>&1; then' '	true || ( ( [ "${CHECK_Y_REQUIRE:-0}" != 1 ] ) ) || { echo req; exit 1; }' '	echo "check-y: skipped: no zz"' '	exit 0' 'fi'
	refused reqnotfirstinin "tests/check-y.sh:4:"
	check reqnotfirstgrp 'if ! command -v zz >/dev/null 2>&1; then' '	true || { [ "${CHECK_Y_REQUIRE:-0}" != 1 ] || { echo req; exit 1; }; }' '	echo "check-y: skipped: no zz"' '	exit 0' 'fi'
	refused reqnotfirstgrp "tests/check-y.sh:4:"
	check reqnotfirstgrpand 'if ! command -v zz >/dev/null 2>&1; then' '	false && { [ "${CHECK_Y_REQUIRE:-0}" != 1 ] || { echo req; exit 1; }; }' '	echo "check-y: skipped: no zz"' '	exit 0' 'fi'
	refused reqnotfirstgrpand "tests/check-y.sh:4:"
	check reqthensub 'if ! command -v zz >/dev/null 2>&1; then' '	if [ "${CHECK_Y_REQUIRE:-0}" = 1 ]; then ( exit 1 ); fi' '	echo "check-y: skipped: no zz"' '	exit 0' 'fi'
	refused reqthensub "tests/check-y.sh:4:"
	check reqinsub 'if ! command -v zz >/dev/null 2>&1; then' '	(' '	[ "${CHECK_Y_REQUIRE:-0}" != 1 ] || { echo required; exit 1; }' '	)' '	echo "check-y: skipped: no zz"' '	exit 0' 'fi'
	refused reqinsub "tests/check-y.sh:6:"
	check reqsubtest 'if ! command -v zz >/dev/null 2>&1; then' '	( [ "${CHECK_Y_REQUIRE:-0}" != 1 ] ) || { echo required; exit 1; }' '	echo "check-y: skipped: no zz"' '	exit 0' 'fi'
	passes reqsubtest
	# and its exit 1 is in no subshell when the guard is: ( [ ... ] || exit 1 )
	check reqsubexit 'if ! command -v zz >/dev/null 2>&1; then' '	( [ "${CHECK_Y_REQUIRE:-0}" != 1 ] || exit 1 )' '	echo "check-y: skipped: no zz"' '	exit 0' 'fi'
	refused reqsubexit "tests/check-y.sh:4:"
	# FIX396 round 1: the reader keeps its subshell and case units only while
	# it reads the quotes right. A ${ } and a $( ) are read with their own
	# quotes, in a double-quoted string and out of one, so a quote inside
	# them does not flip the state: a case word ${x%"${x#?}"} left a case
	# open, and the guard in a subshell below it counted (fail-open) ...
	check leakcase 'x=ab' 'case ${x%"${x#?}"} in' '	a) echo "a'"'"'s" ;;' 'esac' "# the lock's grace (10 s), so" 'if ! command -v zz >/dev/null 2>&1; then' '	(' '	[ "${CHECK_Y_REQUIRE:-0}" != 1 ] || { echo required; exit 1; }' '	)' '	echo "check-y: skipped: no zz"' '	exit 0' 'fi'
	refused leakcase "tests/check-y.sh:11:"
	# ... "${p%%"("*}" left a subshell open, and a right guard did not count
	check leakparen 'p=a kp=a' '[ "${p%%"("*}" = "$kp" ] || true' 'if ! command -v zz >/dev/null 2>&1; then' '	[ "${CHECK_Y_REQUIRE:-0}" != 1 ] || { echo "check-y: required"; exit 1; }' '	echo "check-y: skipped: no zz"' '	exit 0' 'fi'
	passes leakparen
	# ... and "$(echo "it's")" left a quote open
	check dqsubquote 'x="$(echo "it'"'"'s")"' 'if ! command -v zz >/dev/null 2>&1; then' '	[ "${CHECK_Y_REQUIRE:-0}" != 1 ] || { echo "check-y: required"; exit 1; }' '	echo "check-y: skipped: no zz"' '	exit 0' 'fi'
	passes dqsubquote
	# (round 2) a single quote in a ${ } in a double-quoted string is a plain
	# character, as POSIX sh (dash) reads it; read as a quote it would run on
	# to the 'a}' and leave the string open
	check dqlitsq 'x="${y:-'"'"'}"; echo '"'"'a}'"'"'' 'echo "check-y: ok"'
	passes dqlitsq
	# a quoted assignment is not read as the word after it (x="a case"
	# opened a case), and a <<< is no here-document
	check asgcase 'x="a case b"' 'if ! command -v zz >/dev/null 2>&1; then' '	(' '	[ "${CHECK_Y_REQUIRE:-0}" != 1 ] || { echo required; exit 1; }' '	)' '	echo "check-y: skipped: no zz"' '	exit 0' 'fi'
	refused asgcase "tests/check-y.sh:7:"
	check herestr 'read -r x <<< "a"' 'if ! command -v zz >/dev/null 2>&1; then' '	[ "${CHECK_Y_REQUIRE:-0}" != 1 ] || { echo "check-y: required"; exit 1; }' '	echo "check-y: skipped: no zz"' '	exit 0' 'fi'
	passes herestr
	# a subshell or a case still open at the end of the file is refused, as a
	# quote or a here-document is
	check subopen '(' 'echo "check-y: ok"'
	refused subopen "tests/check-y.sh:0:" "is never closed"
	check envfn 'y() {' '	[ -z "$CHECK_Y_ELSEWHERE" ] || exit 0' '}'
	passes envfn
	check envreq 'if [ "${CHECK_Y_REQUIRE:-0}" != 1 ]; then' '	exit 0' 'fi'
	refused envreq "tests/check-y.sh:2:" "keyed on the environment"
	check envreqchain '[ "${CHECK_Y_REQUIRE:-}" = 1 ] || exit 0' 'echo "check-y: ok"'
	refused envreqchain "tests/check-y.sh:2:" "keyed on the environment"
	check envnested 'if [ "${CHECK_Y_ELSEWHERE:-}" = 1 ]; then' '	if [ -x tests/check-z.sh ] && grep -q y tests/check-z.sh; then' '		echo "check-y: ok (left to check-z)"' '		exit 0' '	fi' 'fi'
	refused envnested "tests/check-y.sh:2:" "keyed on the environment"
	check envthengroup 'if [ -n "${CHECK_Y_ELSEWHERE:-}" ]; then' '	{ echo "check-y: ok"; exit 0; }' 'fi'
	refused envthengroup "tests/check-y.sh:2:" "keyed on the environment"
	check envloop 'if [ -n "${CHECK_Y_ELSEWHERE:-}" ]; then' '	for i in 1; do' '		exit 0' '	done' 'fi'
	refused envloop "tests/check-y.sh:2:" "keyed on the environment"
	check envelif 'if [ -n "${CHECK_Y_ELSEWHERE:-}" ]; then' '	:' 'elif true; then' '	:' 'else' '	exit 0' 'fi'
	refused envelif "tests/check-y.sh:2:" "keyed on the environment"
	check envwhile 'while [ -n "${CHECK_Y_ELSEWHERE:-}" ]; do' '	exit 0' 'done'
	refused envwhile "tests/check-y.sh:2:" "keyed on the environment"
	check envbare '[ -n "${CHECK_Y_ELSEWHERE:-}" ] && exit' 'echo "check-y: ok"'
	refused envbare "tests/check-y.sh:2:" "keyed on the environment"
	check env00 '[ -n "${CHECK_Y_ELSEWHERE:-}" ] && exit 00' 'echo "check-y: ok"'
	refused env00 "tests/check-y.sh:2:" "keyed on the environment"
	check envnlchain '[ -n "${ZZ_E:-}" ] &&' '	exit 0' 'echo case'
	refused envnlchain "tests/check-y.sh:2:" "keyed on the environment"
	check envnlgroup '[ -z "${ZZ_E:-}" ] ||' '	{ echo "check-y: ok"; exit 0; }' 'echo case'
	refused envnlgroup "tests/check-y.sh:2:" "keyed on the environment"
	check envquoted '[ -n "${ZZ_E:-}" ] && exit "0"' 'echo case'
	refused envquoted "tests/check-y.sh:2:" "keyed on the environment"
	check envsquoted "[ -n \"\${ZZ_E:-}\" ] && exit '0'" 'echo case'
	refused envsquoted "tests/check-y.sh:2:" "keyed on the environment"
	check envown 'FAILS=0' 'echo "check-y: a case"' '[ "$FAILS" -ne 0 ] || exit 0' 'exit 1'
	refused envown "tests/check-y.sh:4:" "keyed on the environment"
	check envownprefix 'ZZ_E=1 true' '[ -n "${ZZ_E:-}" ] && exit 0' 'echo case'
	refused envownprefix "tests/check-y.sh:3:" "keyed on the environment"
	check envownheredoc 'cat <<EOF' 'ZZ_E=0' 'EOF' '[ -n "${ZZ_E:-}" ] && exit 0' 'echo case'
	refused envownheredoc "tests/check-y.sh:5:" "keyed on the environment"
	check envallowed 'if [ "${CHECK_Y_ELSEWHERE:-}" = 1 ]; then' '	exit 0' 'fi'
	echo 'check-y.sh|"${CHECK_Y_ELSEWHERE:-}" = 1 ]|a reason' >> "$tmp/envallowed/tests/ci-skip-allow.txt"
	passes envallowed
	# the hand-off of check-pre-push-hook with its entry gone
	copy "$tmp/prepushallow"
	grep -v '^check-pre-push-hook\.sh|' "$tmp/prepushallow/tests/ci-skip-allow.txt" > "$tmp/prepushallow/a" && mv "$tmp/prepushallow/a" "$tmp/prepushallow/tests/ci-skip-allow.txt"
	refused prepushallow "tests/check-pre-push-hook.sh:" "keyed on the environment"

	# (d): each script without the clearing, a list that keeps everything, one
	# without a documented switch, and a second run that loses the scheduler's
	# status or the arguments
	# envmut <file> <sed script> <what cleared must say>
	envmut() {
		mutants=$((mutants + 1))
		mkdir -p "$tmp/envmut" && cp scripts/test.sh scripts/ci-checks.sh scripts/lib/gate-env.sh "$tmp/envmut/"
		sed "$2" "$tmp/envmut/$1" > "$tmp/envmut/x" && ! cmp -s "$tmp/envmut/x" "$tmp/envmut/$1" && mv "$tmp/envmut/x" "$tmp/envmut/$1" &&
			cleared "$tmp/envmut/test.sh" "$tmp/envmut/ci-checks.sh" "$tmp/envmut/gate-env.sh" 2>&1 | grep -q "$3" ||
			{ echo "$me: selftest: $1 with '$2' passed"; fail=1; }
	}
	envmut test.sh 's/gate_env_only test/: test/' "scripts/test.sh under sh hands the caller's DOCNAMES_NOSELF"
	envmut ci-checks.sh 's/gate_env_only ci/: ci/' "scripts/ci-checks.sh under sh hands the caller's DOCNAMES_NOSELF"
	envmut gate-env.sh 's/return 1 ;;/;;/' "hands the caller's ZZ_MADE_UP"
	envmut gate-env.sh 's/^	CHECK_JOBS) /	ZZ) /' "does not hand CHECK_JOBS"
	envmut gate-env.sh 's/ | GATE_ALL | / | /' "does not keep GATE_ALL"
	envmut test.sh 's/^unset GATE_ALL$/:/' "scripts/test.sh under sh hands the caller's GATE_ALL"
	envmut ci-checks.sh 's/^unset GATE_ALL /unset /' "scripts/ci-checks.sh under sh hands the caller's GATE_ALL"
	envmut gate-env.sh 's/ | BENCH_LOCK_ENTRY | / | /' "does not keep BENCH_LOCK_ENTRY"
	envmut gate-env.sh 's/ | CI_CHECKS_TEXT | / | /' "does not keep CI_CHECKS_TEXT"
	envmut gate-env.sh 's/exec env "$@"/env "$@" || :; exit 0/' "gives status 0 for a scheduler that ends with 3"
	envmut gate-env.sh 's/\(_ge_s"\) "$@"/\1/' "loses its argument --list"
fi

if [ "$fail" != 0 ]; then
	exit 1
fi
echo "$me: ok ($(list_names tests/ci-checks.txt ci | wc -l | tr -d ' ') checks in CI, $(list_names tests/ci-local-only.txt local | wc -l | tr -d ' ') local only, $(grep -c '^[^#]' tests/ci-skip-allow.txt | tr -d ' ') allowed skips; $mutants mutants refused)"
_ok=1
