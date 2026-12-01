#!/bin/bash
# Invariant: three claims the documents make about the tree are true
# (TASK272, AR-42 and AR-48 of the architecture review).
#
#  1. A test count. A line of a tracked Markdown file that names a
#     tests/unit/test_*.c file and gives its count in one of two forms,
#         tests/unit/test_x.c (N tests)
#         [`tests/unit/test_x.c`](link): N tests
#     (the name, an optional closing backtick, then " (N tests)"; or the
#     name, a closing backtick, "](" a link ")" and ": N tests") must give
#     the number of lines that start with "TEST(" in that file. Nothing
#     else is read as a count: a "yq2test: 462 tests" line, or a count of a
#     round of a card, names no file in these forms.
#  2. The gate paragraph's trigger list. Every fixed path of the case in
#     scripts/ci-select.sh that sets fwhy ("changes the selector") must
#     appear in CLAUDE.md's gate paragraph (the line that starts "The repo's gate is"), a "*" glob suffix dropped (".github/*" is
#     ".github/").
#  3. The menu's seam into the renderer. A quoted include in a file of
#     src/client/menu/ that resolves into src/client/refresh/ must resolve
#     into src/client/refresh/metal/common/, and the header it names must
#     define no function that is not "static inline" (read at brace depth 0,
#     comments and preprocessor lines dropped: a statement that ends in "{"
#     and holds a "(" is a function definition).
#
# The checks read the tree under ROOT (default the repository), so the
# self-cases can run them over a scratch copy that holds one fault each.
# Self-cases: the tree passes; each fault below is refused by a line that
# names it: a wrong count in each of the two forms, a path dropped from
# CLAUDE.md, a menu include into another refresh directory, a menu include of
# a header with an external function definition, one with a static function
# that is not inline, a missing header, a root with no count claim and a root
# with no menu include into refresh/ (the floor). A well-formed count that matches
# and an include of an all-inline header are accepted.
#
# Usage: tests/check-doc-claims.sh [--no-selftest]
set -eu
export LC_ALL=C
me=check-doc-claims
repo=$(cd "$(dirname "$0")/.." && pwd)

# ---- the three checks, each over a root; each prints its failures ---------

count_claims() {
	_r=$1
	{ if [ -e "$_r/.git" ]; then git -C "$_r" ls-files -z '*.md'; else (cd "$_r" && find . -name '*.md' -print0); fi; } |
		while IFS= read -r -d '' _f; do
			[ -f "$_r/$_f" ] || continue
			# "file" TAB "claimed" per claim of a line
			sed -nE \
				-e 's/.*(tests\/unit\/test_[A-Za-z0-9_]+\.c)`? \(([0-9]+) tests\).*/\1\t\2/p' \
				-e 's/.*(tests\/unit\/test_[A-Za-z0-9_]+\.c)`\]\([^)]*\): ([0-9]+) tests.*/\1\t\2/p' \
				"$_r/$_f" | while IFS=$(printf '\t') read -r _t _n; do
				[ -z "${SEEN:-}" ] || echo count >> "$SEEN"
				if [ ! -f "$_r/$_t" ]; then
					echo "$_f claims $_n tests of $_t, which does not exist"
					continue
				fi
				_have=$(grep -c '^TEST(' "$_r/$_t" || true)
				[ "$_have" = "$_n" ] ||
					echo "$_f claims $_n tests of $_t, which has $_have"
			done
		done
}

trigger_claims() {
	_r=$1
	# the case line before the fwhy assignment may continue over lines:
	# take the case arm from its first path to the ")"
	_paths=$(awk '
		/tests\/ci-map\.txt \|/ { on = 1 }
		on { line = line $0 }
		on && /\)/ { print line; exit }' "$_r/scripts/ci-select.sh")
	[ -n "$_paths" ] || { echo "no fixed-path case found in scripts/ci-select.sh"; return; }
	_paths=$(printf '%s' "$_paths" | sed -e 's/)[^)]*$//' -e 's/\\//g' | tr '|' '\n' | tr -d '\t ')
	[ -n "$_paths" ] || { echo "no fixed path read from scripts/ci-select.sh"; return; }
	_para=$(grep -F "The repo's gate is \`scripts/test.sh\`" "$_r/CLAUDE.md" || true)
	[ -n "$_para" ] || { echo "CLAUDE.md has no gate paragraph (a line that starts \"The repo's gate is\")"; return; }
	printf '%s\n' "$_paths" | while IFS= read -r _p; do
		_p=${_p%\*}
		[ -n "$_p" ] || continue
		case $_para in
			*"$_p"*) ;;
			*) echo "CLAUDE.md's gate paragraph does not name $_p, a path that changes the selector" ;;
		esac
	done
}

# fnonly <header>: prints a line for each function definition at brace depth
# 0 that is not static inline
fnonly() {
	awk '
		BEGIN { RS = "\001" }
		{
			s = $0
			# drop comments (block, then line) and preprocessor lines
			out = ""
			while ((i = index(s, "/*")) > 0) {
				out = out substr(s, 1, i - 1)
				s = substr(s, i + 2)
				j = index(s, "*/")
				if (j == 0) { s = ""; break }
				s = substr(s, j + 2)
			}
			s = out s
			n = split(s, L, "\n")
			text = ""
			for (k = 1; k <= n; k++) {
				l = L[k]
				sub(/\/\/.*/, "", l)
				if (l ~ /^[ \t]*#/) { while (l ~ /\\$/ && k < n) { k++; l = L[k] }; continue }
				text = text l "\n"
			}
			depth = 0; stmt = ""
			m = length(text)
			for (p = 1; p <= m; p++) {
				ch = substr(text, p, 1)
				if (depth == 0) {
					if (ch == ";") { stmt = ""; continue }
					if (ch == "{") {
						g = stmt
						if (g ~ /\(/ && g !~ /(^|[^A-Za-z0-9_])typedef([^A-Za-z0-9_]|$)/ &&
						    g !~ /=/ &&
						    !(g ~ /(^|[^A-Za-z0-9_])static([^A-Za-z0-9_]|$)/ &&
						      g ~ /(^|[^A-Za-z0-9_])(inline|__inline|__inline__)([^A-Za-z0-9_]|$)/)) {
							gsub(/[ \t\n]+/, " ", g)
							print "defines a function that is not static inline: " g
						}
						stmt = ""; depth = 1; continue
					}
					stmt = stmt ch
				} else {
					if (ch == "{") depth++
					else if (ch == "}") { depth--; if (depth == 0) stmt = "" }
				}
			}
		}' "$1"
}

menu_claims() {
	_r=$1
	for _f in "$_r"/src/client/menu/*.c "$_r"/src/client/menu/*.h "$_r"/src/client/menu/header/*.h; do
		[ -f "$_f" ] || continue
		_dir=$(dirname "$_f")
		grep -E '^[ 	]*#[ 	]*include[ 	]*"' "$_f" |
			sed -E 's/^[^"]*"([^"]*)".*/\1/' | while IFS= read -r _inc; do
			# resolve against the including file's directory, textually
			_abs=$(cd "$_dir" 2> /dev/null && d=$(dirname "$_inc") && cd "$d" 2> /dev/null && printf '%s/%s' "$(pwd -P)" "$(basename "$_inc")") || _abs=""
			_rel=$_inc
			if [ -n "$_abs" ]; then
				_root=$(cd "$_r" && pwd -P)
				_rel=${_abs#"$_root"/}
			fi
			case $_rel in
				*refresh/*) ;;
				*) continue ;;
			esac
			[ -z "${SEEN:-}" ] || echo menu >> "$SEEN"
			_short=${_f#"$_r"/}
			case $_rel in
				src/client/refresh/metal/common/*) ;;
				*)
					echo "$_short includes $_inc, into src/client/refresh/ but not metal/common/"
					continue
					;;
			esac
			if [ ! -f "$_r/$_rel" ]; then
				echo "$_short includes $_inc, which does not exist"
				continue
			fi
			fnonly "$_r/$_rel" | while IFS= read -r _m; do
				echo "$_short includes $_rel, which $_m"
			done
		done
	done
}

# The floor: a root with no count claim, or no menu include into refresh/,
# is refused. Without it a wording change that stops the sed patterns of
# count_claims matching, or a menu file that moved out of the glob of
# menu_claims, would pass silently; the floor is there so a pattern drift
# cannot pass silently. The real tree has 2 count claims and 3 menu includes.
all_claims() {
	SEEN=$(mktemp "${TMPDIR:-/tmp}/doc-claims-seen.XXXXXX")
	export SEEN
	count_claims "$1"
	trigger_claims "$1"
	menu_claims "$1"
	grep -q '^count$' "$SEEN" || echo "no count claim found in any Markdown file: the patterns of count_claims match nothing"
	grep -q '^menu$' "$SEEN" || echo "no menu include into src/client/refresh/ found: menu_claims reads nothing"
	rm -f "$SEEN"
	unset SEEN
}

run() {
	_o=$(all_claims "$1")
	if [ -n "$_o" ]; then
		printf '%s\n' "$_o" | sed "s/^/$me: /"
		return 1
	fi
	return 0
}

fail=0
run "$repo" || fail=1

# ---- self-cases ------------------------------------------------------------
if [ "${1:-}" != "--no-selftest" ] && [ "$fail" -eq 0 ]; then
	tmp=$(mktemp -d "${TMPDIR:-/tmp}/doc-claims.XXXXXX")
	trap 'rm -rf "$tmp"' EXIT
	mk() {
		# mk <name>: a scratch root with the files the checks read
		d=$tmp/$1
		mkdir -p "$d/scripts" "$d/tests/unit" "$d/docs/runbook" "$d/src/client/menu" \
			"$d/src/client/refresh/metal/common" "$d/src/client/refresh/files"
		cp "$repo/CLAUDE.md" "$d/CLAUDE.md"
		cp "$repo/scripts/ci-select.sh" "$d/scripts/ci-select.sh"
		cp "$repo/tests/unit/test_md5.c" "$d/tests/unit/test_md5.c"
		for h in rm_dn_reader.h rm_fx_reader.h rm_pres_table.h; do
			cp "$repo/src/client/refresh/metal/common/$h" "$d/src/client/refresh/metal/common/$h"
		done
		cp "$repo/src/client/menu/vidrules.c" "$d/src/client/menu/vidrules.c"
		n=$(grep -c '^TEST(' "$d/tests/unit/test_md5.c")
		{
			printf 'The suite is tests/unit/test_md5.c (%s tests) in short.\n' "$n"
			printf -- '- [`tests/unit/test_md5.c`](x.md): %s tests on a file.\n' "$n"
		} > "$d/docs/runbook/X.md"
	}
	expect_ok() {
		mk "$1"
		if ! all_claims "$tmp/$1" > "$tmp/$1.out" || [ -s "$tmp/$1.out" ]; then
			echo "$me: case $1 was refused: $(head -1 "$tmp/$1.out")"
			fail=1
		fi
	}
	# refused <name> <pattern>: the scratch root was changed by the caller's
	# commands in $d; the output must hold the pattern
	refused() {
		_o=$(all_claims "$tmp/$1")
		case $_o in
			*"$2"*) echo "$me: case $1 refused: ${_o%%
*}" ;;
			*)
				echo "$me: case $1 was not refused with '$2': $_o"
				fail=1
				;;
		esac
	}
	expect_ok ok
	mk floor-count
	rm -f "$tmp/floor-count/docs/runbook/X.md"
	refused floor-count "no count claim found"
	mk floor-menu
	: > "$tmp/floor-menu/src/client/menu/vidrules.c"
	refused floor-menu "no menu include into src/client/refresh/ found"
	# the same tree with an all-inline header and a metal/common include
	mk count-md
	sed -i.bak -E 's/\(([0-9]+) tests\)/(999 tests)/' "$tmp/count-md/docs/runbook/X.md"
	refused count-md "claims 999 tests of tests/unit/test_md5.c"
	mk count-link
	sed -i.bak -E 's/\): ([0-9]+) tests/): 7 tests/' "$tmp/count-link/docs/runbook/X.md"
	refused count-link "claims 7 tests of tests/unit/test_md5.c"
	mk count-missing
	printf 'See tests/unit/test_nope.c (3 tests) here.\n' >> "$tmp/count-missing/docs/runbook/X.md"
	refused count-missing "tests/unit/test_nope.c, which does not exist"
	mk trig-dropped
	sed -i.bak -E 's#scripts/ci-select\.sh##g' "$tmp/trig-dropped/CLAUDE.md"
	refused trig-dropped "gate paragraph does not name scripts/ci-select.sh"
	mk trig-github
	sed -i.bak -E 's#\.github/#dotgithub/#g' "$tmp/trig-github/CLAUDE.md"
	refused trig-github "gate paragraph does not name .github/"
	mk menu-other
	cp "$repo/src/client/refresh/files/md5.h" "$tmp/menu-other/src/client/refresh/files/md5.h"
	printf '#include "../refresh/files/md5.h"\n' >> "$tmp/menu-other/src/client/menu/vidrules.c"
	refused menu-other "into src/client/refresh/ but not metal/common/"
	mk menu-extern
	printf 'int rm_bad(int x)\n{\n\treturn x;\n}\n' > "$tmp/menu-extern/src/client/refresh/metal/common/rm_bad.h"
	printf '#include "../refresh/metal/common/rm_bad.h"\n' >> "$tmp/menu-extern/src/client/menu/vidrules.c"
	refused menu-extern "rm_bad.h, which defines a function that is not static inline: int rm_bad(int x)"
	mk menu-static
	printf 'static int rm_bad(int x)\n{\n\treturn x;\n}\n' > "$tmp/menu-static/src/client/refresh/metal/common/rm_bad.h"
	printf '#include "../refresh/metal/common/rm_bad.h"\n' >> "$tmp/menu-static/src/client/menu/vidrules.c"
	refused menu-static "rm_bad.h, which defines a function that is not static inline"
	mk menu-missing
	printf '#include "../refresh/metal/common/rm_gone.h"\n' >> "$tmp/menu-missing/src/client/menu/vidrules.c"
	refused menu-missing "rm_gone.h, which does not exist"
	mk menu-inline-ok
	printf 'static inline int rm_ok(int x)\n{\n\treturn x;\n}\n' > "$tmp/menu-inline-ok/src/client/refresh/metal/common/rm_ok.h"
	printf '#include "../refresh/metal/common/rm_ok.h"\n' >> "$tmp/menu-inline-ok/src/client/menu/vidrules.c"
	_o=$(all_claims "$tmp/menu-inline-ok")
	[ -z "$_o" ] || { echo "$me: case menu-inline-ok was refused: $_o"; fail=1; }
fi

[ "$fail" -eq 0 ] && echo "$me: ok"
exit "$fail"
