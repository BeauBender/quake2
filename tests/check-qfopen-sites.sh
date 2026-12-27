#!/bin/sh
# Invariant (TASK283, AR-03 and AR-04): every site in a .c, .m or .h file
# under src/ that opens a file for writing is a line of
# tests/baselines/qfopen-write.txt, with the
# validator its path relies on. A site is a call of Q_fopen, fopen, freopen,
# fdopen or SDL_IOFromFile whose second argument is not the literal "r" or
# "rb" (the call is read up to its closing parenthesis, over several lines if
# need be; a mode that is not a literal, a variable or a ternary, reads "?"),
# a call of creat (mode "creat"), and a line with O_WRONLY, O_RDWR, O_CREAT
# or O_APPEND (mode "open"). Renames and removals are not opens and are not
# counted. What the scan sees is a write-mode call of one of those names with
# the name and its opening parenthesis on one line. This is a check of text:
# it helps an author who forgets a guard, and it does not stop one who means
# to hide an open. Known limits, not seen:
# the name and "(" on different lines; a function pointer assigned "= fopen"
# and called through, or a macro that stands for fopen; fopen64 and popen;
# open() with its flags in a macro (a #define line is skipped and open is not
# a listed name) or as a number (open(x, 0x601, 0644)); a code line that starts
# with "*" and a space (* (FILE **)p = fopen(x, "w");), which is read as a
# comment; and any file under src/ that is
# not .c, .m or .h (.mm, .cc and .cpp are not scanned; src holds none today).
# A line is a comment only when it starts with /*, //, */ or "*" then a space
# or the end of the line, or lies between a /* left open on an earlier line
# (after code too) and its */. Code after a leading /* */ is scanned, and so
# is code after the */ that closes a block; a /* left open there runs on to
# its own */.
# Objective-C methods are not seen as functions: their sites count as
# "(file scope)", which fails closed (no checked validator can be listed for
# them). The baseline line is:
#
#   file<TAB>function<TAB>mode<TAB>validator
#
# The validator is one of
#   FS_SafeRelativeName  if (!FS_SafeRelativeName(Cmd_Argv(1))) then a return
#   RTP_NameOk           if (!RTP_NameOk(...)) then a return
#   CL_DownloadFilter    if (CL_DownloadFilter(...)) then a return
#   dotdot-test          if (strstr(X, "..")) then a return, where X is the
#                        opened path or one whole argument (not a literal and
#                        not FS_Gamedir()) of the line that builds it
#   fixed-name           a literal or fixed file name the engine chose
#   engine-path          a path the engine built itself (savegame, pin frame),
#                        or a name every setter checked in another function
#                        (CL_ParseDownload: the temp name is set only after
#                        CL_DownloadFilter, in CL_CheckOrDownload and
#                        CL_Download_f)
#   wrapper              Q_fopen itself, passing its caller's path and mode on;
#                        every caller is its own site. The call-name list is
#                        fixed, so a function baselined as wrapper that is not
#                        on it would hide all of its callers
#
# The guards are anchored: after the validator call comes the end of the
# condition or "||", so "if (!X(n) && 0)" does not count.
# The first four are checked: the guard must be an `if (` line in the same
# function, before the open, whose own body returns (the single statement
# after the condition, or a statement of its { } block); comment lines do
# not count, and neither does a guard whose if line or return sits in an
# #if, #ifdef or #ifndef region (a directive is read with its comments
# removed, so /**/ #if 0 opens one), which may not be compiled (CLAUDE.md:
# FS_CreatePath refuses "..", Q_fopen does not). A guard counts only for the
# opens of its own definition, when a name is defined twice in one file, and
# not when its condition holds a "?" or a comma outside inner parentheses, or
# its { } block a goto. A line that ends in "\" is read as one with the next.
# A #define of FS_SafeRelativeName, RTP_NameOk, CL_DownloadFilter or strstr
# in a scanned file is refused. Known limit: a goto that jumps over a guard
# is not seen. The last three validators
# cannot be checked by text and are what a person writes down.
# The site list is compared with the baseline in both directions: a site
# without a line and a line without a site both fail. Needs no compiler, no
# SDL and no game data.
#
# --rule FILE FUNCTION VALIDATOR prints a reason when a write site in
# FUNCTION lacks the guard, nothing otherwise (check-safe-names.sh uses it).
# QFOPEN_ROOT and QFOPEN_BASELINE point the check at a scratch copy; the
# self-cases run the real check that way. A tree with no write site fails.
set -eu
here=$(cd "$(dirname "$0")/.." && pwd)
cd "$here"

# scan FILE...: one line per write site,
#   SITE<TAB>file<TAB>function<TAB>mode<TAB>validators satisfied (comma list or -)
scan()
{
	for _f in "$@"; do
		awk -v file="$_f" '
		function trim(s) { sub(/^[ \t]+/, "", s); sub(/[ \t\r]+$/, "", s); return s }
		function indent(s) { match(s, /^[ \t]*/); return substr(s, 1, RLENGTH) }
		# strip(s): s without its // and /* */ comments; quoted text is kept.
		# A /* left open sets unclosed, so the lines up to its */ are comment
		function strip(s,   i, c, q, out, e) {
			unclosed = 0
			if (index(s, "/") == 0) return s
			out = ""; q = ""
			for (i = 1; i <= length(s); i++) {
				c = substr(s, i, 1)
				if (q != "") {
					out = out c
					if (c == "\\") { i++; out = out substr(s, i, 1) }
					else if (c == q) q = ""
					continue
				}
				if (c == "\"" || c == "\047") { q = c; out = out c; continue }
				if (c == "/" && substr(s, i + 1, 1) == "/") break
				if (c == "/" && substr(s, i + 1, 1) == "*") {
					e = index(substr(s, i + 2), "*/")
					if (e == 0) { unclosed = 1; break }
					i = i + 2 + e; out = out " "; continue
				}
				out = out c
			}
			return out
		}
		# net(s): opening minus closing parentheses outside quoted text
		function net(s,   i, c, n, q) {
			n = 0; q = ""
			for (i = 1; i <= length(s); i++) {
				c = substr(s, i, 1)
				if (q != "") { if (c == "\\") i++; else if (c == q) q = ""; continue }
				if (c == "\"" || c == "\047") q = c
				else if (c == "(") n++
				else if (c == ")") n--
			}
			return n
		}
		# callargs(s, rest): the arguments of the call whose "(" ends just
		# before rest on line s, joined over up to 10 lines; A[1..n], n, or
		# -1 when the call does not close
		function callargs(s, rest,   buf, l, i, c, d, q, n) {
			buf = rest; l = s
			split("", A); n = 1; A[1] = ""; d = 1; q = ""
			while (1) {
				for (i = 1; i <= length(buf); i++) {
					c = substr(buf, i, 1)
					if (q != "") {
						A[n] = A[n] c
						if (c == "\\") { i++; A[n] = A[n] substr(buf, i, 1) }
						else if (c == q) q = ""
						continue
					}
					if (c == "\"" || c == "\047") q = c
					else if (c == "(") d++
					else if (c == ")") { if (--d == 0) return (n == 1 && trim(A[1]) == "") ? 0 : n }
					else if (c == "," && d == 1) { n++; A[n] = ""; continue }
					A[n] = A[n] c
				}
				if (++l > s + 10 || l > NR) return -1
				buf = cm[l] ? "" : " " code[l]
			}
		}
		# bound(i, s, v): the expression the .. test on line i reads is v, the
		# path line s opens, or an argument of a line before s, in the same
		# function, that builds v (Com_sprintf, snprintf, strcpy and the like
		# with v as their first argument)
		function bound(i, s, v,   x, r, t, na, k, y) {
			x = dx[i]
			if (v == "" || x == "") return 0
			if (x == v) return 1
			for (r = 1; r < s; r++) {
				if (df[r] != df[s] || cm[r]) continue
				t = code[r]
				if (!match(t, /(^|[^A-Za-z0-9_])(Com_sprintf|Q_snprintf|snprintf|sprintf|Q_strlcpy|strlcpy|strncpy|strcpy)[ \t]*\(/)) continue
				# split the arguments of the builder as callargs does; one of
				# them, not a literal and not FS_Gamedir(), must be x itself
				na = callargs(r, substr(t, RSTART + RLENGTH))
				if (na < 2 || trim(A[1]) != v) continue
				for (k = 2; k <= na; k++) {
					y = trim(A[k])
					if (y ~ /^"/ || y == "FS_Gamedir()") continue
					if (y == x) return 1
				}
			}
			return 0
		}
		function site(s, mode, v,   i, kinds) {
			kinds = ""
			for (i = 1; i < s; i++) if (gl[i] != "" && df[i] == df[s] && index("," kinds ",", "," gl[i] ",") == 0) {
				if (gl[i] == "dotdot-test" && !bound(i, s, v)) continue
				kinds = kinds (kinds == "" ? "" : ",") gl[i]
			}
			if (kinds == "") kinds = "-"
			printf "SITE\t%s\t%s\t%s\t%s\n", file, (fn[s] == "" ? "(file scope)" : fn[s]), mode, kinds
		}
		function isret(s) { return s ~ /^return([ \t;(]|$)/ }
		# ret(r): line r is a return outside every #if region
		function ret(r) { return ppd[r] == 0 && isret(trim(code[r])) }
		# guarded(i): the if-condition that starts on line i is followed by a
		# return of its own: either the single next statement, or a statement
		# of its { } block at one level deeper than the if, the line before it
		# ending a statement (so not the body of a nested if)
		function guarded(i,   d, e, j, r, ind, ok, prev) {
			d = net(code[i]); e = i
			while (d > 0 && e < i + 10 && e < NR) { e++; if (!cm[e]) d += net(code[e]) }
			if (d != 0 || trim(code[e]) !~ /\)$/) return 0
			# a ?: or a comma can throw the answer of the validator away
			if (callargs(i, substr(trim(code[i]), 5)) != 1 || A[1] ~ /\?/) return 0
			for (j = e + 1; j <= NR && (cm[j] || trim(code[j]) == ""); j++) ;
			if (j > NR || df[j] != df[i]) return 0
			if (ret(j)) return 1
			if (trim(code[j]) != "{") return 0
			ind = indent(raw[i]); ok = 0; prev = "{"
			for (r = j + 1; r <= NR && df[r] == df[i]; r++) {
				if (cm[r] || trim(code[r]) == "") continue
				if (code[r] ~ /(^|[^A-Za-z0-9_])goto[ \t]/) return 0
				if (trim(code[r]) == "}" && indent(raw[r]) == ind) return ok
				if (indent(raw[r]) == ind "\t" && ret(r) && prev ~ /[;{}]$/) ok = 1
				prev = trim(code[r])
			}
			return 0
		}
		# a line that ends in a backslash goes on in the next one, as in C: the
		# text is joined on the first line and the others are left empty
		{
			if (more) { raw[head] = raw[head] $0; raw[NR] = ""; joined[head] = 1 }
			else { head = NR; raw[NR] = $0 }
			more = sub(/\\[ \t\r]*$/, "", raw[head])
		}
		END {
			inblock = 0; cur = ""; pp = 0
			for (i = 1; i <= NR; i++) {
				t = trim(raw[i]); cm[i] = 0
				if (inblock) {
					cm[i] = 1
					if (index(t, "*/")) {
						# the code after the */ is scanned; a /* left open
						# there runs on to its own */
						inblock = 0; tail[i] = substr(t, index(t, "*/") + 2)
						if (trim(strip(tail[i])) != "") cm[i] = 0
						else if (unclosed) inblock = 1
					}
				}
				else if (t ~ /^\/\//) { cm[i] = 1 }
				else if (t ~ /^\/\*/) {
					# a leading /* */ with code after it on the line: scan the code
					if (!index(t, "*/")) { cm[i] = 1; inblock = 1 }
					else if (trim(strip(t)) == "") { cm[i] = 1; if (unclosed) inblock = 1 }
				}
				else if (t ~ /^\*\// || t ~ /^\*([ \t]|$)/) { cm[i] = 1 }
				code[i] = cm[i] ? "" : strip((i in tail) ? tail[i] : raw[i])
				if (!cm[i] && unclosed) inblock = 1
				if (!cm[i] && raw[i] ~ /^[A-Za-z_][A-Za-z0-9_]*[ \t]*\(/) {
					name = raw[i]; sub(/[ \t]*\(.*/, "", name)
					if (name != "if" && name != "while" && name != "for" && name != "switch" && name != "return") { cur = name; nd++ }
				}
				if (!cm[i] && raw[i] ~ /^[A-Za-z_][A-Za-z0-9_ \t\*]*[ \t\*][A-Za-z_][A-Za-z0-9_]*\(/ && raw[i] !~ /;[ \t]*$/ && raw[i] !~ /^(typedef|extern|return|else)/) {
					name = raw[i]; sub(/\(.*/, "", name); sub(/.*[ \t\*]/, "", name); cur = name; nd++
				}
				# df[i]: which definition line i is in; a name can have two
				fn[i] = cur; df[i] = nd
				# ppd[i]: how many #if, #ifdef or #ifndef regions line i is in;
				# a directive is read with its comments removed
				d = trim(code[i])
				if (!cm[i] && d ~ /^#[ \t]*if/) pp++
				ppd[i] = pp
				if (!cm[i] && d ~ /^#[ \t]*endif/ && pp > 0) pp--
				if (!cm[i] && match(d, /^#[ \t]*define[ \t]+(FS_SafeRelativeName|RTP_NameOk|CL_DownloadFilter|strstr)([^A-Za-z0-9_]|$)/)) {
					name = substr(d, 1, RLENGTH); sub(/^#[ \t]*define[ \t]+/, "", name); sub(/[^A-Za-z0-9_]$/, "", name)
					printf "MACRO\t%s\t%s\n", file, name
				}
				if (raw[i] ~ /^}/) { cur = ""; nd++ }
			}
			for (i = 1; i <= NR; i++) {
				# a guard in an #if region may not be compiled: it does not count
				if (cm[i] || fn[i] == "" || ppd[i] > 0) continue
				# each guard is anchored: after the validator call comes the end
				# of the condition or ||, so "if (!X(n) && 0)" does not count
				t = trim(code[i]); k = ""
				if (t ~ /^if \(!FS_SafeRelativeName\(Cmd_Argv\(1\)\)\)$/) k = "FS_SafeRelativeName"
				else if (t ~ /^if \(!RTP_NameOk\([^()]*\)(\)$| \|\|)/) k = "RTP_NameOk"
				else if (t ~ /^if \(CL_DownloadFilter\([^()]*\)(\)$| \|\|)/) k = "CL_DownloadFilter"
				else if (t ~ /^if \(strstr\([^,]*, "\.\."\)(\)$| \|\|)/) {
					k = "dotdot-test"; x = t; sub(/^if \(strstr\(/, "", x); sub(/, "\.\."\).*/, "", x); dx[i] = trim(x)
				}
				if (k == "") continue
				if (guarded(i)) gl[i] = k
			}
			for (s = 1; s <= NR; s++) {
				if (cm[s]) continue
				line = code[s]
				if (line ~ /O_(WRONLY|RDWR|CREAT|APPEND)/ && (joined[s] || line !~ /^[ \t]*#/)) site(s, "open", "")
				rest = line
				while (match(rest, /(^|[^A-Za-z0-9_])(Q_fopen|fopen|freopen|fdopen|creat|SDL_IOFromFile)[ \t]*\(/)) {
					name = substr(rest, RSTART, RLENGTH); sub(/^[^A-Za-z_]/, "", name); sub(/[ \t]*\($/, "", name)
					rest = substr(rest, RSTART + RLENGTH)
					# a declaration or definition of the name itself, not a call;
					# a statement keyword before the name makes it a call
					if (raw[s] !~ /^(return|else|do)[ \t]/ && raw[s] ~ ("^[A-Za-z_][A-Za-z0-9_ \t*]*[ \t*]" name "[ \t]*\\(")) continue
					na = callargs(s, rest)
					if (name == "creat") mode = "creat"
					else if (na < 2) mode = "?"
					else if (trim(A[2]) ~ /^"rb?"$/) continue
					else if (trim(A[2]) ~ /^"[^"\\]*"$/) { mode = trim(A[2]); mode = substr(mode, 2, length(mode) - 2) }
					else mode = "?"
					site(s, mode, (na >= 1 ? trim(A[1]) : ""))
				}
			}
		}' "$_f"
	done
}

if [ "${1:-}" = "--rule" ]; then
	_out=$(scan "$2" | awk -F '\t' -v fn="$3" -v v="$4" '
		$3 == fn { found = 1; if (index("," $5 ",", "," v ",") == 0) bad = 1 }
		END {
			if (!found) { print fn " not found or has no write site, the rule is stale"; exit }
			if (bad) print fn " reaches a write open without " v " and a return" }')
	printf '%s' "$_out"
	[ -z "$_out" ] || printf '\n'
	exit 0
fi

root=${QFOPEN_ROOT:-.}
baseline=${QFOPEN_BASELINE:-tests/baselines/qfopen-write.txt}
fail=0
bad() { echo "check-qfopen-sites: $*"; fail=1; }

tmp=$(mktemp -d "${TMPDIR:-/tmp}/qfopen.XXXXXX")
_ok=0
trap '_rc=$?; rm -rf "${tmp:?}"; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT

if [ ! -f "$baseline" ]; then
	echo "check-qfopen-sites: $baseline is missing"
	exit 1
fi

files=$(cd "$root" && find src -type f \( -name '*.c' -o -name '*.m' -o -name '*.h' \) | LC_ALL=C sort)
# shellcheck disable=SC2086
(cd "$root" && scan $files) < /dev/null > "${tmp:?}/scan.txt"
grep '^SITE' "${tmp:?}/scan.txt" > "${tmp:?}/sites.txt" || true
awk -F '\t' '$1 == "MACRO" { print "check-qfopen-sites: " $2 " defines the validator " $3 " as a macro"; n = 1 }
	END { exit n }' "${tmp:?}/scan.txt" || fail=1
[ -s "${tmp:?}/sites.txt" ] || bad "no write site in $root/src, so nothing was checked"
# the validator column of the baseline is checked below; the key is the first three
awk -F '\t' '{ print $2 "\t" $3 "\t" $4 }' "${tmp:?}/sites.txt" | LC_ALL=C sort > "${tmp:?}/site-keys.txt"
grep -v '^#' "$baseline" | grep -v '^[[:space:]]*$' > "${tmp:?}/base.txt" || true
awk -F '\t' '{ print $1 "\t" $2 "\t" $3 }' "${tmp:?}/base.txt" | LC_ALL=C sort > "${tmp:?}/base-keys.txt"

LC_ALL=C comm -23 "${tmp:?}/site-keys.txt" "${tmp:?}/base-keys.txt" | while IFS= read -r l; do
	echo "check-qfopen-sites: unlisted write site (file, function, mode): $l"
done > "${tmp:?}/unlisted.txt"
LC_ALL=C comm -13 "${tmp:?}/site-keys.txt" "${tmp:?}/base-keys.txt" | while IFS= read -r l; do
	echo "check-qfopen-sites: stale baseline line, no such site (file, function, mode): $l"
done > "${tmp:?}/stale.txt"
cat "${tmp:?}/unlisted.txt" "${tmp:?}/stale.txt"
if [ -s "${tmp:?}/unlisted.txt" ] || [ -s "${tmp:?}/stale.txt" ]; then
	fail=1
fi

# the validator of each baseline line
awk -F '\t' -v sites="${tmp:?}/sites.txt" '
	BEGIN {
		while ((getline l < sites) > 0) { split(l, p, "\t"); k = p[2] "\t" p[3] "\t" p[4]; kinds[k] = kinds[k] "|" p[5] }
	}
	NF != 4 { print "check-qfopen-sites: baseline line does not have four tab-separated fields: " $0; bad = 1; next }
	{
		v = $4; k = $1 "\t" $2 "\t" $3
		if (v == "fixed-name" || v == "engine-path" || v == "wrapper") next
		if (v != "FS_SafeRelativeName" && v != "RTP_NameOk" && v != "CL_DownloadFilter" && v != "dotdot-test") {
			print "check-qfopen-sites: unknown validator \"" v "\" for " $1 " " $2; bad = 1; next
		}
		if (!(k in kinds)) next
		n = split(kinds[k], a, "|")
		for (i = 2; i <= n; i++) if (index("," a[i] ",", "," v ",") == 0) {
			print "check-qfopen-sites: " $1 " " $2 " opens for writing without " v " (an if-guard with a return, before the open)"; bad = 1; break
		}
	}
	END { exit bad }' "${tmp:?}/base.txt" || fail=1

# Self-cases: the real check on a scratch copy of the files the baseline names.
if [ -z "${QFOPEN_NO_SELFTEST:-}" ] && [ "$fail" -eq 0 ]; then
	scratch="${tmp:?}/copy"
	mkdir -p "${scratch:?}"

	mkcopy()
	{
		rm -rf "${scratch:?}/src" "${scratch:?}/baseline.txt"
		mkdir -p "${scratch:?}/src"
		cut -f1 "${tmp:?}/base.txt" | LC_ALL=C sort -u | while IFS= read -r f; do
			mkdir -p "${scratch:?}/$(dirname "$f")"
			cp "$root/$f" "${scratch:?}/$f"
		done
		cp "$baseline" "${scratch:?}/baseline.txt"
	}

	# runcase LABEL EXPECTED-TEXT: the copy must be refused with that text
	cases=0
	runcase()
	{
		cases=$((cases + 1))
		_o=$(QFOPEN_NO_SELFTEST=1 QFOPEN_ROOT="${scratch:?}" QFOPEN_BASELINE="${scratch:?}/baseline.txt" sh "$here/tests/check-qfopen-sites.sh" 2>&1) && _rc=0 || _rc=$?
		if [ "$_rc" -eq 0 ]; then
			bad "self-case '$1' was accepted"
		elif ! printf '%s\n' "$_o" | grep -q -- "$2"; then
			bad "self-case '$1' was refused for the wrong reason: $_o"
		fi
	}

	mkcopy
	_o=$(QFOPEN_NO_SELFTEST=1 QFOPEN_ROOT="${scratch:?}" QFOPEN_BASELINE="${scratch:?}/baseline.txt" sh "$here/tests/check-qfopen-sites.sh" 2>&1) || bad "self-case control (an untouched copy) was refused: $_o"

	mkcopy
	printf '\nvoid\nNewWriter(const char *x)\n{\n\tFILE *f = Q_fopen(x, "w");\n\tfclose(f);\n}\n' >> "${scratch:?}/src/client/cl_main.c"
	runcase "unlisted new write site" "unlisted write site"

	mkcopy
	printf 'src/client/cl_main.c\tNoSuchFunction\twb\tengine-path\n' >> "${scratch:?}/baseline.txt"
	runcase "stale baseline line" "stale baseline line"

	mkcopy
	sed 's/Q_fopen(checkname, "rb")/Q_fopen(checkname, "wb")/' "${scratch:?}/src/client/vid/vid.c" > "${scratch:?}/x.c" && mv "${scratch:?}/x.c" "${scratch:?}/src/client/vid/vid.c"
	runcase "mode changed from rb to wb at an unlisted site" "unlisted write site"

	mkcopy
	sed 's/Q_fopen(name, "wb")/Q_fopen(name, "ab")/' "${scratch:?}/src/server/sv_save.c" > "${scratch:?}/x.c" && mv "${scratch:?}/x.c" "${scratch:?}/src/server/sv_save.c"
	runcase "mode changed at a listed site" "unlisted write site"

	mkcopy
	grep -v 'FS_SafeRelativeName(Cmd_Argv(1))' "${scratch:?}/src/client/cl_main.c" > "${scratch:?}/x.c" && mv "${scratch:?}/x.c" "${scratch:?}/src/client/cl_main.c"
	runcase "validator call deleted" "without FS_SafeRelativeName"

	mkcopy
	awk '/if \(!FS_SafeRelativeName\(Cmd_Argv\(1\)\)\)/ { print "\tFS_SafeRelativeName(Cmd_Argv(1));"; next } { print }' "${scratch:?}/src/client/cl_console.c" > "${scratch:?}/x.c" && mv "${scratch:?}/x.c" "${scratch:?}/src/client/cl_console.c"
	runcase "validator result ignored" "without FS_SafeRelativeName"

	mkcopy
	awk '/if \(!FS_SafeRelativeName\(Cmd_Argv\(1\)\)\)/ { skip = 1 }
		skip && /^\t}/ { skip = 0; next }
		skip { next }
		{ print }
		/Q_fopen/ { print "\tif (!FS_SafeRelativeName(Cmd_Argv(1)))\n\t{\n\t\treturn;\n\t}" }' "${scratch:?}/src/client/cl_main.c" > "${scratch:?}/x.c" && mv "${scratch:?}/x.c" "${scratch:?}/src/client/cl_main.c"
	runcase "validator call moved after the open" "without FS_SafeRelativeName"

	mkcopy
	sed 's/if (strstr(Cmd_Argv(1), "..") ||/if (0 \&\& strstr(Cmd_Argv(1), "..") ||/' "${scratch:?}/src/server/sv_cmd.c" > "${scratch:?}/x.c" && mv "${scratch:?}/x.c" "${scratch:?}/src/server/sv_cmd.c"
	runcase "validator disabled" "without dotdot-test"

	mkcopy
	sed 's/^\(.*\)if (!RTP_NameOk/\1\/\/ if (!RTP_NameOk/' "${scratch:?}/src/client/menu/rtpreset.c" > "${scratch:?}/x.c" && mv "${scratch:?}/x.c" "${scratch:?}/src/client/menu/rtpreset.c"
	runcase "validator in a comment" "without RTP_NameOk"

	mkcopy
	sed 's/\tengine-path$/\tNoSuchValidator/' "$baseline" > "${scratch:?}/baseline.txt"
	runcase "unknown validator word" "unknown validator"

	mkcopy
	awk 'index($0, "if (!FS_SafeRelativeName(Cmd_Argv(1)))") { seen = 1 }
		seen == 1 && /^[ \t]*return;/ { seen = 2; next }
		{ print }
		seen == 2 && /^\t}$/ { print "\n\tif (Cmd_Argc() > 9)\n\t{\n\t\treturn;\n\t}"; seen = 3 }' "${scratch:?}/src/client/cl_console.c" > "${scratch:?}/x.c" && mv "${scratch:?}/x.c" "${scratch:?}/src/client/cl_console.c"
	runcase "guard falls through to a later unrelated return" "without FS_SafeRelativeName"

	# the mode is the call's second argument, read afresh for each call
	mkcopy
	printf '\nvoid\nNewWriter(const char *x)\n{\n\tFILE *r = Q_fopen(x, "rb");\n\tconst char *wm = "wb";\n\tFILE *f = Q_fopen(x, wm);\n\tfclose(f);\n}\n' >> "${scratch:?}/src/client/cl_main.c"
	runcase "mode in a variable, after a read open" "unlisted write site.*NewWriter.*?"

	mkcopy
	printf '\nvoid\nNewWriter(const char *x)\n{\n\tFILE *r = Q_fopen(x, "rb");\n\tFILE *f = Q_fopen(x,\n\t\t"w");\n\tfclose(f);\n}\n' >> "${scratch:?}/src/client/cl_main.c"
	runcase "call split over two lines" "unlisted write site.*NewWriter"

	mkcopy
	printf '\nvoid\nNewWriter(const char *x)\n{\n\tFILE *f = Q_fopen(x, "w"); Com_Printf("%%s\\n", "r");\n\tfclose(f);\n}\n' >> "${scratch:?}/src/client/cl_main.c"
	runcase "a read-like literal later on the line" "unlisted write site.*NewWriter"

	mkcopy
	printf '\nvoid\nNewWriter(const char *x)\n{\n\tfreopen(x, "w", stdout);\n}\n' >> "${scratch:?}/src/client/cl_main.c"
	runcase "freopen" "unlisted write site.*NewWriter"

	mkcopy
	printf '\nvoid\nNewWriter(const char *x)\n{\n\tSDL_IOFromFile(x, "wb");\n}\n' >> "${scratch:?}/src/client/cl_main.c"
	runcase "SDL_IOFromFile" "unlisted write site.*NewWriter"

	mkcopy
	sed 's/if (strstr(Cmd_Argv(1), "..") ||/if (strstr(Cmd_Argv(2), "..") ||/' "${scratch:?}/src/server/sv_cmd.c" > "${scratch:?}/x.c" && mv "${scratch:?}/x.c" "${scratch:?}/src/server/sv_cmd.c"
	runcase ".. test on a variable the path is not built from" "without dotdot-test"

	# rework round 2: a code line that starts with "*" is not a comment
	mkcopy
	printf '\nvoid\nNewWriter(FILE **out, const char *x)\n{\n\t*out = fopen(x, "wb");\n}\n' >> "${scratch:?}/src/client/cl_main.c"
	runcase "a code line that starts with *" "unlisted write site.*NewWriter"

	mkcopy
	printf '\nvoid\nNewWriter(const char *x)\n{\n\tFILE *f;\n\t/* c */ f = fopen(x, "w");\n\tfclose(f);\n}\n' >> "${scratch:?}/src/client/cl_main.c"
	runcase "code after a leading comment" "unlisted write site.*NewWriter"

	# the .. test must read one whole argument of the builder
	mkcopy
	sed 's/if (strstr(Cmd_Argv(1), "..") ||/if (strstr(FS_Gamedir(), "..") ||/' "${scratch:?}/src/server/sv_cmd.c" > "${scratch:?}/x.c" && mv "${scratch:?}/x.c" "${scratch:?}/src/server/sv_cmd.c"
	runcase ".. test on FS_Gamedir()" "without dotdot-test"

	mkcopy
	sed 's/if (strstr(Cmd_Argv(1), "..") ||/if (strstr(s, "..") ||/' "${scratch:?}/src/server/sv_cmd.c" > "${scratch:?}/x.c" && mv "${scratch:?}/x.c" "${scratch:?}/src/server/sv_cmd.c"
	runcase ".. test on a one-letter variable inside sizeof" "without dotdot-test"

	mkcopy
	sed 's/if (!RTP_NameOk(cmd, name) ||/if (!RTP_NameOk(cmd, name) \&\& 0 ||/' "${scratch:?}/src/client/menu/rtpreset.c" > "${scratch:?}/x.c" && mv "${scratch:?}/x.c" "${scratch:?}/src/client/menu/rtpreset.c"
	runcase "validator anded with 0" "without RTP_NameOk"

	# rework round 3: a /* opened after code runs on to its */
	mkcopy
	awk 'index($0, "if (!FS_SafeRelativeName(Cmd_Argv(1)))") { print "\tname[0] = 0; /* disabled:"; seen = 1 }
		{ print }
		seen == 1 && /^\t}$/ { print "\t*/"; seen = 2 }' "${scratch:?}/src/client/cl_console.c" > "${scratch:?}/x.c" && mv "${scratch:?}/x.c" "${scratch:?}/src/client/cl_console.c"
	runcase "guard in a block comment opened after code" "without FS_SafeRelativeName"

	mkcopy
	awk 'index($0, "if (!FS_SafeRelativeName(Cmd_Argv(1)))") { print "#if 0"; seen = 1 }
		{ print }
		seen == 1 && /^\t}$/ { print "#endif"; seen = 2 }' "${scratch:?}/src/client/cl_main.c" > "${scratch:?}/x.c" && mv "${scratch:?}/x.c" "${scratch:?}/src/client/cl_main.c"
	runcase "guard inside #if 0" "without FS_SafeRelativeName"

	# rework round 4: the code after the */ that closes a block is scanned,
	# and a /* left open there runs on to its own */
	mkcopy
	printf '\nvoid\nNewWriter(const char *x)\n{\n\tFILE *f; /* open\n\t   the file */ f = fopen(x, "w");\n\tfclose(f);\n}\n' >> "${scratch:?}/src/client/cl_main.c"
	runcase "code after the */ of a block opened after code" "unlisted write site.*NewWriter"

	mkcopy
	printf '\nvoid\nNewWriter(const char *x)\n{\n\tFILE *f;\n\t/* open it\n\t */ f = Q_fopen(x, "w");\n\tfclose(f);\n}\n' >> "${scratch:?}/src/client/cl_main.c"
	runcase "code after the */ of a block opened on its own line" "unlisted write site.*NewWriter"

	mkcopy
	awk 'index($0, "if (!FS_SafeRelativeName(Cmd_Argv(1)))") { print "\t/* note"; print "\t*/ /* disabled:"; seen = 1 }
		{ print }
		seen == 1 && /^\t}$/ { print "\t*/"; seen = 2 }' "${scratch:?}/src/client/cl_console.c" > "${scratch:?}/x.c" && mv "${scratch:?}/x.c" "${scratch:?}/src/client/cl_console.c"
	runcase "guard in a block comment reopened after a */" "without FS_SafeRelativeName"

	# a directive is read with its comments removed: /**/ #if 0 opens a region
	mkcopy
	awk 'index($0, "if (!FS_SafeRelativeName(Cmd_Argv(1)))") { print "/**/ #if 0"; seen = 1 }
		{ print }
		seen == 1 && /^\t}$/ { print "#endif"; seen = 2 }' "${scratch:?}/src/client/cl_main.c" > "${scratch:?}/x.c" && mv "${scratch:?}/x.c" "${scratch:?}/src/client/cl_main.c"
	runcase "guard inside a #if 0 after a comment" "without FS_SafeRelativeName"

	# the guard's if line outside the region, its body and return inside
	mkcopy
	awk 'index($0, "if (!FS_SafeRelativeName(Cmd_Argv(1)))") { seen = 1 }
		seen == 1 && /^\t}$/ { print "#endif"; seen = 2 }
		{ print }
		seen == 1 && /^\t{$/ { print "#if 0" }' "${scratch:?}/src/client/cl_main.c" > "${scratch:?}/x.c" && mv "${scratch:?}/x.c" "${scratch:?}/src/client/cl_main.c"
	runcase "the guard's return inside #if 0" "without FS_SafeRelativeName"

	# the guard's if line inside the region, its return outside
	mkcopy
	awk 'index($0, "if (!FS_SafeRelativeName(Cmd_Argv(1)))") { print "#if 0"; seen = 1 }
		{ print }
		seen == 1 && /^\t{$/ { print "#else\n\t{\n#endif"; seen = 2 }' "${scratch:?}/src/client/cl_main.c" > "${scratch:?}/x.c" && mv "${scratch:?}/x.c" "${scratch:?}/src/client/cl_main.c"
	runcase "the guard's if line inside #if 0" "without FS_SafeRelativeName"

	# TASK294. guardcase LABEL TEXT AWK: CL_Record_f rewritten by AWK, in which
	# g is 1 on the guard, 2 on its "{", 3 on its return, 4 on its "}"
	guardcase()
	{
		mkcopy
		awk 'index($0, "if (!FS_SafeRelativeName(Cmd_Argv(1)))") { on = 1 }
			{ g = 0 }
			on { g = /if \(/ ? 1 : /^\t{$/ ? 2 : /return;/ ? 3 : /^\t}$/ ? 4 : 0 }
			'"$3"'
			g == 4 { on = 0 }' "$root/src/client/cl_main.c" > "${scratch:?}/src/client/cl_main.c"
		runcase "$1" "$2"
	}
	nog="without FS_SafeRelativeName"
	twin='void\nCL_Record_f(void)\n{\n\tif (!FS_SafeRelativeName(Cmd_Argv(1)))\n\t{\n\t\treturn;\n\t}\n}\n'

	for k in return else do; do
		mkcopy
		printf '\nFILE *\nNewWriter(const char *x)\n{\n%s fopen(x, "w");\n}\n' "$k" >> "${scratch:?}/src/client/cl_main.c"
		runcase "$k in column 0 before the open" "unlisted write site.*NewWriter"
	done

	for k in '|| over ? 0 : 0)' '|| 0, 0)'; do
		mkcopy
		sed "s/\(if (!RTP_NameOk(cmd, name)\) ||.*/\1 $k/" "$root/src/client/menu/rtpreset.c" > "${scratch:?}/src/client/menu/rtpreset.c"
		runcase "validator, then $k" "without RTP_NameOk"
	done

	guardcase "guard left through goto" "$nog" 'g == 3 { print "\t\tgoto out;" } { print }'
	guardcase "guard in another definition of the name" "$nog" 'NR == 1 { printf "'"$twin"'" } !g { print }'
	guardcase "guard in an #ifdef twin" "$nog" 'NR == 1 { printf "#ifdef _WIN32\n'"$twin"'#endif\n" } !g { print }'
	guardcase "an #endif that is part of the line before" "$nog" 'g == 1 { print "#if 0\n#define X \\\n#endif" } { print } g == 4 { print "#endif" }'
	guardcase "return in a // comment that goes on" "$nog" '{ print } g == 2 { print "\t\t// refused \\" }
			g == 2 { while ((getline) > 0 && !/return;/) ; print }'
	guardcase "a macro in place of the validator" "defines the validator FS_SafeRelativeName" 'NR == 1 { print "#define FS_SafeRelativeName(x) 1" } { print }'

	# a tree with no source file, and a baseline with no line
	rm -rf "${scratch:?}/src"
	: > "${scratch:?}/baseline.txt"
	runcase "an empty tree" "no write site"

	selfmsg=", $cases self-cases refused"
else
	selfmsg=""
fi

if [ "$fail" -ne 0 ]; then
	exit 1
fi
echo "check-qfopen-sites: ok ($(wc -l < "${tmp:?}/base.txt" | tr -d ' ') write sites, each in the baseline with its validator${selfmsg})"
_ok=1
