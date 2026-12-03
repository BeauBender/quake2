#!/bin/sh
# Invariant: relative links in tracked Markdown resolve.
#
# Checks [text](target) links whose target is a relative path (no scheme).
# The file must exist relative to the linking document. A link that carries
# an #anchor (or is a bare #anchor, meaning the linking document itself) to a
# Markdown file must also name a heading of that file, by GitHub's slug
# rules: the heading text with inline links reduced to their text, lowercased,
# every character dropped except letters, digits, spaces, `-` and `_`
# (other non-ASCII bytes are kept; the Unicode general punctuation U+2000 to
# U+206F, which holds the en and em dash and the ellipsis, is dropped, as
# GitHub drops it), spaces turned into `-`; the second heading with
# the same slug gets `-1`, the third `-2`. A heading inside a fenced code
# block is not a heading. An `id="x"` or `name="x"` HTML attribute is an
# anchor too. Not handled on purpose: setext headings (a line under which
# `===` or `---` stands), which this repository does not use; an anchor on a
# non-Markdown target (a `#L10` line link) is not checked; percent-encoded
# anchors are compared as written; HTML tags in a heading (`## a <b>x</b>`),
# which GitHub drops with their markup; the anchors of Markdown under
# third_party/ (vendored, never edited) are not checked, whichever document
# links to them: the skip is on the destination. External URLs are not fetched.
#
# Self-cases: the check runs itself (--root, --no-selftest) on a scratch tree;
# a link to a real heading must pass, a link to a missing #anchor must be
# refused, so must a link to a heading that sits in a fenced code block, an
# em-dash heading is linked with the dash removed and not with it kept, and an
# anchor into Markdown under third_party/ is not checked.
#
# Usage: tests/check-doc-links.sh [--root DIR] [--no-selftest]
set -eu
here=$(cd "$(dirname "$0")" && pwd)
self=$here/check-doc-links.sh
root=$here/..
selftest=1
while [ $# -gt 0 ]; do
	case $1 in
	--root) root=${2:?}; shift ;;
	--no-selftest) selftest=0 ;;
	*) echo "usage: check-doc-links.sh [--root DIR] [--no-selftest]" >&2; exit 2 ;;
	esac
	shift
done
cd "$root"
export LC_ALL=C

tmp=$(mktemp "${TMPDIR:-/tmp}/doclinks.XXXXXX")
slugs=$(mktemp -d "${TMPDIR:-/tmp}/doclinks-slugs.XXXXXX")
st=
trap 'rm -f "${tmp:?}"; rm -rf "${slugs:?}"; [ -z "$st" ] || rm -rf "${st:?}"' EXIT

# The anchors of one Markdown file, one per line.
anchors_of() {
	awk '
	/^(```|~~~)/ { fence = !fence; next }
	fence { next }
	{
		line = $0
		while (match(line, /(id|name)="[^"]+"/)) {
			a = substr(line, RSTART, RLENGTH)
			sub(/^[a-z]+="/, "", a); sub(/"$/, "", a)
			print a
			line = substr(line, RSTART + RLENGTH)
		}
	}
	/^#+[ \t]/ {
		h = $0
		sub(/^#+[ \t]+/, "", h)
		sub(/[ \t]+#+[ \t]*$/, "", h)
		while (match(h, /\[[^]]*\]\([^)]*\)/)) {
			t = substr(h, RSTART, RLENGTH)
			sub(/\]\(.*$/, "", t); sub(/^\[/, "", t)
			h = substr(h, 1, RSTART - 1) t substr(h, RSTART + RLENGTH)
		}
		h = tolower(h)
		gsub(/\342\200[\200-\277]/, "", h)
		gsub(/\342\201[\200-\257]/, "", h)
		out = ""
		n = length(h)
		for (i = 1; i <= n; i++) {
			c = substr(h, i, 1)
			if (c ~ /[a-z0-9_-]/ || c > "~") out = out c
			else if (c == " ") out = out "-"
		}
		k = seen[out]++
		print (k ? out "-" k : out)
	}' "$1"
}

# One "doc<TAB>target" line per link; read line by line so names with
# spaces or glob characters are taken literally.
if [ "$root" = "$here/.." ]; then
	git ls-files -z '*.md'
else
	find . -name '*.md' -print0
fi | xargs -0 grep -oHE '\]\([^) ]+\)' 2>/dev/null |
	sed -E 's/^([^:]+):\]\((.*)\)$/\1	\2/' > "$tmp" || true

fail=0
while IFS='	' read -r doc target; do
	case $target in
	*://*|mailto:*) continue ;;
	esac
	file=${target%%#*}
	anchor=
	case $target in *#*) anchor=${target#*#} ;; esac
	if [ -n "$file" ]; then
		dest=$(dirname "$doc")/$file
		if [ ! -e "$dest" ]; then
			echo "check-doc-links: $doc links to missing $target"
			fail=1
			continue
		fi
	else
		dest=$doc
	fi
	[ -n "$anchor" ] || continue
	case $dest in *.md) ;; *) continue ;; esac
	[ -f "$dest" ] || continue
	# Vendored Markdown is byte-identical to upstream and never edited here.
	case $dest in third_party/*|*/third_party/*) continue ;; esac
	# One cache file per destination, named by its path (injective: "_" and
	# "/" are escaped apart), so two paths cannot share a heading list.
	key=$(printf '%s' "$dest" | sed 's/_/_u/g; s|/|_s|g')
	if [ ! -f "$slugs/$key" ]; then
		anchors_of "$dest" > "$slugs/$key"
	fi
	if ! grep -qxF -- "$anchor" "$slugs/$key"; then
		echo "check-doc-links: $doc links to $target, but $dest has no heading with that anchor"
		fail=1
	fi
done < "$tmp"

if [ "$selftest" -eq 1 ]; then
	st=$(mktemp -d "${TMPDIR:-/tmp}/doclinks-self.XXXXXX")
	printf '%s\n' '# Top' '' '## A heading' '' '## A heading' > "${st:?}/b.md"
	printf '%s\n' '[ok](b.md#a-heading) [dup](b.md#a-heading-1) [top](b.md#top)' > "${st:?}/a.md"
	"$self" --root "$st" --no-selftest > "${st:?}/ok.out" 2>&1 || {
		echo "check-doc-links: self-case: links to real headings were refused"
		fail=1
	}
	printf '%s\n' '[bad](b.md#no-such-heading)' > "${st:?}/a.md"
	if "$self" --root "$st" --no-selftest > "${st:?}/bad.out" 2>&1; then
		echo "check-doc-links: self-case: a link to a missing #anchor was accepted"
		fail=1
	fi
	printf '%s\n' '[bad](b.md#a-heading-2)' > "${st:?}/a.md"
	if "$self" --root "$st" --no-selftest > "${st:?}/bad2.out" 2>&1; then
		echo "check-doc-links: self-case: a link to a third duplicate that does not exist was accepted"
		fail=1
	fi
	printf '%s\n' '# Top' '' '```' '## Fenced heading' '```' > "${st:?}/b.md"
	printf '%s\n' '[bad](b.md#fenced-heading)' > "${st:?}/a.md"
	if "$self" --root "$st" --no-selftest > "${st:?}/bad3.out" 2>&1; then
		echo "check-doc-links: self-case: a link to a heading inside a fenced code block was accepted"
		fail=1
	fi
	printf '%s\n' '### Phase A '"$(printf '\342\200\224')"' a Metal rasterizer (T0)' > "${st:?}/b.md"
	printf '%s\n' '[ok](b.md#phase-a--a-metal-rasterizer-t0)' > "${st:?}/a.md"
	"$self" --root "$st" --no-selftest > "${st:?}/ok2.out" 2>&1 || {
		echo "check-doc-links: self-case: a link to an em-dash heading, dash removed, was refused"
		fail=1
	}
	printf '%s\n' '[bad](b.md#phase-a-'"$(printf '\342\200\224')"'-a-metal-rasterizer-t0)' > "${st:?}/a.md"
	if "$self" --root "$st" --no-selftest > "${st:?}/bad4.out" 2>&1; then
		echo "check-doc-links: self-case: a link that keeps the em dash was accepted"
		fail=1
	fi
	mkdir -p "${st:?}/third_party"
	printf '%s\n' '# Vendored' > "${st:?}/third_party/v.md"
	printf '%s\n' '[ok](third_party/v.md#no-such-heading)' > "${st:?}/a.md"
	"$self" --root "$st" --no-selftest > "${st:?}/ok3.out" 2>&1 || {
		echo "check-doc-links: self-case: an anchor into third_party/ Markdown was checked"
		fail=1
	}
fi
[ "$fail" -eq 0 ] && echo "check-doc-links: ok"
exit "$fail"
