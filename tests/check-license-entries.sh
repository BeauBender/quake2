#!/bin/bash
# Invariant: LICENSE names only what the tree ships, and credits everything
# vendored (FIX352).
#
#  - Each entry of LICENSE's first list (the "- " lines before "Parts of
#    other Quake II Clients", with their continuation lines) names at least
#    one path, and every path it names exists in the tree.
#  - Each of those paths, or its last part, is named again below the lists,
#    where the notices are ("Quake II (src/)" is the GPL itself).
#  - Each path of CLAUDE.md's "Vendored third-party code" line is named by an
#    entry, or lies in a directory an entry names.
#
# What it cannot see: vendored code that CLAUDE.md does not list, and a
# notice whose text is not the file's own.
#
# Usage: tests/check-license-entries.sh
set -eu
cd "$(dirname "$0")/.."
export LC_ALL=C

tmp=$(mktemp -d "${TMPDIR:-/tmp}/licentries.XXXXXX")
trap 'rm -rf "${tmp:?}"' EXIT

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

# verdict LICENSE CLAUDE.md: one line per fault
verdict()
{
	entries "$1" > "${tmp:?}/entries"
	awk 'p { print } /^=====/ { p = 1 }' "$1" > "${tmp:?}/notices"
	[ -s "${tmp:?}/entries" ] || echo "LICENSE: no entry found in its first list"
	: > "${tmp:?}/named"
	while IFS= read -r e; do
		printf '%s\n' "$e" | paths > "${tmp:?}/p"
		[ -s "${tmp:?}/p" ] || echo "LICENSE: the entry \"$e\" names no path in the tree"
		while IFS= read -r p; do
			[ -e "$p" ] || echo "LICENSE: the entry \"$e\" names $p, which is not in the tree"
			printf '%s\n' "$p" >> "${tmp:?}/named"
			[ "$p" != src ] || continue
			grep -qiwF -e "${p##*/}" "${tmp:?}/notices" || echo "LICENSE: no notice names ${p##*/} ($p)"
		done < "${tmp:?}/p"
	done < "${tmp:?}/entries"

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
mutant no-entry LICENSE 'no entry names src/client/refresh/gl3/header/DG_dynarr.h' '/^- DG_dynarr/d'
mutant no-notice LICENSE 'no notice names HandmadeMath.h' '/^HandmadeMath.h (/d'
mutant newly-vendored CLAUDE.md 'no entry names src/client/new/thing.c' \
	'/^- \*\*Vendored third-party code/s|lives in |lives in `src/client/new/thing.c`, |'
mutant list-renamed CLAUDE.md 'no path found in its "Vendored' 's/^- \*\*Vendored third-party code/- **Third-party code/'

[ "$fail" = 0 ] || exit 1
echo "check-license-entries: ok ($(wc -l < "${tmp:?}/entries" | tr -d ' ') entries, 6 mutants refused)"
