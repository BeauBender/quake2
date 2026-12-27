#!/bin/bash
# Invariant: LICENSE names only what the tree ships, and credits what CLAUDE.md
# lists as vendored, each with a line of its notice (FIX352, FIX366).
#
#  - Each entry of LICENSE's first list (the "- " lines before "Parts of
#    other Quake II Clients", with their continuation lines) names at least
#    one path, and every path it names exists in the tree.
#  - Each of those paths, or its last part, is named again below the lists,
#    where the notices are ("Quake II (src/)" is the GPL itself).
#  - The lines wanted() below gives for each of those paths, its copyright or
#    author lines, stand there too, so a notice cut down to its heading is
#    refused.
#  - Each path of CLAUDE.md's "Vendored third-party code" line is named by an
#    entry, or lies in a directory an entry names.
#
# What it cannot see: vendored code that CLAUDE.md does not list, a notice
# that lost text other than those lines, and one that stands under another
# heading. The GPL's text is not looked at.
#
# Usage: tests/check-license-entries.sh
set -eu
cd "$(dirname "$0")/.."
export LC_ALL=C

tmp=$(mktemp -d "${TMPDIR:-/tmp}/licentries.XXXXXX")
_ok=0
trap '_rc=$?; rm -rf "${tmp:?}"; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT

# entries FILE: one line per entry of the first list, continuation lines joined
entries()
{
	awk '/^Parts of other Quake II Clients/ { exit }
		/^- / { if (e != "") print e; e = $0; next }
		/^  +[^ ]/ && e != "" { sub(/^ +/, " "); e = e $0; next }
		{ if (e != "") print e; e = "" }
		END { if (e != "") print e }' "$1"
}

# paths: the words with a slash in them on stdin, without a trailing slash
paths()
{
	tr -c 'A-Za-z0-9_./-' '\n' | grep '/' | sed 's|/$||' || true
}

# vendored FILE: the paths of CLAUDE.md's line, {a,b} written out
vendored()
{
	grep '^- \*\*Vendored third-party code\*\*' "$1" | grep -oE '`(src|third_party|stuff)/[^`]*`' | tr -d '`' |
		awk '{
			if (match($0, /\{[^}]*\}/)) {
				a = substr($0, 1, RSTART - 1); z = substr($0, RSTART + RLENGTH)
				n = split(substr($0, RSTART + 1, RLENGTH - 2), m, ",")
				for (i = 1; i <= n; i++) print a m[i] z
			} else print
		}' | sed 's|/$||' || true
}

# wanted PATH: the lines its notice must hold: the copyright or author lines of the file, or of a
# directory's licence file; written out here for the path that does not hold LICENSE's lines
wanted()
{
	case $1 in
	*/miniz.h) echo 'Copyright 2010-2014 Rich Geldreich and Tenacious Software LLC'; return ;;
	esac
	for f in "$1" "$1/LICENSE-bsd.txt" "$1/LICENSE.txt" "$1/LICENSE"; do
		[ -f "$f" ] || continue
		sed -nE 's,^[ */]*((Copyright )?\([Cc]\) [0-9]{4}.*|Written by .*)$,\1,p' "$f"
		return
	done
}

# lacking LICENSE: one line per copyright line of ${tmp}/lines that is not in its notices
lacking()
{
	text=$(awk 'p { print } /^=====/ { p = 1 }' "$1")
	while IFS=$'\t' read -r p l; do
		case $text in *"$l"*) ;; *) echo "LICENSE: the notice of $p lacks its line \"$l\"" ;; esac
	done < "${tmp:?}/lines"
}

# verdict LICENSE CLAUDE.md: one line per fault
verdict()
{
	entries "$1" > "${tmp:?}/entries"
	awk 'p { print } /^=====/ { p = 1 }' "$1" > "${tmp:?}/notices"
	[ -s "${tmp:?}/entries" ] || echo "LICENSE: no entry found in its first list"
	: > "${tmp:?}/named"
	: > "${tmp:?}/lines"
	while IFS= read -r e; do
		printf '%s\n' "$e" | paths > "${tmp:?}/p"
		[ -s "${tmp:?}/p" ] || echo "LICENSE: the entry \"$e\" names no path in the tree"
		while IFS= read -r p; do
			[ -e "$p" ] || echo "LICENSE: the entry \"$e\" names $p, which is not in the tree"
			printf '%s\n' "$p" >> "${tmp:?}/named"
			[ "$p" != src ] || continue
			grep -qiwF -e "${p##*/}" "${tmp:?}/notices" || echo "LICENSE: no notice names ${p##*/} ($p)"
			[ -e "$p" ] || continue
			wanted "$p" > "${tmp:?}/wanted"
			[ -s "${tmp:?}/wanted" ] || echo "LICENSE: no copyright line found for $p: add one to wanted() in tests/check-license-entries.sh"
			while IFS= read -r l; do printf '%s\t%s\n' "$p" "$l"; done < "${tmp:?}/wanted" >> "${tmp:?}/lines"
		done < "${tmp:?}/p"
	done < "${tmp:?}/entries"
	lacking "$1"

	vendored "$2" > "${tmp:?}/vendored"
	[ -s "${tmp:?}/vendored" ] || echo "CLAUDE.md: no path found in its \"Vendored third-party code\" line"
	while IFS= read -r v; do
		ok=0
		while IFS= read -r p; do
			[ "$p" != src ] || continue   # Quake II itself covers no vendored file
			case $v/ in "$p"/*) ok=1 ;; esac
		done < "${tmp:?}/named"
		[ "$ok" = 1 ] || echo "LICENSE: no entry names $v, which CLAUDE.md lists as vendored"
	done < "${tmp:?}/vendored"
}

fail=0
out=$(verdict LICENSE CLAUDE.md)
if [ -n "$out" ]; then
	printf '%s\n' "$out" | sed 's/^/check-license-entries: /'
	fail=1
fi

# mutant NAME FILE WANT SED: the edited copy must be refused with WANT, which the tree's own verdict does not say
mutant()
{
	cp LICENSE CLAUDE.md "${tmp:?}/"
	sed -e "$4" "$2" > "${tmp:?}/$2"
	if cmp -s "$2" "${tmp:?}/$2"; then
		echo "check-license-entries: mutant $1 changes nothing"
		fail=1
		return
	fi
	got=$(verdict "${tmp:?}/LICENSE" "${tmp:?}/CLAUDE.md")
	case $out in *"$3"*) got= ;; esac
	case $got in
	*"$3"*) ;;
	*)
		echo "check-license-entries: mutant $1 was not refused with: $3"
		fail=1
		;;
	esac
}

mutant no-file LICENSE 'names third_party/unzip/unzip.h, which is not in the tree' '/^- miniz/i\
- Info-ZIP (third_party/unzip/unzip.h)
'
mutant no-path LICENSE 'the entry "- Info-ZIP" names no path' '/^- miniz/i\
- Info-ZIP
'
mutant no-entry LICENSE 'no entry names src/client/input/gyro.c' '/^- Gyro/d'
mutant no-notice LICENSE 'no notice names gyro.h' '/^Gyro source code (/d'
mutant newly-vendored CLAUDE.md 'no entry names src/client/new/thing.c' \
	'/^- \*\*Vendored third-party code/s|lives in |lives in `src/client/new/thing.c`, |'
mutant vendored-back CLAUDE.md 'no entry names src/client/refresh/gl3/glad' \
	'/^- \*\*Vendored third-party code/s|lives in |lives in `src/client/refresh/gl3/glad/`, |'
mutant list-renamed CLAUDE.md 'no path found in its "Vendored' 's/^- \*\*Vendored third-party code/- **Third-party code/'
mutant line-lost LICENSE 'lacks its line "Copyright (c) 2025 ceski"' '/^    Copyright (c) 2025 ceski$/d'
mutant no-line LICENSE 'no copyright line found for docs/README.md' '/^- miniz/i\
- Docs (docs/README.md)
'

# Each notice after the GPL in turn loses what follows its first paragraph; a "The ...:" line starts a notice too
bodiless() # N: LICENSE without the body of notice N
{
	awk -v n="$1" '/^=====/ || /^The .*:$/ { bar = 1; head = 0; cut = 0 }
		/[^ ]/ && !/^=====/ { if (bar) { i++; bar = 0 } head = 1 }
		/^ *$/ && head && i == n + 1 { cut = 1 }
		!cut { print }' LICENSE
}
verdict LICENSE CLAUDE.md > /dev/null   # the tree's own lines again, after the mutants
n=0
: > "${tmp:?}/cut"
while n=$((n + 1)); [ "$n" -lt 50 ] && bodiless "$n" > "${tmp:?}/LICENSE" && ! cmp -s LICENSE "${tmp:?}/LICENSE"; do
	got=$(lacking "${tmp:?}/LICENSE")
	[ -n "$got" ] || { echo "check-license-entries: notice $n of LICENSE was accepted without its body"; fail=1; }
	printf '%s\n' "$got" >> "${tmp:?}/cut"
done
[ "$n" -lt 50 ] || { echo "check-license-entries: cutting the notices did not end"; fail=1; }
while IFS= read -r p; do
	[ "$p" = src ] || grep -qF "the notice of $p lacks" "${tmp:?}/cut" ||
		{ echo "check-license-entries: no case took away the notice of $p"; fail=1; }
done < "${tmp:?}/named"

[ "$fail" = 0 ] || exit 1
echo "check-license-entries: ok ($(wc -l < "${tmp:?}/entries" | tr -d ' ') entries, 9 mutants and $((n - 1)) notices without a body refused)"
_ok=1
